// Created by Vadim on 19.10.2026.
#pragma once

#include "ai/agent/agent-session.hpp"

#include <QJsonObject>
#include <QWidget>

class ChatTranscript;
class LlamaSession;
class QLabel;
class QPlainTextEdit;
class QPushButton;

class ExplainPanel : public QWidget {
    Q_OBJECT

    bool pending_       = false;
    bool ignore_turn_   = false;
    bool missing_model_ = false;
    explain::AgentSession agent_;
    LlamaSession* session_      = nullptr;
    ChatTranscript* transcript_ = nullptr;
    QPlainTextEdit* question_   = nullptr;
    QPushButton* ask_           = nullptr;
    QPushButton* fresh_         = nullptr;
    QLabel* state_              = nullptr;

    void submit();
    void request();
    void on_turn(const QJsonObject& message);
    void clear_chat();
    void show_error(const QString& text);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

public:
    explicit ExplainPanel(QWidget* parent = nullptr);

    void start();
};
