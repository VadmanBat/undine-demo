// Created by Vadim on 22.10.2026.

#include "ai/exam/trace-export.hpp"

#include "ai/exam/trace-internal.hpp"
#include "ai/tools/water-tools.hpp"

#include <iostream>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

int export_agent_traces(const QString& path) {
    QJsonObject lookup_args;
    lookup_args.insert(QStringLiteral("query"), QStringLiteral("энтальпия"));
    const QJsonObject enthalpy = explain::trace::parsed(explain::run_tool(QStringLiteral("lookup"), lookup_args));
    const QJsonArray cards     = enthalpy.value(QStringLiteral("cards")).toArray();
    if (cards.isEmpty() ||
        !cards.at(0).toObject().value(QStringLiteral("body")).toString().contains(QStringLiteral("энтальп"))) {
        std::cerr << "lookup enthalpy missed\n";
        return 1;
    }

    QJsonArray rows;
    const int failed = explain::trace::append_state_cases(rows) + explain::trace::append_study_cases(rows);
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        std::cerr << "cannot write " << path.toStdString() << "\n";
        return 1;
    }
    for (const QJsonValue& row : rows) {
        file.write(QJsonDocument(row.toObject()).toJson(QJsonDocument::Compact));
        file.write("\n");
    }
    file.close();

    const QString tools_path = QFileInfo(path).dir().filePath(QStringLiteral("agent-tools.json"));
    QFile tools_file(tools_path);
    if (!tools_file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        std::cerr << "cannot write tools\n";
        return 1;
    }
    tools_file.write(QJsonDocument(explain::tool_schemas()).toJson(QJsonDocument::Compact));
    tools_file.close();

    std::cout << "traces " << rows.size() << " failed " << failed << "\n" << path.toStdString() << "\n";
    return failed == 0 && rows.size() >= 40 ? 0 : 1;
}
