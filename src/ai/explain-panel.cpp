// Created by Vadim on 19.10.2026.

#include "ai/explain-panel.hpp"

#include "ai/chat-view.hpp"
#include "ai/llama-session.hpp"
#include "ai/water-tools.hpp"

#include <algorithm>

#include <QEvent>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QVBoxLayout>

ExplainPanel::ExplainPanel(QWidget* parent) : QWidget(parent) {
    setObjectName(QStringLiteral("chatRoot"));
    session_ = new LlamaSession(this);

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(8, 8, 8, 8);
    layout->setSpacing(8);

    auto* header = new QHBoxLayout();
    header->setSpacing(8);
    fresh_ = new QPushButton(QStringLiteral("Очистить"), this);
    fresh_->setObjectName(QStringLiteral("newChat"));
    fresh_->setCursor(Qt::PointingHandCursor);
    header->addStretch(1);
    header->addWidget(fresh_);
    layout->addLayout(header);

    transcript_ = new ChatTranscript(this);
    layout->addWidget(transcript_, 1);

    auto* composer = new QWidget(this);
    composer->setObjectName(QStringLiteral("composer"));
    auto* row = new QHBoxLayout(composer);
    row->setContentsMargins(14, 8, 8, 8);
    row->setSpacing(8);
    question_ = new QPlainTextEdit(composer);
    question_->setObjectName(QStringLiteral("composerEdit"));
    question_->setFixedHeight(44);
    question_->setPlaceholderText(QStringLiteral("Спросите про воду и пар"));
    question_->installEventFilter(this);
    ask_ = new QPushButton(QStringLiteral("↑"), composer);
    ask_->setObjectName(QStringLiteral("sendBtn"));
    ask_->setCursor(Qt::PointingHandCursor);
    ask_->setToolTip(QStringLiteral("Отправить"));
    row->addWidget(question_, 1);
    row->addWidget(ask_, 0, Qt::AlignBottom);
    layout->addWidget(composer);

    state_ = new QLabel(this);
    state_->setObjectName(QStringLiteral("muted"));
    state_->setWordWrap(true);
    state_->hide();
    layout->addWidget(state_);

    connect(fresh_, &QPushButton::clicked, this, [this] { clear_chat(); });
    connect(ask_, &QPushButton::clicked, this, [this] { submit(); });
    connect(question_, &QPlainTextEdit::textChanged, this, [this] {
        const int height = std::clamp(int(question_->document()->size().height()) + 16, 44, 140);
        question_->setFixedHeight(height);
    });
    connect(session_, &LlamaSession::turnReady, this, [this](const QJsonObject& message) { on_turn(message); });
    connect(session_, &LlamaSession::failed, this, [this](const QString& message) {
        if (ignore_turn_) {
            return;
        }
        pending_ = false;
        const QString brief = message.trimmed().left(240);
        show_error(brief.isEmpty() ? QStringLiteral("Модель не ответила.") : brief);
    });
    connect(session_, &LlamaSession::readyChanged, this, [this](bool ready) {
        if (!ready || !pending_ || ignore_turn_) {
            return;
        }
        pending_ = false;
        transcript_->setThought(QStringLiteral("Разбираю вопрос."));
        request();
    });
}

bool ExplainPanel::eventFilter(QObject* watched, QEvent* event) {
    if (watched == question_ && event->type() == QEvent::KeyPress) {
        const auto* key = static_cast<const QKeyEvent*>(event);
        if ((key->key() == Qt::Key_Return || key->key() == Qt::Key_Enter) &&
            !(key->modifiers() & Qt::ShiftModifier)) {
            submit();
            return true;
        }
    }
    return QWidget::eventFilter(watched, event);
}

void ExplainPanel::show_error(const QString& text) {
    state_->setText(text);
    state_->show();
}

void ExplainPanel::start() {
    const LlamaRuntime runtime = locate_llama_runtime();
    if (runtime.server.isEmpty() || runtime.model.isEmpty()) {
        missing_model_ = true;
        ask_->setEnabled(false);
        show_error(QStringLiteral(
            "Нет локальной модели. Ожидаются tools/llama/llama-server.exe и "
            "models/qwen2.5-3b-instruct-q4_k_m.gguf рядом с исходниками программы."));
        return;
    }
    session_->setRuntime(runtime.server, runtime.model);
    session_->ensureStarted();
}

void ExplainPanel::clear_chat() {
    ignore_turn_ = true;
    pending_     = false;
    session_->cancel();
    agent_.clear();
    transcript_->clearLog();
    question_->clear();
    question_->setFixedHeight(44);
    if (!missing_model_) {
        state_->clear();
        state_->hide();
    }
}

void ExplainPanel::request() {
    agent_.trimHistory();
    session_->complete(agent_.messages(), explain::tool_schemas());
}

void ExplainPanel::submit() {
    const QString question = question_->toPlainText().trimmed().left(2000);
    if (question.isEmpty() || pending_) {
        return;
    }
    ignore_turn_ = false;
    if (!missing_model_) {
        state_->hide();
    }
    question_->clear();
    question_->setFixedHeight(44);
    transcript_->appendUser(question);
    agent_.ask(question);
    if (!session_->isReady()) {
        pending_ = true;
        transcript_->setThought(QStringLiteral("Загружаю модель…"));
        session_->ensureStarted();
        return;
    }
    transcript_->setThought(QStringLiteral("Разбираю вопрос."));
    request();
}

void ExplainPanel::on_turn(const QJsonObject& message) {
    if (ignore_turn_) {
        return;
    }
    const explain::AgentStep step = agent_.take(message);
    if (step.callModel) {
        QString thought = agent_.thought().trimmed();
        if (thought.isEmpty()) {
            thought = step.status.trimmed();
        }
        if (thought.isEmpty()) {
            thought = QStringLiteral("Разбираю вопрос.");
        }
        transcript_->setThought(thought);
        request();
        return;
    }
    if (!agent_.thought().trimmed().isEmpty()) {
        transcript_->setThought(agent_.thought());
    }
    const QString text = step.answer.isEmpty()
                             ? QStringLiteral("Не получилось сформулировать ответ. Спросите ещё раз.")
                             : step.answer;
    transcript_->appendAssistant(text);
    if (!missing_model_) {
        state_->hide();
    }
}
