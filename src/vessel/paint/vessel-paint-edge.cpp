// Created by Vadim on 07.10.2026.

#include "undine/equilibrium.hpp"
#include "undine/if97.hpp"
#include "vessel/view/vessel-field.hpp"
#include "vessel/view/vessel-view.hpp"

#include <algorithm>
#include <cmath>
#include <QFont>
#include <QFontMetrics>
#include <QHideEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPaintEvent>
#include <QShowEvent>
#include <QTimer>

using namespace vessel;

void VesselView::draw_surface_light(QPainter& painter, const QRectF& glass, double presence) const {
    if (presence < 0.02 || fraction_ < 0.04) {
        return;
    }
    constexpr int steps = 28;
    const double depth  = 0.05;
    QPainterPath lip;
    for (int step = 0; step <= steps; ++step) {
        const double nx = double(step) / double(steps);
        const double y  = surface_at(nx, glass.height());
        const QPointF point(glass.left() + nx * glass.width(), glass.top() + y * glass.height());
        if (step == 0) {
            lip.moveTo(point);
        }
        else {
            lip.lineTo(point);
        }
    }
    for (int step = steps; step >= 0; --step) {
        const double nx = double(step) / double(steps);
        const double y  = surface_at(nx, glass.height()) + depth;
        lip.lineTo(glass.left() + nx * glass.width(), glass.top() + y * glass.height());
    }
    lip.closeSubpath();
    const double mid = surface_at(0.5, glass.height());
    QLinearGradient light(QPointF(glass.left(), glass.top() + mid * glass.height()),
                          QPointF(glass.left(), glass.top() + (mid + depth) * glass.height()));
    const int crown = int(46.0 * presence);
    light.setColorAt(0.0, QColor(236, 248, 255, crown));
    light.setColorAt(0.45, QColor(210, 234, 248, crown / 3));
    light.setColorAt(1.0, QColor(186, 220, 238, 0));
    painter.save();
    painter.setClipPath(liquid_column(glass), Qt::IntersectClip);
    painter.setPen(Qt::NoPen);
    painter.setBrush(light);
    painter.drawPath(lip);
    painter.restore();
}

void VesselView::draw_meniscus(QPainter& painter, const QRectF& glass, double presence) const {
    if (presence < 0.02) {
        return;
    }
    QPainterPath edge;
    constexpr int steps = 32;
    for (int step = 0; step <= steps; ++step) {
        const double nx = double(step) / double(steps);
        const QPointF point(glass.left() + nx * glass.width(),
                            glass.top() + surface_at(nx, glass.height()) * glass.height());
        if (step == 0) {
            edge.moveTo(point);
        }
        else {
            edge.lineTo(point);
        }
    }
    const double scale = scene_scale(glass.height());
    painter.setBrush(Qt::NoBrush);
    painter.setPen(QPen(QColor(240, 248, 255, int(145.0 * presence)), 1.55 * scale));
    painter.drawPath(edge.translated(0.0, -1.3 * scale));
    painter.setPen(QPen(QColor(8, 16, 26, int((145.0 + 70.0 * contrast_) * presence)), 1.75 * scale));
    painter.drawPath(edge);
}

void VesselView::draw_glint(QPainter& painter, const QRectF& glass, double presence) const {
    if (presence < 0.02) {
        return;
    }
    const double scale  = scene_scale(glass.height());
    constexpr int steps = 28;
    painter.setBrush(Qt::NoBrush);
    for (int step = 1; step < steps; ++step) {
        const double left  = double(step - 1) / double(steps);
        const double right = double(step) / double(steps);
        const double y0    = surface_at(left, glass.height());
        const double y1    = surface_at(right, glass.height());
        const double dx    = glass.width() / double(steps);
        const double slope = (y1 - y0) * glass.height() / std::max(dx, 1.0);
        const double align = std::exp(-((slope + 0.08) * (slope + 0.08)) / 0.010);
        if (align < 0.42) {
            continue;
        }
        const QPointF from(glass.left() + left * glass.width(), glass.top() + y0 * glass.height() - 2.2 * scale);
        const QPointF to(glass.left() + right * glass.width(), glass.top() + y1 * glass.height() - 2.2 * scale);
        painter.setPen(
            QPen(QColor(255, 255, 255, int(150.0 * align * presence)), 1.7 * scale, Qt::SolidLine, Qt::RoundCap));
        painter.drawLine(from, to);
    }
}

void VesselView::draw_ripples(QPainter& painter, const QRectF& glass) const {
    const double scale  = scene_scale(glass.height());
    const double lambda = std::max(capillary_, 0.0) * METRE_PER_PIXEL;
    if (!(lambda > 1.0e-5)) {
        return;
    }
    const bool shaped = interface_weight() > 0.45;
    painter.save();
    if (shaped) {
        painter.setClipPath(liquid_column(glass), Qt::IntersectClip);
    }
    painter.setBrush(Qt::NoBrush);
    const double rho   = std::max(liquid_density_ + vapor_density_, 1.0);
    const double gamma = 2.0 * (viscosity_ + vapor_viscosity_) / (rho * lambda * lambda);
    const double speed = std::sqrt(2.0 * GRAVITY * lambda);
    for (const Ripple& ripple : ripples_) {
        if (ripple.age < 0.0f) {
            continue;
        }
        const double age    = double(ripple.age);
        const double spread = std::sqrt(1.0 + speed * age / lambda);
        const double fade   = double(ripple.amp) * std::exp(-gamma * age) / spread;
        if (fade < 0.04) {
            continue;
        }
        const double surface = surface_at(ripple.x, glass.height());
        const double ny      = std::max(double(ripple.y), surface + 0.012);
        const QPointF center(glass.left() + double(ripple.x) * glass.width(), glass.top() + ny * glass.height());
        const double radius = (lambda + speed * age) * scale / METRE_PER_PIXEL;
        painter.setPen(QPen(QColor(232, 246, 255, int(168.0 * fade)), std::max(1.15, 1.45 * scale)));
        painter.drawEllipse(center, radius, radius * 0.42);
    }
    painter.restore();
}
