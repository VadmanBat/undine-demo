#pragma once
// Created by Vadim on 22.10.2026.

#include "ai/agent/agent-session.hpp"

#include <QList>
#include <QString>

namespace explain::exam {
enum Flag {
    Error    = 1,
    Refuse   = 2,
    Chain    = 4,
    Critical = 8,
};

struct Item {
    const char* id;
    explain::Profile profile;
    const char* question;
    const char* need;
    const char* gold_tool;
    const char* gold_json;
    const char* fields;
    int flags;
};

[[nodiscard]] const Item* exam_items(int& count);
[[nodiscard]] QList<double> scan_numbers(const QString& text);
[[nodiscard]] QString score_item(const Item& item, const AgentSession& agent, const QString& answer);
}
