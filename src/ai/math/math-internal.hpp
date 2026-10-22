#pragma once
// Created by Vadim on 22.10.2026.

#include <QPainter>
#include <QString>
#include <QVector>
#include <utility>

namespace explain::math {
struct Node {
    enum class Kind { Atom, Row, Frac, Sqrt, Scripts };
    Kind kind = Kind::Atom;
    QString text;
    bool italic = true;
    QVector<int> kids;
    int sup       = -1;
    int sub       = -1;
    qreal width   = 0;
    qreal ascent  = 0;
    qreal descent = 0;
};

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

void measure(QVector<Node>& nodes, int index, qreal pixel);
void paint_node(QPainter& painter, QVector<Node>& nodes, int index, qreal x, qreal baseline, qreal pixel);
}
