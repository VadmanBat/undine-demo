// Created by Vadim on 22.10.2026.
#pragma once

#include "app/input/units.hpp"
#include "undine/state.hpp"

#include <cmath>
#include <QString>

namespace window {
struct Shown {
    QString text;
    QString tip;
};

namespace detail {
enum class Band : std::uint8_t { Ambient, Ordinary, Critical, Hot };

// Ambient liquid is the IAPWS liquid-water release at 0.1 MPa.
// The critical triangle is Advisory Note 1: 144…527 kg/m³, p ≤ 30 MPa, 623.15…863.15 K.
// Above 1273.15 K the industrial release does not assign an uncertainty.
[[nodiscard]] inline Band band_of(const undine::State& state) noexcept {
    if (state.temperature() > 1273.15) {
        return Band::Hot;
    }
    if (state.pressure() <= 30.0e6 && state.density() > 144.0 && state.density() < 527.0 && state.temperature() >= 623.15 &&
        state.temperature() <= 863.15) {
        return Band::Critical;
    }
    if (state.phase() == undine::Phase::Liquid && state.temperature() >= 273.15 && state.temperature() <= 383.15 &&
        state.pressure() >= 0.05e6 && state.pressure() <= 0.2e6) {
        return Band::Ambient;
    }
    return Band::Ordinary;
}

struct Place {
    int decimals = 0;
    double step  = 1;
};

// Last shown digit sits on the leading digit of the tolerance.
[[nodiscard]] inline Place place_of(double tolerance) noexcept {
    Place place;
    if (!(tolerance > 0.0) || !std::isfinite(tolerance)) {
        return place;
    }
    int exponent = 0;
    double scale = tolerance;
    if (scale >= 1.0) {
        while (scale >= 10.0 && exponent < 8) {
            scale *= 0.1;
            ++exponent;
        }
    }
    else {
        while (scale < 1.0 && exponent > -9) {
            scale *= 10.0;
            --exponent;
        }
    }
    if (scale >= 9.5 && exponent < 8) {
        ++exponent;
    }
    if (exponent < -9) {
        exponent = -9;
    }
    place.decimals = exponent < 0 ? -exponent : 0;
    place.step     = 1.0;
    if (exponent > 0) {
        for (int i = 0; i < exponent; ++i) {
            place.step *= 10.0;
        }
    }
    else {
        for (int i = 0; i < place.decimals; ++i) {
            place.step *= 0.1;
        }
    }
    return place;
}

[[nodiscard]] inline double enthalpy_tolerance(Band band) noexcept {
    switch (band) {
        case Band::Ambient:
            return 100.0;
        case Band::Ordinary:
            return 1000.0;
        case Band::Critical:
            return 15000.0;
        case Band::Hot:
            return 5000.0;
    }
    return 1000.0;
}

[[nodiscard]] inline double relative_tolerance(units::Quantity quantity, Band band) noexcept {
    switch (quantity) {
        case units::Quantity::Pressure:
            return band == Band::Critical || band == Band::Hot ? 0.001 : 0.00025;
        case units::Quantity::Density:
        case units::Quantity::Volume:
            if (band == Band::Ambient) {
                return 1.0e-6;
            }
            return band == Band::Critical || band == Band::Hot ? 0.01 : 0.001;
        case units::Quantity::HeatCapacity:
            if (band == Band::Ambient) {
                return 0.001;
            }
            if (band == Band::Critical) {
                return 0.1;
            }
            return band == Band::Hot ? 0.05 : 0.01;
        case units::Quantity::Speed:
            if (band == Band::Ambient) {
                return 5.0e-5;
            }
            return band == Band::Critical || band == Band::Hot ? 0.01 : 0.001;
        case units::Quantity::Viscosity:
            return band == Band::Critical || band == Band::Hot ? 0.07 : 0.01;
        case units::Quantity::Conductivity:
            return band == Band::Critical || band == Band::Hot ? 0.06 : 0.01;
        case units::Quantity::Tension:
            return 0.005;
        case units::Quantity::Expansivity:
        case units::Quantity::Compressibility:
        case units::Quantity::JouleThomson:
            return band == Band::Critical || band == Band::Hot ? 0.05 : 0.01;
        case units::Quantity::Plain:
            return band == Band::Critical || band == Band::Hot ? 0.1 : 0.02;
        case units::Quantity::Temperature:
        case units::Quantity::Enthalpy:
        case units::Quantity::Entropy:
        case units::Quantity::Energy:
        case units::Quantity::Quality:
            return 0.0;
    }
    return 0.0;
}

[[nodiscard]] inline double tolerance_si(units::Quantity quantity, Band band, double si,
                                         const undine::State& state) noexcept {
    if (quantity == units::Quantity::Temperature) {
        return band == Band::Critical ? 0.1 : 0.01;
    }
    if (quantity == units::Quantity::Enthalpy || quantity == units::Quantity::Energy) {
        return enthalpy_tolerance(band);
    }
    if (quantity == units::Quantity::Entropy) {
        const double temperature = state.temperature() > 1.0 ? state.temperature() : 300.0;
        return enthalpy_tolerance(band) / temperature;
    }
    if (quantity == units::Quantity::Quality) {
        return band == Band::Critical ? 0.01 : 0.0001;
    }
    if (quantity == units::Quantity::Pressure) {
        const double relative = std::abs(si) * relative_tolerance(quantity, band);
        return relative > 1.0 ? relative : 1.0;
    }
    return std::abs(si) * relative_tolerance(quantity, band);
}

[[nodiscard]] inline double tolerance_display(units::Quantity quantity, int unit, double tolerance) noexcept {
    if (quantity == units::Quantity::Temperature) {
        return tolerance * (unit == 2 ? 1.8 : 1.0);
    }
    if (quantity == units::Quantity::Plain) {
        return tolerance;
    }
    return tolerance * units::option_at(quantity, unit).scale;
}

[[nodiscard]] inline QString fixed_text(double value, const Place& place) {
    double shown = value;
    if (place.step >= 10.0) {
        shown = std::round(value / place.step) * place.step;
    }
    QString text = QString::number(shown, 'f', place.decimals);
    text.replace(QLatin1Char('.'), QLatin1Char(','));
    return text;
}

[[nodiscard]] inline QString band_note(Band band) {
    if (band == Band::Critical) {
        return QStringLiteral(" Рядом с критической точкой допуск шире.");
    }
    if (band == Band::Hot) {
        return QStringLiteral(" Выше 1273,15 К численный допуск не назначен, шаг грубый.");
    }
    return {};
}
}

[[nodiscard]] inline Shown format_shown(units::Quantity quantity, int unit, double si, const undine::State& state) {
    if (!std::isfinite(si)) {
        if (std::isinf(si)) {
            return {si > 0.0 ? QStringLiteral("∞") : QStringLiteral("−∞"), {}};
        }
        return {QStringLiteral("—"), {}};
    }
    const detail::Band band = detail::band_of(state);
    const double display    = units::from_si(quantity, unit, si);
    const double tolerance = detail::tolerance_display(quantity, unit, detail::tolerance_si(quantity, band, si, state));
    const detail::Place place = detail::place_of(tolerance);
    const QString text        = detail::fixed_text(display, place);
    const QString unit_name   = QString::fromUtf8(units::label(quantity, unit));
    QString tip               = QStringLiteral("Допуск методики: ") + detail::fixed_text(place.step, place);
    if (!unit_name.isEmpty()) {
        tip += QLatin1Char(' ');
        tip += unit_name;
    }
    tip += QLatin1Char('.');
    tip += detail::band_note(band);
    return {text, tip};
}
}
