// Created by Vadim on 28.10.2026.

#include "app/table/state-value.hpp"
#include "app/table/window-format.hpp"
#include "app/window/main-window.hpp"
#include "undine/if97.hpp"

#include <cmath>
#include <limits>
#include <QHeaderView>
#include <QTableWidget>

namespace {
struct Line {
    const char* name;
    const char* tip;
    const char* unit;
};

constexpr Line LINES[] = {
    {"(∂ρ/∂p)_h", "Производная плотности по давлению при постоянной энтальпии", "кг/(м³·Па)"},
    {"(∂ρ/∂h)_p", "Производная плотности по энтальпии при постоянном давлении", "кг/(м³·(Дж/кг))"},
    {"(∂v/∂p)_h", "Производная удельного объёма по давлению при постоянной энтальпии", "м³/(кг·Па)"},
    {"(∂v/∂h)_p", "Производная удельного объёма по энтальпии при постоянном давлении", "м³/Дж"},
    {"(∂T/∂p)_h", "Производная температуры по давлению при постоянной энтальпии", "К/Па"},
    {"(∂T/∂h)_p", "Производная температуры по энтальпии при постоянном давлении", "К/(Дж/кг)"},
    {"(∂s/∂p)_h", "Производная энтропии по давлению при постоянной энтальпии", "Дж/(кг·К·Па)"},
    {"(∂s/∂h)_p", "Производная энтропии по энтальпии при постоянном давлении", "1/К"},
    {"(∂ρ/∂p)_u", "Производная плотности по давлению при постоянной внутренней энергии", "кг/(м³·Па)"},
    {"(∂ρ/∂u)_p", "Производная плотности по внутренней энергии при постоянном давлении", "кг/(м³·(Дж/кг))"},
    {"(∂T/∂p)_u", "Производная температуры по давлению при постоянной внутренней энергии", "К/Па"},
    {"(∂T/∂u)_p", "Производная температуры по внутренней энергии при постоянном давлении", "К/(Дж/кг)"},
    {"(dT/dp)_нас", "Наклон кривой насыщения", "К/Па"},
    {"(dh/dp)_нас", "Производная энтальпии вдоль кривой насыщения", "Дж/(кг·Па)"},
    {"(dv/dp)_нас", "Производная удельного объёма вдоль кривой насыщения", "м³/(кг·Па)"},
    {"(dh/dT)_нас", "Производная энтальпии по температуре насыщения", "Дж/(кг·К)"},
    {"(dρ/dT)_нас", "Производная плотности по температуре насыщения", "кг/(м³·К)"},
};

double value_of(const undine::State& state, int row) {
    switch (row) {
        case 0:
            return state.drho_dp_h();
        case 1:
            return state.drho_dh_p();
        case 2:
            return state.dv_dp_h();
        case 3:
            return state.dv_dh_p();
        case 4:
            return state.dT_dp_h();
        case 5:
            return state.dT_dh_p();
        case 6:
            return state.ds_dp_h();
        case 7:
            return state.ds_dh_p();
        case 8:
            return state.drho_dp_u();
        case 9:
            return state.drho_du_p();
        case 10:
            return state.dT_dp_u();
        case 11:
            return state.dT_du_p();
        default:
            return 0;
    }
}

double quiet_nan() noexcept {
    return std::numeric_limits<double>::quiet_NaN();
}

double slope_on_curve(const undine::State& state) noexcept {
    const bool mixture = state.phase() == undine::Phase::TwoPhase;
    if (!mixture && !window::on_saturation_branch(state)) {
        return quiet_nan();
    }
    return undine::if97::saturationTemperatureSlope(state.pressure());
}

double saturation_line(const undine::State& state, double slope, int index) noexcept {
    if (!std::isfinite(slope)) {
        return quiet_nan();
    }
    if (index == 0) {
        return slope;
    }
    if (state.phase() != undine::Phase::Liquid && state.phase() != undine::Phase::Vapor) {
        return quiet_nan();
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
            return quiet_nan();
    }
}

QString format_derivative(double value) {
    if (!std::isfinite(value)) {
        return QStringLiteral("—");
    }
    if (value == 0.0) {
        return QStringLiteral("0");
    }
    QString text = QString::number(value, 'g', 6);
    text.replace(QLatin1Char('.'), QLatin1Char(','));
    return text;
}

void put_text(QTableWidget* table, int row, int column, const QString& text, const QString& tip) {
    auto* item = window::text_item(text);
    item->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
    item->setToolTip(tip);
    table->setItem(row, column, item);
}
}

void MainWindow::place_derivative_labels(int first_row) {
    const int unit_column = results_->columnCount() - 1;
    for (int row = 0; row < DERIVATIVE_ROWS; ++row) {
        const QString tip = QString::fromUtf8(LINES[row].tip);
        auto* name        = window::text_item(QString::fromUtf8(LINES[row].name));
        name->setTextAlignment(Qt::AlignLeft | Qt::AlignVCenter);
        name->setToolTip(tip);
        if (row == STATE_DERIVATIVE_ROWS - 1) {
            name->setData(window::GROUP_EDGE, true);
        }
        results_->setItem(first_row + row, 0, name);
        auto* unit = window::text_item(QString::fromUtf8(LINES[row].unit));
        unit->setTextAlignment(Qt::AlignLeft | Qt::AlignVCenter);
        unit->setToolTip(tip);
        results_->setItem(first_row + row, unit_column, unit);
    }
}

void MainWindow::rebuild_derivatives() {
    static_assert(sizeof(LINES) / sizeof(LINES[0]) == DERIVATIVE_ROWS);
    const bool pair = saturation_view_;
    results_->clear();
    results_->setColumnCount(pair ? 4 : 3);
    results_->setRowCount(DERIVATIVE_ROWS);
    if (pair) {
        results_->setHorizontalHeaderLabels({QStringLiteral("Производная"), QStringLiteral("Жидкость"),
                                             QStringLiteral("Пар"), QStringLiteral("Единица")});
    }
    else {
        results_->setHorizontalHeaderLabels(
            {QStringLiteral("Производная"), QStringLiteral("Значение"), QStringLiteral("Единица")});
    }
    auto* header = results_->horizontalHeader();
    header->setSectionResizeMode(0, QHeaderView::Stretch);
    header->setSectionResizeMode(1, QHeaderView::Stretch);
    const int unit_column = pair ? 3 : 2;
    if (pair) {
        header->setSectionResizeMode(2, QHeaderView::Stretch);
        header->setSectionResizeMode(3, QHeaderView::Fixed);
    }
    else {
        header->setSectionResizeMode(2, QHeaderView::Fixed);
    }
    results_->setColumnWidth(unit_column, 196);
    place_derivative_labels(0);
}

void MainWindow::refill_derivatives(int first_row) {
    const undine::State& primary         = saturation_view_ ? saturation_.liquid() : state_;
    const undine::State& secondary       = saturation_.vapor();
    const undine::State primary_slopes   = undine::if97::derivativesAt(primary);
    const undine::State secondary_slopes = saturation_view_ ? undine::if97::derivativesAt(secondary) : undine::State{};
    const double slope =
        saturation_view_ ? undine::if97::saturationTemperatureSlope(saturation_.pressure()) : slope_on_curve(state_);
    for (int row = 0; row < DERIVATIVE_ROWS; ++row) {
        const QString tip = QString::fromUtf8(LINES[row].tip);
        const int line    = row - STATE_DERIVATIVE_ROWS;
        const double primary_value =
            row < STATE_DERIVATIVE_ROWS ? value_of(primary_slopes, row) : saturation_line(primary, slope, line);
        put_text(results_, first_row + row, 1, format_derivative(primary_value), tip);
        if (saturation_view_) {
            const double secondary_value = row < STATE_DERIVATIVE_ROWS ? value_of(secondary_slopes, row)
                                                                       : saturation_line(secondary, slope, line);
            put_text(results_, first_row + row, 2, format_derivative(secondary_value), tip);
        }
    }
}
