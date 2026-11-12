// Created by Vadim on 07.10.2026.

#include "app/input/drop-combo.hpp"
#include "app/table/guarantee.hpp"
#include "app/table/window-format.hpp"
#include "app/window/main-window.hpp"
#include "undine/constants.hpp"
#include "undine/if97.hpp"

#include <cmath>
#include <limits>
#include <QColor>
#include <QComboBox>
#include <QEvent>
#include <QHeaderView>
#include <QOverload>
#include <QPainter>
#include <QScrollBar>
#include <QTableWidget>

namespace {
enum class Field : std::uint8_t {
    Phase,
    Region,
    Pressure,
    Temperature,
    Quality,
    Tension,
    Density,
    Volume,
    Expansivity,
    KappaT,
    KappaS,
    Speed,
    Enthalpy,
    Latent,
    Energy,
    Entropy,
    Cp,
    Cv,
    Gamma,
    JouleThomson,
    Viscosity,
    Conductivity,
    Prandtl,
    Count
};

struct Line {
    const char* name;
    const char* tip;
    units::Quantity quantity;
    TableView view;
    Field field;
};

constexpr Line LINES[] = {
    {"Фаза", nullptr, units::Quantity::Plain, TableView::State, Field::Phase},
    {"Область IF97", nullptr, units::Quantity::Plain, TableView::State, Field::Region},
    {"Давление", nullptr, units::Quantity::Pressure, TableView::State, Field::Pressure},
    {"Температура", nullptr, units::Quantity::Temperature, TableView::State, Field::Temperature},
    {"Паросодержание", nullptr, units::Quantity::Quality, TableView::State, Field::Quality},
    {"Поверхностное натяжение", nullptr, units::Quantity::Tension, TableView::State, Field::Tension},
    {"Плотность", nullptr, units::Quantity::Density, TableView::Thermal, Field::Density},
    {"Удельный объём", nullptr, units::Quantity::Volume, TableView::Thermal, Field::Volume},
    {"Объёмное расширение", "Изобарный коэффициент объёмного расширения", units::Quantity::Expansivity,
     TableView::Thermal, Field::Expansivity},
    {"Изотермическая сжимаемость", nullptr, units::Quantity::Compressibility, TableView::Thermal, Field::KappaT},
    {"Изоэнтропийная сжимаемость", nullptr, units::Quantity::Compressibility, TableView::Thermal, Field::KappaS},
    {"Скорость звука", nullptr, units::Quantity::Speed, TableView::Thermal, Field::Speed},
    {"Энтальпия", nullptr, units::Quantity::Enthalpy, TableView::Caloric, Field::Enthalpy},
    {"Теплота парообразования", "Разность энтальпий насыщенного пара и жидкости при этом давлении",
     units::Quantity::Enthalpy, TableView::Caloric, Field::Latent},
    {"Внутренняя энергия", nullptr, units::Quantity::Energy, TableView::Caloric, Field::Energy},
    {"Энтропия", nullptr, units::Quantity::Entropy, TableView::Caloric, Field::Entropy},
    {"Изобарная теплоёмкость", nullptr, units::Quantity::HeatCapacity, TableView::Caloric, Field::Cp},
    {"Изохорная теплоёмкость", nullptr, units::Quantity::HeatCapacity, TableView::Caloric, Field::Cv},
    {"Показатель адиабаты", "Отношение изобарной и изохорной теплоёмкостей", units::Quantity::Plain, TableView::Caloric,
     Field::Gamma},
    {"Коэффициент Джоуля–Томсона", nullptr, units::Quantity::JouleThomson, TableView::Caloric, Field::JouleThomson},
    {"Вязкость", nullptr, units::Quantity::Viscosity, TableView::Transport, Field::Viscosity},
    {"Теплопроводность", nullptr, units::Quantity::Conductivity, TableView::Transport, Field::Conductivity},
    {"Число Прандтля", nullptr, units::Quantity::Plain, TableView::Transport, Field::Prandtl},
};

constexpr int LINE_COUNT = static_cast<int>(sizeof(LINES) / sizeof(LINES[0]));

bool on_sheet(TableView sheet, TableView line) {
    return sheet == TableView::All || sheet == line;
}

// Draws a 2 px rule under rows marked GROUP_EDGE. It sits above the unit combos, so the rule stays continuous.
class GroupRules : public QWidget {
    QTableWidget* table_;

    void paintEvent(QPaintEvent*) override {
        const QColor ink(QStringLiteral("#8ea0b5"));
        QPainter painter(this);
        painter.setPen(Qt::NoPen);
        painter.setBrush(ink);
        const int width = table_->viewport()->width();
        for (int row = 0; row < table_->rowCount(); ++row) {
            const QTableWidgetItem* item = table_->item(row, 0);
            if (item == nullptr || !item->data(window::GROUP_EDGE).toBool()) {
                continue;
            }
            const QRect rect = table_->visualRect(table_->model()->index(row, 0));
            if (!rect.isValid()) {
                continue;
            }
            painter.drawRect(0, rect.bottom(), width, 2);
        }
    }

    bool eventFilter(QObject* watched, QEvent* event) override {
        if (watched == table_->viewport() && event->type() == QEvent::Resize) {
            refresh();
        }
        return false;
    }

public:
    explicit GroupRules(QTableWidget* table) : QWidget(table->viewport()), table_(table) {
        setAttribute(Qt::WA_TransparentForMouseEvents);
        setAttribute(Qt::WA_NoSystemBackground);
        setAttribute(Qt::WA_TranslucentBackground);
        table_->viewport()->installEventFilter(this);
        connect(table_->verticalScrollBar(), &QScrollBar::valueChanged, this, [this](int) { refresh(); });
        connect(table_->horizontalScrollBar(), &QScrollBar::valueChanged, this, [this](int) { refresh(); });
        refresh();
    }

    void refresh() {
        move(0, 0);
        resize(table_->viewport()->size());
        raise();
        update();
    }
};

void refresh_edges(QTableWidget* table) {
    auto* rules = static_cast<GroupRules*>(table->property("groupRules").value<QObject*>());
    if (rules == nullptr) {
        rules = new GroupRules(table);
        table->setProperty("groupRules", QVariant::fromValue(static_cast<QObject*>(rules)));
    }
    rules->refresh();
}

// Region 3 at the critical density returns a negative cp of order 1e14.
// The coefficients built from it are meaningless. A large positive cp just below critical is real.
bool defined_heat(const undine::State& state) noexcept {
    return std::isfinite(state.cp) && state.cp > 0.0;
}

double missing() noexcept {
    return std::numeric_limits<double>::quiet_NaN();
}

double latent_heat(const undine::State& state) noexcept {
    if (state.phase == undine::Phase::OutOfRange || !std::isfinite(state.pressure) ||
        state.pressure > undine::CRITICAL_PRESSURE) {
        return missing();
    }
    const undine::Saturation curve = undine::if97::saturationAtPressure(state.pressure);
    if (curve.liquid.phase == undine::Phase::OutOfRange || curve.vapor.phase == undine::Phase::OutOfRange) {
        return missing();
    }
    return curve.latentHeat();
}

double mixture_transport(const undine::State& state, bool viscosity) noexcept {
    const undine::Saturation curve = undine::if97::saturationAtPressure(state.pressure);
    if (curve.liquid.phase == undine::Phase::OutOfRange || curve.vapor.phase == undine::Phase::OutOfRange) {
        return missing();
    }
    return viscosity ? curve.viscosityAtEnthalpy(state.enthalpy) : curve.thermalConductivityAtEnthalpy(state.enthalpy);
}

void note_mixture(window::Shown& shown, undine::Phase phase) {
    if (phase != undine::Phase::TwoPhase || shown.text == QStringLiteral("—")) {
        return;
    }
    shown.tip += QStringLiteral(" Оценка смеси: ветвь, если энтальпия ближе 0,1 кДж/кг, иначе гармоническое среднее.");
}

double field_of(const undine::State& state, Field field) {
    switch (field) {
        case Field::Pressure:
            return state.pressure;
        case Field::Temperature:
            return state.temperature;
        case Field::Quality:
            return state.quality;
        case Field::Tension:
            return state.surface_tension;
        case Field::Density:
            return state.density;
        case Field::Volume:
            return state.specificVolume();
        case Field::Expansivity:
            return defined_heat(state) ? state.expansivity() : missing();
        case Field::KappaT: {
            if (!defined_heat(state)) {
                return missing();
            }
            const double kappa = state.isothermalCompressibility();
            return kappa > 0.0 ? kappa : missing();
        }
        case Field::KappaS:
            return state.isentropicCompressibility();
        case Field::Speed:
            return state.speed_of_sound;
        case Field::Enthalpy:
            return state.enthalpy;
        case Field::Latent:
            return latent_heat(state);
        case Field::Energy:
            return state.internalEnergy();
        case Field::Entropy:
            return state.entropy;
        case Field::Cp:
            return defined_heat(state) ? state.cp : missing();
        case Field::Cv:
            return state.cv;
        case Field::Gamma:
            return defined_heat(state) ? state.gamma() : missing();
        case Field::JouleThomson:
            return defined_heat(state) ? state.jouleThomson() : missing();
        case Field::Viscosity:
            return state.phase == undine::Phase::TwoPhase ? mixture_transport(state, true) : state.viscosity;
        case Field::Conductivity:
            return state.phase == undine::Phase::TwoPhase ? mixture_transport(state, false)
                                                          : state.thermal_conductivity;
        case Field::Prandtl:
            return defined_heat(state) ? state.prandtl() : missing();
        case Field::Phase:
        case Field::Region:
        case Field::Count:
            return 0;
    }
    return 0;
}

void put_text(QTableWidget* table, int row, int column, const QString& text, const QColor& color = {},
              const QString& tip = {}) {
    auto* item = window::text_item(text);
    item->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
    if (color.isValid()) {
        item->setForeground(color);
    }
    if (!tip.isEmpty()) {
        item->setToolTip(tip);
    }
    table->setItem(row, column, item);
}
}

void MainWindow::present() {
    const int columns = saturation_view_ ? 4 : 3;
    if (results_->columnCount() != columns || built_view_ != table_view_) {
        rebuild_table();
    }
    refill();
    mark_regions();
    show_margins();
    remember_place();
    sync_plot();
}

void MainWindow::rebuild_table() {
    if (table_view_ == TableView::Derivatives) {
        rebuild_derivatives();
        built_view_ = table_view_;
        refresh_edges(results_);
        return;
    }
    static_assert(static_cast<int>(Field::Count) <= UNIT_SLOTS);
    const bool pair = saturation_view_;
    const bool all  = table_view_ == TableView::All;
    results_->clear();
    results_->setColumnCount(pair ? 4 : 3);
    int rows = 0;
    for (int index = 0; index < LINE_COUNT; ++index) {
        if (on_sheet(table_view_, LINES[index].view)) {
            ++rows;
        }
    }
    if (all) {
        rows += DERIVATIVE_ROWS;
    }
    results_->setRowCount(rows);
    if (pair) {
        results_->setHorizontalHeaderLabels(
            {QStringLiteral("Свойство"), QStringLiteral("Жидкость"), QStringLiteral("Пар"), QStringLiteral("Единица")});
    }
    else {
        results_->setHorizontalHeaderLabels(
            {QStringLiteral("Свойство"), QStringLiteral("Значение"), QStringLiteral("Единица")});
    }
    auto* header = results_->horizontalHeader();
    header->setSectionResizeMode(0, QHeaderView::Stretch);
    header->setSectionResizeMode(1, QHeaderView::Stretch);
    const int unit_column = pair ? 3 : 2;
    if (pair) {
        header->setSectionResizeMode(2, QHeaderView::Stretch);
        header->setSectionResizeMode(3, QHeaderView::Fixed);
    }
    else {
        header->setSectionResizeMode(2, QHeaderView::Fixed);
    }
    results_->setColumnWidth(unit_column, all ? 196 : 156);
    int row = 0;
    for (int index = 0; index < LINE_COUNT; ++index) {
        const Line& line = LINES[index];
        if (!on_sheet(table_view_, line.view)) {
            continue;
        }
        auto* name = window::text_item(QString::fromUtf8(line.name));
        name->setTextAlignment(Qt::AlignLeft | Qt::AlignVCenter);
        if (line.tip != nullptr) {
            name->setToolTip(QString::fromUtf8(line.tip));
        }
        if (all && (index + 1 == LINE_COUNT || LINES[index + 1].view != line.view)) {
            name->setData(window::GROUP_EDGE, true);
        }
        results_->setItem(row, 0, name);
        const int n = units::count(line.quantity);
        if (n <= 1) {
            if (n == 1) {
                auto* unit_item = window::text_item(QString::fromUtf8(units::label(line.quantity, 0)));
                unit_item->setTextAlignment(Qt::AlignLeft | Qt::AlignVCenter);
                results_->setItem(row, unit_column, unit_item);
            }
            ++row;
            continue;
        }
        auto* box = new window::DropCombo(results_);
        for (int unit = 0; unit < n; ++unit) {
            box->addItem(QString::fromUtf8(units::label(line.quantity, unit)));
        }
        const int saved = shown_unit_[static_cast<std::size_t>(line.field)];
        box->setCurrentIndex(saved >= 0 && saved < n ? saved : 0);
        auto* unit_item = window::text_item(box->currentText());
        unit_item->setTextAlignment(Qt::AlignLeft | Qt::AlignVCenter);
        results_->setItem(row, unit_column, unit_item);
        results_->setCellWidget(row, unit_column, box);
        const Field field = line.field;
        connect(box, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this, row, field, box](int index) {
            if (index < 0) {
                return;
            }
            shown_unit_[static_cast<std::size_t>(field)] = index;
            const int unit_column                        = results_->columnCount() - 1;
            if (QTableWidgetItem* item = results_->item(row, unit_column)) {
                item->setText(box->currentText());
            }
            refill();
        });
        ++row;
    }
    if (all) {
        place_derivative_labels(row);
    }
    refresh_edges(results_);
    built_view_ = table_view_;
}

void MainWindow::refill() {
    if (table_view_ == TableView::Derivatives) {
        refill_derivatives(0);
        return;
    }
    const undine::State& primary   = saturation_view_ ? saturation_.liquid : state_;
    const undine::State& secondary = saturation_.vapor;
    int row                        = 0;
    for (int index = 0; index < LINE_COUNT; ++index) {
        const Line& line = LINES[index];
        if (!on_sheet(table_view_, line.view)) {
            continue;
        }
        const int unit = shown_unit_[static_cast<std::size_t>(line.field)];
        if (line.field == Field::Phase) {
            put_text(results_, row, 1, window::phase_name(primary.phase), window::phase_color(primary.phase));
            if (saturation_view_) {
                put_text(results_, row, 2, window::phase_name(secondary.phase), window::phase_color(secondary.phase));
            }
            ++row;
            continue;
        }
        if (line.field == Field::Region) {
            put_text(results_, row, 1, window::region_text(primary.region));
            if (saturation_view_) {
                put_text(results_, row, 2, window::region_text(secondary.region));
            }
            ++row;
            continue;
        }
        if (line.field == Field::Latent && saturation_view_) {
            const double heat         = saturation_.latentHeat();
            const window::Shown shown = window::format_shown(line.quantity, unit, heat, saturation_.liquid);
            put_text(results_, row, 1, shown.text, {}, shown.tip);
            put_text(results_, row, 2, shown.text, {}, shown.tip);
            ++row;
            continue;
        }
        const double primary_si    = field_of(primary, line.field);
        window::Shown primary_text = window::format_shown(line.quantity, unit, primary_si, primary);
        if (line.field == Field::Viscosity || line.field == Field::Conductivity) {
            note_mixture(primary_text, primary.phase);
        }
        put_text(results_, row, 1, primary_text.text, {}, primary_text.tip);
        if (saturation_view_) {
            const double secondary_si    = field_of(secondary, line.field);
            window::Shown secondary_text = window::format_shown(line.quantity, unit, secondary_si, secondary);
            if (line.field == Field::Viscosity || line.field == Field::Conductivity) {
                note_mixture(secondary_text, secondary.phase);
            }
            put_text(results_, row, 2, secondary_text.text, {}, secondary_text.tip);
        }
        ++row;
    }
    if (table_view_ == TableView::All) {
        refill_derivatives(row);
    }
}
