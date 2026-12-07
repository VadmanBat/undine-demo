// Created by Vadim on 22.10.2026.

#include "ai/formula/formulas-internal.hpp"

namespace explain::formula {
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
    const double latent  = sat.vapor().enthalpy() - sat.liquid().enthalpy();
    const double prandtl = sat.liquid().prandtl();
    if (!(sat.surfaceTension() > 0.0) || !(latent > 0.0) || !(prandtl > 0.0) || !(sat.liquid().viscosity() > 0.0)) {
        return fail("нет свойств насыщения для Розенау");
    }
    const double scale = std::sqrt(GRAVITY * (sat.liquid().density() - sat.vapor().density()) / sat.surfaceTension());
    const double group = sat.liquid().cp() * delta / (surface * latent * std::pow(prandtl, exponent));
    const double flux  = sat.liquid().viscosity() * latent * scale * std::pow(group, 3.0);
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
    if (!(bulk.viscosity() > 0.0) || !(bulk.thermalConductivity() > 0.0) || !(bulk.cp() > 0.0)) {
        return fail("нет свойств жидкости");
    }
    const double peclet = mass_flux * diameter * bulk.cp() / bulk.thermalConductivity();
    const double enthalpy_drop =
        peclet < 70000.0 ? 0.0022 * flux * diameter * bulk.cp() / bulk.thermalConductivity() : flux / (0.0065 * mass_flux);
    const double enthalpy     = sat.liquid().enthalpy() - enthalpy_drop;
    const undine::State onset = undine::if97::atPressureEnthalpy(pressure * 1.0e6, enthalpy);
    QJsonObject object;
    put_num(object, "Pe", peclet);
    put_num(object, "dh_sub_J_kg", enthalpy_drop);
    put_num(object, "h_osv_kJ_kg", enthalpy / 1000.0);
    if (onset.phase() != undine::Phase::OutOfRange) {
        put_num(object, "T_osv_C", onset.temperature() - 273.15);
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
}
