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

VesselView::Target VesselView::from_quality(double pressure, double quality) const {
    const undine::Saturation saturation = undine::if97::saturationAtPressure(pressure);
    Target target;
    if (saturation.liquid.phase == undine::Phase::OutOfRange || !(saturation.liquid.density > 0.0) ||
        !(saturation.vapor.density > 0.0)) {
        target.regime  = Regime::Invalid;
        target.caption = QStringLiteral("Вне диапазона");
        target.accent  = accent_of(undine::Phase::OutOfRange);
        return target;
    }
    const double vapor_mass = std::isfinite(quality) ? clamp01(quality) : 0.0;
    const double contrast   = contrast_of(saturation.liquid.density, saturation.vapor.density);
    target.heat             = heat_of(saturation.temperature);
    target.wall             = wall_of(saturation.temperature);
    target.motion           = motion_of(saturation.temperature, 0.0, 0.0);
    target.contrast         = contrast;
    target.haze             = clamp01(haze_of(saturation.vapor.density) * (0.84 + 0.32 * vapor_mass));
    target.capillary = capillary_px(saturation.surface_tension, saturation.liquid.density, saturation.vapor.density);
    target.has_liquid     = true;
    target.liquid_density = saturation.liquid.density;
    target.vapor_density  = saturation.vapor.density;
    target.viscosity      = saturation.liquid.viscosity;
    target.tension        = saturation.surface_tension;
    if (vapor_mass <= 0.0) {
        target.regime   = Regime::Liquid;
        target.fraction = 1.0;
        target.body     = 1.0;
        target.haze     = 0.0;
        target.accent   = accent_of(undine::Phase::Liquid);
        target.caption  = QStringLiteral("Насыщенная жидкость");
        return target;
    }
    if (vapor_mass >= 1.0) {
        target.regime   = Regime::Vapor;
        target.fraction = 0.0;
        target.body     = 0.0;
        target.contrast = 1.0;
        target.accent   = accent_of(undine::Phase::Vapor);
        target.caption  = QStringLiteral("Сухой насыщенный пар");
        return target;
    }
    const double filled = liquid_volume_fraction(vapor_mass, saturation.liquid.density, saturation.vapor.density);
    const double span   = 4.0 * filled * (1.0 - filled);
    target.regime       = Regime::Mixture;
    target.fraction     = filled;
    target.body         = filled;
    target.boil         = (0.22 + 0.78 * span) * contrast;
    target.motion       = motion_of(saturation.temperature, saturation.liquid.density - saturation.vapor.density,
                                    saturation.liquid.viscosity);
    target.bubble_scale = bubble_radius_scale(pressure, target.capillary, contrast);
    target.bubble_rate  = bubble_spawn_rate(pressure, contrast);
    target.accent       = accent_of(undine::Phase::TwoPhase);
    target.caption      = QStringLiteral("x = %1 · жидкость %2 объёма")
                         .arg(QString::number(vapor_mass, 'g', 4), percent_text(filled * 100.0));
    return target;
}

VesselView::Target VesselView::evaluate(QueryMode mode, double pressure, double temperature, double quality) const {
    switch (mode) {
        case QueryMode::SaturationPressure:
            return from_saturation(undine::if97::saturationAtPressure(pressure));
        case QueryMode::SaturationTemperature:
            return from_saturation(undine::if97::saturationAtTemperature(temperature));
        case QueryMode::PressureQuality:
            return from_quality(pressure, quality);
        case QueryMode::PressureTemperature:
            return from_single(undine::if97::at(pressure, temperature));
    }
    return from_single(undine::if97::at(pressure, temperature));
}

void VesselView::apply_target(const Target& target) {
    const Regime previous = regime_;
    regime_               = target.regime;
    pending_caption_      = target.caption;
    caption_              = target.caption;
    accent_               = target.accent;
    target_fraction_      = target.fraction;
    target_contrast_      = target.contrast;
    target_haze_          = target.haze;
    target_heat_          = target.heat;
    target_motion_        = target.motion;
    target_boil_          = target.boil;
    target_body_          = target.body;
    target_wall_          = target.wall;
    target_opalescence_   = target.opalescence;
    target_capillary_     = target.capillary;
    target_bubble_scale_  = target.bubble_scale;
    target_bubble_rate_   = target.bubble_rate;
    if (target.has_liquid) {
        liquid_density_ = target.liquid_density;
        vapor_density_  = target.vapor_density;
        viscosity_      = target.viscosity;
        tension_        = target.tension;
    }
    const bool running    = timer_ != nullptr && timer_->isActive();
    if (!running) {
        fraction_     = target_fraction_;
        contrast_     = target_contrast_;
        haze_         = target_haze_;
        heat_         = target_heat_;
        motion_       = target_motion_;
        boil_         = target_boil_;
        body_         = target_body_;
        wall_         = target_wall_;
        opalescence_  = target_opalescence_;
        capillary_    = target_capillary_;
        bubble_scale_ = target_bubble_scale_;
        bubble_rate_  = target_bubble_rate_;
        flash_        = 0.0;
        wave_         = 0.45 + 1.5 * boil_;
        surge_        = Surge::None;
        surge_age_    = 0.0;
        surge_emit_   = false;
        tick_veil_    = target.regime == Regime::Mixture ? 1.0 : 0.0;
    }
    else if (previous == Regime::Liquid && target.regime == Regime::Vapor) {
        surge_      = Surge::BoilOff;
        surge_age_  = 0.0;
        surge_from_ = fraction_;
        surge_emit_ = true;
        flash_      = 1.0;
    }
    else if (previous == Regime::Vapor && target.regime == Regime::Liquid) {
        surge_      = Surge::Condense;
        surge_age_  = 0.0;
        surge_from_ = fraction_;
        surge_emit_ = true;
        for (Particle& speck : rain_) {
            speck.life = 0.0f;
            speck.fade = 0.0f;
        }
    }
    else if (surge_ == Surge::BoilOff && target.regime != Regime::Vapor) {
        surge_      = Surge::None;
        surge_emit_ = false;
    }
    else if (surge_ == Surge::Condense && target.regime != Regime::Liquid) {
        surge_ = Surge::None;
    }
    if (running && surge_ == Surge::BoilOff && regime_ == Regime::Vapor) {
        caption_ = QStringLiteral("Вскипание");
    }
    else if (running && surge_ == Surge::Condense && regime_ == Regime::Liquid) {
        caption_ = QStringLiteral("Конденсация");
    }
    update();
}
