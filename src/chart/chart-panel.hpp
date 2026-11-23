#pragma once
// Created by Vadim on 12.11.2026.

#include "chart/chart-utils.hpp"

#include <QColor>
#include <QString>
#include <QWidget>
#include <vector>

class QAreaSeries;
class QChart;
class QEvent;

namespace chart_viewer {
class InteractiveChartView;
}

// One QChart for a property curve. Pan, wheel zoom and a rubber-band come from the irbis view.
class ChartPanel : public QWidget {
    struct Band {
        double x0 = 0;
        double x1 = 0;
        QAreaSeries* series = nullptr;
    };

    QChart* chart_ = nullptr;
    chart_viewer::InteractiveChartView* view_ = nullptr;
    std::size_t color_ = 0;
    QColor pinned_{};
    bool pinned_color_ = false;
    bool placing_      = false;
    std::vector<Band> bands_;

    void apply_theme();
    void release_bands();
    void place_bands();

protected:
    void changeEvent(QEvent* event) override;

public:
    explicit ChartPanel(QWidget* parent = nullptr);
    ~ChartPanel() override;

    struct PhaseBand {
        double x0 = 0;
        double x1 = 0;
        QColor color;
        QString name;
    };

    void setChartTitle(const QString& title);
    void setAxisTitles(const QString& title_x, const QString& title_y);
    void clearCurves();
    // Vertical strips behind the curve. The same phase keeps one legend row.
    void setPhaseBands(const std::vector<PhaseBand>& bands);
    // First piece of a curve takes a colour and a legend row. Further pieces share that colour.
    void addCurve(const chart_utils::VecPair& points, const QString& name);
    void addCurve(const chart_utils::VecPair& points, const QString& name, const QColor& color);
    void addSegment(const chart_utils::VecPair& points);
    void addMarker(double x, double y, const QString& name);
    void fitAxes(double min_x, double max_x, double min_y, double max_y);
};
