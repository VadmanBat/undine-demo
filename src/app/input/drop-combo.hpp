// Created by Vadim on 22.10.2026.
#pragma once

#include <QAbstractItemView>
#include <QComboBox>
#include <QWheelEvent>

namespace window {
// The list opens under the field. The chosen row does not slide it.
class DropCombo : public QComboBox {
public:
    using QComboBox::QComboBox;

protected:
    void showPopup() override {
        QComboBox::showPopup();
        QWidget* popup = view() == nullptr ? nullptr : view()->parentWidget();
        if (popup == nullptr || popup == this || !popup->isWindow()) {
            return;
        }
        popup->move(mapToGlobal(QPoint(0, height())));
    }

    void wheelEvent(QWheelEvent* event) override { event->ignore(); }
};
}
