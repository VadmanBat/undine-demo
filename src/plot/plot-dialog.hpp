#pragma once
// Created by Vadim on 12.11.2026.

#include "plot/sample.hpp"

#include <array>
#include <QDialog>

class ChartPanel;
class Q3DSurface;
class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QLabel;
class QStackedWidget;
class QSurface3DSeries;
class QTabBar;
class QWidget;

namespace plot {
class PlotDialog : public QDialog {
    static constexpr int MODE_COUNT = static_cast<int>(QueryMode::Assistant);

    // One input of the active tab. A variable sweeps min…max. A constant is a single value.
    struct Bound {
        bool variable = true;
        double minimum = 0;
        double maximum = 0;
        double value   = 0;
    };

    struct TabInput {
        bool seeded = false;
        Bound first{};
        Bound second{};
    };

    struct ParameterRow {
        QWidget* host             = nullptr;
        QCheckBox* variable       = nullptr;
        QLabel* title             = nullptr;
        QLabel* min_caption       = nullptr;
        QLabel* max_caption       = nullptr;
        QLabel* value_caption     = nullptr;
        QDoubleSpinBox* minimum   = nullptr;
        QDoubleSpinBox* maximum   = nullptr;
        QDoubleSpinBox* value     = nullptr;
    };

    Setup setup_{};
    QueryMode mode_ = QueryMode::PressureTemperature;
    bool ready_     = false;
    bool filled_    = false;
    std::array<TabInput, MODE_COUNT> inputs_{};

    QTabBar* tabs_ = nullptr;
    ParameterRow first_{};
    ParameterRow second_{};
    QComboBox* property_ = nullptr;
    QComboBox* unit_     = nullptr;
    QLabel* status_      = nullptr;
    QStackedWidget* stack_    = nullptr;
    ChartPanel* chart_        = nullptr;
    QWidget* surface_host_    = nullptr;
    Q3DSurface* surface_      = nullptr;
    QSurface3DSeries* series_ = nullptr;

    void make_row(ParameterRow& row, const QString& name);
    void fill_properties();
    void refill_units();
    void select_mode(QueryMode mode);
    void capture();
    void show_parameters();
    void show_row(ParameterRow& row, const Axis& axis, bool pair);
    void guard_variable(ParameterRow& changed, ParameterRow& other);
    void arm(QDoubleSpinBox* spin, const Axis& axis, double si);
    [[nodiscard]] double read_si(const QDoubleSpinBox* spin, const Axis& axis) const;
    void build();
    void ensure_surface();
    void draw_line(const LinePlot& plot, double view_x0, double view_x1);
    void draw_surface(const SurfacePlot& plot);

public:
    explicit PlotDialog(QWidget* parent = nullptr);
};
}
