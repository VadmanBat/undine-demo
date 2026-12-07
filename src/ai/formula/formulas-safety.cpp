// Created by Vadim on 22.10.2026.

#include "ai/formula/formulas-internal.hpp"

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
    if (state.phase() == undine::Phase::OutOfRange || !(state.density() > 0.0)) {
        return false;
    }
    density = state.density();
    return true;
}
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
    if (inlet.phase() == undine::Phase::OutOfRange || !(inlet.entropy() > 0.0)) {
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
            const undine::State state = undine::if97::atPressureEntropy(probe, inlet.entropy());
            if (state.phase() == undine::Phase::OutOfRange || !(state.density() > 0.0)) {
                continue;
            }
            const double drop = inlet.enthalpy() - state.enthalpy();
            if (!(drop > 0.0)) {
                continue;
            }
            const double flux = state.density() * std::sqrt(2.0 * drop);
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
    put_num(object, "h0_kJ_kg", inlet.enthalpy() / 1000.0);
    put_num(object, "s_kJ_kgK", inlet.entropy() / 1000.0);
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
    if (down.phase() != undine::Phase::Liquid || !(down.density() > 0.0)) {
        return fail("опускной участок должен быть жидкостью");
    }
    const double enthalpy_in = down.enthalpy();
    const double enthalpy_f  = sat.liquid().enthalpy();
    const double enthalpy_g  = sat.vapor().enthalpy();
    const auto riser_density = [&](double mass_flux, double& exit_quality) {
        exit_quality      = 0;
        const double mass = mass_flux * area;
        if (!(mass > 0.0)) {
            return 0.0;
        }
        const double exit = enthalpy_in + power / mass;
        const double span = exit - enthalpy_in;
        if (!(span > 0.0)) {
            return down.density();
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
            double part      = down.density();
            liquid_density(pressure_pa, mid, part);
            density += subcooled * part;
        }
        if (boiling > 0.0) {
            const double span_fg         = enthalpy_g - enthalpy_f;
            const double start_h         = std::max(enthalpy_in, enthalpy_f);
            const double end_h           = std::min(exit, enthalpy_g);
            const double specific_liquid = 1.0 / sat.liquid().density();
            const double specific_span   = 1.0 / sat.vapor().density() - specific_liquid;
            const double specific_start  = specific_liquid + (start_h - enthalpy_f) / span_fg * specific_span;
            const double specific_end    = specific_liquid + (end_h - enthalpy_f) / span_fg * specific_span;
            exit_quality                 = (std::min(exit, enthalpy_g) - enthalpy_f) / span_fg;
            density += boiling * length_average_density(specific_start, specific_end);
        }
        if (superheat > 0.0) {
            exit_quality     = 1;
            const double mid = 0.5 * (std::max(enthalpy_in, enthalpy_g) + exit);
            double part      = sat.vapor().density();
            liquid_density(pressure_pa, mid, part);
            density += superheat * part;
        }
        return density;
    };
    auto balance = [&](double mass_flux, double& exit_quality, double& drive, double& friction) {
        const double density = riser_density(mass_flux, exit_quality);
        drive                = GRAVITY * height * (down.density() - density);
        friction             = resistance * mass_flux * mass_flux / (2.0 * down.density());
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
