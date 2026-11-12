// Created by Vadim on 07.10.2026.

#include "app/window/main-window.hpp"

#include "ai/chat/explain-panel.hpp"
#include "plot/plot-dialog.hpp"
#include "plot/region-chart.hpp"
#include "undine/constants.hpp"
#include "undine/if97.hpp"
#include "vessel/view/vessel-view.hpp"

#include <algorithm>
#include <cmath>
#include <QAbstractButton>
#include <QButtonGroup>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QLabel>
#include <QOverload>
#include <QSignalBlocker>
#include <QStackedWidget>
#include <QTabBar>
#include <QTableWidget>
#include <QTimer>

namespace {
const QColor COLD(QStringLiteral("#3d9eea"));
const QColor HOT(QStringLiteral("#e24b4b"));
const QColor SATURATION(QStringLiteral("#5ec2b7"));
const QColor SUPERCRITICAL(QStringLiteral("#d6c07a"));
const QColor MUTED(QStringLiteral("#8ea0b5"));

QString comma_number(double value, int decimals) {
    QString text = QString::number(std::abs(value), 'f', decimals);
    while (text.contains(QLatin1Char('.')) && (text.endsWith(QLatin1Char('0')) || text.endsWith(QLatin1Char('.')))) {
        const bool stop = text.endsWith(QLatin1Char('.'));
        text.chop(1);
        if (stop) {
            break;
        }
    }
    return text.replace(QLatin1Char('.'), QLatin1Char(','));
}

QString pressure_amount(double pascal, int unit) {
    const double shown = units::from_si(units::Quantity::Pressure, unit, pascal);
    const double size  = std::abs(shown);
    int decimals       = 2;
    if (size < 10.0) {
        decimals = 3;
    }
    if (size < 1.0) {
        decimals = 4;
    }
    if (size >= 100.0) {
        decimals = 1;
    }
    if (size >= 1000.0) {
        decimals = 0;
    }
    return comma_number(shown, decimals) + QLatin1Char(' ') +
           QString::fromUtf8(units::label(units::Quantity::Pressure, unit));
}

QString temperature_amount(double kelvin, int unit) {
    const double shown = unit == 2 ? kelvin * 1.8 : kelvin;
    const int decimals = std::abs(shown) >= 10.0 ? 1 : 2;
    return comma_number(shown, decimals) + QLatin1Char(' ') +
           QString::fromUtf8(units::label(units::Quantity::Temperature, unit));
}

struct MarginText {
    QString text;
    QColor color;
};

// Psat(Tc) is a fraction of a pascal above Pc, so one hint said saturation and the other above critical.
bool critical_pressure(double pressure) noexcept {
    return std::abs(pressure - undine::CRITICAL_PRESSURE) <= 1.0;
}

bool critical_temperature(double temperature) noexcept {
    return std::abs(temperature - undine::CRITICAL_TEMPERATURE) <= 1.0e-3;
}

bool at_critical(double pressure, double temperature) noexcept {
    return critical_pressure(pressure) && critical_temperature(temperature);
}

MarginText pressure_margin(double pressure, double temperature, int unit) {
    if (at_critical(pressure, temperature)) {
        return {QStringLiteral("критическая точка"), SATURATION};
    }
    const double saturation = undine::if97::saturationPressure(temperature);
    if (!std::isfinite(saturation)) {
        if (temperature > undine::CRITICAL_TEMPERATURE) {
            return {QStringLiteral("выше T<sub>кр</sub>"), SUPERCRITICAL};
        }
        return {QStringLiteral("—"), MUTED};
    }
    const double delta = pressure - saturation;
    if (std::abs(delta) <= std::max(1.0, 1.0e-4 * saturation)) {
        return {QStringLiteral("насыщение"), SATURATION};
    }
    const QString amount = pressure_amount(std::abs(delta), unit);
    if (delta > 0.0) {
        return {QStringLiteral("выше P<sub>нас</sub> на ") + amount, COLD};
    }
    return {QStringLiteral("ниже P<sub>нас</sub> на ") + amount, HOT};
}

MarginText temperature_margin(double pressure, double temperature, int unit) {
    if (at_critical(pressure, temperature)) {
        return {QStringLiteral("критическая точка"), SATURATION};
    }
    const double saturation = undine::if97::saturationTemperature(pressure);
    if (!std::isfinite(saturation)) {
        if (pressure > undine::CRITICAL_PRESSURE) {
            return {QStringLiteral("выше P<sub>кр</sub>"), SUPERCRITICAL};
        }
        return {QStringLiteral("—"), MUTED};
    }
    const double delta = temperature - saturation;
    if (std::abs(delta) <= 0.05) {
        return {QStringLiteral("насыщение"), SATURATION};
    }
    if (delta < 0.0) {
        return {QStringLiteral("недогрев ") + temperature_amount(-delta, unit), COLD};
    }
    return {QStringLiteral("перегрев ") + temperature_amount(delta, unit), HOT};
}

bool two_phase_pressure(QueryMode mode) noexcept {
    return mode == QueryMode::PressureQuality || mode == QueryMode::SaturationPressure;
}

bool two_phase_temperature(QueryMode mode) noexcept {
    return mode == QueryMode::TemperatureQuality || mode == QueryMode::SaturationTemperature;
}

plot::Axis parameter_axis(const char* symbol, const char* name, units::Quantity quantity, int unit, double si,
                          bool cap) {
    plot::Axis axis;
    axis.symbol   = symbol;
    axis.name     = name;
    axis.quantity = quantity;
    axis.unit     = unit;
    axis.si       = si;
    units::limits(quantity, axis.si_min, axis.si_max);
    if (cap && quantity == units::Quantity::Pressure) {
        axis.si_max = std::min(axis.si_max, undine::CRITICAL_PRESSURE);
    }
    if (cap && quantity == units::Quantity::Temperature) {
        axis.si_max = std::min(axis.si_max, undine::CRITICAL_TEMPERATURE);
    }
    return axis;
}

void paint_margin(QLabel* label, const MarginText& margin) {
    label->setText(margin.text);
    QColor wash = margin.color;
    wash.setAlpha(46);
    label->setStyleSheet(QStringLiteral("QLabel {"
                                        " color: %1;"
                                        " background-color: %2;"
                                        " border-radius: 11px;"
                                        " padding: 0px 10px;"
                                        " font-size: 12px;"
                                        "}")
                             .arg(margin.color.name(), wash.name(QColor::HexArgb)));
}
}

void MainWindow::tune_spin(QDoubleSpinBox* spin, units::Quantity quantity, int unit, double si) {
    double si_min = 0;
    double si_max = 0;
    int decimals  = 0;
    double step   = 0;
    units::spin_setup(quantity, unit, si_min, si_max, decimals, step);
    // Wet steam exists only up to the critical point. Single-phase tabs keep the full IF97 range.
    if (quantity == units::Quantity::Pressure && two_phase_pressure(mode_)) {
        si_max = std::min(si_max, undine::CRITICAL_PRESSURE);
    }
    if (quantity == units::Quantity::Temperature && two_phase_temperature(mode_)) {
        si_max = std::min(si_max, undine::CRITICAL_TEMPERATURE);
    }
    const double min_shown = units::from_si(quantity, unit, si_min);
    const double max_shown = units::from_si(quantity, unit, si_max);
    QSignalBlocker block(spin);
    spin->setDecimals(decimals);
    spin->setRange(min_shown, max_shown);
    spin->setSingleStep(step);
    spin->setValue(units::from_si(quantity, unit, si));
}

void MainWindow::hold_quality(bool critical) {
    // At the critical point the two phases are one fluid. x is 0 for the calculation and the field stays closed.
    const double si = critical ? 0.0 : vapor_fraction_;
    tune_spin(quality_, units::Quantity::Quality, quality_unit_, si);
    quality_->setEnabled(!critical);
    quality_units_->setEnabled(!critical);
}

void MainWindow::recompute() {
    if (mode_ == QueryMode::Assistant) {
        return;
    }
    saturation_view_      = mode_ == QueryMode::SaturationPressure || mode_ == QueryMode::SaturationTemperature;
    bool critical_quality = false;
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
            if (critical_pressure(pressure_pa_)) {
                critical_quality = true;
                saturation_      = undine::if97::saturationAtPressure(undine::CRITICAL_PRESSURE);
                state_           = saturation_.liquid;
            }
            else {
                state_ = undine::if97::twoPhase(pressure_pa_, vapor_fraction_);
            }
            break;
        case QueryMode::TemperatureQuality:
            if (critical_temperature(temperature_k_)) {
                critical_quality = true;
                saturation_      = undine::if97::saturationAtPressure(undine::CRITICAL_PRESSURE);
                state_           = saturation_.liquid;
            }
            else {
                double pressure = undine::if97::saturationPressure(temperature_k_);
                // Psat(Tc) sits a fraction of a pascal above Pc, and twoPhase then rejects the point.
                if (std::isfinite(pressure) && pressure > undine::CRITICAL_PRESSURE) {
                    pressure = undine::CRITICAL_PRESSURE;
                }
                state_ = undine::if97::twoPhase(pressure, vapor_fraction_);
            }
            break;
        case QueryMode::SaturationPressure:
            saturation_ = undine::if97::saturationAtPressure(pressure_pa_);
            break;
        case QueryMode::SaturationTemperature:
            saturation_ = undine::if97::saturationAtTemperature(temperature_k_);
            break;
        case QueryMode::Assistant:
            return;
    }
    hold_quality(critical_quality);
    if (saturation_view_ || critical_quality) {
        vessel_->setSaturation(saturation_);
    }
    else {
        vessel_->setState(state_);
    }
    present();
}

void MainWindow::show_margins() {
    double pressure    = pressure_pa_;
    double temperature = temperature_k_;
    if (saturation_view_) {
        pressure    = saturation_.pressure;
        temperature = saturation_.temperature;
    }
    else if (state_.phase != undine::Phase::OutOfRange && std::isfinite(state_.pressure) &&
             std::isfinite(state_.temperature)) {
        pressure    = state_.pressure;
        temperature = state_.temperature;
    }
    paint_margin(pressure_margin_, pressure_margin(pressure, temperature, pressure_unit_));
    paint_margin(temperature_margin_, temperature_margin(pressure, temperature, temperature_unit_));
}

void MainWindow::remember_place() {
    if (region_chart_ == nullptr || mode_ == QueryMode::Assistant) {
        return;
    }
    plot::Place place;
    place.tab = tabs_->tabText(static_cast<int>(mode_));
    if (saturation_view_) {
        place.on_saturation = true;
        place.pressure      = saturation_.pressure;
        place.temperature   = saturation_.temperature;
        place.primary       = saturation_.liquid.region;
        place.secondary     = saturation_.vapor.region;
        place.known         = saturation_.liquid.phase != undine::Phase::OutOfRange && std::isfinite(place.pressure) &&
                      std::isfinite(place.temperature);
    }
    else {
        place.pressure    = state_.pressure;
        place.temperature = state_.temperature;
        place.primary     = state_.region;
        place.known = std::isfinite(place.pressure) && place.pressure > 0.0 && std::isfinite(place.temperature);
    }
    region_chart_->setPlace(place);
}

plot::Setup MainWindow::plot_setup() const {
    plot::Setup setup;
    setup.mode                 = mode_;
    const bool cap_pressure    = two_phase_pressure(mode_);
    const bool cap_temperature = two_phase_temperature(mode_);
    switch (mode_) {
        case QueryMode::PressureTemperature:
            setup.pair   = true;
            setup.first  = parameter_axis("P", "Давление", units::Quantity::Pressure, pressure_unit_, pressure_pa_,
                                          cap_pressure);
            setup.second = parameter_axis("T", "Температура", units::Quantity::Temperature, temperature_unit_,
                                          temperature_k_, cap_temperature);
            break;
        case QueryMode::PressureEnthalpy:
            setup.pair   = true;
            setup.first  = parameter_axis("P", "Давление", units::Quantity::Pressure, pressure_unit_, pressure_pa_,
                                          cap_pressure);
            setup.second = parameter_axis("h", "Удельная энтальпия", units::Quantity::Enthalpy, enthalpy_unit_,
                                          enthalpy_j_, false);
            break;
        case QueryMode::PressureEntropy:
            setup.pair   = true;
            setup.first  = parameter_axis("P", "Давление", units::Quantity::Pressure, pressure_unit_, pressure_pa_,
                                          cap_pressure);
            setup.second = parameter_axis("s", "Удельная энтропия", units::Quantity::Entropy, entropy_unit_, entropy_j_,
                                          false);
            break;
        case QueryMode::EnthalpyEntropy:
            setup.pair   = true;
            setup.first  = parameter_axis("h", "Удельная энтальпия", units::Quantity::Enthalpy, enthalpy_unit_,
                                          enthalpy_j_, false);
            setup.second = parameter_axis("s", "Удельная энтропия", units::Quantity::Entropy, entropy_unit_, entropy_j_,
                                          false);
            break;
        case QueryMode::PressureQuality:
            setup.pair   = true;
            setup.first  = parameter_axis("P", "Давление", units::Quantity::Pressure, pressure_unit_, pressure_pa_,
                                          cap_pressure);
            setup.second = parameter_axis("x", "Паросодержание", units::Quantity::Quality, quality_unit_,
                                          vapor_fraction_, false);
            break;
        case QueryMode::TemperatureQuality:
            setup.pair   = true;
            setup.first  = parameter_axis("T", "Температура", units::Quantity::Temperature, temperature_unit_,
                                          temperature_k_, cap_temperature);
            setup.second = parameter_axis("x", "Паросодержание", units::Quantity::Quality, quality_unit_,
                                          vapor_fraction_, false);
            break;
        case QueryMode::SaturationPressure:
            setup.pair       = false;
            setup.saturation = true;
            setup.first = parameter_axis("P", "Давление", units::Quantity::Pressure, pressure_unit_, pressure_pa_,
                                         cap_pressure);
            break;
        case QueryMode::SaturationTemperature:
            setup.pair       = false;
            setup.saturation = true;
            setup.first      = parameter_axis("T", "Температура", units::Quantity::Temperature, temperature_unit_,
                                              temperature_k_, cap_temperature);
            break;
        case QueryMode::Assistant:
            setup.pair = false;
            break;
    }
    return setup;
}

void MainWindow::open_plot() {
    if (mode_ == QueryMode::Assistant) {
        return;
    }
    if (plot_dialog_ == nullptr) {
        plot_dialog_ = new plot::PlotDialog(this);
    }
    plot_dialog_->setSetup(plot_setup());
    plot_dialog_->show();
    plot_dialog_->raise();
    plot_dialog_->activateWindow();
}

void MainWindow::sync_plot() {
    if (plot_dialog_ == nullptr || !plot_dialog_->isVisible() || mode_ == QueryMode::Assistant) {
        return;
    }
    plot_dialog_->setSetup(plot_setup());
}

void MainWindow::apply_mode() {
    const int index = tabs_->currentIndex();
    if (index == regions_tab_) {
        stack_->setCurrentWidget(regions_page_);
        QTimer::singleShot(0, regions_, [this] { regions_->resizeRowsToContents(); });
        return;
    }
    if (explain_ != nullptr && index == static_cast<int>(QueryMode::Assistant)) {
        mode_ = QueryMode::Assistant;
        stack_->setCurrentWidget(explain_);
        return;
    }
    if (index < 0 || index > static_cast<int>(QueryMode::SaturationTemperature)) {
        return;
    }
    mode_ = static_cast<QueryMode>(index);
    stack_->setCurrentWidget(work_);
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
    load_tab();
    recompute();
}

void MainWindow::store_tab() {
    const int index = static_cast<int>(mode_);
    if (index < 0 || index >= INPUT_COUNT) {
        return;
    }
    TabInput& input   = inputs_[static_cast<std::size_t>(index)];
    input.pressure    = pressure_pa_;
    input.temperature = temperature_k_;
    input.enthalpy    = enthalpy_j_;
    input.entropy     = entropy_j_;
    input.quality     = vapor_fraction_;
}

void MainWindow::load_tab() {
    const int index = static_cast<int>(mode_);
    if (index < 0 || index >= INPUT_COUNT) {
        return;
    }
    const TabInput& input = inputs_[static_cast<std::size_t>(index)];
    pressure_pa_          = input.pressure;
    temperature_k_        = input.temperature;
    enthalpy_j_           = input.enthalpy;
    entropy_j_            = input.entropy;
    vapor_fraction_       = input.quality;
    if (two_phase_pressure(mode_)) {
        pressure_pa_ = std::min(pressure_pa_, undine::CRITICAL_PRESSURE);
    }
    if (two_phase_temperature(mode_)) {
        temperature_k_ = std::min(temperature_k_, undine::CRITICAL_TEMPERATURE);
    }
    store_tab();
    tune_spin(pressure_, units::Quantity::Pressure, pressure_unit_, pressure_pa_);
    tune_spin(temperature_, units::Quantity::Temperature, temperature_unit_, temperature_k_);
    tune_spin(enthalpy_, units::Quantity::Enthalpy, enthalpy_unit_, enthalpy_j_);
    tune_spin(entropy_, units::Quantity::Entropy, entropy_unit_, entropy_j_);
    tune_spin(quality_, units::Quantity::Quality, quality_unit_, vapor_fraction_);
}

MainWindow::MainWindow(QWidget* parent) : QMainWindow(parent) {
    const undine::State seed = undine::if97::at(pressure_pa_, temperature_k_);
    enthalpy_j_              = seed.enthalpy;
    entropy_j_               = seed.entropy;
    TabInput seed_input;
    seed_input.pressure    = pressure_pa_;
    seed_input.temperature = temperature_k_;
    seed_input.enthalpy    = enthalpy_j_;
    seed_input.entropy     = entropy_j_;
    seed_input.quality     = vapor_fraction_;
    inputs_.fill(seed_input);
    build_ui();
    bind();
    apply_mode();
}

void MainWindow::bind() {
    connect(tabs_, &QTabBar::currentChanged, this, [this](int) { apply_mode(); });
    connect(views_, &QButtonGroup::idToggled, this, [this](int id, bool on) {
        if (!on) {
            return;
        }
        table_view_ = static_cast<TableView>(id);
        present();
    });
    connect(pressure_, &QDoubleSpinBox::valueChanged, this, [this](double value) {
        pressure_pa_ = units::to_si(units::Quantity::Pressure, pressure_unit_, value);
        if (two_phase_pressure(mode_)) {
            pressure_pa_ = std::min(pressure_pa_, undine::CRITICAL_PRESSURE);
        }
        store_tab();
        recompute();
    });
    connect(temperature_, &QDoubleSpinBox::valueChanged, this, [this](double value) {
        temperature_k_ = units::to_si(units::Quantity::Temperature, temperature_unit_, value);
        if (two_phase_temperature(mode_)) {
            temperature_k_ = std::min(temperature_k_, undine::CRITICAL_TEMPERATURE);
        }
        store_tab();
        recompute();
    });
    connect(enthalpy_, &QDoubleSpinBox::valueChanged, this, [this](double value) {
        enthalpy_j_ = units::to_si(units::Quantity::Enthalpy, enthalpy_unit_, value);
        store_tab();
        recompute();
    });
    connect(entropy_, &QDoubleSpinBox::valueChanged, this, [this](double value) {
        entropy_j_ = units::to_si(units::Quantity::Entropy, entropy_unit_, value);
        store_tab();
        recompute();
    });
    connect(quality_, &QDoubleSpinBox::valueChanged, this, [this](double value) {
        vapor_fraction_ = units::to_si(units::Quantity::Quality, quality_unit_, value);
        store_tab();
        recompute();
    });
    connect(pressure_units_, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int index) {
        if (index < 0) {
            return;
        }
        pressure_unit_ = index;
        tune_spin(pressure_, units::Quantity::Pressure, index, pressure_pa_);
        show_margins();
        sync_plot();
    });
    connect(temperature_units_, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int index) {
        if (index < 0) {
            return;
        }
        temperature_unit_ = index;
        tune_spin(temperature_, units::Quantity::Temperature, index, temperature_k_);
        show_margins();
        sync_plot();
    });
    connect(enthalpy_units_, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int index) {
        if (index < 0) {
            return;
        }
        enthalpy_unit_ = index;
        tune_spin(enthalpy_, units::Quantity::Enthalpy, index, enthalpy_j_);
        sync_plot();
    });
    connect(entropy_units_, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int index) {
        if (index < 0) {
            return;
        }
        entropy_unit_ = index;
        tune_spin(entropy_, units::Quantity::Entropy, index, entropy_j_);
        sync_plot();
    });
    connect(quality_units_, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int index) {
        if (index < 0) {
            return;
        }
        quality_unit_ = index;
        tune_spin(quality_, units::Quantity::Quality, index, vapor_fraction_);
        sync_plot();
    });
}

void MainWindow::startExplain() {
    if (explain_ == nullptr) {
        return;
    }
    explain_->start();
}
