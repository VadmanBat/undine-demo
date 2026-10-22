// Created by Vadim on 22.10.2026.

#include "ai/agent/agent-detail.hpp"

#include <algorithm>
#include <cmath>
#include <QJsonDocument>
#include <QRegularExpression>

namespace explain::detail {
bool states_critical(const QString& answer) {
    for (const double value : scan_numbers(answer)) {
        if (std::abs(value - 374.0) < 2.0 || std::abs(value - 647.0) < 3.0 || std::abs(value - 22.064) < 0.3 ||
            std::abs(value - 22.1) < 0.2 || std::abs(value - 22.0) < 0.05) {
            return true;
        }
    }
    return false;
}

bool quoted_value(const QString& answer, double value) {
    const double scale = std::max(std::abs(value), 1.0e-6);
    const double tol   = std::max(0.01 * scale, 1.0e-4);
    for (const double have : scan_numbers(answer)) {
        if (std::abs(have - value) <= tol) {
            return true;
        }
    }
    return false;
}

bool read_tool_token(const QString& tools, int at, int marker_size, QString& token, double& value) {
    int cursor = at + marker_size;
    if (cursor < tools.size() && tools.at(cursor) == QLatin1Char('"')) {
        ++cursor;
    }
    token.clear();
    while (cursor < tools.size()) {
        const QChar ch = tools.at(cursor);
        if (ch.isDigit() || ch == QLatin1Char('.') || ch == QLatin1Char('-') || ch == QLatin1Char('e') ||
            ch == QLatin1Char('E') || ch == QLatin1Char('+')) {
            token.append(ch);
            ++cursor;
            continue;
        }
        break;
    }
    bool parsed = false;
    value       = token.toDouble(&parsed);
    return parsed && std::isfinite(value);
}

// Берётся поле, которое стоит в тексте инструментов правее остальных. Так Q_W парогенератора
// не проигрывает l_kJ_kg более раннего вызова. Re — только если главного поля нет.
ToolField last_tool_field(const QString& tools) {
    const char* preferred[] = {"q_W_m2", "dp_Pa", "N_W", "l_kJ_kg", "alpha_W_m2K",  "P_over_P0",
                               "LMTD_K", "d_h_m", "Q_W", "dT_K",    "lambda_darcy", "alpha"};
    const char* fallback[]  = {"Re"};
    ToolField best;
    int best_at         = -1;
    const auto consider = [&](const char* const* keys, int count) {
        for (int index = 0; index < count; ++index) {
            const QString marker = QStringLiteral("\"") + QLatin1String(keys[index]) + QStringLiteral("\":");
            const int at         = tools.lastIndexOf(marker);
            if (at < 0 || at < best_at) {
                continue;
            }
            QString token;
            double value = 0;
            if (!read_tool_token(tools, at, marker.size(), token, value)) {
                continue;
            }
            best_at    = at;
            best.key   = QLatin1String(keys[index]);
            best.token = token;
            best.value = value;
            best.ok    = true;
        }
    };
    consider(preferred, int(sizeof(preferred) / sizeof(preferred[0])));
    if (!best.ok) {
        consider(fallback, int(sizeof(fallback) / sizeof(fallback[0])));
    }
    return best;
}

ToolField field_by_key(const QString& tools, const char* key) {
    ToolField field;
    if (key == nullptr) {
        return field;
    }
    const QString marker = QStringLiteral("\"") + QLatin1String(key) + QStringLiteral("\":");
    const int at         = tools.lastIndexOf(marker);
    if (at < 0) {
        return field;
    }
    if (!read_tool_token(tools, at, marker.size(), field.token, field.value)) {
        return field;
    }
    field.key = QLatin1String(key);
    field.ok  = true;
    return field;
}

const char* asked_formula_key(const QString& question) {
    const QString lower = question.toLower();
    if (lower.contains(QString::fromUtf8("блазиус"))) {
        return "lambda_darcy";
    }
    if (lower.contains(QString::fromUtf8("рейнольд"))) {
        return "Re";
    }
    if (lower.contains(QString::fromUtf8("ренкин"))) {
        return "l_kJ_kg";
    }
    if (lower.contains(QString::fromUtf8("паросодержан"))) {
        return "alpha";
    }
    if (lower.contains(QString::fromUtf8("среднелогарифм"))) {
        return "LMTD_K";
    }
    if (lower.contains(QString::fromUtf8("остаточн"))) {
        return "P_over_P0";
    }
    if (lower.contains(QString::fromUtf8("таблетк"))) {
        return "dT_K";
    }
    if (lower.contains(QString::fromUtf8("парогенератор"))) {
        return "Q_W";
    }
    if (lower.contains(QString::fromUtf8("насос"))) {
        return "N_W";
    }
    if (lower.contains(QString::fromUtf8("ячейк"))) {
        return "d_h_m";
    }
    if (lower.contains(QString::fromUtf8("диттус")) || lower.contains(QString::fromUtf8("михеев")) ||
        lower.contains(QString::fromUtf8("гниелин")) || lower.contains(QString::fromUtf8("нуссельт")) ||
        lower.contains(QString::fromUtf8("теплоотдач"))) {
        return "alpha_W_m2K";
    }
    if (lower.contains(QString::fromUtf8("биази")) || lower.contains(QString::fromUtf8("кутателадзе")) ||
        lower.contains(QString::fromUtf8("зубер")) || lower.contains(QString::fromUtf8("тепловой поток"))) {
        return "q_W_m2";
    }
    if (lower.contains(QString::fromUtf8("дарси")) || lower.contains(QString::fromUtf8("нивелир")) ||
        lower.contains(QString::fromUtf8("жуковск"))) {
        return "dp_Pa";
    }
    return nullptr;
}

ToolField field_of_formula(const QString& tools, const QString& id, const char* key) {
    ToolField field;
    if (id.isEmpty() || key == nullptr) {
        return field;
    }
    const QString id_marker = QStringLiteral("\"id\":\"") + id + QStringLiteral("\"");
    const int id_at         = tools.lastIndexOf(id_marker);
    if (id_at < 0) {
        return field;
    }
    const int start = tools.lastIndexOf(QLatin1Char('{'), id_at);
    const int end   = tools.indexOf(QLatin1Char('}'), id_at);
    if (start < 0 || end < start) {
        return field;
    }
    return field_by_key(tools.mid(start, end - start + 1), key);
}

const char* asked_state_key(const QString& question) {
    const QString lower = question.toLower();
    if (lower.contains(QString::fromUtf8("энтропи"))) {
        return "s_kJ_kgK";
    }
    if (lower.contains(QString::fromUtf8("энтальп"))) {
        return "h_kJ_kg";
    }
    if (lower.contains(QString::fromUtf8("плотност"))) {
        return "rho_kg_m3";
    }
    if (lower.contains(QString::fromUtf8("кипен")) || lower.contains(QString::fromUtf8("насыщен"))) {
        if (lower.contains(QString::fromUtf8("давлен")) && !lower.contains(QString::fromUtf8("температур"))) {
            return "p_MPa";
        }
        return "T_C";
    }
    return nullptr;
}

// Первое состояние — вход. Выход изоэнтропы — более позднее состояние с той же s и другой h.
OutletState isentropic_outlet(const QString& tools) {
    OutletState inlet;
    int from = 0;
    while (from < tools.size()) {
        const int start = tools.indexOf(QLatin1Char('{'), from);
        if (start < 0) {
            break;
        }
        const int end = tools.indexOf(QLatin1Char('}'), start);
        if (end < 0) {
            break;
        }
        const QString object     = tools.mid(start, end - start + 1);
        const ToolField enthalpy = field_by_key(object, "h_kJ_kg");
        const ToolField entropy  = field_by_key(object, "s_kJ_kgK");
        from                     = end + 1;
        if (!enthalpy.ok || !entropy.ok) {
            continue;
        }
        if (!inlet.ok) {
            inlet.h_token = enthalpy.token;
            inlet.s_token = entropy.token;
            inlet.h       = enthalpy.value;
            inlet.s       = entropy.value;
            inlet.ok      = true;
            continue;
        }
        const double scale = std::max(1.0, std::abs(inlet.s));
        if (std::abs(entropy.value - inlet.s) <= 0.005 * scale && std::abs(enthalpy.value - inlet.h) > 1.0) {
            OutletState outlet;
            outlet.h_token = enthalpy.token;
            outlet.s_token = entropy.token;
            outlet.h       = enthalpy.value;
            outlet.s       = entropy.value;
            outlet.ok      = true;
            return outlet;
        }
    }
    return {};
}

QString quote_line(const ToolField& field) {
    return QStringLiteral("Перепиши дословно %1 = %2. Не дели, не переводи единицы и не подставляй другое поле.")
        .arg(field.key, field.token);
}

ToolField answer_field(const QString& tools, const QString& question) {
    const ToolField formula = field_of_formula(tools, route_formula_id(question), asked_formula_key(question));
    if (formula.ok) {
        return formula;
    }
    const ToolField state = field_by_key(tools, asked_state_key(question));
    if (state.ok) {
        return state;
    }
    return last_tool_field(tools);
}

QString quote_prompt(const QString& answer, const QString& tools, const QString& question) {
    const ToolField field = answer_field(tools, question);
    if (field.ok && !quoted_value(answer, field.value)) {
        return quote_line(field);
    }
    return {};
}
}
