#pragma once
// Created by Vadim on 19.10.2026.

#include <QJsonObject>
#include <QString>

namespace explain {
[[nodiscard]] QJsonObject formula_tool_schema();
[[nodiscard]] QString run_formula(const QJsonObject& arguments);
}
