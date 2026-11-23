// Created by Vadim on 12.11.2026.

#include "chart/chart-panel.hpp"

#include "chart/interactive-chart-view.hpp"

#include <algorithm>
#include <cmath>
#include <QAbstractAxis>
#include <QAreaSeries>
#include <QChart>
#include <QEvent>
#include <QFontMetrics>
#include <QGraphicsLayout>
#include <QLineSeries>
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
    const auto vertical = chart_->axes(Qt::Vertical);
    if (!vertical.isEmpty()) {
        if (auto* axis = qobject_cast<QValueAxis*>(vertical.first())) {
            connect(axis, &QValueAxis::rangeChanged, this, [this](qreal, qreal) { place_bands(); });
        }
    }
    view_ = new chart_viewer::InteractiveChartView(chart_, this);
    tighten(chart_);
    apply_theme();
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(view_);
}

ChartPanel::~ChartPanel() {
    release_bands();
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

void ChartPanel::release_bands() {
    for (Band& band : bands_) {
        if (band.series == nullptr) {
            continue;
        }
        QLineSeries* upper = band.series->upperSeries();
        QLineSeries* lower = band.series->lowerSeries();
        if (chart_ != nullptr) {
            chart_->removeSeries(band.series);
        }
        delete band.series;
        delete upper;
        delete lower;
        band.series = nullptr;
    }
    bands_.clear();
}

void ChartPanel::clearCurves() {
    release_bands();
    pinned_color_ = false;
    chart_utils::removeDataSeries(chart_);
    color_ = 0;
}

void ChartPanel::place_bands() {
    if (placing_ || bands_.empty() || chart_ == nullptr) {
        return;
    }
    const auto vertical = chart_->axes(Qt::Vertical);
    auto* axis          = vertical.isEmpty() ? nullptr : qobject_cast<QValueAxis*>(vertical.first());
    if (axis == nullptr) {
        return;
    }
    double lo = axis->min();
    double hi = axis->max();
    if (!(hi > lo) || !std::isfinite(lo) || !std::isfinite(hi)) {
        return;
    }
    const double pad = 0.5 * (hi - lo);
    lo -= pad;
    hi += pad;
    placing_ = true;
    for (const Band& band : bands_) {
        if (band.series == nullptr) {
            continue;
        }
        if (QLineSeries* upper = band.series->upperSeries()) {
            upper->replace(QList<QPointF>{{band.x0, hi}, {band.x1, hi}});
        }
        if (QLineSeries* lower = band.series->lowerSeries()) {
            lower->replace(QList<QPointF>{{band.x0, lo}, {band.x1, lo}});
        }
    }
    placing_ = false;
}

void ChartPanel::setPhaseBands(const std::vector<PhaseBand>& bands) {
    release_bands();
    bands_.reserve(bands.size());
    for (const PhaseBand& band : bands) {
        if (!(band.x1 > band.x0) || !band.color.isValid()) {
            continue;
        }
        Band stored;
        stored.x0     = band.x0;
        stored.x1     = band.x1;
        stored.series = chart_utils::addPhaseBand(chart_, band.color, band.name);
        if (stored.series != nullptr) {
            bands_.push_back(stored);
        }
    }
    place_bands();
}

void ChartPanel::addCurve(const chart_utils::VecPair& points, const QString& name) {
    pinned_color_ = false;
    chart_utils::addLine(chart_, points, name, color_, true);
    ++color_;
}

void ChartPanel::addCurve(const chart_utils::VecPair& points, const QString& name, const QColor& color) {
    pinned_       = color;
    pinned_color_ = true;
    chart_utils::addLine(chart_, points, name, color, true);
}

void ChartPanel::addSegment(const chart_utils::VecPair& points) {
    if (pinned_color_) {
        chart_utils::addLine(chart_, points, QString(), pinned_, false);
        return;
    }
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
    place_bands();
    chart_utils::raiseGuides(chart_);
    view_->setHome({min_x, max_x}, {min_y, max_y});
    tighten(chart_);
    apply_theme();
}
