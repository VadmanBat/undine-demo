#pragma once
// Created by Vadim on 19.10.2026.

#include "ai/reference/water-chapter.hpp"

#include <QJsonArray>
#include <QJsonObject>
#include <QString>
#include <QStringList>

namespace explain {
struct AgentStep {
    bool callModel = false;
    QString status;
    QString answer;
};

[[nodiscard]] bool answer_is_grounded(const QString& answer, const QString& tools, const QString& question);
[[nodiscard]] bool card_is_retold(const QString& answer, const QString& tools, const QString& question);

class AgentSession {
    bool tool_used_       = false;
    bool isentropic_used_ = false;
    bool isobaric_used_   = false;
    bool formula_used_    = false;
    bool lookup_used_     = false;
    bool nudged_          = false;
    bool ground_nudged_   = false;
    bool card_nudged_     = false;
    bool empty_nudged_    = false;
    bool error_nudged_    = false;
    bool args_nudged_     = false;
    bool id_nudged_       = false;
    bool chain_nudged_    = false;
    bool route_nudged_    = false;
    bool cap_nudged_      = false;
    bool quote_nudged_    = false;
    bool crit_nudged_     = false;
    int chain_left_       = 2;
    bool first_frozen_    = false;
    int rounds_           = 0;
    Profile profile_      = Profile::Solver;
    QJsonArray messages_;
    QString question_;
    QString thought_;
    QString tool_text_;
    QStringList tools_;
    QStringList tools_before_nudge_;

    void reset_flags();
    void freeze_first();
    void push_assistant(const QString& text);
    void push_user(const QString& text);
    void nudge(const QString& seen, const QString& prompt);
    [[nodiscard]] AgentStep take_calls(const QJsonObject& message, QJsonArray calls);
    [[nodiscard]] AgentStep take_answer(const QJsonObject& message, bool theory_only);

public:
    void setProfile(Profile profile) noexcept { profile_ = profile; }
    void clear();
    void ask(const QString& question);
    void trimHistory();

    [[nodiscard]] Profile profile() const noexcept { return profile_; }
    [[nodiscard]] bool assisted() const noexcept {
        return nudged_ || ground_nudged_ || card_nudged_ || empty_nudged_ || error_nudged_ || args_nudged_ ||
               id_nudged_ || chain_nudged_ || route_nudged_ || cap_nudged_ || quote_nudged_ || crit_nudged_;
    }
    [[nodiscard]] bool lookupUsed() const noexcept { return lookup_used_; }
    [[nodiscard]] const QJsonArray& messages() const noexcept { return messages_; }
    [[nodiscard]] const QStringList& tools() const noexcept { return tools_; }
    [[nodiscard]] const QStringList& toolsBeforeNudge() const noexcept { return tools_before_nudge_; }
    [[nodiscard]] const QString& toolText() const noexcept { return tool_text_; }
    [[nodiscard]] const QString& question() const noexcept { return question_; }
    [[nodiscard]] const QString& thought() const noexcept { return thought_; }

    [[nodiscard]] AgentStep take(const QJsonObject& message);
};
}
