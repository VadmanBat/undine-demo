// Created by Vadim on 07.10.2026.

#include "ai/formulas.hpp"
#include "ai/water-tools.hpp"
#include "app/main-window.hpp"
#include "app/table-copy.hpp"
#include "undine/if97.hpp"
#include "vessel/vessel-view.hpp"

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

bool formula_near(const char* key, const QJsonObject& args, double expected, double relative) {
    const QString body       = explain::run_formula(args);
    const QJsonObject object = QJsonDocument::fromJson(body.toUtf8()).object();
    if (object.contains(QStringLiteral("error"))) {
        std::cout << "formula " << object.value(QStringLiteral("error")).toString().toStdString() << "\n";
        return false;
    }
    bool parsed        = false;
    const double value = object.value(QLatin1String(key)).toString().toDouble(&parsed);
    if (!parsed || std::abs(value - expected) > relative * std::abs(expected)) {
        std::cout << key << " " << object.value(QLatin1String(key)).toString().toStdString() << "\n";
        return false;
    }
    return true;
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

    const undine::State inlet  = undine::if97::twoPhase(1.0e6, 0.85);
    const undine::State outlet = undine::if97::atPressureEntropy(0.1e6, inlet.entropy);
    const double work          = inlet.enthalpy - outlet.enthalpy;
    if (!(inlet.enthalpy > 2.0e6 && inlet.enthalpy < 3.0e6) || !(outlet.quality > 0.5 && outlet.quality < 1.0) ||
        !(work > 2.0e5)) {
        std::cout << "turbine h1 " << inlet.enthalpy << " x2 " << outlet.quality << " h2 " << outlet.enthalpy << "\n";
        return false;
    }

    QJsonObject lmtd;
    lmtd.insert(QStringLiteral("id"), QStringLiteral("lmtd"));
    lmtd.insert(QStringLiteral("dT1_K"), 20.0);
    lmtd.insert(QStringLiteral("dT2_K"), 10.0);
    if (!formula_near("LMTD_K", lmtd, (20.0 - 10.0) / std::log(2.0), 0.001)) {
        return false;
    }

    QJsonObject pump;
    pump.insert(QStringLiteral("id"), QStringLiteral("pump"));
    pump.insert(QStringLiteral("Q_m3_s"), 0.5);
    pump.insert(QStringLiteral("dp_Pa"), 2.0e6);
    pump.insert(QStringLiteral("eta"), 0.8);
    if (!formula_near("N_W", pump, 1.25e6, 0.001)) {
        return false;
    }

    QJsonObject pool;
    pool.insert(QStringLiteral("id"), QStringLiteral("kutateladze"));
    pool.insert(QStringLiteral("p_MPa"), 0.1);
    const QJsonObject pool_body = QJsonDocument::fromJson(explain::run_formula(pool).toUtf8()).object();
    bool pool_ok                = false;
    const double pool_flux      = pool_body.value(QStringLiteral("q_W_m2")).toString().toDouble(&pool_ok);
    if (!pool_ok || pool_flux < 1.0e6 || pool_flux > 1.4e6) {
        std::cout << "kutateladze " << pool_body.value(QStringLiteral("q_W_m2")).toString().toStdString() << " "
                  << pool_body.value(QStringLiteral("error")).toString().toStdString() << "\n";
        return false;
    }

    QJsonObject crisis;
    crisis.insert(QStringLiteral("id"), QStringLiteral("biasi"));
    crisis.insert(QStringLiteral("p_MPa"), 7.0);
    crisis.insert(QStringLiteral("d_m"), 0.01);
    crisis.insert(QStringLiteral("G"), 2000.0);
    crisis.insert(QStringLiteral("x"), 0.2);
    if (!formula_near("q_W_m2", crisis, 3.154e6, 0.03)) {
        return false;
    }

    QJsonObject dit;
    dit.insert(QStringLiteral("id"), QStringLiteral("dittus_boelter"));
    dit.insert(QStringLiteral("p_MPa"), 15.0);
    dit.insert(QStringLiteral("T_C"), 300.0);
    dit.insert(QStringLiteral("d_m"), 0.01);
    dit.insert(QStringLiteral("G"), 3000.0);
    const QJsonObject dit_body = QJsonDocument::fromJson(explain::run_formula(dit).toUtf8()).object();
    bool re_ok                 = false;
    bool pr_ok                 = false;
    bool nu_ok                 = false;
    bool alpha_ok              = false;
    const double re            = dit_body.value(QStringLiteral("Re")).toString().toDouble(&re_ok);
    const double pr            = dit_body.value(QStringLiteral("Pr")).toString().toDouble(&pr_ok);
    const double nu            = dit_body.value(QStringLiteral("Nu")).toString().toDouble(&nu_ok);
    const double alpha         = dit_body.value(QStringLiteral("alpha_W_m2K")).toString().toDouble(&alpha_ok);
    const double expected_nu   = 0.023 * std::pow(re, 0.8) * std::pow(pr, 0.4);
    if (!re_ok || !pr_ok || !nu_ok || !alpha_ok || !(alpha > 5000.0) || !(alpha < 80000.0) ||
        std::abs(nu - expected_nu) > 0.01 * expected_nu) {
        std::cout << "dittus " << explain::run_formula(dit).toStdString() << "\n";
        return false;
    }

    QJsonObject cycle;
    cycle.insert(QStringLiteral("id"), QStringLiteral("rankine"));
    cycle.insert(QStringLiteral("p1_MPa"), 1.0);
    cycle.insert(QStringLiteral("p2_MPa"), 0.1);
    cycle.insert(QStringLiteral("x"), 0.85);
    if (!formula_near("h1_kJ_kg", cycle, 2474.95, 0.002) || !formula_near("l_kJ_kg", cycle, 337.08, 0.01)) {
        return false;
    }

    QJsonObject decay;
    decay.insert(QStringLiteral("id"), QStringLiteral("decay_heat"));
    decay.insert(QStringLiteral("t_s"), 86400.0);
    decay.insert(QStringLiteral("T_op_s"), 3.156e7);
    const QJsonObject decay_body = QJsonDocument::fromJson(explain::run_formula(decay).toUtf8()).object();
    bool decay_ok                = false;
    const double fraction        = decay_body.value(QStringLiteral("P_over_P0")).toString().toDouble(&decay_ok);
    if (!decay_ok || fraction < 0.004 || fraction > 0.006) {
        std::cout << "decay " << decay_body.value(QStringLiteral("P_over_P0")).toString().toStdString() << "\n";
        return false;
    }

    QJsonObject fuel;
    fuel.insert(QStringLiteral("id"), QStringLiteral("fuel_pellet"));
    fuel.insert(QStringLiteral("q_l_W_m"), 40000.0);
    fuel.insert(QStringLiteral("lambda_W_mK"), 3.0);
    if (!formula_near("dT_K", fuel, 40000.0 / (4.0 * 3.141592653589793 * 3.0), 0.001)) {
        return false;
    }

    QJsonObject cylinder;
    cylinder.insert(QStringLiteral("m_kg"), 0.8);
    cylinder.insert(QStringLiteral("p_MPa"), 0.5);
    cylinder.insert(QStringLiteral("x"), 0.7);
    cylinder.insert(QStringLiteral("T2_C"), 300.0);
    const QJsonObject cylinder_body =
        QJsonDocument::fromJson(explain::run_tool(QStringLiteral("isobaric_heat"), cylinder).toUtf8()).object();
    const auto cylinder_num = [&](const char* key, double& value) {
        bool ok = false;
        value   = cylinder_body.value(QLatin1String(key)).toString().toDouble(&ok);
        return ok;
    };
    double v1             = 0;
    double h2             = 0;
    double heat           = 0;
    double energy         = 0;
    double expansion_work = 0;
    if (cylinder_body.contains(QStringLiteral("error")) || !cylinder_num("v1_m3_kg", v1) ||
        !cylinder_num("h2_kJ_kg", h2) || !cylinder_num("Q_kJ", heat) || !cylinder_num("dU_kJ", energy) ||
        !cylinder_num("L_kJ", expansion_work) || std::abs(v1 - 0.262691) > 0.001 || std::abs(h2 - 3064.6) > 0.1 ||
        std::abs(heat - 759.092) > 0.05 || std::abs(energy - 655.127) > 0.05 ||
        std::abs(expansion_work - 103.965) > 0.05 || std::abs(heat - energy - expansion_work) > 0.02) {
        std::cout << "cylinder " << QJsonDocument(cylinder_body).toJson(QJsonDocument::Compact).toStdString() << "\n";
        return false;
    }
    return true;
}
