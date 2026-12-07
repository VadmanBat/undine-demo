// Created by Vadim on 22.10.2026.

#include "ai/formula/formulas-internal.hpp"

namespace explain::formula {
void put_flow(QJsonObject& object, const Flow& flow) {
    put_num(object, "Re", flow.reynolds);
    put_num(object, "Pr", flow.state.prandtl());
    put_num(object, "v_m_s", flow.velocity);
    put_num(object, "rho_kg_m3", flow.state.density());
}

namespace {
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
    put_num(object, "nu_m2_s", flow.state.viscosity() / flow.state.density());
    return pack(object);
}

QString calc_darcy(const QJsonObject& args) {
    Flow flow;
    const QString bad = load_flow(args, flow);
    if (!bad.isEmpty()) {
        return bad;
    }
    double length         = 0;
    double given          = 0;
    double rough          = 0;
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
        }
        else if (relative > 0.0) {
            law    = "Haaland";
            lambda = haaland_lambda(flow.reynolds, relative);
        }
        else {
            law    = "Filonenko";
            lambda = filonenko_lambda(flow.reynolds);
        }
    }
    const double drop_per_m = lambda / flow.diameter * flow.state.density() * flow.velocity * flow.velocity / 2.0;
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
        QJsonObject object =
            QJsonDocument::fromJson(lambda_only(args, blasius_lambda(reynolds), "Blasius").toUtf8()).object();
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
}
