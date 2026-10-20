#pragma once
// Created by Vadim on 20.10.2026.

#include <algorithm>
#include <array>
#include <cmath>

namespace vessel {
inline constexpr int WAVE_MODES     = 32;
inline constexpr double WAVE_PI     = 3.14159265358979323846;
inline constexpr double WAVE_GRAVITY = 9.80665;
// Modes faster than this are critically damped, so a 60 Hz picture does not alias them into a shiver.
inline constexpr double WAVE_OMEGA_CUT = 2.0 * WAVE_PI * 12.0;

// Closed rectangular basin. Depths are the liquid and vapor columns.
struct WaveFluid {
    double liquid            = 0;
    double vapor             = 0;
    double liquid_viscosity  = 0;
    double vapor_viscosity   = 0;
    double tension           = 0;
    double depth             = 0;
    double vapor_depth       = 0;
    double width             = 0;
    double glass             = 0;
};

// Two finite layers, gravity and surface tension (Lamb). Upper fluid is the vapor column.
// ω² = (Δρ g k + σ k³) / (ρ_ж coth(k h_ж) + ρ_п coth(k h_п)).
[[nodiscard]] inline double wave_omega2(double k, const WaveFluid& fluid) noexcept {
    const double delta   = fluid.liquid - fluid.vapor;
    const double tension = fluid.tension > 0.0 ? fluid.tension : 0.0;
    if (!(k > 0.0) || !(fluid.liquid > 1.0) || (!(delta > 0.0) && !(tension > 0.0))) {
        return 0.0;
    }
    auto coth_positive = [](double x) noexcept {
        if (!(x > 0.0)) {
            return 1.0e12;
        }
        if (x > 18.0) {
            return 1.0;
        }
        const double tanh_x = std::tanh(x);
        return tanh_x > 0.0 ? 1.0 / tanh_x : 1.0e12;
    };
    const double inertia = fluid.liquid * coth_positive(k * fluid.depth) +
                           std::max(fluid.vapor, 0.0) * coth_positive(k * fluid.vapor_depth);
    if (!(inertia > 1.0)) {
        return 0.0;
    }
    const double stiff  = std::max(delta, 0.0) * WAVE_GRAVITY * k + tension * k * k * k;
    const double omega2 = stiff / inertia;
    return std::isfinite(omega2) && omega2 > 0.0 ? omega2 : 0.0;
}

// Amplitude decay γ in η ~ e^{-γ t}.
// Bulk: Lamb, both fluids, γ = 2 k² (μ_ж + μ_п) / (ρ_ж + ρ_п).
// Walls and floor: boundary layer of a square basin of side `width` (Case and Parkinson).
// γ_wall = sqrt(ω ν_ж / 2) / L · [2 + k (L − 2 h_ж) / sinh(2 k h_ж)].
[[nodiscard]] inline double wave_decay(double k, double omega, const WaveFluid& fluid) noexcept {
    const double rho = fluid.liquid + std::max(fluid.vapor, 0.0);
    if (!(k > 0.0) || !(rho > 1.0) || !(omega > 0.0)) {
        return 0.0;
    }
    const double mu   = std::max(fluid.liquid_viscosity, 0.0) + std::max(fluid.vapor_viscosity, 0.0);
    const double bulk = 2.0 * k * k * mu / rho;
    const double nu   = std::max(fluid.liquid_viscosity, 0.0) / fluid.liquid;
    if (!(nu > 0.0) || !(fluid.width > 1.0e-4) || !(fluid.depth > 0.0)) {
        return bulk;
    }
    const double layer = std::sqrt(omega * nu / 2.0);
    double brace       = 2.0;
    const double arg   = 2.0 * k * fluid.depth;
    if (arg < 40.0) {
        const double hyperbolic = std::sinh(arg);
        if (hyperbolic > 1.0e-4) {
            brace += k * (fluid.width - 2.0 * fluid.depth) / hyperbolic;
        }
    }
    if (!(brace > 0.0)) {
        brace = 0.0;
    }
    const double wall = layer * brace / fluid.width;
    return std::isfinite(wall) ? bulk + wall : bulk;
}

// Quasi-static hump of a bubble under the surface. Volume equals the bubble volume.
// peak is the centerline height, foot is the Gaussian width. Both are zero outside 4.5 radii.
struct Hump {
    double peak = 0;
    double foot = 0;
};

[[nodiscard]] inline Hump bubble_hump(double radius, double gap) noexcept {
    Hump hump;
    if (!(radius > 1.0e-5) || !(gap > 0.0) || gap > 4.5 * radius) {
        return hump;
    }
    const double reach = 2.2 * radius;
    hump.foot          = radius * std::sqrt(1.0 + (gap / radius) * (gap / radius));
    const double atten = std::exp(-(gap * gap) / (reach * reach));
    hump.peak          = (2.0 / 3.0) * radius * radius * radius / (hump.foot * hump.foot) * atten;
    return hump;
}

// Cosine modes on [0, L], ∂η/∂x = 0 on the glass walls. Mode 0 is omitted, so the mean level stays put.
class WaveSurface {
    double width_ = 0;
    std::array<double, WAVE_MODES> height_{};
    std::array<double, WAVE_MODES> velocity_{};
    std::array<double, WAVE_MODES> drive_{};

    void add_shape(std::array<double, WAVE_MODES>& mode, double x, double peak, double footprint) const noexcept;
    void limit(const WaveFluid& fluid) noexcept;

public:
    void clear() noexcept;
    void prepare(double width) noexcept;

    [[nodiscard]] double elevation(double nx) const noexcept;

    void drive(double x, double peak, double footprint) noexcept;
    // Breadth average of an axisymmetric hump. The y-uniform profile is the centerline times s sqrt(2 pi) / breadth.
    void drive_patch(double x, double peak, double footprint, double breadth) noexcept;
    void kick(double x, double speed, double footprint) noexcept;
    // Vertical momentum (kg m/s, positive up) of a compact patch. Breadth is the unseen side of a square section.
    // M = rho L B coth(k h) / (2 k). Mode speed is I exp(-1/2 k^2 s^2) cos(kx) / M.
    void impulse(double x, double momentum, double footprint, double density, double breadth, double depth) noexcept;
    void step(double dt, const WaveFluid& fluid) noexcept;
};
}
