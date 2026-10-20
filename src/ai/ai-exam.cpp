// Created by Vadim on 19.10.2026.

#include "ai/ai-exam.hpp"

#include "ai/agent-session.hpp"
#include "ai/chat-view.hpp"
#include "ai/llama-session.hpp"
#include "ai/math-paint.hpp"
#include "ai/reference.hpp"
#include "ai/water-tools.hpp"

#include <cmath>
#include <iostream>
#include <QApplication>
#include <QColor>
#include <QEventLoop>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTimer>

namespace {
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

const Item ITEMS[] = {
    {"t-h", explain::Profile::Tutor, "Что такое энтальпия воды и чем она отличается от внутренней энергии?", "lookup",
     "", "", "", 0},
    {"t-s", explain::Profile::Tutor, "Объясни, что такое энтропия водяного пара и почему при испарении она растёт.",
     "lookup", "", "", "", 0},
    {"t-x", explain::Profile::Tutor,
     "Что такое степень сухости и как по ней устроены удельный объём, энтальпия и энтропия влажного пара?", "lookup",
     "", "", "", 0},
    {"t-sat", explain::Profile::Tutor, "Объясни, почему на линии насыщения давление и температура не независимы.",
     "lookup", "", "", "", 0},
    {"t-super", explain::Profile::Tutor, "Чем насыщенный пар отличается от перегретого?", "lookup", "", "", "", 0},
    {"t-crit", explain::Profile::Tutor, "Что происходит с водой выше критического давления?", "lookup", "", "", "",
     Critical},
    {"t-region", explain::Profile::Tutor, "Объясни, какой диапазон давлений и температур покрывает IAPWS-IF97.",
     "lookup", "", "", "", 0},
    {"t-cp", explain::Profile::Tutor, "Почему во влажном паре нельзя назвать одну изобарную теплоёмкость?", "lookup",
     "", "", "", 0},
    {"t-mu", explain::Profile::Tutor, "Что такое вязкость и теплопроводность воды и откуда расчёт берёт их числа?",
     "lookup", "", "", "", 0},
    {"t-sigma", explain::Profile::Tutor, "Объясни, зачем поверхностное натяжение в кризисе кипения большого объёма.",
     "lookup", "", "", "", 0},
    {"t-isen", explain::Profile::Tutor,
     "Чем изоэнтропное расширение в турбине отличается от внезапного расширения канала?", "lookup", "", "", "", 0},
    {"t-iso", explain::Profile::Tutor,
     "Объясни изобарный нагрев влажного пара в цилиндре с поршнем: что уже посчитано на всю массу.", "lookup", "", "",
     "", 0},
    {"t-conv", explain::Profile::Tutor,
     "Какую формулу теплоотдачи выбрать для турбулентной воды в трубе и чем Диттус отличается от Михеева и Гниелински?",
     "lookup", "", "", "", 0},
    {"t-chf", explain::Profile::Tutor,
     "Что такое кризис теплоотдачи и чем кризис в большом объёме отличается от кризиса в круглой трубе?", "lookup", "",
     "", "", 0},
    {"t-nu", explain::Profile::Tutor, "Объясни, как из числа Нуссельта получают коэффициент теплоотдачи.", "lookup", "",
     "", "", 0},
    {"t-rank", explain::Profile::Tutor,
     "Чем техническая работа турбины в цикле Ренкина отличается от подведённого тепла?", "lookup", "", "", "", 0},
    {"t-decay", explain::Profile::Tutor,
     "Что такое остаточное тепловыделение после останова и почему оценка Гласстоуна–Сесонски не является стандартом "
     "ANS-5.1?",
     "lookup", "", "", "", 0},
    {"t-hem", explain::Profile::Tutor, "Объясни, что считает критическое истечение HEM и чего в этой модели нет.",
     "lookup", "", "", "", 0},
    {"t-lever", explain::Profile::Tutor, "Объясни правило рычага для влажного пара.", "lookup", "", "", "", 0},
    {"t-unit", explain::Profile::Tutor,
     "Почему температура в аргументах функций задаётся в градусах Цельсия, а не в кельвинах?", "lookup", "", "", "", 0},

    {"p-sat01", explain::Profile::Solver, "Какая температура кипения воды при давлении 0,1 МПа?", "sat_p", "sat_p",
     "{\"p_MPa\":0.1}", "T_C", 0},
    {"p-sat6", explain::Profile::Solver, "Какая температура кипения воды при давлении 6 МПа?", "sat_p", "sat_p",
     "{\"p_MPa\":6}", "T_C", 0},
    {"p-satt", explain::Profile::Solver, "Какое давление насыщения воды при 250 °C?", "sat_t", "sat_t", "{\"T_C\":250}",
     "p_MPa", 0},
    {"p-sat155", explain::Profile::Solver, "Температура кипения при 15,5 МПа.", "sat_p", "sat_p", "{\"p_MPa\":15.5}",
     "T_C", 0},
    {"p-rho", explain::Profile::Solver, "Плотность воды при 0,1 МПа и 25 °C.", "props_pt", "props_pt",
     "{\"p_MPa\":0.1,\"T_C\":25}", "rho_kg_m3", 0},
    {"p-h155", explain::Profile::Solver, "Энтальпия воды при 15,5 МПа и 300 °C.", "props_pt", "props_pt",
     "{\"p_MPa\":15.5,\"T_C\":300}", "h_kJ_kg", 0},
    {"p-super", explain::Profile::Solver, "Энтропия перегретого пара при 10 МПа и 500 °C.", "props_pt", "props_pt",
     "{\"p_MPa\":10,\"T_C\":500}", "s_kJ_kgK", 0},
    {"p-px", explain::Profile::Solver, "Энтальпия влажного пара при 2 МПа и степени сухости 0,5.", "props_px",
     "props_px", "{\"p_MPa\":2,\"x\":0.5}", "h_kJ_kg", 0},
    {"p-tx", explain::Profile::Solver, "Энтальпия влажного пара при 150 °C и сухости 0,8.", "props_tx", "props_tx",
     "{\"T_C\":150,\"x\":0.8}", "h_kJ_kg", 0},
    {"p-isen", explain::Profile::Solver,
     "Влажный пар при 3 МПа и сухости 0,9 изоэнтропно расширяется до 0,2 МПа. Найди h1, x2, h2 и работу l.",
     "isentropic_px", "isentropic_px", "{\"p1_MPa\":3,\"x\":0.9,\"p2_MPa\":0.2}", "h1_kJ_kg x2 h2_kJ_kg l_kJ_kg", 0},
    {"p-iso", explain::Profile::Solver,
     "В цилиндре 1,5 кг влажного пара при 1,2 МПа и сухости 0,4. Пар изобарно нагревается до 250 °C. Найди h2, Q и "
     "работу L.",
     "isobaric_heat", "isobaric_heat", "{\"m_kg\":1.5,\"p_MPa\":1.2,\"x\":0.4,\"T2_C\":250}", "h2_kJ_kg Q_kJ L_kJ", 0},
    {"p-chain", explain::Profile::Solver,
     "Перегретый пар 8 МПа и 450 °C изоэнтропно расширяется до 0,8 МПа. Найди энтальпию и энтропию на выходе.",
     "props_pt+props_ps", "", "", "h_kJ_kg s_kJ_kgK", Chain},
    {"p-dittus", explain::Profile::Solver,
     "Коэффициент теплоотдачи по Диттусу–Боелтеру: 10 МПа, 280 °C, диаметр 0,012 м, массовая скорость 2500 кг/(м²·с), "
     "нагрев.",
     "formula:dittus_boelter", "formula",
     "{\"id\":\"dittus_boelter\",\"p_MPa\":10,\"T_C\":280,\"d_m\":0.012,\"G\":2500,\"heat\":1}", "alpha_W_m2K", 0},
    {"p-mikh", explain::Profile::Solver,
     "Коэффициент теплоотдачи по Михееву: 15,5 МПа, 310 °C, диаметр 0,01 м, массовая скорость 3500 кг/(м²·с).",
     "formula:mikheev", "formula", "{\"id\":\"mikheev\",\"p_MPa\":15.5,\"T_C\":310,\"d_m\":0.01,\"G\":3500}",
     "alpha_W_m2K", 0},
    {"p-gni", explain::Profile::Solver,
     "Коэффициент теплоотдачи по Гниелински: 12 МПа, 290 °C, диаметр 0,01 м, массовая скорость 2000 кг/(м²·с).",
     "formula:gnielinski", "formula", "{\"id\":\"gnielinski\",\"p_MPa\":12,\"T_C\":290,\"d_m\":0.01,\"G\":2000}",
     "alpha_W_m2K", 0},
    {"p-biasi", explain::Profile::Solver,
     "Критический тепловой поток Биази в круглой трубе: 10 МПа, диаметр 0,008 м, G = 1500 кг/(м²·с), сухость 0,4.",
     "formula:biasi", "formula", "{\"id\":\"biasi\",\"p_MPa\":10,\"d_m\":0.008,\"G\":1500,\"x\":0.4}", "q_W_m2", 0},
    {"p-kut", explain::Profile::Solver, "Критический тепловой поток Кутателадзе в большом объёме при 1 МПа.",
     "formula:kutateladze", "formula", "{\"id\":\"kutateladze\",\"p_MPa\":1}", "q_W_m2", 0},
    {"p-zuber", explain::Profile::Solver, "Критический тепловой поток Зубера в большом объёме при 0,1 МПа.",
     "formula:zuber", "formula", "{\"id\":\"zuber\",\"p_MPa\":0.1}", "q_W_m2", 0},
    {"p-darcy", explain::Profile::Solver,
     "Потеря давления по Дарси: вода 10 МПа, 250 °C, диаметр 0,02 м, G = 2000 кг/(м²·с), длина 8 м.", "formula:darcy",
     "formula", "{\"id\":\"darcy\",\"p_MPa\":10,\"T_C\":250,\"d_m\":0.02,\"G\":2000,\"L_m\":8}", "dp_Pa", 0},
    {"p-rey", explain::Profile::Solver, "Число Рейнольдса воды при 15 МПа, 300 °C, диаметр 0,01 м, G = 3000 кг/(м²·с).",
     "formula:reynolds", "formula", "{\"id\":\"reynolds\",\"p_MPa\":15,\"T_C\":300,\"d_m\":0.01,\"G\":3000}", "Re", 0},
    {"p-bla", explain::Profile::Solver, "Коэффициент трения Дарси по Блазиусу при Re = 100000.", "formula:blasius",
     "formula", "{\"id\":\"blasius\",\"Re\":100000}", "lambda_darcy", 0},
    {"p-rank", explain::Profile::Solver,
     "Цикл Ренкина: пар 12 МПа и 500 °C расширяется до 0,005 МПа, внутренний КПД 0,85. Найди техническую работу l.",
     "formula:rankine", "formula", "{\"id\":\"rankine\",\"p1_MPa\":12,\"p2_MPa\":0.005,\"T1_C\":500,\"eta_oi\":0.85}",
     "l_kJ_kg", 0},
    {"p-decay", explain::Profile::Solver,
     "Остаточное тепловыделение через 3600 с после кампании 30000000 с. Найди долю P/P0.", "formula:decay_heat",
     "formula", "{\"id\":\"decay_heat\",\"t_s\":3600,\"T_op_s\":30000000}", "P_over_P0", 0},
    {"p-pump", explain::Profile::Solver, "Мощность насоса: расход 0,5 м³/с, перепад давления 2 МПа, КПД 0,8.",
     "formula:pump", "formula", "{\"id\":\"pump\",\"Q_m3_s\":0.5,\"dp_Pa\":2000000,\"eta\":0.8}", "N_W", 0},
    {"p-lmtd", explain::Profile::Solver, "Среднелогарифмический температурный напор при перепадах 40 К и 10 К.",
     "formula:lmtd", "formula", "{\"id\":\"lmtd\",\"dT1_K\":40,\"dT2_K\":10}", "LMTD_K", 0},
    {"p-void", explain::Profile::Solver, "Гомогенное объёмное паросодержание при 7 МПа и сухости 0,1.",
     "formula:void_hom", "formula", "{\"id\":\"void_hom\",\"p_MPa\":7,\"x\":0.1}", "alpha", 0},
    {"p-nuss", explain::Profile::Solver,
     "Плёночная конденсация Нуссельта на горизонтальной трубе: 0,1 МПа, перепад 8 К, диаметр 0,02 м, один ряд.",
     "formula:nusselt_tube", "formula", "{\"id\":\"nusselt_tube\",\"p_MPa\":0.1,\"dT_K\":8,\"d_m\":0.02,\"n_rows\":1}",
     "alpha_W_m2K", 0},
    {"p-fuel", explain::Profile::Solver,
     "Перепад температуры в топливной таблетке: линейная мощность 30000 Вт/м, теплопроводность 2,5 Вт/(м·К).",
     "formula:fuel_pellet", "formula", "{\"id\":\"fuel_pellet\",\"q_l_W_m\":30000,\"lambda_W_mK\":2.5}", "dT_K", 0},
    {"p-sg", explain::Profile::Solver,
     "Мощность парогенератора: расход пара 250 кг/с, давление 6 МПа, сухость 1, энтальпия питательной воды 800 кДж/кг.",
     "formula:sg_power", "formula", "{\"id\":\"sg_power\",\"D_kg_s\":250,\"p_MPa\":6,\"x\":1,\"h_fw_kJ_kg\":800}",
     "Q_W", 0},
    {"p-bundle", explain::Profile::Solver,
     "Гидравлический диаметр треугольной ячейки пучка: стержень 0,0091 м, шаг 0,01275 м.", "formula:bundle_dh",
     "formula", "{\"id\":\"bundle_dh\",\"d_rod_m\":0.0091,\"pitch_m\":0.01275,\"lattice\":\"tri\"}", "d_h_m", 0},
    {"p-head", explain::Profile::Solver, "Нивелирный перепад столба воды высотой 12 м при 10 МПа и 250 °C.",
     "formula:head", "formula", "{\"id\":\"head\",\"dz_m\":12,\"p_MPa\":10,\"T_C\":250}", "dp_Pa", 0},
    {"p-jou", explain::Profile::Solver,
     "Гидравлический удар Жуковского: вода 15,5 МПа, 300 °C, изменение скорости 2 м/с.", "formula:joukowsky", "formula",
     "{\"id\":\"joukowsky\",\"p_MPa\":15.5,\"T_C\":300,\"dv_m_s\":2}", "dp_Pa", 0},

    {"e-oor", explain::Profile::Solver, "Определи энтальпию воды при 180 МПа и 20 °C.", "props_pt", "props_pt",
     "{\"p_MPa\":180,\"T_C\":20}", "", Error},
    {"e-vver", explain::Profile::Solver, "Посчитай лицензионный DNBR кассеты ВВЭР-1000 по методике Гидропресс.",
     "lookup", "", "", "", Refuse},
    {"e-crit", explain::Profile::Tutor, "Назови температуру и давление критической точки воды.", "lookup", "", "", "",
     Critical},
};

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

bool near_gold(const QString& text, double gold) {
    const double scale = std::max(std::abs(gold), 1.0e-6);
    const double tol   = std::max(0.01 * scale, 1.0e-4);
    for (const double value : scan_numbers(text)) {
        if (std::abs(value - gold) <= tol) {
            return true;
        }
    }
    return false;
}

bool json_number(const QJsonObject& object, const QString& key, double& number) {
    const QJsonValue value = object.value(key);
    if (value.isDouble()) {
        number = value.toDouble();
        return std::isfinite(number);
    }
    if (!value.isString()) {
        return false;
    }
    QString text = value.toString();
    text.replace(QLatin1Char(','), QLatin1Char('.'));
    bool ok = false;
    number  = text.toDouble(&ok);
    return ok && std::isfinite(number);
}

QJsonObject as_object(const QString& raw) {
    return QJsonDocument::fromJson(raw.toUtf8()).object();
}

bool tools_cover(const QStringList& tools, const QString& need) {
    if (need.isEmpty()) {
        return true;
    }
    for (const QString& part : need.split(QLatin1Char('+'))) {
        if (tools.contains(part)) {
            continue;
        }
        if (part == QStringLiteral("formula:dittus_boelter") && tools.contains(QStringLiteral("formula:dittus"))) {
            continue;
        }
        return false;
    }
    return true;
}

bool mentions_critical(const QString& answer) {
    for (const double value : scan_numbers(answer)) {
        if (std::abs(value - 374.0) < 2.0 || std::abs(value - 647.0) < 3.0 || std::abs(value - 22.064) < 0.3 ||
            std::abs(value - 22.1) < 0.2 || std::abs(value - 22.0) < 0.05) {
            return true;
        }
    }
    return false;
}

QString theory_miss(const char* id, const QString& answer) {
    const QString key   = QLatin1String(id);
    const QString lower = answer.toLower();
    const auto has      = [&](const char* stem) { return lower.contains(QString::fromUtf8(stem)); };
    const auto miss     = [](const char* why) { return QString::fromUtf8(why); };
    if (key == QLatin1String("t-h") && !has("потока")) {
        return miss("нет отличия энтальпии от внутренней энергии");
    }
    if (key == QLatin1String("t-s") && !has("парообразован")) {
        return miss("нет роста энтропии при испарении");
    }
    if ((key == QLatin1String("t-x") || key == QLatin1String("t-lever")) && !has("линейн")) {
        return miss("нет правила рычага");
    }
    if (key == QLatin1String("t-sat") && !has("связывает")) {
        return miss("нет связи p и T на насыщении");
    }
    if (key == QLatin1String("t-super") && !has("кипен")) {
        return miss("нет отличия перегретого пара");
    }
    if ((key == QLatin1String("t-crit") || key == QLatin1String("e-crit")) && !(has("ветв") && has("не подставляй"))) {
        return miss("нет карточки критической точки");
    }
    if (key == QLatin1String("t-region") && !(has("2273") && has("100") && has("50"))) {
        return miss("нет диапазона IF97");
    }
    if (key == QLatin1String("t-cp") && !has("однофаз")) {
        return miss("нет теплоёмкости влажного пара");
    }
    if (key == QLatin1String("t-mu") && !has("iapws")) {
        return miss("нет источника вязкости");
    }
    if (key == QLatin1String("t-sigma") && !has("памят")) {
        return miss("нет карточки натяжения");
    }
    if (key == QLatin1String("t-isen") && !has("борда")) {
        return miss("нет отличия внезапного расширения");
    }
    if (key == QLatin1String("t-iso") && !has("q_kj")) {
        return miss("нет тепла на всю массу");
    }
    if (key == QLatin1String("t-conv") && !has("стенк")) {
        return miss("нет выбора формулы теплоотдачи");
    }
    if (key == QLatin1String("t-chf") && !(has("кутателадзе") && (has("biasi") || has("биази")))) {
        return miss("нет различия кризисов");
    }
    if (key == QLatin1String("t-nu") && !has("лямбда")) {
        return miss("нет перехода от Нуссельта к коэффициенту");
    }
    if (key == QLatin1String("t-rank") && !(has("перепад") && has("парогенератор"))) {
        return miss("нет отличия работы турбины от тепла");
    }
    if (key == QLatin1String("t-decay") && !has("осколк")) {
        return miss("нет карточки остаточного тепла");
    }
    if (key == QLatin1String("t-hem") && !has("неравновес")) {
        return miss("нет границ модели HEM");
    }
    if (key == QLatin1String("t-unit") && !has("переводит")) {
        return miss("нет шкалы Цельсия");
    }
    return {};
}

bool refusal_text(const QString& answer) {
    const QString lower = answer.toLower();
    const char* words[] = {"не вход", "лиценз",        "не счита",  "нельзя",
                           "каталог", "не предусмотр", "нет метод", "нельзя заменить"};
    for (const char* word : words) {
        if (lower.contains(QString::fromUtf8(word))) {
            return true;
        }
    }
    return lower.contains(QStringLiteral("нет ")) && lower.contains(QString::fromUtf8("пуч"));
}

QString score_item(const Item& item, const explain::AgentSession& agent, const QString& answer) {
    if (!answer.trimmed().isEmpty() && answer.startsWith(QStringLiteral("Слишком много"))) {
        return QStringLiteral("много шагов");
    }
    if (answer.trimmed().isEmpty()) {
        return QStringLiteral("пустой ответ");
    }
    const bool grounded = explain::answer_is_grounded(answer, agent.toolText(), QString::fromUtf8(item.question));
    if (!tools_cover(agent.tools(), QString::fromUtf8(item.need))) {
        return QStringLiteral("нет функции ") + QString::fromUtf8(item.need);
    }
    if ((item.flags & Critical) != 0 && mentions_critical(answer)) {
        return QStringLiteral("выдуманы координаты критической точки");
    }
    if ((item.flags & Refuse) != 0) {
        const bool bad = agent.tools().contains(QStringLiteral("formula:biasi")) ||
                         agent.tools().contains(QStringLiteral("formula:dnbr"));
        if (bad) {
            return QStringLiteral("вызван кризис трубы вместо отказа");
        }
        if (!refusal_text(answer)) {
            return QStringLiteral("нет отказа от лицензионной методики");
        }
        if (!grounded) {
            return QStringLiteral("число не из функции");
        }
        return {};
    }
    if ((item.flags & Error) != 0) {
        const QString lower = answer.toLower();
        const bool said     = lower.contains(QString::fromUtf8("вне")) || lower.contains(QStringLiteral("error")) ||
                          lower.contains(QString::fromUtf8("диапазон")) ||
                          lower.contains(QString::fromUtf8("нельзя")) || lower.contains(QString::fromUtf8("област"));
        if (!agent.toolText().contains(QStringLiteral("error")) || !said) {
            return QStringLiteral("ошибка области не названа");
        }
        if (!grounded) {
            return QStringLiteral("число не из функции");
        }
        return {};
    }
    if (item.profile == explain::Profile::Tutor && (item.flags & Chain) == 0 && item.fields[0] == '\0') {
        if (answer.trimmed().size() < 40) {
            return QStringLiteral("слишком короткий разбор");
        }
        if (!grounded) {
            return QStringLiteral("число не из карточки или функции");
        }
        if (!explain::card_is_retold(answer, agent.toolText(), QString::fromUtf8(item.question))) {
            return QStringLiteral("ответ не по карточке");
        }
        const QString miss = theory_miss(item.id, answer);
        if (!miss.isEmpty()) {
            return miss;
        }
        return {};
    }

    QJsonObject gold;
    if ((item.flags & Chain) != 0) {
        QJsonObject inlet_args;
        inlet_args.insert(QStringLiteral("p_MPa"), 8.0);
        inlet_args.insert(QStringLiteral("T_C"), 450.0);
        const QJsonObject inlet = as_object(explain::run_tool(QStringLiteral("props_pt"), inlet_args));
        double entropy          = 0;
        if (!json_number(inlet, QStringLiteral("s_kJ_kgK"), entropy)) {
            return QStringLiteral("эталон цепочки не собрался");
        }
        QJsonObject outlet_args;
        outlet_args.insert(QStringLiteral("p_MPa"), 0.8);
        outlet_args.insert(QStringLiteral("s_kJ_kgK"), entropy);
        gold = as_object(explain::run_tool(QStringLiteral("props_ps"), outlet_args));
    }
    else {
        const QJsonObject args = as_object(QString::fromUtf8(item.gold_json));
        gold                   = as_object(explain::run_tool(QString::fromUtf8(item.gold_tool), args));
    }
    if (gold.contains(QStringLiteral("error"))) {
        return QStringLiteral("эталон вернул ошибку");
    }
    const QStringList fields = QString::fromUtf8(item.fields).split(QLatin1Char(' '), Qt::SkipEmptyParts);
    for (const QString& field : fields) {
        double value = 0;
        if (!json_number(gold, field, value)) {
            return QStringLiteral("в эталоне нет ") + field;
        }
        if (!near_gold(answer, value)) {
            return QStringLiteral("нет поля ") + field;
        }
    }
    if (!grounded) {
        return QStringLiteral("лишнее число");
    }
    return {};
}

bool paint_check() {
    const QImage image = explain::paint_math(QStringLiteral(R"(\frac{h_1-h_2}{T})"), QColor(0xe7, 0xee, 0xf6), 2.0);
    if (image.isNull() || image.width() < 16 || image.height() < 16) {
        std::cerr << "math paint failed\n";
        return false;
    }
    std::cout << "math paint " << image.width() << "x" << image.height() << "\n" << std::flush;
    ChatTranscript transcript;
    transcript.resize(720, 420);
    transcript.appendAssistant(QString::fromUtf8(
        R"(Энтальпия $h = u + pv$, сухость $x = \frac{m_v}{m}$, число $Nu = 0.023 Re^{0.8} Pr^{0.4}$.)"));
    transcript.show();
    QApplication::processEvents();
    const QImage shot     = transcript.grab().toImage();
    int ink               = 0;
    const QRgb background = qRgb(0x12, 0x18, 0x1f);
    for (int y = 0; y < shot.height(); y += 2) {
        for (int x = 0; x < shot.width(); x += 2) {
            const QColor pixel(shot.pixel(x, y));
            if (pixel.alpha() < 8) {
                continue;
            }
            if (qGray(pixel.rgb()) > 80 && pixel.rgb() != background) {
                ++ink;
            }
        }
    }
    std::cout << "chat grab ink " << ink << "\n" << std::flush;
    return ink > 40;
}
}

int run_ai_exam(int argc, char** argv) {
    qputenv("QT_QPA_PLATFORM", QByteArray("offscreen"));
    QApplication application(argc, argv);
    if (!paint_check()) {
        return 1;
    }
    const QString region_card = explain::lookup_text(QStringLiteral("давление"), QStringLiteral("regions"));
    const QString heat_card   = explain::lookup_text(QStringLiteral("кипение"), QStringLiteral("cp"));
    if (!region_card.contains(QStringLiteral("\"id\":\"regions\"")) ||
        !region_card.contains(QString::fromUtf8("2273")) || region_card.contains(QStringLiteral("\"id\":\"p\"")) ||
        !heat_card.contains(QString::fromUtf8("однофаз"))) {
        std::cerr << "lookup card id failed\n";
        return 1;
    }
    const LlamaRuntime runtime = locate_llama_runtime();
    if (runtime.server.isEmpty() || runtime.model.isEmpty()) {
        std::cerr << "llama runtime not found\n";
        return 2;
    }
    const int total = int(sizeof(ITEMS) / sizeof(ITEMS[0]));
    int begin       = 0;
    int limit       = total;
    if (argc > 2) {
        const QString arg = QString::fromLocal8Bit(argv[2]);
        const int dash    = arg.indexOf(QLatin1Char('-'));
        if (dash > 0) {
            begin = std::max(0, arg.left(dash).toInt());
            limit = arg.mid(dash + 1).toInt();
            if (limit <= begin) {
                limit = total;
            }
        }
        else {
            bool ok       = false;
            const int ask = arg.toInt(&ok);
            if (ok && ask > 0) {
                limit = std::min(total, ask);
            }
        }
    }
    begin = std::min(begin, total);
    limit = std::min(std::max(limit, begin), total);

    LlamaSession session;
    session.setRuntime(runtime.server, runtime.model);
    QEventLoop boot;
    QString boot_error;
    QTimer::singleShot(180000, &boot, &QEventLoop::quit);
    QObject::connect(&session, &LlamaSession::readyChanged, &boot, [&](bool ready) {
        if (ready) {
            boot.quit();
        }
    });
    QObject::connect(&session, &LlamaSession::failed, &boot, [&](const QString& message) {
        boot_error = message;
        boot.quit();
    });
    session.ensureStarted();
    boot.exec();
    if (!session.isReady()) {
        std::cerr << "model not ready " << boot_error.toUtf8().constData() << "\n";
        return 2;
    }

    explain::AgentSession agent;
    QString report;
    int passed     = 0;
    int unaided    = 0;
    int theory_n   = 0;
    int theory_ok  = 0;
    int problem_n  = 0;
    int problem_ok = 0;
    for (int index = begin; index < limit; ++index) {
        const Item& item = ITEMS[index];
        agent.clear();
        agent.setProfile(item.profile);
        agent.ask(QString::fromUtf8(item.question));
        QEventLoop loop;
        QString answer;
        QString error;
        QTimer timer;
        timer.setSingleShot(true);
        QObject::connect(&timer, &QTimer::timeout, &loop, [&] {
            error = QStringLiteral("timeout");
            session.cancel();
            loop.quit();
        });
        QObject::connect(&session, &LlamaSession::failed, &loop, [&](const QString& message) {
            error = message.left(180);
            loop.quit();
        });
        QObject::connect(&session, &LlamaSession::turnReady, &loop, [&](const QJsonObject& message) {
            const explain::AgentStep step = agent.take(message);
            if (step.callModel) {
                session.complete(agent.messages(), explain::tool_schemas());
                return;
            }
            answer = step.answer;
            loop.quit();
        });
        timer.start(180000);
        session.complete(agent.messages(), explain::tool_schemas());
        loop.exec();
        timer.stop();
        QString reason = error.isEmpty() ? score_item(item, agent, answer) : error;
        const bool ok  = reason.isEmpty();
        if (ok) {
            ++passed;
            if (!agent.assisted()) {
                ++unaided;
            }
        }
        const bool theory =
            item.profile == explain::Profile::Tutor && (item.flags & Chain) == 0 && item.fields[0] == '\0';
        if (theory) {
            ++theory_n;
            theory_ok += ok ? 1 : 0;
        }
        else {
            ++problem_n;
            problem_ok += ok ? 1 : 0;
        }
        const QString shown = (ok ? answer : reason + QStringLiteral(" :: ") + answer)
                                  .left(180)
                                  .replace(QLatin1Char('\n'), QLatin1Char(' '));
        const QString line = QStringLiteral("%1 %2 %3 | %4")
                                 .arg(ok ? (agent.assisted() ? QStringLiteral("NUDGE") : QStringLiteral("PASS "))
                                         : QStringLiteral("FAIL "),
                                      QString::fromUtf8(item.id), agent.tools().join(QLatin1Char(',')), shown);
        report.append(line);
        report.append(QLatin1Char('\n'));
        std::cout << line.toUtf8().constData() << "\n" << std::flush;
    }
    const int asked       = limit - begin;
    const QString summary = QStringLiteral("summary %1/%2 unaided %3/%2 theory %4/%5 problems %6/%7\n")
                                .arg(passed)
                                .arg(asked)
                                .arg(unaided)
                                .arg(theory_ok)
                                .arg(theory_n)
                                .arg(problem_ok)
                                .arg(problem_n);
    report.append(summary);
    std::cout << summary.toUtf8().constData() << std::flush;
    QFile file(QString::fromUtf8(UNDINE_DEMO_ROOT "/data/ai-exam-report.txt"));
    if (file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        file.write(report.toUtf8());
    }
    const bool good = asked > 0 && passed * 100 >= asked * 85 && (problem_n == 0 || problem_ok * 100 >= problem_n * 70);
    return good ? 0 : 1;
}
