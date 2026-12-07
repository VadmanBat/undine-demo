// Created by Vadim on 22.10.2026.

#include "ai/formula/formulas-internal.hpp"

namespace explain::formula {
QString calc_hom_drop(const QJsonObject& args) {
    Mix mix;
    const QString bad = load_mix(args, mix, true, true);
    if (!bad.isEmpty()) {
        return bad;
    }
    const double viscosity =
        1.0 / (mix.quality / mix.sat.vapor().viscosity() + (1.0 - mix.quality) / mix.sat.liquid().viscosity());
    const double density  = 1.0 / (mix.quality / mix.sat.vapor().density() + (1.0 - mix.quality) / mix.sat.liquid().density());
    const double reynolds = mix.mass_flux * mix.diameter / viscosity;
    const double lambda   = phase_lambda(reynolds);
    const double per_m    = lambda * mix.mass_flux * mix.mass_flux / (2.0 * mix.diameter * density);
    QJsonObject object;
    put_num(object, "rho_h", density);
    put_num(object, "Re_h", reynolds);
    put_num(object, "lambda_darcy", lambda);
    put_length_drop(object, args, per_m);
    object.insert(QStringLiteral("note"), QString::fromUtf8("гомогенная модель, вязкость МакАдамса, λ Дарси"));
    return pack(object);
}

QString calc_lockhart(const QJsonObject& args) {
    Mix mix;
    const QString bad = load_mix(args, mix, true, true);
    if (!bad.isEmpty()) {
        return bad;
    }
    const double flux_l = mix.mass_flux * (1.0 - mix.quality);
    const double flux_v = mix.mass_flux * mix.quality;
    const double re_l   = flux_l * mix.diameter / mix.sat.liquid().viscosity();
    const double re_v   = flux_v * mix.diameter / mix.sat.vapor().viscosity();
    const double drop_l = phase_lambda(re_l) * flux_l * flux_l / (2.0 * mix.diameter * mix.sat.liquid().density());
    const double drop_v = phase_lambda(re_v) * flux_v * flux_v / (2.0 * mix.diameter * mix.sat.vapor().density());
    if (!(drop_v > 0.0)) {
        return fail("паровая составляющая перепада нулевая");
    }
    const double martinelli = std::sqrt(drop_l / drop_v);
    const double phi        = 1.0 + 20.0 / martinelli + 1.0 / (martinelli * martinelli);
    QJsonObject object;
    put_num(object, "X_tt", martinelli);
    put_num(object, "phi_l2", phi);
    put_length_drop(object, args, phi * drop_l);
    object.insert(QStringLiteral("note"), QString::fromUtf8("Локхарт–Мартинелли, Chisholm C=20, турбулент–турбулент"));
    return pack(object);
}

QString calc_friedel(const QJsonObject& args) {
    Mix mix;
    const QString bad = load_mix(args, mix, true, true);
    if (!bad.isEmpty()) {
        return bad;
    }
    const double re_liquid  = mix.mass_flux * mix.diameter / mix.sat.liquid().viscosity();
    const double re_vapor   = mix.mass_flux * mix.diameter / mix.sat.vapor().viscosity();
    const double friction_l = phase_lambda(re_liquid);
    const double friction_v = phase_lambda(re_vapor);
    const double density = 1.0 / (mix.quality / mix.sat.vapor().density() + (1.0 - mix.quality) / mix.sat.liquid().density());
    const double energy  = (1.0 - mix.quality) * (1.0 - mix.quality) + mix.quality * mix.quality *
                                                                          mix.sat.liquid().density() * friction_v /
                                                                          (mix.sat.vapor().density() * friction_l);
    const double froude          = mix.mass_flux * mix.mass_flux / (GRAVITY * mix.diameter * density * density);
    const double weber           = mix.mass_flux * mix.mass_flux * mix.diameter / (density * mix.sat.surfaceTension());
    const double f_factor        = std::pow(mix.quality, 0.78) * std::pow(1.0 - mix.quality, 0.224);
    const double viscosity_ratio = mix.sat.vapor().viscosity() / mix.sat.liquid().viscosity();
    const double h_factor        = std::pow(mix.sat.liquid().density() / mix.sat.vapor().density(), 0.91) *
                            std::pow(viscosity_ratio, 0.19) * std::pow(1.0 - viscosity_ratio, 0.7);
    if (!(mix.sat.surfaceTension() > 0.0) || !(froude > 0.0) || !(weber > 0.0)) {
        return fail("нет σ для Фриделя");
    }
    const double phi = energy + 3.24 * f_factor * h_factor / (std::pow(froude, 0.045) * std::pow(weber, 0.035));
    const double liquid_only =
        friction_l * mix.mass_flux * mix.mass_flux / (2.0 * mix.diameter * mix.sat.liquid().density());
    QJsonObject object;
    put_num(object, "phi_lo2", phi);
    put_length_drop(object, args, phi * liquid_only);
    object.insert(QStringLiteral("note"),
                  QString::fromUtf8("Friedel, 1979. Множитель к течению всей массы как жидкости"));
    return pack(object);
}

QString calc_void_hom(const QJsonObject& args) {
    Mix mix;
    const QString bad = load_mix(args, mix, false, false);
    if (!bad.isEmpty()) {
        return bad;
    }
    const double slip = (1.0 - mix.quality) / mix.quality * mix.sat.vapor().density() / mix.sat.liquid().density();
    QJsonObject object;
    put_num(object, "alpha", 1.0 / (1.0 + slip));
    return pack(object);
}

QString calc_void_armand(const QJsonObject& args) {
    const QString body = calc_void_hom(args);
    QJsonObject object = QJsonDocument::fromJson(body.toUtf8()).object();
    if (object.contains(QStringLiteral("error"))) {
        return body;
    }
    const double homogeneous = object.value(QStringLiteral("alpha")).toString().toDouble();
    put_num(object, "alpha", 0.833 * homogeneous);
    if (homogeneous > 0.9) {
        object.insert(QStringLiteral("caution"), QString::fromUtf8("Арманд 0.833β обычно до β=0.9"));
    }
    return pack(object);
}

QString calc_void_drift(const QJsonObject& args) {
    Mix mix;
    const QString bad = load_mix(args, mix, false, true);
    if (!bad.isEmpty()) {
        return bad;
    }
    if (!(mix.sat.surfaceTension() > 0.0)) {
        return fail("нет поверхностного натяжения");
    }
    double distribution = 1.2;
    pick_num(args, {"C0"}, distribution);
    const double drift =
        1.53 * std::pow(mix.sat.surfaceTension() * GRAVITY * (mix.sat.liquid().density() - mix.sat.vapor().density()) /
                            (mix.sat.liquid().density() * mix.sat.liquid().density()),
                        0.25);
    const double vapor_flux = mix.mass_flux * mix.quality / mix.sat.vapor().density();
    const double mixture =
        mix.mass_flux * (mix.quality / mix.sat.vapor().density() + (1.0 - mix.quality) / mix.sat.liquid().density());
    const double denominator = distribution * mixture + drift;
    QJsonObject object;
    put_num(object, "alpha", vapor_flux / denominator);
    put_num(object, "Ugj_m_s", drift);
    put_num(object, "C0", distribution);
    object.insert(QStringLiteral("note"), QString::fromUtf8("Zuber–Findlay, пузырьковый вертикальный поток, C0=1.2"));
    return pack(object);
}
}
