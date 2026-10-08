#pragma once
// Created by Vadim on 07.10.2026.

#include <cstdint>

// Combo-box order of the calculator. The numeric values stay the box indexes.
enum class QueryMode : std::uint8_t {
    PressureTemperature   = 0,
    SaturationPressure    = 1,
    SaturationTemperature = 2,
    PressureQuality       = 3,
};
