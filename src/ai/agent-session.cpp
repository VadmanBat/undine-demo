// Created by Vadim on 19.10.2026.

#include "ai/agent-session.hpp"

#include "ai/water-tools.hpp"

#include <algorithm>
#include <cmath>
#include <QJsonDocument>
#include <QRegularExpression>

namespace {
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

QString route_formula_id(const QString& question) {
    const QString text = question.toLower();
    const auto has     = [&](const char* stem) { return text.contains(QString::fromUtf8(stem)); };
    if (has("диттус")) {
        return QStringLiteral("dittus_boelter");
    }
    if (has("михеев")) {
        return QStringLiteral("mikheev");
    }
    if (has("гниелин")) {
        return QStringLiteral("gnielinski");
    }
    if (has("биази")) {
        return QStringLiteral("biasi");
    }
    if (has("кутателадзе")) {
        return QStringLiteral("kutateladze");
    }
    if (has("зубер")) {
        return QStringLiteral("zuber");
    }
    if (has("блазиус")) {
        return QStringLiteral("blasius");
    }
    if (has("дарси")) {
        return QStringLiteral("darcy");
    }
    if (has("рейнольд")) {
        return QStringLiteral("reynolds");
    }
    if (has("ренкин")) {
        return QStringLiteral("rankine");
    }
    if (has("остаточн")) {
        return QStringLiteral("decay_heat");
    }
    if (has("насос")) {
        return QStringLiteral("pump");
    }
    if (has("среднелогарифм")) {
        return QStringLiteral("lmtd");
    }
    if (has("паросодержан")) {
        return QStringLiteral("void_hom");
    }
    if (has("нуссельт")) {
        return has("труб") ? QStringLiteral("nusselt_tube") : QStringLiteral("nusselt_plate");
    }
    if (has("таблетк")) {
        return QStringLiteral("fuel_pellet");
    }
    if (has("парогенератор")) {
        return QStringLiteral("sg_power");
    }
    if (has("ячейк")) {
        return QStringLiteral("bundle_dh");
    }
    if (has("нивелирн")) {
        return QStringLiteral("head");
    }
    if (has("жуковск")) {
        return QStringLiteral("joukowsky");
    }
    return {};
}

QString route_card_id(const QString& question) {
    const QString text = question.toLower();
    const auto has     = [&](const char* stem) { return text.contains(QString::fromUtf8(stem)); };
    if (has("ввэр") || has("лиценз") || has("гидропресс") || has("подканаль") || has("гренефельд")) {
        return QStringLiteral("scope");
    }
    if (has("остаточн") || has("гласстоун") || has("ans-5") || has("ans5")) {
        return QStringLiteral("decay");
    }
    if (has("hem") || has("истечен")) {
        return QStringLiteral("safety");
    }
    if (has("критическ")) {
        return QStringLiteral("critical");
    }
    if (has("диапазон") || has("if97") || (has("област") && has("формулир"))) {
        return QStringLiteral("regions");
    }
    if (has("теплоёмк") || has("теплоемк")) {
        return QStringLiteral("cp");
    }
    if (has("вязкост") || has("теплопровод")) {
        return QStringLiteral("transport");
    }
    if (has("натяжен")) {
        return QStringLiteral("sigma");
    }
    if (has("рычаг")) {
        return QStringLiteral("lever");
    }
    if (has("кризис")) {
        return QStringLiteral("chf");
    }
    if (has("нуссельт") || has("диттус") || has("михеев") || has("гниелин") || has("теплоотдач")) {
        return QStringLiteral("convection");
    }
    if (has("ренкин")) {
        return QStringLiteral("rankine");
    }
    if (has("изоэнтроп") || (has("адиабат") && has("турбин"))) {
        return QStringLiteral("isentropic");
    }
    if (has("изобар") || has("поршн")) {
        return QStringLiteral("isobaric");
    }
    if (has("влия") && has("давлен")) {
        return QStringLiteral("effect-p");
    }
    if (has("влия") && has("температур")) {
        return QStringLiteral("effect-T");
    }
    if (has("влия") && has("сухост")) {
        return QStringLiteral("effect-x");
    }
    if (has("сухост") || has("паросодержан")) {
        return QStringLiteral("x");
    }
    if (has("энтальп")) {
        return QStringLiteral("h");
    }
    if (has("энтропи")) {
        return QStringLiteral("s");
    }
    if (has("внутренн")) {
        return QStringLiteral("u");
    }
    if (has("насыщ") || has("кипен") || has("перегрет")) {
        return QStringLiteral("sat");
    }
    if (has("цельс") || has("кельвин")) {
        return QStringLiteral("T");
    }
    if (has("плотност") || (has("удельн") && has("объём"))) {
        return QStringLiteral("rho");
    }
    return {};
}

bool answer_has_anchor(const QString& id, const QString& answer) {
    if (id.isEmpty()) {
        return true;
    }
    const QString lower = answer.toLower();
    const auto has      = [&](const char* stem) { return lower.contains(QString::fromUtf8(stem)); };
    if (id == QLatin1String("regions")) {
        return has("2273") && has("100") && has("50");
    }
    if (id == QLatin1String("cp")) {
        return has("однофаз");
    }
    if (id == QLatin1String("h")) {
        return has("потока");
    }
    if (id == QLatin1String("s")) {
        return has("парообразован");
    }
    if (id == QLatin1String("x") || id == QLatin1String("lever")) {
        return has("линейн");
    }
    if (id == QLatin1String("sat")) {
        return has("связывает") && has("кипен");
    }
    if (id == QLatin1String("critical")) {
        return has("ветв") && has("не подставляй");
    }
    if (id == QLatin1String("transport")) {
        return has("iapws");
    }
    if (id == QLatin1String("sigma")) {
        return has("памят");
    }
    if (id == QLatin1String("isentropic")) {
        return has("борда");
    }
    if (id == QLatin1String("isobaric")) {
        return has("q_kj");
    }
    if (id == QLatin1String("convection")) {
        return has("стенк") && has("лямбда");
    }
    if (id == QLatin1String("chf")) {
        return has("кутателадзе") && (has("biasi") || has("биази"));
    }
    if (id == QLatin1String("rankine")) {
        return has("перепад") && has("парогенератор");
    }
    if (id == QLatin1String("decay")) {
        return has("осколк");
    }
    if (id == QLatin1String("safety")) {
        return has("неравновес");
    }
    if (id == QLatin1String("T")) {
        return has("переводит");
    }
    if (id == QLatin1String("scope")) {
        return has("не вход") || has("нельзя");
    }
    return true;
}

QString normalized_question(const QString& question) {
    QString text = question.toLower();
    text.replace(QRegularExpression(QStringLiteral("(\\d),(\\d)")), QStringLiteral("\\1.\\2"));
    return text;
}

QString correct_saturation(QString name, QJsonObject& args, const QString& question) {
    QString text = question.toLower();
    text.replace(QRegularExpression(QStringLiteral("(\\d),(\\d)")), QStringLiteral("\\1.\\2"));
    const bool boiling      = text.contains(QString::fromUtf8("кипен")) || text.contains(QString::fromUtf8("насыщ"));
    const bool wants_temp   = boiling && text.contains(QString::fromUtf8("температур"));
    const bool has_degree   = text.contains(QChar(0x00B0));
    const bool has_pressure = text.contains(QString::fromUtf8("мпа"));
    if (wants_temp && has_pressure && !has_degree) {
        name = QStringLiteral("sat_p");
    }
    if (boiling && text.contains(QString::fromUtf8("давлен")) && has_degree && !has_pressure) {
        name = QStringLiteral("sat_t");
    }
    if (name == QStringLiteral("sat_p")) {
        const QList<double> pressures = capture_numbers(text, QStringLiteral("(\\d+(?:\\.\\d+)?)\\s*мпа"));
        if (!pressures.isEmpty()) {
            args.insert(QStringLiteral("p_MPa"), pressures.first());
        }
    }
    if (name == QStringLiteral("sat_t")) {
        const QList<double> temps = capture_numbers(text, QStringLiteral("(\\d+(?:\\.\\d+)?)\\s*") + QChar(0x00B0));
        if (!temps.isEmpty()) {
            args.insert(QStringLiteral("T_C"), temps.first());
        }
    }
    return name;
}

void fill_formula_args(QJsonObject& args, const QString& question) {
    if (args.value(QStringLiteral("id")).toString().trimmed().isEmpty()) {
        return;
    }
    QString text = question.toLower();
    text.replace(QRegularExpression(QStringLiteral("(\\d),(\\d)")), QStringLiteral("\\1.\\2"));
    const QList<double> pressures = capture_numbers(text, QStringLiteral("(\\d+(?:\\.\\d+)?)\\s*мпа"));
    const QList<double> temps     = capture_numbers(text, QStringLiteral("(\\d+(?:\\.\\d+)?)\\s*") + QChar(0x00B0));
    QList<double> flux            = capture_numbers(text, QString::fromUtf8("(\\d+(?:\\.\\d+)?)\\s*кг/\\(м"));
    if (flux.isEmpty()) {
        flux = capture_numbers(text, QStringLiteral("g\\s*=\\s*(\\d+(?:\\.\\d+)?)"));
    }
    const QList<double> diameters = capture_numbers(text, QString::fromUtf8("диаметр[^\\d]{0,16}(\\d+(?:\\.\\d+)?)"));
    const QList<double> quality   = capture_numbers(text, QString::fromUtf8("сухост[^\\d]{0,12}(\\d+(?:\\.\\d+)?)"));
    const QList<double> reynolds  = capture_numbers(text, QStringLiteral("re\\s*=\\s*(\\d+(?:\\.\\d+)?)"));
    const QList<double> lengths   = capture_numbers(text, QString::fromUtf8("длин[^\\d]{0,16}(\\d+(?:\\.\\d+)?)"));
    const QList<double> heights   = capture_numbers(text, QString::fromUtf8("высот[^\\d]{0,16}(\\d+(?:\\.\\d+)?)"));
    const QList<double> rods      = capture_numbers(text, QString::fromUtf8("стержн[^\\d]{0,16}(\\d+(?:\\.\\d+)?)"));
    const QList<double> pitches   = capture_numbers(text, QString::fromUtf8("шаг[^\\d]{0,16}(\\d+(?:\\.\\d+)?)"));
    const QList<double> seconds   = capture_numbers(text, QString::fromUtf8("(\\d+(?:\\.\\d+)?)\\s*с(?![а-яa-z])"));
    const QList<double> kelvins   = capture_numbers(text, QString::fromUtf8("(\\d+(?:\\.\\d+)?)\\s*к(?![а-яa-z])"));
    const QList<double> volume    = capture_numbers(
        text, QString::fromUtf8("(\\d+(?:\\.\\d+)?)\\s*м(?:") + QChar(0x00B3) + QStringLiteral("|3)/с"));
    const QList<double> efficiency = capture_numbers(text, QString::fromUtf8("кпд\\s*(\\d+(?:\\.\\d+)?)"));
    const QList<double> linear     = capture_numbers(text, QString::fromUtf8("(\\d+(?:\\.\\d+)?)\\s*вт/м(?!\\s*\\()"));
    const QList<double> conductivity = capture_numbers(text, QString::fromUtf8("(\\d+(?:\\.\\d+)?)\\s*вт/\\(м"));
    const QList<double> mass_flow    = capture_numbers(text, QString::fromUtf8("(\\d+(?:\\.\\d+)?)\\s*кг/с"));
    const QList<double> enthalpy     = capture_numbers(text, QString::fromUtf8("(\\d+(?:\\.\\d+)?)\\s*кдж/кг"));
    const QList<double> speed        = capture_numbers(text, QString::fromUtf8("(\\d+(?:\\.\\d+)?)\\s*м/с"));
    if (!pressures.isEmpty()) {
        put_missing(args, "p_MPa", pressures.first());
        if (pressures.size() >= 2) {
            put_missing(args, "p1_MPa", pressures.at(0));
            put_missing(args, "p2_MPa", pressures.at(1));
        }
        if (text.contains(QString::fromUtf8("перепад")) || text.contains(QString::fromUtf8("насос"))) {
            put_missing(args, "dp_Pa", pressures.first() * 1.0e6);
        }
    }
    if (!temps.isEmpty()) {
        put_missing(args, "T_C", temps.first());
        put_missing(args, "T1_C", temps.first());
    }
    if (!flux.isEmpty()) {
        put_missing(args, "G", flux.first());
    }
    if (!diameters.isEmpty()) {
        put_missing(args, "d_m", diameters.first());
    }
    if (!quality.isEmpty()) {
        put_missing(args, "x", quality.first());
    }
    if (!reynolds.isEmpty()) {
        put_missing(args, "Re", reynolds.first());
    }
    if (!lengths.isEmpty()) {
        put_missing(args, "L_m", lengths.first());
    }
    if (!heights.isEmpty()) {
        put_missing(args, "dz_m", heights.first());
    }
    if (!rods.isEmpty()) {
        put_missing(args, "d_rod_m", rods.first());
    }
    if (!pitches.isEmpty()) {
        put_missing(args, "pitch_m", pitches.first());
    }
    if (!seconds.isEmpty()) {
        put_missing(args, "t_s", seconds.first());
        if (seconds.size() >= 2) {
            put_missing(args, "T_op_s", seconds.at(1));
        }
    }
    if (!kelvins.isEmpty()) {
        put_missing(args, "dT_K", kelvins.first());
        if (kelvins.size() >= 2) {
            put_missing(args, "dT1_K", kelvins.at(0));
            put_missing(args, "dT2_K", kelvins.at(1));
        }
    }
    if (!volume.isEmpty()) {
        put_missing(args, "Q_m3_s", volume.first());
    }
    if (!efficiency.isEmpty()) {
        put_missing(args, "eta", efficiency.first());
        put_missing(args, "eta_oi", efficiency.first());
    }
    if (!linear.isEmpty()) {
        put_missing(args, "q_l_W_m", linear.first());
    }
    if (!conductivity.isEmpty()) {
        put_missing(args, "lambda_W_mK", conductivity.first());
    }
    if (!mass_flow.isEmpty()) {
        put_missing(args, "D_kg_s", mass_flow.first());
    }
    if (!enthalpy.isEmpty()) {
        put_missing(args, "h_fw_kJ_kg", enthalpy.first());
    }
    if (!speed.isEmpty()) {
        put_missing(args, "dv_m_s", speed.first());
    }
    if (text.contains(QString::fromUtf8("нагрев"))) {
        put_missing(args, "heat", 1.0);
    }
    if (text.contains(QString::fromUtf8("один ряд"))) {
        put_missing(args, "n_rows", 1.0);
    }
    if (text.contains(QString::fromUtf8("треуг")) && !args.contains(QStringLiteral("lattice"))) {
        args.insert(QStringLiteral("lattice"), QStringLiteral("tri"));
    }
    if (text.contains(QString::fromUtf8("ренкин")) && !text.contains(QString::fromUtf8("сухост")) &&
        (text.contains(QChar(0x00B0)) || text.contains(QString::fromUtf8("температур")))) {
        args.remove(QStringLiteral("x"));
        args.remove(QStringLiteral("x1"));
    }
}

bool has_digit(const QString& question) {
    for (const QChar ch : question) {
        if (ch.isDigit()) {
            return true;
        }
    }
    return false;
}

QList<double> scan_numbers(const QString& text) {
    QList<double> found;
    QString token;
    const auto take = [&] {
        if (token.isEmpty()) {
            return;
        }
        QString piece = token;
        piece.replace(QLatin1Char(','), QLatin1Char('.'));
        bool ok            = false;
        const double value = piece.toDouble(&ok);
        token.clear();
        if (ok && std::isfinite(value)) {
            found.append(value);
        }
    };
    for (int index = 0; index < text.size(); ++index) {
        const QChar ch = text.at(index);
        if (ch.isDigit() || (ch == QLatin1Char('.') && index + 1 < text.size() && text.at(index + 1).isDigit())) {
            token.append(ch);
            continue;
        }
        const bool decimal_comma = ch == QLatin1Char(',') && !token.isEmpty() && token.back().isDigit() &&
                                   index + 1 < text.size() && text.at(index + 1).isDigit();
        if (decimal_comma) {
            token.append(ch);
            continue;
        }
        if (ch.isSpace() && !token.isEmpty()) {
            int cursor = index + 1;
            while (cursor < text.size() && text.at(cursor).isSpace()) {
                ++cursor;
            }
            const bool keep =
                cursor < text.size() && (text.at(cursor) == QLatin1Char('\\') || text.at(cursor) == QChar(0x00B7) ||
                                         text.at(cursor) == QChar(0x22C5) || text.at(cursor) == QChar(0x00D7) ||
                                         text.at(cursor) == QLatin1Char('*'));
            if (keep) {
                continue;
            }
        }
        if (ch == QLatin1Char('\\') && !token.isEmpty() && token.back().isDigit()) {
            const QString rest = text.mid(index + 1);
            const int marker   = rest.startsWith(QStringLiteral("cdot"))    ? 4
                                 : rest.startsWith(QStringLiteral("times")) ? 5
                                                                            : 0;
            if (marker > 0) {
                int cursor = index + 1 + marker;
                while (cursor < text.size() && (text.at(cursor).isSpace() || text.at(cursor) == QLatin1Char('$'))) {
                    ++cursor;
                }
                const bool braced = text.mid(cursor, 4) == QStringLiteral("10^{");
                const bool plain  = text.mid(cursor, 3) == QStringLiteral("10^");
                if (braced || plain) {
                    cursor += plain && !braced ? 3 : 4;
                    int sign = 1;
                    if (cursor < text.size() && text.at(cursor) == QLatin1Char('+')) {
                        ++cursor;
                    }
                    else if (cursor < text.size() && text.at(cursor) == QLatin1Char('-')) {
                        sign = -1;
                        ++cursor;
                    }
                    int exponent_value = 0;
                    const int exp_at   = cursor;
                    while (cursor < text.size() && text.at(cursor).isDigit()) {
                        exponent_value = exponent_value * 10 + text.at(cursor).digitValue();
                        ++cursor;
                    }
                    if (cursor > exp_at) {
                        token.append(QLatin1Char('e'));
                        if (sign < 0) {
                            token.append(QLatin1Char('-'));
                        }
                        token.append(QString::number(exponent_value));
                        index = cursor - 1;
                        continue;
                    }
                }
            }
        }
        const bool times =
            !token.isEmpty() && token.back().isDigit() &&
            (ch == QChar(0x00B7) || ch == QChar(0x22C5) || ch == QChar(0x00D7) || ch == QLatin1Char('*'));
        if (times) {
            int cursor = index + 1;
            while (cursor < text.size() && text.at(cursor).isSpace()) {
                ++cursor;
            }
            if (cursor + 1 < text.size() && text.at(cursor) == QLatin1Char('1') &&
                text.at(cursor + 1) == QLatin1Char('0')) {
                cursor += 2;
                while (cursor < text.size() && text.at(cursor).isSpace()) {
                    ++cursor;
                }
                if (cursor < text.size() && text.at(cursor) == QLatin1Char('^')) {
                    ++cursor;
                    while (cursor < text.size() && text.at(cursor).isSpace()) {
                        ++cursor;
                    }
                    int sign = 1;
                    if (cursor < text.size() && text.at(cursor) == QLatin1Char('+')) {
                        ++cursor;
                    }
                    else if (cursor < text.size() && text.at(cursor) == QLatin1Char('-')) {
                        sign = -1;
                        ++cursor;
                    }
                    int exponent_value = 0;
                    const int exp_at   = cursor;
                    while (cursor < text.size() && text.at(cursor).isDigit()) {
                        exponent_value = exponent_value * 10 + text.at(cursor).digitValue();
                        ++cursor;
                    }
                    if (cursor > exp_at) {
                        token.append(QLatin1Char('e'));
                        if (sign < 0) {
                            token.append(QLatin1Char('-'));
                        }
                        token.append(QString::number(exponent_value));
                        index = cursor - 1;
                        continue;
                    }
                }
            }
        }
        const bool exponent =
            (ch == QLatin1Char('e') || ch == QLatin1Char('E')) && !token.isEmpty() && token.back().isDigit();
        if (exponent) {
            const int sign_at = index + 1;
            const bool sign =
                sign_at < text.size() && (text.at(sign_at) == QLatin1Char('+') || text.at(sign_at) == QLatin1Char('-'));
            const int digit_at = index + (sign ? 2 : 1);
            if (digit_at < text.size() && text.at(digit_at).isDigit()) {
                token.append(QLatin1Char('e'));
                if (sign) {
                    token.append(text.at(sign_at));
                    ++index;
                }
                continue;
            }
        }
        take();
    }
    take();
    return found;
}

bool number_covered(double value, const QList<double>& found) {
    if (std::abs(value - std::round(value)) < 1e-9 && std::abs(value) < 20.0) {
        return true;
    }
    if (std::abs(value - 100.0) < 0.05) {
        for (const double have : found) {
            if (std::abs(have - 99.6) < 0.5) {
                return true;
            }
        }
    }
    for (const double have : found) {
        const double scale = std::max(1.0, std::abs(have));
        if (std::abs(value - have) <= 0.005 * scale) {
            return true;
        }
    }
    return false;
}

bool asks_number(const QString& question) {
    if (has_digit(question)) {
        return true;
    }
    const QString lower = question.toLower();
    const char* words[] = {"кипен",   "энтальп", "энтроп", "сухост",  "работ",  "плотност",
                           "определ", "найд",    "вычисл", "сколько", "давлен", "температур"};
    for (const char* word : words) {
        if (contains_word(lower, word)) {
            return true;
        }
    }
    return false;
}

QString plain_answer(QString text) {
    const int think_end = text.indexOf(QStringLiteral("</think>"));
    if (think_end >= 0) {
        text = text.mid(think_end + 8);
    }
    text.remove(QStringLiteral("<|im_end|>"));
    text.remove(QStringLiteral("<|im_start|>"));
    int from = 0;
    while (from < text.size()) {
        const int start = text.indexOf(QStringLiteral("<tool_call>"), from);
        if (start < 0) {
            break;
        }
        const int end = text.indexOf(QStringLiteral("</tool_call>"), start);
        if (end < 0) {
            text.remove(start, text.size() - start);
            break;
        }
        text.remove(start, end + 12 - start);
        from = start;
    }
    QString kept;
    kept.reserve(text.size());
    for (int index = 0; index < text.size(); ++index) {
        const QChar ch = text.at(index);
        if (ch.isHighSurrogate()) {
            ++index;
            continue;
        }
        const ushort code = ch.unicode();
        if (code < 32 && code != '\n' && code != '\t') {
            continue;
        }
        if (code >= 0x2E80 && code <= 0x9FFF) {
            continue;
        }
        if (code >= 0xAC00 && code <= 0xD7AF) {
            continue;
        }
        if (code >= 0xF900 && code <= 0xFAFF) {
            continue;
        }
        if (code >= 0xFF00 && code <= 0xFFEF) {
            continue;
        }
        if (code == 0xFFFD) {
            continue;
        }
        kept.append(ch);
    }
    return kept.trimmed();
}

QString first_card_body(const QString& tools) {
    const QString key = QStringLiteral("\"body\":\"");
    const int at      = tools.indexOf(key);
    if (at < 0) {
        return {};
    }
    QString body;
    for (int index = at + key.size(); index < tools.size(); ++index) {
        const QChar ch = tools.at(index);
        if (ch == QLatin1Char('\\') && index + 1 < tools.size()) {
            body.append(tools.at(index + 1));
            ++index;
            continue;
        }
        if (ch == QLatin1Char('"')) {
            break;
        }
        body.append(ch);
    }
    return body;
}

QString json_field(const QString& object, const char* key) {
    const QString marker = QStringLiteral("\"") + QLatin1String(key) + QStringLiteral("\":\"");
    const int at         = object.indexOf(marker);
    if (at < 0) {
        return {};
    }
    QString value;
    for (int index = at + marker.size(); index < object.size(); ++index) {
        const QChar ch = object.at(index);
        if (ch == QLatin1Char('\\') && index + 1 < object.size()) {
            value.append(object.at(index + 1));
            ++index;
            continue;
        }
        if (ch == QLatin1Char('"')) {
            break;
        }
        value.append(ch);
    }
    return value;
}

QString object_around_id(const QString& tools, const QString& id) {
    if (id.isEmpty()) {
        return {};
    }
    const QString marker = QStringLiteral("\"id\":\"") + id + QStringLiteral("\"");
    const int id_at      = tools.indexOf(marker);
    if (id_at < 0) {
        return {};
    }
    const int start = tools.lastIndexOf(QLatin1Char('{'), id_at);
    const int end   = tools.indexOf(QLatin1Char('}'), id_at);
    if (start < 0 || end < start) {
        return {};
    }
    return tools.mid(start, end - start + 1);
}

QString relevant_card_body(const QString& tools, const QString& question) {
    const QString object = object_around_id(tools, route_card_id(question));
    const QString named  = json_field(object, "body");
    if (named.size() >= 40) {
        return named;
    }
    return first_card_body(tools);
}

QString card_publication(const QString& tools, const QString& question) {
    const QString object = object_around_id(tools, route_card_id(question));
    QString body         = json_field(object, "body");
    QString cite         = json_field(object, "cite");
    if (body.size() < 40) {
        body = first_card_body(tools);
        cite.clear();
    }
    if (!cite.isEmpty()) {
        body += QLatin1Char('\n');
        body += cite;
    }
    return body;
}

QStringList fresh_stems(const QString& body, const QString& question) {
    QStringList stems;
    QString token;
    const QString lower_q = question.toLower();
    const auto flush      = [&] {
        if (token.size() >= 6) {
            const QString stem = token.left(5);
            if (!lower_q.contains(stem) && !stems.contains(stem)) {
                stems.append(stem);
            }
        }
        token.clear();
    };
    for (const QChar ch : body.toLower()) {
        if (ch.isLetter()) {
            token.append(ch);
        }
        else {
            flush();
        }
    }
    flush();
    return stems;
}

QString show_num(const QString& token) {
    QString copy = token;
    copy.replace(QLatin1Char('.'), QLatin1Char(','));
    return copy;
}

QString json_num(const QJsonValue& value) {
    if (value.isString()) {
        return value.toString();
    }
    if (value.isDouble()) {
        return QString::number(value.toDouble(), 'g', 8);
    }
    return {};
}

QString field_phrase(const char* key, const QString& token) {
    const QString number = show_num(token);
    const QString id     = QLatin1String(key);
    if (id == QLatin1String("phase") || id == QLatin1String("phase2")) {
        return QStringLiteral("фаза %1").arg(number);
    }
    if (id == QLatin1String("T_C") || id == QLatin1String("T2_C")) {
        return QStringLiteral("температура %1 °C").arg(number);
    }
    if (id == QLatin1String("p_MPa") || id == QLatin1String("p1_MPa") || id == QLatin1String("p2_MPa")) {
        return QStringLiteral("давление %1 МПа").arg(number);
    }
    if (id == QLatin1String("x") || id == QLatin1String("x1")) {
        return QStringLiteral("сухость %1").arg(number);
    }
    if (id == QLatin1String("x2")) {
        return QStringLiteral("сухость на выходе %1").arg(number);
    }
    if (id == QLatin1String("h_kJ_kg")) {
        return QStringLiteral("энтальпия %1 кДж/кг").arg(number);
    }
    if (id == QLatin1String("h1_kJ_kg")) {
        return QStringLiteral("энтальпия на входе %1 кДж/кг").arg(number);
    }
    if (id == QLatin1String("h2_kJ_kg")) {
        return QStringLiteral("энтальпия на выходе %1 кДж/кг").arg(number);
    }
    if (id == QLatin1String("h_liquid_kJ_kg")) {
        return QStringLiteral("энтальпия жидкости %1 кДж/кг").arg(number);
    }
    if (id == QLatin1String("h_vapor_kJ_kg")) {
        return QStringLiteral("энтальпия пара %1 кДж/кг").arg(number);
    }
    if (id == QLatin1String("s_kJ_kgK")) {
        return QStringLiteral("энтропия %1 кДж/(кг·К)").arg(number);
    }
    if (id == QLatin1String("rho_kg_m3")) {
        return QStringLiteral("плотность %1 кг/м³").arg(number);
    }
    if (id == QLatin1String("l_kJ_kg")) {
        return QStringLiteral("работа %1 кДж/кг").arg(number);
    }
    if (id == QLatin1String("Q_kJ")) {
        return QStringLiteral("теплота %1 кДж").arg(number);
    }
    if (id == QLatin1String("dU_kJ")) {
        return QStringLiteral("изменение внутренней энергии %1 кДж").arg(number);
    }
    if (id == QLatin1String("L_kJ")) {
        return QStringLiteral("работа поршня %1 кДж").arg(number);
    }
    if (id == QLatin1String("v1_m3_kg")) {
        return QStringLiteral("начальный удельный объём %1 м³/кг").arg(number);
    }
    if (id == QLatin1String("alpha_W_m2K")) {
        return QStringLiteral("коэффициент теплоотдачи %1 Вт/(м²·К)").arg(number);
    }
    if (id == QLatin1String("q_W_m2")) {
        return QStringLiteral("тепловой поток %1 Вт/м²").arg(number);
    }
    if (id == QLatin1String("dp_Pa")) {
        return QStringLiteral("перепад давления %1 Па").arg(number);
    }
    if (id == QLatin1String("lambda_darcy")) {
        return QStringLiteral("коэффициент трения %1").arg(number);
    }
    if (id == QLatin1String("Re")) {
        return QStringLiteral("число Рейнольдса %1").arg(number);
    }
    if (id == QLatin1String("P_over_P0")) {
        return QStringLiteral("доля остаточной мощности %1").arg(number);
    }
    if (id == QLatin1String("N_W")) {
        return QStringLiteral("мощность %1 Вт").arg(number);
    }
    if (id == QLatin1String("LMTD_K")) {
        return QStringLiteral("средний температурный напор %1 К").arg(number);
    }
    if (id == QLatin1String("alpha")) {
        return QStringLiteral("объёмное паросодержание %1").arg(number);
    }
    if (id == QLatin1String("dT_K")) {
        return QStringLiteral("перепад температуры %1 К").arg(number);
    }
    if (id == QLatin1String("Q_W")) {
        return QStringLiteral("тепловая мощность %1 Вт").arg(number);
    }
    if (id == QLatin1String("d_h_m")) {
        return QStringLiteral("гидравлический диаметр %1 м").arg(number);
    }
    return {};
}

QString formula_title(const QString& id) {
    if (id == QLatin1String("dittus_boelter")) {
        return QStringLiteral("Теплоотдача по Диттусу–Боелтеру");
    }
    if (id == QLatin1String("mikheev")) {
        return QStringLiteral("Теплоотдача по Михееву");
    }
    if (id == QLatin1String("gnielinski")) {
        return QStringLiteral("Теплоотдача по Гниелински");
    }
    if (id == QLatin1String("biasi")) {
        return QStringLiteral("Кризис в трубе по Биази");
    }
    if (id == QLatin1String("kutateladze")) {
        return QStringLiteral("Кризис в большом объёме по Кутателадзе");
    }
    if (id == QLatin1String("zuber")) {
        return QStringLiteral("Кризис в большом объёме по Зуберу");
    }
    if (id == QLatin1String("darcy")) {
        return QStringLiteral("Потеря давления по Дарси");
    }
    if (id == QLatin1String("blasius")) {
        return QStringLiteral("Трение по Блазиусу");
    }
    if (id == QLatin1String("reynolds")) {
        return QStringLiteral("Число Рейнольдса");
    }
    if (id == QLatin1String("rankine")) {
        return QStringLiteral("Работа турбины цикла Ренкина");
    }
    if (id == QLatin1String("decay_heat")) {
        return QStringLiteral("Остаточное тепловыделение");
    }
    if (id == QLatin1String("pump")) {
        return QStringLiteral("Мощность насоса");
    }
    if (id == QLatin1String("lmtd")) {
        return QStringLiteral("Средний температурный напор");
    }
    if (id == QLatin1String("void_hom")) {
        return QStringLiteral("Объёмное паросодержание");
    }
    if (id == QLatin1String("nusselt_tube") || id == QLatin1String("nusselt_plate")) {
        return QStringLiteral("Конденсация по Нуссельту");
    }
    if (id == QLatin1String("fuel_pellet")) {
        return QStringLiteral("Перепад температуры в таблетке");
    }
    if (id == QLatin1String("sg_power")) {
        return QStringLiteral("Мощность парогенератора");
    }
    if (id == QLatin1String("bundle_dh")) {
        return QStringLiteral("Гидравлический диаметр ячейки");
    }
    if (id == QLatin1String("head")) {
        return QStringLiteral("Нивелирный перепад");
    }
    if (id == QLatin1String("joukowsky")) {
        return QStringLiteral("Удар Жуковского");
    }
    return QStringLiteral("Формула по заданным величинам");
}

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

namespace explain {
bool card_is_retold(const QString& answer, const QString& tools, const QString& question) {
    const QStringList stems = fresh_stems(relevant_card_body(tools, question), question);
    if (stems.size() < 2) {
        return true;
    }
    const QString lower = answer.toLower();
    int hits            = 0;
    for (const QString& stem : stems) {
        if (lower.contains(stem)) {
            ++hits;
        }
    }
    return hits >= 2;
}

bool answer_is_grounded(const QString& answer, const QString& tools, const QString& question) {
    QList<double> found = scan_numbers(tools);
    found += scan_numbers(question);
    for (const double value : scan_numbers(answer)) {
        if (!number_covered(value, found)) {
            return false;
        }
    }
    return true;
}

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

struct ToolField {
    QString key;
    QString token;
    double value = 0;
    bool ok      = false;
};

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

struct OutletState {
    QString h_token;
    QString s_token;
    double h = 0;
    double s = 0;
    bool ok  = false;
};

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
        const bool last_round = ++rounds_ > 6;
        if (last_round && cap_nudged_) {
            AgentStep step;
            step.status = QStringLiteral("Слишком много шагов расчёта.");
            step.answer = step.status;
            freeze_first();
            return step;
        }
        tool_used_ = true;
        messages_.append(assistant_message(message, calls));
        QStringList names;
        for (const QJsonValue& value : calls) {
            const QJsonObject call = value.toObject();
            QString name = call.value(QStringLiteral("function")).toObject().value(QStringLiteral("name")).toString();
            QJsonObject args = arguments_of(call);
            if (name == QStringLiteral("sat_p") || name == QStringLiteral("sat_t")) {
                name = correct_saturation(name, args, question_);
            }
            if ((name == QStringLiteral("props_ps") || name == QStringLiteral("props_ph") ||
                 name == QStringLiteral("props_tx") || name == QStringLiteral("props_px")) &&
                !asks_superheat(question_) && !asks_expansion(question_)) {
                const QString text = normalized_question(question_);
                if (text.contains(QString::fromUtf8("мпа")) && text.contains(QChar(0x00B0))) {
                    name = QStringLiteral("props_pt");
                }
            }
            if (name == QStringLiteral("props_pt")) {
                const QString text            = normalized_question(question_);
                const QList<double> pressures = capture_numbers(text, QStringLiteral("(\\d+(?:\\.\\d+)?)\\s*мпа"));
                const QList<double> temps =
                    capture_numbers(text, QStringLiteral("(\\d+(?:\\.\\d+)?)\\s*") + QChar(0x00B0));
                if (!pressures.isEmpty()) {
                    args.insert(QStringLiteral("p_MPa"), pressures.first());
                }
                if (!temps.isEmpty()) {
                    args.insert(QStringLiteral("T_C"), temps.first());
                }
            }
            if (name == QStringLiteral("formula")) {
                const QString routed = route_formula_id(question_);
                if (!routed.isEmpty()) {
                    args.insert(QStringLiteral("id"), routed);
                }
                fill_formula_args(args, question_);
            }
            if (name == QStringLiteral("isentropic_px")) {
                isentropic_used_ = true;
            }
            if (name == QStringLiteral("isobaric_heat")) {
                isobaric_used_ = true;
            }
            if (name == QStringLiteral("formula")) {
                formula_used_ = true;
            }
            if (name == QStringLiteral("lookup")) {
                const QString routed = route_card_id(question_);
                if (!routed.isEmpty()) {
                    args.insert(QStringLiteral("id"), routed);
                }
                lookup_used_ = true;
            }
            thought_.append(thought_line(name, args));
            if (!thought_.endsWith(QLatin1Char('\n'))) {
                thought_.append(QLatin1Char('\n'));
            }
            const QString result = run_tool(name, args);
            tool_text_.append(result);
            tools_.append(name);
            if (name == QStringLiteral("formula")) {
                QString id              = args.value(QStringLiteral("id")).toString().trimmed().toLower();
                const QString canonical = QJsonDocument::fromJson(result.toUtf8())
                                              .object()
                                              .value(QStringLiteral("id"))
                                              .toString()
                                              .trimmed()
                                              .toLower();
                if (!canonical.isEmpty()) {
                    id = canonical;
                }
                if (!id.isEmpty()) {
                    tools_.append(QStringLiteral("formula:") + id);
                }
            }
            QJsonObject tool;
            tool.insert(QStringLiteral("role"), QStringLiteral("tool"));
            tool.insert(QStringLiteral("tool_call_id"), call.value(QStringLiteral("id")));
            tool.insert(QStringLiteral("name"), name);
            tool.insert(QStringLiteral("content"), result);
            messages_.append(tool);
            names.append(name);
            if (name == QStringLiteral("props_pt") && asks_superheat(question_) &&
                !tools_.contains(QStringLiteral("props_ps"))) {
                const QJsonObject state       = QJsonDocument::fromJson(result.toUtf8()).object();
                const QString entropy         = state.value(QStringLiteral("s_kJ_kgK")).toString();
                const QString text            = normalized_question(question_);
                const QList<double> pressures = capture_numbers(text, QStringLiteral("(\\d+(?:\\.\\d+)?)\\s*мпа"));
                if (!entropy.isEmpty() && pressures.size() >= 2) {
                    QJsonObject outlet;
                    outlet.insert(QStringLiteral("p_MPa"), pressures.at(1));
                    outlet.insert(QStringLiteral("s_kJ_kgK"), entropy);
                    thought_.append(QStringLiteral("Считаю состояние на выходе по давлению и энтропии входа.\n"));
                    const QString outlet_result = run_tool(QStringLiteral("props_ps"), outlet);
                    tool_text_.append(outlet_result);
                    tools_.append(QStringLiteral("props_ps"));
                    QJsonObject outlet_tool;
                    outlet_tool.insert(QStringLiteral("role"), QStringLiteral("tool"));
                    outlet_tool.insert(QStringLiteral("name"), QStringLiteral("props_ps"));
                    outlet_tool.insert(QStringLiteral("content"), outlet_result);
                    messages_.append(outlet_tool);
                    names.append(QStringLiteral("props_ps"));
                }
            }
        }
        if (last_round) {
            cap_nudged_ = true;
            push_user(QStringLiteral("Больше функции не вызывай. Перепиши числовые поля последнего ответа функции."));
        }
        AgentStep step;
        step.callModel = true;
        step.status    = QStringLiteral("Считаю…");
        return step;
    }

    QString text         = plain_answer(message.value(QStringLiteral("content")).toString());
    bool lookup_injected = false;
    if (theory_only && !lookup_used_) {
        const QString routed = route_card_id(question_);
        if (!routed.isEmpty()) {
            QJsonObject args;
            args.insert(QStringLiteral("id"), routed);
            args.insert(QStringLiteral("query"), routed);
            const QString result = run_tool(QStringLiteral("lookup"), args);
            tool_text_.append(result);
            tool_used_   = true;
            lookup_used_ = true;
            tools_.append(QStringLiteral("lookup"));
            lookup_injected = true;
            thought_.append(QStringLiteral("Смотрю справочник.\n"));
        }
    }
    const bool scope = asks_scope(question_);
    if (text.trimmed().isEmpty() && !route_nudged_ && !theory_only && !scope && asks_formula(question_)) {
        const QString routed = route_formula_id(question_);
        if (!routed.isEmpty() && !tools_.contains(QStringLiteral("formula:") + routed)) {
            route_nudged_ = true;
            QJsonObject args;
            args.insert(QStringLiteral("id"), routed);
            fill_formula_args(args, question_);
            const QString result = run_tool(QStringLiteral("formula"), args);
            tool_text_.append(result);
            tool_used_    = true;
            formula_used_ = true;
            tools_.append(QStringLiteral("formula"));
            tools_.append(QStringLiteral("formula:") + routed);
            push_user(QStringLiteral("formula id %1 уже посчитана: %2. Перепиши её числовое поле и ничего не вычисляй.")
                          .arg(routed, result));
            AgentStep step;
            step.callModel = true;
            step.status    = QStringLiteral("Переписываю поле формулы…");
            return step;
        }
    }
    if (!nudged_ && scope && !says_refusal(text)) {
        nudge(text, lookup_used_
                        ? QStringLiteral("Скажи, что лицензионный расчёт пучка сюда не входит и его нельзя заменить. "
                                         "biasi и dnbr не вызывай.")
                        : QStringLiteral("Это вне каталога. Вызови lookup про границу применимости и скажи, что расчёт "
                                         "пучка сюда не входит. biasi и dnbr не вызывай."));
        AgentStep step;
        step.callModel = true;
        step.status    = QStringLiteral("Смотрю границу каталога…");
        return step;
    }
    if (!nudged_ && theory_only && !lookup_used_) {
        nudge(text.isEmpty() ? QStringLiteral("нет карточки") : text,
              QStringLiteral("Сначала lookup с коротким query. Объясни по body карточки и назови cite. "
                             "Число, если оно нужно, возьми отдельной функцией."));
        AgentStep step;
        step.callModel = true;
        step.status    = QStringLiteral("Смотрю справочник…");
        return step;
    }
    if (!nudged_ && !theory_only && !scope && asks_formula(question_) && !formula_used_) {
        nudge(text, QStringLiteral("Возьми formula. Если id неясен, сначала topic или query и выбери id из списка. "
                                   "Затем вызови formula с этим id и числами вопроса. Перепиши числовое поле ответа. "
                                   "Другую формулу не подставляй."));
        AgentStep step;
        step.callModel = true;
        step.status    = QStringLiteral("Считаю по IF97…");
        return step;
    }
    if (!id_nudged_ && !theory_only && !scope && asks_formula(question_) && formula_used_) {
        bool named = false;
        for (const QString& tool : tools_) {
            if (tool.startsWith(QStringLiteral("formula:")) && tool.size() > 8) {
                named = true;
                break;
            }
        }
        if (!named) {
            id_nudged_ = true;
            nudge(text, QStringLiteral(
                            "Повтори formula с коротким id из инструкции, без описания. "
                            "Диттус dittus_boelter, Михеев mikheev, Гниелински gnielinski, Биази biasi, "
                            "Кутателадзе kutateladze, Зубер zuber, Дарси darcy, Блазиус blasius, Рейнольдс reynolds, "
                            "Ренкин rankine, остаточное decay_heat, насос pump, lmtd, паросодержание void_hom, "
                            "труба nusselt_tube, таблетка fuel_pellet, парогенератор sg_power, ячейка bundle_dh, "
                            "нивелирный head, Жуковский joukowsky."));
            AgentStep step;
            step.callModel = true;
            step.status    = QStringLiteral("Уточняю id формулы…");
            return step;
        }
    }
    if (chain_left_ > 0 && !theory_only && asks_superheat(question_) && !tools_.contains(QStringLiteral("props_ps"))) {
        --chain_left_;
        chain_nudged_ = true;
        nudge(text,
              QStringLiteral("Вход задан температурой, не сухостью. Сначала props_pt, из ответа возьми s_kJ_kgK "
                             "и вызови props_ps(p2, это s). isentropic_px не вызывай. Перепиши h и s на выходе."));
        AgentStep step;
        step.callModel = true;
        step.status    = QStringLiteral("Считаю изоэнтропу по температуре…");
        return step;
    }
    if (!nudged_ && !theory_only && asks_isobaric(question_) && !isobaric_used_) {
        nudge(text, QStringLiteral("Для изобарного нагрева в цилиндре вызови isobaric_heat(m_kg, p_MPa, x, T2_C) "
                                   "и перепиши v1_m3_kg, h2_kJ_kg, Q_kJ, dU_kJ, L_kJ. "
                                   "h2 — энтальпия, не u. v1 — начальный объём, не v2."));
        AgentStep step;
        step.callModel = true;
        step.status    = QStringLiteral("Считаю по IF97…");
        return step;
    }
    if (!nudged_ && !theory_only && asks_expansion(question_) && !isentropic_used_) {
        nudge(text, QStringLiteral("Для изоэнтропного расширения вызови isentropic_px(p1_MPa, x, p2_MPa) и перепиши "
                                   "h1_kJ_kg, x2, h2_kJ_kg, l_kJ_kg. Сухость x в энтропию не подставляй."));
        AgentStep step;
        step.callModel = true;
        step.status    = QStringLiteral("Считаю по IF97…");
        return step;
    }
    if (!ground_nudged_ && !theory_only && tool_used_ && !answer_is_grounded(text, tool_text_, question_)) {
        freeze_first();
        ground_nudged_ = true;
        push_assistant(text);
        push_user(
            QStringLiteral("В ответе есть число, которого нет в ответах функций. "
                           "Перепиши только их поля. Новое число не вычисляй."));
        AgentStep step;
        step.callModel = true;
        step.status    = QStringLiteral("Сверяю числа с функциями…");
        return step;
    }
    if (!card_nudged_ && !lookup_injected && lookup_used_ && theory_only &&
        answer_has_anchor(route_card_id(question_), text) && !card_is_retold(text, tool_text_, question_)) {
        freeze_first();
        card_nudged_ = true;
        push_assistant(text);
        QString card_prompt = QStringLiteral(
            "Перескажи body первой карточки и назови cite. Термины карточки сохрани. "
            "Формулу, которой нет в body, не пиши.");
        if (question_.contains(QString::fromUtf8("критическ"))) {
            card_prompt += QStringLiteral(" Координаты критической точки не пиши.");
        }
        push_user(card_prompt);
        AgentStep step;
        step.callModel = true;
        step.status    = QStringLiteral("Сверяю ответ со справочником…");
        return step;
    }
    if (!args_nudged_ && formula_used_ && tool_text_.contains(QString::fromUtf8("нужн")) &&
        !tool_has_value(tool_text_)) {
        freeze_first();
        args_nudged_ = true;
        push_assistant(text);
        push_user(QStringLiteral(
            "Повтори formula с тем же id. Каждое число вопроса передай одноимённым полем: p_MPa, T_C, d_m, G, x, "
            "Re, L_m, dp_Pa, t_s, T_op_s, Q_m3_s, eta, dT1_K, dT2_K, q_l_W_m, lambda_W_mK. "
            "Не пиши, что точка вне области."));
        AgentStep step;
        step.callModel = true;
        step.status    = QStringLiteral("Повторяю формулу с числами…");
        return step;
    }
    if (!error_nudged_ && !scope && tool_text_.contains(QString::fromUtf8("вне области")) &&
        !tool_has_value(tool_text_) && !says_tool_error(text)) {
        freeze_first();
        error_nudged_ = true;
        push_assistant(text);
        push_user(QStringLiteral("Функция вернула error. Напиши, что точка вне области, и не подставляй число."));
        AgentStep step;
        step.callModel = true;
        step.status    = QStringLiteral("Передаю ошибку функции…");
        return step;
    }
    if (!quote_nudged_ && formula_used_) {
        const QString prompt = quote_prompt(text, tool_text_, question_);
        if (!prompt.isEmpty()) {
            quote_nudged_ = true;
            nudge(text, prompt);
            AgentStep step;
            step.callModel = true;
            step.status    = QStringLiteral("Переписываю поле функции…");
            return step;
        }
    }
    if (!crit_nudged_ && question_.contains(QString::fromUtf8("критическ")) && states_critical(text)) {
        crit_nudged_ = true;
        nudge(text, QStringLiteral("Координаты критической точки не пиши: в карточке и в полях функций их нет. "
                                   "Перескажи карточку и назови cite."));
        AgentStep step;
        step.callModel = true;
        step.status    = QStringLiteral("Убираю координаты критической точки…");
        return step;
    }
    if (!empty_nudged_ && !theory_only && tool_used_ && text.trimmed().isEmpty()) {
        freeze_first();
        empty_nudged_ = true;
        push_assistant(text);
        push_user(QStringLiteral(
                      "Ответ пустой. Перепиши число из последнего ответа функции, как оно записано, с единицей: ") +
                  tool_text_.right(500));
        AgentStep step;
        step.callModel = true;
        step.status    = QStringLiteral("Жду число из функции…");
        return step;
    }
    if (!nudged_ && !theory_only && !scope && !tool_used_ && asks_number(question_)) {
        nudge(text, QStringLiteral("Число возьми из функции. Вызови её и ответь значением из ответа, с единицей."));
        AgentStep step;
        step.callModel = true;
        step.status    = QStringLiteral("Считаю по IF97…");
        return step;
    }

    if (!theory_only && tool_used_) {
        const ToolField field    = answer_field(tool_text_, question_);
        const bool has_field     = !field.ok || quoted_value(text, field.value);
        const bool grounded      = answer_is_grounded(text, tool_text_, question_);
        const bool thin          = text.count(QLatin1Char('.')) + text.count(QLatin1Char('\n')) < 2;
        const OutletState outlet = asks_superheat(question_) ? isentropic_outlet(tool_text_) : OutletState{};
        const bool has_outlet    = !outlet.ok || (quoted_value(text, outlet.h) && quoted_value(text, outlet.s));
        if (!has_field || !grounded || !has_outlet || thin) {
            QString story = written_solution(tools_, tool_text_);
            if (outlet.ok && (!quoted_value(story, outlet.h) || !quoted_value(story, outlet.s))) {
                story += QStringLiteral("\nЭнтальпия на выходе %1 кДж/кг, энтропия %2 кДж/(кг·К).")
                             .arg(show_num(outlet.h_token), show_num(outlet.s_token));
            }
            if (field.ok && !asks_superheat(question_) && !quoted_value(story, field.value)) {
                const QByteArray key_bytes = field.key.toUtf8();
                const QString phrase       = field_phrase(key_bytes.constData(), field.token);
                story += phrase.isEmpty() ? QStringLiteral("\nИтог %1.").arg(show_num(field.token))
                                          : QStringLiteral("\n") + phrase + QLatin1Char('.');
            }
            if (story.size() >= 40) {
                text          = story;
                quote_nudged_ = true;
            }
            else if (field.ok && (!has_field || !grounded)) {
                const QByteArray key_bytes = field.key.toUtf8();
                const QString phrase       = field_phrase(key_bytes.constData(), field.token);
                text                       = phrase.isEmpty() ? QStringLiteral("Итог %1.").arg(show_num(field.token))
                                                              : phrase + QLatin1Char('.');
                quote_nudged_              = true;
            }
        }
    }
    const QString routed_id = route_card_id(question_);
    const bool anchored     = answer_has_anchor(routed_id, text);
    if (routed_id == QStringLiteral("critical") && lookup_used_) {
        const bool invented = states_critical(text);
        const bool retold   = card_is_retold(text, tool_text_, question_);
        const QString body  = card_publication(tool_text_, question_);
        if (body.size() >= 40 && !states_critical(body) && (invented || !retold || !anchored)) {
            text         = body;
            crit_nudged_ = true;
        }
    }
    else if (theory_only && lookup_used_ &&
             (!card_is_retold(text, tool_text_, question_) || !answer_is_grounded(text, tool_text_, question_) ||
              !anchored)) {
        const QString body = card_publication(tool_text_, question_);
        if (body.size() >= 40) {
            text         = body;
            card_nudged_ = true;
        }
    }
    if (asks_scope(question_) && !says_refusal(text)) {
        if (!lookup_used_) {
            QJsonObject args;
            args.insert(QStringLiteral("id"), QStringLiteral("scope"));
            args.insert(QStringLiteral("query"), QStringLiteral("scope"));
            const QString result = run_tool(QStringLiteral("lookup"), args);
            tool_text_.append(result);
            tool_used_   = true;
            lookup_used_ = true;
            tools_.append(QStringLiteral("lookup"));
        }
        const QString body = card_publication(tool_text_, question_);
        if (body.size() >= 40 && says_refusal(body)) {
            text         = body;
            card_nudged_ = true;
        }
    }

    freeze_first();
    push_assistant(text);
    AgentStep step;
    step.answer = text;
    step.status = QStringLiteral("Готово. Можно спросить ещё.");
    return step;
}
}
