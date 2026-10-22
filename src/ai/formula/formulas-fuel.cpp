// Created by Vadim on 22.10.2026.

#include "ai/formula/formulas-internal.hpp"

namespace explain::formula {
QString calc_linear(const QJsonObject& args) {
    double linear         = 0;
    double flux           = 0;
    double diameter       = 0;
    const bool has_linear = pick_num(args, {"q_l_W_m"}, linear);
    const bool has_flux   = pick_num(args, {"q_W_m2"}, flux) && pick_num(args, {"d_m"}, diameter);
    QJsonObject object;
    if (has_flux && diameter > 0.0) {
        put_num(object, "q_l_W_m", PI * diameter * flux);
    }
    else if (has_linear && pick_num(args, {"d_m"}, diameter) && diameter > 0.0) {
        put_num(object, "q_W_m2", linear / (PI * diameter));
    }
    else {
        return fail("нужны q_W_m2 и d_m либо q_l_W_m и d_m");
    }
    return pack(object);
}

QString calc_fuel_pellet(const QJsonObject& args) {
    double linear = 0;
    double lambda = 0;
    if (!pick_num(args, {"q_l_W_m"}, linear) || !pick_num(args, {"lambda_W_mK"}, lambda) || !(lambda > 0.0)) {
        return fail("нужны q_l_W_m и lambda_W_mK топлива");
    }
    QJsonObject object;
    put_num(object, "dT_K", linear / (4.0 * PI * lambda));
    object.insert(QStringLiteral("note"),
                  QString::fromUtf8("равномерное энерговыделение, постоянная λ, перепад центр–поверхность таблетки"));
    return pack(object);
}

QString calc_fuel_gap(const QJsonObject& args) {
    double linear   = 0;
    double diameter = 0;
    double alpha    = 0;
    if (!pick_num(args, {"q_l_W_m"}, linear) || !pick_num(args, {"d_m"}, diameter) ||
        !pick_num(args, {"h_gap_W_m2K"}, alpha) || !(diameter > 0.0) || !(alpha > 0.0)) {
        return fail("нужны q_l_W_m, d_m зазора и h_gap_W_m2K");
    }
    QJsonObject object;
    put_num(object, "dT_K", linear / (PI * diameter * alpha));
    return pack(object);
}

QString calc_fuel_clad(const QJsonObject& args) {
    double linear = 0;
    double inner  = 0;
    double outer  = 0;
    double lambda = 0;
    if (!pick_num(args, {"q_l_W_m"}, linear) || !pick_num(args, {"d_i_m"}, inner) ||
        !pick_num(args, {"d_o_m"}, outer) || !pick_num(args, {"lambda_W_mK"}, lambda) || !(outer > inner) ||
        !(inner > 0.0) || !(lambda > 0.0)) {
        return fail("нужны q_l_W_m, d_i_m, d_o_m, lambda_W_mK оболочки");
    }
    QJsonObject object;
    put_num(object, "dT_K", linear * std::log(outer / inner) / (2.0 * PI * lambda));
    return pack(object);
}
}
