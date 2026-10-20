// Created by Vadim on 19.10.2026.

#include "ai/formulas-internal.hpp"

namespace explain::formula {
namespace {
struct Mix {
    undine::Saturation sat{};
    double quality   = 0;
    double pressure  = 0;
    double diameter  = 0;
    double mass_flux = 0;
};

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
    if (!(mix.sat.liquid.viscosity > 0.0) || !(mix.sat.vapor.viscosity > 0.0)) {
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
    const double liquid  = sat.liquid.density;
    const double vapor   = sat.vapor.density;
    const double latent  = sat.vapor.enthalpy - sat.liquid.enthalpy;
    const double tension = sat.surface_tension;
    if (!(tension > 0.0) || !(latent > 0.0) || !(vapor > 0.0) || !(liquid > vapor)) {
        return fail("нет σ или теплоты парообразования");
    }
    const double scale = std::pow(tension * GRAVITY * (liquid - vapor), 0.25);
    const double flux  = factor * latent * std::sqrt(vapor) * scale;
    QJsonObject object;
    put_num(object, "q_W_m2", flux);
    put_num(object, "k", factor);
    put_num(object, "Tsat_C", sat.temperature - 273.15);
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
    const double film_c = sat.temperature - 0.75 * delta;
    if (film_c < 274.15) {
        film     = sat.liquid;
        used_sat = true;
        return {};
    }
    film = undine::if97::at(sat.pressure, film_c);
    if (film.phase != undine::Phase::Liquid || !(film.viscosity > 0.0) || !(film.thermal_conductivity > 0.0)) {
        film     = sat.liquid;
        used_sat = true;
    }
    return {};
}
}

QString calc_rohsenow(const QJsonObject& args) {
    double pressure = 0;
    double delta    = 0;
    double surface  = 0.013;
    double exponent = 1;
    if (!pick_num(args, {"p_MPa"}, pressure) || !pick_num(args, {"dT_K"}, delta) || !(delta > 0.0)) {
        return fail("нужны p_MPa и перегрев стенки dT_K");
    }
    pick_num(args, {"C_sf"}, surface);
    pick_num(args, {"n"}, exponent);
    if (!(surface > 0.0)) {
        return fail("C_sf > 0");
    }
    undine::Saturation sat;
    const QString bad = load_sat(pressure, sat);
    if (!bad.isEmpty()) {
        return bad;
    }
    const double latent  = sat.vapor.enthalpy - sat.liquid.enthalpy;
    const double prandtl = sat.liquid.prandtl();
    if (!(sat.surface_tension > 0.0) || !(latent > 0.0) || !(prandtl > 0.0) || !(sat.liquid.viscosity > 0.0)) {
        return fail("нет свойств насыщения для Розенау");
    }
    const double scale = std::sqrt(GRAVITY * (sat.liquid.density - sat.vapor.density) / sat.surface_tension);
    const double group = sat.liquid.cp * delta / (surface * latent * std::pow(prandtl, exponent));
    const double flux  = sat.liquid.viscosity * latent * scale * std::pow(group, 3.0);
    QJsonObject object;
    put_num(object, "q_W_m2", flux);
    put_num(object, "alpha_W_m2K", flux / delta);
    put_num(object, "C_sf", surface);
    object.insert(
        QStringLiteral("caution"),
        QString::fromUtf8("C_sf зависит от пары поверхность–вода. 0.013 — частая оценка, не константа стали"));
    return pack(object);
}

QString calc_jens(const QJsonObject& args) {
    double pressure = 0;
    double flux     = 0;
    if (!pick_num(args, {"p_MPa"}, pressure) || !pick_num(args, {"q_W_m2"}, flux) || !(flux > 0.0)) {
        return fail("нужны p_MPa и q_W_m2");
    }
    const QString bad = pressure_error(pressure);
    if (!bad.isEmpty()) {
        return bad;
    }
    const double delta = 25.0 * std::pow(flux / 1.0e6, 0.25) * std::exp(-pressure / 6.2);
    QJsonObject object;
    put_num(object, "dT_K", delta);
    put_num(object, "alpha_W_m2K", flux / delta);
    object.insert(QStringLiteral("note"),
                  QString::fromUtf8("Jens–Lottes, ANL-4627: q в МВт/м², p в МПа. Пузырьковое кипение воды"));
    return pack(object);
}

QString calc_kutateladze(const QJsonObject& args) {
    double pressure = 0;
    double factor   = 0.14;
    if (!pick_num(args, {"p_MPa"}, pressure)) {
        return fail("нужно p_MPa");
    }
    pick_num(args, {"k"}, factor);
    if (!(factor > 0.0) || factor > 1.0) {
        return fail("k обычно 0.13…0.16");
    }
    return pool_crisis(pressure, factor);
}

QString calc_zuber(const QJsonObject& args) {
    double pressure = 0;
    if (!pick_num(args, {"p_MPa"}, pressure)) {
        return fail("нужно p_MPa");
    }
    return pool_crisis(pressure, PI / 24.0);
}

QString calc_biasi(const QJsonObject& args) {
    double pressure  = 0;
    double diameter  = 0;
    double mass_flux = 0;
    double quality   = 0;
    if (!pick_num(args, {"p_MPa"}, pressure) || !pick_num(args, {"d_m", "d"}, diameter) ||
        !pick_num(args, {"G"}, mass_flux)) {
        return fail("нужны p_MPa, d_m, G и x");
    }
    const QString bad_x = load_quality(args, quality, -0.5, 0.99);
    if (!bad_x.isEmpty()) {
        return bad_x;
    }
    const QString bad = pressure_error(pressure);
    if (!bad.isEmpty()) {
        return bad;
    }
    if (!(diameter > 0.0) || diameter > 0.05 || !(mass_flux > 0.0) || mass_flux > 1.0e7) {
        return fail("d_m в метрах, G в кг/(м²·с)");
    }
    const double bar         = pressure * 10.0;
    const double exponent    = diameter < 0.01 ? 0.6 : 0.4;
    const double width       = std::pow(100.0 * diameter, -exponent);
    const double pressure_f  = 0.7249 + 0.099 * bar * std::exp(-0.032 * bar);
    const double pressure_h  = -1.159 + 0.149 * bar * std::exp(-0.019 * bar) + 8.99 * bar / (10.0 + bar * bar);
    const double g_sixth     = std::pow(mass_flux, 1.0 / 6.0);
    const double g_06        = std::pow(mass_flux, 0.6);
    const double branch_low  = 1.5048e8 * width / g_06 * pressure_h * (1.0 - quality);
    const double term        = 1.468 * pressure_f / g_sixth - quality;
    const double branch_high = term > 0.0 ? 2.764e7 * width / g_sixth * term : 0.0;
    const double flux        = std::max(branch_low, branch_high);
    if (!(flux > 0.0)) {
        return fail("обе ветви Biasi неположительны");
    }
    QJsonObject object;
    put_num(object, "q_W_m2", flux);
    put_num(object, "q_low_W_m2", branch_low);
    put_num(object, "q_high_W_m2", branch_high);
    double local = 0;
    if (pick_num(args, {"q_local_W_m2"}, local) && local > 0.0) {
        put_num(object, "DNBR", flux / local);
    }
    object.insert(
        QStringLiteral("caution"),
        QString::fromUtf8("Biasi: круглая равномерно гретая труба, примерно 0.3…14 МПа и 100…6000 кг/(м²·с). "
                          "Для пучка ВВЭР не заменяет методику ОКБ «Гидропресс» и не годится как лицензионный DNBR"));
    return pack(object);
}

QString calc_saha(const QJsonObject& args) {
    double pressure    = 0;
    double temperature = 0;
    double flux        = 0;
    double diameter    = 0;
    double mass_flux   = 0;
    if (!pick_num(args, {"p_MPa"}, pressure) || !pick_num(args, {"T_C"}, temperature) ||
        !pick_num(args, {"q_W_m2"}, flux) || !pick_num(args, {"d_m"}, diameter) || !pick_num(args, {"G"}, mass_flux)) {
        return fail("нужны p_MPa, T_C, q_W_m2, d_m, G");
    }
    if (!(flux > 0.0) || !(diameter > 0.0) || !(mass_flux > 0.0)) {
        return fail("q, d и G больше нуля");
    }
    const QString bad = pressure_error(pressure);
    if (!bad.isEmpty()) {
        return bad;
    }
    const undine::State bulk = undine::if97::at(pressure * 1.0e6, temperature + 273.15);
    undine::Saturation sat;
    const QString sat_bad = load_sat(pressure, sat);
    if (!sat_bad.isEmpty()) {
        return sat_bad;
    }
    if (!(bulk.viscosity > 0.0) || !(bulk.thermal_conductivity > 0.0) || !(bulk.cp > 0.0)) {
        return fail("нет свойств жидкости");
    }
    const double peclet = mass_flux * diameter * bulk.cp / bulk.thermal_conductivity;
    const double enthalpy_drop =
        peclet < 70000.0 ? 0.0022 * flux * diameter * bulk.cp / bulk.thermal_conductivity : flux / (0.0065 * mass_flux);
    const double enthalpy     = sat.liquid.enthalpy - enthalpy_drop;
    const undine::State onset = undine::if97::atPressureEnthalpy(pressure * 1.0e6, enthalpy);
    QJsonObject object;
    put_num(object, "Pe", peclet);
    put_num(object, "dh_sub_J_kg", enthalpy_drop);
    put_num(object, "h_osv_kJ_kg", enthalpy / 1000.0);
    if (onset.phase != undine::Phase::OutOfRange) {
        put_num(object, "T_osv_C", onset.temperature - 273.15);
    }
    object.insert(
        QStringLiteral("note"),
        QString::fromUtf8("Саха–Зубер, начало значительного паросодержания. Pe<70000: Nu=455, иначе St=0.0065"));
    return pack(object);
}

QString calc_dnbr(const QJsonObject& args) {
    double critical = 0;
    double local    = 0;
    if (!pick_num(args, {"q_chf_W_m2"}, critical) || !pick_num(args, {"q_W_m2"}, local) || !(local > 0.0) ||
        !(critical > 0.0)) {
        return fail("нужны q_chf_W_m2 и q_W_m2");
    }
    QJsonObject object;
    put_num(object, "DNBR", critical / local);
    return pack(object);
}

QString calc_hom_drop(const QJsonObject& args) {
    Mix mix;
    const QString bad = load_mix(args, mix, true, true);
    if (!bad.isEmpty()) {
        return bad;
    }
    const double viscosity =
        1.0 / (mix.quality / mix.sat.vapor.viscosity + (1.0 - mix.quality) / mix.sat.liquid.viscosity);
    const double density  = 1.0 / (mix.quality / mix.sat.vapor.density + (1.0 - mix.quality) / mix.sat.liquid.density);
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
    const double re_l   = flux_l * mix.diameter / mix.sat.liquid.viscosity;
    const double re_v   = flux_v * mix.diameter / mix.sat.vapor.viscosity;
    const double drop_l = phase_lambda(re_l) * flux_l * flux_l / (2.0 * mix.diameter * mix.sat.liquid.density);
    const double drop_v = phase_lambda(re_v) * flux_v * flux_v / (2.0 * mix.diameter * mix.sat.vapor.density);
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
    const double re_liquid  = mix.mass_flux * mix.diameter / mix.sat.liquid.viscosity;
    const double re_vapor   = mix.mass_flux * mix.diameter / mix.sat.vapor.viscosity;
    const double friction_l = phase_lambda(re_liquid);
    const double friction_v = phase_lambda(re_vapor);
    const double density = 1.0 / (mix.quality / mix.sat.vapor.density + (1.0 - mix.quality) / mix.sat.liquid.density);
    const double energy  = (1.0 - mix.quality) * (1.0 - mix.quality) + mix.quality * mix.quality *
                                                                          mix.sat.liquid.density * friction_v /
                                                                          (mix.sat.vapor.density * friction_l);
    const double froude          = mix.mass_flux * mix.mass_flux / (GRAVITY * mix.diameter * density * density);
    const double weber           = mix.mass_flux * mix.mass_flux * mix.diameter / (density * mix.sat.surface_tension);
    const double f_factor        = std::pow(mix.quality, 0.78) * std::pow(1.0 - mix.quality, 0.224);
    const double viscosity_ratio = mix.sat.vapor.viscosity / mix.sat.liquid.viscosity;
    const double h_factor        = std::pow(mix.sat.liquid.density / mix.sat.vapor.density, 0.91) *
                            std::pow(viscosity_ratio, 0.19) * std::pow(1.0 - viscosity_ratio, 0.7);
    if (!(mix.sat.surface_tension > 0.0) || !(froude > 0.0) || !(weber > 0.0)) {
        return fail("нет σ для Фриделя");
    }
    const double phi = energy + 3.24 * f_factor * h_factor / (std::pow(froude, 0.045) * std::pow(weber, 0.035));
    const double liquid_only =
        friction_l * mix.mass_flux * mix.mass_flux / (2.0 * mix.diameter * mix.sat.liquid.density);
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
    const double slip = (1.0 - mix.quality) / mix.quality * mix.sat.vapor.density / mix.sat.liquid.density;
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
    if (!(mix.sat.surface_tension > 0.0)) {
        return fail("нет поверхностного натяжения");
    }
    double distribution = 1.2;
    pick_num(args, {"C0"}, distribution);
    const double drift =
        1.53 * std::pow(mix.sat.surface_tension * GRAVITY * (mix.sat.liquid.density - mix.sat.vapor.density) /
                            (mix.sat.liquid.density * mix.sat.liquid.density),
                        0.25);
    const double vapor_flux = mix.mass_flux * mix.quality / mix.sat.vapor.density;
    const double mixture =
        mix.mass_flux * (mix.quality / mix.sat.vapor.density + (1.0 - mix.quality) / mix.sat.liquid.density);
    const double denominator = distribution * mixture + drift;
    QJsonObject object;
    put_num(object, "alpha", vapor_flux / denominator);
    put_num(object, "Ugj_m_s", drift);
    put_num(object, "C0", distribution);
    object.insert(QStringLiteral("note"), QString::fromUtf8("Zuber–Findlay, пузырьковый вертикальный поток, C0=1.2"));
    return pack(object);
}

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
    const double latent = sat.vapor.enthalpy - sat.liquid.enthalpy;
    const double group  = film.density * (film.density - sat.vapor.density) * GRAVITY * latent *
                         std::pow(film.thermal_conductivity, 3.0) / (film.viscosity * length * delta);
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
    const double latent = sat.vapor.enthalpy - sat.liquid.enthalpy;
    const double group  = film.density * (film.density - sat.vapor.density) * GRAVITY * latent *
                         std::pow(film.thermal_conductivity, 3.0) / (film.viscosity * diameter * delta);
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
    const double reduced = mix.sat.pressure / 22.064e6;
    if (!(reduced > 0.0) || !(mix.sat.liquid.prandtl() > 0.0)) {
        return fail("нет приведённого давления");
    }
    const double reynolds     = mix.mass_flux * mix.diameter / mix.sat.liquid.viscosity;
    const double liquid_alpha = 0.023 * std::pow(reynolds, 0.8) * std::pow(mix.sat.liquid.prandtl(), 0.4) *
                                mix.sat.liquid.thermal_conductivity / mix.diameter;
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
