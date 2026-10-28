// Created by Vadim on 07.10.2026.

#include "ai/chat/explain-panel.hpp"
#include "ai/model/llama-session.hpp"
#include "app/input/decimal-spin.hpp"
#include "app/input/drop-combo.hpp"
#include "app/table/table-copy.hpp"
#include "app/window/main-window.hpp"
#include "vessel/view/vessel-view.hpp"

#include <algorithm>
#include <QApplication>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QEvent>
#include <QFrame>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QPainter>
#include <QPaintEvent>
#include <QPushButton>
#include <QSizePolicy>
#include <QStackedWidget>
#include <QTabBar>
#include <QTableWidget>
#include <QTimer>
#include <QVBoxLayout>

const char* window_style();

namespace {
QDoubleSpinBox* make_spin(QWidget* parent) {
    auto* spin = new window::DecimalSpin(parent);
    spin->setKeyboardTracking(true);
    spin->setButtonSymbols(QAbstractSpinBox::NoButtons);
    return spin;
}

QComboBox* make_units(QWidget* parent, units::Quantity quantity) {
    auto* box = new window::DropCombo(parent);
    box->setFixedWidth(148);
    const int n = units::count(quantity);
    for (int index = 0; index < n; ++index) {
        box->addItem(QString::fromUtf8(units::label(quantity, index)));
    }
    return box;
}

// One line under the spin. Height is fixed so a long hint cannot grow the tank.
constexpr int kHintBand = 26;
constexpr int kSymbol   = 28;
constexpr int kWellPad  = 6;
constexpr int kFieldGap = 8;

// Draws the focus ring on the value well after focus has settled.
class WellFocus : public QObject {
public:
    explicit WellFocus(QFrame* well) : QObject(well), well_(well) {}

    void watch(QWidget* control) {
        control->installEventFilter(this);
        const auto nested = control->findChildren<QWidget*>();
        for (QWidget* child : nested) {
            child->installEventFilter(this);
        }
    }

protected:
    bool eventFilter(QObject*, QEvent* event) override {
        if (event->type() != QEvent::FocusIn && event->type() != QEvent::FocusOut) {
            return false;
        }
        QTimer::singleShot(0, well_, [this] { refresh(); });
        return false;
    }

private:
    void refresh() {
        bool armed = well_->isAncestorOf(QApplication::focusWidget());
        if (const auto* units = well_->findChild<QComboBox*>()) {
            if (units->view() != nullptr && units->view()->isVisible()) {
                armed = true;
            }
        }
        if (well_->property("armed").toBool() == armed) {
            return;
        }
        well_->setProperty("armed", armed);
        well_->style()->unpolish(well_);
        well_->style()->polish(well_);
    }

    QFrame* well_ = nullptr;
};

QLabel* make_margin(QWidget* parent) {
    auto* label = new QLabel(parent);
    label->setTextFormat(Qt::RichText);
    label->setWordWrap(false);
    label->setFixedHeight(kHintBand);
    label->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Fixed);
    label->setAlignment(Qt::AlignVCenter | Qt::AlignLeft);
    return label;
}

// Every parameter keeps a hint band, filled or empty, so each row is the same height.
QWidget* stack_field(QWidget* parent, QWidget* row, QLabel* margin) {
    auto* box = new QFrame(parent);
    box->setObjectName(QStringLiteral("fieldStack"));
    box->setFrameShape(QFrame::NoFrame);
    auto* layout = new QVBoxLayout(box);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(4);
    layout->addWidget(row);

    auto* band = new QFrame(box);
    band->setObjectName(QStringLiteral("hintBand"));
    band->setFrameShape(QFrame::NoFrame);
    auto* band_layout = new QHBoxLayout(band);
    band->setFixedHeight(kHintBand);
    band_layout->setContentsMargins(kWellPad + kSymbol + kFieldGap, 0, 0, 0);
    band_layout->setSpacing(0);
    if (margin != nullptr) {
        // Same ink as the column. The hint wash is translucent and stays as drawn.
        auto* seat = new QFrame(band);
        seat->setObjectName(QStringLiteral("hintSeat"));
        seat->setFrameShape(QFrame::NoFrame);
        seat->setFixedHeight(kHintBand);
        seat->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Fixed);
        auto* seat_layout = new QHBoxLayout(seat);
        seat_layout->setContentsMargins(0, 0, 0, 0);
        seat_layout->setSpacing(0);
        seat_layout->addWidget(margin);
        band_layout->addWidget(seat, 0, Qt::AlignVCenter);
    }
    band_layout->addStretch(1);
    layout->addWidget(band);
    return box;
}

QWidget* make_row(QWidget* parent, const QString& symbol, const QString& tip, QDoubleSpinBox* spin, QComboBox* units) {
    auto* row = new QFrame(parent);
    row->setObjectName(QStringLiteral("paramWell"));
    row->setFrameShape(QFrame::NoFrame);
    row->setProperty("armed", false);
    auto* layout = new QHBoxLayout(row);
    layout->setContentsMargins(kWellPad, 3, 4, 3);
    layout->setSpacing(0);
    auto* mark = new QLabel(symbol, row);
    mark->setObjectName(QStringLiteral("symbol"));
    mark->setToolTip(tip);
    mark->setFixedSize(kSymbol, kSymbol);
    mark->setAlignment(Qt::AlignCenter);
    spin->setObjectName(QStringLiteral("paramSpin"));
    units->setObjectName(QStringLiteral("paramUnit"));
    layout->addWidget(mark);
    layout->addSpacing(kFieldGap);
    layout->addWidget(spin, 1);
    layout->addSpacing(4);
    layout->addWidget(units);
    auto* focus = new WellFocus(row);
    focus->watch(spin);
    focus->watch(units);
    return row;
}

class EdgeTabBar : public QTabBar {
public:
    using QTabBar::QTabBar;

    void setSpacer(int index) { spacer_ = index; }

protected:
    // The stylesheet paints every tab the same color. The cap is drawn afterwards
    // so the saturated-state tabs stay marked.
    void paintEvent(QPaintEvent* event) override {
        QTabBar::paintEvent(event);
        QPainter painter(this);
        painter.setPen(Qt::NoPen);
        const QColor mark(QStringLiteral("#5ec2b7"));
        for (int index = 0; index < count(); ++index) {
            if (tabData(index).toInt() != 1) {
                continue;
            }
            const QRect rect = tabRect(index);
            const int cap    = rect.width() - 12;
            if (cap <= 0 || rect.height() <= 0) {
                continue;
            }
            painter.fillRect(QRect(rect.left() + 6, rect.top() + 1, cap, 3), mark);
        }
    }

    QSize tabSizeHint(int index) const override {
        const QSize base = QTabBar::tabSizeHint(index);
        if (index != spacer_ || width() <= 0) {
            return base;
        }
        int used = 0;
        for (int tab = 0; tab < count(); ++tab) {
            if (tab == spacer_) {
                continue;
            }
            used += QTabBar::tabSizeHint(tab).width();
        }
        const int gap = width() - used;
        return QSize(gap > 0 ? gap : 0, base.height());
    }

    QSize minimumTabSizeHint(int index) const override {
        if (index == spacer_) {
            return QSize(0, QTabBar::minimumTabSizeHint(index).height());
        }
        return QTabBar::minimumTabSizeHint(index);
    }

private:
    int spacer_ = -1;
};

void add_mode(QTabBar* tabs, const QString& label, const QString& tip) {
    const int index = tabs->addTab(label);
    tabs->setTabToolTip(index, tip);
}
}

void MainWindow::build_ui() {
    setWindowTitle(QStringLiteral("Ундина — вода и водяной пар"));
    resize(1180, 820);
    setStyleSheet(QLatin1String(window_style()));

    auto* central = new QWidget(this);
    auto* root    = new QVBoxLayout(central);
    root->setContentsMargins(16, 12, 16, 16);
    root->setSpacing(12);

    auto* tabs = new EdgeTabBar(central);
    tabs_      = tabs;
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
    const QueryMode saturated[] = {QueryMode::PressureQuality, QueryMode::TemperatureQuality,
                                   QueryMode::SaturationPressure, QueryMode::SaturationTemperature};
    for (const QueryMode mode : saturated) {
        tabs_->setTabData(static_cast<int>(mode), 1);
    }
    const bool assistant = models_directory_present();
    if (assistant) {
        add_mode(tabs_, QStringLiteral("ИИ"), QStringLiteral("Вода и водяной пар"));
    }
    const int spacer = tabs_->addTab(QString());
    tabs_->setTabEnabled(spacer, false);
    tabs->setSpacer(spacer);
    regions_tab_ = tabs_->addTab(QStringLiteral("Области"));
    tabs_->setTabToolTip(regions_tab_, QStringLiteral("Области IAPWS-IF97"));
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

    pressure_margin_    = make_margin(inputs);
    temperature_margin_ = make_margin(inputs);
    pressure_row_       = stack_field(
        inputs, make_row(inputs, QStringLiteral("P"), QStringLiteral("Давление"), pressure_, pressure_units_),
        pressure_margin_);
    temperature_row_ = stack_field(
        inputs, make_row(inputs, QStringLiteral("T"), QStringLiteral("Температура"), temperature_, temperature_units_),
        temperature_margin_);
    enthalpy_row_ = stack_field(
        inputs, make_row(inputs, QStringLiteral("h"), QStringLiteral("Удельная энтальпия"), enthalpy_, enthalpy_units_),
        nullptr);
    entropy_row_ = stack_field(
        inputs, make_row(inputs, QStringLiteral("s"), QStringLiteral("Удельная энтропия"), entropy_, entropy_units_),
        nullptr);
    quality_row_ = stack_field(inputs,
                               make_row(inputs, QStringLiteral("x"),
                                        QStringLiteral("Паросодержание, массовая доля пара"), quality_, quality_units_),
                               nullptr);

    // Two rows is the tallest tab. The block stays that tall when a tab shows one row or no hint.
    auto* block = new QFrame(inputs);
    block->setObjectName(QStringLiteral("fieldBlock"));
    block->setFrameShape(QFrame::NoFrame);
    auto* block_layout = new QVBoxLayout(block);
    block_layout->setContentsMargins(0, 0, 0, 0);
    block_layout->setSpacing(0);

    auto* fields = new QFrame(block);
    fields->setObjectName(QStringLiteral("fieldCard"));
    fields->setFrameShape(QFrame::NoFrame);
    fields->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Maximum);
    auto* fields_layout = new QVBoxLayout(fields);
    fields_layout->setContentsMargins(10, 10, 10, 10);
    fields_layout->setSpacing(8);
    QWidget* field_rows[] = {pressure_row_, temperature_row_, enthalpy_row_, entropy_row_, quality_row_};
    int row_height        = 0;
    for (QWidget* field_row : field_rows) {
        row_height = std::max(row_height, field_row->sizeHint().height());
    }
    for (QWidget* field_row : field_rows) {
        field_row->setFixedHeight(row_height);
        fields_layout->addWidget(field_row);
    }
    block_layout->addWidget(fields, 0, Qt::AlignTop);
    block_layout->addStretch(1);
    const QMargins pad = fields_layout->contentsMargins();
    block->setFixedHeight(row_height * 2 + fields_layout->spacing() + pad.top() + pad.bottom());
    inputs_layout->addWidget(block);

    vessel_ = new VesselView(inputs);
    inputs_layout->addWidget(vessel_, 1);
    columns->addWidget(inputs);

    auto* output = new QFrame(work_);
    output->setObjectName(QStringLiteral("panel"));
    auto* output_layout = new QVBoxLayout(output);
    output_layout->setContentsMargins(8, 8, 8, 8);
    auto* head = new QHBoxLayout;
    head->setContentsMargins(4, 2, 4, 2);
    head->setSpacing(12);
    derivatives_ = new QPushButton(QStringLiteral("Частные производные"), output);
    derivatives_->setObjectName(QStringLiteral("derivativesBtn"));
    derivatives_->setCheckable(true);
    derivatives_->setToolTip(
        QStringLiteral("Переключить таблицу на частные производные. Независимые переменные — давление и энтальпия. "
                       "На линии насыщения жидкость и пар считаются со стороны своей фазы."));
    derivatives_note_ = new QLabel(QStringLiteral("Независимые переменные p и h"), output);
    derivatives_note_->setObjectName(QStringLiteral("muted"));
    derivatives_note_->setVisible(false);
    head->addWidget(derivatives_, 0, Qt::AlignLeft);
    head->addWidget(derivatives_note_, 0, Qt::AlignVCenter);
    head->addStretch(1);
    output_layout->addLayout(head);
    results_ = new QTableWidget(output);
    window::arm_table(results_);
    results_->setFocusPolicy(Qt::ClickFocus);
    results_->setAlternatingRowColors(true);
    results_->verticalHeader()->setVisible(false);
    results_->verticalHeader()->setDefaultSectionSize(32);
    results_->horizontalHeader()->setStretchLastSection(false);
    output_layout->addWidget(results_);
    columns->addWidget(output, 1);

    stack_->addWidget(work_);
    regions_page_ = build_regions();
    stack_->addWidget(regions_page_);
    if (assistant) {
        explain_ = new ExplainPanel(stack_);
        stack_->addWidget(explain_);
    }
    setCentralWidget(central);
}
