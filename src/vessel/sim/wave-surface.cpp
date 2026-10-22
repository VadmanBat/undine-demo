// Created by Vadim on 20.10.2026.

#include "vessel/sim/wave-surface.hpp"

#include <algorithm>
#include <cmath>

namespace vessel {
namespace {
void oscillate(double& height, double& speed, double omega2, double gamma, double drive, double dt) noexcept {
    const double omega = std::sqrt(omega2);
    const double g     = std::max(gamma, 0.0);
    const double u0    = height - drive;
    const double disc  = g * g - omega2;
    if (disc > 1.0e-12) {
        const double omega_h = std::sqrt(disc);
        const double split   = std::max(g - omega_h, 0.0);
        const double slow    = std::exp(-split * dt);
        const double fast    = std::exp(-(g + omega_h) * dt);
        const double b       = (speed + g * u0) / omega_h;
        const double u       = 0.5 * ((u0 + b) * slow + (u0 - b) * fast);
        const double tail    = 0.5 * omega_h * ((b + u0) * slow + (b - u0) * fast);
        height               = u + drive;
        speed                = -g * u + tail;
    }
    else if (disc < -1.0e-12) {
        const double omega_h = std::sqrt(-disc);
        const double decay   = std::exp(-g * dt);
        const double b       = (speed + g * u0) / omega_h;
        const double angle   = omega_h * dt;
        const double u       = decay * (u0 * std::cos(angle) + b * std::sin(angle));
        height               = u + drive;
        speed                = -g * u + decay * omega_h * (-u0 * std::sin(angle) + b * std::cos(angle));
    }
    else {
        const double decay = std::exp(-std::max(g, omega) * dt);
        const double rate  = std::max(g, omega);
        const double b     = speed + rate * u0;
        const double u     = decay * (u0 + b * dt);
        height             = u + drive;
        speed              = -rate * u + decay * b;
    }
    if (!std::isfinite(height) || !std::isfinite(speed)) {
        height = 0.0;
        speed  = 0.0;
    }
}
}

void WaveSurface::add_shape(std::array<double, WAVE_MODES>& mode, double x, double peak,
                            double footprint) const noexcept {
    if (!(width_ > 1.0e-4) || !(footprint > 1.0e-6) || !std::isfinite(peak) || peak == 0.0) {
        return;
    }
    const double spread = footprint;
    const double place  = std::clamp(x, 0.0, width_);
    const double pref   = (2.0 / width_) * peak * spread * std::sqrt(2.0 * WAVE_PI);
    for (int n = 1; n < WAVE_MODES; ++n) {
        const double k      = n * WAVE_PI / width_;
        const double weight = std::exp(-0.5 * k * k * spread * spread);
        mode[static_cast<std::size_t>(n)] += pref * weight * std::cos(k * place);
    }
}

void WaveSurface::limit(const WaveFluid& fluid) noexcept {
    const double room = std::min(fluid.depth, fluid.vapor_depth);
    const double cap  = std::min(0.085 * std::max(fluid.glass, 0.0), 0.50 * room);
    if (!(cap > 1.0e-5)) {
        clear();
        return;
    }
    double peak = 0.0;
    for (int sample = 0; sample <= 48; ++sample) {
        peak = std::max(peak, std::fabs(elevation(sample / 48.0)));
    }
    if (!(peak > cap)) {
        return;
    }
    const double scale = cap / peak;
    for (int n = 1; n < WAVE_MODES; ++n) {
        height_[static_cast<std::size_t>(n)] *= scale;
        velocity_[static_cast<std::size_t>(n)] *= scale;
    }
}

void WaveSurface::clear() noexcept {
    height_.fill(0.0);
    velocity_.fill(0.0);
    drive_.fill(0.0);
}

void WaveSurface::prepare(double width) noexcept {
    if (!(width > 1.0e-4) || !std::isfinite(width)) {
        return;
    }
    if (width_ > 0.0 && std::fabs(width - width_) > 0.02 * width) {
        clear();
    }
    width_ = width;
}

double WaveSurface::elevation(double nx) const noexcept {
    if (!(width_ > 1.0e-4)) {
        return 0.0;
    }
    const double x = std::clamp(nx, 0.0, 1.0) * width_;
    double height  = 0.0;
    for (int n = 1; n < WAVE_MODES; ++n) {
        height += height_[static_cast<std::size_t>(n)] * std::cos(n * WAVE_PI * x / width_);
    }
    return height;
}

void WaveSurface::drive(double x, double peak, double footprint) noexcept {
    add_shape(drive_, x, peak, footprint);
}

void WaveSurface::drive_patch(double x, double peak, double footprint, double breadth) noexcept {
    if (!(footprint > 1.0e-6) || !(breadth > 1.0e-4) || !std::isfinite(peak) || peak == 0.0) {
        return;
    }
    const double share = std::min(1.0, footprint * std::sqrt(2.0 * WAVE_PI) / breadth);
    add_shape(drive_, x, peak * share, footprint);
}

void WaveSurface::kick(double x, double speed, double footprint) noexcept {
    add_shape(velocity_, x, speed, footprint);
}

void WaveSurface::impulse(double x, double momentum, double footprint, double density, double breadth,
                          double depth) noexcept {
    if (!(width_ > 1.0e-4) || !(footprint > 1.0e-6) || !(density > 1.0) || !(breadth > 1.0e-4) || !(depth > 1.0e-4) ||
        !std::isfinite(momentum) || momentum == 0.0) {
        return;
    }
    const double place = std::clamp(x, 0.0, width_);
    const double area  = density * width_ * breadth;
    for (int n = 1; n < WAVE_MODES; ++n) {
        const std::size_t index = static_cast<std::size_t>(n);
        const double k          = n * WAVE_PI / width_;
        const double kh         = k * depth;
        double coth             = 1.0e12;
        if (kh > 18.0) {
            coth = 1.0;
        }
        else if (kh > 0.0) {
            const double tanh_kh = std::tanh(kh);
            if (tanh_kh > 0.0) {
                coth = 1.0 / tanh_kh;
            }
        }
        const double mass   = area * coth / (2.0 * k);
        const double weight = std::exp(-0.5 * k * k * footprint * footprint);
        velocity_[index] += momentum * weight * std::cos(k * place) / mass;
    }
}

void WaveSurface::step(double dt, const WaveFluid& fluid) noexcept {
    if (!(dt > 0.0) || !(fluid.width > 1.0e-3) || !std::isfinite(dt)) {
        return;
    }
    width_ = fluid.width;
    if (!(fluid.liquid > 1.0) || !(fluid.depth > 2.0e-4) || !(fluid.vapor_depth > 2.0e-4)) {
        clear();
        return;
    }
    for (int n = 1; n < WAVE_MODES; ++n) {
        const std::size_t index = static_cast<std::size_t>(n);
        const double k          = n * WAVE_PI / fluid.width;
        const double omega2     = wave_omega2(k, fluid);
        if (!(omega2 > 1.0e-6)) {
            height_[index]   = 0.0;
            velocity_[index] = 0.0;
            continue;
        }
        const double omega = std::sqrt(omega2);
        double gamma       = wave_decay(k, omega, fluid);
        if (omega > WAVE_OMEGA_CUT) {
            gamma = std::max(gamma, omega);
        }
        oscillate(height_[index], velocity_[index], omega2, gamma, drive_[index], dt);
    }
    drive_.fill(0.0);
    limit(fluid);
}
}
