// Created by Vadim on 12.11.2026.

#include "chart/chart-utils.hpp"

#include <cmath>
#include <QAreaSeries>
#include <QBrush>
#include <QChart>
#include <QLegend>
#include <QLegendMarker>
#include <QLineSeries>
#include <QPen>
#include <QScatterSeries>
#include <QValueAxis>

namespace chart_utils {
namespace {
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

void hide_legend(QChart* chart, QAbstractSeries* series) {
    if (chart->legend() == nullptr) {
        return;
    }
    for (QLegendMarker* marker : chart->legend()->markers(series)) {
        marker->setVisible(false);
    }
}
}

void add_line(QChart* chart, const VecPair& points, const QString& name, const QPen& pen, bool legend) {
    if (chart == nullptr || points.size() < 2) {
        return;
    }
    auto* series = new QLineSeries;
    series->setName(name);
    series->setPen(pen);
    series->setPointsVisible(false);
    QList<QPointF> drawn;
    drawn.reserve(static_cast<int>(points.size()));
    for (const Pair& point : points) {
        drawn.append(QPointF(point.first, point.second));
    }
    series->replace(drawn);
    chart->addSeries(series);
    attach(chart, series);
    if (!legend || name.isEmpty()) {
        hide_legend(chart, series);
    }
}

void addLine(QChart* chart, const VecPair& points, const QString& name, std::size_t color, bool legend) {
    add_line(chart, points, name, penForIndex(color), legend);
}

void addLine(QChart* chart, const VecPair& points, const QString& name, const QColor& color, bool legend) {
    add_line(chart, points, name, QPen(color, 2.0), legend);
}

QAreaSeries* addPhaseBand(QChart* chart, const QColor& color, const QString& name) {
    if (chart == nullptr || !color.isValid()) {
        return nullptr;
    }
    auto* upper = new QLineSeries;
    auto* lower = new QLineSeries;
    upper->append(0.0, 1.0);
    upper->append(1.0, 1.0);
    lower->append(0.0, 0.0);
    lower->append(1.0, 0.0);
    auto* area = new QAreaSeries(upper, lower);
    area->setName(name.isEmpty() ? QStringLiteral("phase-band") : name);
    QColor fill = color;
    fill.setAlpha(100);
    area->setBrush(fill);
    area->setPen(QPen(Qt::NoPen));
    chart->addSeries(area);
    attach(chart, area);
    if (name.isEmpty()) {
        hide_legend(chart, area);
    }
    return area;
}

void addMarker(QChart* chart, double x, double y, const QString& name) {
    if (chart == nullptr || !std::isfinite(x) || !std::isfinite(y)) {
        return;
    }
    auto* series = new QScatterSeries;
    series->setName(name);
    series->setMarkerShape(QScatterSeries::MarkerShapeCircle);
    series->setMarkerSize(11);
    series->setColor(QColor(QStringLiteral("#f4fbff")));
    series->setBorderColor(QColor(QStringLiteral("#12181f")));
    series->append(x, y);
    chart->addSeries(series);
    attach(chart, series);
}
}
