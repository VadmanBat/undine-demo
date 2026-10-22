// Created by Vadim on 22.10.2026.

#include "ai/formula/formulas-internal.hpp"

namespace explain::formula {
QString calc_lmtd(const QJsonObject& args) {
    double hot  = 0;
    double cold = 0;
    if (!pick_num(args, {"dT1_K"}, hot) || !pick_num(args, {"dT2_K"}, cold)) {
        return fail("нужны концевые разности dT1_K и dT2_K");
    }
    if (!(hot > 0.0) || !(cold > 0.0)) {
        return fail("обе концевые разности должны быть больше нуля");
    }
    const double mean = std::abs(hot - cold) < 1.0e-9 * hot ? hot : (hot - cold) / std::log(hot / cold);
    QJsonObject object;
    put_num(object, "LMTD_K", mean);
    return pack(object);
}

QString calc_ntu(const QJsonObject& args) {
    double ntu   = 0;
    double ratio = 0;
    if (!pick_num(args, {"NTU"}, ntu) || !(ntu >= 0.0)) {
        return fail("нужно NTU >= 0");
    }
    QString kind = args.value(QStringLiteral("kind")).toString().toLower();
    if (kind.isEmpty()) {
        kind = QStringLiteral("counter");
    }
    const bool evaporator = kind.contains(QStringLiteral("evap")) || kind.contains(QString::fromUtf8("кип")) ||
                            kind.contains(QString::fromUtf8("конден"));
    const bool parallel  = kind.contains(QStringLiteral("par")) || kind.contains(QString::fromUtf8("прям"));
    double effectiveness = 0;
    if (evaporator) {
        effectiveness = 1.0 - std::exp(-ntu);
    }
    else {
        if (!pick_num(args, {"Cr"}, ratio) || ratio < 0.0 || ratio > 1.0) {
            return fail("нужно Cr = Cmin/Cmax от 0 до 1");
        }
        if (parallel) {
            effectiveness = (1.0 - std::exp(-ntu * (1.0 + ratio))) / (1.0 + ratio);
        }
        else if (std::abs(ratio - 1.0) < 1.0e-8) {
            effectiveness = ntu / (1.0 + ntu);
        }
        else {
            const double exponent = std::exp(-ntu * (1.0 - ratio));
            effectiveness         = (1.0 - exponent) / (1.0 - ratio * exponent);
        }
    }
    QJsonObject object;
    put_num(object, "epsilon", effectiveness);
    return pack(object);
}

QString calc_tube_u(const QJsonObject& args) {
    double inner_d = 0;
    double outer_d = 0;
    double alpha_i = 0;
    double alpha_o = 0;
    double lambda  = 0;
    double foul    = 0;
    if (!pick_num(args, {"d_i_m"}, inner_d) || !pick_num(args, {"d_o_m"}, outer_d) || !(outer_d > inner_d) ||
        !(inner_d > 0.0) || !pick_num(args, {"alpha_i"}, alpha_i) || !pick_num(args, {"alpha_o"}, alpha_o) ||
        !pick_num(args, {"lambda_W_mK"}, lambda) || !(alpha_i > 0.0) || !(alpha_o > 0.0) || !(lambda > 0.0)) {
        return fail("нужны d_i_m, d_o_m, alpha_i, alpha_o, lambda_W_mK");
    }
    pick_num(args, {"R_foul_m2K_W"}, foul);
    const double resistance =
        outer_d / (inner_d * alpha_i) + outer_d * std::log(outer_d / inner_d) / (2.0 * lambda) + 1.0 / alpha_o + foul;
    QJsonObject object;
    put_num(object, "U_o_W_m2K", 1.0 / resistance);
    object.insert(QStringLiteral("note"), QString::fromUtf8("U отнесён к наружному диаметру"));
    return pack(object);
}
}
