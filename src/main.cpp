#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include "ai/exam/ai-exam.hpp"
#include "ai/exam/trace-export.hpp"
#include "ai/model/llama-session.hpp"
#include "ai/tools/water-tools.hpp"
#include "app/window/main-window.hpp"

#include <cstdio>
#include <iostream>
#include <QApplication>
#include <QCoreApplication>
#include <QFile>
#include <QIcon>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLibraryInfo>
#include <QLocale>
#include <QTranslator>
#include <string>

namespace {
// Оконная подсистема не создаёт консоль. Если stdout уже труба или файл, его не трогаем.
// Иначе пишем в консоль процесса, из которого запустили команду.
[[nodiscard]] bool std_handle_ready(DWORD kind) noexcept {
    const HANDLE handle = GetStdHandle(kind);
    if (handle == nullptr || handle == INVALID_HANDLE_VALUE) {
        return false;
    }
    return GetFileType(handle) != FILE_TYPE_UNKNOWN;
}

void bind_parent_console() {
    if (std_handle_ready(STD_OUTPUT_HANDLE)) {
        return;
    }
    if (AttachConsole(ATTACH_PARENT_PROCESS) == 0) {
        return;
    }
    FILE* reopened = nullptr;
    freopen_s(&reopened, "CONOUT$", "w", stdout);
    freopen_s(&reopened, "CONOUT$", "w", stderr);
    if (!std_handle_ready(STD_INPUT_HANDLE)) {
        freopen_s(&reopened, "CONIN$", "r", stdin);
    }
    std::cout.clear();
    std::cerr.clear();
    std::cin.clear();
}
}

int main(int argc, char* argv[]) {
    if (argc > 1) {
        bind_parent_console();
    }
    if (argc > 1 && std::string(argv[1]) == "--export-traces") {
        QCoreApplication application(argc, argv);
        const QString path =
            argc > 2 ? QString::fromLocal8Bit(argv[2]) : QString::fromUtf8(UNDINE_DEMO_ROOT "/data/agent-traces.jsonl");
        return export_agent_traces(path);
    }
    if (argc > 1 && std::string(argv[1]) == "--dump-tools") {
        QCoreApplication application(argc, argv);
        const QString path =
            argc > 2 ? QString::fromLocal8Bit(argv[2]) : QString::fromUtf8(UNDINE_DEMO_ROOT "/data/agent-tools.json");
        QFile file(path);
        if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
            return 1;
        }
        file.write(QJsonDocument(explain::tool_schemas()).toJson(QJsonDocument::Compact));
        return 0;
    }
    if (argc > 1 && std::string(argv[1]) == "--run-tools") {
        QCoreApplication application(argc, argv);
        std::ios::sync_with_stdio(false);
        std::string line;
        while (std::getline(std::cin, line)) {
            if (line.empty()) {
                continue;
            }
            const QJsonObject object = QJsonDocument::fromJson(QByteArray::fromStdString(line)).object();
            const QByteArray result  = explain::run_tool(object.value(QStringLiteral("name")).toString(),
                                                         object.value(QStringLiteral("arguments")).toObject())
                                          .toUtf8();
            std::cout.write(result.constData(), static_cast<std::streamsize>(result.size()));
            std::cout << '\n' << std::flush;
        }
        return 0;
    }
    if (argc > 1 && std::string(argv[1]) == "--explain-smoke") {
        return run_explain_smoke(argc, argv);
    }
    if (argc > 1 && std::string(argv[1]) == "--ai-exam") {
        return run_ai_exam(argc, argv);
    }
    const bool self_check = argc > 1 && std::string(argv[1]) == "--self-check";
    if (self_check) {
        qputenv("QT_QPA_PLATFORM", QByteArray("offscreen"));
    }
    QApplication application(argc, argv);
    QLocale russian(QLocale::Russian, QLocale::Russia);
    russian.setNumberOptions(QLocale::RejectGroupSeparator);
    QLocale::setDefault(russian);
    QTranslator qt_translator;
    if (qt_translator.load(russian, QStringLiteral("qtbase"), QStringLiteral("_"),
                           QLibraryInfo::path(QLibraryInfo::TranslationsPath))) {
        QApplication::installTranslator(&qt_translator);
    }
    QApplication::setStyle("Fusion");
    QApplication::setWindowIcon(QIcon(QStringLiteral(":/icons/undine.png")));
    MainWindow window;
    if (self_check) {
        const bool ok = window.selfCheck();
        std::cout << (ok ? "self-check ok\n" : "self-check failed\n");
        return ok ? 0 : 1;
    }
    window.show();
    window.startExplain();
    return QApplication::exec();
}
