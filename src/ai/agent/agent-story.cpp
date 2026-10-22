// Created by Vadim on 22.10.2026.

#include "ai/agent/agent-detail.hpp"

#include <algorithm>
#include <cmath>
#include <QJsonDocument>
#include <QRegularExpression>

namespace explain::detail {
QString tool_title(const QString& name, const QJsonObject& object) {
    if (name == QLatin1String("sat_p")) {
        return QStringLiteral("Линия насыщения по заданному давлению");
    }
    if (name == QLatin1String("sat_t")) {
        return QStringLiteral("Линия насыщения по заданной температуре");
    }
    if (name == QLatin1String("props_pt")) {
        return QStringLiteral("Состояние по давлению и температуре");
    }
    if (name == QLatin1String("props_ph")) {
        return QStringLiteral("Состояние по давлению и энтальпии");
    }
    if (name == QLatin1String("props_ps")) {
        return QStringLiteral("Состояние по давлению и энтропии");
    }
    if (name == QLatin1String("props_hs")) {
        return QStringLiteral("Состояние по энтальпии и энтропии");
    }
    if (name == QLatin1String("props_px")) {
        return QStringLiteral("Влажный пар по давлению и сухости");
    }
    if (name == QLatin1String("props_tx")) {
        return QStringLiteral("Влажный пар по температуре и сухости");
    }
    if (name == QLatin1String("isentropic_px")) {
        return QStringLiteral("Изоэнтропное расширение");
    }
    if (name == QLatin1String("isobaric_heat")) {
        return QStringLiteral("Изобарный нагрев в цилиндре");
    }
    if (name == QLatin1String("formula")) {
        return formula_title(object.value(QStringLiteral("id")).toString());
    }
    return {};
}

QString object_story(const QString& name, const QJsonObject& object) {
    if (object.contains(QStringLiteral("cards"))) {
        return {};
    }
    const QString error = object.value(QStringLiteral("error")).toString();
    if (!error.isEmpty()) {
        return error;
    }
    const char* keys[] = {"phase",     "phase2",      "T_C",      "p_MPa",    "p2_MPa",         "x",
                          "x2",        "h1_kJ_kg",    "h_kJ_kg",  "h2_kJ_kg", "h_liquid_kJ_kg", "h_vapor_kJ_kg",
                          "s_kJ_kgK",  "rho_kg_m3",   "v1_m3_kg", "l_kJ_kg",  "Q_kJ",           "dU_kJ",
                          "L_kJ",      "alpha_W_m2K", "q_W_m2",   "dp_Pa",    "lambda_darcy",   "Re",
                          "P_over_P0", "N_W",         "LMTD_K",   "alpha",    "dT_K",           "Q_W",
                          "d_h_m"};
    QStringList parts;
    for (const char* key : keys) {
        const QString token = json_num(object.value(QLatin1String(key)));
        if (token.isEmpty()) {
            continue;
        }
        const QString phrase = field_phrase(key, token);
        if (!phrase.isEmpty()) {
            parts.append(phrase);
        }
        if (parts.size() >= 6) {
            break;
        }
    }
    if (parts.isEmpty()) {
        return {};
    }
    const QString title = tool_title(name, object);
    QString line        = parts.join(QStringLiteral(", "));
    line[0]             = line.at(0).toUpper();
    if (!title.isEmpty()) {
        return title + QStringLiteral(". ") + line + QLatin1Char('.');
    }
    return line + QLatin1Char('.');
}

QStringList top_objects(const QString& tools) {
    QStringList objects;
    int depth      = 0;
    int start      = -1;
    bool in_string = false;
    bool escape    = false;
    for (int index = 0; index < tools.size(); ++index) {
        const QChar ch = tools.at(index);
        if (in_string) {
            if (escape) {
                escape = false;
                continue;
            }
            if (ch == QLatin1Char('\\')) {
                escape = true;
                continue;
            }
            if (ch == QLatin1Char('"')) {
                in_string = false;
            }
            continue;
        }
        if (ch == QLatin1Char('"')) {
            in_string = true;
            continue;
        }
        if (ch == QLatin1Char('{')) {
            if (depth == 0) {
                start = index;
            }
            ++depth;
            continue;
        }
        if (ch == QLatin1Char('}') && depth > 0) {
            --depth;
            if (depth == 0 && start >= 0) {
                objects.append(tools.mid(start, index - start + 1));
                start = -1;
            }
        }
    }
    return objects;
}

QString written_solution(const QStringList& names, const QString& tools) {
    const QStringList objects = top_objects(tools);
    QStringList lines;
    for (int index = 0; index < objects.size(); ++index) {
        const QJsonObject object = QJsonDocument::fromJson(objects.at(index).toUtf8()).object();
        const QString name       = index < names.size() ? names.at(index) : QString();
        const QString line       = object_story(name, object);
        if (!line.isEmpty()) {
            lines.append(line);
        }
    }
    return lines.join(QStringLiteral("\n"));
}

QString thought_line(const QString& name, const QJsonObject& args) {
    const auto num = [](const QJsonValue& value) {
        const QString token = json_num(value);
        return token.isEmpty() ? QString() : show_num(token);
    };
    if (name == QLatin1String("sat_p")) {
        const QString pressure = num(args.value(QStringLiteral("p_MPa")));
        return pressure.isEmpty() ? QStringLiteral("Смотрю температуру кипения.")
                                  : QStringLiteral("Смотрю температуру кипения при %1 МПа.").arg(pressure);
    }
    if (name == QLatin1String("sat_t")) {
        const QString temperature = num(args.value(QStringLiteral("T_C")));
        return temperature.isEmpty() ? QStringLiteral("Смотрю давление кипения.")
                                     : QStringLiteral("Смотрю давление кипения при %1 °C.").arg(temperature);
    }
    if (name == QLatin1String("props_pt")) {
        return QStringLiteral("Считаю состояние по давлению и температуре.");
    }
    if (name == QLatin1String("props_ph")) {
        return QStringLiteral("Считаю состояние по давлению и энтальпии.");
    }
    if (name == QLatin1String("props_ps")) {
        return QStringLiteral("Считаю состояние по давлению и энтропии.");
    }
    if (name == QLatin1String("props_hs")) {
        return QStringLiteral("Считаю состояние по энтальпии и энтропии.");
    }
    if (name == QLatin1String("props_px")) {
        return QStringLiteral("Считаю влажный пар по давлению и сухости.");
    }
    if (name == QLatin1String("props_tx")) {
        return QStringLiteral("Считаю влажный пар по температуре и сухости.");
    }
    if (name == QLatin1String("isentropic_px")) {
        return QStringLiteral("Считаю изоэнтропное расширение.");
    }
    if (name == QLatin1String("isobaric_heat")) {
        return QStringLiteral("Считаю изобарный нагрев.");
    }
    if (name == QLatin1String("formula")) {
        return formula_title(args.value(QStringLiteral("id")).toString()) + QLatin1Char('.');
    }
    if (name == QLatin1String("lookup")) {
        return QStringLiteral("Смотрю справочник.");
    }
    return QStringLiteral("Считаю.");
}
}
