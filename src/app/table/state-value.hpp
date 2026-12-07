// Created by Vadim on 07.12.2026.
#pragma once

#include "undine/if97.hpp"

#include <cmath>
#include <limits>

namespace window {
inline double missing_number() noexcept {
    return std::numeric_limits<double>::quiet_NaN();
}

// +∞ is the published divergence: a mixture, or a lost (∂p/∂ρ)_T.
// A finite heat capacity is shown only when it is positive.
inline bool defined_heat(const undine::State& state) noexcept {
    const double heat = state.cp();
    return std::isinf(heat) || (std::isfinite(heat) && heat > 0.0);
}

inline double latent_heat(const undine::State& state) noexcept {
    if (state.phase() == undine::Phase::OutOfRange || !std::isfinite(state.pressure())) {
        return missing_number();
    }
    const undine::Saturation curve = undine::if97::saturationAtPressure(state.pressure());
    if (curve.liquid().phase() == undine::Phase::OutOfRange || curve.vapor().phase() == undine::Phase::OutOfRange) {
        return missing_number();
    }
    return curve.latentHeat();
}

inline double mixture_transport(const undine::State& state, bool viscosity) noexcept {
    const undine::Saturation curve = undine::if97::saturationAtPressure(state.pressure());
    if (curve.liquid().phase() == undine::Phase::OutOfRange || curve.vapor().phase() == undine::Phase::OutOfRange) {
        return missing_number();
    }
    return viscosity ? curve.viscosityAtEnthalpy(state.enthalpy())
                     : curve.thermalConductivityAtEnthalpy(state.enthalpy());
}

// Same temperature window as the saturation margin. Off the curve the branch slopes are not the state's.
inline bool on_saturation_branch(const undine::State& state) noexcept {
    if (state.phase() != undine::Phase::Liquid && state.phase() != undine::Phase::Vapor) {
        return false;
    }
    const double saturation = undine::if97::saturationTemperature(state.pressure());
    return std::isfinite(saturation) && std::abs(state.temperature() - saturation) <= 0.05;
}
}

