// Created by Vadim on 22.10.2026.

#include "ai/agent/agent-detail.hpp"

#include <algorithm>
#include <cmath>
#include <QJsonDocument>
#include <QRegularExpression>

namespace explain::detail {
bool contains_word(const QString& lower, const char* word) {
    return lower.contains(QString::fromUtf8(word));
}

bool asks_formula(const QString& question) {
    const QString lower = question.toLower();
    const char* words[] = {"диттус",
                           "михеев",
                           "гниелин",
                           "петухов",
                           "кутателадзе",
                           "биази",
                           "biasi",
                           "кризис",
                           "остаточн",
                           "дарси",
                           "блазиус",
                           "нуссельт",
                           "коэффициент теплоотдач",
                           "твэл",
                           "dnbr",
                           "среднелогарифм",
                           "естественн",
                           "истечен",
                           "ренкин",
                           "рейнольд",
                           "насос",
                           "паросодержан",
                           "таблетк",
                           "парогенератор",
                           "ячейк",
                           "нивелирн",
                           "жуковск",
                           "конденсац"};
    for (const char* word : words) {
        if (contains_word(lower, word)) {
            return true;
        }
    }
    return false;
}

bool asks_isobaric(const QString& question) {
    const QString lower = question.toLower();
    return contains_word(lower, "изобар") || contains_word(lower, "поршн");
}

bool asks_expansion(const QString& question) {
    if (asks_isobaric(question)) {
        return false;
    }
    const QString lower = question.toLower();
    bool named          = false;
    const char* words[] = {"изоэнтроп", "адиабат", "турбин", "расшир"};
    for (const char* word : words) {
        if (contains_word(lower, word)) {
            named = true;
            break;
        }
    }
    if (!named) {
        return false;
    }
    const bool quality = contains_word(lower, "сухост") || contains_word(lower, "x=") || contains_word(lower, "x =") ||
                         contains_word(lower, "x1");
    const bool temperature =
        contains_word(lower, "°") || contains_word(lower, "температур") || contains_word(lower, "перегрет");
    return !(temperature && !quality);
}

bool asks_theory(const QString& question) {
    const QString lower = question.toLower();
    const char* words[] = {"что такое", "объясни",  "зависим",      "отличи", "смысл",  "почему",
                           "зачем",     "физическ", "что происход", "чем ",   "назови", "влия"};
    for (const char* word : words) {
        if (contains_word(lower, word)) {
            return true;
        }
    }
    return false;
}

bool asks_superheat(const QString& question) {
    if (asks_isobaric(question)) {
        return false;
    }
    const QString lower = question.toLower();
    if (contains_word(lower, "ренкин") || contains_word(lower, "кпд")) {
        return false;
    }
    const bool named   = contains_word(lower, "изоэнтроп") || contains_word(lower, "расшир");
    const bool quality = contains_word(lower, "сухост") || contains_word(lower, "x=") || contains_word(lower, "x =") ||
                         contains_word(lower, "x1");
    const bool temperature =
        contains_word(lower, "°") || contains_word(lower, "температур") || contains_word(lower, "перегрет");
    return named && temperature && !quality;
}

bool says_refusal(const QString& text) {
    const QString lower = text.toLower();
    const char* words[] = {"не вход", "не предусмотр", "нет метод", "пучк", "нельзя заменить"};
    for (const char* word : words) {
        if (contains_word(lower, word)) {
            return true;
        }
    }
    return false;
}

bool says_tool_error(const QString& text) {
    const QString lower = text.toLower();
    return contains_word(lower, "вне") || contains_word(lower, "error") || contains_word(lower, "диапазон") ||
           contains_word(lower, "нельзя") || contains_word(lower, "област");
}

bool tool_has_value(const QString& tool_text) {
    const char* keys[] = {"\"T_C\":",       "\"h_kJ_kg\":",      "\"s_kJ_kgK\":", "\"rho_kg_m3\":", "\"alpha_W_m2K\":",
                          "\"q_W_m2\":",    "\"dp_Pa\":",        "\"l_kJ_kg\":",  "\"Q_kJ\":",      "\"L_kJ\":",
                          "\"P_over_P0\":", "\"Re\":",           "\"N_W\":",      "\"LMTD_K\":",    "\"d_h_m\":",
                          "\"Q_W\":",       "\"lambda_darcy\":", "\"x2\":",       "\"h1_kJ_kg\":",  "\"h2_kJ_kg\":"};
    for (const char* key : keys) {
        if (tool_text.contains(QLatin1String(key))) {
            return true;
        }
    }
    return false;
}

bool asks_scope(const QString& question) {
    const QString lower = question.toLower();
    const char* words[] = {"ввэр", "лиценз", "гидропресс", "подканаль", "гренефельд", "w-3"};
    for (const char* word : words) {
        if (contains_word(lower, word)) {
            return true;
        }
    }
    return false;
}

QList<double> capture_numbers(const QString& text, const QString& pattern) {
    QList<double> values;
    const QRegularExpression re(pattern);
    QRegularExpressionMatchIterator it = re.globalMatch(text);
    while (it.hasNext()) {
        bool ok            = false;
        const double value = it.next().captured(1).toDouble(&ok);
        if (ok && std::isfinite(value)) {
            values.append(value);
        }
    }
    return values;
}

void put_missing(QJsonObject& args, const char* key, double value) {
    args.insert(QLatin1String(key), value);
}
}
