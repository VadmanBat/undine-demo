// Created by Vadim on 12.11.2026.

#include "chart/chart-panel.hpp"

#include "chart/interactive-chart-view.hpp"

#include <algorithm>
#include <QAbstractAxis>
#include <QChart>
#include <QEvent>
#include <QFontMetrics>
#include <QGraphicsLayout>
#include <QMargins>
#include <QValueAxis>
#include <QVBoxLayout>

namespace {
void tighten(QChart* chart) {
    if (QGraphicsLayout* layout = chart->layout()) {
        layout->setContentsMargins(0, 0, 0, 0);
    }
    int band = QFontMetrics(chart->font()).height();
    for (QAbstractAxis* axis : chart->axes()) {
        if (!axis->titleText().isEmpty() && axis->isTitleVisible()) {
            band = std::max(band, QFontMetrics(axis->titleFont()).height());
        }
    }
    chart->setMargins(QMargins(2, 2, 2 + band, 2));
}
}

ChartPanel::ChartPanel(QWidget* parent) : QWidget(parent) {
    setObjectName(QStringLiteral("ChartPanel"));
    chart_ = new QChart;
    chart_->setTitle(QString());
    chart_->setAnimationOptions(QChart::NoAnimation);
    chart_->legend()->setVisible(true);
    chart_->legend()->setAlignment(Qt::AlignBottom);
    chart_utils::createAxes(chart_, QString(), QString());
    view_ = new chart_viewer::InteractiveChartView(chart_, this);
    tighten(chart_);
    apply_theme();
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(view_);
}

void ChartPanel::apply_theme() {
    chart_utils::applyChartTheme(chart_, view_);
}

void ChartPanel::changeEvent(QEvent* event) {
    if (event->type() == QEvent::PaletteChange || event->type() == QEvent::StyleChange ||
        event->type() == QEvent::ThemeChange) {
        apply_theme();
    }
    QWidget::changeEvent(event);
}

void ChartPanel::setChartTitle(const QString& title) {
    chart_->setTitle(title);
}

void ChartPanel::setAxisTitles(const QString& title_x, const QString& title_y) {
    const auto horizontal = chart_->axes(Qt::Horizontal);
    const auto vertical   = chart_->axes(Qt::Vertical);
    if (!horizontal.isEmpty()) {
        horizontal.first()->setTitleText(title_x);
    }
    if (!vertical.isEmpty()) {
        vertical.first()->setTitleText(title_y);
    }
    tighten(chart_);
}

void ChartPanel::clearCurves() {
    chart_utils::removeDataSeries(chart_);
    color_ = 0;
}

void ChartPanel::addCurve(const chart_utils::VecPair& points, const QString& name) {
    chart_utils::addLine(chart_, points, name, color_, true);
    ++color_;
}

void ChartPanel::addSegment(const chart_utils::VecPair& points) {
    const std::size_t color = color_ == 0 ? 0 : color_ - 1;
    chart_utils::addLine(chart_, points, QString(), color, false);
}

void ChartPanel::addMarker(double x, double y, const QString& name) {
    chart_utils::addMarker(chart_, x, y, name);
}

void ChartPanel::fitAxes(double min_x, double max_x, double min_y, double max_y) {
    if (!(max_x > min_x)) {
        max_x = min_x + 1.0;
    }
    if (!(max_y > min_y)) {
        max_y = min_y + 1.0;
    }
    chart_utils::updateAxes(chart_, {min_x, max_x}, {min_y, max_y}, chart_utils::GridMode::Tab);
    view_->setHome({min_x, max_x}, {min_y, max_y});
    tighten(chart_);
    apply_theme();
}
