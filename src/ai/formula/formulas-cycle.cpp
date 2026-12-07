// Created by Vadim on 22.10.2026.

#include "ai/formula/formulas-internal.hpp"

namespace explain::formula {
QString calc_rankine(const QJsonObject& args) {
    double inlet_p     = 0;
    double outlet_p    = 0;
    double efficiency  = 1;
    double quality     = 0;
    double temperature = 0;
    if (!pick_num(args, {"p1_MPa"}, inlet_p) || !pick_num(args, {"p2_MPa"}, outlet_p)) {
        return fail("нужны p1_MPa и p2_MPa");
    }
    pick_num(args, {"eta_oi"}, efficiency);
    const bool has_quality     = pick_num(args, {"x", "x1"}, quality);
    const bool has_temperature = pick_num(args, {"T1_C"}, temperature);
    if (efficiency <= 0.0 || efficiency > 1.0) {
        return fail("eta_oi от 0 до 1, по умолчанию 1");
    }
    const QString bad_in  = pressure_error(inlet_p);
    const QString bad_out = pressure_error(outlet_p);
    if (!bad_in.isEmpty()) {
        return bad_in;
    }
    if (!bad_out.isEmpty()) {
        return bad_out;
    }
    undine::State inlet;
    if (has_quality && !has_temperature) {
        inlet = undine::if97::twoPhase(inlet_p * 1.0e6, quality);
    }
    else if (has_temperature && !has_quality) {
        inlet = undine::if97::at(inlet_p * 1.0e6, temperature + 273.15);
    }
    else {
        return fail("передай либо x на входе, либо T1_C, но не оба");
    }
    if (inlet.phase() == undine::Phase::OutOfRange) {
        return fail("вход вне области IF97");
    }
    const undine::State isentropic = undine::if97::atPressureEntropy(outlet_p * 1.0e6, inlet.entropy());
    if (isentropic.phase() == undine::Phase::OutOfRange) {
        return fail("изоэнтропный выход вне области IF97");
    }
    const double outlet_enthalpy = inlet.enthalpy() - efficiency * (inlet.enthalpy() - isentropic.enthalpy());
    const undine::State outlet   = undine::if97::atPressureEnthalpy(outlet_p * 1.0e6, outlet_enthalpy);
    QJsonObject object;
    put_num(object, "h1_kJ_kg", inlet.enthalpy() / 1000.0);
    put_num(object, "s_kJ_kgK", inlet.entropy() / 1000.0);
    put_num(object, "h2s_kJ_kg", isentropic.enthalpy() / 1000.0);
    put_num(object, "h2_kJ_kg", outlet_enthalpy / 1000.0);
    put_num(object, "l_kJ_kg", (inlet.enthalpy() - outlet_enthalpy) / 1000.0);
    if (outlet.phase() != undine::Phase::OutOfRange) {
        put_num(object, "x2", outlet.quality());
        put_num(object, "T2_C", outlet.temperature() - 273.15);
    }
    double feed = 0;
    if (pick_num(args, {"h_fw_kJ_kg"}, feed)) {
        const double heat = inlet.enthalpy() / 1000.0 - feed;
        put_num(object, "q_kJ_kg", heat);
        if (heat > 0.0) {
            put_num(object, "eta", (inlet.enthalpy() / 1000.0 - outlet_enthalpy / 1000.0) / heat);
        }
    }
    put_num(object, "d_kg_kWh", 3600.0 / ((inlet.enthalpy() - outlet_enthalpy) / 1000.0));
    return pack(object);
}

QString calc_pump(const QJsonObject& args) {
    double flow = 0;
    double eta  = 0;
    if (!pick_num(args, {"Q_m3_s"}, flow) || !pick_num(args, {"eta"}, eta) || !(flow > 0.0) || !(eta > 0.0) ||
        eta > 1.0) {
        return fail("нужны Q_m3_s и eta от 0 до 1");
    }
    double rise = 0;
    if (!pick_num(args, {"dp_Pa"}, rise)) {
        double mega = 0;
        if (!pick_num(args, {"dp_MPa"}, mega)) {
            return fail("нужен dp_Pa или dp_MPa");
        }
        rise = mega * 1.0e6;
    }
    QJsonObject object;
    put_num(object, "N_W", flow * rise / eta);
    double pressure    = 0;
    double temperature = 0;
    if (pick_num(args, {"p_MPa"}, pressure) && pick_num(args, {"T_C"}, temperature)) {
        const undine::State state = undine::if97::at(pressure * 1.0e6, temperature + 273.15);
        if (state.density() > 0.0) {
            put_num(object, "H_m", rise / (state.density() * GRAVITY));
        }
    }
    return pack(object);
}

QString calc_npsh(const QJsonObject& args) {
    double pressure    = 0;
    double temperature = 0;
    double inlet       = 0;
    double velocity    = 0;
    if (!pick_num(args, {"p_MPa"}, pressure) || !pick_num(args, {"T_C"}, temperature) ||
        !pick_num(args, {"p_in_MPa"}, inlet) || !pick_num(args, {"v_m_s"}, velocity)) {
        return fail("нужны p_in_MPa, v_m_s, p_MPa и T_C жидкости");
    }
    const QString bad = pressure_error(pressure);
    if (!bad.isEmpty()) {
        return bad;
    }
    const undine::State state = undine::if97::at(pressure * 1.0e6, temperature + 273.15);
    undine::Saturation sat;
    const QString sat_bad = load_sat(pressure, sat);
    if (!sat_bad.isEmpty()) {
        return sat_bad;
    }
    if (!(state.density() > 0.0)) {
        return fail("нет плотности");
    }
    const double head =
        (inlet - sat.pressure() / 1.0e6) * 1.0e6 / (state.density() * GRAVITY) + velocity * velocity / (2.0 * GRAVITY);
    QJsonObject object;
    put_num(object, "NPSH_m", head);
    put_num(object, "p_sat_MPa", sat.pressure() / 1.0e6);
    object.insert(QStringLiteral("note"), QString::fromUtf8("p_in_MPa — абсолютное статическое давление на входе"));
    return pack(object);
}

QString calc_sg(const QJsonObject& args) {
    double flow     = 0;
    double pressure = 0;
    double quality  = 0;
    double feed     = 0;
    if (!pick_num(args, {"D_kg_s"}, flow) || !pick_num(args, {"p_MPa"}, pressure) || !pick_num(args, {"x"}, quality) ||
        !pick_num(args, {"h_fw_kJ_kg"}, feed) || !(flow > 0.0)) {
        return fail("нужны D_kg_s, p_MPa, x пара и h_fw_kJ_kg");
    }
    const QString bad = pressure_error(pressure);
    if (!bad.isEmpty()) {
        return bad;
    }
    const undine::State steam = undine::if97::twoPhase(pressure * 1.0e6, quality);
    if (steam.phase() == undine::Phase::OutOfRange) {
        return fail("пар вне области IF97");
    }
    const double power = flow * (steam.enthalpy() - feed * 1000.0);
    QJsonObject object;
    put_num(object, "Q_W", power);
    put_num(object, "h_steam_kJ_kg", steam.enthalpy() / 1000.0);
    return pack(object);
}

QString calc_primary(const QJsonObject& args) {
    double flow     = 0;
    double pressure = 0;
    double hot      = 0;
    double cold     = 0;
    if (!pick_num(args, {"m_kg_s"}, flow) || !pick_num(args, {"p_MPa"}, pressure) ||
        !pick_num(args, {"T_hot_C"}, hot) || !pick_num(args, {"T_cold_C"}, cold) || !(flow > 0.0)) {
        return fail("нужны m_kg_s, p_MPa, T_hot_C, T_cold_C");
    }
    const QString bad = pressure_error(pressure);
    if (!bad.isEmpty()) {
        return bad;
    }
    const undine::State hot_state  = undine::if97::at(pressure * 1.0e6, hot + 273.15);
    const undine::State cold_state = undine::if97::at(pressure * 1.0e6, cold + 273.15);
    if (hot_state.phase() == undine::Phase::OutOfRange || cold_state.phase() == undine::Phase::OutOfRange) {
        return fail("точка контура вне IF97");
    }
    QJsonObject object;
    put_num(object, "Q_W", flow * (hot_state.enthalpy() - cold_state.enthalpy()));
    put_num(object, "dh_kJ_kg", (hot_state.enthalpy() - cold_state.enthalpy()) / 1000.0);
    return pack(object);
}

QString calc_heat_rate(const QJsonObject& args) {
    double efficiency = 0;
    if (!pick_num(args, {"eta"}, efficiency) || !(efficiency > 0.0) || efficiency > 1.0) {
        return fail("нужен термический кпд eta от 0 до 1");
    }
    QJsonObject object;
    put_num(object, "q_kJ_kWh", 3600.0 / efficiency);
    return pack(object);
}
}
