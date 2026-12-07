// Created by Vadim on 22.10.2026.

#include "ai/formula/formulas-internal.hpp"

namespace explain::formula {
QString load_quality(const QJsonObject& args, double& quality, double low, double high) {
    if (!pick_num(args, {"x"}, quality)) {
        return fail("нужна сухость x, доля");
    }
    if (quality > 1.0 && quality <= 100.0) {
        return fail("x — доля от 0 до 1, не проценты");
    }
    if (quality < low || quality > high) {
        return fail("x вне диапазона формулы");
    }
    return {};
}

QString load_mix(const QJsonObject& args, Mix& mix, bool need_diameter, bool need_flux) {
    if (!pick_num(args, {"p_MPa"}, mix.pressure)) {
        return fail("нужно p_MPa");
    }
    const QString bad_x = load_quality(args, mix.quality, 1.0e-6, 1.0 - 1.0e-6);
    if (!bad_x.isEmpty()) {
        return bad_x;
    }
    const QString bad = load_sat(mix.pressure, mix.sat);
    if (!bad.isEmpty()) {
        return bad;
    }
    if (need_diameter && (!pick_num(args, {"d_m", "d"}, mix.diameter) || !(mix.diameter > 0.0) || mix.diameter > 5.0)) {
        return fail("нужен d_m в метрах");
    }
    if (need_flux && (!pick_num(args, {"G"}, mix.mass_flux) || !(mix.mass_flux > 0.0) || mix.mass_flux > 1.0e7)) {
        return fail("нужна массовая скорость G, кг/(м²·с)");
    }
    if (!(mix.sat.liquid().viscosity() > 0.0) || !(mix.sat.vapor().viscosity() > 0.0)) {
        return fail("нет вязкости фаз");
    }
    return {};
}

double phase_lambda(double reynolds) {
    if (reynolds < 2300.0) {
        return 64.0 / reynolds;
    }
    return filonenko_lambda(reynolds);
}

void put_length_drop(QJsonObject& object, const QJsonObject& args, double per_meter) {
    put_num(object, "dp_Pa_per_m", per_meter);
    double length = 0;
    if (pick_num(args, {"L_m", "L"}, length) && length > 0.0) {
        put_num(object, "dp_Pa", per_meter * length);
    }
}

QString pool_crisis(double pressure, double factor) {
    undine::Saturation sat;
    const QString bad = load_sat(pressure, sat);
    if (!bad.isEmpty()) {
        return bad;
    }
    const double liquid  = sat.liquid().density();
    const double vapor   = sat.vapor().density();
    const double latent  = sat.vapor().enthalpy() - sat.liquid().enthalpy();
    const double tension = sat.surfaceTension();
    if (!(tension > 0.0) || !(latent > 0.0) || !(vapor > 0.0) || !(liquid > vapor)) {
        return fail("нет σ или теплоты парообразования");
    }
    const double scale = std::pow(tension * GRAVITY * (liquid - vapor), 0.25);
    const double flux  = factor * latent * std::sqrt(vapor) * scale;
    QJsonObject object;
    put_num(object, "q_W_m2", flux);
    put_num(object, "k", factor);
    put_num(object, "Tsat_C", sat.temperature() - 273.15);
    object.insert(QStringLiteral("caution"),
                  QString::fromUtf8("кризис в большом объёме, не в пучке твэлов и не для лицензирования"));
    return pack(object);
}

QString film_side(double pressure, double delta, undine::State& film, undine::Saturation& sat, bool& used_sat) {
    const QString bad = load_sat(pressure, sat);
    if (!bad.isEmpty()) {
        return bad;
    }
    if (!(delta > 0.05)) {
        return fail("нужен перепад dT_K > 0.05");
    }
    used_sat            = false;
    const double film_c = sat.temperature() - 0.75 * delta;
    if (film_c < 274.15) {
        film     = sat.liquid();
        used_sat = true;
        return {};
    }
    film = undine::if97::at(sat.pressure(), film_c);
    if (film.phase() != undine::Phase::Liquid || !(film.viscosity() > 0.0) || !(film.thermalConductivity() > 0.0)) {
        film     = sat.liquid();
        used_sat = true;
    }
    return {};
}
}
