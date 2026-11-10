// Created by Vadim on 22.10.2026.
#pragma once

#include <algorithm>
#include <QAbstractItemView>
#include <QAction>
#include <QClipboard>
#include <QComboBox>
#include <QGuiApplication>
#include <QKeySequence>
#include <QTableWidget>

namespace window {
[[nodiscard]] inline QString cell_plain(const QTableWidget* table, int row, int column) {
    const QTableWidgetItem* item = table->item(row, column);
    if (item != nullptr && !item->text().isEmpty()) {
        return item->text();
    }
    const auto* box = qobject_cast<const QComboBox*>(table->cellWidget(row, column));
    return box == nullptr ? QString() : box->currentText();
}

inline void copy_selection(const QTableWidget* table) {
    const QModelIndexList picked = table->selectionModel()->selectedIndexes();
    if (picked.isEmpty()) {
        return;
    }
    int row0    = picked.first().row();
    int row1    = row0;
    int column0 = picked.first().column();
    int column1 = column0;
    for (const QModelIndex& index : picked) {
        row0    = std::min(row0, index.row());
        row1    = std::max(row1, index.row());
        column0 = std::min(column0, index.column());
        column1 = std::max(column1, index.column());
    }
    QStringList lines;
    lines.reserve(row1 - row0 + 1);
    for (int row = row0; row <= row1; ++row) {
        QStringList cells;
        cells.reserve(column1 - column0 + 1);
        for (int column = column0; column <= column1; ++column) {
            if (!table->selectionModel()->isSelected(table->model()->index(row, column))) {
                cells.append(QString());
                continue;
            }
            cells.append(cell_plain(table, row, column));
        }
        lines.append(cells.join(QLatin1Char('\t')));
    }
    QGuiApplication::clipboard()->setText(lines.join(QLatin1Char('\n')));
}

inline void arm_table(QTableWidget* table) {
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->setSelectionMode(QAbstractItemView::ExtendedSelection);
    table->setSelectionBehavior(QAbstractItemView::SelectItems);
    table->setWordWrap(false);
    auto* copy = new QAction(QStringLiteral("Копировать"), table);
    copy->setShortcut(QKeySequence::Copy);
    copy->setShortcutContext(Qt::WidgetShortcut);
    table->addAction(copy);
    QObject::connect(copy, &QAction::triggered, table, [table] { copy_selection(table); });
    table->setContextMenuPolicy(Qt::ActionsContextMenu);
}
}
