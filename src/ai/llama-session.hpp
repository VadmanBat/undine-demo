#pragma once
// Created by Vadim on 19.10.2026.

#include <QJsonArray>
#include <QJsonObject>
#include <QObject>
#include <QString>

class QNetworkAccessManager;
class QNetworkReply;
class QProcess;

struct LlamaRuntime {
    QString server;
    QString model;
};

[[nodiscard]] LlamaRuntime locate_llama_runtime();
[[nodiscard]] bool models_directory_present();
int run_explain_smoke(int argc, char** argv);

class LlamaSession : public QObject {
    Q_OBJECT

    bool ready_                     = false;
    bool starting_                  = false;
    bool owned_                     = false;
    bool reported_                  = false;
    bool stopping_                  = false;
    bool restarting_                = false;
    int port_                       = 17831;
    int token_                      = 0;
    int gpu_layers_                 = -1;
    qint64 load_deadline_ms_        = 0;
    QProcess* process_              = nullptr;
    QNetworkAccessManager* network_ = nullptr;
    QNetworkReply* reply_           = nullptr;
    void* job_                      = nullptr;
    QString server_exe_;
    QString model_path_;
    QString base_url_;
    QByteArray log_;

    void spawn(int gpu_layers);
    void probe(int token);
    void take_turn(int token);
    void report(const QString& message);
    void append_log(const QByteArray& chunk);
    void attach_job();
    void release_job() noexcept;
    [[nodiscard]] QString log_tail() const;

public:
    explicit LlamaSession(QObject* parent = nullptr);
    ~LlamaSession() override;

    void setRuntime(const QString& server_exe, const QString& model_path);

    [[nodiscard]] bool isReady() const noexcept { return ready_; }
    [[nodiscard]] int gpuLayers() const noexcept { return gpu_layers_; }
    [[nodiscard]] bool usesGpu() const noexcept { return gpu_layers_ > 0; }

    void ensureStarted();
    void complete(const QJsonArray& messages, const QJsonArray& tools);
    void cancel();

signals:
    void readyChanged(bool ready);
    void turnReady(const QJsonObject& message);
    void failed(const QString& message);
};
