#pragma once
// Created by Vadim on 30.07.2026.
// Adapted from irbis chart_utils (Heckbert nice numbers). irbis is not a dependency.

#include <algorithm>
#include <cmath>
#include <utility>

namespace chart_utils {
// Heckbert "Nice Numbers for Graph Labels" (Graphics Gems, 1990). 1 / 2 / 5 × 10^k.
// round=true → nearest; false → ceiling.
[[nodiscard]] inline double niceNumber(double value, bool round) noexcept {
    if (!std::isfinite(value) || value == 0.0) {
        return 0.0;
    }
    const double ax   = std::abs(value);
    const double exp  = std::floor(std::log10(ax));
    const double base = std::pow(10.0, exp);
    const double f    = ax / base;

    double nf = 10.0;
    if (round) {
        if (f < 1.5) {
            nf = 1.0;
        }
        else if (f < 3.0) {
            nf = 2.0;
        }
        else if (f < 7.0) {
            nf = 5.0;
        }
        else {
            nf = 10.0;
        }
    }
    else if (f <= 1.0) {
        nf = 1.0;
    }
    else if (f <= 2.0) {
        nf = 2.0;
    }
    else if (f <= 5.0) {
        nf = 5.0;
    }
    return nf * base;
}

namespace detail {
[[nodiscard]] inline double snap_tick(double value, double step) noexcept {
    if (!std::isfinite(value)) {
        return 0.0;
    }
    if (std::abs(value) < 1e-12 * std::max(1.0, step)) {
        return 0.0;
    }
    return value;
}

// Drop tiny sign-crossing noise so a positive curve is not drawn from a fake negative edge.
inline void suppress_sign_noise(double& min_v, double& max_v) noexcept {
    if (!std::isfinite(min_v) || !std::isfinite(max_v) || !(max_v > 0.0 && min_v < 0.0)) {
        return;
    }
    constexpr double relative = 0.02;
    constexpr double absolute = 1e-12;
    if (-min_v <= std::max(absolute, relative * max_v)) {
        min_v = 0.0;
    }
    else if (max_v <= std::max(absolute, relative * (-min_v))) {
        max_v = 0.0;
    }
}
}

[[nodiscard]] inline std::pair<double, double> dataAxisRange(double min_v, double max_v,
                                                             bool include_zero = true) noexcept {
    if (!std::isfinite(min_v) || !std::isfinite(max_v)) {
        return {-1.0, 1.0};
    }
    if (include_zero) {
        detail::suppress_sign_noise(min_v, max_v);
    }
    const double data_min = min_v;
    const double data_max = max_v;
    if (include_zero) {
        min_v = std::min(min_v, 0.0);
        max_v = std::max(max_v, 0.0);
    }
    if (!(max_v > min_v)) {
        const double pad = std::max(1.0, std::abs(min_v) * 0.1);
        min_v -= pad;
        max_v += pad;
        if (include_zero) {
            min_v = std::min(min_v, 0.0);
            max_v = std::max(max_v, 0.0);
        }
    }
    if (include_zero && data_min >= 0.0) {
        min_v = 0.0;
    }
    if (include_zero && data_max <= 0.0) {
        max_v = 0.0;
    }
    if (!(max_v > min_v)) {
        max_v = min_v + 1.0;
    }
    return {min_v, max_v};
}

[[nodiscard]] inline std::pair<double, double> paddedAxisRange(double min_v, double max_v,
                                                               bool include_zero = true) noexcept {
    const auto base    = dataAxisRange(min_v, max_v, include_zero);
    const double span  = base.second - base.first;
    const double pad   = 0.02 * span;
    double lo          = base.first;
    double hi          = base.second;
    if (!(include_zero && lo == 0.0)) {
        lo -= pad;
    }
    if (!(include_zero && hi == 0.0)) {
        hi += pad;
    }
    if (include_zero) {
        lo = std::min(lo, 0.0);
        hi = std::max(hi, 0.0);
        if (base.first == 0.0) {
            lo = 0.0;
        }
        if (base.second == 0.0) {
            hi = 0.0;
        }
    }
    if (!(hi > lo)) {
        hi = lo + 1.0;
    }
    return {lo, hi};
}

[[nodiscard]] inline double niceTickStep(double span, int major_ticks = 5) noexcept {
    if (!std::isfinite(span) || !(span > 0.0)) {
        return 1.0;
    }
    const int intervals = major_ticks > 1 ? major_ticks - 1 : 1;
    const double step   = niceNumber(span / static_cast<double>(intervals), true);
    return step > 0.0 ? step : 1.0;
}

[[nodiscard]] inline double finerNiceStep(double step) noexcept {
    if (!std::isfinite(step) || !(step > 0.0)) {
        return 1.0;
    }
    const double exp  = std::floor(std::log10(step));
    const double base = std::pow(10.0, exp);
    const double mant = step / base;
    if (mant > 3.0) {
        return 2.0 * base;
    }
    if (mant > 1.5) {
        return base;
    }
    return 0.5 * base;
}

[[nodiscard]] inline int tickCountInRange(double lo, double hi, double step) noexcept {
    if (!(step > 0.0) || !std::isfinite(step) || !std::isfinite(lo) || !std::isfinite(hi) || !(hi > lo)) {
        return 0;
    }
    const double first = std::ceil(lo / step - 1e-12);
    const double last  = std::floor(hi / step + 1e-12);
    if (last < first) {
        return 0;
    }
    return static_cast<int>(last - first) + 1;
}

[[nodiscard]] inline double niceTickStepIn(double lo, double hi, int major_ticks = 5, int min_ticks = 5) noexcept {
    const double span = hi - lo;
    double step       = niceTickStep(span, major_ticks);
    const double floor_step = span / 12.0;
    while (tickCountInRange(lo, hi, step) < min_ticks && step > floor_step) {
        const double finer = finerNiceStep(step);
        if (!(finer < step) || !(finer > 0.0)) {
            break;
        }
        step = finer;
    }
    return step;
}

[[nodiscard]] inline int labelDecimals(double step) noexcept {
    if (!std::isfinite(step) || !(std::abs(step) > 0.0)) {
        return 0;
    }
    const double ax   = std::abs(step);
    const double exp  = std::floor(std::log10(ax));
    const double mant = ax / std::pow(10.0, exp);
    int digits        = std::max(0, static_cast<int>(-exp));
    if (mant > 2.0000001 && mant < 4.9999999) {
        ++digits;
    }
    return digits > 10 ? 10 : digits;
}

[[nodiscard]] inline int labelFieldWidth(double lo, double hi, double step) noexcept {
    const int decimals = labelDecimals(step);
    const double peak  = std::max(std::abs(lo), std::abs(hi));
    int digits         = 1;
    if (std::isfinite(peak) && peak >= 10.0) {
        digits = static_cast<int>(std::floor(std::log10(peak))) + 1;
    }
    int width = digits + (decimals > 0 ? decimals + 1 : 0);
    if ((std::isfinite(lo) && lo < 0.0) || (std::isfinite(hi) && hi < 0.0)) {
        ++width;
    }
    return width < 1 ? 1 : width;
}

// Fixed digits while the labels stay short. Scientific when the fixed form is a long
// integer (100000 and above) or a string of leading zeros (below 0.001), and only when
// the exponent still leaves the tick step visible.
struct AxisLabel {
    bool scientific = false;
    int precision   = 0;
    int width       = 0;
};

[[nodiscard]] inline int exponent_of(double value) noexcept {
    if (!(value > 0.0) || !std::isfinite(value)) {
        return 0;
    }
    return static_cast<int>(std::floor(std::log10(value)));
}

[[nodiscard]] inline AxisLabel axisLabel(double lo, double hi, double step) noexcept {
    AxisLabel label;
    label.precision = labelDecimals(step);
    label.width     = labelFieldWidth(lo, hi, step);
    const double peak = std::max(std::abs(lo), std::abs(hi));
    if (!(peak > 0.0) || !std::isfinite(peak) || !(step > 0.0) || !std::isfinite(step)) {
        return label;
    }
    const int exp_peak = exponent_of(peak);
    const int exp_step = exponent_of(step);
    const double mant  = step / std::pow(10.0, static_cast<double>(exp_step));
    int significant    = exp_peak - exp_step + 1;
    if (mant > 2.0000001 && mant < 4.9999999) {
        ++significant;
    }
    const bool awkward = exp_peak >= 5 || exp_peak <= -4;
    if (!awkward || significant > 6 || significant < 1) {
        return label;
    }
    if (significant < 2) {
        significant = 2;
    }
    label.scientific = true;
    label.precision  = significant - 1;
    label.width      = 0;
    return label;
}
}
