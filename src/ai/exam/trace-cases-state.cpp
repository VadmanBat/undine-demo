// Created by Vadim on 22.10.2026.

#include "ai/exam/trace-internal.hpp"
#include "ai/tools/water-tools.hpp"

#include <cmath>
#include <iostream>
#include <QJsonDocument>

namespace explain::trace {
int append_state_cases(QJsonArray& rows) {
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

    QJsonObject superheat_b   = num({{"p_MPa", 6.0}, {"T_C", 400.0}});
    const QJsonObject inlet_b = parsed(explain::run_tool(QStringLiteral("props_pt"), superheat_b));
    bool entropy_b_ok         = false;
    const double entropy_b    = inlet_b.value(QStringLiteral("s_kJ_kgK")).toString().toDouble(&entropy_b_ok);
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
    return failed;
}
}
