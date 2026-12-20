#pragma once

#include <QAbstractItemView>
#include <QFrame>
#include <QHeaderView>
#include <QLabel>
#include <QStackedWidget>
#include <QTableWidget>
#include <QVBoxLayout>

namespace b3::gui {

// Creates a spacious metric card with clean transparent labels on #1E2430 card surface.
inline QFrame* createMetricCard(const QString& title, const QString& initial_value,
                                const QString& value_color_hex, QLabel** out_value,
                                int value_px = 30) {
    auto* card = new QFrame;
    card->setObjectName("Card");
    card->setMinimumHeight(104);
    auto* lay = new QVBoxLayout(card);
    lay->setContentsMargins(18, 16, 18, 16);
    lay->setSpacing(8);

    auto* lbl_title = new QLabel(title);
    lbl_title->setObjectName("CardTitle");
    lbl_title->setWordWrap(true);

    auto* lbl_val = new QLabel(initial_value);
    lbl_val->setStyleSheet(
        QString("font-size:%1px; font-weight:700; color:%2; background-color:transparent;")
            .arg(value_px)
            .arg(value_color_hex));

    lay->addWidget(lbl_title);
    lay->addWidget(lbl_val);
    *out_value = lbl_val;
    return card;
}

// Applies consistent readable row heights, headers, and edit/selection rules to tables.
inline void configureReadableTable(QTableWidget* tbl) {
    tbl->setEditTriggers(QAbstractItemView::NoEditTriggers);
    tbl->setAlternatingRowColors(true);
    tbl->verticalHeader()->setVisible(false);
    tbl->verticalHeader()->setDefaultSectionSize(38);
    tbl->setWordWrap(false);
}

// Wraps a QTableWidget with a meaningful empty-state message shown when rowCount() == 0.
inline QStackedWidget* wrapTableWithEmptyState(QTableWidget* tbl, const QString& empty_msg) {
    auto* stack = new QStackedWidget;
    auto* empty_lbl = new QLabel(empty_msg);
    empty_lbl->setObjectName("EmptyState");
    empty_lbl->setAlignment(Qt::AlignCenter);
    empty_lbl->setWordWrap(true);
    empty_lbl->setStyleSheet(
        "background-color:#161B24; color:#9CA3AF; border:1px dashed #2D3545; "
        "border-radius:8px; padding:24px; font-size:14px;");

    stack->addWidget(empty_lbl); // index 0: empty
    stack->addWidget(tbl);       // index 1: table
    stack->setCurrentIndex(tbl->rowCount() > 0 ? 1 : 0);
    return stack;
}

inline void syncTableEmptyState(QStackedWidget* stack, QTableWidget* tbl) {
    if (!stack || !tbl) return;
    stack->setCurrentIndex(tbl->rowCount() > 0 ? 1 : 0);
}

} // namespace b3::gui
