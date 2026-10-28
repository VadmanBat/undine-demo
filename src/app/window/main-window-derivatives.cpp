// Created by Vadim on 28.10.2026.

#include "app/table/window-format.hpp"
#include "app/window/main-window.hpp"
#include "undine/derivatives.hpp"

#include <cmath>
#include <QHeaderView>
#include <QTableWidget>

namespace {
struct Line {
    const char* name;
    const char* tip;
    const char* unit;
    double undine::Derivatives::* field;
};

constexpr Line LINES[] = {
    {"(∂ρ/∂p)_h", "Производная плотности по давлению при постоянной энтальпии", "кг/(м³·Па)",
     &undine::Derivatives::drho_dp_h},
    {"(∂ρ/∂h)_p", "Производная плотности по энтальпии при постоянном давлении", "кг/(м³·(Дж/кг))",
     &undine::Derivatives::drho_dh_p},
    {"(∂v/∂h)_p", "Производная удельного объёма по энтальпии при постоянном давлении", "м³/Дж",
     &undine::Derivatives::dv_dh_p},
    {"(∂T/∂p)_h", "Производная температуры по давлению при постоянной энтальпии", "К/Па",
     &undine::Derivatives::dT_dp_h},
    {"(∂T/∂h)_p", "Производная температуры по энтальпии при постоянном давлении", "К/(Дж/кг)",
     &undine::Derivatives::dT_dh_p},
    {"(∂s/∂p)_h", "Производная энтропии по давлению при постоянной энтальпии", "Дж/(кг·К·Па)",
     &undine::Derivatives::ds_dp_h},
    {"(∂s/∂h)_p", "Производная энтропии по энтальпии при постоянном давлении", "1/К", &undine::Derivatives::ds_dh_p},
};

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

QString line_tip(const Line& line) {
    return QString::fromUtf8(line.tip) + QStringLiteral(". Независимые переменные — давление и энтальпия.");
}

void put_text(QTableWidget* table, int row, int column, const QString& text, const QString& tip = {}) {
    auto* item = window::text_item(text);
    item->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
    if (!tip.isEmpty()) {
        item->setToolTip(tip);
    }
    table->setItem(row, column, item);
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
    for (int row = 0; row < DERIVATIVE_ROWS; ++row) {
        const QString tip = line_tip(LINES[row]);
        auto* name        = window::text_item(QString::fromUtf8(LINES[row].name));
        name->setTextAlignment(Qt::AlignLeft | Qt::AlignVCenter);
        name->setToolTip(tip);
        results_->setItem(row, 0, name);
        auto* unit = window::text_item(QString::fromUtf8(LINES[row].unit));
        unit->setTextAlignment(Qt::AlignLeft | Qt::AlignVCenter);
        unit->setToolTip(tip);
        results_->setItem(row, unit_column, unit);
    }
}

void MainWindow::refill_derivatives() {
    const undine::Derivatives primary = undine::if97::derivativesAt(saturation_view_ ? saturation_.liquid : state_);
    const undine::Derivatives secondary =
        saturation_view_ ? undine::if97::derivativesAt(saturation_.vapor) : undine::Derivatives{};
    for (int row = 0; row < DERIVATIVE_ROWS; ++row) {
        const Line& line  = LINES[row];
        const QString tip = line_tip(line);
        put_text(results_, row, 1, format_derivative(primary.*line.field), tip);
        if (saturation_view_) {
            put_text(results_, row, 2, format_derivative(secondary.*line.field), tip);
        }
    }
}
