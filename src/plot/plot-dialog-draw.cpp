// Created by Vadim on 12.11.2026.

#include "plot/plot-dialog.hpp"

#include "app/table/window-format.hpp"
#include "chart/chart-panel.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>
#include <QApplication>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QLabel>
#include <QLinearGradient>
#include <QCheckBox>
#include <QStackedWidget>
#include <QVector3D>
#include <QSizePolicy>
#include <QWidget>
#include <QtDataVisualization/Q3DCamera>
#include <QtDataVisualization/Q3DSurface>
#include <QtDataVisualization/Q3DTheme>
#include <QtDataVisualization/QSurface3DSeries>
#include <QtDataVisualization/QSurfaceDataProxy>
#include <QtDataVisualization/QValue3DAxis>

namespace plot {
namespace {
double ordered_min(double left, double right) noexcept {
    return left <= right ? left : right;
}

double ordered_max(double left, double right) noexcept {
    return left >= right ? left : right;
}

// A phase jump (liquid density near 1000, vapor near 0) would otherwise pin the
// whole surface to the ceiling of a 0…max axis, so it looks like a painted plane.
struct HeightWindow {
    float lo     = 0;
    float hi     = 1;
    bool pinned  = false;
};

HeightWindow height_window(const std::vector<double>& samples) {
    HeightWindow window;
    std::vector<float> values;
    values.reserve(samples.size());
    for (double sample : samples) {
        if (std::isfinite(sample)) {
            values.push_back(static_cast<float>(sample));
        }
    }
    if (values.empty()) {
        return window;
    }
    std::sort(values.begin(), values.end());
    window.lo = values.front();
    window.hi = values.back();
    if (values.size() < 8 || !(window.hi > window.lo)) {
        return window;
    }
    const float low_quarter  = values[values.size() / 4];
    const float high_quarter = values[(values.size() * 3) / 4];
    const float bulk         = high_quarter - low_quarter;
    const float full         = window.hi - window.lo;
    if (!(bulk > 0.0f) || !(full > bulk * 8.0f)) {
        return window;
    }
    const float lo = std::max(window.lo, low_quarter - bulk);
    const float hi = std::min(window.hi, high_quarter + bulk);
    if (!(hi > lo)) {
        return window;
    }
    window.pinned = lo > window.lo || hi < window.hi;
    window.lo     = lo;
    window.hi     = hi;
    return window;
}

void set_axis_span(QValue3DAxis* axis, float lo, float hi) {
    if (!(hi > lo)) {
        hi = lo + 1.0f;
    }
    axis->setRange(std::min(lo, axis->min()), std::max(hi, axis->max()));
    axis->setRange(lo, hi);
}

struct ValueSpan {
    double lo  = 0;
    double hi  = 1;
    bool any   = false;
};

void include_value(ValueSpan& span, double value) noexcept {
    if (!std::isfinite(value)) {
        return;
    }
    if (!span.any) {
        span.lo  = value;
        span.hi  = value;
        span.any = true;
        return;
    }
    span.lo = std::min(span.lo, value);
    span.hi = std::max(span.hi, value);
}

ValueSpan y_inside(const LinePlot& plot, double x0, double x1) {
    ValueSpan span;
    for (const Curve& curve : plot.curves) {
        for (const std::pair<double, double>& point : curve.points) {
            if (point.first >= x0 && point.first <= x1) {
                include_value(span, point.second);
            }
        }
    }
    for (const Marker& marker : plot.markers) {
        if (marker.x >= x0 && marker.x <= x1) {
            include_value(span, marker.y);
        }
    }
    if (!span.any) {
        return span;
    }
    const double height = span.hi - span.lo;
    const double pad    = height > 0.0 ? 0.06 * height : std::max(1e-9, std::abs(span.lo) * 0.05);
    span.lo -= pad;
    span.hi += pad;
    return span;
}

void tune_axis(QValue3DAxis* axis, const QString& title, float lo, float hi) {
    const double lo_d = static_cast<double>(lo);
    const double hi_d = static_cast<double>(hi);
    const double span = hi_d - lo_d;
    const double step = span > 0.0 ? span / 4.0 : 1.0;
    axis->setTitle(title);
    axis->setTitleVisible(true);
    axis->setLabelFormat(chart_utils::axisLabelFormat(lo_d, hi_d, step));
    axis->setSegmentCount(4);
    axis->setSubSegmentCount(1);
    axis->setLabelAutoRotation(25.0f);
    set_axis_span(axis, lo, hi);
}

std::vector<ChartPanel::PhaseBand> phase_bands(const LinePlot& plot) {
    std::vector<ChartPanel::PhaseBand> bands;
    bands.reserve(plot.phases.size());
    bool shown[5] = {};
    for (const PhaseSpan& span : plot.phases) {
        const int index = static_cast<int>(span.phase);
        if (span.phase == undine::Phase::OutOfRange || index < 0 || index >= 5 || !(span.x1 > span.x0)) {
            continue;
        }
        ChartPanel::PhaseBand band;
        band.x0    = span.x0;
        band.x1    = span.x1;
        band.color = window::phase_color(span.phase);
        if (!shown[index]) {
            band.name    = window::phase_name(span.phase);
            shown[index] = true;
        }
        bands.push_back(std::move(band));
    }
    return bands;
}
}

void PlotDialog::ensure_surface() {
    if (surface_ != nullptr) {
        return;
    }
    surface_ = new Q3DSurface;
    surface_->setShadowQuality(QAbstract3DGraph::ShadowQualityNone);
    surface_->setSelectionMode(QAbstract3DGraph::SelectionItem);
    Q3DTheme* theme = surface_->activeTheme();
    theme->setType(Q3DTheme::ThemeUserDefined);
    theme->setBackgroundEnabled(false);
    theme->setBackgroundColor(QColor(QStringLiteral("#121820")));
    theme->setWindowColor(QColor(QStringLiteral("#1c2633")));
    theme->setLabelTextColor(QColor(QStringLiteral("#e7eef6")));
    theme->setLabelBackgroundColor(QColor(28, 38, 51, 190));
    theme->setLabelBackgroundEnabled(true);
    theme->setLabelBorderEnabled(false);
    theme->setGridLineColor(QColor(QStringLiteral("#3c5168")));
    theme->setGridEnabled(true);
    theme->setColorStyle(Q3DTheme::ColorStyleRangeGradient);
    theme->setAmbientLightStrength(0.4f);
    theme->setLightStrength(5.0f);
    // Automatic scaling follows the numeric spans, so MPa next to kelvin collapses one axis.
    surface_->setAspectRatio(1.0);
    surface_->setHorizontalAspectRatio(1.0);
    surface_->scene()->activeCamera()->setCameraPreset(Q3DCamera::CameraPresetIsometricRight);
    QLinearGradient gradient(0, 0, 1, 100);
    gradient.setColorAt(0.0, QColor(QStringLiteral("#3d9eea")));
    gradient.setColorAt(0.5, QColor(QStringLiteral("#d6c07a")));
    gradient.setColorAt(1.0, QColor(QStringLiteral("#e24b4b")));
    theme->setBaseGradients({gradient});
    series_ = new QSurface3DSeries;
    series_->setDrawMode(QSurface3DSeries::DrawSurfaceAndWireframe);
    series_->setFlatShadingEnabled(false);
    series_->setBaseGradient(gradient);
    surface_->addSeries(series_);
    surface_host_ = QWidget::createWindowContainer(surface_, stack_);
    surface_host_->setMinimumSize(320, 240);
    surface_host_->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    surface_host_->setFocusPolicy(Qt::StrongFocus);
    stack_->addWidget(surface_host_);
}

void PlotDialog::draw_line(const LinePlot& plot, double view_x0, double view_x1) {
    chart_->clearCurves();
    chart_->setChartTitle(plot.title);
    chart_->setAxisTitles(plot.title_x, plot.title_y);
    const std::vector<ChartPanel::PhaseBand> bands = phase_bands(plot);
    chart_->setPhaseBands(bands);
    bool opened = false;
    for (const Curve& curve : plot.curves) {
        if (!opened || !curve.name.isEmpty()) {
            if (curve.color.isValid()) {
                chart_->addCurve(curve.points, curve.name, curve.color);
            }
            else {
                chart_->addCurve(curve.points, curve.name);
            }
            opened = true;
        }
        else {
            chart_->addSegment(curve.points);
        }
    }
    for (const Marker& marker : plot.markers) {
        chart_->addMarker(marker.x, marker.y, marker.name);
    }
    if (plot.finite <= 0 || plot.curves.empty()) {
        status_->setText(QStringLiteral("В заданных пределах свойство не определено."));
        stack_->setCurrentWidget(chart_);
        return;
    }
    double x0 = view_x0;
    double x1 = view_x1;
    if (!std::isfinite(x0) || !std::isfinite(x1) || !(x1 > x0)) {
        x0 = plot.x_min;
        x1 = plot.x_max;
    }
    const ValueSpan inside = y_inside(plot, x0, x1);
    if (!inside.any) {
        chart_->fitAxes(x0, x1, plot.y_min, plot.y_max);
        status_->setText(QStringLiteral("В заданных пределах свойство не определено."));
        stack_->setCurrentWidget(chart_);
        return;
    }
    chart_->fitAxes(x0, x1, inside.lo, inside.hi);
    QString text = QStringLiteral("Точек: %1. Пропуски — вне области. Колесо масштабирует, пробел переключает сдвиг, "
                                  "двойной щелчок возвращает окно.")
                       .arg(plot.finite);
    if (!bands.empty()) {
        text += QStringLiteral(" Фон показывает фазу.");
    }
    status_->setText(text);
    stack_->setCurrentWidget(chart_);
}

void PlotDialog::draw_surface(const SurfacePlot& plot) {
    if (plot.finite <= 0 || plot.x.size() < 2 || plot.z.size() < 2) {
        status_->setText(QStringLiteral("В заданных пределах поверхность не определена."));
        stack_->setCurrentWidget(chart_);
        return;
    }
    ensure_surface();
    surface_->setAspectRatio(1.0);
    surface_->setHorizontalAspectRatio(1.0);
    const HeightWindow height = height_window(plot.y);
    const int columns        = static_cast<int>(plot.x.size());
    const int rows           = static_cast<int>(plot.z.size());
    const float x0           = static_cast<float>(plot.x.front());
    const float x1           = static_cast<float>(plot.x.back());
    const float z0           = static_cast<float>(plot.z.front());
    const float z1           = static_cast<float>(plot.z.back());
    tune_axis(surface_->axisX(), plot.title_x, std::min(x0, x1), std::max(x0, x1));
    tune_axis(surface_->axisZ(), plot.title_z, std::min(z0, z1), std::max(z0, z1));
    tune_axis(surface_->axisY(), plot.title_y, height.lo, height.hi);

    auto* array = new QSurfaceDataArray;
    array->reserve(rows);
    for (int row = 0; row < rows; ++row) {
        auto* line = new QSurfaceDataRow(columns);
        for (int column = 0; column < columns; ++column) {
            const double value = plot.y[static_cast<std::size_t>(row * columns + column)];
            const float shown =
                std::isfinite(value) ? std::clamp(static_cast<float>(value), height.lo, height.hi)
                                     : std::numeric_limits<float>::quiet_NaN();
            (*line)[column].setPosition(QVector3D(static_cast<float>(plot.x[static_cast<std::size_t>(column)]), shown,
                                                  static_cast<float>(plot.z[static_cast<std::size_t>(row)])));
        }
        array->append(line);
    }
    series_->dataProxy()->resetArray(array);
    QString text = QStringLiteral("Узлов: %1. Пустые клетки — вне области. Левая кнопка вращает, колесо приближает.")
                       .arg(plot.finite);
    if (height.pinned) {
        text += QStringLiteral(" Высота показывает основной разброс, крайние значения прижаты к границе.");
    }
    status_->setText(text);
    stack_->setCurrentWidget(surface_host_);
}

void PlotDialog::build() {
    if (!ready_) {
        return;
    }
    const int index         = std::clamp(property_->currentIndex(), 0, propertyCount() - 1);
    const Property property = static_cast<Property>(index);
    const int unit          = unit_->isVisible() ? std::max(0, unit_->currentIndex()) : 0;
    const bool vary_first   = !setup_.pair || first_.variable->isChecked();
    const bool vary_second  = setup_.pair && second_.variable->isChecked();
    QApplication::setOverrideCursor(Qt::WaitCursor);
    if (vary_first && vary_second) {
        const double first_min  = ordered_min(read_si(first_.minimum, setup_.first), read_si(first_.maximum, setup_.first));
        const double first_max  = ordered_max(read_si(first_.minimum, setup_.first), read_si(first_.maximum, setup_.first));
        const double second_min = ordered_min(read_si(second_.minimum, setup_.second), read_si(second_.maximum, setup_.second));
        const double second_max = ordered_max(read_si(second_.minimum, setup_.second), read_si(second_.maximum, setup_.second));
        draw_surface(sampleSurface(setup_, property, unit, first_min, first_max, second_min, second_max));
    }
    else {
        const bool moving_first       = vary_first || !setup_.pair;
        const Axis& moving            = moving_first ? setup_.first : setup_.second;
        const ParameterRow& moving_row = moving_first ? first_ : second_;
        const double view_lo = ordered_min(read_si(moving_row.minimum, moving), read_si(moving_row.maximum, moving));
        const double view_hi = ordered_max(read_si(moving_row.minimum, moving), read_si(moving_row.maximum, moving));
        const double fixed    = !setup_.pair ? 0.0
                                           : read_si(moving_first ? second_.value : first_.value,
                                                     moving_first ? setup_.second : setup_.first);
        const double shown_lo = units::from_si(moving.quantity, moving.unit, view_lo);
        const double shown_hi = units::from_si(moving.quantity, moving.unit, view_hi);
        draw_line(sampleLine(setup_, property, unit, moving_first, fixed, view_lo, view_hi),
                  std::min(shown_lo, shown_hi), std::max(shown_lo, shown_hi));
    }
    QApplication::restoreOverrideCursor();
}
}
