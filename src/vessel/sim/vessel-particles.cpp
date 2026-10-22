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

float VesselView::rise_speed(float radius, double height) const {
    const double metres = glass_metres(height);
    if (!(metres > 1.0e-6)) {
        return 0.0f;
    }
    const double diameter = 2.0 * double(radius) * METRE_PER_PIXEL;
    return float(terminal_rise(diameter, liquid_density_, vapor_density_, viscosity_, tension_) / metres);
}

float VesselView::sized_drop(float roll) const {
    // λ_px ≈ 7.4 near 100 °C. Hotter saturation shortens λ, so the drop shrinks.
    const float scale = capillary_ > 0.35 ? std::clamp(float(capillary_) / 7.4f, 0.28f, 1.20f) : 0.28f;
    return (2.00f + 1.70f * std::clamp(roll, 0.0f, 1.0f)) * scale;
}

bool VesselView::hits_liquid(const QPointF& at, float& nx, float& ny) const {
    const QRectF glass = glass_rect();
    if (glass.width() < 8.0 || glass.height() < 8.0) {
        return false;
    }
    const bool split = regime_ == Regime::Saturation || regime_ == Regime::Mixture;
    if (split) {
        if (!glass.contains(at)) {
            return false;
        }
    }
    else if (!shell_rect().contains(at)) {
        return false;
    }
    nx = std::clamp(float((at.x() - glass.left()) / glass.width()), 0.04f, 0.96f);
    ny = std::clamp(float((at.y() - glass.top()) / glass.height()), 0.02f, 0.98f);
    if (!(fraction_ > 0.03 || body_ > 0.4)) {
        return false;
    }
    if (!split) {
        return true;
    }
    const float surface = float(surface_at(nx, glass.height()));
    return ny + 0.012f >= surface;
}

void VesselView::seed_field() {
    for (Particle& drop : drops_) {
        const float roll = unit();
        drop.x           = 0.05f + 0.90f * unit();
        drop.home        = unit();
        drop.y           = 0.04f + 0.55f * drop.home;
        drop.phase       = roll * 6.2831853f;
        drop.radius      = 2.0f + 1.7f * roll;
        drop.life        = unit() * 0.55f;
        drop.drift       = (unit() - 0.5f) * 0.02f;
    }
}

void VesselView::birth_bubble(Particle& bubble, const QRectF& glass, bool column) {
    const float span       = column ? 0.62f + 0.48f * unit() : float(bubble_scale_);
    const float radius     = 1.4f + (3.8f + 5.6f * unit()) * span;
    bubble.radius          = radius;
    bubble.speed           = rise_speed(radius, glass.height());
    bubble.drift           = (unit() - 0.5f) * (column ? 0.07f : 0.045f);
    bubble.phase           = unit() * 6.2831853f;
    bubble.life            = 1.0f;
    bubble.fade            = 0.0f;
    const float floor_y    = 0.97f;
    const float liquid_top = std::min(floor_y - 0.02f, float(surface_at(0.5, glass.height())) + 0.035f);
    if (column) {
        const float roof = std::min(floor_y - 0.05f, std::max(liquid_top, 0.04f));
        const float roll = unit();
        bubble.y         = roof + (floor_y - roof) * unit();
        bubble.x         = roll < 0.22f ? (roll < 0.11f ? 0.08f : 0.92f) : 0.10f + 0.80f * unit();
        return;
    }
    if (unit() < 0.78f || floor_y <= liquid_top + 0.02f) {
        bubble.x = 0.16f + 0.68f * unit();
        bubble.y = floor_y;
        return;
    }
    bubble.x = unit() < 0.5f ? 0.08f : 0.92f;
    bubble.y = liquid_top + (floor_y - liquid_top) * unit();
}

void VesselView::place_drop(Particle& drop, const QRectF& glass, bool high) {
    const float roll    = unit();
    drop.x              = 0.05f + 0.90f * unit();
    drop.home           = high ? 0.62f * unit() : unit();
    drop.phase          = roll * 6.2831853f;
    drop.radius         = sized_drop(roll);
    drop.life           = 0.08f + 0.75f * unit();
    drop.drift          = (unit() - 0.5f) * 0.02f;
    drop.fade           = 0.0f;
    const float roof    = 0.035f;
    const float surface = float(surface_rest(drop.x, glass.height()));
    const float room    = std::max(0.04f, surface - roof - 0.03f);
    drop.y              = roof + drop.home * room;
}

void VesselView::disturb(float nx, float ny) {
    const QRectF glass = glass_rect();
    const bool wet     = fraction_ > 0.03 || body_ > 0.4;
    if (!wet || glass.height() < 8.0) {
        return;
    }
    Ripple* slot = &ripples_[0];
    for (Ripple& ripple : ripples_) {
        if (ripple.age < 0.0f) {
            slot = &ripple;
            break;
        }
        if (ripple.age > slot->age) {
            slot = &ripple;
        }
    }
    slot->x   = nx;
    slot->y   = ny;
    slot->age = 0.0f;
    slot->amp = 1.0f;

    // The press moves the surface at the slowest gravity-capillary speed c_min = sqrt(2 g λ).
    const double lambda = std::max(capillary_, 0.0) * METRE_PER_PIXEL;
    if (lambda > 1.0e-5) {
        strike(nx, -std::sqrt(2.0 * GRAVITY * lambda), lambda);
    }

    const float surface = float(surface_at(nx, glass.height()));
    if (surface > 0.93f) {
        return;
    }
    int born = 0;
    for (Particle& bubble : bubbles_) {
        if (born >= 8 || bubble.life != 0.0f) {
            continue;
        }
        const float angle = unit() * 6.2831853f;
        const float reach = 0.012f + 0.055f * unit();
        const float cx    = std::cos(angle);
        const float sy    = std::sin(angle);
        bubble.x          = std::clamp(nx + cx * reach, 0.06f, 0.94f);
        const float local = float(surface_at(bubble.x, glass.height()));
        float y           = ny + sy * reach * 0.70f;
        if (y < local + 0.015f) {
            y = local + 0.02f + 0.04f * unit();
        }
        bubble.y      = std::clamp(y, local + 0.015f, 0.96f);
        bubble.radius = 1.5f + 3.4f * unit();
        bubble.speed  = rise_speed(bubble.radius, glass.height());
        bubble.drift  = std::clamp(cx * (0.16f + 0.14f * unit()), -0.30f, 0.30f);
        bubble.phase  = angle;
        bubble.life   = 1.0f;
        bubble.fade   = 0.35f;
        ++born;
    }
}
