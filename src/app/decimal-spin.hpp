#pragma once
// Created by Vadim on 22.10.2026.

#include <QDoubleSpinBox>
#include <QKeyEvent>
#include <QLocale>

namespace window {
// Russian decimal comma. A typed or pasted dot is the same separator.
class DecimalSpin : public QDoubleSpinBox {
public:
    explicit DecimalSpin(QWidget* parent = nullptr) : QDoubleSpinBox(parent) {
        QLocale locale(QLocale::Russian);
        locale.setNumberOptions(QLocale::RejectGroupSeparator);
        setLocale(locale);
        setGroupSeparatorShown(false);
    }

protected:
    void keyPressEvent(QKeyEvent* event) override {
        const QString typed = event->text();
        if (typed == QLatin1String(".") || typed == QLatin1String(",")) {
            const QString mark = locale().decimalPoint();
            const int key =
                mark == QLatin1String(",") ? static_cast<int>(Qt::Key_Comma) : static_cast<int>(Qt::Key_Period);
            QKeyEvent replaced(event->type(), key, event->modifiers(), mark);
            QDoubleSpinBox::keyPressEvent(&replaced);
            return;
        }
        QDoubleSpinBox::keyPressEvent(event);
    }

    QValidator::State validate(QString& text, int& pos) const override {
        text = normalized(text);
        return QDoubleSpinBox::validate(text, pos);
    }

    double valueFromText(const QString& text) const override { return QDoubleSpinBox::valueFromText(normalized(text)); }

private:
    QString normalized(QString text) const {
        const QString mark = locale().decimalPoint();
        text.replace(QLatin1String("."), mark);
        text.replace(QLatin1String(","), mark);
        return text;
    }
};
}
