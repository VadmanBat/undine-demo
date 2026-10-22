// Created by Vadim on 22.10.2026.

#include "ai/formula/formulas-internal.hpp"
#include "ai/formula/formulas.hpp"

#include <QJsonArray>

namespace explain {
QJsonObject formula_tool_schema() {
    struct Field {
        const char* name;
        const char* text;
        bool as_text;
    };
    const Field fields[] = {
        {"id", "formula id, empty lists the catalog", true},
        {"topic", "flow conv boil drop hx plant fuel safety", true},
        {"query", "search word", true},
        {"lattice", "tri or square", true},
        {"p_MPa", "MPa", false},
        {"T_C", "C", false},
        {"d_m", "m", false},
        {"G", "kg/m2s", false},
        {"x", "0..1", false},
        {"Re", "1", false},
        {"L_m", "m", false},
        {"heat", "1 heat 0 cool", false},
        {"dp_Pa", "Pa", false},
        {"Q_m3_s", "m3/s", false},
        {"eta", "0..1", false},
        {"t_s", "s", false},
        {"T_op_s", "s", false},
        {"dT1_K", "K", false},
        {"dT2_K", "K", false},
        {"dT_K", "K", false},
        {"p1_MPa", "MPa", false},
        {"p2_MPa", "MPa", false},
        {"T1_C", "C", false},
        {"eta_oi", "0..1", false},
        {"q_l_W_m", "W/m", false},
        {"lambda_W_mK", "W/mK", false},
        {"D_kg_s", "kg/s", false},
        {"h_fw_kJ_kg", "kJ/kg", false},
        {"d_rod_m", "m", false},
        {"pitch_m", "m", false},
        {"dz_m", "m", false},
        {"dv_m_s", "m/s", false},
        {"n_rows", "1", false},
        {"m_kg_s", "kg/s", false},
        {"A_m2", "m2", false},
        {"lambda", "Darcy friction", false},
        {"eps_m", "m", false},
        {"xi", "1", false},
        {"rho", "kg/m3", false},
        {"rho1", "kg/m3", false},
        {"rho2", "kg/m3", false},
        {"v_m_s", "m/s", false},
        {"v1_m_s", "m/s", false},
        {"A1_m2", "m2", false},
        {"A2_m2", "m2", false},
        {"Tw_C", "C", false},
        {"heat_flux_bc", "1 q const, 0 T const", false},
        {"C_sf", "1", false},
        {"n", "1", false},
        {"k", "1", false},
        {"q_W_m2", "W/m2", false},
        {"q_local_W_m2", "W/m2", false},
        {"q_chf_W_m2", "W/m2", false},
        {"C0", "1", false},
        {"NTU", "1", false},
        {"Cr", "1", false},
        {"kind", "counter parallel evap", true},
        {"d_i_m", "m", false},
        {"d_o_m", "m", false},
        {"alpha_i", "W/m2K", false},
        {"alpha_o", "W/m2K", false},
        {"alpha_W_m2K", "W/m2K", false},
        {"R_foul_m2K_W", "m2K/W", false},
        {"p_in_MPa", "MPa", false},
        {"T_hot_C", "C", false},
        {"T_cold_C", "C", false},
        {"h_gap_W_m2K", "W/m2K", false},
        {"p0_MPa", "MPa", false},
        {"h0_kJ_kg", "kJ/kg", false},
        {"T0_C", "C", false},
        {"x0", "0..1", false},
        {"Q_W", "W", false},
        {"H_m", "m", false},
        {"K", "1", false},
    };
    QJsonObject properties;
    for (const Field& field : fields) {
        QJsonObject item;
        item.insert(QStringLiteral("type"), field.as_text ? QStringLiteral("string") : QStringLiteral("number"));
        item.insert(QStringLiteral("description"), QString::fromLatin1(field.text));
        properties.insert(QLatin1String(field.name), item);
    }
    QJsonObject parameters;
    parameters.insert(QStringLiteral("type"), QStringLiteral("object"));
    parameters.insert(QStringLiteral("properties"), properties);
    parameters.insert(QStringLiteral("additionalProperties"), QJsonValue(true));
    QJsonObject function;
    function.insert(QStringLiteral("name"), QStringLiteral("formula"));
    function.insert(
        QStringLiteral("description"),
        QString::fromUtf8(
            "База формул промышленной теплогидравлики АЭС. Свойства воды берёт из IAPWS-IF97 сама. "
            "Без id верни список: передай topic или query. С id передай каждое число вопроса одноимённым "
            "полем этой схемы и перепиши поля ответа. Другую формулу не подставляй. "
            "Перепад насоса dp_Pa — в паскалях. Это инженерная оценка, не лицензионный расчёт пучка ВВЭР."));
    function.insert(QStringLiteral("parameters"), parameters);
    QJsonObject tool;
    tool.insert(QStringLiteral("type"), QStringLiteral("function"));
    tool.insert(QStringLiteral("function"), function);
    return tool;
}

QString run_formula(const QJsonObject& arguments) {
    return formula::run(arguments);
}
}
