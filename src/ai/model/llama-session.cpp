// Created by Vadim on 19.10.2026.

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX

#include "ai/model/llama-session.hpp"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QNetworkAccessManager>
#include <QNetworkProxy>
#include <QNetworkReply>
#include <QProcess>
#include <QProcessEnvironment>
#include <QTimer>
#include <QUrl>
#include <windows.h>

namespace {
constexpr int LOAD_BUDGET_MS = 180000;
constexpr int PROBE_PAUSE_MS = 400;

QString model_file_name() {
    return QStringLiteral("DeepSeek-R1-Distill-Qwen-7B-Q4_K_M.gguf");
}
}

LlamaRuntime locate_llama_runtime() {
    const QStringList roots{
        QString::fromUtf8(UNDINE_DEMO_ROOT),
        QCoreApplication::applicationDirPath(),
    };
    LlamaRuntime found;
    for (const QString& root : roots) {
        if (found.server.isEmpty()) {
            const QString candidate = QDir(root).filePath(QStringLiteral("tools/llama/llama-server.exe"));
            if (QFileInfo::exists(candidate)) {
                found.server = QFileInfo(candidate).absoluteFilePath();
            }
        }
        if (found.model.isEmpty()) {
            const QString candidate = QDir(root).filePath(QStringLiteral("models/") + model_file_name());
            if (QFileInfo::exists(candidate)) {
                found.model = QFileInfo(candidate).absoluteFilePath();
            }
        }
    }
    return found;
}

bool models_directory_present() {
    const QStringList roots{
        QString::fromUtf8(UNDINE_DEMO_ROOT),
        QCoreApplication::applicationDirPath(),
    };
    for (const QString& root : roots) {
        if (QFileInfo(QDir(root).filePath(QStringLiteral("models"))).isDir()) {
            return true;
        }
    }
    return false;
}

LlamaSession::LlamaSession(QObject* parent) : QObject(parent) {
    process_ = new QProcess(this);
    network_ = new QNetworkAccessManager(this);
    // Локальный порт. Системный прокси и автопоиск WPAD сюда не пускаем: иначе даже
    // запрос на 127.0.0.1 уходит в интернет.
    network_->setProxy(QNetworkProxy(QNetworkProxy::NoProxy));
    base_url_ = QStringLiteral("http://127.0.0.1:%1").arg(port_);
    connect(process_, &QProcess::readyReadStandardError, this,
            [this] { append_log(process_->readAllStandardError()); });
    connect(process_, &QProcess::readyReadStandardOutput, this,
            [this] { append_log(process_->readAllStandardOutput()); });
    connect(process_, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (stopping_ || restarting_ || reported_ || error != QProcess::FailedToStart) {
            return;
        }
        report(QStringLiteral("Не удалось запустить llama-server.\n") + log_tail());
    });
}

LlamaSession::~LlamaSession() {
    stopping_ = true;
    cancel();
    if (owned_ && process_ != nullptr && process_->state() != QProcess::NotRunning) {
        process_->kill();
        process_->waitForFinished(1500);
    }
    release_job();
}

void LlamaSession::setRuntime(const QString& server_exe, const QString& model_path) {
    server_exe_ = server_exe;
    model_path_ = model_path;
}

void LlamaSession::append_log(const QByteArray& chunk) {
    log_.append(chunk);
    if (log_.size() > 8000) {
        log_ = log_.right(8000);
    }
}

QString LlamaSession::log_tail() const {
    const QString text = QString::fromUtf8(log_);
    return text.size() <= 1200 ? text : text.right(1200);
}

void LlamaSession::report(const QString& message) {
    if (stopping_ || reported_) {
        return;
    }
    reported_ = true;
    starting_ = false;
    emit failed(message);
}

void LlamaSession::release_job() noexcept {
    if (job_ == nullptr) {
        return;
    }
    CloseHandle(static_cast<HANDLE>(job_));
    job_ = nullptr;
}

void LlamaSession::attach_job() {
    if (process_->processId() == 0) {
        return;
    }
    if (job_ == nullptr) {
        HANDLE created = CreateJobObjectW(nullptr, nullptr);
        if (created == nullptr) {
            return;
        }
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION info{};
        info.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
        if (!SetInformationJobObject(created, JobObjectExtendedLimitInformation, &info, sizeof(info))) {
            CloseHandle(created);
            return;
        }
        job_ = created;
    }
    HANDLE child = OpenProcess(PROCESS_SET_QUOTA | PROCESS_TERMINATE, FALSE, static_cast<DWORD>(process_->processId()));
    if (child == nullptr) {
        return;
    }
    AssignProcessToJobObject(static_cast<HANDLE>(job_), child);
    CloseHandle(child);
}

void LlamaSession::ensureStarted() {
    if (ready_ || starting_ || stopping_) {
        return;
    }
    if (!QFileInfo::exists(server_exe_) || !QFileInfo::exists(model_path_)) {
        report(QStringLiteral("Не найдены llama-server или файл модели."));
        return;
    }
    reported_ = false;
    starting_ = true;
    ++token_;
    load_deadline_ms_ = QDateTime::currentMSecsSinceEpoch() + LOAD_BUDGET_MS;
    probe(token_);
}

void LlamaSession::spawn(int gpu_layers) {
    if (stopping_ || reported_) {
        return;
    }
    ++token_;
    const int token   = token_;
    gpu_layers_       = gpu_layers;
    owned_            = true;
    load_deadline_ms_ = QDateTime::currentMSecsSinceEpoch() + LOAD_BUDGET_MS;
    if (process_->state() != QProcess::NotRunning) {
        restarting_ = true;
        process_->kill();
        process_->waitForFinished(2000);
        restarting_ = false;
    }
    log_.clear();
    const QString directory         = QFileInfo(server_exe_).absolutePath();
    QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
    environment.insert(QStringLiteral("PATH"),
                       directory + QStringLiteral(";") + environment.value(QStringLiteral("PATH")));
    environment.insert(QStringLiteral("LLAMA_ARG_OFFLINE"), QStringLiteral("1"));
    const QStringList proxy_keys{
        QStringLiteral("HTTP_PROXY"), QStringLiteral("HTTPS_PROXY"), QStringLiteral("ALL_PROXY"),
        QStringLiteral("http_proxy"), QStringLiteral("https_proxy"), QStringLiteral("all_proxy"),
    };
    for (const QString& key : proxy_keys) {
        environment.remove(key);
    }
    process_->setProcessEnvironment(environment);
    process_->setWorkingDirectory(directory);
    process_->setProgram(server_exe_);
    QStringList arguments{
        QStringLiteral("-m"),         model_path_,
        QStringLiteral("--host"),     QStringLiteral("127.0.0.1"),
        QStringLiteral("--port"),     QString::number(port_),
        QStringLiteral("-c"),         QStringLiteral("8192"),
        QStringLiteral("-t"),         QStringLiteral("4"),
        QStringLiteral("-ngl"),       QString::number(gpu_layers),
        QStringLiteral("--jinja"),    QStringLiteral("--reasoning"),
        QStringLiteral("on"),         QStringLiteral("--reasoning-format"),
        QStringLiteral("deepseek"),   QStringLiteral("--offline"),
        QStringLiteral("--no-webui"), QStringLiteral("-np"),
        QStringLiteral("1"),
    };
    const QString root          = QString::fromUtf8(UNDINE_DEMO_ROOT);
    const QString chat_template = QDir(root).filePath(QStringLiteral("data/deepseek-r1-chat.jinja"));
    if (QFileInfo::exists(chat_template)) {
        arguments << QStringLiteral("--chat-template-file") << chat_template;
    }
    const QString lora = QDir(root).filePath(QStringLiteral("models/undine-lora.gguf"));
    if (QFileInfo::exists(lora)) {
        arguments << QStringLiteral("--lora") << lora;
    }
    process_->setArguments(arguments);
    process_->setCreateProcessArgumentsModifier([](QProcess::CreateProcessArguments* args) {
        args->flags |= CREATE_NO_WINDOW;
        if (args->startupInfo != nullptr) {
            args->startupInfo->dwFlags |= STARTF_USESHOWWINDOW;
            args->startupInfo->wShowWindow = SW_HIDE;
        }
    });
    process_->start();
    process_->waitForStarted(5000);
    attach_job();
    QTimer::singleShot(PROBE_PAUSE_MS, this, [this, token] { probe(token); });
}

void LlamaSession::probe(int token) {
    if (stopping_ || reported_ || token != token_) {
        return;
    }
    if (QDateTime::currentMSecsSinceEpoch() > load_deadline_ms_) {
        report(QStringLiteral("Модель не загрузилась за 3 минуты.\n") + log_tail());
        return;
    }
    QNetworkRequest request{QUrl(base_url_ + QStringLiteral("/health"))};
    request.setTransferTimeout(1500);
    QNetworkReply* reply = network_->get(request);
    connect(reply, &QNetworkReply::finished, this, [this, reply, token] {
        reply->deleteLater();
        if (stopping_ || reported_ || token != token_) {
            return;
        }
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        QByteArray body;
        if (reply->isReadable()) {
            body = reply->readAll();
        }
        if (status == 200 && body.contains("\"ok\"")) {
            ready_    = true;
            starting_ = false;
            emit readyChanged(true);
            return;
        }
        if (process_->state() != QProcess::NotRunning) {
            QTimer::singleShot(PROBE_PAUSE_MS, this, [this, token] { probe(token); });
            return;
        }
        if (!owned_) {
            spawn(99);
            return;
        }
        if (gpu_layers_ > 0) {
            spawn(0);
            return;
        }
        report(QStringLiteral("Сервер модели остановился.\n") + log_tail());
    });
}
