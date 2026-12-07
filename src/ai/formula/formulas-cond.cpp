// Created by Vadim on 22.10.2026.

#include "ai/formula/formulas-internal.hpp"

namespace explain::formula {
QString calc_nusselt_vert(const QJsonObject& args) {
    double pressure = 0;
    double delta    = 0;
    double length   = 0;
    if (!pick_num(args, {"p_MPa"}, pressure) || !pick_num(args, {"dT_K"}, delta) || !pick_num(args, {"L_m"}, length) ||
        !(length > 0.0)) {
        return fail("нужны p_MPa, dT_K, L_m");
    }
    undine::State film;
    undine::Saturation sat;
    bool saturated    = false;
    const QString bad = film_side(pressure, delta, film, sat, saturated);
    if (!bad.isEmpty()) {
        return bad;
    }
    const double latent = sat.vapor().enthalpy() - sat.liquid().enthalpy();
    const double group  = film.density() * (film.density() - sat.vapor().density()) * GRAVITY * latent *
                         std::pow(film.thermalConductivity(), 3.0) / (film.viscosity() * length * delta);
    const double alpha = 0.943 * std::pow(group, 0.25);
    QJsonObject object;
    put_num(object, "alpha_W_m2K", alpha);
    if (saturated) {
        object.insert(QStringLiteral("note"), QString::fromUtf8("свойства плёнки заменены жидкостью на насыщении"));
    }
    return pack(object);
}

QString calc_nusselt_horiz(const QJsonObject& args) {
    double pressure = 0;
    double delta    = 0;
    double diameter = 0;
    if (!pick_num(args, {"p_MPa"}, pressure) || !pick_num(args, {"dT_K"}, delta) ||
        !pick_num(args, {"d_m"}, diameter) || !(diameter > 0.0)) {
        return fail("нужны p_MPa, dT_K, d_m");
    }
    undine::State film;
    undine::Saturation sat;
    bool saturated    = false;
    const QString bad = film_side(pressure, delta, film, sat, saturated);
    if (!bad.isEmpty()) {
        return bad;
    }
    const double latent = sat.vapor().enthalpy() - sat.liquid().enthalpy();
    const double group  = film.density() * (film.density() - sat.vapor().density()) * GRAVITY * latent *
                         std::pow(film.thermalConductivity(), 3.0) / (film.viscosity() * diameter * delta);
    double alpha = 0.729 * std::pow(group, 0.25);
    double rows  = 1;
    if (pick_num(args, {"n_rows"}, rows) && rows > 1.0) {
        alpha *= std::pow(rows, -0.25);
    }
    QJsonObject object;
    put_num(object, "alpha_W_m2K", alpha);
    return pack(object);
}

QString calc_shah(const QJsonObject& args) {
    Mix mix;
    const QString bad = load_mix(args, mix, true, true);
    if (!bad.isEmpty()) {
        return bad;
    }
    const double reduced = mix.sat.pressure() / 22.064e6;
    if (!(reduced > 0.0) || !(mix.sat.liquid().prandtl() > 0.0)) {
        return fail("нет приведённого давления");
    }
    const double reynolds     = mix.mass_flux * mix.diameter / mix.sat.liquid().viscosity();
    const double liquid_alpha = 0.023 * std::pow(reynolds, 0.8) * std::pow(mix.sat.liquid().prandtl(), 0.4) *
                                mix.sat.liquid().thermalConductivity() / mix.diameter;
    const double factor = std::pow(1.0 - mix.quality, 0.8) + 3.8 * std::pow(mix.quality, 0.76) *
                                                                 std::pow(1.0 - mix.quality, 0.04) /
                                                                 std::pow(reduced, 0.38);
    QJsonObject object;
    put_num(object, "alpha_W_m2K", liquid_alpha * factor);
    put_num(object, "p_r", reduced);
    object.insert(QStringLiteral("note"), QString::fromUtf8("Shah, 1979, конденсация в трубе. Оценка, не пучок."));
    return pack(object);
}
}
