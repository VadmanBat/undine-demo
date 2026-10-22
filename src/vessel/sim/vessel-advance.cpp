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

void VesselView::advance(double dt) {
    time_ += dt;
    for (Ripple& ripple : ripples_) {
        if (ripple.age < 0.0f) {
            continue;
        }
        ripple.age += float(dt);
        if (ripple.age >= float(RIPPLE_SECONDS)) {
            ripple.age = -1.0f;
        }
    }
    if (surge_ == Surge::None) {
        if (fraction_ - target_fraction_ > 0.004) {
            flash_ = std::min(1.0, flash_ + (fraction_ - target_fraction_) * 2.2);
        }
        ease_to(fraction_, target_fraction_, dt);
        ease_to(haze_, target_haze_, dt);
        ease_to(body_, target_body_, dt);
    }
    else {
        advance_surge(dt);
    }
    flash_ = std::max(0.0, flash_ - dt * 0.55);
    if (surge_ == Surge::BoilOff) {
        flash_ = std::max(flash_, std::clamp(1.0 - surge_age_ / SURGE_SECONDS, 0.0, 1.0));
    }
    ease_to(contrast_, target_contrast_, dt);
    ease_to(heat_, target_heat_, dt);
    ease_to(motion_, target_motion_, dt);
    ease_to(boil_, target_boil_, dt);
    ease_to(wall_, target_wall_, dt);
    ease_to(opalescence_, target_opalescence_, dt);
    ease_to(capillary_, target_capillary_, dt);
    ease_to(bubble_scale_, target_bubble_scale_, dt);
    ease_to(bubble_rate_, target_bubble_rate_, dt);
    track(tick_veil_, regime_ == Regime::Mixture ? 1.0 : 0.0, dt, 0.22);
    const bool boiling =
        regime_ == Regime::Saturation || regime_ == Regime::Mixture || (surge_ == Surge::BoilOff && fraction_ > 0.03);
    const double mist_target = boiling ? std::clamp(0.42 + 0.58 * std::max(boil_, flash_), 0.0, 1.0) : 0.0;
    track(mist_, mist_target, dt, 0.18);

    const QRectF glass = glass_rect();
    if (glass.height() < 8.0) {
        return;
    }
    prepare_waves(glass);
    const bool erupting    = surge_ == Surge::BoilOff && fraction_ > 0.04;
    const double boil_rate = (boil_ * 28.0 + flash_ * 44.0) * std::max(bubble_rate_, flash_ > 0.05 ? 0.55 : 0.0) *
                             std::max(contrast_, flash_ > 0.05 ? 0.35 : 0.0);
    if (fraction_ > 0.012 && (bubble_scale_ > 0.12 || erupting)) {
        spawn_ += dt * (erupting ? boil_rate + 32.0 : boil_rate);
    }
    if (surge_emit_ && surge_ == Surge::BoilOff) {
        surge_emit_ = false;
        int seeded  = 0;
        for (Particle& bubble : bubbles_) {
            if (seeded >= 60) {
                break;
            }
            birth_bubble(bubble, glass, true);
            ++seeded;
        }
        spawn_ = std::max(spawn_, 2.0);
    }
    int alive = 0;
    for (const Particle& bubble : bubbles_) {
        alive += bubble.life != 0.0f ? 1 : 0;
    }
    while (spawn_ >= 1.0 && alive < int(bubbles_.size())) {
        for (Particle& bubble : bubbles_) {
            if (bubble.life != 0.0f) {
                continue;
            }
            birth_bubble(bubble, glass, erupting);
            ++alive;
            break;
        }
        spawn_ -= 1.0;
    }
    if (spawn_ > 12.0) {
        spawn_ = 12.0;
    }

    for (Particle& bubble : bubbles_) {
        if (bubble.life == 0.0f) {
            continue;
        }
        if (bubble.life < 0.0f) {
            const float surface = float(surface_at(bubble.x, glass.height()));
            if (surface > bubble.y + 0.07f) {
                bubble.life = 0.0f;
                bubble.fade = 0.0f;
                continue;
            }
            bubble.life += float(dt);
            if (bubble.life >= 0.0f) {
                bubble.life = 0.0f;
                bubble.fade = 0.0f;
            }
            continue;
        }
        veil(bubble.fade, 1.0f, dt);
        bubble.drift       = bubble.drift * float(std::exp(-dt * 1.7)) + (unit() - 0.5f) * float(0.10 * dt);
        bubble.drift       = std::clamp(bubble.drift, -0.05f, 0.05f);
        const float wobble = std::sin(float(time_) * (0.55f + 0.85f * bubble.phase) + bubble.phase) * 0.006f;
        bubble.x += (bubble.drift + wobble) * float(dt);
        bubble.speed = rise_speed(bubble.radius, glass.height());
        bubble.y -= bubble.speed * float(dt);
        bubble.x = std::clamp(bubble.x, 0.06f, 0.94f);
        if (bubble.y <= float(surface_at(bubble.x, glass.height()))) {
            const double radius_m = double(bubble.radius) * METRE_PER_PIXEL;
            const double rise_m   = double(bubble.speed) * glass_metres(glass.height());
            bubble_strike(bubble.x, radius_m, rise_m);
            bubble.y    = float(surface_at(bubble.x, glass.height()));
            bubble.life = -0.22f;
        }
    }
    const bool wall_drops = regime_ == Regime::Saturation || regime_ == Regime::Mixture;
    if (!wall_drops) {
        for (Particle& drop : drops_) {
            veil(drop.fade, 0.0f, dt);
        }
    }
    else {
        const double condensing = std::max(0.0, target_fraction_ - fraction_);
        const bool gate         = fraction_ < 0.94 && contrast_ > 0.08;
        for (Particle& drop : drops_) {
            const float roll     = std::clamp(drop.phase / 6.2831853f, 0.0f, 1.0f);
            drop.radius          = sized_drop(roll);
            const double surface = surface_rest(drop.x, glass.height());
            drop.drift           = drop.drift * float(std::exp(-dt * 1.4)) + (unit() - 0.5f) * float(0.05 * dt);
            drop.drift           = std::clamp(drop.drift, -0.03f, 0.03f);
            drop.x += drop.drift * float(dt);
            drop.x                  = std::clamp(drop.x, 0.04f, 0.96f);
            const float roof        = 0.035f;
            const float room        = std::max(0.04f, float(surface) - roof - 0.03f);
            const float home_before = drop.home;
            if (drop.life > 0.0f) {
                drop.life -= float(dt * (1.0 + condensing * 4.0));
            }
            else {
                const double film = PRECURSOR_METRES * (1.0 + 3.0 * condensing);
                const double slide =
                    terminal_slide(double(drop.radius) * METRE_PER_PIXEL, liquid_density_, viscosity_, film);
                const double span = std::max(0.004, double(room) * glass_metres(glass.height()));
                drop.home += float(dt * slide / span);
                if (home_before < 0.98f && drop.home >= 0.98f) {
                    // A liquid drop carries ρV, twice the bubble's added mass, so the kick is 2u downward.
                    strike(drop.x, -2.0 * slide, double(drop.radius) * METRE_PER_PIXEL);
                }
            }
            drop.y            = roof + drop.home * room;
            const bool landed = drop.home >= 0.98f;
            veil(drop.fade, gate && !landed ? 1.0f : 0.0f, dt);
            if (landed && drop.fade < 0.05f && gate) {
                place_drop(drop, glass, condensing > 0.008);
            }
        }
    }
    advance_rain(dt, glass);
    advance_waves(dt, glass);
}

void VesselView::tick() {
    const auto now = std::chrono::steady_clock::now();
    double dt      = 0.016;
    if (clock_ready_) {
        dt = std::chrono::duration<double>(now - clock_).count();
    }
    clock_       = now;
    clock_ready_ = true;
    advance(std::clamp(dt, 0.0, 0.05));
    update();
}
