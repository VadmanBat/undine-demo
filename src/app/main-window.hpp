#pragma once
// Created by Vadim on 07.10.2026.

#include "app/query-mode.hpp"
#include "undine/steam-tables.hpp"

#include <QMainWindow>

class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QFormLayout;
class QLabel;
class QTableWidget;
class VesselView;

class MainWindow : public QMainWindow {
    Q_OBJECT

    const undine::SteamTables& tables_;
    QComboBox* mode_             = nullptr;
    QDoubleSpinBox* pressure_    = nullptr;
    QDoubleSpinBox* temperature_ = nullptr;
    QDoubleSpinBox* quality_     = nullptr;
    QCheckBox* nearest_          = nullptr;
    QFormLayout* form_           = nullptr;
    VesselView* vessel_          = nullptr;
    QLabel* status_              = nullptr;
    QLabel* footer_              = nullptr;
    QTableWidget* results_       = nullptr;

    [[nodiscard]] QueryMode mode() const;
    void build_ui();
    void show_status(bool inside, bool nearest_mode, double pressure, double temperature, const undine::State& cache);
    void fill_state(const undine::State& cache, const undine::State& reference);
    void fill_saturation(const undine::Saturation& cache, const undine::Saturation& reference);
    void recompute();
    void apply_mode();

public:
    explicit MainWindow(const undine::SteamTables& tables, QWidget* parent = nullptr);

    [[nodiscard]] bool selfCheck();
};
