// Created by Vadim on 22.10.2026.

#include "ai/formula/formulas-internal.hpp"

namespace explain::formula {
namespace {
double prandtl_exponent(const QJsonObject& args) {
    double heat = 1;
    if (!pick_num(args, {"heat"}, heat)) {
        return 0.4;
    }
    return heat < 0.5 ? 0.3 : 0.4;
}

QString alpha_from_nu(const Flow& flow, double nusselt, const char* caution) {
    QJsonObject object;
    put_flow(object, flow);
    put_num(object, "Nu", nusselt);
    put_num(object, "alpha_W_m2K", nusselt * flow.state.thermalConductivity() / flow.diameter);
    if (caution != nullptr) {
        object.insert(QStringLiteral("caution"), QString::fromUtf8(caution));
    }
    return pack(object);
}
}

QString calc_dittus(const QJsonObject& args) {
    Flow flow;
    const QString bad = load_flow(args, flow);
    if (!bad.isEmpty()) {
        return bad;
    }
    const double exponent = prandtl_exponent(args);
    const double prandtl  = flow.state.prandtl();
    const double nusselt  = 0.023 * std::pow(flow.reynolds, 0.8) * std::pow(prandtl, exponent);
    QJsonObject object =
        QJsonDocument::fromJson(
            alpha_from_nu(flow, nusselt,
                          flow.reynolds < 10000.0 ? "Re < 10000: Диттус–Боелтер для развитой турбулентности" : nullptr)
                .toUtf8())
            .object();
    put_num(object, "n_Pr", exponent);
    return pack(object);
}

QString calc_mikheev(const QJsonObject& args) {
    Flow flow;
    const QString bad = load_flow(args, flow);
    if (!bad.isEmpty()) {
        return bad;
    }
    const double prandtl = flow.state.prandtl();
    double correction    = 1;
    double wall          = 0;
    if (pick_num(args, {"Tw_C"}, wall)) {
        const undine::State at_wall = undine::if97::at(flow.state.pressure(), wall + 273.15);
        if (!(at_wall.prandtl() > 0.0)) {
            return fail("нет Pr при температуре стенки");
        }
        correction = std::pow(prandtl / at_wall.prandtl(), 0.25);
    }
    const double nusselt = 0.021 * std::pow(flow.reynolds, 0.8) * std::pow(prandtl, 0.43) * correction;
    QJsonObject object =
        QJsonDocument::fromJson(
            alpha_from_nu(flow, nusselt,
                          flow.reynolds < 10000.0 ? "Re < 10000: Михеев для турбулентного течения" : nullptr)
                .toUtf8())
            .object();
    put_num(object, "Pr_correction", correction);
    if (!pick_num(args, {"Tw_C"}, wall)) {
        object.insert(QStringLiteral("note"), QString::fromUtf8("без Tw_C поправка (Pr/Pr_w)^0.25 принята 1"));
    }
    return pack(object);
}

QString calc_gnielinski(const QJsonObject& args) {
    Flow flow;
    const QString bad = load_flow(args, flow);
    if (!bad.isEmpty()) {
        return bad;
    }
    if (!(flow.reynolds > 3000.0)) {
        return fail("Гниелински для Re > 3000");
    }
    const double friction    = filonenko_lambda(flow.reynolds);
    const double prandtl     = flow.state.prandtl();
    const double numerator   = (friction / 8.0) * (flow.reynolds - 1000.0) * prandtl;
    const double denominator = 1.0 + 12.7 * std::sqrt(friction / 8.0) * (std::pow(prandtl, 2.0 / 3.0) - 1.0);
    return alpha_from_nu(flow, numerator / denominator, nullptr);
}

QString calc_petukhov(const QJsonObject& args) {
    Flow flow;
    const QString bad = load_flow(args, flow);
    if (!bad.isEmpty()) {
        return bad;
    }
    if (!(flow.reynolds > 10000.0)) {
        return fail("Петухов для Re > 10000");
    }
    const double friction    = filonenko_lambda(flow.reynolds);
    const double prandtl     = flow.state.prandtl();
    const double numerator   = (friction / 8.0) * flow.reynolds * prandtl;
    const double denominator = 1.07 + 12.7 * std::sqrt(friction / 8.0) * (std::pow(prandtl, 2.0 / 3.0) - 1.0);
    return alpha_from_nu(flow, numerator / denominator, nullptr);
}

QString calc_laminar(const QJsonObject& args) {
    Flow flow;
    const QString bad = load_flow(args, flow);
    if (!bad.isEmpty()) {
        return bad;
    }
    double flux_bc = 1;
    pick_num(args, {"heat_flux_bc"}, flux_bc);
    const double nusselt = flux_bc < 0.5 ? 3.66 : 4.364;
    const char* caution = flow.reynolds > 2300.0 ? "Re > 2300: это Nu стабилизированного ламинарного течения" : nullptr;
    return alpha_from_nu(flow, nusselt, caution);
}

namespace {
QString churchill(const QJsonObject& args, double lead, double prandtl_factor, bool plate) {
    double pressure        = 0;
    double fluid           = 0;
    double wall            = 0;
    double length          = 0;
    const char* length_key = plate ? "L_m" : "d_m";
    if (!pick_num(args, {"p_MPa"}, pressure) || !pick_num(args, {"T_C"}, fluid) || !pick_num(args, {"Tw_C"}, wall) ||
        !pick_num(args, {length_key}, length)) {
        return fail(plate ? "нужны p_MPa, T_C, Tw_C, L_m" : "нужны p_MPa, T_C, Tw_C, d_m");
    }
    if (!(length > 0.0)) {
        return fail("характерный размер в метрах");
    }
    const QString bad = pressure_error(pressure);
    if (!bad.isEmpty()) {
        return bad;
    }
    const double film_c       = 0.5 * (fluid + wall);
    const undine::State state = undine::if97::at(pressure * 1.0e6, film_c + 273.15);
    if (!(state.density() > 0.0) || !(state.viscosity() > 0.0) || !(state.thermalConductivity() > 0.0)) {
        return fail("нет свойств плёнки");
    }
    const double beta = beta_at(state.pressure(), state.temperature());
    if (!(beta > 0.0)) {
        return fail("не удалось взять коэффициент расширения из IF97");
    }
    const double kinematic = state.viscosity() / state.density();
    const double rayleigh =
        GRAVITY * beta * std::abs(wall - fluid) * length * length * length / (kinematic * kinematic) * state.prandtl();
    const double group = std::pow(rayleigh, 1.0 / 6.0) /
                         std::pow(1.0 + std::pow(prandtl_factor / state.prandtl(), 9.0 / 16.0), 8.0 / 27.0);
    const double nusselt = (lead + 0.387 * group) * (lead + 0.387 * group);
    QJsonObject object;
    put_num(object, "Ra", rayleigh);
    put_num(object, "Nu", nusselt);
    put_num(object, "alpha_W_m2K", nusselt * state.thermalConductivity() / length);
    put_num(object, "beta_1_K", beta);
    return pack(object);
}
}

QString calc_churchill_plate(const QJsonObject& args) {
    return churchill(args, 0.825, 0.492, true);
}

QString calc_churchill_cyl(const QJsonObject& args) {
    return churchill(args, 0.60, 0.559, false);
}

QString calc_newton(const QJsonObject& args) {
    double flux          = 0;
    double alpha         = 0;
    double delta         = 0;
    const bool has_flux  = pick_num(args, {"q_W_m2"}, flux);
    const bool has_alpha = pick_num(args, {"alpha_W_m2K"}, alpha);
    const bool has_delta = pick_num(args, {"dT_K"}, delta);
    QJsonObject object;
    if (has_flux && has_alpha && alpha != 0.0) {
        put_num(object, "dT_K", flux / alpha);
    }
    else if (has_flux && has_delta && delta != 0.0) {
        put_num(object, "alpha_W_m2K", flux / delta);
    }
    else if (has_alpha && has_delta) {
        put_num(object, "q_W_m2", alpha * delta);
    }
    else {
        return fail("нужны два из q_W_m2, alpha_W_m2K, dT_K");
    }
    return pack(object);
}
}
