// Created by Vadim on 12.11.2026.

#include "plot/region-chart.hpp"

#include <QPaintEvent>
#include <QPainter>
#include <QSizePolicy>

namespace plot {
namespace detail {
void paintChart(QPainter& painter, const QSize& size, const Place& place);
QString captionOf(const Place& place);
}

RegionChart::RegionChart(QWidget* parent) : QWidget(parent) {
    setObjectName(QStringLiteral("regionChart"));
    setMinimumHeight(280);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    setMouseTracking(false);
}

void RegionChart::setPlace(const Place& place) {
    place_ = place;
    setToolTip(detail::captionOf(place_));
    update();
}

void RegionChart::paintEvent(QPaintEvent*) {
    QPainter painter(this);
    detail::paintChart(painter, size(), place_);
}
}
