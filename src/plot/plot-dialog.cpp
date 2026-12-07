// Created by Vadim on 12.11.2026.

#include "plot/plot-dialog.hpp"

#include "app/input/decimal-spin.hpp"
#include "chart/chart-panel.hpp"
#include "undine/constants.hpp"
#include "undine/if97.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QSignalBlocker>
#include <QStackedWidget>
#include <QTabBar>
#include <QVBoxLayout>
#include <QWidget>

namespace plot {
namespace {
QDoubleSpinBox* make_spin(QWidget* parent) {
    auto* spin = new window::DecimalSpin(parent);
    spin->setKeyboardTracking(false);
    spin->setButtonSymbols(QAbstractSpinBox::NoButtons);
    spin->setMinimumWidth(108);
    return spin;
}

void window_for(const Axis& axis, double& lo, double& hi) {
    if (axis.quantity == units::Quantity::Pressure) {
        lo = std::max(axis.si_min, axis.si / 4.0);
        hi = std::min(axis.si_max, std::max(axis.si * 4.0, axis.si + 1.0e6));
    }
    else if (axis.quantity == units::Quantity::Temperature) {
        lo = std::max(axis.si_min, axis.si - 100.0);
        hi = std::min(axis.si_max, axis.si + 100.0);
    }
    else if (axis.quantity == units::Quantity::Enthalpy || axis.quantity == units::Quantity::Energy) {
        lo = std::max(axis.si_min, axis.si - 5.0e5);
        hi = std::min(axis.si_max, axis.si + 5.0e5);
    }
    else if (axis.quantity == units::Quantity::Entropy || axis.quantity == units::Quantity::HeatCapacity) {
        lo = std::max(axis.si_min, axis.si - 1.5e3);
        hi = std::min(axis.si_max, axis.si + 1.5e3);
    }
    else {
        lo = axis.si_min;
        hi = axis.si_max;
    }
    if (!(hi > lo)) {
        lo = axis.si_min;
        hi = axis.si_max;
    }
}

QString short_title(const Axis& axis) {
    const char* label = units::label(axis.quantity, axis.unit);
    if (label == nullptr || label[0] == '\0') {
        return QString::fromUtf8(axis.symbol);
    }
    return QString::fromUtf8(axis.symbol) + QStringLiteral(", ") + QString::fromUtf8(label);
}

QLabel* caption(const QString& text, QWidget* parent) {
    auto* label = new QLabel(text, parent);
    label->setFixedWidth(88);
    label->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    return label;
}

bool cap_pressure(QueryMode mode) noexcept {
    return mode == QueryMode::PressureQuality || mode == QueryMode::SaturationPressure;
}

bool cap_temperature(QueryMode mode) noexcept {
    return mode == QueryMode::TemperatureQuality || mode == QueryMode::SaturationTemperature;
}

Axis axis_of(const char* symbol, const char* name, units::Quantity quantity, bool cap) {
    Axis axis;
    axis.symbol   = symbol;
    axis.name     = name;
    axis.quantity = quantity;
    axis.unit     = 0;
    axis.si       = std::numeric_limits<double>::quiet_NaN();
    units::limits(quantity, axis.si_min, axis.si_max);
    if (cap && quantity == units::Quantity::Pressure) {
        axis.si_max = std::min(axis.si_max, undine::CRITICAL_PRESSURE);
    }
    if (cap && quantity == units::Quantity::Temperature) {
        axis.si_max = std::min(axis.si_max, undine::CRITICAL_TEMPERATURE);
    }
    return axis;
}

Setup setup_for(QueryMode mode) {
    Setup setup;
    setup.mode = mode;
    const bool pressure    = cap_pressure(mode);
    const bool temperature = cap_temperature(mode);
    switch (mode) {
        case QueryMode::PressureTemperature:
            setup.pair   = true;
            setup.first  = axis_of("P", "Давление", units::Quantity::Pressure, false);
            setup.second = axis_of("T", "Температура", units::Quantity::Temperature, false);
            break;
        case QueryMode::PressureEnthalpy:
            setup.pair   = true;
            setup.first  = axis_of("P", "Давление", units::Quantity::Pressure, false);
            setup.second = axis_of("h", "Удельная энтальпия", units::Quantity::Enthalpy, false);
            break;
        case QueryMode::PressureEntropy:
            setup.pair   = true;
            setup.first  = axis_of("P", "Давление", units::Quantity::Pressure, false);
            setup.second = axis_of("s", "Удельная энтропия", units::Quantity::Entropy, false);
            break;
        case QueryMode::EnthalpyEntropy:
            setup.pair   = true;
            setup.first  = axis_of("h", "Удельная энтальпия", units::Quantity::Enthalpy, false);
            setup.second = axis_of("s", "Удельная энтропия", units::Quantity::Entropy, false);
            break;
        case QueryMode::PressureQuality:
            setup.pair   = true;
            setup.first  = axis_of("P", "Давление", units::Quantity::Pressure, pressure);
            setup.second = axis_of("x", "Паросодержание", units::Quantity::Quality, false);
            break;
        case QueryMode::TemperatureQuality:
            setup.pair   = true;
            setup.first  = axis_of("T", "Температура", units::Quantity::Temperature, temperature);
            setup.second = axis_of("x", "Паросодержание", units::Quantity::Quality, false);
            break;
        case QueryMode::SaturationPressure:
            setup.pair       = false;
            setup.saturation = true;
            setup.first      = axis_of("P", "Давление", units::Quantity::Pressure, pressure);
            break;
        case QueryMode::SaturationTemperature:
            setup.pair       = false;
            setup.saturation = true;
            setup.first      = axis_of("T", "Температура", units::Quantity::Temperature, temperature);
            break;
        case QueryMode::Assistant:
            break;
    }
    return setup;
}

void centers(QueryMode mode, double& first, double& second) {
    const undine::State water = undine::if97::at(0.1e6, 298.15);
    first                     = 0.1e6;
    second                    = 298.15;
    switch (mode) {
        case QueryMode::PressureTemperature:
            break;
        case QueryMode::PressureEnthalpy:
            second = water.enthalpy();
            break;
        case QueryMode::PressureEntropy:
            second = water.entropy();
            break;
        case QueryMode::EnthalpyEntropy:
            first  = water.enthalpy();
            second = water.entropy();
            break;
        case QueryMode::PressureQuality:
            second = 0.0;
            break;
        case QueryMode::TemperatureQuality:
            second = 0.0;
            break;
        case QueryMode::SaturationPressure:
            break;
        case QueryMode::SaturationTemperature:
            first = 373.15;
            break;
        case QueryMode::Assistant:
            break;
    }
}

void seed_span(const Axis& axis, double center, double& minimum, double& maximum) {
    Axis centered = axis;
    centered.si   = center;
    window_for(centered, minimum, maximum);
}
}

void PlotDialog::make_row(ParameterRow& row, const QString& name) {
    row.host = new QWidget(this);
    auto* line = new QHBoxLayout(row.host);
    line->setContentsMargins(0, 0, 0, 0);
    line->setSpacing(8);
    row.variable = new QCheckBox(QStringLiteral("переменный"), row.host);
    row.variable->setObjectName(name);
    row.variable->setChecked(true);
    row.variable->setMinimumWidth(128);
    row.title         = new QLabel(row.host);
    row.title->setMinimumWidth(120);
    row.min_caption   = new QLabel(QStringLiteral("от"), row.host);
    row.max_caption   = new QLabel(QStringLiteral("до"), row.host);
    row.value_caption = new QLabel(QStringLiteral("значение"), row.host);
    row.minimum       = make_spin(row.host);
    row.maximum       = make_spin(row.host);
    row.value         = make_spin(row.host);
    line->addWidget(row.variable);
    line->addWidget(row.title);
    line->addWidget(row.min_caption);
    line->addWidget(row.minimum);
    line->addWidget(row.max_caption);
    line->addWidget(row.maximum);
    line->addWidget(row.value_caption);
    line->addWidget(row.value);
    line->addStretch(1);
}

PlotDialog::PlotDialog(QWidget* parent) : QDialog(parent) {
    setWindowFlags(Qt::Window | Qt::WindowTitleHint | Qt::WindowSystemMenuHint | Qt::WindowCloseButtonHint |
                   Qt::WindowMinMaxButtonsHint);
    setWindowTitle(QStringLiteral("Графики"));
    setModal(false);
    resize(960, 680);

    tabs_ = new QTabBar(this);
    tabs_->setDocumentMode(true);
    tabs_->setExpanding(false);
    tabs_->setDrawBase(false);
    tabs_->setUsesScrollButtons(true);
    const QString labels[] = {QStringLiteral("P, T"),     QStringLiteral("P, h"),     QStringLiteral("P, s"),
                              QStringLiteral("h, s"),     QStringLiteral("P, x"),     QStringLiteral("T, x"),
                              QStringLiteral("насыщ. P"), QStringLiteral("насыщ. T")};
    const QString tips[]   = {QStringLiteral("Давление и температура"),
                              QStringLiteral("Давление и энтальпия"),
                              QStringLiteral("Давление и энтропия"),
                              QStringLiteral("Энтальпия и энтропия"),
                              QStringLiteral("Давление и паросодержание"),
                              QStringLiteral("Температура и паросодержание"),
                              QStringLiteral("Насыщение по давлению"),
                              QStringLiteral("Насыщение по температуре")};
    for (int index = 0; index < MODE_COUNT; ++index) {
        const int tab = tabs_->addTab(labels[index]);
        tabs_->setTabToolTip(tab, tips[index]);
    }

    make_row(first_, QStringLiteral("plotVary0"));
    make_row(second_, QStringLiteral("plotVary1"));

    property_ = new QComboBox(this);
    unit_     = new QComboBox(this);
    unit_->setMinimumWidth(120);
    auto* build = new QPushButton(QStringLiteral("Построить"), this);
    build->setObjectName(QStringLiteral("plotBuild"));
    build->setMinimumWidth(128);
    build->setMinimumHeight(32);
    status_ = new QLabel(QStringLiteral("Задайте пределы и постройте график."), this);
    status_->setWordWrap(true);
    chart_ = new ChartPanel(this);
    stack_ = new QStackedWidget(this);
    stack_->addWidget(chart_);

    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(12, 12, 12, 12);
    root->setSpacing(8);
    root->addWidget(tabs_);

    auto* property_row = new QHBoxLayout;
    property_row->setSpacing(8);
    property_row->addWidget(caption(QStringLiteral("Свойство"), this));
    property_row->addWidget(property_, 1);
    property_row->addWidget(unit_);
    root->addLayout(property_row);
    root->addWidget(first_.host);
    root->addWidget(second_.host);

    auto* action = new QHBoxLayout;
    action->setSpacing(12);
    action->addStretch(1);
    action->addWidget(build, 0, Qt::AlignVCenter);
    root->addLayout(action);
    root->addWidget(status_);
    root->addWidget(stack_, 1);

    connect(build, &QPushButton::clicked, this, [this] { this->build(); });
    connect(property_, &QComboBox::currentIndexChanged, this, [this](int) { refill_units(); });
    connect(tabs_, &QTabBar::currentChanged, this, [this](int index) {
        if (index < 0 || index >= MODE_COUNT) {
            return;
        }
        select_mode(static_cast<QueryMode>(index));
    });
    connect(first_.variable, &QCheckBox::toggled, this, [this](bool) { guard_variable(first_, second_); });
    connect(second_.variable, &QCheckBox::toggled, this, [this](bool) { guard_variable(second_, first_); });
    select_mode(QueryMode::PressureTemperature);
}

void PlotDialog::fill_properties() {
    if (filled_) {
        return;
    }
    for (int index = 0; index < propertyCount(); ++index) {
        property_->addItem(QString::fromUtf8(propertyName(static_cast<Property>(index))));
    }
    property_->setCurrentIndex(kDensityIndex);
    filled_ = true;
    refill_units();
}

void PlotDialog::refill_units() {
    const int index         = std::clamp(property_->currentIndex(), 0, propertyCount() - 1);
    const Property property = static_cast<Property>(index);
    const int count         = units::count(propertyQuantity(property));
    const QSignalBlocker block(unit_);
    unit_->clear();
    if (count <= 0) {
        unit_->setVisible(false);
        return;
    }
    for (int option = 0; option < count; ++option) {
        unit_->addItem(QString::fromUtf8(units::label(propertyQuantity(property), option)));
    }
    unit_->setCurrentIndex(0);
    unit_->setVisible(true);
}

void PlotDialog::arm(QDoubleSpinBox* spin, const Axis& axis, double si) {
    double unused_min = 0;
    double unused_max = 0;
    double step       = 0;
    int decimals      = 0;
    units::spin_setup(axis.quantity, axis.unit, unused_min, unused_max, decimals, step);
    const double lo   = units::from_si(axis.quantity, axis.unit, axis.si_min);
    const double hi   = units::from_si(axis.quantity, axis.unit, axis.si_max);
    const double low  = std::min(lo, hi);
    const double high = std::max(lo, hi);
    const QSignalBlocker block(spin);
    spin->setDecimals(decimals);
    spin->setRange(low, high > low ? high : low + 1.0);
    spin->setSingleStep(step);
    spin->setValue(std::clamp(units::from_si(axis.quantity, axis.unit, si), spin->minimum(), spin->maximum()));
}

double PlotDialog::read_si(const QDoubleSpinBox* spin, const Axis& axis) const {
    return units::to_si(axis.quantity, axis.unit, spin->value());
}

void PlotDialog::capture() {
    if (!ready_) {
        return;
    }
    TabInput& input       = inputs_[static_cast<std::size_t>(mode_)];
    input.seeded          = true;
    input.first.variable  = first_.variable->isChecked();
    input.first.minimum   = read_si(first_.minimum, setup_.first);
    input.first.maximum   = read_si(first_.maximum, setup_.first);
    input.first.value     = read_si(first_.value, setup_.first);
    if (!setup_.pair) {
        return;
    }
    input.second.variable = second_.variable->isChecked();
    input.second.minimum  = read_si(second_.minimum, setup_.second);
    input.second.maximum  = read_si(second_.maximum, setup_.second);
    input.second.value    = read_si(second_.value, setup_.second);
}

void PlotDialog::select_mode(QueryMode mode) {
    capture();
    fill_properties();
    mode_  = mode;
    setup_ = setup_for(mode);
    TabInput& input = inputs_[static_cast<std::size_t>(mode)];
    if (!input.seeded) {
        double first  = 0;
        double second = 0;
        centers(mode, first, second);
        seed_span(setup_.first, first, input.first.minimum, input.first.maximum);
        input.first.value    = first;
        input.first.variable = true;
        if (setup_.pair) {
            seed_span(setup_.second, second, input.second.minimum, input.second.maximum);
            input.second.value    = second;
            input.second.variable = false;
        }
        input.seeded = true;
    }
    {
        const QSignalBlocker block_first(first_.variable);
        const QSignalBlocker block_second(second_.variable);
        first_.variable->setChecked(!setup_.pair || input.first.variable);
        second_.variable->setChecked(setup_.pair && input.second.variable);
    }
    arm(first_.minimum, setup_.first, input.first.minimum);
    arm(first_.maximum, setup_.first, input.first.maximum);
    arm(first_.value, setup_.first, input.first.value);
    if (setup_.pair) {
        arm(second_.minimum, setup_.second, input.second.minimum);
        arm(second_.maximum, setup_.second, input.second.maximum);
        arm(second_.value, setup_.second, input.second.value);
    }
    ready_ = true;
    show_parameters();
}

void PlotDialog::guard_variable(ParameterRow& changed, ParameterRow& other) {
    if (setup_.pair && !changed.variable->isChecked() && !other.variable->isChecked()) {
        const QSignalBlocker block(other.variable);
        other.variable->setChecked(true);
    }
    show_parameters();
}

void PlotDialog::show_row(ParameterRow& row, const Axis& axis, bool pair) {
    row.title->setText(short_title(axis));
    row.variable->setVisible(pair);
    const bool vary = !pair || row.variable->isChecked();
    row.variable->setText(row.variable->isChecked() ? QStringLiteral("переменный") : QStringLiteral("постоянный"));
    row.min_caption->setVisible(vary);
    row.minimum->setVisible(vary);
    row.max_caption->setVisible(vary);
    row.maximum->setVisible(vary);
    row.value_caption->setVisible(!vary);
    row.value->setVisible(!vary);
}

void PlotDialog::show_parameters() {
    const bool pair = setup_.pair;
    second_.host->setVisible(pair);
    show_row(first_, setup_.first, pair);
    if (pair) {
        show_row(second_, setup_.second, true);
    }
}
}
