// Created by Vadim on 07.10.2026.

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

namespace {
double meniscus_tension(double temperature) {
    if (!(temperature < undine::CRITICAL_TEMPERATURE)) {
        return 0.0;
    }
    const double tension = undine::if97::saturationAtTemperature(temperature).surfaceTension();
    return std::isfinite(tension) ? tension : 0.0;
}
}

VesselView::Target VesselView::from_single(const undine::State& state) const {
    Target target;
    target.accent = accent_of(state.phase());
    if (state.phase() == undine::Phase::OutOfRange || !(state.density() > 0.0)) {
        target.regime  = Regime::Invalid;
        target.caption = QStringLiteral("Вне диапазона");
        target.accent  = accent_of(undine::Phase::OutOfRange);
        return target;
    }
    target.heat   = heat_of(state.temperature());
    target.wall   = wall_of(state.temperature());
    target.motion = motion_of(state.temperature(), 0.0, 0.0);
    if (state.phase() == undine::Phase::Liquid || state.phase() == undine::Phase::Supercritical) {
        target.has_liquid      = true;
        target.liquid_density  = state.density();
        target.vapor_density   = 0.0;
        target.viscosity       = state.viscosity();
        target.vapor_viscosity = 0.0;
        target.tension         = meniscus_tension(state.temperature());
    }
    if (state.phase() == undine::Phase::Supercritical) {
        target.regime      = Regime::Fluid;
        target.body        = likeness_of(state.density());
        target.fraction    = target.body;
        target.haze        = haze_of(state.density()) * (1.0 - target.body);
        target.opalescence = opalescence_of(state.pressure(), state.temperature(), state.density());
        target.caption     = target.opalescence > 0.45 ? QStringLiteral("Критическая опалесценция")
                                                       : QStringLiteral("Сверхкритический флюид");
        return target;
    }
    if (state.phase() == undine::Phase::Liquid) {
        target.regime   = Regime::Liquid;
        target.fraction = 1.0;
        target.body     = 1.0;
        target.contrast = 1.0;
        target.caption  = QStringLiteral("Сжатая жидкость");
        return target;
    }
    target.regime   = Regime::Vapor;
    target.body     = 0.0;
    target.contrast = 1.0;
    target.haze     = clamp01(haze_of(state.density()) + 0.10 * target.heat);
    target.caption  = QStringLiteral("Перегретый пар");
    return target;
}

VesselView::Target VesselView::from_saturation(const undine::Saturation& saturation) const {
    Target target;
    const undine::State& liquid = saturation.liquid();
    const undine::State& vapor  = saturation.vapor();
    if (liquid.phase() == undine::Phase::OutOfRange || !(liquid.density() > 0.0) || !(vapor.density() > 0.0)) {
        target.regime  = Regime::Invalid;
        target.caption = QStringLiteral("Вне диапазона");
        target.accent  = accent_of(undine::Phase::OutOfRange);
        return target;
    }
    const double contrast  = contrast_of(liquid.density(), vapor.density());
    target.regime          = Regime::Saturation;
    target.fraction        = 0.56;
    target.body            = 0.56;
    target.contrast        = contrast;
    target.haze            = haze_of(vapor.density());
    target.heat            = heat_of(saturation.temperature());
    target.wall            = wall_of(saturation.temperature());
    target.motion          = motion_of(saturation.temperature(), liquid.density() - vapor.density(), liquid.viscosity());
    target.boil            = 0.4 * contrast;
    target.capillary       = capillary_px(saturation.surfaceTension(), liquid.density(), vapor.density());
    target.has_liquid      = true;
    target.liquid_density  = liquid.density();
    target.vapor_density   = vapor.density();
    target.viscosity       = liquid.viscosity();
    target.vapor_viscosity = vapor.viscosity();
    target.tension         = saturation.surfaceTension();
    target.bubble_scale    = bubble_radius_scale(saturation.pressure(), target.capillary, contrast);
    target.bubble_rate     = bubble_spawn_rate(saturation.pressure(), contrast);
    target.opalescence     = contrast < 0.28 ? opalescence_of(saturation.pressure(), saturation.temperature(),
                                                              0.5 * (liquid.density() + vapor.density())) *
                                               (1.0 - contrast)
                                             : 0.0;
    target.accent          = accent_of(undine::Phase::TwoPhase);
    target.caption         = QStringLiteral("Равновесие · ρж/ρп = %1").arg(ratio_text(liquid.density() / vapor.density()));
    return target;
}
