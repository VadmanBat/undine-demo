// Created by Vadim on 22.10.2026.

#include "app/table/table-copy.hpp"
#include "app/table/window-format.hpp"
#include "app/window/main-window.hpp"
#include "plot/region-chart.hpp"

#include <algorithm>
#include <cmath>
#include <QBrush>
#include <QEvent>
#include <QFrame>
#include <QHeaderView>
#include <QPainter>
#include <QScrollBar>
#include <QStackedWidget>
#include <QStyle>
#include <QStyledItemDelegate>
#include <QTableWidget>
#include <QTextDocument>
#include <QTimer>
#include <QVBoxLayout>

namespace {
struct ChartRow {
    const char* name;
    const char* state;
    const char* temperature;
    const char* pressure;
    const char* equation;
};

// Names follow the IAPWS-IF97 release: liquid water, steam, the near-critical region,
// the saturation curve, and high-temperature steam. Pнас is the saturation pressure.
// Bounds are the ones region_of() uses: 350 °C, 590 °C, 800 °C, 2000 °C, 22.064 MPa, 50 MPa.
constexpr ChartRow CHART[] = {
    {"1", "Жидкая вода", "от 0 до 350 °C", "от Pнас(T) до 100 МПа", "Гиббса g(p, T)"},
    {"2", "Водяной пар", "от 0 до 800 °C",
     "от тройной точки до Pнас(T); при температуре от 350 до 590 °C — до границы с областью 3; "
     "выше 590 °C до 100 МПа",
     "Гиббса g(p, T)"},
    {"3", "Околокритическая область", "от 350 до 590 °C", "от границы с областью 2 до 100 МПа", "Гельмгольца f(ρ, T)"},
    {"4", "Кривая насыщения", "от 0 до 373,946 °C", "от тройной точки до 22,064 МПа", "Pнас(T)"},
    {"5", "Высокотемпературный пар", "от 800 до 2000 °C", "от тройной точки до 50 МПа", "Гиббса g(p, T)"},
};

// 0 °C is cold blue, 350 °C is red. Hotter than that stays in the red family and lightens.
const QColor COLD(QStringLiteral("#3d9eea"));
const QColor HOT(QStringLiteral("#e24b4b"));
const QColor HOTTER(QStringLiteral("#ffb08a"));
const QColor REGION_COLOR[] = {
    QColor(QStringLiteral("#3d9eea")), QColor(QStringLiteral("#e3943f")), QColor(QStringLiteral("#e24b4b")),
    QColor(QStringLiteral("#5ec2b7")), QColor(QStringLiteral("#ff7a59")),
};
const QString REGION23_TIP = QStringLiteral(
    "Граница областей 2 и 3: от 16,529 МПа при 350 °C до 100 МПа при 590 °C. "
    "Точки на этой границе относятся к области 2.");

constexpr int CHART_ROWS = static_cast<int>(sizeof(CHART) / sizeof(CHART[0]));
const QColor ACTIVE(QStringLiteral("#345848"));

QColor mix_color(const QColor& from, const QColor& to, double part) {
    const double clamped = std::clamp(part, 0.0, 1.0);
    const auto channel   = [clamped](int start, int end) {
        return static_cast<int>(std::lround(start + (end - start) * clamped));
    };
    return QColor(channel(from.red(), to.red()), channel(from.green(), to.green()), channel(from.blue(), to.blue()));
}

QColor heat_color(double celsius) {
    if (celsius <= 0.0) {
        return COLD;
    }
    if (celsius >= 2000.0) {
        return HOTTER;
    }
    if (celsius <= 350.0) {
        return mix_color(COLD, HOT, celsius / 350.0);
    }
    return mix_color(HOT, HOTTER, (celsius - 350.0) / (2000.0 - 350.0));
}

QString temperature_html(const QString& text) {
    QString html;
    for (int index = 0; index < text.size();) {
        if (!text.at(index).isDigit()) {
            int end = index + 1;
            while (end < text.size() && !text.at(end).isDigit()) {
                ++end;
            }
            html += text.mid(index, end - index).toHtmlEscaped();
            index = end;
            continue;
        }
        int end = index;
        while (end < text.size()) {
            if (text.at(end).isDigit()) {
                ++end;
                continue;
            }
            if (text.at(end) == QLatin1Char(',') && end + 1 < text.size() && text.at(end + 1).isDigit()) {
                ++end;
                continue;
            }
            break;
        }
        const QString token = text.mid(index, end - index);
        const double value  = QString(token).replace(QLatin1Char(','), QLatin1Char('.')).toDouble();
        html +=
            QStringLiteral("<span style=\"color:%1\">%2</span>").arg(heat_color(value).name(), token.toHtmlEscaped());
        index = end;
    }
    return html;
}

QString cell_html(const QModelIndex& index, const QString& text) {
    const QString custom = index.data(Qt::UserRole).toString();
    if (!custom.isEmpty()) {
        return custom;
    }
    const QVariant foreground = index.data(Qt::ForegroundRole);
    const QColor color =
        foreground.isValid() ? qvariant_cast<QBrush>(foreground).color() : QColor(QStringLiteral("#e7eef6"));
    const QString body = text.toHtmlEscaped().replace(QStringLiteral("Pнас"), QStringLiteral("P<sub>нас</sub>"));
    return QStringLiteral("<span style=\"color:%1\">%2</span>").arg(color.name(), body);
}

void fill_document(QTextDocument& document, const QString& html, const QFont& font) {
    document.setDefaultFont(font);
    document.setDocumentMargin(6);
    document.setDefaultStyleSheet(QStringLiteral("p { margin: 0; color: #e7eef6; }"));
    document.setHtml(QStringLiteral("<p align=\"center\">%1</p>").arg(html));
}

class RichCellDelegate : public QStyledItemDelegate {
public:
    explicit RichCellDelegate(QObject* parent) : QStyledItemDelegate(parent) {}

    void paint(QPainter* painter, const QStyleOptionViewItem& option, const QModelIndex& index) const override {
        QStyleOptionViewItem opt = option;
        initStyleOption(&opt, index);
        const QString text = opt.text;
        opt.text.clear();
        opt.widget->style()->drawControl(QStyle::CE_ItemViewItem, &opt, painter, opt.widget);

        QTextDocument document;
        fill_document(document, cell_html(index, text), opt.font);
        document.setTextWidth(std::max(1, opt.rect.width()));
        painter->save();
        painter->setClipRect(opt.rect);
        const qreal top = opt.rect.top() + std::max(0.0, (opt.rect.height() - document.size().height()) / 2.0);
        painter->translate(opt.rect.left(), top);
        document.drawContents(painter);
        painter->restore();
    }

    QSize sizeHint(const QStyleOptionViewItem& option, const QModelIndex& index) const override {
        QStyleOptionViewItem opt = option;
        initStyleOption(&opt, index);
        int width = opt.rect.width();
        if (const auto* table = qobject_cast<const QTableWidget*>(opt.widget)) {
            width = std::max(width, table->columnWidth(index.column()));
        }
        QTextDocument document;
        fill_document(document, cell_html(index, opt.text), opt.font);
        document.setTextWidth(100000);
        const int natural = static_cast<int>(document.idealWidth()) + 16;
        const int wrap    = width > 48 ? width : natural;
        document.setTextWidth(std::max(48, wrap));
        const int height = static_cast<int>(document.size().height()) + 8;
        return QSize(std::max(48, natural), std::max(36, height));
    }
};

void put_cell(QTableWidget* table, int row, int column, const QString& text, const QColor& color = QColor()) {
    auto* item = window::text_item(text);
    item->setTextAlignment(Qt::AlignCenter);
    if (color.isValid()) {
        item->setForeground(color);
    }
    table->setItem(row, column, item);
}

void fit_region_table(QTableWidget* table) {
    if (table == nullptr || table->viewport()->width() < 48) {
        return;
    }
    table->resizeRowsToContents();
    int height = table->horizontalHeader()->height() + table->verticalHeader()->length() + table->frameWidth() * 2;
    if (table->horizontalScrollBar()->isVisible()) {
        height += table->horizontalScrollBar()->height();
    }
    if (table->height() != height) {
        table->setFixedHeight(height);
    }
}

class RegionTableFit : public QObject {
    QTableWidget* table_;
    bool pending_ = false;
    bool fitting_ = false;

public:
    explicit RegionTableFit(QTableWidget* table) : QObject(table), table_(table) {}

protected:
    bool eventFilter(QObject* watched, QEvent* event) override {
        if (watched == table_ && event->type() == QEvent::Resize && !fitting_ && !pending_) {
            pending_ = true;
            QTimer::singleShot(0, this, [this] {
                pending_ = false;
                fitting_ = true;
                fit_region_table(table_);
                fitting_ = false;
            });
        }
        return QObject::eventFilter(watched, event);
    }
};
}

QWidget* MainWindow::build_regions() {
    auto* page   = new QWidget(stack_);
    auto* layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 0, 0, 0);

    auto* frame = new QFrame(page);
    frame->setObjectName(QStringLiteral("panel"));
    frame->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    auto* inner = new QVBoxLayout(frame);
    inner->setContentsMargins(8, 8, 8, 8);
    inner->setSpacing(8);

    region_chart_ = new plot::RegionChart(frame);
    inner->addWidget(region_chart_, 1);

    regions_ = new QTableWidget(frame);
    window::arm_table(regions_);
    regions_->setItemDelegate(new RichCellDelegate(regions_));
    regions_->setWordWrap(true);
    regions_->setFocusPolicy(Qt::ClickFocus);
    regions_->setAlternatingRowColors(true);
    regions_->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    regions_->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    regions_->verticalHeader()->setVisible(false);
    regions_->verticalHeader()->setMinimumSectionSize(36);
    regions_->setColumnCount(5);
    regions_->setRowCount(CHART_ROWS);
    regions_->setHorizontalHeaderLabels({QStringLiteral("Область"), QStringLiteral("Состояние"),
                                         QStringLiteral("Температура"), QStringLiteral("Давление"),
                                         QStringLiteral("Уравнение")});
    auto* header = regions_->horizontalHeader();
    header->setDefaultAlignment(Qt::AlignCenter);
    header->setHighlightSections(false);
    header->setMinimumSectionSize(72);
    header->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    header->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    header->setSectionResizeMode(2, QHeaderView::Stretch);
    header->setSectionResizeMode(3, QHeaderView::Stretch);
    header->setSectionResizeMode(4, QHeaderView::Stretch);
    header->setStretchLastSection(false);
    for (int row = 0; row < CHART_ROWS; ++row) {
        const ChartRow& line  = CHART[row];
        const QColor identity = REGION_COLOR[row];
        put_cell(regions_, row, 0, QString::fromUtf8(line.name), identity);
        put_cell(regions_, row, 1, QString::fromUtf8(line.state), identity);
        put_cell(regions_, row, 2, QString::fromUtf8(line.temperature));
        regions_->item(row, 2)->setData(Qt::UserRole, temperature_html(QString::fromUtf8(line.temperature)));
        put_cell(regions_, row, 3, QString::fromUtf8(line.pressure));
        if (QString::fromUtf8(line.pressure).contains(QStringLiteral("областью"))) {
            regions_->item(row, 3)->setToolTip(REGION23_TIP);
        }
        put_cell(regions_, row, 4, QString::fromUtf8(line.equation));
    }
    auto* fit = new RegionTableFit(regions_);
    regions_->installEventFilter(fit);
    inner->addWidget(regions_, 0);
    layout->addWidget(frame, 1);
    return page;
}

void MainWindow::fit_regions() {
    fit_region_table(regions_);
}

void MainWindow::mark_regions() {
    if (regions_ == nullptr) {
        return;
    }
    const int primary   = saturation_view_ ? saturation_.liquid().region() : state_.region();
    const int secondary = saturation_view_ ? saturation_.vapor().region() : 0;
    for (int row = 0; row < regions_->rowCount(); ++row) {
        const int region = row + 1;
        const bool on =
            region == primary || (secondary > 0 && region == secondary) || (saturation_view_ && region == 4);
        for (int column = 0; column < regions_->columnCount(); ++column) {
            QTableWidgetItem* item = regions_->item(row, column);
            if (item == nullptr) {
                continue;
            }
            if (on) {
                item->setBackground(ACTIVE);
            }
            else {
                item->setBackground(QBrush());
            }
        }
    }
}
