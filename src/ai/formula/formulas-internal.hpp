// Created by Vadim on 19.10.2026.
#pragma once

#include "undine/if97.hpp"

#include <cmath>
#include <QJsonDocument>
#include <QJsonObject>
#include <QString>

namespace explain::formula {
constexpr double PI      = 3.141592653589793;
constexpr double GRAVITY = 9.80665;

struct Flow {
    undine::State state{};
    double diameter  = 0;
    double mass_flux = 0;
    double velocity  = 0;
    double reynolds  = 0;
};

struct Spec {
    const char* id;
    const char* topic;
    const char* title;
    const char* args;
    const char* source;
    QString (*run)(const QJsonObject&);
};

inline bool pick_num(const QJsonObject& args, std::initializer_list<const char*> keys, double& number) {
    for (const char* key : keys) {
        const QLatin1String name(key);
        if (!args.contains(name)) {
            continue;
        }
        const QJsonValue value = args.value(name);
        if (value.isDouble()) {
            number = value.toDouble();
            return std::isfinite(number);
        }
        if (!value.isString()) {
            return false;
        }
        QString text = value.toString().trimmed();
        text.replace(QLatin1Char(','), QLatin1Char('.'));
        bool ok = false;
        number  = text.toDouble(&ok);
        return ok && std::isfinite(number);
    }
    return false;
}

[[nodiscard]] inline QString fail(const char* text) {
    QJsonObject object;
    object.insert(QStringLiteral("error"), QString::fromUtf8(text));
    return QString::fromUtf8(QJsonDocument(object).toJson(QJsonDocument::Compact));
}

inline void put_num(QJsonObject& object, const char* key, double value) {
    if (!std::isfinite(value)) {
        return;
    }
    QString text = QString::number(value, 'g', 8);
    if (text.contains(QLatin1Char('e')) || text.contains(QLatin1Char('E'))) {
        text = QString::number(value, 'f', 5);
        while (text.endsWith(QLatin1Char('0'))) {
            text.chop(1);
        }
        if (text.endsWith(QLatin1Char('.'))) {
            text.chop(1);
        }
    }
    object.insert(QLatin1String(key), text);
}

[[nodiscard]] inline QString pack(const QJsonObject& object) {
    return QString::fromUtf8(QJsonDocument(object).toJson(QJsonDocument::Compact));
}

[[nodiscard]] inline QString pressure_error(double p_mpa) {
    if (p_mpa >= 1.0e4 && p_mpa < 1.0e9) {
        return fail("давление нужно в МПа, не в паскалях");
    }
    if (!(p_mpa > 6.0e-4) || p_mpa > 100.0) {
        return fail("давление вне области IF97, МПа");
    }
    return {};
}

[[nodiscard]] QString load_sat(double p_mpa, undine::Saturation& sat);
[[nodiscard]] QString load_flow(const QJsonObject& args, Flow& flow);
[[nodiscard]] double filonenko_lambda(double reynolds);
[[nodiscard]] double blasius_lambda(double reynolds);
[[nodiscard]] double haaland_lambda(double reynolds, double relative_roughness);
[[nodiscard]] double beta_at(double pressure_pa, double temperature_k);

[[nodiscard]] QString calc_reynolds(const QJsonObject& args);
[[nodiscard]] QString calc_darcy(const QJsonObject& args);
[[nodiscard]] QString calc_blasius(const QJsonObject& args);
[[nodiscard]] QString calc_filonenko(const QJsonObject& args);
[[nodiscard]] QString calc_haaland(const QJsonObject& args);
[[nodiscard]] QString calc_loss(const QJsonObject& args);
[[nodiscard]] QString calc_expansion(const QJsonObject& args);
[[nodiscard]] QString calc_head(const QJsonObject& args);
[[nodiscard]] QString calc_accel(const QJsonObject& args);
[[nodiscard]] QString calc_joukowsky(const QJsonObject& args);
[[nodiscard]] QString calc_mass_flux(const QJsonObject& args);
[[nodiscard]] QString calc_bundle(const QJsonObject& args);
[[nodiscard]] QString calc_dittus(const QJsonObject& args);
[[nodiscard]] QString calc_mikheev(const QJsonObject& args);
[[nodiscard]] QString calc_gnielinski(const QJsonObject& args);
[[nodiscard]] QString calc_petukhov(const QJsonObject& args);
[[nodiscard]] QString calc_laminar(const QJsonObject& args);
[[nodiscard]] QString calc_churchill_plate(const QJsonObject& args);
[[nodiscard]] QString calc_churchill_cyl(const QJsonObject& args);
[[nodiscard]] QString calc_newton(const QJsonObject& args);
[[nodiscard]] QString calc_rohsenow(const QJsonObject& args);
[[nodiscard]] QString calc_jens(const QJsonObject& args);
[[nodiscard]] QString calc_kutateladze(const QJsonObject& args);
[[nodiscard]] QString calc_zuber(const QJsonObject& args);
[[nodiscard]] QString calc_biasi(const QJsonObject& args);
[[nodiscard]] QString calc_saha(const QJsonObject& args);
[[nodiscard]] QString calc_dnbr(const QJsonObject& args);
[[nodiscard]] QString calc_hom_drop(const QJsonObject& args);
[[nodiscard]] QString calc_lockhart(const QJsonObject& args);
[[nodiscard]] QString calc_friedel(const QJsonObject& args);
[[nodiscard]] QString calc_void_hom(const QJsonObject& args);
[[nodiscard]] QString calc_void_armand(const QJsonObject& args);
[[nodiscard]] QString calc_void_drift(const QJsonObject& args);
[[nodiscard]] QString calc_lmtd(const QJsonObject& args);
[[nodiscard]] QString calc_ntu(const QJsonObject& args);
[[nodiscard]] QString calc_tube_u(const QJsonObject& args);
[[nodiscard]] QString calc_nusselt_vert(const QJsonObject& args);
[[nodiscard]] QString calc_nusselt_horiz(const QJsonObject& args);
[[nodiscard]] QString calc_shah(const QJsonObject& args);
[[nodiscard]] QString calc_rankine(const QJsonObject& args);
[[nodiscard]] QString calc_pump(const QJsonObject& args);
[[nodiscard]] QString calc_npsh(const QJsonObject& args);
[[nodiscard]] QString calc_sg(const QJsonObject& args);
[[nodiscard]] QString calc_primary(const QJsonObject& args);
[[nodiscard]] QString calc_heat_rate(const QJsonObject& args);
[[nodiscard]] QString calc_fuel_pellet(const QJsonObject& args);
[[nodiscard]] QString calc_fuel_gap(const QJsonObject& args);
[[nodiscard]] QString calc_fuel_clad(const QJsonObject& args);
[[nodiscard]] QString calc_linear(const QJsonObject& args);
[[nodiscard]] QString calc_decay(const QJsonObject& args);
[[nodiscard]] QString calc_hem(const QJsonObject& args);
[[nodiscard]] QString calc_natural(const QJsonObject& args);

struct Mix {
    undine::Saturation sat{};
    double quality   = 0;
    double pressure  = 0;
    double diameter  = 0;
    double mass_flux = 0;
};

[[nodiscard]] QString load_quality(const QJsonObject& args, double& quality, double low, double high);
[[nodiscard]] QString load_mix(const QJsonObject& args, Mix& mix, bool need_diameter, bool need_flux);
void put_length_drop(QJsonObject& object, const QJsonObject& args, double per_meter);
[[nodiscard]] double phase_lambda(double reynolds);
[[nodiscard]] QString pool_crisis(double pressure, double factor);
[[nodiscard]] QString film_side(double pressure, double delta, undine::State& film, undine::Saturation& sat,
                                bool& used_sat);
void put_flow(QJsonObject& object, const Flow& flow);
[[nodiscard]] QString run(const QJsonObject& arguments);
}
