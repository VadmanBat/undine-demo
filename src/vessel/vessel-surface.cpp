// Created by Vadim on 07.10.2026.

#include "vessel/vessel-view.hpp"

#include "undine/equilibrium.hpp"
#include "undine/if97.hpp"
#include "vessel/vessel-field.hpp"

#include <algorithm>
#include <cmath>
#include <QFont>
#include <QFontMetrics>
#include <QHideEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPaintEvent>
#include <QShowEvent>
#include <QTimer>

using namespace vessel;

float VesselView::unit() {
    rng_ ^= rng_ << 13;
    rng_ ^= rng_ >> 17;
    rng_ ^= rng_ << 5;
    return static_cast<float>(rng_ & 0x00FFFFFFu) * (1.0f / 16777216.0f);
}

QRectF VesselView::shell_rect() const {
    return QRectF(rect()).adjusted(12.0, 2.0, -12.0, -24.0);
}

QRectF VesselView::glass_rect() const {
    return shell_rect().adjusted(12.0, 12.0, -12.0, -12.0);
}

void VesselView::boil_field(double nx, double height, double& lift, double& slope) const {
    lift  = 0.0;
    slope = 0.0;
    if (height < 8.0) {
        return;
    }
    const double scale = scene_scale(height);
    const double skin  = 1.0 - fraction_;
    for (const Particle& bubble : bubbles_) {
        if (bubble.life == 0.0f || bubble.fade < 0.05f) {
            continue;
        }
        double presence = 0.0;
        if (bubble.life < 0.0f) {
            presence = std::clamp(-double(bubble.life) / 0.22, 0.0, 1.0);
        }
        else {
            const double gap = double(bubble.y) - skin;
            if (gap >= 0.09) {
                continue;
            }
            presence = 1.0 - std::max(gap, 0.0) / 0.09;
            presence *= presence;
        }
        const double radius = double(bubble.radius) * scale / height;
        const double spread = std::max(0.028, radius * 3.2);
        const double dx     = nx - double(bubble.x);
        const double gauss  = std::exp(-(dx * dx) / (2.0 * spread * spread));
        const double shiver = bubble.life < 0.0f ? std::sin(-double(bubble.life) * 48.0 + double(bubble.phase))
                                                  : std::sin(time_ * 6.5 + double(bubble.phase));
        const double amp    = 0.58 * radius * presence * double(bubble.fade) * (0.78 + 0.22 * shiver);
        lift += -amp * gauss;
        slope += amp * dx / (spread * spread) * gauss;
    }
    lift  = std::clamp(lift, -0.015, 0.006);
    slope = std::clamp(slope, -0.55, 0.55);
}

double VesselView::ripple_lift(double nx) const {
    double lift = 0.0;
    for (const Ripple& ripple : ripples_) {
        if (ripple.age < 0.0f) {
            continue;
        }
        const double dx     = nx - double(ripple.x);
        const double age    = double(ripple.age);
        const double spread = 0.05 + 0.20 * age;
        const double env    = ripple_gain(age) * std::exp(-(dx * dx) / (2.0 * spread * spread));
        const double phase  = std::fabs(dx) * 36.0 - age * 15.0;
        lift += double(ripple.amp) * env * std::sin(phase);
    }
    return std::clamp(lift, -1.2, 1.2);
}

double VesselView::surface_rest(double nx, double height) const {
    const double edge   = nx * 2.0 - 1.0;
    const double scale  = scene_scale(height);
    const double bow    = height > 1.0 ? capillary_ * scale / height : 0.0;
    const double ripple = height > 1.0 ? std::min(wave_, 9.0) * scale / height : 0.0;
    const double swell = 0.52 * std::sin(nx * 9.7 + time_ * 2.05) + 0.31 * std::sin(nx * 17.3 - time_ * 1.21 + 1.4) +
                         0.17 * std::sin(nx * 5.3 + time_ * 0.67 + 2.2);
    return (1.0 - fraction_) + bow * (1.0 - edge * edge) + ripple * swell;
}

double VesselView::surface_at(double nx, double height) const {
    double lift                 = 0.0;
    [[maybe_unused]] double slope = 0.0;
    boil_field(nx, height, lift, slope);
    return surface_rest(nx, height) + 0.032 * ripple_lift(nx) + lift;
}

void VesselView::caustic_shift(double u, double v, double height, double& kx, double& ky) const {
    kx = 0.0;
    ky = 0.0;
    if (height < 8.0) {
        return;
    }
    const double scale = scene_scale(height);
    for (const Particle& bubble : bubbles_) {
        if (bubble.life <= 0.0f || bubble.fade < 0.05f) {
            continue;
        }
        const double dx     = u - double(bubble.x);
        const double dy     = v - double(bubble.y);
        const double radius = double(bubble.radius) * scale / height;
        const double reach  = std::max(0.05, radius * 4.5);
        const double r2     = dx * dx + dy * dy;
        if (r2 > reach * reach * 4.0) {
            continue;
        }
        const double weight = std::exp(-r2 / (2.0 * reach * reach)) * double(bubble.fade);
        kx += dx / reach * weight * 0.040;
        ky += dy / reach * weight * 0.028;
    }
    kx = std::clamp(kx, -0.040, 0.040);
    ky = std::clamp(ky, -0.030, 0.030);
}

double VesselView::interface_weight() const {
    if (regime_ == Regime::Invalid || regime_ == Regime::Fluid) {
        return 0.0;
    }
    const double band = smooth_on(fraction_, 0.0, 0.055) * smooth_on(1.0 - fraction_, 0.0, 0.055);
    const double gap  = smooth_on(contrast_, 0.025, 0.09);
    return band * gap;
}

QPainterPath VesselView::liquid_column(const QRectF& glass) const {
    QPainterPath liquid;
    constexpr int steps = 32;
    liquid.moveTo(glass.bottomLeft());
    for (int step = 0; step <= steps; ++step) {
        const double nx = double(step) / double(steps);
        const double y  = glass.top() + surface_at(nx, glass.height()) * glass.height();
        liquid.lineTo(glass.left() + nx * glass.width(), y);
    }
    liquid.lineTo(glass.bottomRight());
    liquid.closeSubpath();
    return liquid;
}
