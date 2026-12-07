// Created by Vadim on 19.10.2026.

#include "ai/formula/formulas-internal.hpp"

#include <limits>

namespace explain::formula {
QString load_sat(double p_mpa, undine::Saturation& sat) {
    const QString bad = pressure_error(p_mpa);
    if (!bad.isEmpty()) {
        return bad;
    }
    sat = undine::if97::saturationAtPressure(p_mpa * 1.0e6);
    if (sat.liquid().phase() == undine::Phase::OutOfRange || sat.vapor().phase() == undine::Phase::OutOfRange) {
        return fail("насыщение вне области IAPWS-IF97");
    }
    return {};
}

QString load_flow(const QJsonObject& args, Flow& flow) {
    double pressure    = 0;
    double temperature = 0;
    double diameter    = 0;
    if (!pick_num(args, {"p_MPa"}, pressure) || !pick_num(args, {"T_C", "T"}, temperature) ||
        !pick_num(args, {"d_m", "d"}, diameter)) {
        return fail("нужны p_MPa, T_C, d_m и G или v_m_s");
    }
    if (!(diameter > 0.0) || diameter > 5.0) {
        return fail("d_m — внутренний диаметр в метрах");
    }
    const QString bad = pressure_error(pressure);
    if (!bad.isEmpty()) {
        return bad;
    }
    flow.state = undine::if97::at(pressure * 1.0e6, temperature + 273.15);
    if (flow.state.phase() == undine::Phase::OutOfRange || !(flow.state.density() > 0.0) || !(flow.state.viscosity() > 0.0) ||
        !(flow.state.thermalConductivity() > 0.0)) {
        return fail("в этой точке нет однофазных свойств IF97");
    }
    double mass_flux        = 0;
    double velocity         = 0;
    const bool has_flux     = pick_num(args, {"G", "G_kg_m2s"}, mass_flux);
    const bool has_velocity = pick_num(args, {"v_m_s", "v"}, velocity);
    if (!has_flux && !has_velocity) {
        return fail("нужна массовая скорость G, кг/(м²·с), или скорость v_m_s");
    }
    if (has_velocity && !has_flux) {
        mass_flux = flow.state.density() * velocity;
    }
    if (mass_flux > 1.0e7) {
        return fail("G в кг/(м²·с), не в г/(см²·с)");
    }
    if (!(mass_flux > 0.0)) {
        return fail("G должно быть больше нуля");
    }
    flow.diameter  = diameter;
    flow.mass_flux = mass_flux;
    flow.velocity  = mass_flux / flow.state.density();
    flow.reynolds  = mass_flux * diameter / flow.state.viscosity();
    return {};
}

double filonenko_lambda(double reynolds) {
    const double denom = 1.82 * std::log10(reynolds) - 1.64;
    return 1.0 / (denom * denom);
}

double blasius_lambda(double reynolds) {
    return 0.3164 / std::pow(reynolds, 0.25);
}

double haaland_lambda(double reynolds, double relative_roughness) {
    const double inner = std::pow(relative_roughness / 3.7, 1.11) + 6.9 / reynolds;
    const double inv   = -1.8 * std::log10(inner);
    return 1.0 / (inv * inv);
}

double beta_at(double pressure_pa, double temperature_k) {
    constexpr double step     = 0.4;
    const undine::State left  = undine::if97::at(pressure_pa, temperature_k - step);
    const undine::State right = undine::if97::at(pressure_pa, temperature_k + step);
    if (left.phase() == undine::Phase::OutOfRange || right.phase() == undine::Phase::OutOfRange) {
        return std::numeric_limits<double>::quiet_NaN();
    }
    const double mid = 0.5 * (left.density() + right.density());
    if (!(mid > 0.0)) {
        return std::numeric_limits<double>::quiet_NaN();
    }
    return -(right.density() - left.density()) / (2.0 * step * mid);
}
}
