// Created by Vadim on 12.11.2026.

#include "plot/plot-dialog.hpp"

#include "app/input/decimal-spin.hpp"
#include "chart/chart-panel.hpp"

#include <algorithm>
#include <cmath>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QRadioButton>
#include <QSignalBlocker>
#include <QStackedWidget>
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
    label->setFixedWidth(100);
    label->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    return label;
}

bool near(double left, double right) noexcept {
    const double scale = std::max(1.0, std::max(std::abs(left), std::abs(right)));
    return std::abs(left - right) <= 1e-7 * scale;
}
}

PlotDialog::PlotDialog(QWidget* parent) : QDialog(parent) {
    setWindowTitle(QStringLiteral("График свойства"));
    setModal(false);
    resize(960, 680);

    property_ = new QComboBox(this);
    unit_     = new QComboBox(this);
    unit_->setMinimumWidth(120);
    flat_    = new QRadioButton(QStringLiteral("2D"), this);
    spatial_ = new QRadioButton(QStringLiteral("3D"), this);
    flat_->setChecked(true);
    vary_ = new QComboBox(this);
    vary_->setMinimumWidth(72);
    fixed_label_ = new QLabel(this);
    fixed_       = make_spin(this);
    range_a_     = new QLabel(this);
    range_b_     = new QLabel(this);
    to_a_        = new QLabel(QStringLiteral("до"), this);
    to_b_        = new QLabel(QStringLiteral("до"), this);
    min_a_       = make_spin(this);
    max_a_       = make_spin(this);
    min_b_       = make_spin(this);
    max_b_       = make_spin(this);
    auto* build  = new QPushButton(QStringLiteral("Построить"), this);
    build->setObjectName(QStringLiteral("plotBtn"));
    build->setMinimumWidth(128);
    build->setMinimumHeight(32);
    status_ = new QLabel(QStringLiteral("Задайте окно и постройте график."), this);
    status_->setWordWrap(true);
    chart_ = new ChartPanel(this);
    stack_ = new QStackedWidget(this);
    stack_->addWidget(chart_);

    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(12, 12, 12, 12);
    root->setSpacing(8);

    auto* property_row = new QHBoxLayout;
    property_row->setSpacing(8);
    property_row->addWidget(caption(QStringLiteral("Свойство"), this));
    property_row->addWidget(property_, 1);
    property_row->addWidget(unit_);
    property_row->addSpacing(12);
    property_row->addWidget(flat_);
    property_row->addWidget(spatial_);
    root->addLayout(property_row);

    sweep_row_ = new QWidget(this);
    auto* sweep = new QHBoxLayout(sweep_row_);
    sweep->setContentsMargins(0, 0, 0, 0);
    sweep->setSpacing(8);
    sweep->addWidget(caption(QStringLiteral("Ось"), sweep_row_));
    sweep->addWidget(vary_);
    sweep->addSpacing(8);
    sweep->addWidget(fixed_label_);
    sweep->addWidget(fixed_);
    sweep->addStretch(1);
    root->addWidget(sweep_row_);

    window_box_ = new QWidget(this);
    window_box_->setToolTip(
        QStringLiteral("Начальный масштаб. Кривая посчитана на всём допустимом диапазоне, график можно сдвигать."));
    auto* window = new QHBoxLayout(window_box_);
    window->setContentsMargins(0, 0, 0, 0);
    window->setSpacing(8);
    window->addWidget(caption(QStringLiteral("Окно"), window_box_), 0, Qt::AlignTop);
    auto* grid = new QGridLayout;
    grid->setContentsMargins(0, 0, 0, 0);
    grid->setHorizontalSpacing(8);
    grid->setVerticalSpacing(6);
    grid->addWidget(range_a_, 0, 0);
    grid->addWidget(min_a_, 0, 1);
    grid->addWidget(to_a_, 0, 2);
    grid->addWidget(max_a_, 0, 3);
    grid->addWidget(range_b_, 1, 0);
    grid->addWidget(min_b_, 1, 1);
    grid->addWidget(to_b_, 1, 2);
    grid->addWidget(max_b_, 1, 3);
    grid->setColumnStretch(4, 1);
    window->addLayout(grid, 1);
    root->addWidget(window_box_);

    domain_hint_ = new QLabel(this);
    domain_hint_->setWordWrap(true);
    domain_hint_->setStyleSheet(QStringLiteral("color: #8ea0b5;"));
    auto* action = new QHBoxLayout;
    action->setSpacing(12);
    action->addWidget(domain_hint_, 1);
    action->addWidget(build, 0, Qt::AlignVCenter);
    root->addLayout(action);
    root->addWidget(status_);
    root->addWidget(stack_, 1);

    connect(build, &QPushButton::clicked, this, [this] { this->build(); });
    connect(property_, &QComboBox::currentIndexChanged, this, [this](int) { refill_units(); });
    connect(flat_, &QRadioButton::toggled, this, [this](bool) { show_fields(); });
    connect(spatial_, &QRadioButton::toggled, this, [this](bool) { show_fields(); });
    connect(vary_, &QComboBox::currentIndexChanged, this, [this](int) {
        track_fixed();
        show_fields();
    });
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
    const int index = std::clamp(property_->currentIndex(), 0, propertyCount() - 1);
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
    const double lo = units::from_si(axis.quantity, axis.unit, axis.si_min);
    const double hi = units::from_si(axis.quantity, axis.unit, axis.si_max);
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

void PlotDialog::apply_defaults() {
    {
        const QSignalBlocker block(vary_);
        vary_->clear();
        vary_->addItem(QString::fromUtf8(setup_.first.symbol));
        if (setup_.pair) {
            vary_->addItem(QString::fromUtf8(setup_.second.symbol));
        }
        vary_->setCurrentIndex(0);
    }
    double lo = 0;
    double hi = 0;
    window_for(setup_.first, lo, hi);
    arm(min_a_, setup_.first, lo);
    arm(max_a_, setup_.first, hi);
    if (setup_.pair) {
        window_for(setup_.second, lo, hi);
        arm(min_b_, setup_.second, lo);
        arm(max_b_, setup_.second, hi);
        arm(fixed_, setup_.second, setup_.second.si);
    }
    if (!setup_.pair && spatial_->isChecked()) {
        flat_->setChecked(true);
    }
}

void PlotDialog::track_fixed() {
    if (!ready_ || !setup_.pair) {
        return;
    }
    const Axis& held = vary_->currentIndex() == 0 ? setup_.second : setup_.first;
    arm(fixed_, held, held.si);
}

void PlotDialog::show_fields() {
    const bool spatial    = setup_.pair && spatial_->isChecked();
    const bool vary_first = vary_->currentIndex() <= 0;
    spatial_->setEnabled(setup_.pair);
    spatial_->setToolTip(setup_.pair ? QString() : QStringLiteral("На этой вкладке один параметр — только кривая."));
    sweep_row_->setVisible(setup_.pair && !spatial);
    window_box_->setVisible(true);
    window_box_->setToolTip(spatial ? QStringLiteral("Границы поверхности.")
                                    : QStringLiteral("Начальный масштаб. Кривая посчитана на всём допустимом "
                                                      "диапазоне, график можно сдвигать."));
    const bool show_a = spatial || !setup_.pair || vary_first;
    const bool show_b = setup_.pair && (spatial || !vary_first);
    range_a_->setVisible(show_a);
    to_a_->setVisible(show_a);
    min_a_->setVisible(show_a);
    max_a_->setVisible(show_a);
    range_b_->setVisible(show_b);
    to_b_->setVisible(show_b);
    min_b_->setVisible(show_b);
    max_b_->setVisible(show_b);
    range_a_->setText(short_title(setup_.first));
    if (setup_.pair) {
        range_b_->setText(short_title(setup_.second));
        const Axis& held = vary_first ? setup_.second : setup_.first;
        fixed_label_->setText(QString::fromUtf8(held.symbol) + QStringLiteral(" ="));
    }
    domain_hint_->setText(
        spatial ? QStringLiteral("Поверхность считается в заданном окне.")
                : QStringLiteral("Кривая считается по всему допустимому диапазону. Окно — начальный вид."));
}

void PlotDialog::setSetup(const Setup& setup) {
    fill_properties();
    const bool same = ready_ && setup.mode == setup_.mode && setup.saturation == setup_.saturation &&
                      setup.pair == setup_.pair && setup.first.unit == setup_.first.unit &&
                      (!setup.pair || setup.second.unit == setup_.second.unit);
    if (same) {
        const bool vary_first = vary_->currentIndex() <= 0;
        if (setup.pair && !spatial_->isChecked()) {
            const Axis& held = vary_first ? setup_.second : setup_.first;
            const double typed = read_si(fixed_, held);
            const bool tracking = near(typed, vary_first ? setup_.second.si : setup_.first.si);
            setup_ = setup;
            if (tracking) {
                const Axis& next = vary_first ? setup_.second : setup_.first;
                arm(fixed_, next, next.si);
            }
        }
        else {
            setup_ = setup;
        }
        show_fields();
        return;
    }
    setup_ = setup;
    ready_ = true;
    apply_defaults();
    chart_->clearCurves();
    chart_->setChartTitle(QString());
    status_->setText(QStringLiteral("Задайте окно и постройте график."));
    stack_->setCurrentWidget(chart_);
    show_fields();
}
}
