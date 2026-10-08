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

void VesselView::draw_shell(QPainter& painter, const QRectF& shell) const {
    QLinearGradient metal(shell.topLeft(), shell.topRight());
    metal.setColorAt(0.0, QColor(36, 46, 58));
    metal.setColorAt(0.16, QColor(96, 112, 128));
    metal.setColorAt(0.48, QColor(58, 70, 84));
    metal.setColorAt(1.0, QColor(22, 30, 40));
    painter.setPen(QPen(QColor(150, 166, 182, 80), 1.0));
    painter.setBrush(metal);
    painter.drawRoundedRect(shell, 18.0, 18.0);
    if (wall_ > 0.01) {
        painter.setPen(QPen(QColor(206, 104, 52, int(std::clamp(220.0 * wall_, 0.0, 220.0))), 4.2));
        painter.setBrush(Qt::NoBrush);
        painter.drawRoundedRect(shell.adjusted(3.0, 3.0, -3.0, -3.0), 16.0, 16.0);
    }
}

void VesselView::draw_vapor(QPainter& painter, const QRectF& glass) const {
    const int alpha = int(39 + 123 * haze_);
    QLinearGradient fog(glass.topLeft(), glass.bottomLeft());
    fog.setColorAt(0.0, QColor(232, 236, 240, alpha));
    fog.setColorAt(0.55, QColor(196, 206, 214, int(alpha * 0.78)));
    fog.setColorAt(1.0, QColor(154, 164, 172, alpha / 3));
    painter.fillRect(glass, fog);
}

void VesselView::draw_liquid(QPainter& painter, const QRectF& glass, double alpha, bool shaped) const {
    const double y_top = shaped ? glass.top() + (1.0 - fraction_) * glass.height() : glass.top();
    QLinearGradient fill(0.0, y_top, 0.0, glass.bottom());
    const int channel = int(255 * clamp01(alpha));
    const double tint = shaped ? contrast_ : std::max(contrast_, 1.0 - opalescence_);
    fill.setColorAt(0.0, with_alpha(liquid_top(heat_, tint), channel));
    fill.setColorAt(1.0, with_alpha(liquid_bottom(heat_, tint), channel));
    painter.setPen(Qt::NoPen);
    painter.setBrush(fill);
    if (!shaped) {
        painter.drawRect(glass);
        return;
    }
    painter.drawPath(liquid_column(glass));
}

void VesselView::draw_heat(QPainter& painter, const QRectF& glass) const {
    const double scale  = scene_scale(glass.height());
    const double vigor  = std::min(motion_, 1.5);
    const double breath = 0.86 + 0.14 * std::sin(time_ * 2.4 + 0.7);
    const double band   = glass.height() * 0.27;
    const int foot      = int((96.0 + 55.0 * vigor / 1.5) * breath);
    const int mid       = int((36.0 + 32.0 * vigor / 1.5) * breath);
    QLinearGradient glow(QPointF(glass.left(), glass.bottom()), QPointF(glass.left(), glass.bottom() - band));
    glow.setColorAt(0.0, QColor(255, 150, 48, std::min(foot, 170)));
    glow.setColorAt(0.34, QColor(255, 120, 36, std::min(mid, 110)));
    glow.setColorAt(0.7, QColor(255, 100, 28, mid / 5));
    glow.setColorAt(1.0, QColor(255, 80, 16, 0));
    painter.save();
    painter.setClipRect(glass);
    painter.fillRect(QRectF(glass.left(), glass.bottom() - band, glass.width(), band), glow);
    const int line_alpha = std::min(220, int((150.0 + 40.0 * vigor / 1.5) * breath));
    const double thick   = 4.2 * scale;
    painter.fillRect(QRectF(glass.left(), glass.bottom() - thick, glass.width(), thick),
                     QColor(255, 196, 96, line_alpha));
    painter.restore();
}

void VesselView::draw_opalescence(QPainter& painter, const QRectF& glass) const {
    if (opalescence_ < 0.004) {
        return;
    }
    const double flick = 0.86 + 0.14 * std::sin(time_ * 2.2);
    const int alpha    = int(255 * std::min(0.58, opalescence_ * 0.5 * flick));
    painter.fillRect(glass, QColor(228, 236, 240, alpha));
}

void VesselView::draw_sheen(QPainter& painter, const QRectF& glass) const {
    QLinearGradient shine(glass.topLeft(), glass.topRight());
    shine.setColorAt(0.0, QColor(255, 255, 255, 42));
    shine.setColorAt(0.1, QColor(255, 255, 255, 12));
    shine.setColorAt(0.28, QColor(255, 255, 255, 0));
    painter.fillRect(glass, shine);
    QLinearGradient floor(glass.bottomLeft(), QPointF(glass.left(), glass.bottom() - 18.0));
    floor.setColorAt(0.0, QColor(0, 0, 0, 46));
    floor.setColorAt(1.0, QColor(0, 0, 0, 0));
    painter.fillRect(QRectF(glass.left(), glass.bottom() - 18.0, glass.width(), 18.0), floor);
}

void VesselView::draw_ticks(QPainter& painter, const QRectF& glass) const {
    if (tick_veil_ < 0.02) {
        return;
    }
    painter.setPen(QPen(QColor(142, 160, 181, int(110.0 * tick_veil_)), 1.0));
    for (int mark = 0; mark <= 4; ++mark) {
        const double y = glass.top() + glass.height() * (mark / 4.0);
        painter.drawLine(QPointF(glass.right() + 4.0, y), QPointF(glass.right() + 9.0, y));
    }
}

void VesselView::draw_caption(QPainter& painter) const {
    QFont font = painter.font();
    font.setPixelSize(12);
    painter.setFont(font);
    const QFontMetrics metrics(font);
    const QRectF bar(8.0, height() - 22.0, width() - 16.0, 18.0);
    const QString shown  = metrics.elidedText(caption_, Qt::ElideRight, int(bar.width()) - 18);
    const int text_width = metrics.horizontalAdvance(shown);
    const double left    = bar.center().x() - (text_width + 14) * 0.5;
    painter.setPen(Qt::NoPen);
    painter.setBrush(accent_);
    painter.drawEllipse(QPointF(left + 4.0, bar.center().y()), 3.2, 3.2);
    painter.setPen(QColor(QStringLiteral("#8ea0b5")));
    painter.drawText(QRectF(left + 12.0, bar.top(), text_width + 4.0, bar.height()), Qt::AlignLeft | Qt::AlignVCenter,
                     shown);
}
