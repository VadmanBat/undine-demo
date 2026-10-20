#pragma once
// Created by Vadim on 19.10.2026.

#include <QJsonArray>
#include <QJsonObject>
#include <QString>

namespace explain {
[[nodiscard]] QJsonArray tool_schemas();
[[nodiscard]] QJsonArray tool_calls_from(const QJsonObject& message);
[[nodiscard]] QJsonObject assistant_message(const QJsonObject& message, const QJsonArray& calls);
[[nodiscard]] QJsonObject arguments_of(const QJsonObject& call);
[[nodiscard]] QString run_tool(const QString& name, const QJsonObject& arguments);
}
