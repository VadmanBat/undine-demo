#pragma once
// Created by Vadim on 07.10.2026.

#include "undine/phase.hpp"

#include <cmath>
#include <QColor>
#include <QString>
#include <QTableWidgetItem>

namespace window {
inline QString number_text(double value) {
    if (!std::isfinite(value)) {
        return QStringLiteral("—");
    }
    return QString::number(value, 'g', 7);
}

inline QString phase_name(undine::Phase phase) {
    switch (phase) {
        case undine::Phase::Liquid:
            return QStringLiteral("Жидкость");
        case undine::Phase::Vapor:
            return QStringLiteral("Пар");
        case undine::Phase::Supercritical:
            return QStringLiteral("Сверхкритическое");
        case undine::Phase::TwoPhase:
            return QStringLiteral("Двухфазное");
        case undine::Phase::OutOfRange:
            return QStringLiteral("Вне диапазона");
    }
    return QStringLiteral("Вне диапазона");
}

inline QColor phase_color(undine::Phase phase) {
    switch (phase) {
        case undine::Phase::Liquid:
            return QColor(QStringLiteral("#3d9eea"));
        case undine::Phase::Vapor:
            return QColor(QStringLiteral("#e3943f"));
        case undine::Phase::Supercritical:
            return QColor(QStringLiteral("#d6c07a"));
        case undine::Phase::TwoPhase:
            return QColor(QStringLiteral("#5ec2b7"));
        case undine::Phase::OutOfRange:
            return QColor(QStringLiteral("#e06c75"));
    }
    return QColor(QStringLiteral("#e06c75"));
}

inline QTableWidgetItem* text_item(const QString& text) {
    auto* item = new QTableWidgetItem(text);
    item->setFlags(Qt::ItemIsEnabled);
    return item;
}

inline QString region_text(int region) {
    if (region <= 0) {
        return QStringLiteral("—");
    }
    return QString::number(region);
}
}
