// Created by Vadim on 07.10.2026.

#include "app/main-window.hpp"

#include "app/window-format.hpp"

#include <iterator>
#include <QLabel>
#include <QTableWidget>

using namespace window;

void MainWindow::show_status(bool inside, bool nearest_mode, double pressure, double temperature,
                             const undine::State& cache) {
    if (!inside || cache.phase == undine::Phase::OutOfRange) {
        status_->setStyleSheet(QStringLiteral("color: #e06c75;"));
        status_->setText(QStringLiteral("Вне диапазона кэша. Свойства не определены."));
        return;
    }
    status_->setStyleSheet(QStringLiteral("color: #8ea0b5;"));
    if (!nearest_mode) {
        status_->setText(QStringLiteral("Билинейная интерполяция. Сравнение с IF97 в введённой точке."));
        return;
    }
    status_->setText(
        QStringLiteral("Ближайший узел: p = %1 МПа, T = %2 °C. Δp = %3 МПа, ΔT = %4 К. Сравнение с IF97 в узле.")
            .arg(number_text(mega(cache.pressure)))
            .arg(number_text(celsius(cache.temperature)))
            .arg(number_text(mega(pressure - cache.pressure)))
            .arg(number_text(temperature - cache.temperature)));
}

void MainWindow::fill_state(const undine::State& cache, const undine::State& reference) {
    results_->clear();
    results_->setColumnCount(4);
    results_->setHorizontalHeaderLabels(
        {QStringLiteral("Свойство"), QStringLiteral("Кэш"), QStringLiteral("IF97"), QStringLiteral("Δ")});
    const struct {
        QString name;
        double cache;
        double reference;
    } rows[] = {
        {QStringLiteral("Давление, МПа"), mega(cache.pressure), mega(reference.pressure)},
        {QStringLiteral("Температура, °C"), celsius(cache.temperature), celsius(reference.temperature)},
        {QStringLiteral("Плотность, кг/м³"), cache.density, reference.density},
        {QStringLiteral("Удельный объём, м³/кг"), cache.specificVolume(), reference.specificVolume()},
        {QStringLiteral("Энтальпия, кДж/кг"), kilo(cache.enthalpy), kilo(reference.enthalpy)},
        {QStringLiteral("Энтропия, кДж/(кг·К)"), kilo(cache.entropy), kilo(reference.entropy)},
        {QStringLiteral("Внутренняя энергия, кДж/кг"), kilo(cache.internal_energy), kilo(reference.internal_energy)},
        {QStringLiteral("Изобарная теплоёмкость, кДж/(кг·К)"), kilo(cache.cp), kilo(reference.cp)},
        {QStringLiteral("Изохорная теплоёмкость, кДж/(кг·К)"), kilo(cache.cv), kilo(reference.cv)},
        {QStringLiteral("Скорость звука, м/с"), cache.speed_of_sound, reference.speed_of_sound},
        {QStringLiteral("Вязкость, Па·с"), cache.viscosity, reference.viscosity},
        {QStringLiteral("Теплопроводность, Вт/(м·К)"), cache.thermal_conductivity, reference.thermal_conductivity},
        {QStringLiteral("Число Прандтля"), cache.prandtl(), reference.prandtl()},
        {QStringLiteral("Паросодержание"), cache.quality, reference.quality},
        {QStringLiteral("Поверхностное натяжение, Н/м"), cache.surface_tension, reference.surface_tension},
    };
    results_->setRowCount(1 + static_cast<int>(std::size(rows)));
    results_->setItem(0, 0, text_item(QStringLiteral("Фаза")));
    auto* cache_phase = text_item(phase_name(cache.phase));
    cache_phase->setForeground(phase_color(cache.phase));
    results_->setItem(0, 1, cache_phase);
    auto* reference_phase = text_item(phase_name(reference.phase));
    reference_phase->setForeground(phase_color(reference.phase));
    results_->setItem(0, 2, reference_phase);
    results_->setItem(0, 3, text_item(cache.phase == reference.phase ? QStringLiteral("0") : QStringLiteral("≠")));
    int row = 1;
    for (const auto& entry : rows) {
        results_->setItem(row, 0, text_item(entry.name));
        results_->setItem(row, 1, text_item(number_text(entry.cache)));
        results_->setItem(row, 2, text_item(number_text(entry.reference)));
        results_->setItem(row, 3, text_item(delta_text(entry.cache, entry.reference)));
        ++row;
    }
}

void MainWindow::fill_saturation(const undine::Saturation& cache, const undine::Saturation& reference) {
    results_->clear();
    results_->setColumnCount(7);
    results_->setHorizontalHeaderLabels({
        QStringLiteral("Свойство"),
        QStringLiteral("Кэш, жидкость"),
        QStringLiteral("IF97, жидкость"),
        QStringLiteral("Δ ж"),
        QStringLiteral("Кэш, пар"),
        QStringLiteral("IF97, пар"),
        QStringLiteral("Δ п"),
    });
    const undine::State& liquid           = cache.liquid;
    const undine::State& vapor            = cache.vapor;
    const undine::State& liquid_reference = reference.liquid;
    const undine::State& vapor_reference  = reference.vapor;
    const struct {
        QString name;
        double liquid_cache;
        double liquid_reference;
        double vapor_cache;
        double vapor_reference;
    } rows[] = {
        {QStringLiteral("Давление, МПа"), mega(liquid.pressure), mega(liquid_reference.pressure), mega(vapor.pressure),
         mega(vapor_reference.pressure)},
        {QStringLiteral("Температура, °C"), celsius(liquid.temperature), celsius(liquid_reference.temperature),
         celsius(vapor.temperature), celsius(vapor_reference.temperature)},
        {QStringLiteral("Плотность, кг/м³"), liquid.density, liquid_reference.density, vapor.density,
         vapor_reference.density},
        {QStringLiteral("Удельный объём, м³/кг"), liquid.specificVolume(), liquid_reference.specificVolume(),
         vapor.specificVolume(), vapor_reference.specificVolume()},
        {QStringLiteral("Энтальпия, кДж/кг"), kilo(liquid.enthalpy), kilo(liquid_reference.enthalpy),
         kilo(vapor.enthalpy), kilo(vapor_reference.enthalpy)},
        {QStringLiteral("Энтропия, кДж/(кг·К)"), kilo(liquid.entropy), kilo(liquid_reference.entropy),
         kilo(vapor.entropy), kilo(vapor_reference.entropy)},
        {QStringLiteral("Внутренняя энергия, кДж/кг"), kilo(liquid.internal_energy),
         kilo(liquid_reference.internal_energy), kilo(vapor.internal_energy), kilo(vapor_reference.internal_energy)},
        {QStringLiteral("Изобарная теплоёмкость, кДж/(кг·К)"), kilo(liquid.cp), kilo(liquid_reference.cp),
         kilo(vapor.cp), kilo(vapor_reference.cp)},
        {QStringLiteral("Скорость звука, м/с"), liquid.speed_of_sound, liquid_reference.speed_of_sound,
         vapor.speed_of_sound, vapor_reference.speed_of_sound},
        {QStringLiteral("Вязкость, Па·с"), liquid.viscosity, liquid_reference.viscosity, vapor.viscosity,
         vapor_reference.viscosity},
        {QStringLiteral("Теплопроводность, Вт/(м·К)"), liquid.thermal_conductivity,
         liquid_reference.thermal_conductivity, vapor.thermal_conductivity, vapor_reference.thermal_conductivity},
        {QStringLiteral("Поверхностное натяжение, Н/м"), liquid.surface_tension, liquid_reference.surface_tension,
         vapor.surface_tension, vapor_reference.surface_tension},
    };
    results_->setRowCount(1 + static_cast<int>(std::size(rows)));
    results_->setItem(0, 0, text_item(QStringLiteral("Фаза")));
    auto* liquid_phase = text_item(phase_name(liquid.phase));
    liquid_phase->setForeground(phase_color(liquid.phase));
    results_->setItem(0, 1, liquid_phase);
    results_->setItem(0, 2, text_item(phase_name(liquid_reference.phase)));
    results_->setItem(0, 3,
                      text_item(liquid.phase == liquid_reference.phase ? QStringLiteral("0") : QStringLiteral("≠")));
    auto* vapor_phase = text_item(phase_name(vapor.phase));
    vapor_phase->setForeground(phase_color(vapor.phase));
    results_->setItem(0, 4, vapor_phase);
    results_->setItem(0, 5, text_item(phase_name(vapor_reference.phase)));
    results_->setItem(0, 6,
                      text_item(vapor.phase == vapor_reference.phase ? QStringLiteral("0") : QStringLiteral("≠")));
    int row = 1;
    for (const auto& entry : rows) {
        results_->setItem(row, 0, text_item(entry.name));
        results_->setItem(row, 1, text_item(number_text(entry.liquid_cache)));
        results_->setItem(row, 2, text_item(number_text(entry.liquid_reference)));
        results_->setItem(row, 3, text_item(delta_text(entry.liquid_cache, entry.liquid_reference)));
        results_->setItem(row, 4, text_item(number_text(entry.vapor_cache)));
        results_->setItem(row, 5, text_item(number_text(entry.vapor_reference)));
        results_->setItem(row, 6, text_item(delta_text(entry.vapor_cache, entry.vapor_reference)));
        ++row;
    }
}
