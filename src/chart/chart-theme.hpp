#pragma once
// Created by Vadim on 12.11.2026.
// Adapted from irbis chart theme. Colours follow the undine window, not the Fusion palette:
// the stylesheet is dark while QPalette stays light.

#include <QColor>
#include <QPen>

class QChart;
class QChartView;
class QValueAxis;

namespace chart_utils {
struct ChartTheme {
    QColor background;
    QColor plot;
    QColor text;
    QColor axis_line;
    QColor grid;
    QColor minor_grid;
    QColor guide;
    QColor legend_bg;
};

[[nodiscard]] inline ChartTheme currentTheme() {
    ChartTheme theme;
    theme.background = QColor(QStringLiteral("#1c2633"));
    theme.plot       = QColor(QStringLiteral("#121820"));
    theme.text       = QColor(QStringLiteral("#e7eef6"));
    theme.axis_line  = QColor(QStringLiteral("#8ea0b5"));
    theme.grid       = QColor(QStringLiteral("#2c3a4d"));
    theme.minor_grid = QColor(QStringLiteral("#243040"));
    theme.guide      = QColor(QStringLiteral("#c0c8d4"));
    theme.legend_bg  = QColor(QStringLiteral("#1c2633"));
    return theme;
}

[[nodiscard]] inline QPen penForIndex(std::size_t index) {
    static const QColor colors[6] = {
        QColor(QStringLiteral("#6cb6ff")), QColor(QStringLiteral("#ffb04a")), QColor(QStringLiteral("#5ddf5d")),
        QColor(QStringLiteral("#ff6b6b")), QColor(QStringLiteral("#c4a0ff")), QColor(QStringLiteral("#e0b080")),
    };
    return QPen(colors[index % 6], 2.0);
}

[[nodiscard]] inline QPen guidePen(const ChartTheme& theme) {
    QPen pen(theme.guide, 1.25);
    pen.setCosmetic(true);
    pen.setStyle(Qt::DashLine);
    return pen;
}

void applyAxisTheme(QValueAxis* axis, const ChartTheme& theme);
void applyChartTheme(QChart* chart, QChartView* view = nullptr);
}
