// Created by Vadim on 07.10.2026.

#include "app/main-window.hpp"

#include "vessel/vessel-view.hpp"

#include <QAbstractItemView>
#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QFrame>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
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
QFrame#panel {
    background: #1c2633;
    border: 1px solid #2c3a4d;
    border-radius: 8px;
}
QLabel#title {
    color: #e0a15a;
    font-size: 22px;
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
QComboBox::drop-down { border: none; }
QCheckBox { spacing: 8px; }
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
)";
}

void MainWindow::build_ui() {
    setWindowTitle(QStringLiteral("Ундина — вода и водяной пар"));
    resize(1220, 820);
    setStyleSheet(QLatin1String(STYLE));

    auto* central = new QWidget(this);
    auto* root    = new QVBoxLayout(central);
    root->setContentsMargins(16, 16, 16, 16);
    root->setSpacing(12);

    auto* title = new QLabel(QStringLiteral("Ундина — вода и водяной пар"), central);
    title->setObjectName(QStringLiteral("title"));
    root->addWidget(title);

    auto* columns = new QHBoxLayout();
    columns->setSpacing(12);
    root->addLayout(columns, 1);

    auto* inputs = new QFrame(central);
    inputs->setObjectName(QStringLiteral("panel"));
    inputs->setFixedWidth(392);
    auto* inputs_layout = new QVBoxLayout(inputs);
    inputs_layout->setContentsMargins(16, 16, 16, 12);
    inputs_layout->setSpacing(12);
    form_ = new QFormLayout();
    form_->setContentsMargins(0, 0, 0, 0);
    form_->setSpacing(10);

    mode_ = new QComboBox(inputs);
    mode_->addItem(QStringLiteral("Давление и температура"));
    mode_->addItem(QStringLiteral("Насыщение по давлению"));
    mode_->addItem(QStringLiteral("Насыщение по температуре"));
    mode_->addItem(QStringLiteral("Давление и паросодержание"));
    form_->addRow(QStringLiteral("Режим"), mode_);

    pressure_ = new QDoubleSpinBox(inputs);
    pressure_->setRange(0.001, 100.0);
    pressure_->setDecimals(6);
    pressure_->setSingleStep(0.1);
    pressure_->setValue(0.1);
    form_->addRow(QStringLiteral("Давление, МПа"), pressure_);

    temperature_ = new QDoubleSpinBox(inputs);
    temperature_->setRange(0.0, 2000.0);
    temperature_->setDecimals(3);
    temperature_->setSingleStep(1.0);
    temperature_->setValue(25.0);
    form_->addRow(QStringLiteral("Температура, °C"), temperature_);

    quality_ = new QDoubleSpinBox(inputs);
    quality_->setRange(0.0, 1.0);
    quality_->setDecimals(4);
    quality_->setSingleStep(0.05);
    quality_->setValue(0.0);
    form_->addRow(QStringLiteral("Паросодержание"), quality_);

    nearest_ = new QCheckBox(QStringLiteral("Ближайший узел"), inputs);
    nearest_->setToolTip(
        QStringLiteral("Выключено: билинейная интерполяция. Включено: значение ближайшего узла сетки."));
    form_->addRow(QString(), nearest_);
    inputs_layout->addLayout(form_);
    vessel_ = new VesselView(inputs);
    inputs_layout->addWidget(vessel_, 1);
    columns->addWidget(inputs);

    auto* output = new QFrame(central);
    output->setObjectName(QStringLiteral("panel"));
    auto* output_layout = new QVBoxLayout(output);
    output_layout->setContentsMargins(8, 8, 8, 8);
    results_ = new QTableWidget(output);
    results_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    results_->setSelectionMode(QAbstractItemView::NoSelection);
    results_->setFocusPolicy(Qt::NoFocus);
    results_->setAlternatingRowColors(true);
    results_->verticalHeader()->setVisible(false);
    results_->horizontalHeader()->setStretchLastSection(true);
    results_->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    output_layout->addWidget(results_);
    columns->addWidget(output, 1);

    status_ = new QLabel(central);
    status_->setObjectName(QStringLiteral("muted"));
    status_->setWordWrap(true);
    root->addWidget(status_);

    const undine::Axis& pressure             = tables_.pressureAxis();
    const undine::Axis& temperature          = tables_.temperatureAxis();
    const undine::Axis& critical_pressure    = tables_.criticalPressureAxis();
    const undine::Axis& critical_temperature = tables_.criticalTemperatureAxis();
    const undine::Axis& high_pressure        = tables_.highPressureAxis();
    const undine::Axis& high_temperature     = tables_.highTemperatureAxis();
    const undine::Axis& saturation_pressure  = tables_.saturationPressureAxis();
    footer_                                  = new QLabel(central);
    footer_->setObjectName(QStringLiteral("muted"));
    footer_->setWordWrap(true);
    footer_->setText(QStringLiteral("Сетка (p, T): %1…%2 МПа, %3 узлов, шаг %4 МПа; %5…%6 К, шаг %7 К. "
                                    "Критический участок: %8…%9 МПа, шаг %10 МПа; %11…%12 К, шаг %13 К. "
                                    "Выше основной сетки: до %14 К, шаг %15 К, давление до %16 МПа. "
                                    "Насыщение по давлению: логарифмическая ось, %17 узлов от %18 до %19 МПа. "
                                    "Построение %20 с, пустых узлов %21. Ближайший узел — одно чтение ячейки. "
                                    "По умолчанию билинейная интерполяция внутри одной фазы.")
                         .arg(pressure.origin / 1e6, 0, 'g', 6)
                         .arg(pressure.last() / 1e6, 0, 'g', 6)
                         .arg(static_cast<qulonglong>(pressure.count))
                         .arg(pressure.step / 1e6, 0, 'g', 4)
                         .arg(temperature.origin, 0, 'f', 2)
                         .arg(temperature.last(), 0, 'f', 2)
                         .arg(temperature.step, 0, 'g', 4)
                         .arg(critical_pressure.origin / 1e6, 0, 'g', 4)
                         .arg(critical_pressure.last() / 1e6, 0, 'g', 4)
                         .arg(critical_pressure.step / 1e6, 0, 'g', 4)
                         .arg(critical_temperature.origin, 0, 'f', 2)
                         .arg(critical_temperature.last(), 0, 'f', 2)
                         .arg(critical_temperature.step, 0, 'g', 4)
                         .arg(high_temperature.last(), 0, 'f', 2)
                         .arg(high_temperature.step, 0, 'g', 4)
                         .arg(high_pressure.last() / 1e6, 0, 'g', 4)
                         .arg(static_cast<qulonglong>(saturation_pressure.count))
                         .arg(saturation_pressure.origin / 1e6, 0, 'g', 4)
                         .arg(saturation_pressure.last() / 1e6, 0, 'g', 6)
                         .arg(tables_.buildSeconds(), 0, 'f', 2)
                         .arg(static_cast<qulonglong>(tables_.invalidNodeCount())));
    footer_->setText(
        footer_->text() +
        QStringLiteral(" Докритическая область: до %1 МПа шаг %2 МПа, до %3 МПа шаг %4 МПа, до %5 МПа шаг %6 МПа; "
                       "температура до %7 К шаг %8 К.")
            .arg(tables_.lowPressureAxis().last() / 1e6, 0, 'g', 4)
            .arg(tables_.lowPressureAxis().step / 1e6, 0, 'g', 4)
            .arg(tables_.domePressureAxis().last() / 1e6, 0, 'g', 4)
            .arg(tables_.domePressureAxis().step / 1e6, 0, 'g', 4)
            .arg(tables_.wetPressureAxis().last() / 1e6, 0, 'g', 6)
            .arg(tables_.wetPressureAxis().step / 1e6, 0, 'g', 4)
            .arg(tables_.lowTemperatureAxis().last(), 0, 'f', 3)
            .arg(tables_.lowTemperatureAxis().step, 0, 'g', 4));
    root->addWidget(footer_);
    setCentralWidget(central);
}
