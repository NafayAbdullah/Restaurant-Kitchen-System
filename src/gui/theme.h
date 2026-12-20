#pragma once

namespace b3::gui {

// Modern Dark Dashboard palette:
// Main bg:   #0F1218 | Sidebar/Header: #161A23 | Cards: #1E2430 | SubCard: #161B24
// Borders:   #2D3545 | Accent: #F59E0B | Success: #22C55E | Warning: #EAB308 | Error: #EF4444
// Main text: #F8FAFC | Secondary text: #9CA3AF
inline constexpr const char* kDarkThemeQss = R"(
QMainWindow, QWidget {
    background-color: #0F1218;
    color: #F8FAFC;
    font-family: "Inter", "Segoe UI", "Ubuntu", sans-serif;
    font-size: 14px;
}

/* Transparent text, check, and stack wrappers so card surfaces never show black strips */
QLabel, QCheckBox, QRadioButton, QStackedWidget {
    background-color: transparent;
}

/* Sidebar Shell */
QFrame#Sidebar {
    background-color: #161A23;
    border-right: 1px solid #2D3545;
}
QLabel#BrandTitle {
    font-size: 18px;
    font-weight: 700;
    color: #F8FAFC;
}
QLabel#BrandSubtitle {
    font-size: 13px;
    font-weight: 600;
    color: #F59E0B;
}
QPushButton#NavBtn {
    background-color: transparent;
    color: #9CA3AF;
    border: none;
    border-left: 4px solid transparent;
    border-radius: 8px;
    padding: 12px 14px;
    text-align: left;
    font-weight: 600;
    font-size: 15px;
    min-height: 24px;
}
QPushButton#NavBtn:hover {
    background-color: #1E2430;
    color: #F8FAFC;
}
QPushButton#NavBtn:checked {
    background-color: #252C3A;
    color: #F8FAFC;
    border-left: 4px solid #F59E0B;
    font-weight: 700;
}

/* Top Header */
QFrame#TopBar {
    background-color: #161A23;
    border-bottom: 1px solid #2D3545;
}
QLabel#PageTitle {
    font-size: 25px;
    font-weight: 700;
    color: #F8FAFC;
}
QLabel#PageDesc {
    font-size: 14px;
    color: #9CA3AF;
}

/* Cards & Typography */
QFrame#Card {
    background-color: #1E2430;
    border: 1px solid #2D3545;
    border-radius: 12px;
}
QFrame#SubCard {
    background-color: #161B24;
    border: 1px solid #2D3545;
    border-radius: 10px;
}
QLabel#CardTitle {
    font-size: 14px;
    font-weight: 600;
    color: #9CA3AF;
}
QLabel#CardValue {
    font-size: 30px;
    font-weight: 700;
    color: #F8FAFC;
}
QLabel#SectionHeader {
    font-size: 18px;
    font-weight: 700;
    color: #F8FAFC;
}
QLabel#MutedText {
    font-size: 14px;
    color: #9CA3AF;
}
QLabel#EmptyState {
    font-size: 14px;
    color: #9CA3AF;
    padding: 24px;
}

/* Buttons */
QPushButton {
    background-color: #F59E0B;
    color: #0F1218;
    border: none;
    border-radius: 8px;
    padding: 9px 16px;
    font-size: 14px;
    font-weight: 700;
    min-height: 22px;
}
QPushButton:hover {
    background-color: #FBBF24;
}
QPushButton:pressed {
    background-color: #D97706;
}
QPushButton:disabled {
    background-color: #252B36;
    color: #6B7280;
}
QPushButton#SecondaryBtn {
    background-color: #242B38;
    color: #F8FAFC;
    border: 1px solid #353F52;
}
QPushButton#SecondaryBtn:hover {
    background-color: #2E3748;
    border-color: #4B5563;
}
QPushButton#SuccessBtn {
    background-color: #22C55E;
    color: #07140C;
}
QPushButton#SuccessBtn:hover {
    background-color: #4ADE80;
}
QPushButton#PauseBtn {
    background-color: #EF4444;
    color: #FFFFFF;
    padding: 10px 18px;
}
QPushButton#PauseBtn:hover {
    background-color: #F87171;
}
QPushButton#ResumeBtn {
    background-color: #22C55E;
    color: #07140C;
    padding: 10px 18px;
}
QPushButton#ResumeBtn:hover {
    background-color: #4ADE80;
}

/* Inputs */
QComboBox, QSpinBox, QLineEdit {
    background-color: #0F1218;
    color: #F8FAFC;
    border: 1px solid #353F52;
    border-radius: 7px;
    padding: 7px 11px;
    font-size: 14px;
    min-height: 22px;
}
QComboBox:focus, QSpinBox:focus, QLineEdit:focus {
    border-color: #F59E0B;
}
QComboBox::drop-down {
    border: none;
    width: 24px;
}
QComboBox QAbstractItemView {
    background-color: #1E2430;
    color: #F8FAFC;
    selection-background-color: #2D3545;
    border: 1px solid #353F52;
}
QCheckBox {
    spacing: 8px;
    color: #F8FAFC;
    font-size: 14px;
    font-weight: 600;
}
QCheckBox::indicator {
    width: 18px;
    height: 18px;
    border-radius: 4px;
    border: 1px solid #353F52;
    background-color: #0F1218;
}
QCheckBox::indicator:checked {
    background-color: #F59E0B;
    border-color: #F59E0B;
}

/* Tables */
QTableWidget {
    background-color: #1E2430;
    alternate-background-color: #1A1F2A;
    gridline-color: #2A3241;
    border: 1px solid #2D3545;
    border-radius: 8px;
    selection-background-color: #2F281C;
    selection-color: #F8FAFC;
    font-size: 14px;
}
QTableWidget::item {
    padding: 8px 10px;
}
QHeaderView {
    background-color: #161A23;
    border: none;
}
QHeaderView::section {
    background-color: #161A23;
    color: #CBD5E1;
    padding: 10px 10px;
    border: none;
    border-bottom: 1px solid #2D3545;
    font-weight: 700;
    font-size: 14px;
}

/* Progress Bars */
QProgressBar {
    background-color: #0F1218;
    border: 1px solid #353F52;
    border-radius: 6px;
    text-align: center;
    color: #F8FAFC;
    font-size: 13px;
    font-weight: 700;
    min-height: 22px;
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
    background: #0F1218;
    width: 9px;
    margin: 0;
}
QScrollBar::handle:vertical {
    background: #353F52;
    border-radius: 4px;
    min-height: 28px;
}
QScrollBar::handle:vertical:hover {
    background: #4B5563;
}
QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical {
    height: 0;
}
)";

} // namespace b3::gui
