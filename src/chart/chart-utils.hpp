#pragma once
// Created by Vadim on 12.11.2026.
// Line charts adapted from irbis ChartPanel / chart_utils. Complex series, bands and the
// control-system viewer are not used here.

#include "chart/chart-theme.hpp"
#include "chart/nice-axis.hpp"

#include <QString>
#include <utility>
#include <vector>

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
void removeDataSeries(QChart* chart);

void addLine(QChart* chart, const VecPair& points, const QString& name, std::size_t color, bool legend);
void addMarker(QChart* chart, double x, double y, const QString& name);

void applyViewerGrid(QValueAxis* axis, double lo, double hi);
void applyViewerGrid(QChart* chart);
}
