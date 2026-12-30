#pragma once
// 打击控制台统一深色样式：独立 exe 与综合工作台共用，避免两套样式漂移。
#include <QString>

namespace radar::ui {

inline QString strikeStyleSheet() {
    return QStringLiteral(R"(
* {
    font-family: "Microsoft YaHei UI", "Segoe UI", sans-serif;
    font-size: 13px;
    color: #E2E8F0;
}

QMainWindow, QDialog {
    background-color: #11151B;
}

QToolTip {
    background-color: #1B232E;
    color: #E2E8F0;
    border: 1px solid #3B82F6;
    border-radius: 3px;
    padding: 4px 8px;
    font-size: 12px;
}

QMenu {
    background-color: #1B232E;
    color: #E2E8F0;
    border: 1px solid #334154;
    padding: 4px 0;
}

QMenu::item {
    padding: 5px 18px;
}

QMenu::item:selected {
    background-color: #243447;
    color: #F8FAFC;
}

QMenu::item:disabled {
    color: #556478;
}

QMenu::separator {
    height: 1px;
    background-color: #26303D;
    margin: 4px 8px;
}

QWidget#TopStatusBar {
    background-color: #161C24;
    border-bottom: 1px solid #26303D;
}

QFrame#PaneFrame {
    background-color: #161C24;
    border: 1px solid #26303D;
    border-radius: 4px;
}

QWidget#PaneHeader {
    background-color: #1B232E;
    border-bottom: 1px solid #26303D;
    border-top-left-radius: 4px;
    border-top-right-radius: 4px;
}

QLabel#PaneTitle {
    font-size: 13px;
    font-weight: 600;
    color: #F1F5F9;
}

QLabel#MutedLabel {
    color: #8A9BB0;
    font-size: 12px;
}

QLabel#StatusKey {
    color: #7E90A6;
    font-size: 12px;
}

QLabel#StatusVal {
    color: #E2E8F0;
    font-weight: 600;
    font-size: 12px;
}

QFrame#VDivider {
    background-color: #2A3544;
    max-width: 1px;
    min-width: 1px;
}

QFrame#HDivider {
    background-color: #26303D;
    max-height: 1px;
    min-height: 1px;
}

QSplitter::handle {
    background-color: #11151B;
}

QSplitter::handle:horizontal {
    width: 6px;
}

QSplitter::handle:vertical {
    height: 6px;
}

QTableWidget, QTableView {
    background-color: #141A22;
    alternate-background-color: #18202A;
    border: none;
    selection-background-color: #203247;
    selection-color: #F8FAFC;
    outline: 0;
}

QTableWidget::item, QTableView::item {
    padding: 2px 3px;
    border-bottom: 1px solid #1E2733;
}

QCheckBox::indicator {
    width: 14px;
    height: 14px;
    border-radius: 3px;
    border: 1px solid #4A5D75;
    background-color: #161C24;
}

QCheckBox::indicator:hover {
    border-color: #60A5FA;
}

QCheckBox::indicator:checked {
    background-color: #2563EB;
    border-color: #3B82F6;
}

QCheckBox::indicator:disabled {
    background-color: #141920;
    border-color: #2A3442;
}

QHeaderView::section {
    background-color: #1B232E;
    color: #93A5BA;
    font-size: 12px;
    font-weight: 600;
    padding: 4px 3px;
    border: none;
    border-bottom: 1px solid #2A3544;
}

QTabWidget::pane {
    background-color: #11151B;
    border: 1px solid #26303D;
    border-radius: 4px;
    top: -1px;
}

QTabBar::tab {
    background-color: #161C24;
    color: #93A5BA;
    border: 1px solid #26303D;
    border-bottom: none;
    border-top-left-radius: 4px;
    border-top-right-radius: 4px;
    padding: 6px 16px;
    margin-right: 4px;
    font-size: 13px;
    font-weight: 500;
}

QTabBar::tab:hover {
    background-color: #1E2734;
    color: #E2E8F0;
}

QTabBar::tab:selected {
    background-color: #203247;
    color: #F8FAFC;
    border-color: #3B82F6;
    font-weight: 600;
}

QPushButton {
    background-color: #222C3A;
    color: #E2E8F0;
    border: 1px solid #334154;
    border-radius: 3px;
    padding: 5px 12px;
    font-size: 12px;
}

QPushButton:hover {
    background-color: #2B3748;
    border-color: #465870;
}

QPushButton:pressed {
    background-color: #1C2430;
}

QPushButton:disabled {
    background-color: #1A2029;
    color: #556478;
    border-color: #252E3B;
}

QPushButton#PrimaryButton, QPushButton[primary="true"] {
    background-color: #2563EB;
    border-color: #3B82F6;
    color: #FFFFFF;
    font-weight: 600;
}

QPushButton#PrimaryButton:hover, QPushButton[primary="true"]:hover {
    background-color: #3170F2;
}

QPushButton#DangerButton {
    background-color: #B93838;
    border-color: #D14B4B;
    color: #FFFFFF;
    font-weight: 600;
    padding: 8px 16px;
    font-size: 13px;
}

QPushButton#DangerButton:hover {
    background-color: #CC4141;
}

QPushButton#DangerButton:disabled {
    background-color: #262024;
    border-color: #3A2C30;
    color: #6B5B60;
}

QPushButton#SecondaryButton {
    padding: 8px 16px;
    font-size: 13px;
    font-weight: 600;
}

QPushButton#SegmentedBtn {
    background-color: #161C24;
    border: 1px solid #2C3747;
    padding: 3px 10px;
    color: #93A5BA;
}

QPushButton#SegmentedBtn:checked {
    background-color: #243447;
    border-color: #3B82F6;
    color: #F1F5F9;
    font-weight: 600;
}

QPushButton#SimToggleBtn {
    background-color: transparent;
    border: 1px solid #334154;
    color: #93A5BA;
    padding: 3px 9px;
}

QPushButton#SimToggleBtn:checked {
    background-color: #3B1F24;
    border-color: #C94A4A;
    color: #F5A3A3;
}

QPushButton#MiniRemoveBtn {
    background-color: transparent;
    border: 1px solid #354254;
    color: #93A5BA;
    padding: 1px 7px;
    font-size: 11px;
}

QPushButton#MiniRemoveBtn:hover {
    border-color: #C94A4A;
    color: #F28B82;
}

QFrame#UnitCard {
    background-color: #1A222C;
    border: 1px solid #2A3544;
    border-radius: 4px;
}

QFrame#MetricBox {
    background-color: #1A222C;
    border: 1px solid #263140;
    border-radius: 3px;
}

QLabel#MetricValue {
    font-family: "Consolas", "Cascadia Mono", monospace;
    font-size: 14px;
    font-weight: 600;
    color: #F1F5F9;
}

QLabel#MonoLabel {
    font-family: "Consolas", "Cascadia Mono", monospace;
    font-size: 12px;
}

QLabel#DetailTitle {
    font-size: 14px;
    font-weight: 600;
    color: #F8FAFC;
}

QProgressBar {
    background-color: #11161D;
    border: 1px solid #263140;
    border-radius: 2px;
    text-align: center;
    height: 6px;
}

QProgressBar::chunk {
    background-color: #3B82F6;
    border-radius: 1px;
}

QProgressBar#CapBarNormal::chunk { background-color: #2DA46F; }
QProgressBar#CapBarWarn::chunk   { background-color: #D99B26; }
QProgressBar#CapBarFull::chunk   { background-color: #D14B4B; }

QComboBox, QLineEdit {
    background-color: #1A222C;
    border: 1px solid #334154;
    border-radius: 3px;
    padding: 4px 10px;
    min-height: 22px;
}

QComboBox QAbstractItemView {
    background-color: #1B232E;
    border: 1px solid #334154;
    selection-background-color: #243447;
    outline: 0;
    padding: 2px;
}

QComboBox QAbstractItemView::item {
    min-height: 24px;
    padding: 2px 8px;
}

QPlainTextEdit#AuditView {
    background-color: #10141A;
    border: none;
    font-family: "Consolas", "Cascadia Mono", monospace;
    font-size: 12px;
    color: #CBD5E1;
    padding: 6px 10px;
}

QFrame#ConfirmBanner {
    background-color: #1E1A1E;
    border: 1px solid #3D2A2E;
    border-left: 3px solid #D14B4B;
    border-radius: 3px;
}

QLabel#ConfirmTitle {
    font-size: 14px;
    font-weight: 600;
    color: #F8FAFC;
}

QScrollArea {
    background-color: transparent;
    border: none;
}

QScrollArea > QWidget > QWidget {
    background-color: transparent;
}

QScrollBar:vertical {
    background: #141A22;
    width: 8px;
    margin: 0;
}

QScrollBar::handle:vertical {
    background: #2E3A4A;
    border-radius: 4px;
    min-height: 24px;
}

QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical {
    height: 0;
}

QScrollBar:horizontal {
    background: #141A22;
    height: 8px;
    margin: 0;
}

QScrollBar::handle:horizontal {
    background: #2E3A4A;
    border-radius: 4px;
    min-width: 24px;
}

QScrollBar::add-line:horizontal, QScrollBar::sub-line:horizontal {
    width: 0;
}
)");
}

}  // namespace radar::ui
