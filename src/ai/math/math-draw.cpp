// Created by Vadim on 22.10.2026.

#include "ai/math/math-internal.hpp"
#include "ai/math/math-paint.hpp"

#include <algorithm>
#include <cmath>
#include <QFont>
#include <QFontInfo>
#include <QFontMetricsF>
#include <QPainterPath>
#include <QPen>

namespace {
QFont math_font(qreal pixel, bool italic) {
    QFont font(QStringLiteral("Cambria Math"));
    if (!QFontInfo(font).family().contains(QStringLiteral("Cambria"), Qt::CaseInsensitive)) {
        font = QFont(QStringLiteral("Segoe UI"));
    }
    font.setPixelSize(std::max(8, int(std::lround(pixel))));
    font.setStyleStrategy(QFont::PreferAntialias);
    font.setItalic(italic);
    return font;
}
}

namespace explain::math {
void measure(QVector<Node>& nodes, int index, qreal pixel) {
    if (index < 0) {
        return;
    }
    Node& node = nodes[index];
    const QFontMetricsF metrics(math_font(pixel, node.italic));
    if (node.kind == Node::Kind::Atom) {
        node.width   = std::max(metrics.horizontalAdvance(node.text), pixel * 0.2);
        node.ascent  = metrics.ascent();
        node.descent = metrics.descent();
        return;
    }
    if (node.kind == Node::Kind::Row) {
        qreal width   = 0;
        qreal ascent  = metrics.ascent() * 0.2;
        qreal descent = metrics.descent() * 0.2;
        for (const int kid : node.kids) {
            measure(nodes, kid, pixel);
            width += nodes[kid].width + pixel * 0.06;
            ascent  = std::max(ascent, nodes[kid].ascent);
            descent = std::max(descent, nodes[kid].descent);
        }
        node.width   = std::max(width, pixel * 0.3);
        node.ascent  = ascent;
        node.descent = descent;
        return;
    }
    if (node.kind == Node::Kind::Frac) {
        measure(nodes, node.kids.value(0), pixel);
        measure(nodes, node.kids.value(1), pixel);
        const Node& numerator   = nodes[node.kids.value(0)];
        const Node& denominator = nodes[node.kids.value(1)];
        const qreal pad         = pixel * 0.18;
        node.width              = std::max(numerator.width, denominator.width) + pixel * 0.35;
        node.ascent             = numerator.ascent + numerator.descent + pad;
        node.descent            = denominator.ascent + denominator.descent + pad;
        return;
    }
    if (node.kind == Node::Kind::Sqrt) {
        measure(nodes, node.kids.value(0), pixel);
        const Node& body = nodes[node.kids.value(0)];
        node.width       = body.width + pixel * 0.7;
        node.ascent      = body.ascent + pixel * 0.22;
        node.descent     = body.descent;
        return;
    }
    measure(nodes, node.kids.value(0), pixel);
    const qreal script = pixel * 0.62;
    if (node.sup >= 0) {
        measure(nodes, node.sup, script);
    }
    if (node.sub >= 0) {
        measure(nodes, node.sub, script);
    }
    const Node& base  = nodes[node.kids.value(0)];
    const qreal extra = std::max(node.sup >= 0 ? nodes[node.sup].width : 0, node.sub >= 0 ? nodes[node.sub].width : 0);
    node.width        = base.width + extra + pixel * 0.05;
    node.ascent       = base.ascent + (node.sup >= 0 ? nodes[node.sup].ascent * 0.55 : 0);
    node.descent      = base.descent + (node.sub >= 0 ? nodes[node.sub].descent + pixel * 0.08 : 0);
}

void paint_node(QPainter& painter, QVector<Node>& nodes, int index, qreal x, qreal baseline, qreal pixel);

void paint_node(QPainter& painter, QVector<Node>& nodes, int index, qreal x, qreal baseline, qreal pixel) {
    if (index < 0) {
        return;
    }
    const Node& node = nodes[index];
    if (node.kind == Node::Kind::Atom) {
        painter.setFont(math_font(pixel, node.italic));
        painter.drawText(QPointF(x, baseline), node.text);
        return;
    }
    if (node.kind == Node::Kind::Row) {
        qreal cursor = x;
        for (const int kid : node.kids) {
            paint_node(painter, nodes, kid, cursor, baseline, pixel);
            cursor += nodes[kid].width + pixel * 0.06;
        }
        return;
    }
    if (node.kind == Node::Kind::Frac) {
        const Node& numerator   = nodes[node.kids.value(0)];
        const Node& denominator = nodes[node.kids.value(1)];
        const qreal bar         = baseline - pixel * 0.08;
        painter.save();
        QPen pen = painter.pen();
        pen.setWidthF(std::max(1.0, pixel * 0.06));
        painter.setPen(pen);
        painter.drawLine(QPointF(x + pixel * 0.05, bar), QPointF(x + node.width - pixel * 0.05, bar));
        painter.restore();
        paint_node(painter, nodes, node.kids.value(0), x + (node.width - numerator.width) / 2.0,
                   bar - pixel * 0.1 - numerator.descent, pixel);
        paint_node(painter, nodes, node.kids.value(1), x + (node.width - denominator.width) / 2.0,
                   bar + pixel * 0.12 + denominator.ascent, pixel);
        return;
    }
    if (node.kind == Node::Kind::Sqrt) {
        const Node& body = nodes[node.kids.value(0)];
        const qreal top  = baseline - node.ascent + pixel * 0.08;
        const qreal rad  = pixel * 0.48;
        QPainterPath path;
        path.moveTo(x + pixel * 0.02, baseline - pixel * 0.05);
        path.lineTo(x + rad * 0.38, baseline + body.descent * 0.35);
        path.lineTo(x + rad * 0.72, top);
        path.lineTo(x + rad + body.width + pixel * 0.12, top);
        painter.save();
        QPen pen = painter.pen();
        pen.setWidthF(std::max(1.0, pixel * 0.055));
        pen.setCapStyle(Qt::RoundCap);
        pen.setJoinStyle(Qt::RoundJoin);
        painter.setPen(pen);
        painter.setBrush(Qt::NoBrush);
        painter.drawPath(path);
        painter.restore();
        paint_node(painter, nodes, node.kids.value(0), x + rad, baseline, pixel);
        return;
    }
    const Node& base = nodes[node.kids.value(0)];
    paint_node(painter, nodes, node.kids.value(0), x, baseline, pixel);
    const qreal script = pixel * 0.62;
    const qreal sx     = x + base.width + pixel * 0.04;
    if (node.sup >= 0) {
        const qreal script_base = baseline - base.ascent * 0.55;
        paint_node(painter, nodes, node.sup, sx, script_base, script);
    }
    if (node.sub >= 0) {
        const qreal script_base = baseline + base.descent + nodes[node.sub].ascent * 0.35;
        paint_node(painter, nodes, node.sub, sx, script_base, script);
    }
}
}

namespace explain {
using namespace math;

QImage paint_math(const QString& tex, const QColor& color, qreal device_ratio) {
    const QString body = tex.trimmed();
    if (body.isEmpty()) {
        return {};
    }
    const qreal ratio = device_ratio < 1.0 ? 1.0 : device_ratio;
    Parser parser(body);
    const int root = parser.run();
    if (root < 0) {
        return {};
    }
    constexpr qreal pixel = 18.0;
    measure(parser.nodes(), root, pixel);
    const Node& box       = parser.nodes().at(root);
    const qreal pad       = pixel * 0.2;
    const qreal logical_w = box.width + pad * 2.0;
    const qreal logical_h = box.ascent + box.descent + pad * 2.0;
    QImage image(std::max(2, int(std::ceil(logical_w * ratio))), std::max(2, int(std::ceil(logical_h * ratio))),
                 QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setRenderHint(QPainter::TextAntialiasing, true);
    painter.scale(ratio, ratio);
    painter.setPen(color);
    paint_node(painter, parser.nodes(), root, pad, pad + box.ascent, pixel);
    painter.end();
    image.setDevicePixelRatio(ratio);
    return image;
}
}
