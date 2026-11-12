// Created by Vadim on 12.11.2026.

#include "plot/sample.hpp"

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
    run.name = named ? QString() : name;
    named    = true;
    curves.push_back(std::move(run));
    run = {};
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

    const int count = line_count(setup.mode);
    if (setup.saturation) {
        const bool by_pressure = setup.mode == QueryMode::SaturationPressure;
        std::vector<Curve> liquid_curves;
        std::vector<Curve> vapor_curves;
        Curve liquid;
        Curve vapor;
        bool liquid_named = false;
        bool vapor_named  = false;
        for (int index = 0; index < count; ++index) {
            const double si = vary_min + (vary_max - vary_min) * static_cast<double>(index) / (count - 1);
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
        for (int index = 0; index < count; ++index) {
            const double si = vary_min + (vary_max - vary_min) * static_cast<double>(index) / (count - 1);
            const double first  = !setup.pair || vary_first ? si : fixed_si;
            const double second = !setup.pair || vary_first ? fixed_si : si;
            const double y =
                shown(propertyQuantity(property), property_unit, propertyOf(solve(setup, first, second), property));
            push_sample(run, plot.curves, named, name, shown(moving.quantity, moving.unit, si), y, plot.y_min,
                        plot.y_max, plot.finite);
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
    const int count = grid_count(setup.mode);
    plot.x.resize(static_cast<std::size_t>(count));
    plot.z.resize(static_cast<std::size_t>(count));
    plot.y.assign(static_cast<std::size_t>(count * count), missing());
    for (int column = 0; column < count; ++column) {
        const double first = first_min + (first_max - first_min) * static_cast<double>(column) / (count - 1);
        plot.x[static_cast<std::size_t>(column)] = shown(setup.first.quantity, setup.first.unit, first);
    }
    for (int row = 0; row < count; ++row) {
        const double second = second_min + (second_max - second_min) * static_cast<double>(row) / (count - 1);
        plot.z[static_cast<std::size_t>(row)] = shown(setup.second.quantity, setup.second.unit, second);
        for (int column = 0; column < count; ++column) {
            const double first = first_min + (first_max - first_min) * static_cast<double>(column) / (count - 1);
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
