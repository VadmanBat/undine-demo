// Created by Vadim on 07.10.2026.

#include "app/input/drop-combo.hpp"
#include "app/table/guarantee.hpp"
#include "app/table/window-format.hpp"
#include "app/window/main-window.hpp"

#include <QComboBox>
#include <QHeaderView>
#include <QOverload>
#include <QTableWidget>

namespace {
struct Line {
    const char* name;
    units::Quantity quantity;
};

constexpr Line LINES[] = {
    {"Фаза", units::Quantity::Plain},
    {"Область IF97", units::Quantity::Plain},
    {"Давление", units::Quantity::Pressure},
    {"Температура", units::Quantity::Temperature},
    {"Плотность", units::Quantity::Density},
    {"Удельный объём", units::Quantity::Volume},
    {"Энтальпия", units::Quantity::Enthalpy},
    {"Энтропия", units::Quantity::Entropy},
    {"Внутренняя энергия", units::Quantity::Energy},
    {"Изобарная теплоёмкость", units::Quantity::HeatCapacity},
    {"Изохорная теплоёмкость", units::Quantity::HeatCapacity},
    {"Скорость звука", units::Quantity::Speed},
    {"Вязкость", units::Quantity::Viscosity},
    {"Теплопроводность", units::Quantity::Conductivity},
    {"Число Прандтля", units::Quantity::Plain},
    {"Паросодержание", units::Quantity::Quality},
    {"Поверхностное натяжение", units::Quantity::Tension},
};

double field_of(const undine::State& state, int row) {
    switch (row) {
        case 2:
            return state.pressure;
        case 3:
            return state.temperature;
        case 4:
            return state.density;
        case 5:
            return state.specificVolume();
        case 6:
            return state.enthalpy;
        case 7:
            return state.entropy;
        case 8:
            return state.internal_energy;
        case 9:
            return state.cp;
        case 10:
            return state.cv;
        case 11:
            return state.speed_of_sound;
        case 12:
            return state.viscosity;
        case 13:
            return state.thermal_conductivity;
        case 14:
            return state.prandtl();
        case 15:
            return state.quality;
        case 16:
            return state.surface_tension;
        default:
            return 0;
    }
}

window::Shown format_field(int row, int unit, double si, const undine::State& state) {
    return window::format_shown(LINES[row].quantity, unit, si, state);
}

void put_text(QTableWidget* table, int row, int column, const QString& text, const QColor& color = {},
              const QString& tip = {}) {
    auto* item = window::text_item(text);
    item->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
    if (color.isValid()) {
        item->setForeground(color);
    }
    if (!tip.isEmpty()) {
        item->setToolTip(tip);
    }
    table->setItem(row, column, item);
}
}

void MainWindow::present() {
    const int columns = saturation_view_ ? 4 : 3;
    const int rows    = derivatives_view_ ? DERIVATIVE_ROWS : RESULT_ROWS;
    if (results_->columnCount() != columns || results_->rowCount() != rows) {
        rebuild_table();
    }
    refill();
    mark_regions();
    show_margins();
}

void MainWindow::rebuild_table() {
    if (derivatives_view_) {
        rebuild_derivatives();
        return;
    }
    const bool pair = saturation_view_;
    results_->clear();
    results_->setColumnCount(pair ? 4 : 3);
    results_->setRowCount(RESULT_ROWS);
    if (pair) {
        results_->setHorizontalHeaderLabels(
            {QStringLiteral("Свойство"), QStringLiteral("Жидкость"), QStringLiteral("Пар"), QStringLiteral("Единица")});
    }
    else {
        results_->setHorizontalHeaderLabels(
            {QStringLiteral("Свойство"), QStringLiteral("Значение"), QStringLiteral("Единица")});
    }
    auto* header = results_->horizontalHeader();
    header->setSectionResizeMode(0, QHeaderView::Stretch);
    header->setSectionResizeMode(1, QHeaderView::Stretch);
    if (pair) {
        header->setSectionResizeMode(2, QHeaderView::Stretch);
        header->setSectionResizeMode(3, QHeaderView::Fixed);
        results_->setColumnWidth(3, 156);
    }
    else {
        header->setSectionResizeMode(2, QHeaderView::Fixed);
        results_->setColumnWidth(2, 156);
    }
    const int unit_column = pair ? 3 : 2;
    for (int row = 0; row < RESULT_ROWS; ++row) {
        auto* name = window::text_item(QString::fromUtf8(LINES[row].name));
        name->setTextAlignment(Qt::AlignLeft | Qt::AlignVCenter);
        results_->setItem(row, 0, name);
        if (units::count(LINES[row].quantity) == 0) {
            continue;
        }
        auto* box   = new window::DropCombo(results_);
        const int n = units::count(LINES[row].quantity);
        for (int index = 0; index < n; ++index) {
            box->addItem(QString::fromUtf8(units::label(LINES[row].quantity, index)));
        }
        const int saved = shown_unit_[static_cast<std::size_t>(row)];
        box->setCurrentIndex(saved >= 0 && saved < n ? saved : 0);
        auto* unit_item = window::text_item(box->currentText());
        unit_item->setTextAlignment(Qt::AlignLeft | Qt::AlignVCenter);
        results_->setItem(row, unit_column, unit_item);
        results_->setCellWidget(row, unit_column, box);
        connect(box, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this, row, box](int index) {
            if (index < 0) {
                return;
            }
            shown_unit_[static_cast<std::size_t>(row)] = index;
            const int unit_column                      = results_->columnCount() - 1;
            if (QTableWidgetItem* item = results_->item(row, unit_column)) {
                item->setText(box->currentText());
            }
            refill();
        });
    }
}

void MainWindow::refill() {
    if (derivatives_view_) {
        refill_derivatives();
        return;
    }
    const undine::State& primary   = saturation_view_ ? saturation_.liquid : state_;
    const undine::State& secondary = saturation_.vapor;
    for (int row = 0; row < RESULT_ROWS; ++row) {
        const int unit = shown_unit_[static_cast<std::size_t>(row)];
        if (row == 0) {
            put_text(results_, row, 1, window::phase_name(primary.phase), window::phase_color(primary.phase));
            if (saturation_view_) {
                put_text(results_, row, 2, window::phase_name(secondary.phase), window::phase_color(secondary.phase));
            }
            continue;
        }
        if (row == 1) {
            put_text(results_, row, 1, window::region_text(primary.region));
            if (saturation_view_) {
                put_text(results_, row, 2, window::region_text(secondary.region));
            }
            continue;
        }
        const window::Shown primary_text = format_field(row, unit, field_of(primary, row), primary);
        put_text(results_, row, 1, primary_text.text, {}, primary_text.tip);
        if (saturation_view_) {
            const window::Shown secondary_text = format_field(row, unit, field_of(secondary, row), secondary);
            put_text(results_, row, 2, secondary_text.text, {}, secondary_text.tip);
        }
    }
}
