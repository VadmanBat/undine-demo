// Created by Vadim on 19.10.2026.

#include "ai/chat/chat-view.hpp"

#include "ai/math/math-paint.hpp"

#include <algorithm>
#include <cmath>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QResizeEvent>
#include <QScrollArea>
#include <QScrollBar>
#include <QSizePolicy>
#include <QTextBlockFormat>
#include <QTextBrowser>
#include <QTextCursor>
#include <QTimer>
#include <QUrl>
#include <QVBoxLayout>

namespace {
void insert_formula(QTextDocument* document, QTextCursor& cursor, const QString& tex, const QColor& color, qreal ratio,
                    bool display, int& serial) {
    const QImage image = explain::paint_math(tex, color, ratio);
    if (image.isNull()) {
        cursor.insertText(tex.trimmed().isEmpty() ? QString() : tex);
        return;
    }
    const QString name = QStringLiteral("math://%1").arg(serial++);
    document->addResource(QTextDocument::ImageResource, QUrl(name), image);
    QTextImageFormat format;
    format.setName(name);
    format.setWidth(image.width() / image.devicePixelRatio());
    format.setHeight(image.height() / image.devicePixelRatio());
    if (!display) {
        cursor.insertImage(format);
        return;
    }
    QTextBlockFormat centered;
    centered.setAlignment(Qt::AlignHCenter);
    cursor.insertBlock(centered);
    cursor.insertImage(format);
    QTextBlockFormat left;
    left.setAlignment(Qt::AlignLeft);
    cursor.insertBlock(left);
}

void write_rich(QTextBrowser* view, const QString& text, const QColor& color, int width) {
    QTextDocument* document = view->document();
    document->clear();
    document->setDocumentMargin(2);
    QTextCursor cursor(document);
    QTextCharFormat base;
    base.setForeground(color);
    QFont font(QStringLiteral("Segoe UI"));
    font.setPixelSize(15);
    base.setFont(font);
    cursor.setCharFormat(base);
    const qreal ratio = std::max(1.0, view->devicePixelRatioF());
    int serial        = 0;
    bool bold         = false;
    qsizetype index   = 0;
    while (index < text.size()) {
        if (text.mid(index, 2) == QLatin1String("$$")) {
            const int end = text.indexOf(QStringLiteral("$$"), index + 2);
            if (end < 0) {
                cursor.insertText(text.mid(index), base);
                break;
            }
            insert_formula(document, cursor, text.mid(index + 2, end - index - 2), color, ratio, true, serial);
            index = end + 2;
            continue;
        }
        if (text.mid(index, 2) == QLatin1String("\\(") || text.mid(index, 2) == QLatin1String("\\[")) {
            const bool display  = text.at(index + 1) == QLatin1Char('[');
            const QString close = display ? QStringLiteral("\\]") : QStringLiteral("\\)");
            index += 2;
            const int end = text.indexOf(close, index);
            if (end < 0) {
                cursor.insertText(text.mid(index - 2), base);
                break;
            }
            insert_formula(document, cursor, text.mid(index, end - index), color, ratio, display, serial);
            index = end + close.size();
            continue;
        }
        if (text.at(index) == QLatin1Char('$')) {
            const int end = text.indexOf(QLatin1Char('$'), index + 1);
            if (end < 0) {
                cursor.insertText(text.mid(index), base);
                break;
            }
            insert_formula(document, cursor, text.mid(index + 1, end - index - 1), color, ratio, false, serial);
            index = end + 1;
            continue;
        }
        if (text.mid(index, 2) == QLatin1String("**")) {
            bold                   = !bold;
            QTextCharFormat format = base;
            format.setFontWeight(bold ? QFont::DemiBold : QFont::Normal);
            cursor.setCharFormat(format);
            index += 2;
            continue;
        }
        const qsizetype markers[] = {
            text.indexOf(QStringLiteral("$$"), index),  text.indexOf(QLatin1Char('$'), index),
            text.indexOf(QStringLiteral("\\("), index), text.indexOf(QStringLiteral("\\["), index),
            text.indexOf(QStringLiteral("**"), index),  text.indexOf(QLatin1Char('\n'), index),
        };
        qsizetype next = text.size();
        for (const qsizetype marker : markers) {
            if (marker >= 0) {
                next = std::min(next, marker);
            }
        }
        if (next == index && text.at(index) == QLatin1Char('\n')) {
            cursor.insertBlock();
            cursor.setCharFormat(base);
            if (bold) {
                QTextCharFormat format = base;
                format.setFontWeight(QFont::DemiBold);
                cursor.setCharFormat(format);
            }
            ++index;
            continue;
        }
        cursor.insertText(text.mid(index, next - index), cursor.charFormat());
        index = next;
    }
    document->setTextWidth(std::max(40, width));
    const int height = std::max(24, int(std::ceil(document->size().height())) + 2);
    view->setFixedHeight(height);
}

QTextBrowser* make_view(QWidget* parent) {
    auto* view = new QTextBrowser(parent);
    view->setObjectName(QStringLiteral("msg"));
    view->setFrameShape(QFrame::NoFrame);
    view->setOpenLinks(false);
    view->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    view->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    view->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    view->viewport()->setAutoFillBackground(false);
    view->setStyleSheet(QStringLiteral("QTextBrowser { background: transparent; border: none; color: #e7eef6; }"));
    return view;
}
}

ChatTranscript::ChatTranscript(QWidget* parent) : QWidget(parent) {
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    scroll_ = new QScrollArea(this);
    scroll_->setObjectName(QStringLiteral("chatScroll"));
    scroll_->setWidgetResizable(true);
    scroll_->setFrameShape(QFrame::NoFrame);
    scroll_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    host_ = new QWidget(scroll_);
    host_->setObjectName(QStringLiteral("chatHost"));
    column_ = new QVBoxLayout(host_);
    column_->setContentsMargins(4, 8, 4, 8);
    column_->setSpacing(2);
    empty_             = new QWidget(host_);
    auto* empty_layout = new QVBoxLayout(empty_);
    empty_layout->setContentsMargins(24, 48, 24, 12);
    empty_layout->setSpacing(8);
    auto* hint = new QLabel(QStringLiteral("Спросите про воду и водяной пар"), empty_);
    hint->setAlignment(Qt::AlignHCenter);
    hint->setWordWrap(true);
    hint->setStyleSheet(QStringLiteral("font-size: 16px; color: #c5d0dc; background: transparent;"));
    empty_layout->addWidget(hint);
    column_->addWidget(empty_);
    column_->addStretch(1);
    scroll_->setWidget(host_);
    layout->addWidget(scroll_);
    host_->setStyleSheet(QStringLiteral("background: #12181f;"));
    scroll_->viewport()->setStyleSheet(QStringLiteral("background: #12181f;"));
}

void ChatTranscript::appendUser(const QString& text) {
    append_row(true, text);
}

void ChatTranscript::appendAssistant(const QString& text) {
    thought_ = nullptr;
    append_row(false, text);
}

void ChatTranscript::setThought(const QString& text) {
    const QString body = text.trimmed();
    if (body.isEmpty()) {
        if (thought_ != nullptr) {
            column_->removeWidget(thought_);
            thoughts_.removeOne(thought_);
            thought_->deleteLater();
            thought_ = nullptr;
        }
        if (rows_.isEmpty() && thoughts_.isEmpty()) {
            empty_->show();
        }
        return;
    }
    empty_->hide();
    if (thought_ == nullptr) {
        auto* label = new QLabel(host_);
        label->setWordWrap(true);
        label->setTextInteractionFlags(Qt::TextSelectableByMouse);
        label->setAlignment(Qt::AlignLeft | Qt::AlignTop);
        label->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Minimum);
        label->setStyleSheet(
            QStringLiteral("QLabel { color: #8b9cb0; font-size: 13px; background: transparent; "
                           "padding: 2px 8px 8px 12px; margin-left: 16px; border-left: 2px solid #2c3a4a; }"));
        column_->insertWidget(column_->count() - 1, label);
        thoughts_.append(label);
        thought_ = label;
    }
    thought_->setText(body);
    layout_rows();
    scroll_down();
}

void ChatTranscript::clearLog() {
    for (const Row& row : rows_) {
        column_->removeWidget(row.wrap);
        row.wrap->deleteLater();
    }
    rows_.clear();
    for (QWidget* thought : thoughts_) {
        column_->removeWidget(thought);
        thought->deleteLater();
    }
    thoughts_.clear();
    thought_ = nullptr;
    empty_->show();
}

void ChatTranscript::append_row(bool user, const QString& text) {
    empty_->hide();
    Row row;
    row.user   = user;
    row.text   = text;
    row.wrap   = new QWidget(host_);
    auto* line = new QHBoxLayout(row.wrap);
    line->setContentsMargins(8, 6, 8, 6);
    line->setSpacing(0);
    row.view = make_view(row.wrap);
    if (user) {
        auto* bubble = new QFrame(row.wrap);
        bubble->setObjectName(QStringLiteral("userBubble"));
        auto* inside = new QVBoxLayout(bubble);
        inside->setContentsMargins(12, 8, 12, 8);
        inside->addWidget(row.view);
        line->addStretch(1);
        line->addWidget(bubble, 0, Qt::AlignTop);
    }
    else {
        line->addWidget(row.view, 1);
        line->addSpacing(28);
    }
    column_->insertWidget(column_->count() - 1, row.wrap);
    rows_.append(row);
    layout_rows();
    scroll_down();
}

void ChatTranscript::layout_rows() {
    const int viewport = std::max(280, scroll_->viewport()->width());
    for (QWidget* thought : thoughts_) {
        thought->setMaximumWidth(std::max(180, viewport - 36));
    }
    for (Row& row : rows_) {
        const int outer = row.user ? std::max(180, int(viewport * 0.72)) : std::max(180, viewport - 48);
        const int inner = outer - (row.user ? 28 : 8);
        const QColor color(0xe7, 0xee, 0xf6);
        write_rich(row.view, row.text, color, inner);
        if (!row.user) {
            row.view->setMinimumWidth(0);
            row.view->setMaximumWidth(inner);
            continue;
        }
        const int ideal = std::min(inner, int(std::ceil(row.view->document()->idealWidth())) + 8);
        write_rich(row.view, row.text, color, ideal);
        row.view->setFixedWidth(ideal + 4);
    }
}

void ChatTranscript::scroll_down() {
    QTimer::singleShot(0, this, [this] {
        if (scroll_ == nullptr || scroll_->verticalScrollBar() == nullptr) {
            return;
        }
        scroll_->verticalScrollBar()->setValue(scroll_->verticalScrollBar()->maximum());
    });
}

void ChatTranscript::resizeEvent(QResizeEvent* event) {
    QWidget::resizeEvent(event);
    layout_rows();
}
