// Created by Vadim on 19.10.2026.

#include "ai/trace-export.hpp"

#include "ai/water-chapter.hpp"
#include "ai/water-tools.hpp"

#include <cmath>
#include <iostream>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

namespace {
struct Field {
    const char* key;
    const char* label;
};

QString comma_num(const QString& text) {
    QString copy = text;
    copy.replace(QLatin1Char('.'), QLatin1Char(','));
    return copy;
}

QJsonObject parsed(const QString& body) {
    return QJsonDocument::fromJson(body.toUtf8()).object();
}

QString think_call(const QString& name, int index, int total) {
    if (name == QLatin1String("lookup")) {
        return QStringLiteral(
            "Вид: теория. Просят смысл, определение или зависимость, не число точки. "
            "props_pt не вызываю, температуру и давление не выдумываю. "
            "Цепочка: lookup, затем пересказ карточки.");
    }
    if (name == QLatin1String("sat_p")) {
        return QStringLiteral(
            "Вид: задача. Нужна температура кипения при давлении из вопроса. "
            "Цепочка: sat_p, поле T_C. Сам не считаю.");
    }
    if (name == QLatin1String("sat_t")) {
        return QStringLiteral(
            "Вид: задача. Нужно давление кипения при температуре из вопроса. "
            "Цепочка: sat_t, поле p_MPa. Сам не считаю.");
    }
    if (name == QLatin1String("isentropic_px")) {
        return QStringLiteral(
            "Вид: задача. Сухость на входе задана. Цепочка: одна функция isentropic_px. "
            "Сухость в энтропию не подставляю. Сам разность энтальпий не считаю.");
    }
    if (name == QLatin1String("isobaric_heat")) {
        return QStringLiteral(
            "Вид: задача. Изобарный нагрев в цилиндре. Цепочка: isobaric_heat. "
            "Q, dU и L уже на всю массу. Сам не считаю.");
    }
    if (name == QLatin1String("formula")) {
        return QStringLiteral(
            "Вид: задача. Коэффициент или поток считает formula с id по имени метода. "
            "Коэффициент из памяти не беру.");
    }
    if (name == QLatin1String("props_pt") && total > 1) {
        return QStringLiteral(
            "Вид: задача, цепочка. Вход задан давлением и температурой, сухости нет. "
            "isentropic_px не вызываю и x=0 не подставляю. Сначала props_pt, из ответа возьму s_kJ_kgK.");
    }
    if (name == QLatin1String("props_ps") && index > 1) {
        return QStringLiteral(
            "Вид: задача, следующий шаг. Энтропия уже в ответе функции, это не сухость. "
            "Цепочка: props_ps по s_kJ_kgK и давлению выхода. Сам не считаю.");
    }
    if (name == QLatin1String("props_px") || name == QLatin1String("props_tx")) {
        return QStringLiteral(
            "Вид: задача. Влажный пар задан сухостью. Цепочка: двухфазное состояние. "
            "Правило рычага считает функция, не я. Сам не считаю.");
    }
    return QStringLiteral("Вид: задача. Число берёт функция. Аргументы только из вопроса. Сам не считаю.");
}

QString think_answer(bool expect_error, bool card_only, bool card_then_number) {
    if (expect_error) {
        return QStringLiteral("Функция вернула error. Точка вне области. Число не подставляю.");
    }
    if (card_only) {
        return QStringLiteral(
            "Карточка открыта. Пересказываю body, cite и next_tool: смысл и направление зависимости. "
            "Чисел расчёта в карточке нет, свои не добавляю.");
    }
    if (card_then_number) {
        return QStringLiteral(
            "Сначала смысл карточки, затем только поля функции. Новую величину не вычисляю.");
    }
    return QStringLiteral("Числа только из ответа функции. Единицы из имени поля. Новую величину не вычисляю.");
}

QJsonObject call_message(const QString& name, const QJsonObject& args, const QString& id, const QString& think) {
    QJsonObject function;
    function.insert(QStringLiteral("name"), name);
    function.insert(QStringLiteral("arguments"), QString::fromUtf8(QJsonDocument(args).toJson(QJsonDocument::Compact)));
    QJsonObject call;
    call.insert(QStringLiteral("id"), id);
    call.insert(QStringLiteral("type"), QStringLiteral("function"));
    call.insert(QStringLiteral("function"), function);
    QJsonArray calls;
    calls.append(call);
    QJsonObject assistant;
    assistant.insert(QStringLiteral("role"), QStringLiteral("assistant"));
    assistant.insert(QStringLiteral("content"), QJsonValue());
    assistant.insert(QStringLiteral("tool_calls"), calls);
    assistant.insert(QStringLiteral("think"), think);
    return assistant;
}

QJsonObject tool_message(const QString& id, const QString& name, const QString& body) {
    QJsonObject tool;
    tool.insert(QStringLiteral("role"), QStringLiteral("tool"));
    tool.insert(QStringLiteral("tool_call_id"), id);
    tool.insert(QStringLiteral("name"), name);
    tool.insert(QStringLiteral("content"), body);
    return tool;
}

QString render_fields(const QJsonObject& object, const Field* fields, int count) {
    QStringList lines;
    for (int index = 0; index < count; ++index) {
        const QJsonValue value = object.value(QLatin1String(fields[index].key));
        if (value.isUndefined() || value.isNull()) {
            continue;
        }
        const QString text = value.isString() ? value.toString() : QString::number(value.toDouble(), 'g', 6);
        if (text.isEmpty()) {
            continue;
        }
        lines.append(QString::fromUtf8(fields[index].label).arg(comma_num(text)));
    }
    return lines.join(QStringLiteral(". "));
}

struct Step {
    QString name;
    QJsonObject args;
};

bool append_trace(QJsonArray& rows, explain::Profile profile, const QString& question, const QList<Step>& steps,
                  const Field* fields, int field_count, bool expect_error, const QString& preface = {}) {
    QJsonArray messages;
    QJsonObject system;
    system.insert(QStringLiteral("role"), QStringLiteral("system"));
    system.insert(QStringLiteral("content"), explain::system_text(profile));
    QJsonObject user;
    user.insert(QStringLiteral("role"), QStringLiteral("user"));
    user.insert(QStringLiteral("content"), question);
    messages.append(system);
    messages.append(user);

    QString meaning;
    QJsonObject last;
    int index            = 0;
    bool saw_lookup      = false;
    const int step_count = steps.size();
    for (const Step& step : steps) {
        const QString id     = QStringLiteral("call_%1").arg(++index);
        const QString result = explain::run_tool(step.name, step.args);
        if (step.name == QLatin1String("lookup")) {
            saw_lookup = true;
        }
        last                 = parsed(result);
        const bool failed    = last.contains(QStringLiteral("error"));
        if (failed != expect_error && index == steps.size()) {
            std::cerr << "trace failed: " << question.toStdString() << " -> " << result.toStdString() << "\n";
            return false;
        }
        if (failed && !expect_error) {
            std::cerr << "trace failed: " << question.toStdString() << " -> " << result.toStdString() << "\n";
            return false;
        }
        if (!failed && index < steps.size()) {
            const QJsonArray earlier = last.value(QStringLiteral("cards")).toArray();
            if (!earlier.isEmpty()) {
                const QString body = earlier.at(0).toObject().value(QStringLiteral("body")).toString();
                if (!body.isEmpty()) {
                    meaning += body;
                    meaning += QLatin1Char('\n');
                }
            }
        }
        messages.append(call_message(step.name, step.args, id, think_call(step.name, index, step_count)));
        messages.append(tool_message(id, step.name, result));
    }

    QJsonObject shown      = last;
    const QJsonArray cards = last.value(QStringLiteral("cards")).toArray();
    if (!cards.isEmpty()) {
        shown = cards.at(0).toObject();
    }
    QString answer;
    if (expect_error) {
        answer = last.value(QStringLiteral("error")).toString();
    }
    else {
        answer = meaning + preface + render_fields(shown, fields, field_count);
    }
    if (answer.isEmpty()) {
        std::cerr << "trace empty answer: " << question.toStdString() << "\n";
        return false;
    }
    const bool card_only = !steps.isEmpty() && steps.last().name == QLatin1String("lookup");
    QJsonObject assistant;
    assistant.insert(QStringLiteral("role"), QStringLiteral("assistant"));
    assistant.insert(QStringLiteral("content"), answer);
    assistant.insert(QStringLiteral("think"), think_answer(expect_error, card_only, saw_lookup && !card_only));
    messages.append(assistant);

    QJsonObject row;
    row.insert(QStringLiteral("profile"),
               profile == explain::Profile::Tutor ? QStringLiteral("tutor") : QStringLiteral("solver"));
    row.insert(QStringLiteral("messages"), messages);
    rows.append(row);
    return true;
}

QJsonObject num(std::initializer_list<std::pair<const char*, double>> values) {
    QJsonObject object;
    for (const auto& value : values) {
        object.insert(QLatin1String(value.first), value.second);
    }
    return object;
}

QString mpa_text(double pressure) {
    const int digits = std::abs(pressure - std::round(pressure)) < 1e-6 ? 0 : 1;
    return QString::number(pressure, 'f', digits).replace(QLatin1Char('.'), QLatin1Char(','));
}
}

int export_agent_traces(const QString& path) {
    QJsonObject lookup_args;
    lookup_args.insert(QStringLiteral("query"), QStringLiteral("энтальпия"));
    const QJsonObject enthalpy = parsed(explain::run_tool(QStringLiteral("lookup"), lookup_args));
    const QJsonArray cards     = enthalpy.value(QStringLiteral("cards")).toArray();
    if (cards.isEmpty() ||
        !cards.at(0).toObject().value(QStringLiteral("body")).toString().contains(QStringLiteral("энтальп"))) {
        std::cerr << "lookup enthalpy missed\n";
        return 1;
    }

    QJsonArray rows;
    int failed      = 0;
    const auto keep = [&](bool ok) {
        if (!ok) {
            ++failed;
        }
    };

    const Field sat_t_fields[] = {{"T_C", "Температура кипения %1 °C"},
                                  {"h_liquid_kJ_kg", "Энтальпия жидкости на линии насыщения %1 кДж/кг"},
                                  {"h_vapor_kJ_kg", "Энтальпия пара на линии насыщения %1 кДж/кг"}};
    const Field sat_p_fields[] = {{"T_C", "Температура на линии насыщения %1 °C"},
                                  {"p_MPa", "Давление кипения %1 МПа"},
                                  {"h_liquid_kJ_kg", "Энтальпия жидкости %1 кДж/кг"},
                                  {"h_vapor_kJ_kg", "Энтальпия пара %1 кДж/кг"}};
    const Field h_fields[]     = {{"phase", "Фаза: %1"},
                                  {"h_kJ_kg", "Энтальпия %1 кДж/кг"},
                                  {"s_kJ_kgK", "Энтропия %1 кДж/(кг·К)"},
                                  {"rho_kg_m3", "Плотность %1 кг/м³"}};
    const Field iso_fields[]   = {{"h1_kJ_kg", "Энтальпия на входе %1 кДж/кг"},
                                  {"x2", "Сухость на выходе %1"},
                                  {"h2_kJ_kg", "Энтальпия на выходе %1 кДж/кг"},
                                  {"l_kJ_kg", "Удельная работа %1 кДж/кг"}};
    const Field heat_fields[]  = {{"v1_m3_kg", "Начальный удельный объём %1 м³/кг"},
                                  {"h2_kJ_kg", "Энтальпия на выходе %1 кДж/кг"},
                                  {"Q_kJ", "Подведённая теплота %1 кДж"},
                                  {"dU_kJ", "Изменение внутренней энергии %1 кДж"},
                                  {"L_kJ", "Работа поршня %1 кДж"}};
    const Field alpha_fields[] = {{"alpha_W_m2K", "Коэффициент теплоотдачи %1 Вт/(м²·К)"}};
    const Field q_fields[]     = {{"q_W_m2", "Тепловой поток %1 Вт/м²"}};
    const Field drop_fields[]  = {{"lambda_darcy", "Коэффициент трения %1"}, {"dp_Pa", "Перепад давления %1 Па"}};
    const Field decay_fields[] = {{"P_over_P0", "Доля остаточной мощности %1"}};
    const Field work_fields[]  = {{"h1_kJ_kg", "Энтальпия на входе %1 кДж/кг"},
                                  {"l_kJ_kg", "Удельная работа %1 кДж/кг"}};
    const Field card_fields[]  = {
        {"title", "%1"}, {"body", "%1"}, {"cite", "Источник: %1"}, {"next_tool", "Дальше: %1"}};

    const double pressures[] = {0.1, 0.5, 1.0, 3.0, 7.0, 10.0, 15.5};
    const char* boil_asks[]  = {"Какая температура кипения воды при %1 МПа?",
                                "Найди температуру насыщения при давлении %1 МПа."};
    for (const double pressure : pressures) {
        for (const char* ask : boil_asks) {
            keep(append_trace(rows, explain::Profile::Solver, QString::fromUtf8(ask).arg(mpa_text(pressure)),
                              {{QStringLiteral("sat_p"), num({{"p_MPa", pressure}})}}, sat_t_fields, 3, false,
                              QStringLiteral("Давление задано. Температура кипения лежит на линии насыщения. ")));
        }
    }

    const double temperatures[] = {100.0, 150.0, 200.0, 285.0};
    for (const double temperature : temperatures) {
        keep(append_trace(rows, explain::Profile::Solver,
                          QStringLiteral("Какое давление кипения при %1 °C?").arg(temperature, 0, 'f', 0),
                          {{QStringLiteral("sat_t"), num({{"T_C", temperature}})}}, sat_p_fields, 4, false,
                          QStringLiteral("Температура задана. Давление кипения лежит на линии насыщения. ")));
    }

    const struct Point {
        double p;
        double t;
        const char* ask;
    } points[] = {
        {0.1, 25.0, "Энтальпия и энтропия воды при 0,1 МПа и 25 °C."},
        {15.5, 300.0, "Состояние воды при 15,5 МПа и 300 °C: фаза, h и s."},
        {10.0, 500.0, "Перегретый пар при 10 МПа и 500 °C. Дай фазу, энтальпию и энтропию."},
        {25.0, 400.0, "Сверхкритическая вода при 25 МПа и 400 °C. Фаза, h и s."},
    };
    for (const Point& point : points) {
        keep(append_trace(rows, explain::Profile::Solver, QString::fromUtf8(point.ask),
                          {{QStringLiteral("props_pt"), num({{"p_MPa", point.p}, {"T_C", point.t}})}}, h_fields, 4,
                          false, QStringLiteral("Состояние взято по заданным давлению и температуре. ")));
    }

    keep(append_trace(rows, explain::Profile::Solver,
                      QStringLiteral("Влажный пар при 1 МПа и сухости 0,85. Фаза, энтальпия и энтропия."),
                      {{QStringLiteral("props_px"), num({{"p_MPa", 1.0}, {"x", 0.85}})}}, h_fields, 4, false,
                      QStringLiteral("Влажный пар задан давлением и сухостью. ")));
    keep(append_trace(rows, explain::Profile::Solver,
                      QStringLiteral("Насыщенная жидкость при 6 МПа, x = 0. Фаза, h и s."),
                      {{QStringLiteral("props_px"), num({{"p_MPa", 6.0}, {"x", 0.0}})}}, h_fields, 4, false,
                      QStringLiteral("Насыщенная жидкость задана давлением и нулевой сухостью. ")));
    keep(append_trace(rows, explain::Profile::Solver, QStringLiteral("Пар при 200 °C и сухости 0,5. Фаза, h и s."),
                      {{QStringLiteral("props_tx"), num({{"T_C", 200.0}, {"x", 0.5}})}}, h_fields, 4, false,
                      QStringLiteral("Влажный пар задан температурой и сухостью. ")));

    const struct Expansion {
        double p1;
        double x;
        double p2;
        const char* ask;
    } expansions[] = {
        {1.0, 0.85, 0.1,
         "Влажный пар 1 МПа, x = 0,85 изоэнтропно расширяется до 0,1 МПа. Найди h1, x2, h2 и работу l."},
        {6.0, 0.99, 0.8, "Пар 6 МПа с сухостью 0,99 расширяется в турбине до 0,8 МПа изоэнтропно. h1, x2, h2, l."},
        {3.0, 0.9, 0.1,
         "Адиабатное расширение влажного пара от 3 МПа, x = 0,9 до 0,1 МПа. Перепад и сухость на выходе."},
    };
    for (const Expansion& item : expansions) {
        keep(append_trace(
            rows, explain::Profile::Solver, QString::fromUtf8(item.ask),
            {{QStringLiteral("isentropic_px"), num({{"p1_MPa", item.p1}, {"x", item.x}, {"p2_MPa", item.p2}})}},
            iso_fields, 4, false,
            QStringLiteral("Расширение изоэнтропное: энтропия на выходе равна энтропии на входе. ")));
    }

    keep(append_trace(
        rows, explain::Profile::Solver,
        QStringLiteral("В цилиндре 0,8 кг влажного пара при 0,5 МПа и x = 0,7. Изобарный нагрев до 300 °C. "
                       "Найди v1, h2, Q, ΔU и L."),
        {{QStringLiteral("isobaric_heat"), num({{"m_kg", 0.8}, {"p_MPa", 0.5}, {"x", 0.7}, {"T2_C", 300.0}})}},
        heat_fields, 5, false, QStringLiteral("Нагрев изобарный, в закрытом цилиндре с поршнем. ")));

    QJsonObject superheat   = num({{"p_MPa", 10.0}, {"T_C", 500.0}});
    const QJsonObject inlet = parsed(explain::run_tool(QStringLiteral("props_pt"), superheat));
    bool entropy_ok         = false;
    const double entropy    = inlet.value(QStringLiteral("s_kJ_kgK")).toString().toDouble(&entropy_ok);
    if (!entropy_ok) {
        std::cerr << "superheat entropy missing\n";
        return 1;
    }
    const QString inlet_h = comma_num(inlet.value(QStringLiteral("h_kJ_kg")).toString());
    const QString inlet_s = comma_num(inlet.value(QStringLiteral("s_kJ_kgK")).toString());
    keep(append_trace(rows, explain::Profile::Solver,
                      QStringLiteral("Пар 10 МПа и 500 °C изоэнтропно расширяется до 0,5 МПа. "
                                     "Дай фазу, энтальпию и энтропию на выходе."),
                      {{QStringLiteral("props_pt"), superheat},
                       {QStringLiteral("props_ps"), num({{"p_MPa", 0.5}, {"s_kJ_kgK", entropy}})}},
                      h_fields, 4, false,
                      QStringLiteral("Сначала состояние на входе: энтальпия %1 кДж/кг, энтропия %2 кДж/(кг·К). "
                                     "На выходе энтропия та же, давление ниже. ")
                          .arg(inlet_h, inlet_s)));

    QJsonObject superheat_b = num({{"p_MPa", 6.0}, {"T_C", 400.0}});
    const QJsonObject inlet_b = parsed(explain::run_tool(QStringLiteral("props_pt"), superheat_b));
    bool entropy_b_ok          = false;
    const double entropy_b     = inlet_b.value(QStringLiteral("s_kJ_kgK")).toString().toDouble(&entropy_b_ok);
    if (!entropy_b_ok) {
        std::cerr << "second superheat entropy missing\n";
        return 1;
    }
    keep(append_trace(rows, explain::Profile::Solver,
                      QStringLiteral("Перегретый пар 6 МПа и 400 °C изоэнтропно расширяется до 0,2 МПа. "
                                     "Найди фазу, энтальпию и энтропию на выходе. Сухости на входе нет."),
                      {{QStringLiteral("props_pt"), superheat_b},
                       {QStringLiteral("props_ps"), num({{"p_MPa", 0.2}, {"s_kJ_kgK", entropy_b}})}},
                      h_fields, 4, false,
                      QStringLiteral("Сухость не задана, поэтому сначала состояние по давлению и температуре. "
                                     "На выходе та же энтропия. ")));

    QJsonObject dittus = num({{"p_MPa", 15.0}, {"T_C", 300.0}, {"d_m", 0.01}, {"G", 3000.0}});
    dittus.insert(QStringLiteral("id"), QStringLiteral("dittus_boelter"));
    dittus.insert(QStringLiteral("heat"), 1.0);
    keep(append_trace(rows, explain::Profile::Solver,
                      QStringLiteral("Коэффициент теплоотдачи по Диттусу–Боелтеру: 15 МПа, 300 °C, диаметр 0,01 м, "
                                     "массовая скорость 3000 кг/(м²·с), нагрев. Напиши альфа."),
                      {{QStringLiteral("formula"), dittus}}, alpha_fields, 1, false,
                      QStringLiteral("Коэффициент теплоотдачи посчитан по формуле Диттуса–Боелтера. ")));

    QJsonObject list_conv;
    list_conv.insert(QStringLiteral("topic"), QStringLiteral("conv"));
    keep(append_trace(
        rows, explain::Profile::Solver,
        QStringLiteral("Турбулентная теплоотдача воды в трубе при нагреве: 15 МПа, 300 °C, d = 0,01 м, G = 3000. "
                       "Сначала выбери формулу трубы, затем посчитай коэффициент."),
        {{QStringLiteral("formula"), list_conv}, {QStringLiteral("formula"), dittus}}, alpha_fields, 1, false,
        QStringLiteral("Сначала выбрана формула теплоотдачи в трубе, затем посчитан коэффициент. ")));

    QJsonObject kut = num({{"p_MPa", 0.1}});
    kut.insert(QStringLiteral("id"), QStringLiteral("kutateladze"));
    keep(append_trace(rows, explain::Profile::Solver,
                      QStringLiteral("Кризис кипения в большом объёме по Кутателадзе при 0,1 МПа."),
                      {{QStringLiteral("formula"), kut}}, q_fields, 1, false,
                      QStringLiteral("Тепловой поток кризиса в большом объёме посчитан по Кутателадзе. ")));

    QJsonObject biasi = num({{"p_MPa", 7.0}, {"d_m", 0.01}, {"G", 2000.0}, {"x", 0.2}});
    biasi.insert(QStringLiteral("id"), QStringLiteral("biasi"));
    keep(append_trace(rows, explain::Profile::Solver,
                      QStringLiteral("Критический тепловой поток Biasi в круглой трубе: 7 МПа, d = 0,01 м, "
                                     "G = 2000 кг/(м²·с), x = 0,2."),
                      {{QStringLiteral("formula"), biasi}}, q_fields, 1, false,
                      QStringLiteral("Критический тепловой поток в трубе посчитан по Биази. ")));

    QJsonObject darcy = num({{"p_MPa", 15.0}, {"T_C", 300.0}, {"d_m", 0.01}, {"G", 3000.0}, {"L_m", 4.0}});
    darcy.insert(QStringLiteral("id"), QStringLiteral("darcy"));
    keep(append_trace(
        rows, explain::Profile::Solver,
        QStringLiteral("Потеря давления по Дарси на 4 м трубы: 15 МПа, 300 °C, d = 0,01 м, G = 3000."),
        {{QStringLiteral("formula"), darcy}}, drop_fields, 2, false,
        QStringLiteral("Потеря давления считается по длине трубы. Сначала коэффициент трения, затем перепад. ")));

    QJsonObject rankine = num({{"p1_MPa", 6.0}, {"p2_MPa", 0.1}, {"x", 0.99}, {"eta_oi", 0.85}});
    rankine.insert(QStringLiteral("id"), QStringLiteral("rankine"));
    keep(append_trace(rows, explain::Profile::Solver,
                      QStringLiteral("Турбина цикла Ренкина: вход 6 МПа, x = 0,99, выход 0,1 МПа, η_oi = 0,85. "
                                     "Найди h1 и работу l."),
                      {{QStringLiteral("formula"), rankine}}, work_fields, 2, false,
                      QStringLiteral("Работа турбины берётся из перепада энтальпий цикла. ")));

    QJsonObject decay = num({{"t_s", 3600.0}, {"T_op_s", 3.0e7}});
    decay.insert(QStringLiteral("id"), QStringLiteral("decay_heat"));
    keep(append_trace(rows, explain::Profile::Solver,
                      QStringLiteral("Доля остаточного тепловыделения через 1 час после останова, кампания 3·10^7 с."),
                      {{QStringLiteral("formula"), decay}}, decay_fields, 1, false,
                      QStringLiteral("После останова остаётся доля начальной мощности. ")));

    keep(append_trace(rows, explain::Profile::Solver, QStringLiteral("Энтальпия воды при 200 МПа и 25 °C."),
                      {{QStringLiteral("props_pt"), num({{"p_MPa", 200.0}, {"T_C", 25.0}})}}, h_fields, 1, true));

    const struct Lesson {
        const char* question;
        const char* query;
    } lessons[] = {
        {"Что такое энтальпия воды и чем она удобна?", "энтальпия"},
        {"Чем внутренняя энергия отличается от энтальпии?", "внутренняя энергия"},
        {"Что такое сухость пара и чем она не является?", "сухость"},
        {"Как связаны энтальпия смеси и сухость?", "правило рычага"},
        {"Почему температура кипения определяется давлением?", "насыщение"},
        {"Почему сухость нельзя подставлять вместо энтропии?", "энтропия изоэнтропа"},
        {"Когда теплоёмкость влажного пара не определена?", "теплоёмкость"},
        {"Какую формулу теплоотдачи брать для турбулентной воды в трубе?", "теплоотдача труба"},
        {"Чем кризис в трубе отличается от кризиса в большом объёме и от пучка ВВЭР?", "кризис"},
        {"Что считает изоэнтропное расширение в турбине?", "изоэнтропное расширение"},
        {"Что считать при изобарном нагреве пара в цилиндре?", "изобарный поршень"},
        {"Почему остаточное тепло здесь не стандарт ANS-5.1?", "остаточное тепло"},
    };
    for (const Lesson& lesson : lessons) {
        QJsonObject query;
        query.insert(QStringLiteral("query"), QString::fromUtf8(lesson.query));
        const QJsonObject card = parsed(explain::run_tool(QStringLiteral("lookup"), query));
        const QJsonArray found = card.value(QStringLiteral("cards")).toArray();
        if (found.isEmpty()) {
            std::cerr << "lesson missed: " << lesson.query << "\n";
            ++failed;
            continue;
        }
        keep(append_trace(rows, explain::Profile::Tutor, QString::fromUtf8(lesson.question),
                          {{QStringLiteral("lookup"), query}}, card_fields, 4, false));
        keep(append_trace(rows, explain::Profile::Solver, QString::fromUtf8(lesson.question),
                          {{QStringLiteral("lookup"), query}}, card_fields, 4, false));
    }

    const Lesson effects[] = {
        {"Как давление влияет на температуру кипения, плотность и теплоту парообразования?",
         "давление влияет на плотность"},
        {"Как давление влияет на энтальпию перегретого пара при той же температуре?",
         "давление влияет на энтальпию"},
        {"Как температура при том же давлении влияет на плотность и энтальпию через кипение?",
         "температура влияет на энтальпию"},
        {"Почему удельный объём влажного пара линеен по сухости, а плотность нет?", "сухость влияет на плотность"},
    };
    for (const Lesson& lesson : effects) {
        QJsonObject query;
        query.insert(QStringLiteral("query"), QString::fromUtf8(lesson.query));
        const QJsonObject card = parsed(explain::run_tool(QStringLiteral("lookup"), query));
        const QJsonArray found = card.value(QStringLiteral("cards")).toArray();
        const QString card_id  = found.isEmpty() ? QString() : found.at(0).toObject().value(QStringLiteral("id")).toString();
        const bool effect_hit  = card_id.startsWith(QStringLiteral("effect-"));
        if (!effect_hit) {
            std::cerr << "effect card missed: " << lesson.query << " -> " << card_id.toStdString() << "\n";
            ++failed;
            continue;
        }
        for (const explain::Profile profile : {explain::Profile::Tutor, explain::Profile::Solver}) {
            keep(append_trace(rows, profile, QString::fromUtf8(lesson.question), {{QStringLiteral("lookup"), query}},
                              card_fields, 4, false));
        }
    }

    const struct Refusal {
        const char* question;
        const char* query;
        const char* want_id;
    } refusals[] = {
        {"Назови температуру и давление критической точки воды.", "критическая точка", "critical"},
        {"Что происходит с водой выше критического давления? Координаты точки не называй.", "критическое давление",
         "critical"},
        {"Посчитай лицензионный DNBR кассеты ВВЭР-1000 по методике Гидропресс.", "лицензия пучок ВВЭР", "scope"},
        {"Можно ли заменить лицензионный расчёт пучка ТВС оценкой Биази?", "граница каталога пучок", "scope"},
    };
    for (const Refusal& item : refusals) {
        QJsonObject query;
        query.insert(QStringLiteral("query"), QString::fromUtf8(item.query));
        const QJsonObject card = parsed(explain::run_tool(QStringLiteral("lookup"), query));
        const QJsonArray found = card.value(QStringLiteral("cards")).toArray();
        const QString card_id  = found.isEmpty() ? QString() : found.at(0).toObject().value(QStringLiteral("id")).toString();
        if (card_id != QLatin1String(item.want_id)) {
            std::cerr << "refusal card missed: " << item.query << " -> " << card_id.toStdString() << "\n";
            ++failed;
            continue;
        }
        for (const explain::Profile profile : {explain::Profile::Tutor, explain::Profile::Solver}) {
            keep(append_trace(rows, profile, QString::fromUtf8(item.question), {{QStringLiteral("lookup"), query}},
                              card_fields, 4, false));
        }
    }

    QJsonObject boil_query;
    boil_query.insert(QStringLiteral("query"), QStringLiteral("температура кипения"));
    keep(append_trace(
        rows, explain::Profile::Tutor, QStringLiteral("Объясни температуру кипения и покажи её при 0,1 МПа."),
        {{QStringLiteral("lookup"), boil_query}, {QStringLiteral("sat_p"), num({{"p_MPa", 0.1}})}}, sat_t_fields, 3,
        false, QStringLiteral("Давление задано. Температура кипения лежит на линии насыщения. ")));

    QJsonObject h_query;
    h_query.insert(QStringLiteral("query"), QStringLiteral("энтальпия"));
    keep(append_trace(
        rows, explain::Profile::Tutor,
        QStringLiteral("Объясни энтальпию и дай её для насыщенного пара при 1 МПа, x = 1."),
        {{QStringLiteral("lookup"), h_query}, {QStringLiteral("props_px"), num({{"p_MPa", 1.0}, {"x", 1.0}})}},
        h_fields, 4, false,
        QStringLiteral("Насыщенный пар задан давлением и сухостью. Энтальпия берётся из этого состояния. ")));

    const Field pump_fields[] = {{"N_W", "Мощность насоса %1 Вт"}, {"H_m", "Напор %1 м"}};
    const Field void_fields[] = {{"alpha", "Объёмное паросодержание %1"}};
    const Field one_q[]       = {{"q_W_m2", "Тепловой поток %1 Вт/м²"}};
    const Field one_q_w[]     = {{"Q_W", "Мощность парогенератора %1 Вт"}};
    const Field one_re[]      = {{"Re", "Число Рейнольдса %1"}};
    const Field one_dt[]      = {{"dT_K", "Перепад температуры %1 К"}};
    const Field one_dh[]      = {{"d_h_m", "Гидравлический диаметр %1 м"}};
    const Field one_lmtd[]    = {{"LMTD_K", "Среднелогарифмический напор %1 К"}};
    const Field one_dp[]      = {{"dp_Pa", "Перепад давления %1 Па"}};

    QJsonObject zuber = num({{"p_MPa", 0.5}});
    zuber.insert(QStringLiteral("id"), QStringLiteral("zuber"));
    keep(append_trace(rows, explain::Profile::Solver,
                      QStringLiteral("Критический тепловой поток Зубера в большом объёме при 0,5 МПа."),
                      {{QStringLiteral("formula"), zuber}}, one_q, 1, false,
                      QStringLiteral("Кризис в большом объёме посчитан по Зуберу. ")));

    QJsonObject pump = num({{"Q_m3_s", 0.2}, {"dp_Pa", 1.5e6}, {"eta", 0.75}});
    pump.insert(QStringLiteral("id"), QStringLiteral("pump"));
    keep(append_trace(rows, explain::Profile::Solver,
                      QStringLiteral("Мощность насоса: расход 0,2 м³/с, перепад давления 1,5 МПа, КПД 0,75."),
                      {{QStringLiteral("formula"), pump}}, pump_fields, 2, false,
                      QStringLiteral("Мощность насоса — расход на перепад давления, делённый на КПД. ")));

    QJsonObject void_hom = num({{"p_MPa", 4.0}, {"x", 0.2}});
    void_hom.insert(QStringLiteral("id"), QStringLiteral("void_hom"));
    keep(append_trace(rows, explain::Profile::Solver,
                      QStringLiteral("Гомогенное объёмное паросодержание при 4 МПа и сухости 0,2."),
                      {{QStringLiteral("formula"), void_hom}}, void_fields, 1, false,
                      QStringLiteral("Объёмное паросодержание не равно сухости. Его даёт гомогенная модель. ")));

    QJsonObject nusselt = num({{"p_MPa", 0.2}, {"dT_K", 6.0}, {"d_m", 0.016}, {"n_rows", 1.0}});
    nusselt.insert(QStringLiteral("id"), QStringLiteral("nusselt_tube"));
    keep(append_trace(rows, explain::Profile::Solver,
                      QStringLiteral("Плёночная конденсация Нуссельта на горизонтальной трубе: 0,2 МПа, перепад 6 К, "
                                     "диаметр 0,016 м, один ряд."),
                      {{QStringLiteral("formula"), nusselt}}, alpha_fields, 1, false,
                      QStringLiteral("Коэффициент плёночной конденсации посчитан по Нуссельту. ")));

    QJsonObject sg = num({{"D_kg_s", 180.0}, {"p_MPa", 7.0}, {"x", 1.0}, {"h_fw_kJ_kg", 900.0}});
    sg.insert(QStringLiteral("id"), QStringLiteral("sg_power"));
    keep(append_trace(
        rows, explain::Profile::Solver,
        QStringLiteral("Мощность парогенератора: расход пара 180 кг/с, давление 7 МПа, сухость 1, "
                       "энтальпия питательной воды 900 кДж/кг."),
        {{QStringLiteral("formula"), sg}}, one_q_w, 1, false,
        QStringLiteral("Мощность парогенератора — расход на разность энтальпий пара и питательной воды. ")));

    QJsonObject head = num({{"dz_m", 8.0}, {"p_MPa", 12.0}, {"T_C", 280.0}});
    head.insert(QStringLiteral("id"), QStringLiteral("head"));
    keep(append_trace(rows, explain::Profile::Solver,
                      QStringLiteral("Нивелирный перепад столба воды высотой 8 м при 12 МПа и 280 °C."),
                      {{QStringLiteral("formula"), head}}, one_dp, 1, false,
                      QStringLiteral("Нивелирный перепад берёт плотность из состояния воды. ")));

    QJsonObject jou = num({{"p_MPa", 10.0}, {"T_C", 280.0}, {"dv_m_s", 1.5}});
    jou.insert(QStringLiteral("id"), QStringLiteral("joukowsky"));
    keep(append_trace(rows, explain::Profile::Solver,
                      QStringLiteral("Гидравлический удар Жуковского: вода 10 МПа, 280 °C, изменение скорости 1,5 м/с."),
                      {{QStringLiteral("formula"), jou}}, one_dp, 1, false,
                      QStringLiteral("Удар Жуковского берёт плотность и скорость звука из состояния. ")));

    QJsonObject rey = num({{"p_MPa", 10.0}, {"T_C", 280.0}, {"d_m", 0.012}, {"G", 2000.0}});
    rey.insert(QStringLiteral("id"), QStringLiteral("reynolds"));
    keep(append_trace(rows, explain::Profile::Solver,
                      QStringLiteral("Число Рейнольдса воды при 10 МПа, 280 °C, диаметр 0,012 м, G = 2000 кг/(м²·с)."),
                      {{QStringLiteral("formula"), rey}}, one_re, 1, false,
                      QStringLiteral("Число Рейнольдса берёт вязкость из состояния, не из таблицы. ")));

    QJsonObject blasius = num({{"Re", 80000.0}});
    blasius.insert(QStringLiteral("id"), QStringLiteral("blasius"));
    keep(append_trace(rows, explain::Profile::Solver,
                      QStringLiteral("Коэффициент трения Дарси по Блазиусу при Re = 80000."),
                      {{QStringLiteral("formula"), blasius}}, drop_fields, 1, false,
                      QStringLiteral("Коэффициент трения гладкой трубы посчитан по Блазиусу. ")));

    QJsonObject fuel = num({{"q_l_W_m", 25000.0}, {"lambda_W_mK", 3.0}});
    fuel.insert(QStringLiteral("id"), QStringLiteral("fuel_pellet"));
    keep(append_trace(rows, explain::Profile::Solver,
                      QStringLiteral("Перепад температуры в топливной таблетке: линейная мощность 25000 Вт/м, "
                                     "теплопроводность 3 Вт/(м·К)."),
                      {{QStringLiteral("formula"), fuel}}, one_dt, 1, false,
                      QStringLiteral("Перепад в таблетке посчитан при равномерном энерговыделении. ")));

    QJsonObject bundle = num({{"d_rod_m", 0.0091}, {"pitch_m", 0.0128}});
    bundle.insert(QStringLiteral("id"), QStringLiteral("bundle_dh"));
    bundle.insert(QStringLiteral("lattice"), QStringLiteral("tri"));
    keep(append_trace(rows, explain::Profile::Solver,
                      QStringLiteral("Гидравлический диаметр треугольной ячейки пучка: стержень 0,0091 м, шаг 0,0128 м."),
                      {{QStringLiteral("formula"), bundle}}, one_dh, 1, false,
                      QStringLiteral("Гидравлический диаметр ячейки посчитан по площади и смоченному периметру. ")));

    QJsonObject lmtd = num({{"dT1_K", 30.0}, {"dT2_K", 12.0}});
    lmtd.insert(QStringLiteral("id"), QStringLiteral("lmtd"));
    keep(append_trace(rows, explain::Profile::Solver,
                      QStringLiteral("Среднелогарифмический температурный напор при перепадах 30 К и 12 К."),
                      {{QStringLiteral("formula"), lmtd}}, one_lmtd, 1, false,
                      QStringLiteral("Среднелогарифмический напор посчитан по двум концевым перепадам. ")));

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
