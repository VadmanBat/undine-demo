#pragma once
// Created by Vadim on 12.11.2026.

#include "app/input/query-mode.hpp"
#include "app/input/units.hpp"
#include "undine/phase.hpp"

#include <QColor>
#include <QString>
#include <utility>
#include <vector>

namespace plot {
// Numeric rows of the property table, then the point derivatives and the saturation slopes.
enum class Property : std::uint8_t {
    Pressure,
    Temperature,
    Quality,
    Tension,
    Density,
    Volume,
    Expansivity,
    KappaT,
    KappaS,
    Speed,
    Enthalpy,
    Latent,
    Energy,
    Entropy,
    Cp,
    Cv,
    Gamma,
    JouleThomson,
    Viscosity,
    Conductivity,
    Prandtl,
    DrhoDp,
    DrhoDh,
    DvDp,
    DvDh,
    DTDp,
    DTDh,
    DsDp,
    DsDh,
    DrhoDpU,
    DrhoDu,
    DTDpU,
    DTDu,
    SatTDp,
    SatHDp,
    SatVDp,
    SatHT,
    SatRhoT,
    Count
};

inline constexpr int kDensityIndex = static_cast<int>(Property::Density);

struct Axis {
    const char* symbol = "";
    const char* name   = "";
    units::Quantity quantity = units::Quantity::Plain;
    int unit           = 0;
    double si          = 0;
    double si_min      = 0;
    double si_max      = 0;
};

// Parameters of the calculation tab the graph is built from.
struct Setup {
    QueryMode mode = QueryMode::PressureTemperature;
    bool pair        = true;
    bool saturation  = false;
    Axis first{};
    Axis second{};
};

struct PhaseSpan {
    double x0 = 0;
    double x1 = 0;
    undine::Phase phase = undine::Phase::OutOfRange;
};

struct Curve {
    QString name;
    QColor color;
    std::vector<std::pair<double, double>> points;
};

struct Marker {
    double x = 0;
    double y = 0;
    QString name;
};

struct LinePlot {
    QString title;
    QString title_x;
    QString title_y;
    double x_min = 0;
    double x_max = 1;
    double y_min = 0;
    double y_max = 1;
    int finite   = 0;
    std::vector<Curve> curves;
    std::vector<Marker> markers;
    std::vector<PhaseSpan> phases;
};

// x is the first parameter (columns), z the second (rows), y the property, row-major. NaN is a hole.
struct SurfacePlot {
    QString title;
    QString title_x;
    QString title_z;
    QString title_y;
    double y_min = 0;
    double y_max = 1;
    int finite   = 0;
    std::vector<double> x;
    std::vector<double> z;
    std::vector<double> y;
};

[[nodiscard]] inline int propertyCount() noexcept {
    return static_cast<int>(Property::Count);
}

[[nodiscard]] const char* propertyName(Property property) noexcept;
[[nodiscard]] units::Quantity propertyQuantity(Property property) noexcept;
// Fixed unit text for derivatives. Empty when propertyQuantity supplies the unit.
[[nodiscard]] const char* propertyUnitText(Property property) noexcept;

[[nodiscard]] inline QString axisTitle(const Axis& axis) {
    const char* label = units::label(axis.quantity, axis.unit);
    if (label == nullptr || label[0] == '\0') {
        return QString::fromUtf8(axis.name);
    }
    return QString::fromUtf8(axis.name) + QStringLiteral(", ") + QString::fromUtf8(label);
}

[[nodiscard]] QString propertyTitle(Property property, int unit);
}

namespace undine {
struct State;
}

namespace plot {
[[nodiscard]] double propertyOf(const undine::State& state, Property property);

// vary_first selects which tab parameter moves. The other is fixed_si. Bounds are SI.
[[nodiscard]] LinePlot sampleLine(const Setup& setup, Property property, int property_unit, bool vary_first,
                                  double fixed_si, double vary_min, double vary_max);

[[nodiscard]] SurfacePlot sampleSurface(const Setup& setup, Property property, int property_unit, double first_min,
                                        double first_max, double second_min, double second_max);
}
