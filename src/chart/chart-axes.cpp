// Created by Vadim on 12.11.2026.
// Tick lattice from irbis: interval first, then range. A leftover tiny step on a wide window freezes Qt.

#include "chart/chart-utils.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <QAbstractSeries>
#include <QAreaSeries>
#include <QChart>
#include <QPen>
#include <QLegend>
#include <QLegendMarker>
#include <QLineSeries>
#include <QSignalBlocker>
#include <QValueAxis>

namespace chart_utils {
QString axisLabelFormat(double lo, double hi, double step) {
    const AxisLabel label = axisLabel(lo, hi, step);
    if (label.scientific) {
        // "%.Ne" matches both printf and Qt's localized label matcher. No field width.
        return QStringLiteral("%.") + QString::number(label.precision) + QLatin1Char('e');
    }
    return QLatin1Char('%') + QString::number(label.width) + QLatin1Char('.') +
           QString::number(label.precision) + QLatin1Char('f');
}

namespace {
[[nodiscard]] bool is_guide(const QAbstractSeries* series) {
    return series != nullptr &&
           (series->name() == QLatin1String(kHorGuide) || series->name() == QLatin1String(kVerGuide));
}

void hide_legend(QChart* chart, QAbstractSeries* series) {
    if (chart->legend() == nullptr) {
        return;
    }
    for (QLegendMarker* marker : chart->legend()->markers(series)) {
        marker->setVisible(false);
    }
}

void attach(QChart* chart, QAbstractSeries* series) {
    const auto axes_x = chart->axes(Qt::Horizontal);
    const auto axes_y = chart->axes(Qt::Vertical);
    auto* axis_x      = axes_x.isEmpty() ? nullptr : qobject_cast<QValueAxis*>(axes_x.first());
    auto* axis_y      = axes_y.isEmpty() ? nullptr : qobject_cast<QValueAxis*>(axes_y.first());
    if (axis_x != nullptr && !series->attachedAxes().contains(axis_x)) {
        series->attachAxis(axis_x);
    }
    if (axis_y != nullptr && !series->attachedAxes().contains(axis_y)) {
        series->attachAxis(axis_y);
    }
}

QLineSeries* ensure_guide(QChart* chart, const char* name) {
    for (QAbstractSeries* series : chart->series()) {
        if (series->name() == QLatin1String(name)) {
            return qobject_cast<QLineSeries*>(series);
        }
    }
    auto* series = new QLineSeries;
    series->setName(QString::fromLatin1(name));
    series->setPen(guidePen(currentTheme()));
    series->setPointsVisible(false);
    chart->addSeries(series);
    attach(chart, series);
    hide_legend(chart, series);
    return series;
}

[[nodiscard]] QString label_format(double lo, double hi, double step) {
    return axisLabelFormat(lo, hi, step);
}

[[nodiscard]] double tick_anchor(double lo, double step) noexcept {
    if (!(step > 0.0) || !std::isfinite(step)) {
        return 0.0;
    }
    const double steps = lo / step;
    constexpr double walk_limit = 64.0;
    if (!std::isfinite(steps) || std::abs(steps) > walk_limit) {
        const double index = std::floor(lo / step);
        return std::isfinite(index) ? index * step : lo;
    }
    return 0.0;
}

void apply_dynamic_grid(QValueAxis* axis, double lo, double hi, bool adjust_range) {
    if (axis == nullptr || !std::isfinite(lo) || !std::isfinite(hi) || !(hi > lo)) {
        return;
    }
    if (adjust_range) {
        const double span = hi - lo;
        const double eps  = 1e-12 * std::max(1.0, std::max(span, std::max(std::abs(lo), std::abs(hi))));
        if (std::abs(lo) <= eps) {
            lo = 0.0;
        }
        if (std::abs(hi) <= eps) {
            hi = 0.0;
        }
        if (!(hi > lo)) {
            hi = lo + 1.0;
        }
    }
    double step = niceTickStepIn(lo, hi, kMajorTicks);
    if (!(step > 0.0) || !std::isfinite(step)) {
        step = hi - lo;
    }
    if (adjust_range && hi == 0.0 && lo < 0.0) {
        hi = std::abs(lo) * 16.0 * std::numeric_limits<double>::epsilon();
    }
    const double anchor = tick_anchor(lo, step);
    const QString format = label_format(lo, hi, step);
    if (axis->tickType() != QValueAxis::TicksDynamic) {
        axis->setTickType(QValueAxis::TicksDynamic);
    }
    axis->setTickInterval(step);
    axis->setTickAnchor(anchor);
    axis->setLabelFormat(format);
    axis->setRange(lo, hi);
    if (axis->minorTickCount() != 1) {
        axis->setMinorTickCount(1);
    }
    axis->setGridLineVisible(true);
    axis->setMinorGridLineVisible(true);
}

}

void createAxes(QChart* chart, const QString& title_x, const QString& title_y) {
    auto* axis_x = new QValueAxis(chart);
    auto* axis_y = new QValueAxis(chart);
    axis_x->setTitleText(title_x);
    axis_y->setTitleText(title_y);
    apply_dynamic_grid(axis_x, -1.0, 1.0, true);
    apply_dynamic_grid(axis_y, -1.0, 1.0, true);
    const ChartTheme theme = currentTheme();
    applyAxisTheme(axis_x, theme);
    applyAxisTheme(axis_y, theme);
    chart->addAxis(axis_x, Qt::AlignBottom);
    chart->addAxis(axis_y, Qt::AlignLeft);
}

void applyViewerGrid(QValueAxis* axis, double lo, double hi) {
    apply_dynamic_grid(axis, lo, hi, false);
}

void applyViewerGrid(QChart* chart) {
    if (chart == nullptr) {
        return;
    }
    const auto axes_x = chart->axes(Qt::Horizontal);
    const auto axes_y = chart->axes(Qt::Vertical);
    if (!axes_x.isEmpty()) {
        if (auto* axis = qobject_cast<QValueAxis*>(axes_x.first())) {
            applyViewerGrid(axis, axis->min(), axis->max());
        }
    }
    if (!axes_y.isEmpty()) {
        if (auto* axis = qobject_cast<QValueAxis*>(axes_y.first())) {
            applyViewerGrid(axis, axis->min(), axis->max());
        }
    }
}

void updateOriginGuides(QChart* chart, const Pair& range_x, const Pair& range_y) {
    if (chart == nullptr) {
        return;
    }
    QLineSeries* horizontal = ensure_guide(chart, kHorGuide);
    QLineSeries* vertical   = ensure_guide(chart, kVerGuide);
    horizontal->replace(QList<QPointF>{{range_x.first, 0.0}, {range_x.second, 0.0}});
    vertical->replace(QList<QPointF>{{0.0, range_y.first}, {0.0, range_y.second}});
    const QPen pen = guidePen(currentTheme());
    horizontal->setPen(pen);
    vertical->setPen(pen);
    attach(chart, horizontal);
    attach(chart, vertical);
    hide_legend(chart, horizontal);
    hide_legend(chart, vertical);
}

void discardSeries(QChart* chart, QAbstractSeries* series) {
    if (series == nullptr) {
        return;
    }
    QLineSeries* upper = nullptr;
    QLineSeries* lower = nullptr;
    if (auto* area = qobject_cast<QAreaSeries*>(series)) {
        upper = area->upperSeries();
        lower = area->lowerSeries();
    }
    if (chart != nullptr) {
        chart->removeSeries(series);
    }
    delete series;
    delete upper;
    delete lower;
}

void removeDataSeries(QChart* chart) {
    if (chart == nullptr) {
        return;
    }
    const auto snapshot = chart->series();
    for (QAbstractSeries* series : snapshot) {
        if (is_guide(series)) {
            continue;
        }
        discardSeries(chart, series);
    }
}

void raiseGuides(QChart* chart) {
    if (chart == nullptr) {
        return;
    }
    QLineSeries* guides[2] = {nullptr, nullptr};
    for (QAbstractSeries* series : chart->series()) {
        if (series->name() == QLatin1String(kHorGuide)) {
            guides[0] = qobject_cast<QLineSeries*>(series);
        }
        else if (series->name() == QLatin1String(kVerGuide)) {
            guides[1] = qobject_cast<QLineSeries*>(series);
        }
    }
    for (QLineSeries* series : guides) {
        if (series == nullptr) {
            continue;
        }
        const QPen pen = series->pen();
        chart->removeSeries(series);
        chart->addSeries(series);
        series->setPen(pen);
        attach(chart, series);
        hide_legend(chart, series);
    }
}

void updateAxes(QChart* chart, const Pair& range_x, const Pair& range_y, GridMode mode) {
    if (chart == nullptr) {
        return;
    }
    const auto axes_x = chart->axes(Qt::Horizontal);
    const auto axes_y = chart->axes(Qt::Vertical);
    auto* axis_x      = axes_x.isEmpty() ? nullptr : qobject_cast<QValueAxis*>(axes_x.first());
    auto* axis_y      = axes_y.isEmpty() ? nullptr : qobject_cast<QValueAxis*>(axes_y.first());
    if (axis_x == nullptr || axis_y == nullptr) {
        return;
    }
    {
        const QSignalBlocker block_x(axis_x);
        const QSignalBlocker block_y(axis_y);
        if (mode == GridMode::Viewer) {
            apply_dynamic_grid(axis_x, range_x.first, range_x.second, false);
            apply_dynamic_grid(axis_y, range_y.first, range_y.second, false);
        }
        else {
            apply_dynamic_grid(axis_x, range_x.first, range_x.second, true);
            apply_dynamic_grid(axis_y, range_y.first, range_y.second, true);
        }
        const ChartTheme theme = currentTheme();
        applyAxisTheme(axis_x, theme);
        applyAxisTheme(axis_y, theme);
    }
    updateOriginGuides(chart, {axis_x->min(), axis_x->max()}, {axis_y->min(), axis_y->max()});
    for (QAbstractSeries* series : chart->series()) {
        attach(chart, series);
    }
    chart->update();
}
}
