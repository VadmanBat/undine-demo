// Created by Vadim on 07.10.2026.

#include "undine/equilibrium.hpp"
#include "undine/if97.hpp"
#include "vessel/view/vessel-field.hpp"
#include "vessel/view/vessel-view.hpp"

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
    return QRectF(rect()).adjusted(12.0, 2.0, -12.0, -8.0);
}

QRectF VesselView::glass_rect() const {
    return shell_rect().adjusted(12.0, 12.0, -12.0, -12.0);
}

double VesselView::surface_rest(double nx, double height) const {
    if (!(height > 1.0)) {
        return 1.0 - fraction_;
    }
    const double scale  = std::max(scene_scale(height), 0.1);
    const double length = glass_rect().width() * METRE_PER_PIXEL / scale;
    const double lambda = std::max(capillary_, 0.0) * METRE_PER_PIXEL;
    return (1.0 - fraction_) - meniscus_up(nx, length, lambda) / glass_metres(height);
}

double VesselView::bubble_crown(double nx, double height) const {
    if (!(height > 1.0)) {
        return 0.0;
    }
    const QRectF glass = glass_rect();
    if (glass.width() < 8.0) {
        return 0.0;
    }
    const double scale  = std::max(scene_scale(height), 0.1);
    const double width  = glass.width() * METRE_PER_PIXEL / scale;
    const double column = height * METRE_PER_PIXEL / scale;
    const double x      = std::clamp(nx, 0.0, 1.0) * width;
    double crown        = 0.0;
    for (const Particle& bubble : bubbles_) {
        if (bubble.life <= 0.0f) {
            continue;
        }
        const double radius = double(bubble.radius) * METRE_PER_PIXEL;
        const double gap    = (double(bubble.y) - surface_rest(bubble.x, height)) * column;
        const Hump hump     = bubble_hump(radius, gap);
        if (!(hump.peak > 0.0)) {
            continue;
        }
        const double dx = x - double(bubble.x) * width;
        if (std::fabs(dx) > 4.0 * hump.foot) {
            continue;
        }
        crown += hump.peak * std::exp(-0.5 * dx * dx / (hump.foot * hump.foot));
    }
    return crown;
}

double VesselView::surface_at(double nx, double height) const {
    const double rest = surface_rest(nx, height);
    if (!(height > 1.0)) {
        return rest;
    }
    return rest - (waves_.elevation(nx) + bubble_crown(nx, height)) / glass_metres(height);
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
