// Created by Vadim on 07.10.2026.
#pragma once

#include "app/input/query-mode.hpp"
#include "app/input/units.hpp"
#include "plot/sample.hpp"
#include "undine/state.hpp"

#include <array>
#include <cstdint>
#include <vector>
#include <QMainWindow>

class ExplainPanel;
namespace plot {
class PlotDialog;
class RegionChart;
}
class QButtonGroup;
class QComboBox;
class QDoubleSpinBox;
class QLabel;
class QTabBar;
class QTableWidget;
class QStackedWidget;
class QWidget;
class VesselView;

// The first sheet lists every property in the same order. The others follow the usual
// split for water and steam: state, thermal, caloric, transport, the point derivatives,
// and the saturation-curve slopes.
enum class TableView : std::uint8_t { All, State, Thermal, Caloric, Transport, Derivatives };

class MainWindow : public QMainWindow {
    Q_OBJECT

    static constexpr int UNIT_SLOTS                 = 24;
    static constexpr int STATE_DERIVATIVE_ROWS      = 12;
    static constexpr int SATURATION_DERIVATIVE_ROWS = 5;
    static constexpr int DERIVATIVE_ROWS            = STATE_DERIVATIVE_ROWS + SATURATION_DERIVATIVE_ROWS;
    static constexpr int INPUT_COUNT                = static_cast<int>(QueryMode::Assistant);
    static constexpr int PLOT_WINDOWS               = 10;

    // One copy of the typed values per property tab. The spins show the active copy.
    struct TabInput {
        double pressure    = 0.1e6;
        double temperature = 298.15;
        double enthalpy    = 0;
        double entropy     = 0;
        double quality     = 0;
    };

    QueryMode mode_        = QueryMode::PressureTemperature;
    bool saturation_view_  = false;
    TableView table_view_  = TableView::All;
    TableView built_view_  = TableView::Derivatives;
    double pressure_pa_    = 0.1e6;
    double temperature_k_  = 298.15;
    double enthalpy_j_     = 0;
    double entropy_j_      = 0;
    double vapor_fraction_ = 0;
    std::array<TabInput, INPUT_COUNT> inputs_{};
    int pressure_unit_    = 0;
    int temperature_unit_ = 0;
    int enthalpy_unit_    = 0;
    int entropy_unit_     = 0;
    int quality_unit_     = 0;
    std::array<int, UNIT_SLOTS> shown_unit_{};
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
    QButtonGroup* views_          = nullptr;
    QWidget* regions_page_        = nullptr;
    QTableWidget* regions_        = nullptr;
    plot::RegionChart* region_chart_ = nullptr;
    std::vector<plot::PlotDialog*> plot_dialogs_;
    int regions_tab_              = -1;
    ExplainPanel* explain_        = nullptr;

    void build_ui();
    QWidget* build_regions();
    void bind();
    void apply_mode();
    void recompute();
    void present();
    void open_plot();
    void remember_place();
    [[nodiscard]] plot::Setup plot_setup() const;
    void rebuild_table();
    void refill();
    void place_derivative_labels(int first_row);
    void rebuild_derivatives();
    void refill_derivatives(int first_row);
    void fit_regions();
    void mark_regions();
    void show_margins();
    void tune_spin(QDoubleSpinBox* spin, units::Quantity quantity, int unit, double si);
    void store_tab();
    void load_tab();
    [[nodiscard]] bool check_formulas();

public:
    explicit MainWindow(QWidget* parent = nullptr);
    ~MainWindow() override;

    [[nodiscard]] bool selfCheck();
    void startExplain();
};
