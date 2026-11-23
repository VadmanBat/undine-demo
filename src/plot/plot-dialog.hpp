#pragma once
// Created by Vadim on 12.11.2026.

#include "plot/sample.hpp"

#include <QDialog>

class ChartPanel;
class Q3DSurface;
class QComboBox;
class QDoubleSpinBox;
class QLabel;
class QRadioButton;
class QStackedWidget;
class QSurface3DSeries;
class QWidget;

namespace plot {
class PlotDialog : public QDialog {
    Setup setup_{};
    bool ready_ = false;
    bool filled_ = false;

    QComboBox* property_      = nullptr;
    QComboBox* unit_          = nullptr;
    QRadioButton* flat_       = nullptr;
    QRadioButton* spatial_    = nullptr;
    QComboBox* vary_          = nullptr;
    QWidget* sweep_row_       = nullptr;
    QWidget* window_box_      = nullptr;
    QLabel* domain_hint_      = nullptr;
    QLabel* fixed_label_      = nullptr;
    QDoubleSpinBox* fixed_    = nullptr;
    QLabel* range_a_          = nullptr;
    QLabel* range_b_          = nullptr;
    QLabel* to_a_             = nullptr;
    QLabel* to_b_             = nullptr;
    QDoubleSpinBox* min_a_    = nullptr;
    QDoubleSpinBox* max_a_    = nullptr;
    QDoubleSpinBox* min_b_    = nullptr;
    QDoubleSpinBox* max_b_    = nullptr;
    QLabel* status_           = nullptr;
    QStackedWidget* stack_    = nullptr;
    ChartPanel* chart_        = nullptr;
    QWidget* surface_host_    = nullptr;
    Q3DSurface* surface_      = nullptr;
    QSurface3DSeries* series_ = nullptr;

    void fill_properties();
    void refill_units();
    void apply_defaults();
    void show_fields();
    void arm(QDoubleSpinBox* spin, const Axis& axis, double si);
    [[nodiscard]] double read_si(const QDoubleSpinBox* spin, const Axis& axis) const;
    void track_fixed();
    void build();
    void ensure_surface();
    void draw_line(const LinePlot& plot, double view_x0, double view_x1);
    void draw_surface(const SurfacePlot& plot);

public:
    explicit PlotDialog(QWidget* parent = nullptr);

    void setSetup(const Setup& setup);
};
}
