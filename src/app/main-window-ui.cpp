// Created by Vadim on 07.10.2026.

#include "ai/explain-panel.hpp"
#include "ai/llama-session.hpp"
#include "app/main-window.hpp"
#include "vessel/vessel-view.hpp"

#include <QAbstractItemView>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFrame>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QStackedWidget>
#include <QTabBar>
#include <QTableWidget>
#include <QVBoxLayout>

namespace {
const char* STYLE = R"(
QWidget {
    background: #12181f;
    color: #e7eef6;
    font-family: "Segoe UI";
    font-size: 13px;
}
QMainWindow { background: #12181f; }
QFrame#panel, QWidget#panel {
    background: #1c2633;
    border: 1px solid #2c3a4d;
    border-radius: 8px;
}
QLabel#symbol {
    color: #e0a15a;
    font-family: "Segoe UI";
    font-size: 18px;
    font-weight: 600;
}
QLabel#muted { color: #8ea0b5; }
QDoubleSpinBox, QComboBox {
    background: #0f141b;
    color: #e7eef6;
    border: 1px solid #2c3a4d;
    border-radius: 4px;
    padding: 4px 8px;
    font-family: Consolas;
    min-height: 22px;
}
QComboBox::drop-down { border: none; width: 18px; }
QComboBox QAbstractItemView {
    background: #0f141b;
    color: #e7eef6;
    selection-background-color: #2e4258;
    border: 1px solid #2c3a4d;
}
QTabBar::tab {
    background: #1c2633;
    color: #8ea0b5;
    border: 1px solid #2c3a4d;
    border-bottom: none;
    border-top-left-radius: 6px;
    border-top-right-radius: 6px;
    padding: 8px 12px;
    margin-right: 4px;
}
QTabBar::tab:selected { background: #243447; color: #e7eef6; }
QTabBar::tab:hover { color: #e7eef6; }
QTableWidget {
    background: #1c2633;
    alternate-background-color: #18212c;
    color: #e7eef6;
    gridline-color: #2c3a4d;
    font-family: Consolas;
    border: none;
}
QHeaderView::section {
    background: #0f141b;
    color: #8ea0b5;
    border: none;
    border-bottom: 1px solid #2c3a4d;
    padding: 6px;
    font-family: "Segoe UI";
}
QPlainTextEdit, QLineEdit {
    background: #0f141b;
    color: #e7eef6;
    border: 1px solid #2c3a4d;
    border-radius: 4px;
    padding: 6px;
    selection-background-color: #2e4258;
}
QPushButton {
    background: #243447;
    color: #e7eef6;
    border: 1px solid #3c5168;
    border-radius: 4px;
    padding: 6px 14px;
}
QPushButton:hover { background: #2e4258; }
QPushButton:disabled { color: #6d7d90; background: #1a2430; }
QWidget#chatRoot { background: #12181f; border: none; }
QScrollArea#chatScroll { border: none; background: #12181f; }
QFrame#userBubble { background: #243447; border: none; border-radius: 18px; }
QWidget#composer {
    background: #0f141b;
    border: 1px solid #3c5168;
    border-radius: 24px;
}
QPlainTextEdit#composerEdit {
    background: transparent;
    border: none;
    padding: 2px 4px;
    selection-background-color: #2e4258;
}
QTextBrowser#msg {
    background: transparent;
    border: none;
    color: #e7eef6;
    font-size: 15px;
}
QPushButton#sendBtn {
    background: #e7eef6;
    color: #12181f;
    border: none;
    border-radius: 16px;
    padding: 0px;
    min-width: 32px;
    max-width: 32px;
    min-height: 32px;
    max-height: 32px;
}
QPushButton#sendBtn:hover { background: #ffffff; }
QPushButton#sendBtn:disabled { background: #2a3544; color: #6d7d90; }
QPushButton#newChat, QPushButton#modeBtn {
    background: transparent;
    border: 1px solid #3c5168;
    border-radius: 16px;
    padding: 4px 12px;
}
QPushButton#modeBtn:checked {
    background: #e7eef6;
    color: #12181f;
    border-color: #e7eef6;
}
QPushButton#newChat:hover, QPushButton#modeBtn:hover { background: #243447; }
QPushButton#modeBtn:checked:hover { background: #ffffff; color: #12181f; }
)";

QDoubleSpinBox* make_spin(QWidget* parent) {
    auto* spin = new QDoubleSpinBox(parent);
    spin->setGroupSeparatorShown(false);
    spin->setKeyboardTracking(true);
    return spin;
}

QComboBox* make_units(QWidget* parent, units::Quantity quantity) {
    auto* box = new QComboBox(parent);
    box->setFixedWidth(148);
    const int n = units::count(quantity);
    for (int index = 0; index < n; ++index) {
        box->addItem(QString::fromUtf8(units::label(quantity, index)));
    }
    return box;
}

QWidget* make_row(QWidget* parent, const QString& symbol, const QString& tip, QDoubleSpinBox* spin, QComboBox* units) {
    auto* row    = new QWidget(parent);
    auto* layout = new QHBoxLayout(row);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(8);
    auto* mark = new QLabel(symbol, row);
    mark->setObjectName(QStringLiteral("symbol"));
    mark->setToolTip(tip);
    mark->setFixedWidth(28);
    mark->setAlignment(Qt::AlignCenter);
    layout->addWidget(mark);
    layout->addWidget(spin, 1);
    layout->addWidget(units);
    return row;
}

void add_mode(QTabBar* tabs, const QString& label, const QString& tip) {
    const int index = tabs->addTab(label);
    tabs->setTabToolTip(index, tip);
}
}

void MainWindow::build_ui() {
    setWindowTitle(QStringLiteral("Ундина — вода и водяной пар"));
    resize(1180, 820);
    setStyleSheet(QLatin1String(STYLE));

    auto* central = new QWidget(this);
    auto* root    = new QVBoxLayout(central);
    root->setContentsMargins(16, 12, 16, 16);
    root->setSpacing(12);

    tabs_ = new QTabBar(central);
    tabs_->setDocumentMode(true);
    tabs_->setExpanding(false);
    tabs_->setDrawBase(false);
    tabs_->setUsesScrollButtons(true);
    add_mode(tabs_, QStringLiteral("P, T"), QStringLiteral("Давление и температура"));
    add_mode(tabs_, QStringLiteral("P, h"), QStringLiteral("Давление и энтальпия"));
    add_mode(tabs_, QStringLiteral("P, s"), QStringLiteral("Давление и энтропия"));
    add_mode(tabs_, QStringLiteral("h, s"), QStringLiteral("Энтальпия и энтропия"));
    add_mode(tabs_, QStringLiteral("P, x"), QStringLiteral("Давление и паросодержание"));
    add_mode(tabs_, QStringLiteral("T, x"), QStringLiteral("Температура и паросодержание"));
    add_mode(tabs_, QStringLiteral("насыщ. P"), QStringLiteral("Насыщение по давлению"));
    add_mode(tabs_, QStringLiteral("насыщ. T"), QStringLiteral("Насыщение по температуре"));
    const bool assistant = models_directory_present();
    if (assistant) {
        add_mode(tabs_, QStringLiteral("ИИ"), QStringLiteral("Вода и водяной пар"));
    }
    root->addWidget(tabs_);

    stack_ = new QStackedWidget(central);
    root->addWidget(stack_, 1);

    work_         = new QWidget(stack_);
    auto* columns = new QHBoxLayout(work_);
    columns->setContentsMargins(0, 0, 0, 0);
    columns->setSpacing(12);

    auto* inputs = new QFrame(work_);
    inputs->setObjectName(QStringLiteral("panel"));
    inputs->setFixedWidth(420);
    auto* inputs_layout = new QVBoxLayout(inputs);
    inputs_layout->setContentsMargins(16, 16, 16, 16);
    inputs_layout->setSpacing(10);

    pressure_          = make_spin(inputs);
    temperature_       = make_spin(inputs);
    enthalpy_          = make_spin(inputs);
    entropy_           = make_spin(inputs);
    quality_           = make_spin(inputs);
    pressure_units_    = make_units(inputs, units::Quantity::Pressure);
    temperature_units_ = make_units(inputs, units::Quantity::Temperature);
    enthalpy_units_    = make_units(inputs, units::Quantity::Enthalpy);
    entropy_units_     = make_units(inputs, units::Quantity::Entropy);
    quality_units_     = make_units(inputs, units::Quantity::Quality);
    tune_spin(pressure_, units::Quantity::Pressure, pressure_unit_, pressure_pa_);
    tune_spin(temperature_, units::Quantity::Temperature, temperature_unit_, temperature_k_);
    tune_spin(enthalpy_, units::Quantity::Enthalpy, enthalpy_unit_, enthalpy_j_);
    tune_spin(entropy_, units::Quantity::Entropy, entropy_unit_, entropy_j_);
    tune_spin(quality_, units::Quantity::Quality, quality_unit_, vapor_fraction_);

    pressure_row_ = make_row(inputs, QStringLiteral("P"), QStringLiteral("Давление"), pressure_, pressure_units_);
    temperature_row_ =
        make_row(inputs, QStringLiteral("T"), QStringLiteral("Температура"), temperature_, temperature_units_);
    enthalpy_row_ =
        make_row(inputs, QStringLiteral("h"), QStringLiteral("Удельная энтальпия"), enthalpy_, enthalpy_units_);
    entropy_row_ = make_row(inputs, QStringLiteral("s"), QStringLiteral("Удельная энтропия"), entropy_, entropy_units_);
    quality_row_ = make_row(inputs, QStringLiteral("x"), QStringLiteral("Паросодержание, массовая доля пара"), quality_,
                            quality_units_);
    inputs_layout->addWidget(pressure_row_);
    inputs_layout->addWidget(temperature_row_);
    inputs_layout->addWidget(enthalpy_row_);
    inputs_layout->addWidget(entropy_row_);
    inputs_layout->addWidget(quality_row_);

    vessel_ = new VesselView(inputs);
    inputs_layout->addWidget(vessel_, 1);
    columns->addWidget(inputs);

    auto* output = new QFrame(work_);
    output->setObjectName(QStringLiteral("panel"));
    auto* output_layout = new QVBoxLayout(output);
    output_layout->setContentsMargins(8, 8, 8, 8);
    results_ = new QTableWidget(output);
    results_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    results_->setSelectionMode(QAbstractItemView::NoSelection);
    results_->setFocusPolicy(Qt::ClickFocus);
    results_->setAlternatingRowColors(true);
    results_->verticalHeader()->setVisible(false);
    results_->verticalHeader()->setDefaultSectionSize(32);
    results_->horizontalHeader()->setStretchLastSection(false);
    output_layout->addWidget(results_);
    columns->addWidget(output, 1);

    stack_->addWidget(work_);
    if (assistant) {
        explain_ = new ExplainPanel(stack_);
        stack_->addWidget(explain_);
    }
    setCentralWidget(central);
}
