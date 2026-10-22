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

void VesselView::advance_surge(double dt) {
    surge_age_ += dt;
    const double u = surge_age_ / SURGE_SECONDS;
    if (u >= 1.0) {
        surge_      = Surge::None;
        surge_emit_ = false;
        fraction_   = target_fraction_;
        body_       = target_body_;
        haze_       = target_haze_;
        caption_    = pending_caption_;
        return;
    }
    if (surge_ == Surge::BoilOff) {
        const double hold  = smooth_on(u, 0.08, 0.42);
        fraction_          = surge_from_ * (1.0 - hold);
        body_              = fraction_;
        const double pulse = std::sin(std::clamp(u, 0.0, 1.0) * 3.141592653589793);
        haze_              = target_haze_ * hold + 0.40 * pulse * (1.0 - hold);
        if (hold > 0.98) {
            caption_ = pending_caption_;
        }
        return;
    }
    const double rise = smooth_on(u, 0.08, 0.48);
    fraction_         = surge_from_ + (target_fraction_ - surge_from_) * rise;
    body_             = fraction_;
    const double mist = std::sin(std::clamp(u / 0.36, 0.0, 1.0) * 3.141592653589793);
    haze_             = target_haze_ * (1.0 - rise) + 0.72 * mist;
    if (rise > 0.98) {
        caption_ = pending_caption_;
    }
}

void VesselView::advance_rain(double dt, const QRectF& glass) {
    if (surge_emit_ && surge_ == Surge::Condense) {
        surge_emit_ = false;
        int seeded  = 0;
        for (Particle& speck : rain_) {
            if (seeded >= 18) {
                break;
            }
            speck.x      = 0.06f + 0.88f * unit();
            speck.y      = 0.03f + 0.42f * unit();
            speck.radius = 0.45f + 0.55f * unit();
            speck.speed  = 0.42f + 0.30f * unit();
            speck.phase  = unit() * 6.2831853f;
            speck.drift  = (unit() - 0.5f) * 0.05f;
            speck.life   = 1.0f;
            speck.fade   = 0.28f;
            ++seeded;
        }
    }
    const bool shower = surge_ == Surge::Condense && surge_age_ < 0.50;
    int born          = 0;
    for (Particle& speck : rain_) {
        if (speck.life <= 0.0f) {
            veil(speck.fade, 0.0f, dt);
            if (!shower || speck.fade > 0.02f || born >= 2) {
                continue;
            }
            speck.x      = 0.06f + 0.88f * unit();
            speck.y      = 0.02f + 0.18f * unit();
            speck.radius = 0.45f + 0.55f * unit();
            speck.speed  = 0.34f + 0.28f * unit();
            speck.phase  = unit() * 6.2831853f;
            speck.drift  = (unit() - 0.5f) * 0.05f;
            speck.life   = 1.0f;
            speck.fade   = 0.0f;
            ++born;
            continue;
        }
        const double pace = 0.90 + 0.35 * std::max(motion_, 0.30);
        speck.y += speck.speed * float(dt * pace);
        speck.x += speck.drift * float(dt);
        speck.x              = std::clamp(speck.x, 0.04f, 0.96f);
        const double surface = surface_at(speck.x, glass.height());
        const bool landed    = speck.y >= float(surface) - 0.025f;
        if (landed) {
            const double speed  = double(speck.speed) * glass_metres(glass.height()) * pace;
            const double radius = double(sized_drop(std::clamp(speck.radius, 0.0f, 1.0f))) * METRE_PER_PIXEL;
            strike(speck.x, -2.0 * speed, radius);
            speck.life = 0.0f;
            speck.fade = 0.0f;
            continue;
        }
        veil(speck.fade, 1.0f, dt);
    }
}
