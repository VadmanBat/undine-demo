// Created by Vadim on 07.10.2026.

#include "app/main-window.hpp"

#include "vessel/vessel-view.hpp"

#include <iostream>
#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QImage>
#include <QTableWidget>

bool MainWindow::selfCheck() {
    mode_->setCurrentIndex(0);
    nearest_->setChecked(false);
    pressure_->setValue(0.1);
    temperature_->setValue(25.0);
    recompute();
    const QTableWidgetItem* phase   = results_->item(0, 1);
    const QTableWidgetItem* density = results_->item(3, 1);
    if (phase == nullptr || density == nullptr || phase->text() != QStringLiteral("Жидкость")) {
        return false;
    }
    bool parsed                = false;
    const double density_value = density->text().toDouble(&parsed);
    if (!parsed || density_value < 900.0 || density_value > 1100.0) {
        return false;
    }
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
    mode_->setCurrentIndex(1);
    recompute();
    const QTableWidgetItem* liquid = results_->item(0, 1);
    const QTableWidgetItem* vapor  = results_->item(0, 4);
    if (liquid == nullptr || vapor == nullptr || liquid->text() != QStringLiteral("Жидкость") ||
        vapor->text() != QStringLiteral("Пар")) {
        return false;
    }
    mode_->setCurrentIndex(3);
    pressure_->setValue(1.0);
    quality_->setValue(0.4);
    recompute();
    const QTableWidgetItem* mixture = results_->item(0, 1);
    return mixture != nullptr && mixture->text() == QStringLiteral("Двухфазное");
}
