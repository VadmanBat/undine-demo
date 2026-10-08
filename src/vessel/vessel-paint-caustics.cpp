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

void VesselView::draw_caustics(QPainter& painter, const QRectF& glass, bool shaped, double presence) const {
    if (presence < 0.02) {
        return;
    }
    painter.save();
    if (shaped) {
        painter.setClipPath(liquid_column(glass), Qt::IntersectClip);
    }
    painter.setBrush(Qt::NoBrush);
    const double scale = scene_scale(glass.height());
    // Light front bent by the surface slope. A segment is drawn only where the
    // front compresses, which is where refracted rays bunch into a caustic.
    constexpr double bend = 0.036;
    constexpr int cols    = 12;
    constexpr int rows    = 15;
    struct Node {
        QPointF at;
        bool live = false;
    };
    std::array<Node, cols * rows> front{};
    const double pace = 0.55 + 0.35 * std::min(motion_, 2.0);
    for (int row = 0; row < rows; ++row) {
        for (int col = 0; col < cols; ++col) {
            const double u     = 0.05 + 0.90 * (double(col) / double(cols - 1));
            const double v_top = shaped ? std::min(0.92, surface_at(u, glass.height()) + 0.03) : 0.05;
            if (v_top > 0.90) {
                continue;
            }
            const double v = v_top + (0.97 - v_top) * (double(row) / double(rows - 1));
            double hx      = 0.0;
            double hy      = 0.0;
            front_slope(u, v, time_ * pace, hx, hy);
            if (shaped) {
                double lift  = 0.0;
                double slope = 0.0;
                boil_field(u, glass.height(), lift, slope);
                hx += slope * 9.0;
            }
            double kick_x = 0.0;
            double kick_y = 0.0;
            caustic_shift(u, v, glass.height(), kick_x, kick_y);
            const double pu = std::clamp(u + bend * hx + kick_x, 0.02, 0.98);
            const double pv = std::clamp(v + bend * hy * 0.70 + kick_y, 0.02, 0.98);
            Node& node      = front[size_t(row * cols + col)];
            node.at         = QPointF(glass.left() + pu * glass.width(), glass.top() + pv * glass.height());
            node.live       = true;
        }
    }
    const double rest_x = glass.width() * 0.90 / double(cols - 1);
    auto focus_of       = [](const Node& a, const Node& b, double rest) {
        if (!a.live || !b.live) {
            return 0.0;
        }
        const double len = std::hypot(b.at.x() - a.at.x(), b.at.y() - a.at.y());
        return std::clamp(rest / std::max(len, 0.75) - 0.82, 0.0, 1.0);
    };
    // Drop some edges so a crest cannot become one ruled line or a full grid.
    auto keep = [](int key) {
        const auto n = static_cast<std::uint32_t>(key) * 2246822519u;
        return (n & 255u) > 150u;
    };
    // A soft dab at the middle of a compressed edge. The edge itself is not
    // stroked, otherwise the light front reads as a wire mesh.
    auto mark = [&](const Node& a, const Node& b, double focus, int key) {
        if (focus < 0.28 || !keep(key)) {
            return;
        }
        const double dx = b.at.x() - a.at.x();
        const double dy = b.at.y() - a.at.y();
        const double rx = (1.6 + 3.2 * focus) * scale;
        const double ry = rx * (0.22 + 0.16 * double(key & 3) / 3.0);
        painter.save();
        painter.translate(a.at.x() + dx * 0.5, a.at.y() + dy * 0.5);
        painter.rotate(std::atan2(dy, dx) * 57.295779513);
        painter.setPen(Qt::NoPen);
        painter.setBrush(QColor(214, 240, 255, int((36 + 64 * focus) * presence)));
        painter.drawEllipse(QPointF(0.0, 0.0), rx, ry);
        painter.restore();
    };
    for (int row = 0; row < rows; ++row) {
        for (int col = 0; col < cols - 1; ++col) {
            const Node& a = front[size_t(row * cols + col)];
            const Node& b = front[size_t(row * cols + col + 1)];
            mark(a, b, focus_of(a, b, rest_x), row * 32 + col);
        }
    }
    for (int col = 0; col < cols; ++col) {
        const double u      = 0.05 + 0.90 * (double(col) / double(cols - 1));
        const double v_top  = shaped ? std::min(0.92, surface_at(u, glass.height()) + 0.03) : 0.05;
        const double rest_y = (0.97 - v_top) / double(rows - 1) * glass.height();
        for (int row = 0; row < rows - 1; ++row) {
            const Node& a = front[size_t(row * cols + col)];
            const Node& b = front[size_t((row + 1) * cols + col)];
            mark(a, b, focus_of(a, b, rest_y), 5000 + row * 32 + col);
        }
    }
    for (int row = 0; row < rows - 1; ++row) {
        for (int col = 0; col < cols - 1; ++col) {
            const double u      = 0.05 + 0.90 * (double(col) / double(cols - 1));
            const double v_top  = shaped ? std::min(0.92, surface_at(u, glass.height()) + 0.03) : 0.05;
            const double rest_y = (0.97 - v_top) / double(rows - 1) * glass.height();
            const double rest   = std::hypot(rest_x, rest_y);
            const Node& a       = front[size_t(row * cols + col)];
            const Node& b       = front[size_t((row + 1) * cols + col + 1)];
            mark(a, b, focus_of(a, b, rest), 9000 + row * 32 + col);
        }
    }
    painter.restore();
}
