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

inline QString delta_text(double cache, double reference) {
    if (!std::isfinite(cache) || !std::isfinite(reference)) {
        return QStringLiteral("—");
    }
    return QString::number(cache - reference, 'g', 7);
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

inline double mega(double pascal) {
    return pascal / 1e6;
}

inline double celsius(double kelvin) {
    return kelvin - 273.15;
}

inline double kilo(double joule) {
    return joule / 1000.0;
}
}
