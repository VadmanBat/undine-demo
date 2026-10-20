// Created by Vadim on 19.10.2026.

#include "ai/formulas-internal.hpp"

namespace explain::formula {
namespace {
double length_average_density(double specific_in, double specific_out) {
    if (!(specific_out > specific_in * 1.0000001)) {
        return 1.0 / specific_in;
    }
    return std::log(specific_out / specific_in) / (specific_out - specific_in);
}

bool liquid_density(double pressure, double enthalpy, double& density) {
    const undine::State state = undine::if97::atPressureEnthalpy(pressure, enthalpy);
    if (state.phase == undine::Phase::OutOfRange || !(state.density > 0.0)) {
        return false;
    }
    density = state.density;
    return true;
}
}

QString calc_lmtd(const QJsonObject& args) {
    double hot  = 0;
    double cold = 0;
    if (!pick_num(args, {"dT1_K"}, hot) || !pick_num(args, {"dT2_K"}, cold)) {
        return fail("нужны концевые разности dT1_K и dT2_K");
    }
    if (!(hot > 0.0) || !(cold > 0.0)) {
        return fail("обе концевые разности должны быть больше нуля");
    }
    const double mean = std::abs(hot - cold) < 1.0e-9 * hot ? hot : (hot - cold) / std::log(hot / cold);
    QJsonObject object;
    put_num(object, "LMTD_K", mean);
    return pack(object);
}

QString calc_ntu(const QJsonObject& args) {
    double ntu   = 0;
    double ratio = 0;
    if (!pick_num(args, {"NTU"}, ntu) || !(ntu >= 0.0)) {
        return fail("нужно NTU >= 0");
    }
    QString kind = args.value(QStringLiteral("kind")).toString().toLower();
    if (kind.isEmpty()) {
        kind = QStringLiteral("counter");
    }
    const bool evaporator = kind.contains(QStringLiteral("evap")) || kind.contains(QString::fromUtf8("кип")) ||
                            kind.contains(QString::fromUtf8("конден"));
    const bool parallel  = kind.contains(QStringLiteral("par")) || kind.contains(QString::fromUtf8("прям"));
    double effectiveness = 0;
    if (evaporator) {
        effectiveness = 1.0 - std::exp(-ntu);
    }
    else {
        if (!pick_num(args, {"Cr"}, ratio) || ratio < 0.0 || ratio > 1.0) {
            return fail("нужно Cr = Cmin/Cmax от 0 до 1");
        }
        if (parallel) {
            effectiveness = (1.0 - std::exp(-ntu * (1.0 + ratio))) / (1.0 + ratio);
        }
        else if (std::abs(ratio - 1.0) < 1.0e-8) {
            effectiveness = ntu / (1.0 + ntu);
        }
        else {
            const double exponent = std::exp(-ntu * (1.0 - ratio));
            effectiveness         = (1.0 - exponent) / (1.0 - ratio * exponent);
        }
    }
    QJsonObject object;
    put_num(object, "epsilon", effectiveness);
    return pack(object);
}

QString calc_tube_u(const QJsonObject& args) {
    double inner_d = 0;
    double outer_d = 0;
    double alpha_i = 0;
    double alpha_o = 0;
    double lambda  = 0;
    double foul    = 0;
    if (!pick_num(args, {"d_i_m"}, inner_d) || !pick_num(args, {"d_o_m"}, outer_d) || !(outer_d > inner_d) ||
        !(inner_d > 0.0) || !pick_num(args, {"alpha_i"}, alpha_i) || !pick_num(args, {"alpha_o"}, alpha_o) ||
        !pick_num(args, {"lambda_W_mK"}, lambda) || !(alpha_i > 0.0) || !(alpha_o > 0.0) || !(lambda > 0.0)) {
        return fail("нужны d_i_m, d_o_m, alpha_i, alpha_o, lambda_W_mK");
    }
    pick_num(args, {"R_foul_m2K_W"}, foul);
    const double resistance =
        outer_d / (inner_d * alpha_i) + outer_d * std::log(outer_d / inner_d) / (2.0 * lambda) + 1.0 / alpha_o + foul;
    QJsonObject object;
    put_num(object, "U_o_W_m2K", 1.0 / resistance);
    object.insert(QStringLiteral("note"), QString::fromUtf8("U отнесён к наружному диаметру"));
    return pack(object);
}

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
    if (inlet.phase == undine::Phase::OutOfRange) {
        return fail("вход вне области IF97");
    }
    const undine::State isentropic = undine::if97::atPressureEntropy(outlet_p * 1.0e6, inlet.entropy);
    if (isentropic.phase == undine::Phase::OutOfRange) {
        return fail("изоэнтропный выход вне области IF97");
    }
    const double outlet_enthalpy = inlet.enthalpy - efficiency * (inlet.enthalpy - isentropic.enthalpy);
    const undine::State outlet   = undine::if97::atPressureEnthalpy(outlet_p * 1.0e6, outlet_enthalpy);
    QJsonObject object;
    put_num(object, "h1_kJ_kg", inlet.enthalpy / 1000.0);
    put_num(object, "s_kJ_kgK", inlet.entropy / 1000.0);
    put_num(object, "h2s_kJ_kg", isentropic.enthalpy / 1000.0);
    put_num(object, "h2_kJ_kg", outlet_enthalpy / 1000.0);
    put_num(object, "l_kJ_kg", (inlet.enthalpy - outlet_enthalpy) / 1000.0);
    if (outlet.phase != undine::Phase::OutOfRange) {
        put_num(object, "x2", outlet.quality);
        put_num(object, "T2_C", outlet.temperature - 273.15);
    }
    double feed = 0;
    if (pick_num(args, {"h_fw_kJ_kg"}, feed)) {
        const double heat = inlet.enthalpy / 1000.0 - feed;
        put_num(object, "q_kJ_kg", heat);
        if (heat > 0.0) {
            put_num(object, "eta", (inlet.enthalpy / 1000.0 - outlet_enthalpy / 1000.0) / heat);
        }
    }
    put_num(object, "d_kg_kWh", 3600.0 / ((inlet.enthalpy - outlet_enthalpy) / 1000.0));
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
        if (state.density > 0.0) {
            put_num(object, "H_m", rise / (state.density * GRAVITY));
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
    if (!(state.density > 0.0)) {
        return fail("нет плотности");
    }
    const double head =
        (inlet - sat.pressure / 1.0e6) * 1.0e6 / (state.density * GRAVITY) + velocity * velocity / (2.0 * GRAVITY);
    QJsonObject object;
    put_num(object, "NPSH_m", head);
    put_num(object, "p_sat_MPa", sat.pressure / 1.0e6);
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
    if (steam.phase == undine::Phase::OutOfRange) {
        return fail("пар вне области IF97");
    }
    const double power = flow * (steam.enthalpy - feed * 1000.0);
    QJsonObject object;
    put_num(object, "Q_W", power);
    put_num(object, "h_steam_kJ_kg", steam.enthalpy / 1000.0);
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
    if (hot_state.phase == undine::Phase::OutOfRange || cold_state.phase == undine::Phase::OutOfRange) {
        return fail("точка контура вне IF97");
    }
    QJsonObject object;
    put_num(object, "Q_W", flow * (hot_state.enthalpy - cold_state.enthalpy));
    put_num(object, "dh_kJ_kg", (hot_state.enthalpy - cold_state.enthalpy) / 1000.0);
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

QString calc_linear(const QJsonObject& args) {
    double linear         = 0;
    double flux           = 0;
    double diameter       = 0;
    const bool has_linear = pick_num(args, {"q_l_W_m"}, linear);
    const bool has_flux   = pick_num(args, {"q_W_m2"}, flux) && pick_num(args, {"d_m"}, diameter);
    QJsonObject object;
    if (has_flux && diameter > 0.0) {
        put_num(object, "q_l_W_m", PI * diameter * flux);
    }
    else if (has_linear && pick_num(args, {"d_m"}, diameter) && diameter > 0.0) {
        put_num(object, "q_W_m2", linear / (PI * diameter));
    }
    else {
        return fail("нужны q_W_m2 и d_m либо q_l_W_m и d_m");
    }
    return pack(object);
}

QString calc_fuel_pellet(const QJsonObject& args) {
    double linear = 0;
    double lambda = 0;
    if (!pick_num(args, {"q_l_W_m"}, linear) || !pick_num(args, {"lambda_W_mK"}, lambda) || !(lambda > 0.0)) {
        return fail("нужны q_l_W_m и lambda_W_mK топлива");
    }
    QJsonObject object;
    put_num(object, "dT_K", linear / (4.0 * PI * lambda));
    object.insert(QStringLiteral("note"),
                  QString::fromUtf8("равномерное энерговыделение, постоянная λ, перепад центр–поверхность таблетки"));
    return pack(object);
}

QString calc_fuel_gap(const QJsonObject& args) {
    double linear   = 0;
    double diameter = 0;
    double alpha    = 0;
    if (!pick_num(args, {"q_l_W_m"}, linear) || !pick_num(args, {"d_m"}, diameter) ||
        !pick_num(args, {"h_gap_W_m2K"}, alpha) || !(diameter > 0.0) || !(alpha > 0.0)) {
        return fail("нужны q_l_W_m, d_m зазора и h_gap_W_m2K");
    }
    QJsonObject object;
    put_num(object, "dT_K", linear / (PI * diameter * alpha));
    return pack(object);
}

QString calc_fuel_clad(const QJsonObject& args) {
    double linear = 0;
    double inner  = 0;
    double outer  = 0;
    double lambda = 0;
    if (!pick_num(args, {"q_l_W_m"}, linear) || !pick_num(args, {"d_i_m"}, inner) ||
        !pick_num(args, {"d_o_m"}, outer) || !pick_num(args, {"lambda_W_mK"}, lambda) || !(outer > inner) ||
        !(inner > 0.0) || !(lambda > 0.0)) {
        return fail("нужны q_l_W_m, d_i_m, d_o_m, lambda_W_mK оболочки");
    }
    QJsonObject object;
    put_num(object, "dT_K", linear * std::log(outer / inner) / (2.0 * PI * lambda));
    return pack(object);
}

QString calc_decay(const QJsonObject& args) {
    double time      = 0;
    double operation = 0;
    if (!pick_num(args, {"t_s"}, time) || !pick_num(args, {"T_op_s"}, operation) || !(time > 0.0) ||
        !(operation > 0.0)) {
        return fail("нужны время после останова t_s и кампания T_op_s, секунды");
    }
    const double fraction = 0.066 * (std::pow(time, -0.2) - std::pow(time + operation, -0.2));
    QJsonObject object;
    put_num(object, "P_over_P0", fraction);
    object.insert(QStringLiteral("caution"),
                  QString::fromUtf8(
                      "Оценка Гласстоуна–Сесонски, не стандарт ANS-5.1. Ориентир от десятков секунд до сотен суток"));
    return pack(object);
}

QString calc_hem(const QJsonObject& args) {
    double pressure    = 0;
    double enthalpy    = 0;
    double temperature = 0;
    double quality     = 0;
    if (!pick_num(args, {"p0_MPa"}, pressure)) {
        return fail("нужно давление торможения p0_MPa");
    }
    const QString bad = pressure_error(pressure);
    if (!bad.isEmpty()) {
        return bad;
    }
    const bool has_enthalpy    = pick_num(args, {"h0_kJ_kg"}, enthalpy);
    const bool has_temperature = pick_num(args, {"T0_C"}, temperature);
    const bool has_quality     = pick_num(args, {"x0"}, quality);
    undine::State inlet;
    if (has_enthalpy) {
        inlet = undine::if97::atPressureEnthalpy(pressure * 1.0e6, enthalpy * 1000.0);
    }
    else if (has_quality && !has_temperature) {
        inlet = undine::if97::twoPhase(pressure * 1.0e6, quality);
    }
    else if (has_temperature && !has_quality) {
        inlet = undine::if97::at(pressure * 1.0e6, temperature + 273.15);
    }
    else {
        return fail("кроме p0_MPa передай h0_kJ_kg, либо T0_C, либо x0");
    }
    if (inlet.phase == undine::Phase::OutOfRange || !(inlet.entropy > 0.0)) {
        return fail("точка торможения вне IF97");
    }
    const double stagnation = pressure * 1.0e6;
    double best_flux        = 0;
    double best_pressure    = stagnation;
    for (int pass = 0; pass < 2; ++pass) {
        const double high = pass == 0 ? stagnation * 0.995 : std::min(stagnation * 0.999, best_pressure * 1.25);
        const double low  = pass == 0 ? std::max(1.0e4, stagnation * 0.02) : std::max(1.0e4, best_pressure * 0.75);
        if (!(high > low)) {
            continue;
        }
        for (int step = 0; step < 48; ++step) {
            const double fraction     = static_cast<double>(step) / 47.0;
            const double probe        = high * std::pow(low / high, fraction);
            const undine::State state = undine::if97::atPressureEntropy(probe, inlet.entropy);
            if (state.phase == undine::Phase::OutOfRange || !(state.density > 0.0)) {
                continue;
            }
            const double drop = inlet.enthalpy - state.enthalpy;
            if (!(drop > 0.0)) {
                continue;
            }
            const double flux = state.density * std::sqrt(2.0 * drop);
            if (flux > best_flux) {
                best_flux     = flux;
                best_pressure = probe;
            }
        }
    }
    if (!(best_flux > 0.0)) {
        return fail("не найден критический расход HEM");
    }
    QJsonObject object;
    put_num(object, "G_crit", best_flux);
    put_num(object, "p_throat_MPa", best_pressure / 1.0e6);
    put_num(object, "h0_kJ_kg", inlet.enthalpy / 1000.0);
    put_num(object, "s_kJ_kgK", inlet.entropy / 1000.0);
    object.insert(QStringLiteral("caution"),
                  QString::fromUtf8(
                      "Гомогенное равновесное критическое истечение, скорость на входе принята нулём. Не модель Муди"));
    return pack(object);
}

QString calc_natural(const QJsonObject& args) {
    double pressure   = 0;
    double inlet_t    = 0;
    double power      = 0;
    double area       = 0;
    double height     = 0;
    double resistance = 0;
    if (!pick_num(args, {"p_MPa"}, pressure) || !pick_num(args, {"T_in_C"}, inlet_t) ||
        !pick_num(args, {"Q_W"}, power) || !pick_num(args, {"A_m2"}, area) || !pick_num(args, {"H_m"}, height) ||
        !pick_num(args, {"K"}, resistance)) {
        return fail("нужны p_MPa, T_in_C, Q_W, A_m2, H_m, K");
    }
    if (!(power > 0.0) || !(area > 0.0) || !(height > 0.0) || !(resistance > 0.0)) {
        return fail("Q, A, H и K больше нуля");
    }
    const QString bad = pressure_error(pressure);
    if (!bad.isEmpty()) {
        return bad;
    }
    const double pressure_pa = pressure * 1.0e6;
    const undine::State down = undine::if97::at(pressure_pa, inlet_t + 273.15);
    undine::Saturation sat;
    const QString sat_bad = load_sat(pressure, sat);
    if (!sat_bad.isEmpty()) {
        return sat_bad;
    }
    if (down.phase != undine::Phase::Liquid || !(down.density > 0.0)) {
        return fail("опускной участок должен быть жидкостью");
    }
    const double enthalpy_in = down.enthalpy;
    const double enthalpy_f  = sat.liquid.enthalpy;
    const double enthalpy_g  = sat.vapor.enthalpy;
    const auto riser_density = [&](double mass_flux, double& exit_quality) {
        exit_quality      = 0;
        const double mass = mass_flux * area;
        if (!(mass > 0.0)) {
            return 0.0;
        }
        const double exit = enthalpy_in + power / mass;
        const double span = exit - enthalpy_in;
        if (!(span > 0.0)) {
            return down.density;
        }
        double subcooled = 0;
        double boiling   = 0;
        double superheat = 0;
        if (enthalpy_in >= enthalpy_g) {
            superheat = 1;
        }
        else if (exit <= enthalpy_f) {
            subcooled = 1;
        }
        else {
            const double boil_start = std::max(enthalpy_in, enthalpy_f);
            const double boil_end   = std::min(exit, enthalpy_g);
            if (enthalpy_in < enthalpy_f) {
                subcooled = (enthalpy_f - enthalpy_in) / span;
            }
            boiling   = std::max(0.0, (boil_end - boil_start) / span);
            superheat = std::max(0.0, 1.0 - subcooled - boiling);
        }
        double density = 0;
        if (subcooled > 0.0) {
            const double mid = 0.5 * (enthalpy_in + std::min(exit, enthalpy_f));
            double part      = down.density;
            liquid_density(pressure_pa, mid, part);
            density += subcooled * part;
        }
        if (boiling > 0.0) {
            const double span_fg         = enthalpy_g - enthalpy_f;
            const double start_h         = std::max(enthalpy_in, enthalpy_f);
            const double end_h           = std::min(exit, enthalpy_g);
            const double specific_liquid = 1.0 / sat.liquid.density;
            const double specific_span   = 1.0 / sat.vapor.density - specific_liquid;
            const double specific_start  = specific_liquid + (start_h - enthalpy_f) / span_fg * specific_span;
            const double specific_end    = specific_liquid + (end_h - enthalpy_f) / span_fg * specific_span;
            exit_quality                 = (std::min(exit, enthalpy_g) - enthalpy_f) / span_fg;
            density += boiling * length_average_density(specific_start, specific_end);
        }
        if (superheat > 0.0) {
            exit_quality     = 1;
            const double mid = 0.5 * (std::max(enthalpy_in, enthalpy_g) + exit);
            double part      = sat.vapor.density;
            liquid_density(pressure_pa, mid, part);
            density += superheat * part;
        }
        return density;
    };
    auto balance = [&](double mass_flux, double& exit_quality, double& drive, double& friction) {
        const double density = riser_density(mass_flux, exit_quality);
        drive                = GRAVITY * height * (down.density - density);
        friction             = resistance * mass_flux * mass_flux / (2.0 * down.density);
        return drive - friction;
    };
    double low           = 20;
    double low_quality   = 0;
    double low_drive     = 0;
    double low_friction  = 0;
    double low_residual  = balance(low, low_quality, low_drive, low_friction);
    double high          = low;
    double high_residual = low_residual;
    for (int step = 0; step < 18 && high_residual > 0.0; ++step) {
        high *= 1.6;
        double ignored_q = 0;
        double ignored_d = 0;
        double ignored_f = 0;
        high_residual    = balance(high, ignored_q, ignored_d, ignored_f);
    }
    if (!(low_residual > 0.0) || !(high_residual < 0.0)) {
        return fail("в этих K, H и Q стационарная естественная циркуляция не сошлась");
    }
    double exit_quality = 0;
    double drive        = 0;
    double friction     = 0;
    for (int step = 0; step < 40; ++step) {
        const double mid      = 0.5 * (low + high);
        const double residual = balance(mid, exit_quality, drive, friction);
        if (residual > 0.0) {
            low = mid;
        }
        else {
            high = mid;
        }
    }
    const double mass_flux = 0.5 * (low + high);
    balance(mass_flux, exit_quality, drive, friction);
    QJsonObject object;
    put_num(object, "G", mass_flux);
    put_num(object, "m_kg_s", mass_flux * area);
    put_num(object, "x_exit", exit_quality);
    put_num(object, "dp_drive_Pa", drive);
    put_num(object, "dp_fric_Pa", friction);
    object.insert(
        QStringLiteral("caution"),
        QString::fromUtf8("Один подъёмный участок, гомогенная плотность, K — жидкостный коэффициент Σ(λL/d+ξ). "
                          "Двухфазный множитель трения в K не входит"));
    return pack(object);
}
}
