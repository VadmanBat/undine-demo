// Created by Vadim on 19.10.2026.

#include "ai/formulas-internal.hpp"

namespace explain::formula {
namespace {
void put_flow(QJsonObject& object, const Flow& flow) {
    put_num(object, "Re", flow.reynolds);
    put_num(object, "Pr", flow.state.prandtl());
    put_num(object, "v_m_s", flow.velocity);
    put_num(object, "rho_kg_m3", flow.state.density);
}

QString lambda_only(const QJsonObject& args, double lambda, const char* law) {
    double reynolds = 0;
    if (!pick_num(args, {"Re"}, reynolds)) {
        Flow flow;
        const QString bad = load_flow(args, flow);
        if (!bad.isEmpty()) {
            return bad;
        }
        reynolds = flow.reynolds;
    }
    if (!(reynolds > 0.0)) {
        return fail("Re должно быть больше нуля");
    }
    QJsonObject object;
    put_num(object, "Re", reynolds);
    put_num(object, "lambda_darcy", lambda);
    object.insert(QStringLiteral("law"), QString::fromUtf8(law));
    return pack(object);
}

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
    put_num(object, "alpha_W_m2K", nusselt * flow.state.thermal_conductivity / flow.diameter);
    if (caution != nullptr) {
        object.insert(QStringLiteral("caution"), QString::fromUtf8(caution));
    }
    return pack(object);
}

}

QString calc_reynolds(const QJsonObject& args) {
    Flow flow;
    const QString bad = load_flow(args, flow);
    if (!bad.isEmpty()) {
        return bad;
    }
    QJsonObject object;
    put_flow(object, flow);
    put_num(object, "Pe", flow.reynolds * flow.state.prandtl());
    put_num(object, "nu_m2_s", flow.state.viscosity / flow.state.density);
    return pack(object);
}

QString calc_darcy(const QJsonObject& args) {
    Flow flow;
    const QString bad = load_flow(args, flow);
    if (!bad.isEmpty()) {
        return bad;
    }
    double length = 0;
    double given  = 0;
    double rough  = 0;
    const bool has_length = pick_num(args, {"L_m", "L"}, length);
    const bool has_lambda = pick_num(args, {"lambda", "lambda_darcy"}, given);
    pick_num(args, {"eps_m"}, rough);
    if (has_length && (!(length > 0.0) || length > 1.0e5)) {
        return fail("L_m — длина в метрах");
    }
    const char* law = "задана";
    double lambda   = given;
    if (!has_lambda) {
        if (!(flow.reynolds > 0.0)) {
            return fail("Re должно быть больше нуля");
        }
        const double relative = rough > 0.0 ? rough / flow.diameter : 0.0;
        if (flow.reynolds < 2300.0) {
            law    = "64/Re";
            lambda = 64.0 / flow.reynolds;
        } else if (relative > 0.0) {
            law    = "Haaland";
            lambda = haaland_lambda(flow.reynolds, relative);
        } else {
            law    = "Filonenko";
            lambda = filonenko_lambda(flow.reynolds);
        }
    }
    const double drop_per_m =
        lambda / flow.diameter * flow.state.density * flow.velocity * flow.velocity / 2.0;
    QJsonObject object;
    put_flow(object, flow);
    put_num(object, "lambda_darcy", lambda);
    put_num(object, "dp_Pa_per_m", drop_per_m);
    if (has_length) {
        put_num(object, "dp_Pa", drop_per_m * length);
    }
    object.insert(QStringLiteral("law"), QString::fromUtf8(law));
    return pack(object);
}

QString calc_blasius(const QJsonObject& args) {
    double reynolds = 0;
    if (!pick_num(args, {"Re"}, reynolds)) {
        Flow flow;
        const QString bad = load_flow(args, flow);
        if (!bad.isEmpty()) {
            return bad;
        }
        reynolds = flow.reynolds;
    }
    if (reynolds < 4000.0 || reynolds > 1.0e5) {
        QJsonObject object = QJsonDocument::fromJson(
                                 lambda_only(args, blasius_lambda(reynolds), "Blasius").toUtf8())
                                 .object();
        object.insert(QStringLiteral("caution"),
                      QString::fromUtf8("Блазиус обычно для 4000 < Re < 1e5, гладкая труба, λ Дарси"));
        return pack(object);
    }
    return lambda_only(args, blasius_lambda(reynolds), "Blasius");
}

QString calc_filonenko(const QJsonObject& args) {
    double reynolds = 0;
    if (!pick_num(args, {"Re"}, reynolds)) {
        Flow flow;
        const QString bad = load_flow(args, flow);
        if (!bad.isEmpty()) {
            return bad;
        }
        reynolds = flow.reynolds;
    }
    if (!(reynolds > 4000.0)) {
        return fail("Филоненко для турбулентной гладкой трубы, Re > 4000");
    }
    return lambda_only(args, filonenko_lambda(reynolds), "Filonenko");
}

QString calc_haaland(const QJsonObject& args) {
    double reynolds = 0;
    double diameter = 0;
    double rough    = 0;
    if (!pick_num(args, {"eps_m"}, rough) || !(rough >= 0.0)) {
        return fail("нужна шероховатость eps_m, м");
    }
    if (!pick_num(args, {"Re"}, reynolds) || !pick_num(args, {"d_m", "d"}, diameter)) {
        Flow flow;
        const QString bad = load_flow(args, flow);
        if (!bad.isEmpty()) {
            return bad;
        }
        reynolds = flow.reynolds;
        diameter = flow.diameter;
    }
    if (!(reynolds > 4000.0) || !(diameter > 0.0)) {
        return fail("Haaland: Re > 4000 и d_m > 0");
    }
    return lambda_only(args, haaland_lambda(reynolds, rough / diameter), "Haaland");
}

QString calc_loss(const QJsonObject& args) {
    double xi = 0;
    if (!pick_num(args, {"xi", "zeta"}, xi) || !(xi >= 0.0)) {
        return fail("нужен коэффициент местного сопротивления xi");
    }
    double density = 0;
    double velocity = 0;
    if (!pick_num(args, {"rho"}, density) || !pick_num(args, {"v_m_s", "v"}, velocity)) {
        Flow flow;
        const QString bad = load_flow(args, flow);
        if (!bad.isEmpty()) {
            return bad;
        }
        density  = flow.state.density;
        velocity = flow.velocity;
    }
    QJsonObject object;
    put_num(object, "dp_Pa", xi * density * velocity * velocity / 2.0);
    object.insert(QStringLiteral("note"), QString::fromUtf8("скоростной напор по скорости в том сечении, к которому отнесён xi"));
    return pack(object);
}

QString calc_expansion(const QJsonObject& args) {
    double area_in  = 0;
    double area_out = 0;
    double density  = 0;
    double velocity = 0;
    if (!pick_num(args, {"A1_m2"}, area_in) || !pick_num(args, {"A2_m2"}, area_out) || !(area_out > area_in) ||
        !(area_in > 0.0)) {
        return fail("нужны A1_m2 < A2_m2, внезапное расширение");
    }
    if (!pick_num(args, {"rho"}, density) || !pick_num(args, {"v1_m_s"}, velocity)) {
        return fail("нужны rho и скорость до расширения v1_m_s");
    }
    const double ratio = 1.0 - area_in / area_out;
    const double xi    = ratio * ratio;
    QJsonObject object;
    put_num(object, "xi_on_v1", xi);
    put_num(object, "dp_Pa", xi * density * velocity * velocity / 2.0);
    object.insert(QStringLiteral("note"), QString::fromUtf8("Борда–Карно, xi отнесён к скорости в узком сечении"));
    return pack(object);
}

QString calc_head(const QJsonObject& args) {
    double rise = 0;
    if (!pick_num(args, {"dz_m"}, rise)) {
        return fail("нужен перепад высоты dz_m, м, вверх положительный");
    }
    double density = 0;
    if (!pick_num(args, {"rho"}, density)) {
        Flow flow;
        double pressure = 0;
        double temperature = 0;
        if (!pick_num(args, {"p_MPa"}, pressure) || !pick_num(args, {"T_C"}, temperature)) {
            return fail("нужны rho или p_MPa и T_C");
        }
        const QString bad = pressure_error(pressure);
        if (!bad.isEmpty()) {
            return bad;
        }
        const undine::State state = undine::if97::at(pressure * 1.0e6, temperature + 273.15);
        if (!(state.density > 0.0)) {
            return fail("нет плотности IF97");
        }
        density = state.density;
    }
    QJsonObject object;
    put_num(object, "dp_Pa", density * GRAVITY * rise);
    put_num(object, "rho_kg_m3", density);
    return pack(object);
}

QString calc_accel(const QJsonObject& args) {
    double mass_flux = 0;
    double rho1      = 0;
    double rho2      = 0;
    if (!pick_num(args, {"G"}, mass_flux) || !(mass_flux > 0.0)) {
        return fail("нужна массовая скорость G, кг/(м²·с)");
    }
    if (!pick_num(args, {"rho1"}, rho1) || !pick_num(args, {"rho2"}, rho2) || !(rho1 > 0.0) || !(rho2 > 0.0)) {
        return fail("нужны плотности rho1 и rho2, кг/м³");
    }
    QJsonObject object;
    put_num(object, "dp_Pa", mass_flux * mass_flux * (1.0 / rho2 - 1.0 / rho1));
    return pack(object);
}

QString calc_joukowsky(const QJsonObject& args) {
    double pressure    = 0;
    double temperature = 0;
    double delta_v     = 0;
    if (!pick_num(args, {"p_MPa"}, pressure) || !pick_num(args, {"T_C"}, temperature) ||
        !pick_num(args, {"dv_m_s"}, delta_v)) {
        return fail("нужны p_MPa, T_C и скачок скорости dv_m_s");
    }
    const QString bad = pressure_error(pressure);
    if (!bad.isEmpty()) {
        return bad;
    }
    const undine::State state = undine::if97::at(pressure * 1.0e6, temperature + 273.15);
    if (!(state.density > 0.0) || !(state.speed_of_sound > 0.0)) {
        return fail("нет плотности или скорости звука IF97");
    }
    QJsonObject object;
    put_num(object, "a_m_s", state.speed_of_sound);
    put_num(object, "dp_Pa", state.density * state.speed_of_sound * std::abs(delta_v));
    object.insert(QStringLiteral("note"),
                  QString::fromUtf8("Жуковский, прямой гидравлический удар в жёсткой трубе"));
    return pack(object);
}

QString calc_mass_flux(const QJsonObject& args) {
    double mass = 0;
    double area = 0;
    if (!pick_num(args, {"m_kg_s"}, mass) || !pick_num(args, {"A_m2"}, area) || !(area > 0.0)) {
        return fail("нужны m_kg_s и A_m2");
    }
    QJsonObject object;
    put_num(object, "G", mass / area);
    return pack(object);
}

QString calc_bundle(const QJsonObject& args) {
    double rod   = 0;
    double pitch = 0;
    if (!pick_num(args, {"d_rod_m"}, rod) || !pick_num(args, {"pitch_m"}, pitch) || !(rod > 0.0) ||
        !(pitch > rod)) {
        return fail("нужны d_rod_m и pitch_m > d_rod_m");
    }
    const QString lattice = args.value(QStringLiteral("lattice")).toString().toLower();
    const bool triangular = lattice.isEmpty() || lattice.contains(QStringLiteral("tri")) ||
                            lattice.contains(QString::fromUtf8("треуг")) || lattice.contains(QStringLiteral("vver"));
    double area = 0;
    double wet  = 0;
    if (triangular) {
        area = pitch * pitch * std::sqrt(3.0) / 4.0 - PI * rod * rod / 8.0;
        wet  = PI * rod / 2.0;
    } else {
        area = pitch * pitch - PI * rod * rod / 4.0;
        wet  = PI * rod;
    }
    if (!(area > 0.0)) {
        return fail("шаг слишком мал для стержня");
    }
    QJsonObject object;
    put_num(object, "d_h_m", 4.0 * area / wet);
    put_num(object, "A_cell_m2", area);
    object.insert(QStringLiteral("lattice"), triangular ? QStringLiteral("triangular") : QStringLiteral("square"));
    object.insert(QStringLiteral("note"),
                  QString::fromUtf8("ячейка пучка: треугольная как у ВВЭР, квадратная как у PWR. Типичный ВВЭР-1000: d=0.0091 м, шаг=0.01275 м"));
    return pack(object);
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
    QJsonObject object = QJsonDocument::fromJson(
                             alpha_from_nu(flow, nusselt,
                                           flow.reynolds < 10000.0
                                               ? "Re < 10000: Диттус–Боелтер для развитой турбулентности"
                                               : nullptr)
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
        const undine::State at_wall = undine::if97::at(flow.state.pressure, wall + 273.15);
        if (!(at_wall.prandtl() > 0.0)) {
            return fail("нет Pr при температуре стенки");
        }
        correction = std::pow(prandtl / at_wall.prandtl(), 0.25);
    }
    const double nusselt = 0.021 * std::pow(flow.reynolds, 0.8) * std::pow(prandtl, 0.43) * correction;
    QJsonObject object =
        QJsonDocument::fromJson(alpha_from_nu(flow, nusselt, flow.reynolds < 10000.0
                                                                     ? "Re < 10000: Михеев для турбулентного течения"
                                                                     : nullptr)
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
    const double friction = filonenko_lambda(flow.reynolds);
    const double prandtl  = flow.state.prandtl();
    const double numerator = (friction / 8.0) * (flow.reynolds - 1000.0) * prandtl;
    const double denominator =
        1.0 + 12.7 * std::sqrt(friction / 8.0) * (std::pow(prandtl, 2.0 / 3.0) - 1.0);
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
    const double friction = filonenko_lambda(flow.reynolds);
    const double prandtl  = flow.state.prandtl();
    const double numerator = (friction / 8.0) * flow.reynolds * prandtl;
    const double denominator =
        1.07 + 12.7 * std::sqrt(friction / 8.0) * (std::pow(prandtl, 2.0 / 3.0) - 1.0);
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
    const char* caution =
        flow.reynolds > 2300.0 ? "Re > 2300: это Nu стабилизированного ламинарного течения" : nullptr;
    return alpha_from_nu(flow, nusselt, caution);
}

namespace {
QString churchill(const QJsonObject& args, double lead, double prandtl_factor, bool plate) {
    double pressure = 0;
    double fluid    = 0;
    double wall     = 0;
    double length   = 0;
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
    const double film_c = 0.5 * (fluid + wall);
    const undine::State state = undine::if97::at(pressure * 1.0e6, film_c + 273.15);
    if (!(state.density > 0.0) || !(state.viscosity > 0.0) || !(state.thermal_conductivity > 0.0)) {
        return fail("нет свойств плёнки");
    }
    const double beta = beta_at(state.pressure, state.temperature);
    if (!(beta > 0.0)) {
        return fail("не удалось взять коэффициент расширения из IF97");
    }
    const double kinematic = state.viscosity / state.density;
    const double rayleigh  = GRAVITY * beta * std::abs(wall - fluid) * length * length * length / (kinematic * kinematic) *
                            state.prandtl();
    const double group = std::pow(rayleigh, 1.0 / 6.0) /
                         std::pow(1.0 + std::pow(prandtl_factor / state.prandtl(), 9.0 / 16.0), 8.0 / 27.0);
    const double nusselt = (lead + 0.387 * group) * (lead + 0.387 * group);
    QJsonObject object;
    put_num(object, "Ra", rayleigh);
    put_num(object, "Nu", nusselt);
    put_num(object, "alpha_W_m2K", nusselt * state.thermal_conductivity / length);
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
    double flux  = 0;
    double alpha = 0;
    double delta = 0;
    const bool has_flux  = pick_num(args, {"q_W_m2"}, flux);
    const bool has_alpha = pick_num(args, {"alpha_W_m2K"}, alpha);
    const bool has_delta = pick_num(args, {"dT_K"}, delta);
    QJsonObject object;
    if (has_flux && has_alpha && alpha != 0.0) {
        put_num(object, "dT_K", flux / alpha);
    } else if (has_flux && has_delta && delta != 0.0) {
        put_num(object, "alpha_W_m2K", flux / delta);
    } else if (has_alpha && has_delta) {
        put_num(object, "q_W_m2", alpha * delta);
    } else {
        return fail("нужны два из q_W_m2, alpha_W_m2K, dT_K");
    }
    return pack(object);
}
}
