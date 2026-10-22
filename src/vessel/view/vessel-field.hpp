#pragma once
// Created by Vadim on 07.10.2026.

#include "undine/constants.hpp"
#include "undine/phase.hpp"

#include <algorithm>
#include <cmath>
#include <QColor>
#include <QString>

namespace vessel {
inline double clamp01(double value) {
    return std::clamp(value, 0.0, 1.0);
}

inline QColor mix_color(QColor from, QColor to, double t) {
    t = clamp01(t);
    return QColor(int(from.red() + (to.red() - from.red()) * t), int(from.green() + (to.green() - from.green()) * t),
                  int(from.blue() + (to.blue() - from.blue()) * t));
}

inline QColor with_alpha(QColor color, int alpha) {
    color.setAlpha(std::clamp(alpha, 0, 255));
    return color;
}

// Halfway between the original fixed pixels and the tall-glass boost.
// A full h/280 scale made every mark too large on the input panel.
inline double scene_scale(double height) {
    const double grown = std::clamp(height / 280.0, 0.85, 2.4);
    return std::clamp(0.5 * (1.0 + grown), 0.92, 1.55);
}

// Sum of directional waves with incommensurate frequencies. One sine across x
// reads as a plotted function; these slopes do not share a period.
struct FrontWave {
    double fx;
    double fy;
    double amp;
    double speed;
    double phase;
};

inline constexpr FrontWave FRONT_WAVES[] = {
    {2.17, 1.41, 1.00, 0.57, 0.40},
    {0.79, 2.63, 0.68, 0.91, 1.70},
    {3.41, 0.53, 0.41, 1.23, 2.55},
    {1.57, 3.07, 0.27, 0.38, 0.85},
};

inline void front_slope(double u, double v, double time, double& hx, double& hy) {
    hx = 0.0;
    hy = 0.0;
    for (const FrontWave& wave : FRONT_WAVES) {
        const double arg = u * wave.fx + v * wave.fy + time * wave.speed + wave.phase;
        const double c   = std::cos(arg);
        hx += wave.amp * wave.fx * c;
        hy += wave.amp * wave.fy * c;
    }
}

inline double heat_of(double temperature) {
    return clamp01((temperature - undine::TEMPERATURE_MIN) / (undine::CRITICAL_TEMPERATURE - undine::TEMPERATURE_MIN));
}

inline double wall_of(double temperature) {
    return clamp01((temperature - 423.15) / 350.0);
}

// Pace of the picture. Without a density gap the thermal term alone is used, so
// superheated steam does not slow down when vapor viscosity rises.
// With a gap, terminal rise grows as Δρ/μ. Reference is saturated water near 100 °C.
inline double motion_of(double temperature, double delta_density, double viscosity) {
    const double span    = std::clamp((temperature - undine::TEMPERATURE_MIN) / 520.0, 0.0, 1.0);
    const double thermal = 0.36 + 1.25 * std::pow(span, 0.80);
    if (!(delta_density > 1.0) || !(viscosity > 1.0e-6)) {
        return thermal;
    }
    const double ratio   = (delta_density / viscosity) / (960.0 / 2.8e-4);
    const double buoyant = std::clamp(std::pow(std::clamp(ratio, 0.05, 12.0), 0.35), 0.50, 2.4);
    return std::clamp(thermal * buoyant, 0.30, 2.8);
}

// Capillary length already carries σ and Δρ. Vessel pressure then shrinks the
// drawn diameter; it is not the Laplace jump 2σ/r.
inline double bubble_radius_scale(double pressure, double capillary, double contrast) {
    if (!(pressure > 0.0) || !(contrast > 0.05) || !(capillary > 0.35)) {
        return 0.0;
    }
    const double from_pressure = std::clamp(std::pow(1.0e5 / pressure, 0.32), 0.50, 1.35);
    const double from_length   = std::clamp(capillary / 8.0, 0.22, 1.25);
    const double fade          = std::clamp((contrast - 0.05) / 0.40, 0.0, 1.0);
    return from_length * from_pressure * fade;
}

inline double bubble_spawn_rate(double pressure, double contrast) {
    if (!(pressure > 0.0) || !(contrast > 0.05)) {
        return 0.0;
    }
    const double from_pressure = std::clamp(std::sqrt(pressure / 1.0e5), 0.75, 4.0);
    return from_pressure * (0.30 + 0.70 * std::clamp(contrast, 0.0, 1.0));
}

inline double haze_of(double density) {
    if (!(density > 0.0)) {
        return 0.0;
    }
    const double scaled = std::log(std::max(density, 0.05) / 0.15) / std::log(undine::CRITICAL_DENSITY / 0.15);
    return clamp01(std::pow(std::clamp(scaled, 0.0, 1.0), 0.88));
}

inline double contrast_of(double liquid_density, double vapor_density) {
    if (!(liquid_density > vapor_density) || !(liquid_density > 0.0)) {
        return 0.0;
    }
    return clamp01((liquid_density - vapor_density) / liquid_density);
}

// Capillary length λ = sqrt(σ / (g Δρ)). It sets the meniscus bow and the bubble scale.
// λ → 0 as the critical point is approached, so the interface flattens and bubbles vanish.
inline double capillary_px(double tension, double liquid_density, double vapor_density) {
    const double delta = liquid_density - vapor_density;
    if (!(tension > 0.0) || !(delta > 1.0)) {
        return 0.0;
    }
    const double lambda = std::sqrt(tension / (9.80665 * delta));
    return std::min(14.0, lambda / 0.0027 * 8.0);
}

inline double likeness_of(double density) {
    const double reduced = density / undine::CRITICAL_DENSITY;
    const double t       = clamp01((reduced - 0.35) / 0.85);
    return t * t * (3.0 - 2.0 * t);
}

inline double opalescence_of(double pressure, double temperature, double density) {
    if (!(pressure > 0.0) || !(temperature > 0.0) || !(density > 0.0)) {
        return 0.0;
    }
    const double tau     = (temperature - undine::CRITICAL_TEMPERATURE) / undine::CRITICAL_TEMPERATURE;
    const double pi      = (pressure - undine::CRITICAL_PRESSURE) / undine::CRITICAL_PRESSURE;
    const double delta   = (density - undine::CRITICAL_DENSITY) / undine::CRITICAL_DENSITY;
    const double thermal = std::exp(-(tau * tau) / 0.00045 - (pi * pi) / 0.0128);
    const double optical = std::exp(-(delta * delta) / 0.0968);
    return clamp01(thermal * (0.4 + 0.6 * optical));
}

// Phases separated by gravity. The column is the liquid volume fraction, not the vapor mass fraction:
// φ = ((1 − x) / ρ_l) / ((1 − x) / ρ_l + x / ρ_v).
inline double liquid_volume_fraction(double quality, double liquid_density, double vapor_density) {
    const double vapor_mass = clamp01(quality);
    if (!(liquid_density > 0.0) || !(vapor_density > 0.0)) {
        return vapor_mass <= 0.0 ? 1.0 : 0.0;
    }
    const double liquid = (1.0 - vapor_mass) / liquid_density;
    const double vapor  = vapor_mass / vapor_density;
    const double sum    = liquid + vapor;
    return sum > 0.0 ? liquid / sum : 0.0;
}

inline QString ratio_text(double ratio) {
    if (!(ratio > 0.0) || !std::isfinite(ratio)) {
        return QStringLiteral("—");
    }
    if (ratio >= 100.0) {
        return QString::number(ratio, 'f', 0);
    }
    if (ratio >= 10.0) {
        return QString::number(ratio, 'f', 1);
    }
    return QString::number(ratio, 'f', 2);
}

inline QString percent_text(double percent) {
    if (!(percent > 0.0)) {
        return QStringLiteral("0");
    }
    if (percent < 0.01) {
        return QStringLiteral("<0.01%");
    }
    if (percent < 1.0) {
        return QString::number(percent, 'f', 2) + QStringLiteral("%");
    }
    if (percent < 10.0) {
        return QString::number(percent, 'f', 1) + QStringLiteral("%");
    }
    return QString::number(percent, 'f', 0) + QStringLiteral("%");
}

inline QColor accent_of(undine::Phase phase) {
    switch (phase) {
        case undine::Phase::Liquid:
            return QColor(QStringLiteral("#3d9eea"));
        case undine::Phase::Vapor:
            return QColor(QStringLiteral("#e3943f"));
        case undine::Phase::Supercritical:
            return QColor(QStringLiteral("#d6c07a"));
        case undine::Phase::TwoPhase:
            return QColor(QStringLiteral("#5ec2b7"));
        case undine::Phase::OutOfRange:
            return QColor(QStringLiteral("#e06c75"));
    }
    return QColor(QStringLiteral("#e06c75"));
}

inline QColor liquid_top(double heat, double contrast) {
    const QColor cold(48, 152, 214);
    const QColor hot(142, 204, 196);
    const QColor pale(214, 224, 222);
    return mix_color(pale, mix_color(cold, hot, heat), contrast);
}

inline QColor liquid_bottom(double heat, double contrast) {
    const QColor cold(8, 54, 118);
    const QColor hot(18, 92, 108);
    const QColor pale(148, 168, 166);
    return mix_color(pale, mix_color(cold, hot, heat), contrast);
}

inline void ease_to(double& value, double target, double dt) {
    value += (target - value) * (1.0 - std::exp(-dt / 0.42));
}

inline void track(double& value, double target, double dt, double tau) {
    value += (target - value) * (1.0 - std::exp(-dt / tau));
    if (std::fabs(value - target) < 0.004) {
        value = target;
    }
}

inline void veil(float& fade, float target, double dt) {
    fade += (target - fade) * float(1.0 - std::exp(-dt / 0.18));
    if (std::fabs(fade - target) < 0.01f) {
        fade = target;
    }
}

inline double smooth_on(double value, double edge0, double edge1) {
    const double t = std::clamp((value - edge0) / (edge1 - edge0), 0.0, 1.0);
    return t * t * (3.0 - 2.0 * t);
}

inline constexpr double SURGE_SECONDS    = 0.80;
inline constexpr double GRAVITY          = 9.80665;
inline constexpr double METRE_PER_PIXEL  = 0.0027 / 8.0;
inline constexpr double PRECURSOR_METRES = 2.0e-6;
inline constexpr double RIPPLE_SECONDS   = 5.0;

// Authoring pixels carry the capillary map. Scene scale only enlarges the drawing,
// so the vessel height in metres is the unscaled length of the current glass.
inline double glass_metres(double height) {
    const double scale = std::max(scene_scale(height), 0.1);
    return height * METRE_PER_PIXEL / scale;
}

// Tomiyama, Kataoka, Zun, Sakaguchi, JSME Int. J. B 41 (1998): clean bubble.
// Millimetre bubbles sit on the shape branch; the viscous branch slows smaller ones.
inline double terminal_rise(double diameter, double rho_l, double rho_g, double mu, double sigma) {
    const double delta = rho_l - rho_g;
    if (!(diameter > 1.0e-5) || !(delta > 1.0) || !(rho_l > 1.0) || !(mu > 1.0e-7)) {
        return 0.0;
    }
    if (!(sigma > 1.0e-6)) {
        return std::sqrt(GRAVITY * delta * diameter / (2.0 * rho_l));
    }
    const double eotvos     = GRAVITY * delta * diameter * diameter / sigma;
    const double shape_drag = (8.0 / 3.0) * eotvos / (eotvos + 4.0);
    double speed = std::sqrt((4.0 / 3.0) * GRAVITY * diameter * delta / (rho_l * std::max(shape_drag, 1.0e-4)));
    for (int step = 0; step < 12; ++step) {
        const double reynolds = std::max(rho_l * speed * diameter / mu, 1.0e-6);
        const double viscous  = std::min((16.0 / reynolds) * (1.0 + 0.15 * std::pow(reynolds, 0.687)), 48.0 / reynolds);
        const double drag     = std::max(viscous, shape_drag);
        const double next     = std::sqrt((4.0 / 3.0) * GRAVITY * diameter * delta / (rho_l * drag));
        speed                 = 0.5 * speed + 0.5 * next;
    }
    return speed;
}

// Hemisphere on a vertical wetted wall: weight against shear in a precursor film.
inline double terminal_slide(double radius, double density, double viscosity, double film) {
    if (!(radius > 1.0e-6) || !(density > 1.0) || !(viscosity > 1.0e-7) || !(film > 0.0)) {
        return 0.0;
    }
    return (2.0 / 3.0) * density * GRAVITY * radius * film / viscosity;
}

// Vertical wall, contact angle 0. The climb is λ√2 at the glass and the mean is removed,
// so the filled fraction stays the liquid volume. λ is already capped in authoring pixels.
inline double meniscus_up(double nx, double length, double lambda) {
    if (!(lambda > 1.0e-5) || !(length > 1.0e-4)) {
        return 0.0;
    }
    const double h0   = lambda * std::sqrt(2.0);
    const double x    = std::clamp(nx, 0.0, 1.0) * length;
    const double rise = h0 * (std::exp(-x / lambda) + std::exp(-(length - x) / lambda));
    const double mean = 2.0 * h0 * lambda / length * (1.0 - std::exp(-length / lambda));
    return rise - mean;
}
}
