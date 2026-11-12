// Created by Vadim on 07.10.2026.
#pragma once

#include <cstdint>

// Property tabs are 0…7 in this order. The regions chart is the rightmost tab and is not a value here.
// Assistant stays 8 so existing casts of the property indexes still match; its tab is the last calculation tab when
// models are present.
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
