#pragma once
// Created by Vadim on 12.11.2026.
// Line charts adapted from irbis ChartPanel / chart_utils. The control-system viewer is not used here.

#include "chart/chart-theme.hpp"
#include "chart/nice-axis.hpp"

#include <QColor>
#include <QString>
#include <utility>
#include <vector>

class QAbstractSeries;
class QAreaSeries;
class QChart;
class QValueAxis;

namespace chart_utils {
using Pair    = std::pair<double, double>;
using VecPair = std::vector<Pair>;

inline constexpr auto kHorGuide  = "hor-line";
inline constexpr auto kVerGuide  = "ver-line";
inline constexpr int kMajorTicks = 5;

enum class GridMode { Tab, Viewer };

void createAxes(QChart* chart, const QString& title_x, const QString& title_y);
void updateAxes(QChart* chart, const Pair& range_x, const Pair& range_y, GridMode mode = GridMode::Tab);
void updateOriginGuides(QChart* chart, const Pair& range_x, const Pair& range_y);
// QAreaSeries does not own its boundary lines. They are deleted with the series.
void discardSeries(QChart* chart, QAbstractSeries* series);
void removeDataSeries(QChart* chart);

void addLine(QChart* chart, const VecPair& points, const QString& name, std::size_t color, bool legend);
void addLine(QChart* chart, const VecPair& points, const QString& name, const QColor& color, bool legend);
void addMarker(QChart* chart, double x, double y, const QString& name);
// Translucent full-height strip. Empty name stays out of the legend. Y is filled later.
[[nodiscard]] QAreaSeries* addPhaseBand(QChart* chart, const QColor& color, const QString& name);
void raiseGuides(QChart* chart);

[[nodiscard]] QString axisLabelFormat(double lo, double hi, double step);

void applyViewerGrid(QValueAxis* axis, double lo, double hi);
void applyViewerGrid(QChart* chart);
}
