#pragma once

namespace b3::gui {

// Modern Dark Dashboard + Minimal Glassmorphism palette
// Main bg:   #111318 | Sidebar/Header: #181B22 | Cards: #20242D | Borders: #303642
// Accent:    #F59E0B | Success: #22C55E | Warning: #EAB308 | Error: #EF4444
// Main text: #F8FAFC | Secondary text: #9CA3AF
inline constexpr const char* kDarkThemeQss = R"(
QMainWindow, QWidget {
    background-color: #111318;
    color: #F8FAFC;
    font-family: "Inter", "Segoe UI", "Ubuntu", sans-serif;
    font-size: 13px;
}

/* Sidebar Shell */
QFrame#Sidebar {
    background-color: #181B22;
    border-right: 1px solid #303642;
}
QLabel#BrandTitle {
    font-size: 15px;
    font-weight: 700;
    color: #F8FAFC;
}
QLabel#BrandSubtitle {
    font-size: 11px;
    font-weight: 600;
    color: #F59E0B;
}
QPushButton#NavBtn {
    background-color: transparent;
    color: #9CA3AF;
    border: none;
    border-left: 3px solid transparent;
    border-radius: 6px;
    padding: 10px 14px;
    text-align: left;
    font-weight: 600;
    font-size: 13px;
}
QPushButton#NavBtn:hover {
    background-color: #20242D;
    color: #F8FAFC;
}
QPushButton#NavBtn:checked {
    background-color: #252A35;
    color: #F8FAFC;
    border-left: 3px solid #F59E0B;
    font-weight: 700;
}

/* Top Header */
QFrame#TopBar {
    background-color: #181B22;
    border-bottom: 1px solid #303642;
}
QLabel#PageTitle {
    font-size: 18px;
    font-weight: 700;
    color: #F8FAFC;
}
QLabel#PageDesc {
    font-size: 12px;
    color: #9CA3AF;
}

/* Cards & Typography */
QFrame#Card {
    background-color: #20242D;
    border: 1px solid #303642;
    border-radius: 10px;
}
QFrame#SubCard {
    background-color: #181B22;
    border: 1px solid #303642;
    border-radius: 8px;
}
QLabel#CardTitle {
    font-size: 12px;
    font-weight: 600;
    color: #9CA3AF;
}
QLabel#CardValue {
    font-size: 24px;
    font-weight: 700;
    color: #F8FAFC;
}
QLabel#SectionHeader {
    font-size: 14px;
    font-weight: 700;
    color: #F8FAFC;
}
QLabel#MutedText {
    font-size: 12px;
    color: #9CA3AF;
}

/* Buttons */
QPushButton {
    background-color: #F59E0B;
    color: #111318;
    border: none;
    border-radius: 7px;
    padding: 8px 14px;
    font-weight: 700;
}
QPushButton:hover {
    background-color: #FBBF24;
}
QPushButton:pressed {
    background-color: #D97706;
}
QPushButton:disabled {
    background-color: #272B36;
    color: #6B7280;
}
QPushButton#SecondaryBtn {
    background-color: #20242D;
    color: #F8FAFC;
    border: 1px solid #303642;
}
QPushButton#SecondaryBtn:hover {
    background-color: #2A303C;
    border-color: #475569;
}
QPushButton#SuccessBtn {
    background-color: #22C55E;
    color: #0B130E;
}
QPushButton#SuccessBtn:hover {
    background-color: #4ADE80;
}
QPushButton#PauseBtn {
    background-color: #EF4444;
    color: #FFFFFF;
}
QPushButton#PauseBtn:hover {
    background-color: #F87171;
}
QPushButton#ResumeBtn {
    background-color: #22C55E;
    color: #0B130E;
}
QPushButton#ResumeBtn:hover {
    background-color: #4ADE80;
}

/* Inputs */
QComboBox, QSpinBox, QLineEdit {
    background-color: #111318;
    color: #F8FAFC;
    border: 1px solid #303642;
    border-radius: 6px;
    padding: 6px 10px;
    min-height: 18px;
}
QComboBox:focus, QSpinBox:focus, QLineEdit:focus {
    border-color: #F59E0B;
}
QComboBox::drop-down {
    border: none;
    width: 22px;
}
QCheckBox {
    spacing: 8px;
    color: #F8FAFC;
    font-weight: 600;
}
QCheckBox::indicator {
    width: 16px;
    height: 16px;
    border-radius: 4px;
    border: 1px solid #303642;
    background-color: #111318;
}
QCheckBox::indicator:checked {
    background-color: #F59E0B;
    border-color: #F59E0B;
}

/* Tables */
QTableWidget {
    background-color: #20242D;
    alternate-background-color: #1B1F27;
    gridline-color: #2A303C;
    border: 1px solid #303642;
    border-radius: 8px;
    selection-background-color: #2D261B;
    selection-color: #F8FAFC;
}
QTableWidget::item {
    padding: 6px 8px;
}
QHeaderView::section {
    background-color: #181B22;
    color: #9CA3AF;
    padding: 8px;
    border: none;
    border-bottom: 1px solid #303642;
    font-weight: 700;
    font-size: 12px;
}

/* Progress Bars */
QProgressBar {
    background-color: #111318;
    border: 1px solid #303642;
    border-radius: 6px;
    text-align: center;
    color: #F8FAFC;
    font-weight: 600;
    min-height: 18px;
}
QProgressBar::chunk {
    background-color: #F59E0B;
    border-radius: 5px;
}

/* Scrollbars */
QScrollArea {
    border: none;
    background-color: transparent;
}
QScrollBar:vertical {
    background: #111318;
    width: 8px;
    margin: 0;
}
QScrollBar::handle:vertical {
    background: #303642;
    border-radius: 4px;
    min-height: 24px;
}
QScrollBar::handle:vertical:hover {
    background: #475569;
}
QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical {
    height: 0;
}
)";

} // namespace b3::gui
