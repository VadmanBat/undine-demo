// Created by Vadim on 12.11.2026.

#include "plot/plot-dialog.hpp"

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
#include <QRadioButton>
#include <QStackedWidget>
#include <QVector3D>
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
    surface_host_->setFocusPolicy(Qt::StrongFocus);
    stack_->addWidget(surface_host_);
}

void PlotDialog::draw_line(const LinePlot& plot) {
    chart_->clearCurves();
    chart_->setChartTitle(plot.title);
    chart_->setAxisTitles(plot.title_x, plot.title_y);
    bool opened = false;
    for (const Curve& curve : plot.curves) {
        if (!opened || !curve.name.isEmpty()) {
            chart_->addCurve(curve.points, curve.name);
            opened = true;
        }
        else {
            chart_->addSegment(curve.points);
        }
    }
    double y_min = plot.y_min;
    double y_max = plot.y_max;
    for (const Marker& marker : plot.markers) {
        chart_->addMarker(marker.x, marker.y, marker.name);
        y_min = std::min(y_min, marker.y);
        y_max = std::max(y_max, marker.y);
    }
    if (plot.finite <= 0 || plot.curves.empty()) {
        status_->setText(QStringLiteral("В этих границах свойство не определено."));
        stack_->setCurrentWidget(chart_);
        return;
    }
    chart_->fitAxes(plot.x_min, plot.x_max, y_min, y_max);
    status_->setText(QStringLiteral("Точек: %1. Пропуски — вне области. Колесо масштабирует, двойной щелчок "
                                    "возвращает вид, пробел переключает сдвиг.")
                         .arg(plot.finite));
    stack_->setCurrentWidget(chart_);
}

void PlotDialog::draw_surface(const SurfacePlot& plot) {
    if (plot.finite <= 0 || plot.x.size() < 2 || plot.z.size() < 2) {
        status_->setText(QStringLiteral("В этих границах поверхность не определена."));
        stack_->setCurrentWidget(chart_);
        return;
    }
    ensure_surface();
    const HeightWindow height = height_window(plot.y);
    const int columns        = static_cast<int>(plot.x.size());
    const int rows           = static_cast<int>(plot.z.size());
    const float x0           = static_cast<float>(plot.x.front());
    const float x1           = static_cast<float>(plot.x.back());
    const float z0           = static_cast<float>(plot.z.front());
    const float z1           = static_cast<float>(plot.z.back());
    surface_->axisX()->setTitle(plot.title_x);
    surface_->axisX()->setTitleVisible(true);
    surface_->axisX()->setLabelFormat(QStringLiteral("%.4g"));
    set_axis_span(surface_->axisX(), std::min(x0, x1), std::max(x0, x1));
    surface_->axisZ()->setTitle(plot.title_z);
    surface_->axisZ()->setTitleVisible(true);
    surface_->axisZ()->setLabelFormat(QStringLiteral("%.4g"));
    set_axis_span(surface_->axisZ(), std::min(z0, z1), std::max(z0, z1));
    surface_->axisY()->setTitle(plot.title_y);
    surface_->axisY()->setTitleVisible(true);
    surface_->axisY()->setLabelFormat(QStringLiteral("%.4g"));
    set_axis_span(surface_->axisY(), height.lo, height.hi);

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
    const int index = std::clamp(property_->currentIndex(), 0, propertyCount() - 1);
    const Property property = static_cast<Property>(index);
    const int unit          = unit_->isVisible() ? std::max(0, unit_->currentIndex()) : 0;
    const bool spatial      = setup_.pair && spatial_->isChecked();
    QApplication::setOverrideCursor(Qt::WaitCursor);
    if (spatial) {
        const double first_min  = ordered_min(read_si(min_a_, setup_.first), read_si(max_a_, setup_.first));
        const double first_max  = ordered_max(read_si(min_a_, setup_.first), read_si(max_a_, setup_.first));
        const double second_min = ordered_min(read_si(min_b_, setup_.second), read_si(max_b_, setup_.second));
        const double second_max = ordered_max(read_si(min_b_, setup_.second), read_si(max_b_, setup_.second));
        draw_surface(sampleSurface(setup_, property, unit, first_min, first_max, second_min, second_max));
    }
    else {
        const bool vary_first = !setup_.pair || vary_->currentIndex() <= 0;
        const Axis& moving    = vary_first ? setup_.first : setup_.second;
        const Axis& held      = vary_first ? setup_.second : setup_.first;
        QDoubleSpinBox* min_spin = vary_first || !setup_.pair ? min_a_ : min_b_;
        QDoubleSpinBox* max_spin = vary_first || !setup_.pair ? max_a_ : max_b_;
        const double vary_min    = ordered_min(read_si(min_spin, moving), read_si(max_spin, moving));
        const double vary_max    = ordered_max(read_si(min_spin, moving), read_si(max_spin, moving));
        const double fixed       = setup_.pair ? read_si(fixed_, held) : moving.si;
        draw_line(sampleLine(setup_, property, unit, vary_first, fixed, vary_min, vary_max));
    }
    QApplication::restoreOverrideCursor();
}
}
