// Created by Vadim on 19.10.2026.

#include "ai/math-paint.hpp"

#include <algorithm>
#include <cmath>

#include <QFont>
#include <QVector>
#include <QFontInfo>
#include <QFontMetricsF>
#include <QPainter>
#include <QPainterPath>
#include <QPen>

namespace {
struct Node {
    enum class Kind { Atom, Row, Frac, Sqrt, Scripts };
    Kind kind = Kind::Atom;
    QString text;
    bool italic = true;
    QVector<int> kids;
    int sup     = -1;
    int sub     = -1;
    qreal width   = 0;
    qreal ascent  = 0;
    qreal descent = 0;
};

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

QString command_glyph(const QString& name) {
    struct Pair {
        const char* name;
        const char* glyph;
    };
    const Pair table[] = {
        {"alpha", "α"},   {"beta", "β"},     {"gamma", "γ"},   {"delta", "δ"},   {"epsilon", "ε"},
        {"varepsilon", "ε"}, {"zeta", "ζ"},  {"eta", "η"},     {"theta", "θ"},   {"kappa", "κ"},
        {"lambda", "λ"},  {"mu", "μ"},       {"nu", "ν"},      {"xi", "ξ"},      {"pi", "π"},
        {"rho", "ρ"},     {"sigma", "σ"},    {"tau", "τ"},     {"phi", "φ"},     {"varphi", "φ"},
        {"chi", "χ"},     {"psi", "ψ"},      {"omega", "ω"},   {"Gamma", "Γ"},   {"Delta", "Δ"},
        {"Theta", "Θ"},   {"Lambda", "Λ"},   {"Xi", "Ξ"},      {"Pi", "Π"},      {"Sigma", "Σ"},
        {"Phi", "Φ"},     {"Psi", "Ψ"},      {"Omega", "Ω"},   {"cdot", "·"},    {"times", "×"},
        {"leq", "≤"},     {"le", "≤"},       {"geq", "≥"},     {"ge", "≥"},      {"neq", "≠"},
        {"approx", "≈"},  {"pm", "±"},       {"infty", "∞"},   {"partial", "∂"}, {"ldots", "…"},
        {"cdots", "⋯"},   {"rightarrow", "→"}, {"to", "→"},    {"quad", " "},    {"qquad", "  "},
    };
    for (const Pair& pair : table) {
        if (name == QLatin1String(pair.name)) {
            return QString::fromUtf8(pair.glyph);
        }
    }
    return {};
}

class Parser {
    QString text_;
    int index_ = 0;
    QVector<Node> nodes_;

    [[nodiscard]] bool eof() const { return index_ >= text_.size(); }
    [[nodiscard]] QChar peek() const { return eof() ? QChar() : text_.at(index_); }

    void skip() {
        while (!eof() && peek().isSpace()) {
            ++index_;
        }
    }

    int add(Node node) {
        nodes_.append(std::move(node));
        return nodes_.size() - 1;
    }

    int atom(const QString& text, bool italic) {
        Node node;
        node.text   = text;
        node.italic = italic;
        return add(std::move(node));
    }

    int parse_row(bool group);
    int parse_atom();
    int parse_command();
    int parse_one();
    int parse_scripts(int base);

public:
    explicit Parser(QString text) : text_(std::move(text)) {}

    int run() {
        skip();
        if (eof()) {
            return -1;
        }
        return parse_row(false);
    }

    QVector<Node>& nodes() { return nodes_; }
};

int Parser::parse_one() {
    skip();
    if (peek() == QLatin1Char('{')) {
        ++index_;
        return parse_row(true);
    }
    return parse_atom();
}

int Parser::parse_command() {
    ++index_;
    if (eof()) {
        return -1;
    }
    if (!peek().isLetter()) {
        const QChar mark = peek();
        ++index_;
        if (mark == QLatin1Char(',') || mark == QLatin1Char(';') || mark == QLatin1Char(' ')) {
            return atom(QStringLiteral(" "), false);
        }
        if (mark == QLatin1Char('{') || mark == QLatin1Char('}')) {
            return atom(QString(mark), false);
        }
        return atom(QString(mark), false);
    }
    const int start = index_;
    while (!eof() && peek().isLetter()) {
        ++index_;
    }
    const QString name = text_.mid(start, index_ - start);
    if (name == QLatin1String("frac") || name == QLatin1String("dfrac") || name == QLatin1String("tfrac")) {
        const int numerator   = parse_one();
        const int denominator = parse_one();
        if (numerator < 0 || denominator < 0) {
            return -1;
        }
        Node node;
        node.kind = Node::Kind::Frac;
        node.kids = {numerator, denominator};
        return add(std::move(node));
    }
    if (name == QLatin1String("sqrt")) {
        skip();
        if (peek() == QLatin1Char('[')) {
            while (!eof() && peek() != QLatin1Char(']')) {
                ++index_;
            }
            if (!eof()) {
                ++index_;
            }
        }
        const int body = parse_one();
        if (body < 0) {
            return -1;
        }
        Node node;
        node.kind = Node::Kind::Sqrt;
        node.kids = {body};
        return add(std::move(node));
    }
    if (name == QLatin1String("left") || name == QLatin1String("right")) {
        return parse_atom();
    }
    if (name == QLatin1String("text") || name == QLatin1String("mathrm") || name == QLatin1String("mathbf")) {
        skip();
        if (peek() == QLatin1Char('{')) {
            ++index_;
            const int row = parse_row(true);
            if (row >= 0) {
                nodes_[row].italic = false;
            }
            return row;
        }
    }
    const QString glyph = command_glyph(name);
    return atom(glyph.isEmpty() ? name : glyph, glyph.isEmpty());
}

int Parser::parse_atom() {
    skip();
    if (eof() || peek() == QLatin1Char('}') || peek() == QLatin1Char('^') || peek() == QLatin1Char('_')) {
        return -1;
    }
    if (peek() == QLatin1Char('{')) {
        ++index_;
        return parse_row(true);
    }
    if (peek() == QLatin1Char('\\')) {
        return parse_command();
    }
    const QChar mark = peek();
    if (mark == QLatin1Char('+') || mark == QLatin1Char('-') || mark == QLatin1Char('=') ||
        mark == QLatin1Char('/') || mark == QLatin1Char('(') || mark == QLatin1Char(')') ||
        mark == QLatin1Char('[') || mark == QLatin1Char(']') || mark == QLatin1Char('|') ||
        mark == QLatin1Char(',') || mark == QLatin1Char(':')) {
        ++index_;
        return atom(QString(mark), false);
    }
    if (mark.isDigit() || mark == QLatin1Char('.')) {
        const int start = index_;
        while (!eof() && (peek().isDigit() || peek() == QLatin1Char('.') || peek() == QLatin1Char(','))) {
            ++index_;
        }
        return atom(text_.mid(start, index_ - start), false);
    }
    if (mark.isLetter()) {
        const int start = index_;
        while (!eof() && peek().isLetter()) {
            ++index_;
        }
        return atom(text_.mid(start, index_ - start), true);
    }
    ++index_;
    return atom(QString(mark), false);
}

int Parser::parse_scripts(int base) {
    if (base < 0) {
        return -1;
    }
    int sup = -1;
    int sub = -1;
    while (true) {
        skip();
        const QChar mark = peek();
        if (mark != QLatin1Char('^') && mark != QLatin1Char('_')) {
            break;
        }
        if (mark == QLatin1Char('^') && sup >= 0) {
            break;
        }
        if (mark == QLatin1Char('_') && sub >= 0) {
            break;
        }
        ++index_;
        const int script = parse_one();
        if (script < 0) {
            break;
        }
        if (mark == QLatin1Char('^')) {
            sup = script;
        } else {
            sub = script;
        }
    }
    if (sup < 0 && sub < 0) {
        return base;
    }
    Node node;
    node.kind = Node::Kind::Scripts;
    node.kids = {base};
    node.sup  = sup;
    node.sub  = sub;
    return add(std::move(node));
}

int Parser::parse_row(bool group) {
    const int row = add(Node{});
    nodes_[row].kind = Node::Kind::Row;
    QVector<int> kids;
    while (!eof()) {
        skip();
        if (eof()) {
            break;
        }
        if (group && peek() == QLatin1Char('}')) {
            ++index_;
            break;
        }
        if (peek() == QLatin1Char('^') || peek() == QLatin1Char('_')) {
            break;
        }
        const int piece = parse_scripts(parse_atom());
        if (piece < 0) {
            break;
        }
        kids.append(piece);
    }
    nodes_[row].kids = kids;
    return row;
}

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
        qreal width = 0;
        qreal ascent = metrics.ascent() * 0.2;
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
    const Node& base = nodes[node.kids.value(0)];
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
    const Node& box = parser.nodes().at(root);
    const qreal pad = pixel * 0.2;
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
