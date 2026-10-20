#pragma once
// Created by Vadim on 07.10.2026.

#include <cstdint>

// Tab order of the calculator. Assistant is the last tab and is not a property pair.
enum class QueryMode : std::uint8_t {
    PressureTemperature   = 0,
    PressureEnthalpy      = 1,
    PressureEntropy       = 2,
    EnthalpyEntropy       = 3,
    PressureQuality       = 4,
    TemperatureQuality    = 5,
    SaturationPressure    = 6,
    SaturationTemperature = 7,
    Assistant             = 8,
};
