#pragma once
// Created by Vadim on 19.10.2026.

#include <QVector>
#include <QWidget>

class QLabel;
class QScrollArea;
class QTextBrowser;
class QVBoxLayout;
class QWidget;

class ChatTranscript : public QWidget {
    Q_OBJECT

    struct Row {
        bool user = false;
        QString text;
        QWidget* wrap      = nullptr;
        QTextBrowser* view = nullptr;
    };

    QScrollArea* scroll_ = nullptr;
    QWidget* host_       = nullptr;
    QVBoxLayout* column_ = nullptr;
    QWidget* empty_      = nullptr;
    QLabel* thought_     = nullptr;
    QVector<Row> rows_;
    QVector<QWidget*> thoughts_;

    void append_row(bool user, const QString& text);
    void layout_rows();
    void scroll_down();

protected:
    void resizeEvent(QResizeEvent* event) override;

public:
    explicit ChatTranscript(QWidget* parent = nullptr);

    void appendUser(const QString& text);
    void appendAssistant(const QString& text);
    void setThought(const QString& text);
    void clearLog();
};
