// Created by Vadim on 12.11.2026.

#include "chart/interactive-chart-view.hpp"

#include <algorithm>
#include <cmath>
#include <QKeyEvent>
#include <QPainter>
#include <QMouseEvent>
#include <QValueAxis>
#include <QWheelEvent>

namespace {
void apply_axis_grid(QChart* chart, bool on) {
    if (chart == nullptr) {
        return;
    }
    const auto horizontal = chart->axes(Qt::Horizontal);
    const auto vertical   = chart->axes(Qt::Vertical);
    if (!horizontal.isEmpty()) {
        if (auto* axis = qobject_cast<QValueAxis*>(horizontal.first())) {
            axis->setGridLineVisible(on);
            axis->setMinorGridLineVisible(on);
        }
    }
    if (!vertical.isEmpty()) {
        if (auto* axis = qobject_cast<QValueAxis*>(vertical.first())) {
            axis->setGridLineVisible(on);
            axis->setMinorGridLineVisible(on);
        }
    }
}
}

namespace chart_viewer {
QValueAxis* InteractiveChartView::axis_x() const {
    if (chart() == nullptr) {
        return nullptr;
    }
    const auto axes = chart()->axes(Qt::Horizontal);
    return axes.isEmpty() ? nullptr : qobject_cast<QValueAxis*>(axes.first());
}

QValueAxis* InteractiveChartView::axis_y() const {
    if (chart() == nullptr) {
        return nullptr;
    }
    const auto axes = chart()->axes(Qt::Vertical);
    return axes.isEmpty() ? nullptr : qobject_cast<QValueAxis*>(axes.first());
}

InteractiveChartView::InteractiveChartView(QChart* chart, QWidget* parent) : QChartView(chart, parent) {
    setRenderHint(QPainter::Antialiasing, true);
    setViewportUpdateMode(QGraphicsView::BoundingRectViewportUpdate);
    setMouseTracking(true);
    setFocusPolicy(Qt::StrongFocus);
    setRubberBand(QChartView::RectangleRubberBand);
    setCursor(Qt::CrossCursor);
    apply_axis_grid(chart, grid_on_);
    if (chart != nullptr) {
        chart_utils::applyViewerGrid(chart);
    }
    apply_theme();
}

void InteractiveChartView::apply_theme() {
    chart_utils::applyChartTheme(chart(), this);
    apply_axis_grid(chart(), grid_on_);
}

void InteractiveChartView::changeEvent(QEvent* event) {
    if (event->type() == QEvent::PaletteChange || event->type() == QEvent::StyleChange ||
        event->type() == QEvent::ThemeChange) {
        apply_theme();
    }
    QChartView::changeEvent(event);
}

void InteractiveChartView::apply_tool_cursor() {
    if (tool_ == Tool::Pan) {
        setCursor(Qt::OpenHandCursor);
        setRubberBand(QChartView::NoRubberBand);
        return;
    }
    setCursor(Qt::CrossCursor);
    setRubberBand(QChartView::RectangleRubberBand);
}

void InteractiveChartView::clamp_axis_spans() {
    auto clamp = [](QValueAxis* axis) {
        if (axis == nullptr) {
            return;
        }
        const double lo = axis->min();
        const double hi = axis->max();
        if (!std::isfinite(lo) || !std::isfinite(hi)) {
            return;
        }
        const double center = 0.5 * (lo + hi);
        const double min_span = std::max(1e-15, 1e-12 * std::max(1.0, std::abs(center)));
        if (std::isfinite(center) && hi - lo >= min_span) {
            return;
        }
        const double mid = std::isfinite(center) ? center : 0.0;
        axis->setRange(mid - 0.5 * min_span, mid + 0.5 * min_span);
    };
    clamp(axis_x());
    clamp(axis_y());
}

void InteractiveChartView::zoom_about(const QPointF& value, double factor) {
    auto zoom_one = [&](QValueAxis* axis, double center) {
        if (axis == nullptr || !(factor > 0.0) || !std::isfinite(center)) {
            return;
        }
        const double lo = axis->min();
        const double hi = axis->max();
        if (!std::isfinite(lo) || !std::isfinite(hi) || !(hi > lo)) {
            return;
        }
        const double min_span = std::max(1e-15, 1e-12 * std::max(1.0, std::abs(center)));
        double span           = (hi - lo) / factor;
        if (span < min_span) {
            span = min_span;
        }
        const double place = (center - lo) / (hi - lo);
        const double next_lo = center - place * span;
        const double next_hi = next_lo + span;
        if (std::isfinite(next_lo) && std::isfinite(next_hi) && next_hi > next_lo) {
            chart_utils::applyViewerGrid(axis, next_lo, next_hi);
            axis->setRange(next_lo, next_hi);
        }
    };
    zoom_one(axis_x(), value.x());
    zoom_one(axis_y(), value.y());
}

void InteractiveChartView::sync_axes_after_view_change() {
    QValueAxis* axis_x = this->axis_x();
    QValueAxis* axis_y = this->axis_y();
    if (axis_x == nullptr || axis_y == nullptr) {
        return;
    }
    clamp_axis_spans();
    chart_utils::applyViewerGrid(axis_x, axis_x->min(), axis_x->max());
    chart_utils::applyViewerGrid(axis_y, axis_y->min(), axis_y->max());
    apply_axis_grid(chart(), grid_on_);
    chart_utils::updateOriginGuides(chart(), {axis_x->min(), axis_x->max()}, {axis_y->min(), axis_y->max()});
}

void InteractiveChartView::pan_by_pixels(int dx_px, int dy_px) {
    QValueAxis* axis_x = this->axis_x();
    QValueAxis* axis_y = this->axis_y();
    if (axis_x == nullptr || axis_y == nullptr || chart() == nullptr) {
        return;
    }
    const QRectF area = chart()->plotArea();
    if (!(area.width() > 1.0) || !(area.height() > 1.0)) {
        return;
    }
    const double dx = -dx_px * (axis_x->max() - axis_x->min()) / area.width();
    const double dy = dy_px * (axis_y->max() - axis_y->min()) / area.height();
    axis_x->setRange(axis_x->min() + dx, axis_x->max() + dx);
    axis_y->setRange(axis_y->min() + dy, axis_y->max() + dy);
}

void InteractiveChartView::setHome(const chart_utils::Pair& home_x, const chart_utils::Pair& home_y) {
    home_x_    = home_x;
    home_y_    = home_y;
    have_home_ = true;
}

void InteractiveChartView::resetHome() {
    if (!have_home_ || chart() == nullptr) {
        return;
    }
    if (QValueAxis* axis_x = this->axis_x()) {
        chart_utils::applyViewerGrid(axis_x, home_x_.first, home_x_.second);
    }
    if (QValueAxis* axis_y = this->axis_y()) {
        chart_utils::applyViewerGrid(axis_y, home_y_.first, home_y_.second);
    }
    chart()->zoomReset();
    chart_utils::updateAxes(chart(), home_x_, home_y_, chart_utils::GridMode::Viewer);
    apply_axis_grid(chart(), grid_on_);
}

void InteractiveChartView::mousePressEvent(QMouseEvent* event) {
    if ((tool_ == Tool::Pan && event->button() == Qt::LeftButton) || event->button() == Qt::MiddleButton) {
        panning_  = true;
        last_pos_ = event->pos();
        setCursor(Qt::ClosedHandCursor);
        event->accept();
        return;
    }
    QChartView::mousePressEvent(event);
}

void InteractiveChartView::mouseMoveEvent(QMouseEvent* event) {
    if (panning_) {
        const QPoint delta = event->pos() - last_pos_;
        last_pos_          = event->pos();
        pan_by_pixels(delta.x(), delta.y());
        sync_axes_after_view_change();
        event->accept();
        return;
    }
    QChartView::mouseMoveEvent(event);
}

void InteractiveChartView::mouseReleaseEvent(QMouseEvent* event) {
    if (panning_ && (event->button() == Qt::LeftButton || event->button() == Qt::MiddleButton)) {
        panning_ = false;
        apply_tool_cursor();
        sync_axes_after_view_change();
        event->accept();
        return;
    }
    QChartView::mouseReleaseEvent(event);
    sync_axes_after_view_change();
}

void InteractiveChartView::wheelEvent(QWheelEvent* event) {
    if (chart() == nullptr || event->angleDelta().y() == 0) {
        QChartView::wheelEvent(event);
        return;
    }
    const QPointF chart_pos = chart()->mapFromScene(mapToScene(event->position().toPoint()));
    const QPointF focus     = chart()->mapToValue(chart_pos);
    if (!std::isfinite(focus.x()) || !std::isfinite(focus.y())) {
        event->accept();
        return;
    }
    constexpr double step = 1.25;
    zoom_about(focus, event->angleDelta().y() > 0 ? step : 1.0 / step);
    sync_axes_after_view_change();
    event->accept();
}

void InteractiveChartView::mouseDoubleClickEvent(QMouseEvent* event) {
    resetHome();
    event->accept();
}

void InteractiveChartView::keyPressEvent(QKeyEvent* event) {
    if (event->key() == Qt::Key_Plus || event->key() == Qt::Key_Equal) {
        if (chart() != nullptr) {
            zoom_about(chart()->mapToValue(chart()->plotArea().center()), 1.25);
            sync_axes_after_view_change();
        }
        event->accept();
        return;
    }
    if (event->key() == Qt::Key_Minus) {
        if (chart() != nullptr) {
            zoom_about(chart()->mapToValue(chart()->plotArea().center()), 0.8);
            sync_axes_after_view_change();
        }
        event->accept();
        return;
    }
    if (event->key() == Qt::Key_Space) {
        tool_ = tool_ == Tool::ZoomRect ? Tool::Pan : Tool::ZoomRect;
        apply_tool_cursor();
        event->accept();
        return;
    }
    QChartView::keyPressEvent(event);
}
}
