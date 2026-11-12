#pragma once
// Created by Vadim on 12.11.2026.

#include <QString>
#include <QWidget>

class QEvent;
class QPaintEvent;

namespace plot {
// Thermodynamic place taken from the last calculation tab.
struct Place {
    bool known        = false;
    bool on_saturation = false;
    QString tab;
    double pressure    = 0;
    double temperature = 0;
    int primary        = 0;
    int secondary      = 0;
};

// p–T diagram of IAPWS-IF97 regions 1–5, with the user's point and the active region lit.
class RegionChart : public QWidget {
    Place place_{};

protected:
    void paintEvent(QPaintEvent* event) override;

public:
    explicit RegionChart(QWidget* parent = nullptr);

    void setPlace(const Place& place);
    [[nodiscard]] const Place& place() const noexcept { return place_; }
};
}
