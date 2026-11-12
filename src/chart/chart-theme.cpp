// Created by Vadim on 12.11.2026.

#include "chart/chart-theme.hpp"

#include <QAbstractAxis>
#include <QAbstractSeries>
#include <QBrush>
#include <QChart>
#include <QChartView>
#include <QLegend>
#include <QLineSeries>
#include <QValueAxis>

namespace chart_utils {
void applyAxisTheme(QValueAxis* axis, const ChartTheme& theme) {
    if (axis == nullptr) {
        return;
    }
    axis->setLabelsColor(theme.text);
    axis->setTitleBrush(QBrush(theme.text));
    axis->setLinePen(QPen(theme.axis_line, 1.0));
    axis->setGridLineColor(theme.grid);
    axis->setMinorGridLineColor(theme.minor_grid);
}

void applyChartTheme(QChart* chart, QChartView* view) {
    if (chart == nullptr) {
        return;
    }
    const ChartTheme theme = currentTheme();
    chart->setBackgroundVisible(true);
    chart->setBackgroundBrush(QBrush(theme.background));
    chart->setPlotAreaBackgroundVisible(true);
    chart->setPlotAreaBackgroundBrush(QBrush(theme.plot));
    chart->setTitleBrush(QBrush(theme.text));
    if (QLegend* legend = chart->legend()) {
        legend->setLabelColor(theme.text);
        legend->setBrush(QBrush(theme.legend_bg));
        legend->setBorderColor(theme.grid);
    }
    for (QAbstractAxis* axis : chart->axes()) {
        if (auto* value = qobject_cast<QValueAxis*>(axis)) {
            applyAxisTheme(value, theme);
        }
    }
    for (QAbstractSeries* series : chart->series()) {
        auto* line = qobject_cast<QLineSeries*>(series);
        if (line != nullptr &&
            (line->name() == QLatin1String("hor-line") || line->name() == QLatin1String("ver-line"))) {
            line->setPen(guidePen(theme));
        }
    }
    if (view != nullptr) {
        view->setBackgroundBrush(QBrush(theme.background));
    }
}
}
