// Created by Vadim on 07.10.2026.

#include "app/main-window.hpp"

#include "undine/if97.hpp"
#include "vessel/vessel-view.hpp"

#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFormLayout>

namespace {
double dial_or_node(bool nearest_mode, bool inside, double dial, double node) {
    return nearest_mode && inside ? node : dial;
}
}

QueryMode MainWindow::mode() const {
    return static_cast<QueryMode>(mode_->currentIndex());
}

void MainWindow::recompute() {
    const QueryMode selected = mode();
    const bool nearest_mode  = nearest_->isChecked();
    const double pressure    = pressure_->value() * 1e6;
    const double temperature = temperature_->value() + 273.15;
    const double quality     = quality_->value();
    vessel_->setPoint(selected, pressure, temperature, quality);

    switch (selected) {
        case QueryMode::PressureTemperature: {
            const bool inside = tables_.contains(pressure, temperature);
            const undine::State cache =
                nearest_mode ? tables_.nearest(pressure, temperature) : tables_.at(pressure, temperature);
            const double reference_pressure    = dial_or_node(nearest_mode, inside, pressure, cache.pressure);
            const double reference_temperature = dial_or_node(nearest_mode, inside, temperature, cache.temperature);
            const undine::State reference      = undine::if97::at(reference_pressure, reference_temperature);
            fill_state(cache, reference);
            show_status(inside, nearest_mode, pressure, temperature, cache);
            return;
        }
        case QueryMode::SaturationPressure: {
            const undine::Axis& axis = tables_.saturationPressureAxis();
            const bool inside        = pressure >= axis.origin && pressure <= axis.last();
            const undine::Saturation cache =
                nearest_mode ? tables_.nearestSaturationAtPressure(pressure) : tables_.saturationAtPressure(pressure);
            const double reference_pressure    = dial_or_node(nearest_mode, inside, pressure, cache.pressure);
            const undine::Saturation reference = undine::if97::saturationAtPressure(reference_pressure);
            fill_saturation(cache, reference);
            show_status(inside, nearest_mode, pressure, cache.temperature, cache.liquid);
            return;
        }
        case QueryMode::SaturationTemperature: {
            const undine::Axis& axis = tables_.saturationTemperatureAxis();
            const bool inside        = temperature >= axis.origin && temperature <= axis.last();
            const undine::Saturation cache     = nearest_mode ? tables_.nearestSaturationAtTemperature(temperature)
                                                              : tables_.saturationAtTemperature(temperature);
            const double reference_temperature = dial_or_node(nearest_mode, inside, temperature, cache.temperature);
            const undine::Saturation reference = undine::if97::saturationAtTemperature(reference_temperature);
            fill_saturation(cache, reference);
            show_status(inside, nearest_mode, cache.pressure, temperature, cache.liquid);
            return;
        }
        case QueryMode::PressureQuality:
            break;
    }
    const undine::State cache =
        nearest_mode ? tables_.twoPhaseNearest(pressure, quality) : tables_.twoPhase(pressure, quality);
    const bool inside               = cache.phase != undine::Phase::OutOfRange;
    const double reference_pressure = dial_or_node(nearest_mode, inside, pressure, cache.pressure);
    const undine::State reference   = undine::if97::twoPhase(reference_pressure, quality);
    fill_state(cache, reference);
    show_status(inside, nearest_mode, pressure, cache.temperature, cache);
}

void MainWindow::apply_mode() {
    const QueryMode selected = mode();
    form_->setRowVisible(pressure_, selected != QueryMode::SaturationTemperature);
    form_->setRowVisible(temperature_, selected == QueryMode::PressureTemperature ||
                                           selected == QueryMode::SaturationTemperature);
    form_->setRowVisible(quality_, selected == QueryMode::PressureQuality);
    recompute();
}

MainWindow::MainWindow(const undine::SteamTables& tables, QWidget* parent) : QMainWindow(parent), tables_(tables) {
    build_ui();
    connect(mode_, &QComboBox::currentIndexChanged, this, [this](int) { apply_mode(); });
    connect(pressure_, &QDoubleSpinBox::valueChanged, this, [this](double) { recompute(); });
    connect(temperature_, &QDoubleSpinBox::valueChanged, this, [this](double) { recompute(); });
    connect(quality_, &QDoubleSpinBox::valueChanged, this, [this](double) { recompute(); });
    connect(nearest_, &QCheckBox::toggled, this, [this](bool) { recompute(); });
    apply_mode();
}
