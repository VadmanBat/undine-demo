// Created by Vadim on 20.10.2026.

#include "vessel/view/vessel-field.hpp"
#include "vessel/view/vessel-view.hpp"

#include <algorithm>
#include <cmath>

using namespace vessel;

namespace {
struct Span {
    double width  = 0;
    double height = 0;
};

Span span_of(const QRectF& glass) {
    const double scale = std::max(scene_scale(glass.height()), 0.1);
    return {glass.width() * METRE_PER_PIXEL / scale, glass.height() * METRE_PER_PIXEL / scale};
}
}

void VesselView::prepare_waves(const QRectF& glass) {
    if (glass.width() < 8.0 || glass.height() < 8.0) {
        return;
    }
    waves_.prepare(span_of(glass).width);
}

void VesselView::strike(double nx, double speed, double footprint) {
    const QRectF glass = glass_rect();
    if (glass.width() < 8.0 || !(footprint > 1.0e-5) || !std::isfinite(speed) || speed == 0.0) {
        return;
    }
    const Span span = span_of(glass);
    waves_.prepare(span.width);
    waves_.kick(std::clamp(nx, 0.0, 1.0) * span.width, speed, footprint);
}

void VesselView::bubble_strike(double nx, double radius, double rise) {
    const QRectF glass = glass_rect();
    if (glass.width() < 8.0 || !(radius > 1.0e-5) || !(rise > 0.0) || !(liquid_density_ > 1.0)) {
        return;
    }
    const Span span    = span_of(glass);
    const double depth = fraction_ * span.height;
    if (!(span.width > 1.0e-4) || !(depth > 2.0e-4)) {
        return;
    }
    waves_.prepare(span.width);
    // Added mass of a sphere is ½ρV. Breadth equals the glass width, so the section is square.
    const double volume   = (4.0 / 3.0) * WAVE_PI * radius * radius * radius;
    const double momentum = 0.5 * liquid_density_ * volume * rise;
    waves_.impulse(std::clamp(nx, 0.0, 1.0) * span.width, momentum, radius, liquid_density_, span.width, depth);
}

void VesselView::advance_waves(double dt, const QRectF& glass) {
    const Span span = span_of(glass);
    waves_.prepare(span.width);
    for (const Particle& bubble : bubbles_) {
        if (bubble.life <= 0.0f) {
            continue;
        }
        const double radius = double(bubble.radius) * METRE_PER_PIXEL;
        const double level  = surface_rest(bubble.x, glass.height()) - waves_.elevation(bubble.x) / span.height;
        const double gap    = (double(bubble.y) - level) * span.height;
        const Hump hump     = bubble_hump(radius, gap);
        if (!(hump.peak > 0.0)) {
            continue;
        }
        waves_.drive_patch(double(bubble.x) * span.width, hump.peak, hump.foot, span.width);
    }
    WaveFluid fluid;
    fluid.liquid           = liquid_density_;
    fluid.vapor            = vapor_density_;
    fluid.liquid_viscosity = viscosity_;
    fluid.vapor_viscosity  = vapor_viscosity_;
    fluid.tension          = tension_;
    fluid.depth            = fraction_ * span.height;
    fluid.vapor_depth      = (1.0 - fraction_) * span.height;
    fluid.width            = span.width;
    fluid.glass            = span.height;
    waves_.step(dt, fluid);
}
