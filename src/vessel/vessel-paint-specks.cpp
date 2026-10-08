// Created by Vadim on 07.10.2026.

#include "vessel/vessel-view.hpp"

#include "undine/equilibrium.hpp"
#include "undine/if97.hpp"
#include "vessel/vessel-field.hpp"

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

void VesselView::draw_boil_mist(QPainter& painter, const QRectF& glass) const {
    if (mist_ < 0.03) {
        return;
    }
    const double mid = surface_at(0.5, glass.height());
    if (mid < 0.07) {
        return;
    }
    painter.save();
    QPainterPath vapor;
    vapor.addRect(glass);
    painter.setClipPath(vapor.subtracted(liquid_column(glass)), Qt::IntersectClip);
    painter.setPen(Qt::NoPen);
    const double ry = glass.height() * (0.055 + 0.025 * mist_);
    const double rx = glass.width() * 0.30;
    for (int index = 0; index < 4; ++index) {
        const double nx = std::clamp(0.16 + 0.23 * index + 0.035 * std::sin(time_ * (0.55 + 0.12 * index) + index), 0.08,
                                      0.92);
        const double ny = std::max(0.0, surface_at(nx, glass.height()) - 0.02);
        const QPointF at(glass.left() + nx * glass.width(), glass.top() + ny * glass.height());
        const int crown = int((58.0 + 18.0 * (index % 2)) * mist_);
        QRadialGradient puff(at, rx);
        puff.setColorAt(0.0, QColor(255, 255, 255, crown));
        puff.setColorAt(0.45, QColor(248, 250, 252, crown / 2));
        puff.setColorAt(1.0, QColor(255, 255, 255, 0));
        painter.setBrush(puff);
        painter.drawEllipse(at, rx, ry);
    }
    painter.restore();
}

void VesselView::draw_bubbles(QPainter& painter, const QRectF& glass) const {
    const double scale = scene_scale(glass.height());
    for (const Particle& bubble : bubbles_) {
        const bool popping       = bubble.life < 0.0f;
        const double phase       = popping ? std::clamp(-double(bubble.life) / 0.22, 0.0, 1.0) : 1.0;
        const double visibility  = double(bubble.fade) * phase;
        if (bubble.life == 0.0f || visibility < 0.02) {
            continue;
        }
        const QPointF center(glass.left() + bubble.x * glass.width(), glass.top() + bubble.y * glass.height());
        const double grow   = popping ? 1.0 + 1.15 * phase : 0.72 + 0.28 * double(bubble.fade);
        const double radius = bubble.radius * scale * grow;
        const int alpha     = int((popping ? 190.0 : 185.0) * visibility);
        const double stroke = std::clamp(radius * 0.15, 1.15, 2.15);
        painter.setPen(QPen(QColor(232, 246, 255, alpha), stroke));
        painter.setBrush(QColor(255, 255, 255, popping ? 0 : int(42.0 * visibility)));
        painter.drawEllipse(center, radius, radius);
        if (!popping) {
            painter.setPen(Qt::NoPen);
            painter.setBrush(QColor(255, 255, 255, int(170.0 * visibility)));
            painter.drawEllipse(QPointF(center.x() - radius * 0.26, center.y() - radius * 0.30), radius * 0.24,
                                radius * 0.16);
        }
    }
}

void VesselView::draw_drops(QPainter& painter, const QRectF& glass) const {
    const double scale = scene_scale(glass.height());
    painter.setPen(Qt::NoPen);
    for (const Particle& drop : drops_) {
        if (drop.fade < 0.02f || drop.radius < 0.35f || drop.y > surface_rest(drop.x, glass.height())) {
            continue;
        }
        const QPointF center(glass.left() + drop.x * glass.width(), glass.top() + drop.y * glass.height());
        const double stretch = 1.28 + 0.32 * std::fabs(std::sin(drop.phase * 1.5));
        const double rx      = drop.radius * scale * (0.88 + 0.16 * std::fabs(std::cos(drop.phase)));
        const double ry      = rx * stretch;
        painter.setBrush(QColor(172, 214, 236, int(165.0 * drop.fade)));
        painter.drawEllipse(center, rx, ry);
        painter.setBrush(QColor(255, 255, 255, int(150.0 * drop.fade)));
        painter.drawEllipse(QPointF(center.x() - rx * 0.2, center.y() - ry * 0.26), rx * 0.26, ry * 0.14);
    }
}

void VesselView::draw_rain(QPainter& painter, const QRectF& glass) const {
    const double scale = scene_scale(glass.height());
    for (const Particle& speck : rain_) {
        if (speck.life <= 0.0f || speck.fade < 0.02f || speck.y > surface_at(speck.x, glass.height())) {
            continue;
        }
        const QPointF at(glass.left() + speck.x * glass.width(), glass.top() + speck.y * glass.height());
        const double len = (8.0 + 10.0 * speck.radius) * scale;
        painter.setPen(QPen(QColor(214, 232, 242, int(168.0 * speck.fade)), std::max(1.1, 1.25 * scale), Qt::SolidLine,
                            Qt::RoundCap));
        painter.drawLine(at, QPointF(at.x() + speck.drift * 36.0, at.y() + len));
    }
}

void VesselView::draw_surge_glow(QPainter& painter, const QRectF& glass) const {
    if (surge_ == Surge::None) {
        return;
    }
    const double u = std::clamp(surge_age_ / SURGE_SECONDS, 0.0, 1.0);
    if (surge_ == Surge::BoilOff) {
        const double glow = std::sin(u * 3.141592653589793) * (1.0 - 0.35 * u);
        painter.fillRect(glass, QColor(255, 236, 214, int(72.0 * glow)));
        return;
    }
    const double mist = std::sin(std::min(u / 0.50, 1.0) * 3.141592653589793);
    painter.fillRect(glass, QColor(236, 242, 246, int(64.0 * mist)));
}
