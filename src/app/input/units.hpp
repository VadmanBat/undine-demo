// Created by Vadim on 19.10.2026.
#pragma once

#include <cstdint>

// Display units for the calculator. SI stays inside: Pa, K, J/kg, J/(kg·K).
// Index 0 of every quantity is the unit the window shows by default.
namespace units {
enum class Quantity : std::uint8_t {
    Pressure,
    Temperature,
    Enthalpy,
    Entropy,
    Energy,
    HeatCapacity,
    Density,
    Volume,
    Speed,
    Viscosity,
    Conductivity,
    Tension,
    Quality,
    Expansivity,
    Compressibility,
    JouleThomson,
    Plain,
};

struct Option {
    const char* label;
    double scale;
    int decimals;
    double step;
};

inline void options(Quantity quantity, const Option*& data, int& count) noexcept {
    static constexpr Option PRESSURE[] = {
        {"МПа", 1e-6, 6, 0.1},  {"бар", 1e-5, 4, 0.1},           {"кПа", 1e-3, 3, 10.0},
        {"Па", 1.0, 0, 1000.0}, {"атм", 1.0 / 101325.0, 5, 0.1}, {"кгс/см²", 1.0 / 98066.5, 5, 0.1},
    };
    static constexpr Option TEMPERATURE[] = {
        {"°C", 1.0, 3, 1.0},
        {"K", 1.0, 3, 1.0},
        {"°F", 1.0, 2, 1.0},
    };
    static constexpr Option ENTHALPY[] = {
        {"кДж/кг", 1e-3, 3, 10.0},
        {"Дж/кг", 1.0, 1, 1000.0},
        {"ккал/кг", 1.0 / 4186.8, 4, 1.0},
    };
    static constexpr Option ENTROPY[] = {
        {"кДж/(кг·К)", 1e-3, 5, 0.1},
        {"Дж/(кг·К)", 1.0, 2, 10.0},
        {"ккал/(кг·К)", 1.0 / 4186.8, 5, 0.01},
    };
    static constexpr Option DENSITY[] = {
        {"кг/м³", 1.0, 3, 1.0},
        {"г/см³", 1e-3, 5, 0.001},
    };
    static constexpr Option VOLUME[] = {
        {"м³/кг", 1.0, 6, 0.0001},
        {"л/кг", 1e3, 4, 0.1},
        {"см³/г", 1e3, 4, 0.1},
    };
    static constexpr Option SPEED[] = {
        {"м/с", 1.0, 2, 1.0},
        {"км/с", 1e-3, 4, 0.01},
    };
    static constexpr Option VISCOSITY[] = {
        {"Па·с", 1.0, 6, 1e-5},
        {"мПа·с", 1e3, 4, 0.01},
        {"сП", 1e3, 4, 0.01},
        {"мкПа·с", 1e6, 2, 1.0},
    };
    static constexpr Option CONDUCTIVITY[] = {
        {"Вт/(м·К)", 1.0, 5, 0.01},
        {"мВт/(м·К)", 1e3, 3, 1.0},
    };
    static constexpr Option TENSION[] = {
        {"Н/м", 1.0, 5, 0.001},
        {"мН/м", 1e3, 3, 0.1},
    };
    static constexpr Option QUALITY[] = {
        {"доля", 1.0, 4, 0.05},
        {"%", 100.0, 2, 1.0},
    };
    static constexpr Option EXPANSION[] = {
        {"1/К", 1.0, 7, 1.0e-5},
    };
    static constexpr Option COMPRESSIBILITY[] = {
        {"1/МПа", 1.0e6, 6, 1.0e-5},
        {"1/ГПа", 1.0e9, 4, 0.001},
        {"1/Па", 1.0, 12, 1.0e-11},
    };
    static constexpr Option JOULE[] = {
        {"К/МПа", 1.0e6, 4, 0.01},
        {"К/бар", 1.0e5, 4, 0.01},
        {"К/Па", 1.0, 9, 1.0e-8},
    };
    data  = nullptr;
    count = 0;
    switch (quantity) {
        case Quantity::Pressure:
            data  = PRESSURE;
            count = 6;
            return;
        case Quantity::Temperature:
            data  = TEMPERATURE;
            count = 3;
            return;
        case Quantity::Enthalpy:
        case Quantity::Energy:
            data  = ENTHALPY;
            count = 3;
            return;
        case Quantity::Entropy:
        case Quantity::HeatCapacity:
            data  = ENTROPY;
            count = 3;
            return;
        case Quantity::Density:
            data  = DENSITY;
            count = 2;
            return;
        case Quantity::Volume:
            data  = VOLUME;
            count = 3;
            return;
        case Quantity::Speed:
            data  = SPEED;
            count = 2;
            return;
        case Quantity::Viscosity:
            data  = VISCOSITY;
            count = 4;
            return;
        case Quantity::Conductivity:
            data  = CONDUCTIVITY;
            count = 2;
            return;
        case Quantity::Tension:
            data  = TENSION;
            count = 2;
            return;
        case Quantity::Quality:
            data  = QUALITY;
            count = 2;
            return;
        case Quantity::Expansivity:
            data  = EXPANSION;
            count = 1;
            return;
        case Quantity::Compressibility:
            data  = COMPRESSIBILITY;
            count = 3;
            return;
        case Quantity::JouleThomson:
            data  = JOULE;
            count = 3;
            return;
        case Quantity::Plain:
            return;
    }
}

inline int count(Quantity quantity) noexcept {
    const Option* data = nullptr;
    int n              = 0;
    options(quantity, data, n);
    return n;
}

inline const Option& option_at(Quantity quantity, int index) noexcept {
    const Option* data = nullptr;
    int n              = 0;
    options(quantity, data, n);
    static constexpr Option FALLBACK{"", 1.0, 6, 1.0};
    if (data == nullptr || n <= 0) {
        return FALLBACK;
    }
    if (index < 0 || index >= n) {
        index = 0;
    }
    return data[index];
}

inline const char* label(Quantity quantity, int index) noexcept {
    return option_at(quantity, index).label;
}

inline double temperature_from_si(int index, double kelvin) noexcept {
    if (index == 1) {
        return kelvin;
    }
    if (index == 2) {
        return (kelvin - 273.15) * 1.8 + 32.0;
    }
    return kelvin - 273.15;
}

inline double temperature_to_si(int index, double display) noexcept {
    if (index == 1) {
        return display;
    }
    if (index == 2) {
        return (display - 32.0) / 1.8 + 273.15;
    }
    return display + 273.15;
}

inline double from_si(Quantity quantity, int index, double si) noexcept {
    if (quantity == Quantity::Temperature) {
        return temperature_from_si(index, si);
    }
    return si * option_at(quantity, index).scale;
}

inline double to_si(Quantity quantity, int index, double display) noexcept {
    if (quantity == Quantity::Temperature) {
        return temperature_to_si(index, display);
    }
    return display / option_at(quantity, index).scale;
}

inline void limits(Quantity quantity, double& si_min, double& si_max) noexcept {
    si_min = 0.0;
    si_max = 1.0;
    switch (quantity) {
        case Quantity::Pressure:
            si_min = 611.657;
            si_max = 100e6;
            return;
        case Quantity::Temperature:
            si_min = 273.15;
            si_max = 2273.15;
            return;
        case Quantity::Enthalpy:
        case Quantity::Energy:
            si_max = 8e6;
            return;
        case Quantity::Entropy:
        case Quantity::HeatCapacity:
            si_max = 2e4;
            return;
        case Quantity::Quality:
        case Quantity::Expansivity:
        case Quantity::Compressibility:
        case Quantity::JouleThomson:
            return;
        case Quantity::Density:
        case Quantity::Volume:
        case Quantity::Speed:
        case Quantity::Viscosity:
        case Quantity::Conductivity:
        case Quantity::Tension:
        case Quantity::Plain:
            return;
    }
}

inline void spin_setup(Quantity quantity, int index, double& si_min, double& si_max, int& decimals,
                       double& step) noexcept {
    limits(quantity, si_min, si_max);
    const Option& option = option_at(quantity, index);
    decimals             = option.decimals;
    step                 = option.step;
}
}
