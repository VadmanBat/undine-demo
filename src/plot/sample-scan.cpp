// Created by Vadim on 12.11.2026.

#include "plot/sample.hpp"

#include "app/table/window-format.hpp"
#include "undine/constants.hpp"
#include "undine/if97.hpp"
#include "undine/state.hpp"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <limits>

namespace plot {
namespace {
double missing() noexcept {
    return std::numeric_limits<double>::quiet_NaN();
}

double shown(units::Quantity quantity, int unit, double si) {
    if (!std::isfinite(si)) {
        return missing();
    }
    if (quantity == units::Quantity::Plain) {
        return si;
    }
    return units::from_si(quantity, unit, si);
}

int line_count(QueryMode mode) noexcept {
    return mode == QueryMode::PressureTemperature || mode == QueryMode::PressureQuality ||
                   mode == QueryMode::TemperatureQuality || mode == QueryMode::SaturationPressure ||
                   mode == QueryMode::SaturationTemperature
               ? 181
               : 81;
}

int grid_count(QueryMode mode) noexcept {
    return mode == QueryMode::PressureTemperature ? 32 : 16;
}

// Pressure spans decades. A linear mesh then puts almost every sample at the top of the axis,
// and a local window near the triple point has no line to pan across.
bool log_pressure(const Axis& axis, double lo, double hi) noexcept {
    return axis.quantity == units::Quantity::Pressure && lo > 0.0 && hi > lo && hi / lo >= 20.0;
}

double sample_si(const Axis& axis, double lo, double hi, int index, int count) noexcept {
    if (count <= 1 || index <= 0) {
        return lo;
    }
    if (index >= count - 1) {
        return hi;
    }
    const double t = static_cast<double>(index) / static_cast<double>(count - 1);
    if (log_pressure(axis, lo, hi)) {
        return std::exp(std::log(lo) + t * (std::log(hi) - std::log(lo)));
    }
    return lo + t * (hi - lo);
}

// A short window keeps the historical step. A scan of the whole domain is dense enough
// that panning still shows a curve, including a logarithmic pressure axis.
int samples_for(const Axis& moving, QueryMode mode, double lo, double hi) noexcept {
    const int base      = line_count(mode);
    const double domain = moving.si_max - moving.si_min;
    const double span   = hi - lo;
    if (!(domain > 0.0) || !(span > 0.0) || span < 0.8 * domain) {
        return base;
    }
    if (log_pressure(moving, lo, hi)) {
        return 721;
    }
    if (moving.quantity == units::Quantity::Quality) {
        return std::max(base, 201);
    }
    return std::max(base, 801);
}

int grid_side(const Setup& setup, double first_min, double first_max, double second_min, double second_max) noexcept {
    const int base             = grid_count(setup.mode);
    const double first_domain  = setup.first.si_max - setup.first.si_min;
    const double second_domain = setup.second.si_max - setup.second.si_min;
    const double first_span    = first_max - first_min;
    const double second_span   = second_max - second_min;
    if (!(first_domain > 0.0) || !(second_domain > 0.0) || first_span < 0.8 * first_domain ||
        second_span < 0.8 * second_domain) {
        return base;
    }
    return setup.mode == QueryMode::PressureTemperature ? 49 : 33;
}

double clamp_quality(double quality) noexcept {
    if (quality < 0.0) {
        return 0.0;
    }
    if (quality > 1.0) {
        return 1.0;
    }
    return quality;
}

undine::State solve(const Setup& setup, double first, double second) {
    switch (setup.mode) {
        case QueryMode::PressureTemperature:
            return undine::if97::at(first, second);
        case QueryMode::PressureEnthalpy:
            return undine::if97::atPressureEnthalpy(first, second);
        case QueryMode::PressureEntropy:
            return undine::if97::atPressureEntropy(first, second);
        case QueryMode::EnthalpyEntropy:
            return undine::if97::atEnthalpyEntropy(first, second);
        case QueryMode::PressureQuality:
            return undine::if97::twoPhase(std::min(first, undine::CRITICAL_PRESSURE), clamp_quality(second));
        case QueryMode::TemperatureQuality: {
            double pressure = undine::if97::saturationPressure(first);
            if (!std::isfinite(pressure)) {
                return {};
            }
            if (pressure > undine::CRITICAL_PRESSURE) {
                pressure = undine::CRITICAL_PRESSURE;
            }
            return undine::if97::twoPhase(pressure, clamp_quality(second));
        }
        case QueryMode::SaturationPressure:
        case QueryMode::SaturationTemperature:
        case QueryMode::Assistant:
            return {};
    }
    return {};
}

void close_run(std::vector<Curve>& curves, Curve& run, bool& named, const QString& name) {
    if (run.points.size() < 2) {
        run.points.clear();
        return;
    }
    const QColor color = run.color;
    run.name           = named ? QString() : name;
    run.color          = color;
    named              = true;
    curves.push_back(std::move(run));
    run       = {};
    run.color = color;
}

void touch_phase(std::vector<PhaseSpan>& spans, double x, undine::Phase phase) {
    if (!std::isfinite(x)) {
        return;
    }
    if (phase == undine::Phase::OutOfRange) {
        if (spans.empty() || spans.back().phase != undine::Phase::OutOfRange) {
            spans.push_back(PhaseSpan{});
        }
        return;
    }
    if (!spans.empty() && spans.back().phase == phase) {
        spans.back().x1 = x;
        return;
    }
    if (!spans.empty() && spans.back().phase != undine::Phase::OutOfRange) {
        spans.back().x1 = x;
    }
    PhaseSpan span;
    span.x0   = x;
    span.x1   = x;
    span.phase = phase;
    spans.push_back(span);
}

void push_sample(Curve& run, std::vector<Curve>& curves, bool& named, const QString& name, double x, double y,
                 double& y_min, double& y_max, int& finite) {
    if (!std::isfinite(x) || !std::isfinite(y)) {
        close_run(curves, run, named, name);
        return;
    }
    y_min = finite == 0 ? y : std::min(y_min, y);
    y_max = finite == 0 ? y : std::max(y_max, y);
    ++finite;
    run.points.emplace_back(x, y);
}

bool near(double left, double right) noexcept {
    const double scale = std::max(1.0, std::max(std::abs(left), std::abs(right)));
    return std::abs(left - right) <= 1e-8 * scale;
}

// A phase change is a jump, not a ramp. The sample step would otherwise draw it
// as a short slanted segment. Both one-sided values are plotted at one x.
bool phase_changes(undine::Phase left, undine::Phase right) noexcept {
    return left != undine::Phase::OutOfRange && right != undine::Phase::OutOfRange && left != right;
}

bool separated(double left, double right) noexcept {
    if (!std::isfinite(left) || !std::isfinite(right)) {
        return std::isfinite(left) != std::isfinite(right);
    }
    const double diff  = std::abs(left - right);
    const double scale = std::max(std::abs(left), std::abs(right));
    return diff > 1.0e-4 * scale && diff > 1.0e-12;
}

struct SampleNode {
    double si = 0;
    double x  = 0;
    double y  = 0;
    undine::Phase phase = undine::Phase::OutOfRange;
};

struct Scan {
    const Setup* setup = nullptr;
    Property property  = Property::Pressure;
    int unit           = 0;
    bool vary_first    = false;
    double fixed_si    = 0;
    const Axis* moving = nullptr;
    std::vector<PhaseSpan>* phases = nullptr;
};

struct Emitter {
    Curve* run                 = nullptr;
    std::vector<Curve>* curves = nullptr;
    bool* named                = nullptr;
    const QString* name        = nullptr;
    double* y_min              = nullptr;
    double* y_max              = nullptr;
    int* finite                = nullptr;

    void push(double x, double y) const {
        push_sample(*run, *curves, *named, *name, x, y, *y_min, *y_max, *finite);
    }
};

SampleNode sample_at(const Scan& scan, double si) {
    SampleNode node;
    node.si = si;
    node.x  = shown(scan.moving->quantity, scan.moving->unit, si);
    const double first  = !scan.setup->pair || scan.vary_first ? si : scan.fixed_si;
    const double second = !scan.setup->pair || scan.vary_first ? scan.fixed_si : si;
    const undine::State state = solve(*scan.setup, first, second);
    node.phase = state.phase;
    node.y     = shown(propertyQuantity(scan.property), scan.unit, propertyOf(state, scan.property));
    return node;
}

void emit_step(Emitter& out, const Scan& scan, const SampleNode& left, const SampleNode& right) {
    const double seam = 0.5 * (left.si + right.si);
    const double x    = shown(scan.moving->quantity, scan.moving->unit, seam);
    const bool left_ok  = std::isfinite(left.y);
    const bool right_ok = std::isfinite(right.y);
    if (left_ok && right_ok && !separated(left.y, right.y)) {
        return;
    }
    if (!left_ok && !right_ok) {
        return;
    }
    if (left_ok) {
        out.push(x, left.y);
    }
    if (!right_ok) {
        out.push(x, missing());
        return;
    }
    if (!left_ok || separated(left.y, right.y)) {
        out.push(x, right.y);
    }
}

void bridge(const Scan& scan, Emitter& out, const SampleNode& left, const SampleNode& right, int depth) {
    if (!phase_changes(left.phase, right.phase)) {
        return;
    }
    const double span  = right.si - left.si;
    const double scale = std::max(1.0, std::max(std::abs(left.si), std::abs(right.si)));
    if (!(span > 0.0) || depth >= 32 || span <= 1.0e-9 * scale) {
        if (scan.phases != nullptr) {
            const double seam = 0.5 * (left.si + right.si);
            const double x    = shown(scan.moving->quantity, scan.moving->unit, seam);
            touch_phase(*scan.phases, x, left.phase);
            touch_phase(*scan.phases, x, right.phase);
        }
        emit_step(out, scan, left, right);
        return;
    }
    const double mid_si = 0.5 * (left.si + right.si);
    if (!(mid_si > left.si) || !(mid_si < right.si)) {
        emit_step(out, scan, left, right);
        return;
    }
    const SampleNode mid = sample_at(scan, mid_si);
    if (mid.phase == undine::Phase::OutOfRange) {
        emit_step(out, scan, left, right);
        return;
    }
    bridge(scan, out, left, mid, depth + 1);
    bridge(scan, out, mid, right, depth + 1);
}
}

LinePlot sampleLine(const Setup& setup, Property property, int property_unit, bool vary_first, double fixed_si,
                    double vary_min, double vary_max) {
    LinePlot plot;
    plot.title = propertyTitle(property, property_unit);
    const Axis& moving = !setup.pair || vary_first ? setup.first : setup.second;
    const Axis& held   = vary_first ? setup.second : setup.first;
    plot.title_x       = axisTitle(moving);
    plot.title_y       = plot.title;
    if (!(vary_max > vary_min)) {
        return plot;
    }
    plot.x_min = shown(moving.quantity, moving.unit, vary_min);
    plot.x_max = shown(moving.quantity, moving.unit, vary_max);

    const int count = samples_for(moving, setup.mode, vary_min, vary_max);
    if (setup.saturation) {
        const bool by_pressure = setup.mode == QueryMode::SaturationPressure;
        std::vector<Curve> liquid_curves;
        std::vector<Curve> vapor_curves;
        Curve liquid;
        Curve vapor;
        liquid.color = window::phase_color(undine::Phase::Liquid);
        vapor.color  = window::phase_color(undine::Phase::Vapor);
        bool liquid_named = false;
        bool vapor_named  = false;
        for (int index = 0; index < count; ++index) {
            const double si = sample_si(moving, vary_min, vary_max, index, count);
            const undine::Saturation saturation =
                by_pressure ? undine::if97::saturationAtPressure(si) : undine::if97::saturationAtTemperature(si);
            const double x = shown(moving.quantity, moving.unit, si);
            const bool alive = saturation.liquid.phase != undine::Phase::OutOfRange &&
                               saturation.vapor.phase != undine::Phase::OutOfRange;
            const double y_liquid =
                alive ? shown(propertyQuantity(property), property_unit, propertyOf(saturation.liquid, property))
                      : missing();
            const double y_vapor =
                alive ? shown(propertyQuantity(property), property_unit, propertyOf(saturation.vapor, property))
                      : missing();
            push_sample(liquid, liquid_curves, liquid_named, QStringLiteral("Жидкость"), x, y_liquid, plot.y_min,
                        plot.y_max, plot.finite);
            push_sample(vapor, vapor_curves, vapor_named, QStringLiteral("Пар"), x, y_vapor, plot.y_min, plot.y_max,
                        plot.finite);
        }
        close_run(liquid_curves, liquid, liquid_named, QStringLiteral("Жидкость"));
        close_run(vapor_curves, vapor, vapor_named, QStringLiteral("Пар"));
        plot.curves.insert(plot.curves.end(), std::make_move_iterator(liquid_curves.begin()),
                           std::make_move_iterator(liquid_curves.end()));
        plot.curves.insert(plot.curves.end(), std::make_move_iterator(vapor_curves.begin()),
                           std::make_move_iterator(vapor_curves.end()));
    }
    else {
        Curve run;
        bool named = false;
        const QString name = QString::fromUtf8(propertyName(property));
        const Scan scan{&setup, property, property_unit, vary_first, fixed_si, &moving, &plot.phases};
        Emitter out{&run, &plot.curves, &named, &name, &plot.y_min, &plot.y_max, &plot.finite};
        SampleNode previous = sample_at(scan, vary_min);
        touch_phase(plot.phases, previous.x, previous.phase);
        out.push(previous.x, previous.y);
        for (int index = 1; index < count; ++index) {
            const double si       = sample_si(moving, vary_min, vary_max, index, count);
            const SampleNode next = sample_at(scan, si);
            bridge(scan, out, previous, next, 0);
            touch_phase(plot.phases, next.x, next.phase);
            out.push(next.x, next.y);
            previous = next;
        }
        close_run(plot.curves, run, named, name);
    }

    const double current = moving.si;
    if (current >= vary_min && current <= vary_max && (setup.saturation || !setup.pair || near(fixed_si, held.si))) {
        const double x = shown(moving.quantity, moving.unit, current);
        if (setup.saturation) {
            const bool by_pressure = setup.mode == QueryMode::SaturationPressure;
            const undine::Saturation saturation =
                by_pressure ? undine::if97::saturationAtPressure(current) : undine::if97::saturationAtTemperature(current);
            if (saturation.liquid.phase != undine::Phase::OutOfRange) {
                const double y_liquid =
                    shown(propertyQuantity(property), property_unit, propertyOf(saturation.liquid, property));
                const double y_vapor =
                    shown(propertyQuantity(property), property_unit, propertyOf(saturation.vapor, property));
                if (std::isfinite(y_liquid)) {
                    plot.markers.push_back({x, y_liquid, QStringLiteral("Жидкость сейчас")});
                }
                if (std::isfinite(y_vapor)) {
                    plot.markers.push_back({x, y_vapor, QStringLiteral("Пар сейчас")});
                }
            }
        }
        else {
            const double first  = !setup.pair || vary_first ? current : fixed_si;
            const double second = !setup.pair || vary_first ? fixed_si : current;
            const double y =
                shown(propertyQuantity(property), property_unit, propertyOf(solve(setup, first, second), property));
            if (std::isfinite(x) && std::isfinite(y)) {
                plot.markers.push_back({x, y, QStringLiteral("Сейчас")});
            }
        }
    }
    if (plot.finite > 0) {
        const auto padded = std::pair<double, double>{plot.y_min, plot.y_max};
        const double span = padded.second - padded.first;
        const double pad  = span > 0.0 ? 0.04 * span : std::max(1e-9, std::abs(padded.first) * 0.05);
        plot.y_min        = padded.first - pad;
        plot.y_max        = padded.second + pad;
    }
    return plot;
}

SurfacePlot sampleSurface(const Setup& setup, Property property, int property_unit, double first_min, double first_max,
                          double second_min, double second_max) {
    SurfacePlot plot;
    plot.title   = propertyTitle(property, property_unit);
    plot.title_x = axisTitle(setup.first);
    plot.title_z = axisTitle(setup.second);
    plot.title_y = plot.title;
    if (!setup.pair || !(first_max > first_min) || !(second_max > second_min)) {
        return plot;
    }
    const int count = grid_side(setup, first_min, first_max, second_min, second_max);
    plot.x.resize(static_cast<std::size_t>(count));
    plot.z.resize(static_cast<std::size_t>(count));
    plot.y.assign(static_cast<std::size_t>(count * count), missing());
    for (int column = 0; column < count; ++column) {
        const double first = sample_si(setup.first, first_min, first_max, column, count);
        plot.x[static_cast<std::size_t>(column)] = shown(setup.first.quantity, setup.first.unit, first);
    }
    for (int row = 0; row < count; ++row) {
        const double second = sample_si(setup.second, second_min, second_max, row, count);
        plot.z[static_cast<std::size_t>(row)] = shown(setup.second.quantity, setup.second.unit, second);
        for (int column = 0; column < count; ++column) {
            const double first = sample_si(setup.first, first_min, first_max, column, count);
            const double value =
                shown(propertyQuantity(property), property_unit, propertyOf(solve(setup, first, second), property));
            plot.y[static_cast<std::size_t>(row * count + column)] = value;
            if (!std::isfinite(value)) {
                continue;
            }
            if (plot.finite == 0) {
                plot.y_min = value;
                plot.y_max = value;
            }
            else {
                plot.y_min = std::min(plot.y_min, value);
                plot.y_max = std::max(plot.y_max, value);
            }
            ++plot.finite;
        }
    }
    if (plot.finite > 0 && !(plot.y_max > plot.y_min)) {
        const double pad = std::max(1e-9, std::abs(plot.y_min) * 0.05);
        plot.y_min -= pad;
        plot.y_max += pad;
    }
    return plot;
}
}
