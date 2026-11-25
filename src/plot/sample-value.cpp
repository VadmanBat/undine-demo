// Created by Vadim on 12.11.2026.

#include "plot/sample.hpp"

#include "undine/constants.hpp"
#include "undine/fields.hpp"
#include "undine/if97.hpp"

#include <cmath>
#include <limits>

namespace plot {
namespace {
struct Info {
    const char* name;
    units::Quantity quantity;
    const char* unit;
};

constexpr Info INFOS[] = {
    {"Давление", units::Quantity::Pressure, ""},
    {"Температура", units::Quantity::Temperature, ""},
    {"Паросодержание", units::Quantity::Quality, ""},
    {"Поверхностное натяжение", units::Quantity::Tension, ""},
    {"Плотность", units::Quantity::Density, ""},
    {"Удельный объём", units::Quantity::Volume, ""},
    {"Объёмное расширение", units::Quantity::Expansivity, ""},
    {"Изотермическая сжимаемость", units::Quantity::Compressibility, ""},
    {"Изоэнтропийная сжимаемость", units::Quantity::Compressibility, ""},
    {"Скорость звука", units::Quantity::Speed, ""},
    {"Энтальпия", units::Quantity::Enthalpy, ""},
    {"Теплота парообразования", units::Quantity::Enthalpy, ""},
    {"Внутренняя энергия", units::Quantity::Energy, ""},
    {"Энтропия", units::Quantity::Entropy, ""},
    {"Изобарная теплоёмкость", units::Quantity::HeatCapacity, ""},
    {"Изохорная теплоёмкость", units::Quantity::HeatCapacity, ""},
    {"Показатель адиабаты", units::Quantity::Plain, ""},
    {"Коэффициент Джоуля–Томсона", units::Quantity::JouleThomson, ""},
    {"Вязкость", units::Quantity::Viscosity, ""},
    {"Теплопроводность", units::Quantity::Conductivity, ""},
    {"Число Прандтля", units::Quantity::Plain, ""},
    {"(∂ρ/∂p)_h", units::Quantity::Plain, "кг/(м³·Па)"},
    {"(∂ρ/∂h)_p", units::Quantity::Plain, "кг/(м³·(Дж/кг))"},
    {"(∂v/∂p)_h", units::Quantity::Plain, "м³/(кг·Па)"},
    {"(∂v/∂h)_p", units::Quantity::Plain, "м³/Дж"},
    {"(∂T/∂p)_h", units::Quantity::Plain, "К/Па"},
    {"(∂T/∂h)_p", units::Quantity::Plain, "К/(Дж/кг)"},
    {"(∂s/∂p)_h", units::Quantity::Plain, "Дж/(кг·К·Па)"},
    {"(∂s/∂h)_p", units::Quantity::Plain, "1/К"},
    {"(dT/dp)_нас", units::Quantity::Plain, "К/Па"},
    {"(dh/dp)_нас", units::Quantity::Plain, "Дж/(кг·Па)"},
    {"(dv/dp)_нас", units::Quantity::Plain, "м³/(кг·Па)"},
    {"(dh/dT)_нас", units::Quantity::Plain, "Дж/(кг·К)"},
    {"(dρ/dT)_нас", units::Quantity::Plain, "кг/(м³·К)"},
};

static_assert(sizeof(INFOS) / sizeof(INFOS[0]) == static_cast<int>(Property::Count));

double missing() noexcept {
    return std::numeric_limits<double>::quiet_NaN();
}

bool defined_heat(const undine::State& state) noexcept {
    return std::isfinite(state.cp) && state.cp > 0.0;
}

double latent_heat(const undine::State& state) {
    if (state.phase == undine::Phase::OutOfRange || !std::isfinite(state.pressure) ||
        state.pressure > undine::CRITICAL_PRESSURE) {
        return missing();
    }
    const undine::Saturation curve = undine::if97::saturationAtPressure(state.pressure);
    if (curve.liquid.phase == undine::Phase::OutOfRange || curve.vapor.phase == undine::Phase::OutOfRange) {
        return missing();
    }
    return curve.latentHeat();
}

double mixture_transport(const undine::State& state, bool viscosity) {
    const undine::Saturation curve = undine::if97::saturationAtPressure(state.pressure);
    if (curve.liquid.phase == undine::Phase::OutOfRange || curve.vapor.phase == undine::Phase::OutOfRange) {
        return missing();
    }
    return viscosity ? curve.viscosityAtEnthalpy(state.enthalpy) : curve.thermalConductivityAtEnthalpy(state.enthalpy);
}

bool on_saturation_branch(const undine::State& state) noexcept {
    if (state.phase != undine::Phase::Liquid && state.phase != undine::Phase::Vapor) {
        return false;
    }
    const double saturation = undine::if97::saturationTemperature(state.pressure);
    return std::isfinite(saturation) && std::abs(state.temperature - saturation) <= 0.05;
}

double ph_derivative(const undine::State& state, int index) {
    if (!std::isfinite(state.density) || !(state.density > 0.0)) {
        return missing();
    }
    const undine::Properties value{state, undine::if97::derivativesAt(state)};
    switch (index) {
        case 0:
            return value.drho_dp_h;
        case 1:
            return value.drho_dh_p;
        case 2:
            return value.dv_dp_h();
        case 3:
            return value.dv_dh_p();
        case 4:
            return value.dT_dp_h;
        case 5:
            return value.dT_dh_p;
        case 6:
            return value.ds_dp_h();
        case 7:
            return value.ds_dh_p();
        default:
            return missing();
    }
}

double saturation_derivative(const undine::State& state, int index) {
    const bool mixture = state.phase == undine::Phase::TwoPhase;
    if (!mixture && !on_saturation_branch(state)) {
        return missing();
    }
    const double slope = undine::if97::saturationTemperatureSlope(state.pressure);
    if (!std::isfinite(slope)) {
        return missing();
    }
    if (index == 0) {
        return slope;
    }
    if (state.phase != undine::Phase::Liquid && state.phase != undine::Phase::Vapor) {
        return missing();
    }
    switch (index) {
        case 1:
            return state.saturationEnthalpyPressure(slope);
        case 2:
            return state.saturationVolumePressure(slope);
        case 3:
            return state.saturationEnthalpyTemperature(slope);
        case 4:
            return state.saturationDensityTemperature(slope);
        default:
            return missing();
    }
}

double derivative_of(const undine::State& state, Property property) {
    const int index = static_cast<int>(property) - static_cast<int>(Property::DrhoDp);
    if (index < 8) {
        return ph_derivative(state, index);
    }
    return saturation_derivative(state, index - 8);
}
}

const char* propertyName(Property property) noexcept {
    return INFOS[static_cast<int>(property)].name;
}

units::Quantity propertyQuantity(Property property) noexcept {
    return INFOS[static_cast<int>(property)].quantity;
}

const char* propertyUnitText(Property property) noexcept {
    return INFOS[static_cast<int>(property)].unit;
}

QString propertyTitle(Property property, int unit) {
    const QString name = QString::fromUtf8(propertyName(property));
    if (propertyQuantity(property) != units::Quantity::Plain) {
        return name + QStringLiteral(", ") + QString::fromUtf8(units::label(propertyQuantity(property), unit));
    }
    const char* unit_text = propertyUnitText(property);
    if (unit_text != nullptr && unit_text[0] != '\0') {
        return name + QStringLiteral(", ") + QString::fromUtf8(unit_text);
    }
    return name;
}

double propertyOf(const undine::State& state, Property property) {
    if (state.phase == undine::Phase::OutOfRange) {
        return missing();
    }
    if (static_cast<int>(property) >= static_cast<int>(Property::DrhoDp)) {
        return derivative_of(state, property);
    }
    switch (property) {
        case Property::Pressure:
            return state.pressure;
        case Property::Temperature:
            return state.temperature;
        case Property::Quality:
            return state.quality;
        case Property::Tension:
            return state.surface_tension;
        case Property::Density:
            return state.density;
        case Property::Volume:
            return state.density > 0.0 ? state.specificVolume() : missing();
        case Property::Expansivity:
            return defined_heat(state) ? state.expansivity() : missing();
        case Property::KappaT: {
            if (!defined_heat(state)) {
                return missing();
            }
            const double kappa = state.isothermalCompressibility();
            return kappa > 0.0 ? kappa : missing();
        }
        case Property::KappaS:
            return state.isentropicCompressibility();
        case Property::Speed:
            return state.speed_of_sound;
        case Property::Enthalpy:
            return state.enthalpy;
        case Property::Latent:
            return latent_heat(state);
        case Property::Energy:
            return state.density > 0.0 ? state.internalEnergy() : missing();
        case Property::Entropy:
            return state.entropy;
        case Property::Cp:
            return defined_heat(state) ? state.cp : missing();
        case Property::Cv:
            return state.cv;
        case Property::Gamma:
            return defined_heat(state) ? state.gamma() : missing();
        case Property::JouleThomson:
            return defined_heat(state) ? state.jouleThomson() : missing();
        case Property::Viscosity:
            return state.phase == undine::Phase::TwoPhase ? mixture_transport(state, true) : state.viscosity;
        case Property::Conductivity:
            return state.phase == undine::Phase::TwoPhase ? mixture_transport(state, false) : state.thermal_conductivity;
        case Property::Prandtl:
            return defined_heat(state) ? state.prandtl() : missing();
        case Property::Count:
        case Property::DrhoDp:
        case Property::DrhoDh:
        case Property::DvDp:
        case Property::DvDh:
        case Property::DTDp:
        case Property::DTDh:
        case Property::DsDp:
        case Property::DsDh:
        case Property::SatTDp:
        case Property::SatHDp:
        case Property::SatVDp:
        case Property::SatHT:
        case Property::SatRhoT:
            return missing();
    }
    return missing();
}
}
