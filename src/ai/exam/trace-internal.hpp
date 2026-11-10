// Created by Vadim on 22.10.2026.
#pragma once

#include "ai/reference/water-chapter.hpp"

#include <initializer_list>
#include <QJsonArray>
#include <QJsonObject>
#include <QList>
#include <QString>
#include <utility>

namespace explain::trace {
struct Field {
    const char* key;
    const char* label;
};

struct Step {
    QString name;
    QJsonObject args;
};

[[nodiscard]] QString comma_num(const QString& text);
[[nodiscard]] QJsonObject parsed(const QString& body);
[[nodiscard]] QJsonObject num(std::initializer_list<std::pair<const char*, double>> values);
[[nodiscard]] QString mpa_text(double pressure);
[[nodiscard]] bool append_trace(QJsonArray& rows, explain::Profile profile, const QString& question,
                                const QList<Step>& steps, const Field* fields, int field_count, bool expect_error,
                                const QString& preface = {});
[[nodiscard]] int append_state_cases(QJsonArray& rows);
[[nodiscard]] int append_study_cases(QJsonArray& rows);
}
