// Created by Vadim on 22.10.2026.

#include "ai/agent/agent-session.hpp"

#include "ai/agent/agent-detail.hpp"
#include "ai/tools/water-tools.hpp"

#include <algorithm>
#include <cmath>
#include <QJsonDocument>
#include <QRegularExpression>

namespace explain {
using namespace detail;

void AgentSession::reset_flags() {
    tool_used_       = false;
    isentropic_used_ = false;
    isobaric_used_   = false;
    formula_used_    = false;
    lookup_used_     = false;
    nudged_          = false;
    ground_nudged_   = false;
    card_nudged_     = false;
    empty_nudged_    = false;
    error_nudged_    = false;
    args_nudged_     = false;
    id_nudged_       = false;
    chain_nudged_    = false;
    route_nudged_    = false;
    cap_nudged_      = false;
    quote_nudged_    = false;
    crit_nudged_     = false;
    chain_left_      = 2;
    first_frozen_    = false;
    rounds_          = 0;
    question_.clear();
    thought_.clear();
    tool_text_.clear();
    tools_.clear();
    tools_before_nudge_.clear();
}

void AgentSession::freeze_first() {
    if (first_frozen_) {
        return;
    }
    tools_before_nudge_ = tools_;
    first_frozen_       = true;
}

void AgentSession::push_assistant(const QString& text) {
    QJsonObject missed;
    missed.insert(QStringLiteral("role"), QStringLiteral("assistant"));
    missed.insert(QStringLiteral("content"), text.isEmpty() ? QStringLiteral("нет числа") : text);
    messages_.append(missed);
}

void AgentSession::push_user(const QString& text) {
    QJsonObject nudge;
    nudge.insert(QStringLiteral("role"), QStringLiteral("user"));
    nudge.insert(QStringLiteral("content"), text);
    messages_.append(nudge);
}

void AgentSession::nudge(const QString& seen, const QString& prompt) {
    freeze_first();
    nudged_ = true;
    push_assistant(seen);
    push_user(prompt);
}

void AgentSession::clear() {
    messages_ = QJsonArray();
    reset_flags();
}

void AgentSession::trimHistory() {
    if (messages_.size() <= 28) {
        return;
    }
    const int extra = messages_.size() - 20;
    for (int index = 0; index < extra; ++index) {
        messages_.removeAt(1);
    }
}

void AgentSession::ask(const QString& question) {
    question_ = question.trimmed().left(2000);
    if (messages_.isEmpty()) {
        QJsonObject system;
        system.insert(QStringLiteral("role"), QStringLiteral("system"));
        system.insert(QStringLiteral("content"), system_text(profile_));
        messages_.append(system);
    }
    QJsonObject user;
    user.insert(QStringLiteral("role"), QStringLiteral("user"));
    user.insert(QStringLiteral("content"), question_);
    messages_.append(user);
    tool_used_       = false;
    isentropic_used_ = false;
    isobaric_used_   = false;
    formula_used_    = false;
    lookup_used_     = false;
    nudged_          = false;
    ground_nudged_   = false;
    card_nudged_     = false;
    empty_nudged_    = false;
    error_nudged_    = false;
    args_nudged_     = false;
    id_nudged_       = false;
    chain_nudged_    = false;
    route_nudged_    = false;
    cap_nudged_      = false;
    quote_nudged_    = false;
    crit_nudged_     = false;
    chain_left_      = 2;
    first_frozen_    = false;
    rounds_          = 0;
    thought_.clear();
    tool_text_.clear();
    tools_.clear();
    tools_before_nudge_.clear();
}

AgentStep AgentSession::take(const QJsonObject& message) {
    const QString reasoning = message.value(QStringLiteral("reasoning_content")).toString().trimmed();
    if (!reasoning.isEmpty()) {
        thought_.append(reasoning);
        thought_.append(QLatin1Char('\n'));
    }
    QJsonArray calls      = tool_calls_from(message);
    const QString lower_q = question_.toLower();
    const bool named_task =
        lower_q.contains(QString::fromUtf8("найди")) || lower_q.contains(QString::fromUtf8("вычисли")) ||
        lower_q.contains(QString::fromUtf8("посчитай")) || lower_q.contains(QString::fromUtf8("посчитать")) ||
        lower_q.contains(QString::fromUtf8("сколько")) || lower_q.contains(QString::fromUtf8("определи"));
    const bool theory_only = asks_theory(question_) && !named_task;
    if (theory_only) {
        QJsonArray kept;
        for (const QJsonValue& value : calls) {
            const QString name =
                value.toObject().value(QStringLiteral("function")).toObject().value(QStringLiteral("name")).toString();
            if (name == QStringLiteral("lookup")) {
                kept.append(value);
            }
        }
        calls = kept;
    }
    if (asks_scope(question_) && !lookup_used_ && !calls.isEmpty()) {
        bool has_lookup = false;
        for (const QJsonValue& value : calls) {
            const QString name =
                value.toObject().value(QStringLiteral("function")).toObject().value(QStringLiteral("name")).toString();
            if (name == QStringLiteral("lookup")) {
                has_lookup = true;
            }
        }
        if (!has_lookup && !nudged_) {
            nudge(QStringLiteral("нет отказа"), QStringLiteral("Вызови lookup про границу каталога и скажи, что расчёт "
                                                               "пучка сюда не входит и его нельзя заменить. "
                                                               "formula не вызывай."));
            AgentStep step;
            step.callModel = true;
            step.status    = QStringLiteral("Смотрю границу каталога…");
            return step;
        }
    }
    if (calls.size() > 2) {
        QJsonArray kept;
        kept.append(calls.at(0));
        kept.append(calls.at(1));
        calls = kept;
    }
    if (!calls.isEmpty()) {
        return take_calls(message, calls);
    }
    return take_answer(message, theory_only);
}
}
