// Created by Vadim on 07.10.2026.

#include "ai/formula/formulas.hpp"
#include "ai/tools/water-tools.hpp"
#include "app/table/table-copy.hpp"
#include "app/window/main-window.hpp"
#include "plot/region-chart.hpp"
#include "plot/sample.hpp"
#include "undine/constants.hpp"
#include "undine/if97.hpp"
#include "vessel/view/vessel-view.hpp"

#include <algorithm>
#include <cmath>
#include <iostream>
#include <QAbstractButton>
#include <QCheckBox>
#include <QButtonGroup>
#include <QClipboard>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QGuiApplication>
#include <QHeaderView>
#include <QImage>
#include <QJsonDocument>
#include <QLabel>
#include <QPushButton>
#include <QLineEdit>
#include <QSignalBlocker>
#include <QTabBar>
#include <QTableWidget>
#include <QWheelEvent>

namespace {
QString cell_text(const QTableWidget* table, int row, int column) {
    const QTableWidgetItem* item = table->item(row, column);
    return item == nullptr ? QString() : item->text();
}

double cell_number(const QTableWidget* table, int row, int column, bool& ok) {
    QString text = cell_text(table, row, column);
    text.replace(QLatin1Char(','), QLatin1Char('.'));
    return text.toDouble(&ok);
}

int fraction_digits(const QString& text) {
    const int comma = text.indexOf(QLatin1Char(','));
    if (comma < 0) {
        return 0;
    }
    return text.size() - comma - 1;
}

int row_named(const QTableWidget* table, const QString& name) {
    for (int row = 0; row < table->rowCount(); ++row) {
        if (cell_text(table, row, 0) == name) {
            return row;
        }
    }
    return -1;
}
}

bool MainWindow::selfCheck() {
    auto* edit = pressure_->findChild<QLineEdit*>();
    if (edit == nullptr) {
        std::cout << "spin editor missing\n";
        return false;
    }
    edit->setText(QStringLiteral("1.25"));
    pressure_->interpretText();
    if (std::abs(pressure_->value() - 1.25) > 1e-9 || !pressure_->text().contains(QLatin1Char(','))) {
        std::cout << "dot " << pressure_->value() << " text " << pressure_->text().toStdString() << "\n";
        return false;
    }

    tabs_->setCurrentIndex(static_cast<int>(QueryMode::PressureTemperature));
    pressure_->setValue(0.1);
    temperature_->setValue(25.0);
    recompute();
    if (cell_text(results_, 0, 1) != QStringLiteral("Жидкость")) {
        std::cout << "phase " << cell_text(results_, 0, 1).toStdString() << "\n";
        return false;
    }
    if (table_view_ != TableView::All || !views_->button(static_cast<int>(TableView::All))->isChecked()) {
        std::cout << "default sheet\n";
        return false;
    }
    const auto show_view        = [this](TableView view) { views_->button(static_cast<int>(view))->setChecked(true); };
    const int pressure_row      = row_named(results_, QStringLiteral("Давление"));
    const QString pressure_text = cell_text(results_, pressure_row, 1);
    const QString temperature_text = cell_text(results_, row_named(results_, QStringLiteral("Температура")), 1);
    show_view(TableView::Thermal);
    const int density_row      = row_named(results_, QStringLiteral("Плотность"));
    bool parsed                = false;
    const double density       = cell_number(results_, density_row, 1, parsed);
    const QString density_text = cell_text(results_, density_row, 1);
    if (!temperature_margin_->text().contains(QStringLiteral("недогрев")) ||
        !pressure_margin_->text().contains(QStringLiteral("выше")) ||
        !pressure_margin_->text().contains(QStringLiteral("нас"))) {
        std::cout << "margin " << temperature_margin_->text().toStdString() << " / "
                  << pressure_margin_->text().toStdString() << "\n";
        return false;
    }
    show_view(TableView::Caloric);
    const int enthalpy_row      = row_named(results_, QStringLiteral("Энтальпия"));
    const QString enthalpy_text = cell_text(results_, enthalpy_row, 1);
    if (!parsed || density < 900.0 || density > 1100.0 || density_text.contains(QLatin1Char('.')) ||
        fraction_digits(density_text) != 3 || fraction_digits(pressure_text) != 5 ||
        fraction_digits(temperature_text) != 2 || fraction_digits(enthalpy_text) != 1 ||
        row_named(results_, QStringLiteral("Плотность")) >= 0) {
        std::cout << "density " << density_text.toStdString() << " p " << pressure_text.toStdString() << " T "
                  << temperature_text.toStdString() << " h " << enthalpy_text.toStdString() << "\n";
        return false;
    }
    show_view(TableView::Thermal);
    results_->clearSelection();
    results_->item(density_row, 1)->setSelected(true);
    window::copy_selection(results_);
    if (QGuiApplication::clipboard()->text() != density_text) {
        std::cout << "copy cell " << QGuiApplication::clipboard()->text().toStdString() << "\n";
        return false;
    }
    results_->clearSelection();
    results_->item(density_row, 0)->setSelected(true);
    results_->item(density_row, 1)->setSelected(true);
    window::copy_selection(results_);
    const QString range = cell_text(results_, density_row, 0) + QLatin1Char('\t') + density_text;
    if (QGuiApplication::clipboard()->text() != range) {
        std::cout << "copy range " << QGuiApplication::clipboard()->text().toStdString() << "\n";
        return false;
    }
    results_->clearSelection();
    show_view(TableView::State);

    vessel_->resize(360, 320);
    QImage image(vessel_->size(), QImage::Format_RGB32);
    image.fill(Qt::black);
    vessel_->render(&image);
    int blue_samples = 0;
    for (int dy = -8; dy <= 8; dy += 8) {
        for (int dx = -8; dx <= 8; dx += 8) {
            const QColor sample = image.pixelColor(image.width() / 2 + dx, image.height() / 2 + dy);
            if (sample.blue() > sample.red() + 12 && sample.blue() > 40) {
                ++blue_samples;
            }
        }
    }
    if (blue_samples < 6) {
        std::cout << "vessel liquid samples " << blue_samples << "/9\n";
        return false;
    }

    tabs_->setCurrentIndex(regions_tab_);
    const QRect regions_rect = tabs_->tabRect(regions_tab_);
    const QColor active(QStringLiteral("#345848"));
    bool range_ellipsis = false;
    for (int row = 0; row < regions_->rowCount() && !range_ellipsis; ++row) {
        for (int column = 0; column < regions_->columnCount(); ++column) {
            if (cell_text(regions_, row, column).contains(QStringLiteral("…"))) {
                range_ellipsis = true;
            }
        }
    }
    if (regions_tab_ != tabs_->count() - 1 || tabs_->tabText(regions_tab_) != QStringLiteral("Области") ||
        tabs_->tabText(0) != QStringLiteral("P, T") || regions_->rowCount() != 5 || regions_->columnCount() != 5 ||
        range_ellipsis || !cell_text(regions_, 0, 2).contains(QStringLiteral("от 0 до 350")) ||
        cell_text(regions_, 0, 1) != QStringLiteral("Жидкая вода") ||
        regions_->item(0, 1)->textAlignment() != Qt::AlignCenter ||
        regions_->item(0, 3)->textAlignment() != Qt::AlignCenter ||
        !cell_text(regions_, 0, 3).contains(QStringLiteral("Pнас")) ||
        cell_text(regions_, 0, 3).contains(QLatin1String("ps")) ||
        !cell_text(regions_, 2, 2).contains(QStringLiteral("590")) ||
        cell_text(regions_, 2, 2).contains(QStringLiteral("800")) ||
        cell_text(regions_, 3, 1) != QStringLiteral("Кривая насыщения") ||
        !cell_text(regions_, 2, 4).contains(QStringLiteral("Гельмгольца")) ||
        !cell_text(regions_, 4, 3).contains(QStringLiteral("50")) ||
        regions_->item(0, 0)->background().color() != active || regions_->item(1, 0)->background().color() == active ||
        regions_->item(0, 0)->foreground().color() != QColor(QStringLiteral("#3d9eea")) ||
        regions_->item(3, 1)->foreground().color() != QColor(QStringLiteral("#5ec2b7")) ||
        !regions_->item(0, 2)->data(Qt::UserRole).toString().contains(QStringLiteral("#3d9eea")) ||
        !regions_->item(0, 2)->data(Qt::UserRole).toString().contains(QStringLiteral("#e24b4b")) ||
        !regions_->item(2, 3)->toolTip().contains(QStringLiteral("областей 2 и 3")) ||
        (tabs_->width() > 400 && regions_rect.right() < tabs_->width() - 8)) {
        std::cout << "regions " << cell_text(regions_, 0, 1).toStdString() << " / "
                  << cell_text(regions_, 2, 2).toStdString() << " bg "
                  << regions_->item(0, 0)->background().color().name().toStdString() << " right "
                  << regions_rect.right() << "/" << tabs_->width() << "\n";
        return false;
    }
    regions_->clearSelection();
    regions_->item(0, 1)->setSelected(true);
    window::copy_selection(regions_);
    if (QGuiApplication::clipboard()->text() != QStringLiteral("Жидкая вода")) {
        std::cout << "copy region " << QGuiApplication::clipboard()->text().toStdString() << "\n";
        return false;
    }
    if (region_chart_ == nullptr) {
        std::cout << "region chart missing\n";
        return false;
    }
    const plot::Place& here = region_chart_->place();
    if (!here.known || here.on_saturation || here.primary != 1 || here.tab != QStringLiteral("P, T")) {
        std::cout << "region place " << here.tab.toStdString() << " primary " << here.primary << "\n";
        return false;
    }
    const QSizePolicy chart_policy = region_chart_->sizePolicy();
    const QSize chart_minimum      = region_chart_->minimumSize();
    const QSize chart_maximum      = region_chart_->maximumSize();
    region_chart_->setFixedSize(640, 360);
    QImage chart_image(region_chart_->size(), QImage::Format_RGB32);
    chart_image.fill(Qt::black);
    region_chart_->render(&chart_image);
    region_chart_->setMinimumSize(chart_minimum);
    region_chart_->setMaximumSize(chart_maximum);
    region_chart_->setSizePolicy(chart_policy);
    int vivid = 0;
    for (int y = 0; y < chart_image.height(); ++y) {
        for (int x = 0; x < chart_image.width(); ++x) {
            const QColor pixel = chart_image.pixelColor(x, y);
            if (pixel.blue() > pixel.red() + 8 && pixel.blue() > 40) {
                ++vivid;
            }
        }
    }
    if (vivid < 400) {
        std::cout << "region chart pixels " << vivid << "\n";
        return false;
    }
    const plot::LinePlot sampled =
        plot::sampleLine(plot_setup(), plot::Property::Density, 0, false, pressure_pa_, 280.0, 360.0);
    bool density_band = false;
    for (const plot::Curve& curve : sampled.curves) {
        for (const auto& point : curve.points) {
            if (point.second > 900.0 && point.second < 1100.0) {
                density_band = true;
            }
        }
    }
    if (sampled.finite < 20 || !density_band) {
        std::cout << "sample line " << sampled.finite << "\n";
        return false;
    }
    {
        const double pressure = 0.1e6;
        const undine::Saturation saturation = undine::if97::saturationAtPressure(pressure);
        plot::Setup setup;
        setup.mode             = QueryMode::PressureEnthalpy;
        setup.pair             = true;
        setup.first.quantity   = units::Quantity::Plain;
        setup.second.quantity  = units::Quantity::Plain;
        const double vary_min  = saturation.liquid().enthalpy() - 150000.0;
        const double vary_max  = saturation.vapor().enthalpy() + 150000.0;
        const plot::LinePlot temperature =
            plot::sampleLine(setup, plot::Property::Temperature, 0, false, pressure, vary_min, vary_max);
        const plot::LinePlot stepped =
            plot::sampleLine(setup, plot::Property::DTDh, 0, false, pressure, vary_min, vary_max);
        const auto on_step = [&](double enthalpy) {
            for (const plot::Curve& curve : stepped.curves) {
                for (std::size_t index = 1; index < curve.points.size(); ++index) {
                    const auto& left  = curve.points[index - 1];
                    const auto& right = curve.points[index];
                    if (left.first != right.first || std::abs(left.first - enthalpy) > 1.0) {
                        continue;
                    }
                    const double low  = std::min(left.second, right.second);
                    const double high = std::max(left.second, right.second);
                    if (low <= 1.0e-8 && high > 1.0e-4) {
                        return true;
                    }
                }
            }
            return false;
        };
        if (temperature.finite != 81 || stepped.finite != 85 || !on_step(saturation.liquid().enthalpy()) ||
            !on_step(saturation.vapor().enthalpy())) {
            std::cout << "phase step T " << temperature.finite << " dTdh " << stepped.finite << "\n";
            return false;
        }
    }

    tabs_->setCurrentIndex(static_cast<int>(QueryMode::SaturationPressure));
    recompute();
    if (cell_text(results_, 0, 1) != QStringLiteral("Жидкость") || cell_text(results_, 0, 2) != QStringLiteral("Пар")) {
        std::cout << "saturation " << cell_text(results_, 0, 1).toStdString() << " / "
                  << cell_text(results_, 0, 2).toStdString() << "\n";
        return false;
    }
    if (regions_->item(3, 0)->background().color() != active || regions_->item(0, 0)->background().color() != active ||
        regions_->item(1, 0)->background().color() != active || regions_->item(4, 0)->background().color() == active ||
        !pressure_margin_->text().contains(QStringLiteral("насыщение"))) {
        std::cout << "saturation regions " << regions_->item(3, 0)->background().color().name().toStdString() << " "
                  << pressure_margin_->text().toStdString() << "\n";
        return false;
    }

    tabs_->setCurrentIndex(static_cast<int>(QueryMode::PressureQuality));
    pressure_->setValue(1.0);
    quality_->setValue(0.4);
    recompute();
    if (cell_text(results_, 0, 1) != QStringLiteral("Двухфазное")) {
        std::cout << "mixture " << cell_text(results_, 0, 1).toStdString() << "\n";
        return false;
    }

    const undine::State seed = undine::if97::at(0.1e6, 298.15);
    tabs_->setCurrentIndex(static_cast<int>(QueryMode::PressureEnthalpy));
    pressure_->setValue(0.1);
    enthalpy_->setValue(seed.enthalpy() / 1000.0);
    recompute();
    const int temperature_row = row_named(results_, QStringLiteral("Температура"));
    const double shown_t      = cell_number(results_, temperature_row, 1, parsed);
    if (!parsed || shown_t < 24.0 || shown_t > 26.0) {
        std::cout << "inverse T " << cell_text(results_, temperature_row, 1).toStdString() << "\n";
        return false;
    }

    if (!check_formulas()) {
        return false;
    }

    show();
    const auto tank_height = [this](QueryMode mode) {
        tabs_->setCurrentIndex(static_cast<int>(mode));
        QGuiApplication::processEvents();
        return vessel_->height();
    };
    const int pressure_temperature = tank_height(QueryMode::PressureTemperature);
    const int enthalpy_entropy     = tank_height(QueryMode::EnthalpyEntropy);
    const int saturation           = tank_height(QueryMode::SaturationPressure);
    if (pressure_temperature < 120 || pressure_temperature != enthalpy_entropy || pressure_temperature != saturation) {
        std::cout << "vessel height " << pressure_temperature << " " << enthalpy_entropy << " " << saturation << "\n";
        return false;
    }
    tabs_->setCurrentIndex(regions_tab_);
    QGuiApplication::processEvents();
    int region_rows = regions_->horizontalHeader()->height() + regions_->frameWidth() * 2;
    for (int row = 0; row < regions_->rowCount(); ++row) {
        region_rows += regions_->rowHeight(row);
    }
    const int chart_top    = region_chart_->mapTo(regions_page_, QPoint(0, 0)).y();
    const int table_top    = regions_->mapTo(regions_page_, QPoint(0, 0)).y();
    const int table_bottom = table_top + regions_->height();
    if (std::abs(regions_->height() - region_rows) > 4 || region_chart_->height() < 280 ||
        table_top < chart_top + region_chart_->height() || regions_page_->height() - table_bottom > 16) {
        std::cout << "regions layout chart " << region_chart_->height() << " table " << regions_->height() << "/"
                  << region_rows << " at " << table_top << ".." << table_bottom << " page " << regions_page_->height()
                  << "\n";
        return false;
    }
    if (cell_text(regions_, 1, 3).contains(QStringLiteral("B23")) ||
        cell_text(regions_, 2, 3).contains(QStringLiteral("B23"))) {
        std::cout << "region boundary name\n";
        return false;
    }

    QSignalBlocker block_units(pressure_units_);
    const auto popup_at = [this](int index) {
        pressure_units_->setCurrentIndex(index);
        pressure_units_->showPopup();
        const QWidget* popup = pressure_units_->view()->parentWidget();
        const QPoint at      = popup == nullptr ? QPoint(-1, -1) : popup->pos();
        pressure_units_->hidePopup();
        return at;
    };
    const QPoint top       = popup_at(0);
    const QPoint bottom    = popup_at(pressure_units_->count() - 1);
    const int field_bottom = pressure_units_->mapToGlobal(QPoint(0, pressure_units_->height())).y();
    pressure_units_->setCurrentIndex(0);
    if (top.y() < 0 || top != bottom || top.y() + 4 < field_bottom) {
        std::cout << "unit popup " << top.x() << "," << top.y() << " " << bottom.x() << "," << bottom.y() << " field "
                  << field_bottom << "\n";
        return false;
    }

    tabs_->setCurrentIndex(static_cast<int>(QueryMode::PressureTemperature));
    QGuiApplication::processEvents();
    QImage tabs_image(tabs_->size(), QImage::Format_ARGB32_Premultiplied);
    tabs_image.fill(Qt::transparent);
    tabs_->render(&tabs_image);
    const auto tab_color = [this, &tabs_image](int index) {
        const QRect bounds = tabs_->tabRect(index);
        const int x        = std::clamp(bounds.left() + 8, 0, tabs_image.width() - 1);
        const int y        = std::clamp(bounds.bottom() - 4, 0, tabs_image.height() - 1);
        return tabs_image.pixelColor(x, y);
    };
    const auto teal = [](const QColor& color) {
        return color.green() > 70 && color.green() > color.red() + 30 && color.green() + 10 >= color.blue();
    };
    const auto blue = [](const QColor& color) {
        return color.blue() > 70 && color.blue() > color.green() + 20 && color.blue() > color.red() + 40;
    };
    const auto violet = [](const QColor& color) {
        return color.blue() > color.green() + 25 && color.red() > color.green() + 10 && color.red() + 20 < color.blue();
    };
    const QueryMode state_tabs[]     = {QueryMode::PressureTemperature, QueryMode::PressureEnthalpy,
                                        QueryMode::PressureEntropy, QueryMode::EnthalpyEntropy};
    const QueryMode saturated_tabs[] = {QueryMode::PressureQuality, QueryMode::TemperatureQuality,
                                        QueryMode::SaturationPressure, QueryMode::SaturationTemperature};
    const auto gap_width             = [this, &tabs_image](int index, const auto& fill) {
        const QRect bounds = tabs_->tabRect(index);
        const int y        = std::clamp(bounds.center().y(), 0, tabs_image.height() - 1);
        int width          = 0;
        for (int x = bounds.right(); x >= bounds.left() && width < 12; --x) {
            if (fill(tabs_image.pixelColor(std::clamp(x, 0, tabs_image.width() - 1), y))) {
                break;
            }
            ++width;
        }
        return width;
    };
    bool state_marked = true;
    for (const QueryMode mode : state_tabs) {
        if (!blue(tab_color(static_cast<int>(mode)))) {
            state_marked = false;
        }
    }
    bool saturated_marked = true;
    for (const QueryMode mode : saturated_tabs) {
        if (!teal(tab_color(static_cast<int>(mode)))) {
            saturated_marked = false;
        }
    }
    const int state_gap = gap_width(static_cast<int>(QueryMode::PressureEnthalpy), blue);
    const int sat_gap   = gap_width(static_cast<int>(QueryMode::PressureQuality), teal);
    if (state_gap != sat_gap || state_gap < 3 || state_gap > 5) {
        state_marked = false;
    }
    int assistant_tab = -1;
    for (int index = 0; index < tabs_->count(); ++index) {
        if (tabs_->tabText(index) == QStringLiteral("ИИ")) {
            assistant_tab = index;
        }
    }
    const bool assistant_marked =
        assistant_tab < 0 || (violet(tab_color(assistant_tab)) && !teal(tab_color(assistant_tab)));
    if (!state_marked || !saturated_marked || !assistant_marked ||
        tabs_->tabData(static_cast<int>(QueryMode::PressureTemperature)).toInt() == 1 ||
        tabs_->tabData(static_cast<int>(QueryMode::SaturationPressure)).toInt() != 1) {
        const QColor plain = tab_color(static_cast<int>(QueryMode::PressureTemperature));
        const QColor sat   = tab_color(static_cast<int>(QueryMode::SaturationPressure));
        const QColor ai    = assistant_tab < 0 ? QColor() : tab_color(assistant_tab);
        std::cout << "tab colors " << plain.name().toStdString() << " " << sat.name().toStdString() << " "
                  << ai.name().toStdString() << "\n";
        return false;
    }

    pressure_->setValue(0.1);
    temperature_->setValue(25.0);
    show_view(TableView::Thermal);
    bool beta_ok              = false;
    bool kappa_t_ok           = false;
    bool kappa_s_ok           = false;
    const int expansivity_row = row_named(results_, QStringLiteral("Объёмное расширение"));
    const double beta         = cell_number(results_, expansivity_row, 1, beta_ok);
    const double kappa_t =
        cell_number(results_, row_named(results_, QStringLiteral("Изотермическая сжимаемость")), 1, kappa_t_ok);
    const double kappa_s =
        cell_number(results_, row_named(results_, QStringLiteral("Изоэнтропийная сжимаемость")), 1, kappa_s_ok);
    if (!beta_ok || beta < 1.0e-4 || beta > 5.0e-4 || !kappa_t_ok || kappa_t < 2.0e-4 || kappa_t > 8.0e-4 ||
        !kappa_s_ok || !(kappa_s > 0.0) || row_named(results_, QStringLiteral("Энтальпия")) >= 0 ||
        results_->cellWidget(expansivity_row, 2) != nullptr ||
        cell_text(results_, expansivity_row, 2) != QStringLiteral("1/К")) {
        std::cout << "thermal "
                  << cell_text(results_, row_named(results_, QStringLiteral("Объёмное расширение")), 1).toStdString()
                  << "\n";
        return false;
    }
    show_view(TableView::Caloric);
    bool gamma_ok      = false;
    bool throttle_ok   = false;
    const double gamma = cell_number(results_, row_named(results_, QStringLiteral("Показатель адиабаты")), 1, gamma_ok);
    const double throttle =
        cell_number(results_, row_named(results_, QStringLiteral("Коэффициент Джоуля–Томсона")), 1, throttle_ok);
    if (!gamma_ok || gamma < 1.0 || gamma > 1.2 || !throttle_ok || !(throttle < 0.0) || throttle < -2.0 ||
        row_named(results_, QStringLiteral("Вязкость")) >= 0) {
        std::cout
            << "caloric "
            << cell_text(results_, row_named(results_, QStringLiteral("Показатель адиабаты")), 1).toStdString() << " / "
            << cell_text(results_, row_named(results_, QStringLiteral("Коэффициент Джоуля–Томсона")), 1).toStdString()
            << "\n";
        return false;
    }
    show_view(TableView::Transport);
    if (results_->rowCount() != 3 || row_named(results_, QStringLiteral("Вязкость")) < 0 ||
        row_named(results_, QStringLiteral("Энтальпия")) >= 0) {
        std::cout << "transport rows " << results_->rowCount() << "\n";
        return false;
    }
    show_view(TableView::All);
    const int all_phase     = row_named(results_, QStringLiteral("Фаза"));
    const int all_density   = row_named(results_, QStringLiteral("Плотность"));
    const int all_enthalpy  = row_named(results_, QStringLiteral("Энтальпия"));
    const int all_latent    = row_named(results_, QStringLiteral("Теплота парообразования"));
    const int all_viscosity = row_named(results_, QStringLiteral("Вязкость"));
    const int all_prandtl   = row_named(results_, QStringLiteral("Число Прандтля"));
    const int all_slope     = row_named(results_, QStringLiteral("(∂ρ/∂p)_h"));
    const int all_heat      = row_named(results_, QStringLiteral("(∂T/∂h)_p"));
    const int all_curve     = row_named(results_, QStringLiteral("(dT/dp)_нас"));
    const int all_along     = row_named(results_, QStringLiteral("(dρ/dT)_нас"));
    if (views_->buttons().isEmpty() || views_->buttons().first()->text() != QStringLiteral("Все") ||
        results_->horizontalHeaderItem(0)->text() != QStringLiteral("Свойство") || all_phase != 0 ||
        !(all_phase < all_density && all_density < all_enthalpy && all_enthalpy < all_latent &&
          all_latent < all_viscosity && all_viscosity < all_prandtl && all_prandtl + 1 == all_slope &&
          all_slope < all_heat && all_heat + 7 == all_curve && all_along + 1 == results_->rowCount()) ||
        all_heat != results_->rowCount() - 12 || results_->rowCount() != 23 + DERIVATIVE_ROWS ||
        row_named(results_, QStringLiteral("Термические")) >= 0) {
        std::cout << "all rows " << results_->rowCount() << " slope " << all_slope << "\n";
        return false;
    }
    bool latent_ok            = false;
    const double latent_shown = cell_number(results_, all_latent, 1, latent_ok);
    const double latent_kj    = undine::if97::saturationAtPressure(pressure_pa_).latentHeat() * 1.0e-3;
    if (!latent_ok || std::abs(latent_shown - latent_kj) > 0.2) {
        std::cout << "latent " << cell_text(results_, all_latent, 1).toStdString() << "\n";
        return false;
    }
    QGuiApplication::processEvents();
    QImage sheet(results_->viewport()->size(), QImage::Format_ARGB32_Premultiplied);
    sheet.fill(Qt::black);
    results_->viewport()->render(&sheet);
    const QColor rule(QStringLiteral("#8ea0b5"));
    const auto rule_hits = [&sheet, &rule](const QRect& cell) {
        int hits    = 0;
        const int x = std::clamp(cell.left() + 6, 0, sheet.width() - 1);
        for (int y = cell.bottom() - 1; y <= cell.bottom() + 1; ++y) {
            if (y < 0 || y >= sheet.height()) {
                continue;
            }
            const QColor pixel = sheet.pixelColor(x, y);
            if (std::abs(pixel.red() - rule.red()) <= 8 && std::abs(pixel.green() - rule.green()) <= 8 &&
                std::abs(pixel.blue() - rule.blue()) <= 8) {
                ++hits;
            }
        }
        return hits;
    };
    const QRect tension = results_->visualRect(
        results_->model()->index(row_named(results_, QStringLiteral("Поверхностное натяжение")), 0));
    const QRect phase = results_->visualRect(results_->model()->index(all_phase, 0));
    const QRect speed =
        results_->visualRect(results_->model()->index(row_named(results_, QStringLiteral("Скорость звука")), 0));
    if (rule_hits(tension) < 2 || rule_hits(speed) < 2 || rule_hits(phase) != 0) {
        const QColor sample = sheet.pixelColor(std::clamp(tension.left() + 6, 0, sheet.width() - 1),
                                               std::clamp(tension.bottom(), 0, sheet.height() - 1));
        std::cout << "group line " << rule_hits(tension) << " " << rule_hits(speed) << " " << rule_hits(phase) << " px "
                  << sample.red() << "," << sample.green() << "," << sample.blue() << "\n";
        return false;
    }

    const auto close_enough = [](double shown, double expected) {
        const double scale = std::max(std::abs(expected), 1.0e-12);
        return std::abs(shown - expected) <= 1.0e-4 * scale;
    };
    show_view(TableView::Derivatives);
    const int slope_row                = row_named(results_, QStringLiteral("(∂T/∂h)_p"));
    const int volume_row               = row_named(results_, QStringLiteral("(∂v/∂p)_h"));
    bool slope_ok                      = false;
    const double slope                 = cell_number(results_, slope_row, 1, slope_ok);
    const int internal_row             = row_named(results_, QStringLiteral("(∂ρ/∂p)_u"));
    bool internal_ok                   = false;
    const double internal              = cell_number(results_, internal_row, 1, internal_ok);
    const undine::State expected = undine::if97::derivativesAt(state_);
    const QString slope_text     = cell_text(results_, slope_row, 1);
    if (table_view_ != TableView::Derivatives || results_->rowCount() != DERIVATIVE_ROWS ||
        results_->columnCount() != 3 || results_->horizontalHeaderItem(0)->text() != QStringLiteral("Производная") ||
        cell_text(results_, 0, 2) != QStringLiteral("кг/(м³·Па)") || volume_row < 0 || !slope_ok || !internal_ok ||
        slope_text.contains(QLatin1Char('.')) || !close_enough(slope, expected.dT_dh_p()) ||
        !close_enough(internal, expected.drho_dp_u()) || !std::isfinite(expected.dv_dp_h()) ||
        cell_text(results_, row_named(results_, QStringLiteral("(dT/dp)_нас")), 1) != QStringLiteral("—") ||
        cell_text(results_, row_named(results_, QStringLiteral("(dh/dp)_нас")), 1) != QStringLiteral("—")) {
        std::cout << "derivatives " << slope_text.toStdString() << " rows " << results_->rowCount() << "\n";
        return false;
    }

    tabs_->setCurrentIndex(static_cast<int>(QueryMode::PressureQuality));
    pressure_->setValue(1.0);
    quality_->setValue(0.4);
    const int isotherm = row_named(results_, QStringLiteral("(∂T/∂h)_p"));
    const int energy   = row_named(results_, QStringLiteral("(∂T/∂u)_p"));
    if (cell_text(results_, isotherm, 1) != QStringLiteral("0") ||
        cell_text(results_, energy, 1) != QStringLiteral("0") || cell_text(results_, 0, 1) == QStringLiteral("—")) {
        std::cout << "two-phase derivative " << cell_text(results_, isotherm, 1).toStdString() << " / "
                  << cell_text(results_, energy, 1).toStdString() << " / "
                  << cell_text(results_, 0, 1).toStdString() << "\n";
        return false;
    }
    const int curve_row         = row_named(results_, QStringLiteral("(dT/dp)_нас"));
    bool curve_ok               = false;
    const double curve          = cell_number(results_, curve_row, 1, curve_ok);
    const double curve_expected = undine::if97::saturationTemperatureSlope(state_.pressure());
    const double curve_scale    = std::max(std::abs(curve_expected), 1.0e-12);
    if (!curve_ok || std::abs(curve - curve_expected) > 1.0e-4 * curve_scale ||
        cell_text(results_, row_named(results_, QStringLiteral("(dh/dp)_нас")), 1) != QStringLiteral("—")) {
        std::cout << "two-phase saturation slope " << cell_text(results_, curve_row, 1).toStdString() << "\n";
        return false;
    }
    show_view(TableView::Transport);
    const int mixture_viscosity          = row_named(results_, QStringLiteral("Вязкость"));
    const int mixture_heat               = row_named(results_, QStringLiteral("Теплопроводность"));
    const int mixture_prandtl            = row_named(results_, QStringLiteral("Число Прандтля"));
    const QTableWidgetItem* mixture_item = results_->item(mixture_viscosity, 1);
    if (cell_text(results_, mixture_viscosity, 1) == QStringLiteral("—") ||
        cell_text(results_, mixture_heat, 1) == QStringLiteral("—") ||
        cell_text(results_, mixture_prandtl, 1) != QStringLiteral("—") || mixture_item == nullptr ||
        !mixture_item->toolTip().contains(QStringLiteral("гармоническое среднее"))) {
        std::cout << "mixture transport " << cell_text(results_, mixture_viscosity, 1).toStdString() << " / "
                  << cell_text(results_, mixture_heat, 1).toStdString() << "\n";
        return false;
    }
    show_view(TableView::Derivatives);

    tabs_->setCurrentIndex(static_cast<int>(QueryMode::SaturationPressure));
    bool liquid_ok                            = false;
    bool vapor_ok                             = false;
    const double liquid_slope                 = cell_number(results_, 0, 1, liquid_ok);
    const double vapor_slope                  = cell_number(results_, 0, 2, vapor_ok);
    const undine::State liquid_expected = undine::if97::derivativesAt(saturation_.liquid());
    const undine::State vapor_expected  = undine::if97::derivativesAt(saturation_.vapor());
    if (results_->columnCount() != 4 || !liquid_ok || !vapor_ok ||
        !close_enough(liquid_slope, liquid_expected.drho_dp_h()) ||
        !close_enough(vapor_slope, vapor_expected.drho_dp_h()) ||
        std::abs(liquid_slope - vapor_slope) <= 1.0e-4 * std::max(std::abs(liquid_slope), std::abs(vapor_slope)) ||
        cell_text(results_, 0, 3) != QStringLiteral("кг/(м³·Па)")) {
        std::cout << "saturation derivatives " << cell_text(results_, 0, 1).toStdString() << " / "
                  << cell_text(results_, 0, 2).toStdString() << "\n";
        return false;
    }
    const int saturation_curve    = row_named(results_, QStringLiteral("(dT/dp)_нас"));
    const int saturation_along    = row_named(results_, QStringLiteral("(dh/dp)_нас"));
    bool curve_liquid_ok          = false;
    bool curve_vapor_ok           = false;
    bool along_liquid_ok          = false;
    bool along_vapor_ok           = false;
    const double curve_liquid     = cell_number(results_, saturation_curve, 1, curve_liquid_ok);
    const double curve_vapor      = cell_number(results_, saturation_curve, 2, curve_vapor_ok);
    const double along_liquid     = cell_number(results_, saturation_along, 1, along_liquid_ok);
    const double along_vapor      = cell_number(results_, saturation_along, 2, along_vapor_ok);
    const double saturation_slope = undine::if97::saturationTemperatureSlope(saturation_.pressure());
    if (!curve_liquid_ok || !curve_vapor_ok || !along_liquid_ok || !along_vapor_ok ||
        !close_enough(curve_liquid, saturation_slope) || !close_enough(curve_vapor, saturation_slope) ||
        !close_enough(along_liquid, saturation_.liquid().saturationEnthalpyPressure(saturation_slope)) ||
        !close_enough(along_vapor, saturation_.vapor().saturationEnthalpyPressure(saturation_slope)) ||
        std::abs(along_liquid - along_vapor) <= 1.0e-4 * std::max(std::abs(along_liquid), std::abs(along_vapor))) {
        std::cout << "saturation line " << cell_text(results_, saturation_along, 1).toStdString() << " / "
                  << cell_text(results_, saturation_along, 2).toStdString() << "\n";
        return false;
    }
    show_view(TableView::Caloric);
    const int latent_row            = row_named(results_, QStringLiteral("Теплота парообразования"));
    const QString latent_liquid     = cell_text(results_, latent_row, 1);
    const QString latent_vapor      = cell_text(results_, latent_row, 2);
    bool latent_pair_ok             = false;
    const double latent_pair        = cell_number(results_, latent_row, 1, latent_pair_ok);
    const double latent_pair_expect = saturation_.latentHeat() * 1.0e-3;
    if (latent_liquid != latent_vapor || !latent_pair_ok || std::abs(latent_pair - latent_pair_expect) > 0.2 ||
        row_named(results_, QStringLiteral("Вязкость")) >= 0) {
        std::cout << "latent pair " << latent_liquid.toStdString() << " / " << latent_vapor.toStdString() << "\n";
        return false;
    }

    show_view(TableView::State);
    if (table_view_ != TableView::State || row_named(results_, QStringLiteral("Плотность")) >= 0 ||
        results_->horizontalHeaderItem(0)->text() != QStringLiteral("Свойство") ||
        cell_text(results_, 0, 1) != QStringLiteral("Жидкость") || cell_text(results_, 0, 2) != QStringLiteral("Пар")) {
        std::cout << "state back " << cell_text(results_, 0, 1).toStdString() << "\n";
        return false;
    }

    tabs_->setCurrentIndex(static_cast<int>(QueryMode::PressureTemperature));
    pressure_->setValue(3.5);
    temperature_->setValue(40.0);
    tabs_->setCurrentIndex(static_cast<int>(QueryMode::PressureEnthalpy));
    if (std::abs(pressure_->value() - 0.1) > 1e-9) {
        std::cout << "shared pressure " << pressure_->value() << "\n";
        return false;
    }
    enthalpy_->setValue(500.0);
    tabs_->setCurrentIndex(static_cast<int>(QueryMode::EnthalpyEntropy));
    if (std::abs(enthalpy_->value() - seed.enthalpy() / 1000.0) > 5e-4) {
        std::cout << "shared enthalpy " << enthalpy_->value() << "\n";
        return false;
    }
    entropy_->setValue(1.5);
    tabs_->setCurrentIndex(static_cast<int>(QueryMode::PressureEntropy));
    if (std::abs(entropy_->value() - seed.entropy() / 1000.0) > 5e-6) {
        std::cout << "shared entropy " << entropy_->value() << "\n";
        return false;
    }
    tabs_->setCurrentIndex(static_cast<int>(QueryMode::PressureQuality));
    quality_->setValue(0.25);
    tabs_->setCurrentIndex(static_cast<int>(QueryMode::TemperatureQuality));
    if (std::abs(temperature_->value() - 25.0) > 1e-9 || std::abs(quality_->value()) > 1e-9) {
        std::cout << "shared quality T " << temperature_->value() << " x " << quality_->value() << "\n";
        return false;
    }
    tabs_->setCurrentIndex(static_cast<int>(QueryMode::PressureTemperature));
    if (std::abs(pressure_->value() - 3.5) > 1e-9 || std::abs(temperature_->value() - 40.0) > 1e-9) {
        std::cout << "lost input p " << pressure_->value() << " T " << temperature_->value() << "\n";
        return false;
    }
    tabs_->setCurrentIndex(static_cast<int>(QueryMode::EnthalpyEntropy));
    if (std::abs(entropy_->value() - 1.5) > 1e-9) {
        std::cout << "lost entropy " << entropy_->value() << "\n";
        return false;
    }
    tabs_->setCurrentIndex(static_cast<int>(QueryMode::PressureQuality));
    if (std::abs(quality_->value() - 0.25) > 1e-9) {
        std::cout << "lost quality " << quality_->value() << "\n";
        return false;
    }

    tabs_->setCurrentIndex(static_cast<int>(QueryMode::SaturationPressure));
    const double pressure_cap = units::from_si(units::Quantity::Pressure, 0, undine::CRITICAL_PRESSURE);
    pressure_->setValue(pressure_cap + 10.0);
    if (!pressure_margin_->text().contains(QStringLiteral("критическая")) ||
        !temperature_margin_->text().contains(QStringLiteral("критическая"))) {
        std::cout << "critical pressure margin " << pressure_margin_->text().toStdString() << " / "
                  << temperature_margin_->text().toStdString() << "\n";
        return false;
    }
    tabs_->setCurrentIndex(static_cast<int>(QueryMode::SaturationTemperature));
    const double temperature_cap = units::from_si(units::Quantity::Temperature, 0, undine::CRITICAL_TEMPERATURE);
    temperature_->setValue(temperature_cap + 100.0);
    tabs_->setCurrentIndex(static_cast<int>(QueryMode::PressureTemperature));
    const bool saturation_open = pressure_->maximum() < 50.0;
    tabs_->setCurrentIndex(static_cast<int>(QueryMode::SaturationPressure));
    if (std::abs(pressure_->maximum() - pressure_cap) > 1e-6 || pressure_->value() > pressure_cap + 1e-6 ||
        saturation_open) {
        std::cout << "saturation pressure max " << pressure_->maximum() << " value " << pressure_->value() << "\n";
        return false;
    }
    tabs_->setCurrentIndex(static_cast<int>(QueryMode::SaturationTemperature));
    if (std::abs(temperature_->maximum() - temperature_cap) > 1e-4 || temperature_->value() > temperature_cap + 1e-4) {
        std::cout << "saturation temperature max " << temperature_->maximum() << " value " << temperature_->value()
                  << "\n";
        return false;
    }
    if (!pressure_margin_->text().contains(QStringLiteral("критическая")) ||
        !temperature_margin_->text().contains(QStringLiteral("критическая")) ||
        pressure_margin_->text().contains(QStringLiteral("выше")) ||
        temperature_margin_->text().contains(QStringLiteral("выше"))) {
        std::cout << "critical temperature margin " << pressure_margin_->text().toStdString() << " / "
                  << temperature_margin_->text().toStdString() << "\n";
        return false;
    }
    show_view(TableView::All);
    const auto diverges = [this](const QString& name) {
        const int row  = row_named(results_, name);
        bool left_ok   = false;
        bool right_ok  = false;
        const double left  = cell_number(results_, row, 1, left_ok);
        const double right = cell_number(results_, row, 2, right_ok);
        return left_ok && right_ok && left > 1000.0 && right > 1000.0;
    };
    const int heat_row      = row_named(results_, QStringLiteral("Изохорная теплоёмкость"));
    const int kept_enthalpy = row_named(results_, QStringLiteral("Энтальпия"));
    if (!diverges(QStringLiteral("Изобарная теплоёмкость")) || !diverges(QStringLiteral("Объёмное расширение")) ||
        cell_text(results_, heat_row, 1) == QStringLiteral("—") ||
        cell_text(results_, kept_enthalpy, 1) == QStringLiteral("—")) {
        std::cout << "critical cells "
                  << cell_text(results_, row_named(results_, QStringLiteral("Изобарная теплоёмкость")), 1).toStdString()
                  << " / "
                  << cell_text(results_, row_named(results_, QStringLiteral("Объёмное расширение")), 1).toStdString()
                  << "\n";
        return false;
    }
    temperature_->setValue(temperature_cap - 0.05);
    bool near_cp_ok   = false;
    bool near_beta_ok = false;
    const double near_cp =
        cell_number(results_, row_named(results_, QStringLiteral("Изобарная теплоёмкость")), 1, near_cp_ok);
    const double near_beta =
        cell_number(results_, row_named(results_, QStringLiteral("Объёмное расширение")), 1, near_beta_ok);
    if (!near_cp_ok || near_cp < 1000.0 || !near_beta_ok || near_beta < 1.0) {
        std::cout << "near critical "
                  << cell_text(results_, row_named(results_, QStringLiteral("Изобарная теплоёмкость")), 1).toStdString()
                  << " / "
                  << cell_text(results_, row_named(results_, QStringLiteral("Объёмное расширение")), 1).toStdString()
                  << "\n";
        return false;
    }
    pressure_units_->setCurrentIndex(2);
    const int unit_before = pressure_units_->currentIndex();
    QWheelEvent scroll_up(QPointF(4, 4), QPointF(4, 4), QPoint(), QPoint(0, 120), Qt::NoButton, Qt::NoModifier,
                          Qt::NoScrollPhase, false);
    QWheelEvent scroll_down(QPointF(4, 4), QPointF(4, 4), QPoint(), QPoint(0, -120), Qt::NoButton, Qt::NoModifier,
                            Qt::NoScrollPhase, false);
    QGuiApplication::sendEvent(pressure_units_, &scroll_up);
    QGuiApplication::sendEvent(pressure_units_, &scroll_down);
    const int unit_after = pressure_units_->currentIndex();
    pressure_units_->setCurrentIndex(0);
    if (unit_after != unit_before) {
        std::cout << "wheel unit " << unit_after << "\n";
        return false;
    }

    tabs_->setCurrentIndex(static_cast<int>(QueryMode::PressureQuality));
    pressure_->setValue(pressure_cap + 10.0);
    tabs_->setCurrentIndex(static_cast<int>(QueryMode::PressureTemperature));
    const bool quality_pressure_open = pressure_->maximum() < 50.0;
    tabs_->setCurrentIndex(static_cast<int>(QueryMode::PressureQuality));
    if (std::abs(pressure_->maximum() - pressure_cap) > 1e-6 || pressure_->value() > pressure_cap + 1e-6 ||
        quality_pressure_open || !quality_->isEnabled() || !quality_units_->isEnabled() ||
        std::abs(quality_->value() - 0.25) > 1e-9) {
        std::cout << "quality pressure max " << pressure_->maximum() << " value " << pressure_->value() << " x "
                  << quality_->value() << "\n";
        return false;
    }
    pressure_->setValue(1.0);
    if (!quality_->isEnabled() || !quality_units_->isEnabled() || std::abs(quality_->value() - 0.25) > 1e-9) {
        std::cout << "quality restored " << quality_->value() << "\n";
        return false;
    }
    pressure_->setValue(pressure_cap);
    tabs_->setCurrentIndex(static_cast<int>(QueryMode::TemperatureQuality));
    temperature_->setValue(temperature_cap + 100.0);
    tabs_->setCurrentIndex(static_cast<int>(QueryMode::PressureTemperature));
    const bool quality_temperature_open = temperature_->maximum() < 1000.0;
    tabs_->setCurrentIndex(static_cast<int>(QueryMode::TemperatureQuality));
    if (std::abs(temperature_->maximum() - temperature_cap) > 1e-4 || temperature_->value() > temperature_cap + 1e-4 ||
        quality_temperature_open || !quality_->isEnabled() || !quality_units_->isEnabled() ||
        std::abs(quality_->value()) > 1e-9 || !temperature_margin_->text().contains(QStringLiteral("критическая")) ||
        !pressure_margin_->text().contains(QStringLiteral("критическая"))) {
        std::cout << "quality temperature max " << temperature_->maximum() << " value " << temperature_->value()
                  << " margin " << temperature_margin_->text().toStdString() << " / "
                  << pressure_margin_->text().toStdString() << "\n";
        return false;
    }
    const int phase_row = row_named(results_, QStringLiteral("Фаза"));
    if (cell_text(results_, phase_row, 1) != QStringLiteral("Жидкость")) {
        std::cout << "critical temperature phase " << cell_text(results_, phase_row, 1).toStdString() << "\n";
        return false;
    }
    tabs_->setCurrentIndex(static_cast<int>(QueryMode::PressureQuality));
    if (cell_text(results_, phase_row, 1) != QStringLiteral("Двухфазное") ||
        std::abs(quality_->value() - 0.25) > 1e-9) {
        std::cout << "critical pressure phase " << cell_text(results_, phase_row, 1).toStdString() << " x "
                  << quality_->value() << "\n";
        return false;
    }

    open_plot();
    QWidget* graph = nullptr;
    const auto widgets = findChildren<QWidget*>();
    for (QWidget* widget : widgets) {
        if (widget->windowTitle() == QStringLiteral("Графики")) {
            graph = widget;
            break;
        }
    }
    auto* plot_tabs = graph == nullptr ? nullptr : graph->findChild<QTabBar*>();
    auto* vary_first  = graph == nullptr ? nullptr : graph->findChild<QCheckBox*>(QStringLiteral("plotVary0"));
    auto* vary_second = graph == nullptr ? nullptr : graph->findChild<QCheckBox*>(QStringLiteral("plotVary1"));
    if (plot_tabs == nullptr || plot_tabs->count() != 8 || plot_tabs->tabText(0) != QStringLiteral("P, T") ||
        plot_tabs->tabText(6) != QStringLiteral("насыщ. P") || vary_first == nullptr || vary_second == nullptr ||
        !vary_first->isChecked() || vary_second->isChecked() ||
        vary_first->text() != QStringLiteral("переменный") || vary_second->text() != QStringLiteral("постоянный")) {
        std::cout << "plot window\n";
        return false;
    }
    bool saw_from = false;
    bool saw_to   = false;
    for (QLabel* label : graph->findChildren<QLabel*>()) {
        saw_from = saw_from || label->text() == QStringLiteral("от");
        saw_to   = saw_to || label->text() == QStringLiteral("до");
    }
    if (!saw_from || !saw_to) {
        std::cout << "plot range\n";
        return false;
    }
    vary_first->setChecked(false);
    if (vary_first->isChecked() || !vary_second->isChecked() || vary_second->text() != QStringLiteral("переменный") ||
        vary_first->text() != QStringLiteral("постоянный")) {
        std::cout << "plot pair " << vary_first->text().toStdString() << " / " << vary_second->text().toStdString()
                  << "\n";
        return false;
    }
    plot_tabs->setCurrentIndex(6);
    if (plot_tabs->currentIndex() != 6 || vary_first->isVisible() || vary_second->isVisible()) {
        std::cout << "plot saturation\n";
        return false;
    }
    auto* build = graph->findChild<QPushButton*>(QStringLiteral("plotBuild"));
    if (build == nullptr) {
        std::cout << "plot build\n";
        return false;
    }
    build->click();
    QLabel* plot_status = nullptr;
    const auto labels = graph->findChildren<QLabel*>();
    for (QLabel* label : labels) {
        if (label->text().contains(QStringLiteral("Точек:"))) {
            plot_status = label;
            break;
        }
    }
    if (plot_status == nullptr) {
        std::cout << "plot curve\n";
        return false;
    }
    for (int extra = 0; extra < 12; ++extra) {
        open_plot();
    }
    const auto count_graphs = [this] {
        int graphs = 0;
        for (QWidget* widget : findChildren<QWidget*>()) {
            if (widget->isVisible() && widget->windowTitle() == QStringLiteral("Графики")) {
                ++graphs;
            }
        }
        return graphs;
    };
    if (count_graphs() != 10) {
        std::cout << "plot count " << count_graphs() << "\n";
        return false;
    }
    while (count_graphs() > 0) {
        for (QWidget* widget : findChildren<QWidget*>()) {
            if (widget->isVisible() && widget->windowTitle() == QStringLiteral("Графики")) {
                widget->close();
                break;
            }
        }
    }
    return true;
}
