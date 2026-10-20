// Created by Vadim on 07.10.2026.

#include "vessel/vessel-view.hpp"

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

void VesselView::draw_fluid(QPainter& painter, const QRectF& glass) {
    painter.fillRect(glass, QColor(12, 18, 26));
    if (regime_ == Regime::Invalid || glass.width() < 8.0 || glass.height() < 8.0) {
        return;
    }
    const double split        = interface_weight();
    const double cover        = smooth_on(body_, 0.10, 0.24);
    const double opaque       = smooth_on(body_, 0.40, 0.70);
    const double liquid_alpha = cover * (body_ * (1.0 - opaque) + opaque);
    const double shaped_w     = split;
    const double plain_w      = (1.0 - split) * liquid_alpha;
    const double vapor_w      = 1.0 - plain_w;
    if (vapor_w > 0.02) {
        painter.save();
        painter.setOpacity(vapor_w);
        draw_vapor(painter, glass);
        painter.restore();
    }
    if (plain_w > 0.02) {
        draw_liquid(painter, glass, plain_w, false);
    }
    if (shaped_w > 0.02) {
        draw_liquid(painter, glass, shaped_w, true);
    }
    const bool shaped = shaped_w > 0.04;
    if (shaped) {
        draw_surface_light(painter, glass, shaped_w);
    }
    painter.save();
    if (shaped) {
        painter.setClipPath(liquid_column(glass), Qt::IntersectClip);
    }
    draw_bubbles(painter, glass);
    painter.restore();
    draw_boil_mist(painter, glass);
    draw_drops(painter, glass);
    draw_rain(painter, glass);
    draw_surge_glow(painter, glass);
    if (shaped_w > 0.02) {
        draw_meniscus(painter, glass, shaped_w);
        draw_glint(painter, glass, shaped_w);
    }
    draw_ripples(painter, glass);
    draw_opalescence(painter, glass);
    draw_sheen(painter, glass);
    draw_heat(painter, glass);
}

VesselView::VesselView(QWidget* parent) : QWidget(parent) {
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    setMinimumHeight(248);
    setMouseTracking(true);
    setCursor(Qt::PointingHandCursor);
    setToolTip(
        QStringLiteral("Сосуд при заданном состоянии. Снизу поступает теплота, температура держится заданной. "
                       "В двухфазном режиме уровень — объёмная доля жидкости, не паросодержание. Пузырь всплывает "
                       "с установившейся скоростью своего диаметра, капля стекает по вязкости жидкости. "
                       "Мениск и размер капли задаёт капиллярная длина, мутность пара — плотность. "
                       "Свободная поверхность — гравитационно-капиллярные волны по плотностям, натяжению и вязкости "
                       "воды и пара. Пузырь поднимает её силой Архимеда и бьёт импульсом в точке всплытия. "
                       "Нажатие бьёт поверхность и рождает пузыри, которые бьют её ещё раз. Капли на стекле волна не сдвигает. "
                       "Переход из жидкости в сухой пар вскипает, обратный — конденсируется. "
                       "У критической точки граница фаз исчезает. "
                       "В двухфазном режиме нажатие берётся только по жидкости."));
    accent_  = QColor(QStringLiteral("#8ea0b5"));
    caption_ = QStringLiteral("Вне диапазона");
    seed_field();
    timer_ = new QTimer(this);
    timer_->setTimerType(Qt::PreciseTimer);
    timer_->setInterval(16);
    connect(timer_, &QTimer::timeout, this, [this] { tick(); });
}

void VesselView::setState(const undine::State& state) {
    if (state.phase == undine::Phase::TwoPhase) {
        apply_target(from_quality(state.pressure, state.quality));
        return;
    }
    apply_target(from_single(state));
}

void VesselView::setSaturation(const undine::Saturation& saturation) {
    apply_target(from_saturation(saturation));
}

QSize VesselView::sizeHint() const {
    return {360, 340};
}

void VesselView::mousePressEvent(QMouseEvent* event) {
    if (event->button() != Qt::LeftButton) {
        QWidget::mousePressEvent(event);
        return;
    }
    float nx = 0.0f;
    float ny = 0.0f;
    if (!hits_liquid(event->position(), nx, ny)) {
        QWidget::mousePressEvent(event);
        return;
    }
    disturb(nx, ny);
    if (timer_ != nullptr && !timer_->isActive()) {
        clock_ready_ = false;
        timer_->start();
    }
    update();
}

void VesselView::mouseMoveEvent(QMouseEvent* event) {
    float nx          = 0.0f;
    float ny          = 0.0f;
    const bool liquid = hits_liquid(event->position(), nx, ny);
    setCursor(liquid ? Qt::PointingHandCursor : Qt::ArrowCursor);
    QWidget::mouseMoveEvent(event);
}

void VesselView::paintEvent(QPaintEvent*) {
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.fillRect(rect(), QColor(QStringLiteral("#1c2633")));
    const QRectF shell = shell_rect();
    const QRectF glass = glass_rect();
    if (shell.width() < 24.0 || shell.height() < 24.0) {
        return;
    }
    draw_shell(painter, shell);
    painter.save();
    QPainterPath clip;
    clip.addRoundedRect(glass, 12.0, 12.0);
    painter.setClipPath(clip);
    draw_fluid(painter, glass);
    painter.restore();
    painter.setPen(QPen(QColor(214, 228, 238, 55), 1.0));
    painter.setBrush(Qt::NoBrush);
    painter.drawRoundedRect(glass, 12.0, 12.0);
    draw_ticks(painter, glass);
}

void VesselView::showEvent(QShowEvent* event) {
    QWidget::showEvent(event);
    clock_ready_ = false;
    if (!timer_->isActive()) {
        timer_->start();
    }
}

void VesselView::hideEvent(QHideEvent* event) {
    timer_->stop();
    QWidget::hideEvent(event);
}
