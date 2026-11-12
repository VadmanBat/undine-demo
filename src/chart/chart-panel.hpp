#pragma once
// Created by Vadim on 12.11.2026.

#include "chart/chart-utils.hpp"

#include <QWidget>

class QChart;
class QEvent;

namespace chart_viewer {
class InteractiveChartView;
}

// One QChart for a property curve. Pan, wheel zoom and a rubber-band come from the irbis view.
class ChartPanel : public QWidget {
    QChart* chart_ = nullptr;
    chart_viewer::InteractiveChartView* view_ = nullptr;
    std::size_t color_ = 0;

    void apply_theme();

protected:
    void changeEvent(QEvent* event) override;

public:
    explicit ChartPanel(QWidget* parent = nullptr);

    void setChartTitle(const QString& title);
    void setAxisTitles(const QString& title_x, const QString& title_y);
    void clearCurves();
    // First piece of a curve takes a colour and a legend row. Further pieces share that colour.
    void addCurve(const chart_utils::VecPair& points, const QString& name);
    void addSegment(const chart_utils::VecPair& points);
    void addMarker(double x, double y, const QString& name);
    void fitAxes(double min_x, double max_x, double min_y, double max_y);
};
