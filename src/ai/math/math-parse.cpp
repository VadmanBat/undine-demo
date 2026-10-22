// Created by Vadim on 22.10.2026.

#include "ai/math/math-internal.hpp"

namespace {
QString command_glyph(const QString& name) {
    struct Pair {
        const char* name;
        const char* glyph;
    };
    const Pair table[] = {
        {"alpha", "α"}, {"beta", "β"},    {"gamma", "γ"},  {"delta", "δ"}, {"epsilon", "ε"},    {"varepsilon", "ε"},
        {"zeta", "ζ"},  {"eta", "η"},     {"theta", "θ"},  {"kappa", "κ"}, {"lambda", "λ"},     {"mu", "μ"},
        {"nu", "ν"},    {"xi", "ξ"},      {"pi", "π"},     {"rho", "ρ"},   {"sigma", "σ"},      {"tau", "τ"},
        {"phi", "φ"},   {"varphi", "φ"},  {"chi", "χ"},    {"psi", "ψ"},   {"omega", "ω"},      {"Gamma", "Γ"},
        {"Delta", "Δ"}, {"Theta", "Θ"},   {"Lambda", "Λ"}, {"Xi", "Ξ"},    {"Pi", "Π"},         {"Sigma", "Σ"},
        {"Phi", "Φ"},   {"Psi", "Ψ"},     {"Omega", "Ω"},  {"cdot", "·"},  {"times", "×"},      {"leq", "≤"},
        {"le", "≤"},    {"geq", "≥"},     {"ge", "≥"},     {"neq", "≠"},   {"approx", "≈"},     {"pm", "±"},
        {"infty", "∞"}, {"partial", "∂"}, {"ldots", "…"},  {"cdots", "⋯"}, {"rightarrow", "→"}, {"to", "→"},
        {"quad", " "},  {"qquad", "  "},
    };
    for (const Pair& pair : table) {
        if (name == QLatin1String(pair.name)) {
            return QString::fromUtf8(pair.glyph);
        }
    }
    return {};
}
}

namespace explain::math {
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
    if (mark == QLatin1Char('+') || mark == QLatin1Char('-') || mark == QLatin1Char('=') || mark == QLatin1Char('/') ||
        mark == QLatin1Char('(') || mark == QLatin1Char(')') || mark == QLatin1Char('[') || mark == QLatin1Char(']') ||
        mark == QLatin1Char('|') || mark == QLatin1Char(',') || mark == QLatin1Char(':')) {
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
        }
        else {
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
    const int row    = add(Node{});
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
}
