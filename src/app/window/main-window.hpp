#pragma once
// Created by Vadim on 07.10.2026.

#include "app/input/query-mode.hpp"
#include "app/input/units.hpp"
#include "undine/state.hpp"

#include <array>
#include <QMainWindow>

class ExplainPanel;
class QComboBox;
class QDoubleSpinBox;
class QLabel;
class QPushButton;
class QTabBar;
class QTableWidget;
class QStackedWidget;
class QWidget;
class VesselView;

class MainWindow : public QMainWindow {
    Q_OBJECT

    static constexpr int RESULT_ROWS     = 17;
    static constexpr int DERIVATIVE_ROWS = 7;

    QueryMode mode_        = QueryMode::PressureTemperature;
    bool saturation_view_  = false;
    bool derivatives_view_ = false;
    double pressure_pa_    = 0.1e6;
    double temperature_k_  = 298.15;
    double enthalpy_j_     = 0;
    double entropy_j_      = 0;
    double vapor_fraction_ = 0;
    int pressure_unit_     = 0;
    int temperature_unit_  = 0;
    int enthalpy_unit_     = 0;
    int entropy_unit_      = 0;
    int quality_unit_      = 0;
    std::array<int, RESULT_ROWS> shown_unit_{};
    undine::State state_{};
    undine::Saturation saturation_{};

    QTabBar* tabs_                = nullptr;
    QStackedWidget* stack_        = nullptr;
    QWidget* work_                = nullptr;
    QWidget* pressure_row_        = nullptr;
    QWidget* temperature_row_     = nullptr;
    QLabel* pressure_margin_      = nullptr;
    QLabel* temperature_margin_   = nullptr;
    QWidget* enthalpy_row_        = nullptr;
    QWidget* entropy_row_         = nullptr;
    QWidget* quality_row_         = nullptr;
    QDoubleSpinBox* pressure_     = nullptr;
    QDoubleSpinBox* temperature_  = nullptr;
    QDoubleSpinBox* enthalpy_     = nullptr;
    QDoubleSpinBox* entropy_      = nullptr;
    QDoubleSpinBox* quality_      = nullptr;
    QComboBox* pressure_units_    = nullptr;
    QComboBox* temperature_units_ = nullptr;
    QComboBox* enthalpy_units_    = nullptr;
    QComboBox* entropy_units_     = nullptr;
    QComboBox* quality_units_     = nullptr;
    VesselView* vessel_           = nullptr;
    QTableWidget* results_        = nullptr;
    QPushButton* derivatives_     = nullptr;
    QLabel* derivatives_note_     = nullptr;
    QWidget* regions_page_        = nullptr;
    QTableWidget* regions_        = nullptr;
    int regions_tab_              = -1;
    ExplainPanel* explain_        = nullptr;

    void build_ui();
    QWidget* build_regions();
    void bind();
    void apply_mode();
    void recompute();
    void present();
    void rebuild_table();
    void refill();
    void rebuild_derivatives();
    void refill_derivatives();
    void mark_regions();
    void show_margins();
    void tune_spin(QDoubleSpinBox* spin, units::Quantity quantity, int unit, double si);
    [[nodiscard]] bool check_formulas();

public:
    explicit MainWindow(QWidget* parent = nullptr);

    [[nodiscard]] bool selfCheck();
    void startExplain();
};
