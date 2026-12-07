// Created by Vadim on 22.10.2026.

#include "ai/formula/formulas-internal.hpp"

namespace explain::formula {
QString calc_loss(const QJsonObject& args) {
    double xi = 0;
    if (!pick_num(args, {"xi", "zeta"}, xi) || !(xi >= 0.0)) {
        return fail("нужен коэффициент местного сопротивления xi");
    }
    double density  = 0;
    double velocity = 0;
    if (!pick_num(args, {"rho"}, density) || !pick_num(args, {"v_m_s", "v"}, velocity)) {
        Flow flow;
        const QString bad = load_flow(args, flow);
        if (!bad.isEmpty()) {
            return bad;
        }
        density  = flow.state.density();
        velocity = flow.velocity;
    }
    QJsonObject object;
    put_num(object, "dp_Pa", xi * density * velocity * velocity / 2.0);
    object.insert(QStringLiteral("note"),
                  QString::fromUtf8("скоростной напор по скорости в том сечении, к которому отнесён xi"));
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
        double pressure    = 0;
        double temperature = 0;
        if (!pick_num(args, {"p_MPa"}, pressure) || !pick_num(args, {"T_C"}, temperature)) {
            return fail("нужны rho или p_MPa и T_C");
        }
        const QString bad = pressure_error(pressure);
        if (!bad.isEmpty()) {
            return bad;
        }
        const undine::State state = undine::if97::at(pressure * 1.0e6, temperature + 273.15);
        if (!(state.density() > 0.0)) {
            return fail("нет плотности IF97");
        }
        density = state.density();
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
    if (!(state.density() > 0.0) || !(state.speedOfSound() > 0.0)) {
        return fail("нет плотности или скорости звука IF97");
    }
    QJsonObject object;
    put_num(object, "a_m_s", state.speedOfSound());
    put_num(object, "dp_Pa", state.density() * state.speedOfSound() * std::abs(delta_v));
    object.insert(QStringLiteral("note"), QString::fromUtf8("Жуковский, прямой гидравлический удар в жёсткой трубе"));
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
    if (!pick_num(args, {"d_rod_m"}, rod) || !pick_num(args, {"pitch_m"}, pitch) || !(rod > 0.0) || !(pitch > rod)) {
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
    }
    else {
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
    object.insert(QStringLiteral("note"), QString::fromUtf8("ячейка пучка: треугольная как у ВВЭР, квадратная как у "
                                                            "PWR. Типичный ВВЭР-1000: d=0.0091 м, шаг=0.01275 м"));
    return pack(object);
}
}
