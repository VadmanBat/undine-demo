#pragma once
// Created by Vadim on 19.10.2026.

#include <QColor>
#include <QImage>
#include <QString>

namespace explain {
[[nodiscard]] QImage paint_math(const QString& tex, const QColor& color, qreal device_ratio);
}
