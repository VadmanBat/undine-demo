// Created by Vadim on 07.10.2026.

#include "ai/formula/formulas.hpp"
#include "ai/tools/water-tools.hpp"
#include "app/table/table-copy.hpp"
#include "app/window/main-window.hpp"
#include "undine/derivatives.hpp"
#include "undine/if97.hpp"
#include "vessel/view/vessel-view.hpp"

#include <algorithm>
#include <cmath>
#include <iostream>
#include <QClipboard>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QGuiApplication>
#include <QImage>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSignalBlocker>
#include <QTabBar>
#include <QTableWidget>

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
    const int density_row          = row_named(results_, QStringLiteral("Плотность"));
    bool parsed                    = false;
    const double density           = cell_number(results_, density_row, 1, parsed);
    const QString density_text     = cell_text(results_, density_row, 1);
    const int pressure_row         = row_named(results_, QStringLiteral("Давление"));
    const int enthalpy_row         = row_named(results_, QStringLiteral("Энтальпия"));
    const QString pressure_text    = cell_text(results_, pressure_row, 1);
    const QString temperature_text = cell_text(results_, row_named(results_, QStringLiteral("Температура")), 1);
    const QString enthalpy_text    = cell_text(results_, enthalpy_row, 1);
    if (!temperature_margin_->text().contains(QStringLiteral("недогрев")) ||
        !pressure_margin_->text().contains(QStringLiteral("выше")) ||
        !pressure_margin_->text().contains(QStringLiteral("нас"))) {
        std::cout << "margin " << temperature_margin_->text().toStdString() << " / "
                  << pressure_margin_->text().toStdString() << "\n";
        return false;
    }
    if (!parsed || density < 900.0 || density > 1100.0 || density_text.contains(QLatin1Char('.')) ||
        fraction_digits(density_text) != 3 || fraction_digits(pressure_text) != 5 ||
        fraction_digits(temperature_text) != 2 || fraction_digits(enthalpy_text) != 1) {
        std::cout << "density " << density_text.toStdString() << " p " << pressure_text.toStdString() << " T "
                  << temperature_text.toStdString() << " h " << enthalpy_text.toStdString() << "\n";
        return false;
    }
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
    if (regions_tab_ != tabs_->count() - 1 || tabs_->tabText(regions_tab_) != QStringLiteral("Области") ||
        tabs_->tabText(0) != QStringLiteral("P, T") || regions_->rowCount() != 5 || regions_->columnCount() != 5 ||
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
    enthalpy_->setValue(seed.enthalpy / 1000.0);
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

    QGuiApplication::processEvents();
    QImage tabs_image(tabs_->size(), QImage::Format_ARGB32_Premultiplied);
    tabs_image.fill(Qt::transparent);
    tabs_->render(&tabs_image);
    const auto cap_pixels = [this, &tabs_image](int index) {
        const QRect bounds = tabs_->tabRect(index);
        int count          = 0;
        const int y0       = std::clamp(bounds.top() + 1, 0, tabs_image.height() - 1);
        const int y1       = std::clamp(bounds.top() + 3, 0, tabs_image.height() - 1);
        const int x0       = std::clamp(bounds.left() + 8, 0, tabs_image.width() - 1);
        const int x1       = std::clamp(bounds.right() - 8, 0, tabs_image.width() - 1);
        for (int y = y0; y <= y1; ++y) {
            for (int x = x0; x <= x1; ++x) {
                const QColor color = tabs_image.pixelColor(x, y);
                if (std::abs(color.red() - 94) <= 20 && std::abs(color.green() - 194) <= 20 &&
                    std::abs(color.blue() - 183) <= 20) {
                    ++count;
                }
            }
        }
        return count;
    };
    const int plain_cap              = cap_pixels(static_cast<int>(QueryMode::PressureTemperature));
    const QueryMode saturated_tabs[] = {QueryMode::PressureQuality, QueryMode::TemperatureQuality,
                                        QueryMode::SaturationPressure, QueryMode::SaturationTemperature};
    bool saturated_marked            = plain_cap == 0;
    for (const QueryMode mode : saturated_tabs) {
        if (cap_pixels(static_cast<int>(mode)) < 30) {
            saturated_marked = false;
        }
    }
    if (!saturated_marked || tabs_->tabData(static_cast<int>(QueryMode::PressureTemperature)).toInt() == 1 ||
        tabs_->tabData(static_cast<int>(QueryMode::SaturationPressure)).toInt() != 1) {
        std::cout << "saturation tabs " << plain_cap << " " << cap_pixels(static_cast<int>(QueryMode::PressureQuality))
                  << " " << cap_pixels(static_cast<int>(QueryMode::SaturationPressure)) << "\n";
        return false;
    }

    const auto close_enough = [](double shown, double expected) {
        const double scale = std::max(std::abs(expected), 1.0e-12);
        return std::abs(shown - expected) <= 1.0e-4 * scale;
    };
    tabs_->setCurrentIndex(static_cast<int>(QueryMode::PressureTemperature));
    pressure_->setValue(0.1);
    temperature_->setValue(25.0);
    derivatives_->setChecked(true);
    QGuiApplication::processEvents();
    const int slope_row                = row_named(results_, QStringLiteral("(∂T/∂h)_p"));
    bool slope_ok                      = false;
    const double slope                 = cell_number(results_, slope_row, 1, slope_ok);
    const undine::Derivatives expected = undine::if97::derivativesAt(state_);
    const QString slope_text           = cell_text(results_, slope_row, 1);
    if (!derivatives_view_ || !derivatives_note_->isVisible() || results_->rowCount() != DERIVATIVE_ROWS ||
        results_->columnCount() != 3 || results_->horizontalHeaderItem(0)->text() != QStringLiteral("Производная") ||
        cell_text(results_, 0, 2) != QStringLiteral("кг/(м³·Па)") || !slope_ok ||
        slope_text.contains(QLatin1Char('.')) || !close_enough(slope, expected.dT_dh_p) ||
        !std::isfinite(expected.drho_dp_h)) {
        std::cout << "derivatives " << slope_text.toStdString() << " rows " << results_->rowCount() << "\n";
        return false;
    }

    tabs_->setCurrentIndex(static_cast<int>(QueryMode::PressureQuality));
    pressure_->setValue(1.0);
    quality_->setValue(0.4);
    const int isotherm = row_named(results_, QStringLiteral("(∂T/∂h)_p"));
    if (cell_text(results_, isotherm, 1) != QStringLiteral("0") || cell_text(results_, 0, 1) == QStringLiteral("—")) {
        std::cout << "two-phase derivative " << cell_text(results_, isotherm, 1).toStdString() << " / "
                  << cell_text(results_, 0, 1).toStdString() << "\n";
        return false;
    }

    tabs_->setCurrentIndex(static_cast<int>(QueryMode::SaturationPressure));
    bool liquid_ok                            = false;
    bool vapor_ok                             = false;
    const double liquid_slope                 = cell_number(results_, 0, 1, liquid_ok);
    const double vapor_slope                  = cell_number(results_, 0, 2, vapor_ok);
    const undine::Derivatives liquid_expected = undine::if97::derivativesAt(saturation_.liquid);
    const undine::Derivatives vapor_expected  = undine::if97::derivativesAt(saturation_.vapor);
    if (results_->columnCount() != 4 || !liquid_ok || !vapor_ok ||
        !close_enough(liquid_slope, liquid_expected.drho_dp_h) ||
        !close_enough(vapor_slope, vapor_expected.drho_dp_h) ||
        std::abs(liquid_slope - vapor_slope) <= 1.0e-4 * std::max(std::abs(liquid_slope), std::abs(vapor_slope)) ||
        cell_text(results_, 0, 3) != QStringLiteral("кг/(м³·Па)")) {
        std::cout << "saturation derivatives " << cell_text(results_, 0, 1).toStdString() << " / "
                  << cell_text(results_, 0, 2).toStdString() << "\n";
        return false;
    }

    derivatives_->setChecked(false);
    if (derivatives_view_ || derivatives_note_->isVisible() || row_named(results_, QStringLiteral("Плотность")) < 0 ||
        results_->horizontalHeaderItem(0)->text() != QStringLiteral("Свойство") ||
        cell_text(results_, 0, 1) != QStringLiteral("Жидкость") || cell_text(results_, 0, 2) != QStringLiteral("Пар")) {
        std::cout << "derivatives back " << cell_text(results_, 0, 1).toStdString() << "\n";
        return false;
    }
    return true;
}
