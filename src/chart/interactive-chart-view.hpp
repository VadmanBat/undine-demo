#pragma once
// Created by Vadim on 12.11.2026.
// Pan, wheel zoom and the rubber band follow the irbis InteractiveChartView.

#include "chart/chart-utils.hpp"

#include <QChartView>
#include <QPoint>

class QEvent;
class QKeyEvent;
class QMouseEvent;
class QWheelEvent;
class QValueAxis;

namespace chart_viewer {
class InteractiveChartView : public QChartView {
    Q_OBJECT

    enum class Tool { ZoomRect, Pan };

    Tool tool_ = Tool::ZoomRect;
    bool panning_ = false;
    bool grid_on_ = true;
    bool have_home_ = false;
    QPoint last_pos_{};
    chart_utils::Pair home_x_{};
    chart_utils::Pair home_y_{};

    void apply_tool_cursor();
    void clamp_axis_spans();
    void zoom_about(const QPointF& value, double factor);
    void sync_axes_after_view_change();
    void pan_by_pixels(int dx_px, int dy_px);
    void apply_theme();
    [[nodiscard]] QValueAxis* axis_x() const;
    [[nodiscard]] QValueAxis* axis_y() const;

protected:
    void changeEvent(QEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;
    void mouseDoubleClickEvent(QMouseEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;

public:
    explicit InteractiveChartView(QChart* chart, QWidget* parent = nullptr);

    void setHome(const chart_utils::Pair& home_x, const chart_utils::Pair& home_y);
    void resetHome();
};
}
