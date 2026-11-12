// Created by Vadim on 12.11.2026.
// Layout follows the IAPWS-IF97 p–T figure: regions 1–3 up to 800 °C, a break, then region 5.

#include "plot/region-chart.hpp"

#include "undine/constants.hpp"
#include "undine/if97.hpp"

#include <algorithm>
#include <cmath>
#include <QPainter>
#include <QPainterPath>
#include <QVector>

namespace plot {
namespace detail {
namespace {
constexpr double T_MIN = undine::TEMPERATURE_MIN;
constexpr double T_350 = undine::TEMPERATURE_REGION1;
constexpr double T_590 = 863.15;
constexpr double T_800 = undine::TEMPERATURE_REGION2;
constexpr double T_MAX = undine::TEMPERATURE_MAX;
constexpr double T_CRIT = undine::CRITICAL_TEMPERATURE;
constexpr double P_MAX = undine::PRESSURE_MAX;
constexpr double P_REGION5 = undine::PRESSURE_REGION5_MAX;

const QColor REGION_COLOR[] = {
    QColor(QStringLiteral("#3d9eea")), QColor(QStringLiteral("#e3943f")), QColor(QStringLiteral("#e24b4b")),
    QColor(QStringLiteral("#5ec2b7")), QColor(QStringLiteral("#ff7a59")),
};

struct Map {
    QRectF main;
    QRectF high;

    [[nodiscard]] QPointF main_at(double temperature, double pressure) const {
        const double x = main.left() + (temperature - T_MIN) / (T_800 - T_MIN) * main.width();
        const double y = main.bottom() - std::clamp(pressure, 0.0, P_MAX) / P_MAX * main.height();
        return {x, y};
    }

    [[nodiscard]] QPointF high_at(double temperature, double pressure) const {
        const double x = high.left() + (temperature - T_800) / (T_MAX - T_800) * high.width();
        const double y = high.bottom() - std::clamp(pressure, 0.0, P_MAX) / P_MAX * high.height();
        return {x, y};
    }

    [[nodiscard]] QPointF at(double temperature, double pressure) const {
        return temperature >= T_800 ? high_at(temperature, pressure) : main_at(temperature, pressure);
    }
};

[[nodiscard]] double boundary23(double temperature) noexcept {
    constexpr double n1 = 348.05185628969;
    constexpr double n2 = -1.1671859879975;
    constexpr double n3 = 0.0010192970039326;
    return (n1 + n2 * temperature + n3 * temperature * temperature) * 1.0e6;
}

[[nodiscard]] double saturation_at(double temperature) {
    if (temperature >= T_CRIT) {
        return undine::CRITICAL_PRESSURE;
    }
    const double pressure = undine::if97::saturationPressure(temperature);
    return std::isfinite(pressure) ? pressure : undine::PRESSURE_MIN;
}

void add_span(QPolygonF& polygon, const Map& map, double from, double to, int steps, bool along_saturation) {
    const double start = std::min(from, to);
    const double stop  = std::max(from, to);
    const bool forward = to >= from;
    for (int step = 0; step <= steps; ++step) {
        const double part = static_cast<double>(step) / steps;
        const double temperature = forward ? start + (stop - start) * part : stop - (stop - start) * part;
        const double pressure = along_saturation ? saturation_at(temperature) : boundary23(temperature);
        polygon.append(map.main_at(temperature, pressure));
    }
}

QString comma_number(double value, int decimals) {
    QString text = QString::number(std::abs(value), 'f', decimals);
    while (text.contains(QLatin1Char('.')) && (text.endsWith(QLatin1Char('0')) || text.endsWith(QLatin1Char('.')))) {
        const bool stop = text.endsWith(QLatin1Char('.'));
        text.chop(1);
        if (stop) {
            break;
        }
    }
    if (value < 0.0) {
        text.prepend(QLatin1Char('-'));
    }
    return text.replace(QLatin1Char('.'), QLatin1Char(','));
}

[[nodiscard]] bool lit(const Place& place, int region) noexcept {
    if (!place.known) {
        return false;
    }
    if (region == place.primary || (place.secondary > 0 && region == place.secondary)) {
        return true;
    }
    return region == 4 && place.on_saturation;
}

void fill_region(QPainter& painter, const QPolygonF& polygon, int region, bool hot) {
    QColor color = REGION_COLOR[region - 1];
    color.setAlpha(hot ? 220 : 132);
    painter.setPen(hot ? QPen(color.lighter(145), 2.0) : Qt::NoPen);
    painter.setBrush(color);
    painter.drawPolygon(polygon);
}

void badge(QPainter& painter, const QPointF& center, const QString& text) {
    painter.setPen(QPen(QColor(QStringLiteral("#12181f")), 1.0));
    painter.setBrush(QColor(255, 255, 255, 228));
    painter.drawEllipse(center, 12.0, 12.0);
    painter.setPen(QColor(QStringLiteral("#12181f")));
    painter.drawText(QRectF(center.x() - 12.0, center.y() - 12.0, 24.0, 24.0), Qt::AlignCenter, text);
}

void chevron(QPainter& painter, double x, double y) {
    painter.drawLine(QPointF(x, y - 7), QPointF(x + 8, y));
    painter.drawLine(QPointF(x + 8, y), QPointF(x, y + 7));
    painter.drawLine(QPointF(x + 5, y - 7), QPointF(x + 13, y));
    painter.drawLine(QPointF(x + 13, y), QPointF(x + 5, y + 7));
}
}

QString captionOf(const Place& place) {
    if (place.tab.isEmpty()) {
        return QStringLiteral("Точка появится после расчёта на вкладке свойств");
    }
    if (!place.known || !std::isfinite(place.pressure) || !std::isfinite(place.temperature)) {
        return QStringLiteral("Вкладка %1: точка вне диаграммы p–T").arg(place.tab);
    }
    const double megapascal = place.pressure * 1.0e-6;
    const int pressure_decimals = megapascal >= 10.0 ? 2 : megapascal >= 1.0 ? 3 : 4;
    const double celsius = place.temperature - 273.15;
    QString where;
    if (place.on_saturation) {
        where = QStringLiteral("области %1, %2 и кривая насыщения").arg(place.primary).arg(place.secondary);
    }
    else if (place.primary >= 1 && place.primary <= 5) {
        where = QStringLiteral("область %1").arg(place.primary);
    }
    else {
        where = QStringLiteral("вне областей");
    }
    return QStringLiteral("Вкладка %1 · %2 МПа · %3 °C · %4")
        .arg(place.tab, comma_number(megapascal, pressure_decimals), comma_number(celsius, 1), where);
}

void paintChart(QPainter& painter, const QSize& size, const Place& place) {
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.fillRect(QRect(QPoint(0, 0), size), QColor(QStringLiteral("#1c2633")));
    if (size.width() < 160 || size.height() < 140) {
        return;
    }
    const int left = 58;
    const int top = 28;
    const int right = 16;
    const int bottom = 36;
    const QRect plot(left, top, size.width() - left - right, size.height() - top - bottom);
    const int gap = 22;
    const int high_width = std::max(72, plot.width() * 26 / 100);
    const int main_width = plot.width() - gap - high_width;
    Map map;
    map.main = QRectF(plot.left(), plot.top(), main_width, plot.height());
    map.high = QRectF(plot.left() + main_width + gap, plot.top(), high_width, plot.height());

    QPolygonF region2;
    region2.append(map.main_at(T_MIN, 0.0));
    region2.append(map.main_at(T_800, 0.0));
    region2.append(map.main_at(T_800, P_MAX));
    region2.append(map.main_at(T_590, P_MAX));
    add_span(region2, map, T_590, T_350, 28, false);
    add_span(region2, map, T_350, T_MIN, 48, true);
    fill_region(painter, region2, 2, lit(place, 2));

    QPolygonF region1;
    region1.append(map.main_at(T_MIN, P_MAX));
    region1.append(map.main_at(T_350, P_MAX));
    region1.append(map.main_at(T_350, saturation_at(T_350)));
    add_span(region1, map, T_350, T_MIN, 48, true);
    fill_region(painter, region1, 1, lit(place, 1));

    QPolygonF region3;
    region3.append(map.main_at(T_350, P_MAX));
    region3.append(map.main_at(T_590, P_MAX));
    add_span(region3, map, T_590, T_350, 28, false);
    fill_region(painter, region3, 3, lit(place, 3));

    QPolygonF region5;
    region5.append(map.high_at(T_800, 0.0));
    region5.append(map.high_at(T_MAX, 0.0));
    region5.append(map.high_at(T_MAX, P_REGION5));
    region5.append(map.high_at(T_800, P_REGION5));
    fill_region(painter, region5, 5, lit(place, 5));

    QPolygonF saturation;
    add_span(saturation, map, T_MIN, T_CRIT, 64, true);
    QPen curve(REGION_COLOR[3], lit(place, 4) ? 3.2 : 1.8);
    curve.setCosmetic(true);
    painter.setPen(curve);
    painter.setBrush(Qt::NoBrush);
    painter.drawPolyline(saturation);

    QPolygonF boundary;
    add_span(boundary, map, T_350, T_590, 28, false);
    QPen seam(QColor(QStringLiteral("#f4fbff")), 1.2, Qt::DashLine);
    seam.setCosmetic(true);
    painter.setPen(seam);
    painter.drawPolyline(boundary);

    const QPen frame(QColor(QStringLiteral("#8ea0b5")), 1.0);
    painter.setPen(frame);
    painter.setBrush(Qt::NoBrush);
    painter.drawRect(map.main);
    painter.drawRect(map.high);
    painter.setPen(QPen(QColor(QStringLiteral("#8ea0b5")), 1.3));
    chevron(painter, map.main.right() + 4.0, map.main.center().y());
    chevron(painter, map.main.right() + 4.0, map.main.bottom());

    auto grid_y = [&](double pressure) {
        const QPointF point = map.main_at(T_MIN, pressure);
        painter.drawLine(QPointF(map.main.left(), point.y()), QPointF(map.main.right(), point.y()));
        return point;
    };
    painter.setPen(QPen(QColor(QStringLiteral("#2c3a4d")), 1.0));
    const QPointF p_sat = grid_y(16.5292e6);
    const QPointF p_50  = grid_y(50.0e6);
    const QPointF p_100 = map.main_at(T_MIN, P_MAX);
    painter.setPen(QColor(QStringLiteral("#c5d2e0")));
    auto label_y = [&](const QPointF& point, const QString& text) {
        painter.drawText(QRectF(0, point.y() - 8, map.main.left() - 4, 16), Qt::AlignRight | Qt::AlignVCenter, text);
    };
    label_y(p_sat, QStringLiteral("16,53"));
    label_y(p_50, QStringLiteral("50"));
    label_y(p_100, QStringLiteral("100"));
    painter.drawText(QRectF(0, map.main.top() - 16, map.main.left() + 36, 14), Qt::AlignLeft | Qt::AlignBottom,
                     QStringLiteral("p, МПа"));

    auto label_x = [&](double temperature, const QString& text, bool high) {
        const QPointF point = high ? map.high_at(temperature, 0.0) : map.main_at(temperature, 0.0);
        painter.drawText(QRectF(point.x() - 28, map.main.bottom() + 4, 56, 16), Qt::AlignHCenter | Qt::AlignTop, text);
    };
    label_x(T_MIN, QStringLiteral("0"), false);
    label_x(T_350, QStringLiteral("350"), false);
    label_x(T_590, QStringLiteral("590"), false);
    label_x(T_800, QStringLiteral("800"), false);
    label_x(T_MAX, QStringLiteral("2000"), true);
    painter.drawText(QRectF(map.high.right() - 52, map.high.bottom() + 18, 56, 16), Qt::AlignRight | Qt::AlignTop,
                     QStringLiteral("T, °C"));

    badge(painter, map.main_at(160.0 + 273.15, 60.0e6), QStringLiteral("1"));
    badge(painter, map.main_at(500.0 + 273.15, 8.0e6), QStringLiteral("2"));
    badge(painter, map.main_at(470.0 + 273.15, 70.0e6), QStringLiteral("3"));
    badge(painter, map.high_at(1400.0 + 273.15, 20.0e6), QStringLiteral("5"));
    const QPointF sat_label = map.main_at(250.0 + 273.15, saturation_at(250.0 + 273.15));
    badge(painter, sat_label + QPointF(0, 22), QStringLiteral("4"));

    const QPointF critical = map.main_at(T_CRIT, undine::CRITICAL_PRESSURE);
    painter.setPen(QPen(QColor(QStringLiteral("#f4fbff")), 1.4));
    painter.setBrush(QColor(QStringLiteral("#f4fbff")));
    painter.drawEllipse(critical, 3.2, 3.2);
    painter.drawText(critical + QPointF(6, -4), QStringLiteral("C"));
    const QPointF seam_label = map.main_at(780.0, boundary23(780.0));
    painter.setPen(QColor(QStringLiteral("#f4fbff")));
    painter.drawText(seam_label + QPointF(8, -6), QStringLiteral("p₂₃(T)"));

    if (place.known && place.temperature >= T_MIN && place.temperature <= T_MAX && place.pressure > 0.0 &&
        place.pressure <= P_MAX) {
        const QPointF point = map.at(place.temperature, place.pressure);
        painter.setPen(QPen(QColor(QStringLiteral("#12181f")), 2.0));
        painter.setBrush(QColor(QStringLiteral("#f4fbff")));
        painter.drawEllipse(point, 5.5, 5.5);
    }

    painter.setPen(QColor(QStringLiteral("#e7eef6")));
    painter.drawText(QRectF(left, 4, size.width() - left - right, 20), Qt::AlignLeft | Qt::AlignVCenter,
                     captionOf(place));
}
}
}
