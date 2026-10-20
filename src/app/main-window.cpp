// Created by Vadim on 07.10.2026.

#include "app/main-window.hpp"

#include "ai/explain-panel.hpp"
#include "undine/if97.hpp"
#include "vessel/vessel-view.hpp"

#include <QComboBox>
#include <QDoubleSpinBox>
#include <QOverload>
#include <QSignalBlocker>
#include <QStackedWidget>
#include <QTabBar>

void MainWindow::tune_spin(QDoubleSpinBox* spin, units::Quantity quantity, int unit, double si) {
    double si_min = 0;
    double si_max = 0;
    int decimals  = 0;
    double step   = 0;
    units::spin_setup(quantity, unit, si_min, si_max, decimals, step);
    const double min_shown = units::from_si(quantity, unit, si_min);
    const double max_shown = units::from_si(quantity, unit, si_max);
    QSignalBlocker block(spin);
    spin->setDecimals(decimals);
    spin->setRange(min_shown, max_shown);
    spin->setSingleStep(step);
    spin->setValue(units::from_si(quantity, unit, si));
}

void MainWindow::recompute() {
    if (mode_ == QueryMode::Assistant) {
        return;
    }
    saturation_view_ = mode_ == QueryMode::SaturationPressure || mode_ == QueryMode::SaturationTemperature;
    switch (mode_) {
        case QueryMode::PressureTemperature:
            state_ = undine::if97::at(pressure_pa_, temperature_k_);
            break;
        case QueryMode::PressureEnthalpy:
            state_ = undine::if97::atPressureEnthalpy(pressure_pa_, enthalpy_j_);
            break;
        case QueryMode::PressureEntropy:
            state_ = undine::if97::atPressureEntropy(pressure_pa_, entropy_j_);
            break;
        case QueryMode::EnthalpyEntropy:
            state_ = undine::if97::atEnthalpyEntropy(enthalpy_j_, entropy_j_);
            break;
        case QueryMode::PressureQuality:
            state_ = undine::if97::twoPhase(pressure_pa_, vapor_fraction_);
            break;
        case QueryMode::TemperatureQuality: {
            const undine::Saturation curve = undine::if97::saturationAtTemperature(temperature_k_);
            state_                         = undine::if97::twoPhase(curve.pressure, vapor_fraction_);
            break;
        }
        case QueryMode::SaturationPressure:
            saturation_ = undine::if97::saturationAtPressure(pressure_pa_);
            break;
        case QueryMode::SaturationTemperature:
            saturation_ = undine::if97::saturationAtTemperature(temperature_k_);
            break;
        case QueryMode::Assistant:
            return;
    }
    if (saturation_view_) {
        vessel_->setSaturation(saturation_);
    }
    else {
        vessel_->setState(state_);
    }
    present();
}

void MainWindow::apply_mode() {
    mode_                = static_cast<QueryMode>(tabs_->currentIndex());
    const bool assistant = mode_ == QueryMode::Assistant;
    stack_->setCurrentIndex(assistant ? 1 : 0);
    if (assistant) {
        return;
    }
    const bool show_pressure = mode_ == QueryMode::PressureTemperature || mode_ == QueryMode::PressureEnthalpy ||
                               mode_ == QueryMode::PressureEntropy || mode_ == QueryMode::PressureQuality ||
                               mode_ == QueryMode::SaturationPressure;
    const bool show_temperature = mode_ == QueryMode::PressureTemperature || mode_ == QueryMode::TemperatureQuality ||
                                  mode_ == QueryMode::SaturationTemperature;
    const bool show_enthalpy = mode_ == QueryMode::PressureEnthalpy || mode_ == QueryMode::EnthalpyEntropy;
    const bool show_entropy  = mode_ == QueryMode::PressureEntropy || mode_ == QueryMode::EnthalpyEntropy;
    const bool show_quality  = mode_ == QueryMode::PressureQuality || mode_ == QueryMode::TemperatureQuality;
    pressure_row_->setVisible(show_pressure);
    temperature_row_->setVisible(show_temperature);
    enthalpy_row_->setVisible(show_enthalpy);
    entropy_row_->setVisible(show_entropy);
    quality_row_->setVisible(show_quality);
    recompute();
}

MainWindow::MainWindow(QWidget* parent) : QMainWindow(parent) {
    const undine::State seed = undine::if97::at(pressure_pa_, temperature_k_);
    enthalpy_j_              = seed.enthalpy;
    entropy_j_               = seed.entropy;
    build_ui();
    bind();
    apply_mode();
}

void MainWindow::bind() {
    connect(tabs_, &QTabBar::currentChanged, this, [this](int) { apply_mode(); });
    connect(pressure_, &QDoubleSpinBox::valueChanged, this, [this](double value) {
        pressure_pa_ = units::to_si(units::Quantity::Pressure, pressure_unit_, value);
        recompute();
    });
    connect(temperature_, &QDoubleSpinBox::valueChanged, this, [this](double value) {
        temperature_k_ = units::to_si(units::Quantity::Temperature, temperature_unit_, value);
        recompute();
    });
    connect(enthalpy_, &QDoubleSpinBox::valueChanged, this, [this](double value) {
        enthalpy_j_ = units::to_si(units::Quantity::Enthalpy, enthalpy_unit_, value);
        recompute();
    });
    connect(entropy_, &QDoubleSpinBox::valueChanged, this, [this](double value) {
        entropy_j_ = units::to_si(units::Quantity::Entropy, entropy_unit_, value);
        recompute();
    });
    connect(quality_, &QDoubleSpinBox::valueChanged, this, [this](double value) {
        vapor_fraction_ = units::to_si(units::Quantity::Quality, quality_unit_, value);
        recompute();
    });
    connect(pressure_units_, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int index) {
        if (index < 0) {
            return;
        }
        pressure_unit_ = index;
        tune_spin(pressure_, units::Quantity::Pressure, index, pressure_pa_);
    });
    connect(temperature_units_, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int index) {
        if (index < 0) {
            return;
        }
        temperature_unit_ = index;
        tune_spin(temperature_, units::Quantity::Temperature, index, temperature_k_);
    });
    connect(enthalpy_units_, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int index) {
        if (index < 0) {
            return;
        }
        enthalpy_unit_ = index;
        tune_spin(enthalpy_, units::Quantity::Enthalpy, index, enthalpy_j_);
    });
    connect(entropy_units_, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int index) {
        if (index < 0) {
            return;
        }
        entropy_unit_ = index;
        tune_spin(entropy_, units::Quantity::Entropy, index, entropy_j_);
    });
    connect(quality_units_, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int index) {
        if (index < 0) {
            return;
        }
        quality_unit_ = index;
        tune_spin(quality_, units::Quantity::Quality, index, vapor_fraction_);
    });
}

void MainWindow::startExplain() {
    if (explain_ == nullptr) {
        return;
    }
    explain_->start();
}
