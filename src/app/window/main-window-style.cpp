// Created by Vadim on 22.10.2026.

const char* window_style() {
    return R"(
QWidget {
    background: #12181f;
    color: #e7eef6;
    font-family: "Segoe UI";
    font-size: 13px;
}
QMainWindow { background: #12181f; }
QFrame#panel, QWidget#panel {
    background: #1c2633;
    border: 1px solid #2c3a4d;
    border-radius: 8px;
}
QLabel#symbol {
    background: #3a2e22;
    color: #e0a15a;
    font-family: "Segoe UI";
    font-size: 15px;
    font-weight: 700;
    border-radius: 8px;
}
QFrame#fieldBlock {
    background: #1c2633;
    border: none;
}
QFrame#fieldCard {
    background: #121820;
    border: 1px solid #3c5168;
    border-radius: 12px;
}
QFrame#fieldStack, QFrame#hintBand {
    background: #121820;
    border: none;
}
QFrame#fieldCard QFrame#paramWell {
    background: #080a0e;
    border: 1px solid #2c3a4d;
    border-radius: 10px;
}
QFrame#fieldCard QFrame#paramWell[armed="true"] {
    border: 1px solid #3d9eea;
}
QFrame#fieldCard QDoubleSpinBox#paramSpin {
    background: transparent;
    color: #e7eef6;
    border: none;
    border-radius: 0;
    padding: 1px 2px 1px 8px;
    font-family: Consolas;
    font-size: 14px;
    min-height: 26px;
    selection-background-color: #2e4258;
    selection-color: #e7eef6;
}
QFrame#fieldCard QDoubleSpinBox#paramSpin QLineEdit {
    background: transparent;
    color: #e7eef6;
    border: none;
    padding: 0;
    selection-background-color: #2e4258;
    selection-color: #e7eef6;
}
QFrame#fieldCard QDoubleSpinBox#paramSpin:disabled,
QFrame#fieldCard QDoubleSpinBox#paramSpin:disabled QLineEdit {
    color: #8ea0b5;
}
QFrame#fieldCard QComboBox#paramUnit {
    background: #0c1016;
    color: #e7eef6;
    border: none;
    border-radius: 8px;
    padding: 2px 6px 2px 10px;
    font-family: "Segoe UI";
    font-size: 12px;
    min-height: 26px;
}
QFrame#fieldCard QComboBox#paramUnit:disabled {
    color: #8ea0b5;
}
QFrame#fieldCard QComboBox#paramUnit::drop-down {
    border: none;
    width: 22px;
    background: transparent;
}
QFrame#fieldCard QComboBox#paramUnit::down-arrow {
    image: url(:/icons/chevron.png);
    width: 12px;
    height: 8px;
}
QFrame#fieldCard QComboBox#paramUnit QAbstractItemView {
    background: #080a0e;
    color: #e7eef6;
    selection-background-color: #2e4258;
    selection-color: #e7eef6;
    border: 1px solid #2c3a4d;
    outline: none;
}
QFrame#hintSeat {
    background: #1c2633;
    border: none;
    border-radius: 11px;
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
QComboBox::drop-down { border: none; width: 18px; }
QComboBox QAbstractItemView {
    background: #0f141b;
    color: #e7eef6;
    selection-background-color: #2e4258;
    border: 1px solid #2c3a4d;
}
QTabBar::tab {
    background: #1c2633;
    color: #8ea0b5;
    border: 1px solid #2c3a4d;
    border-bottom: none;
    border-top-left-radius: 6px;
    border-top-right-radius: 6px;
    padding: 8px 12px;
    margin-right: 4px;
}
QTabBar::tab:selected { background: #243447; color: #e7eef6; }
QTabBar::tab:hover { color: #e7eef6; }
QTabBar::tab:disabled {
    background: transparent;
    border: none;
    margin: 0;
    padding: 0;
    min-width: 0;
}
QTabBar::tab:last { margin-right: 0; }
QTableWidget {
    background: #1c2633;
    alternate-background-color: #18212c;
    color: #e7eef6;
    gridline-color: #2c3a4d;
    font-family: Consolas;
    border: none;
    selection-background-color: #2e4258;
    selection-color: #e7eef6;
}
QTableWidget::item:selected,
QTableWidget::item:selected:active {
    background: #2e4258;
    color: #e7eef6;
}
QHeaderView::section {
    background: #0f141b;
    color: #8ea0b5;
    border: none;
    border-bottom: 1px solid #2c3a4d;
    padding: 6px;
    font-family: "Segoe UI";
}
QPlainTextEdit, QLineEdit {
    background: #0f141b;
    color: #e7eef6;
    border: 1px solid #2c3a4d;
    border-radius: 4px;
    padding: 6px;
    selection-background-color: #2e4258;
}
QPushButton {
    background: #243447;
    color: #e7eef6;
    border: 1px solid #3c5168;
    border-radius: 4px;
    padding: 6px 14px;
}
QPushButton:hover { background: #2e4258; }
QPushButton:disabled { color: #6d7d90; background: #1a2430; }
QPushButton#viewBtn {
    background: #243447;
    color: #8ea0b5;
    border: 1px solid #3c5168;
    border-radius: 4px;
    padding: 6px 12px;
}
QPushButton#viewBtn:hover { color: #e7eef6; background: #2e4258; }
QPushButton#viewBtn:checked {
    background: #e7eef6;
    color: #12181f;
    border-color: #e7eef6;
}
QPushButton#viewBtn:checked:hover { background: #ffffff; color: #12181f; }
QPushButton#plotBtn {
    background: #2e4258;
    color: #e7eef6;
    border: 1px solid #3d9eea;
    border-radius: 6px;
    padding: 6px 14px;
    font-weight: 600;
}
QPushButton#plotBtn:hover { background: #3a5270; }
QPushButton#plotBtn:pressed { background: #3d9eea; color: #081018; }
QPushButton#plotBtn:disabled {
    color: #6d7d90;
    background: #1a2430;
    border-color: #2c3a4d;
}
QWidget#chatRoot { background: #12181f; border: none; }
QScrollArea#chatScroll { border: none; background: #12181f; }
QFrame#userBubble { background: #243447; border: none; border-radius: 18px; }
QWidget#composer {
    background: #0f141b;
    border: 1px solid #3c5168;
    border-radius: 24px;
}
QPlainTextEdit#composerEdit {
    background: transparent;
    border: none;
    padding: 2px 4px;
    selection-background-color: #2e4258;
}
QTextBrowser#msg {
    background: transparent;
    border: none;
    color: #e7eef6;
    font-size: 15px;
}
QPushButton#sendBtn {
    background: #e7eef6;
    color: #12181f;
    border: none;
    border-radius: 16px;
    padding: 0px;
    min-width: 32px;
    max-width: 32px;
    min-height: 32px;
    max-height: 32px;
}
QPushButton#sendBtn:hover { background: #ffffff; }
QPushButton#sendBtn:disabled { background: #2a3544; color: #6d7d90; }
QPushButton#newChat, QPushButton#modeBtn {
    background: transparent;
    border: 1px solid #3c5168;
    border-radius: 16px;
    padding: 4px 12px;
}
QPushButton#modeBtn:checked {
    background: #e7eef6;
    color: #12181f;
    border-color: #e7eef6;
}
QPushButton#newChat:hover, QPushButton#modeBtn:hover { background: #243447; }
QPushButton#modeBtn:checked:hover { background: #ffffff; color: #12181f; }
)";
}
