#include "gui/dashboard.h"

#include <QColor>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QVBoxLayout>

namespace b3::gui {

namespace {

QFrame* buildKpiCard(const QString& icon_and_title, const QString& initial,
                     const QString& accent_hex, QLabel** out_val) {
    auto* card = new QFrame;
    card->setObjectName("Card");
    auto* lay = new QVBoxLayout(card);
    lay->setContentsMargins(16, 14, 16, 14);
    lay->setSpacing(6);

    auto* lbl_title = new QLabel(icon_and_title);
    lbl_title->setObjectName("CardTitle");
    auto* lbl_val = new QLabel(initial);
    lbl_val->setObjectName("CardValue");
    lbl_val->setStyleSheet(QString("font-size:24px; font-weight:700; color:%1;").arg(accent_hex));

    lay->addWidget(lbl_title);
    lay->addWidget(lbl_val);
    *out_val = lbl_val;
    return card;
}

QFrame* buildSummaryCard(const QString& title, QLabel** out_body) {
    auto* card = new QFrame;
    card->setObjectName("Card");
    auto* lay = new QVBoxLayout(card);
    lay->setContentsMargins(16, 14, 16, 14);
    lay->setSpacing(8);

    auto* hdr = new QLabel(title);
    hdr->setObjectName("SectionHeader");
    auto* body = new QLabel;
    body->setWordWrap(true);
    body->setStyleSheet("color:#9CA3AF; line-height:1.45;");

    lay->addWidget(hdr);
    lay->addWidget(body);
    lay->addStretch();
    *out_body = body;
    return card;
}

} // namespace

DashboardPanel::DashboardPanel(QWidget* parent) : QWidget(parent) {
    auto* root = new QVBoxLayout(this);
    root->setSpacing(14);
    root->setContentsMargins(18, 16, 18, 16);

    // Compact live status banner
    lbl_pause_banner_ = new QLabel("●  SYSTEM ACTIVE — Order Terminals, Kitchen, and Billing process groups running");
    lbl_pause_banner_->setWordWrap(true);
    lbl_pause_banner_->setStyleSheet(
        "background-color:#15281E; color:#22C55E; border:1px solid #22C55E; "
        "border-radius:8px; padding:9px 14px; font-weight:700;");
    root->addWidget(lbl_pause_banner_);

    // 6 Primary KPI Cards (3x2 grid for clean balance across desktop resolutions)
    auto* kpi_grid = new QGridLayout;
    kpi_grid->setSpacing(12);
    kpi_grid->addWidget(buildKpiCard("Total Orders", "0", "#F8FAFC", &lbl_total_orders_), 0, 0);
    kpi_grid->addWidget(buildKpiCard("Pending Orders", "0", "#F59E0B", &lbl_pending_orders_), 0, 1);
    kpi_grid->addWidget(buildKpiCard("Completed Orders", "0", "#22C55E", &lbl_completed_orders_), 0, 2);
    kpi_grid->addWidget(buildKpiCard("Total Revenue", "$0.00", "#F59E0B", &lbl_revenue_), 1, 0);
    kpi_grid->addWidget(buildKpiCard("Active Kitchen Stations", "0 / 2", "#F8FAFC", &lbl_stations_), 1, 1);
    kpi_grid->addWidget(buildKpiCard("Available Delivery Riders", "2 / 2", "#22C55E", &lbl_riders_), 1, 2);
    root->addLayout(kpi_grid);

    // Operational Summaries Row (Kitchen Activity, Delivery Status, System Health)
    auto* summary_row = new QHBoxLayout;
    summary_row->setSpacing(12);
    summary_row->addWidget(buildSummaryCard("Kitchen Activity Summary", &lbl_kitchen_summary_), 1);
    summary_row->addWidget(buildSummaryCard("Delivery Status Summary", &lbl_delivery_summary_), 1);
    summary_row->addWidget(buildSummaryCard("System Health & POSIX IPC", &lbl_health_summary_), 1);
    root->addLayout(summary_row);

    // Bottom Split: Recent Orders Table + Recent System Events Table
    auto* tables_row = new QHBoxLayout;
    tables_row->setSpacing(12);

    auto* orders_card = new QFrame;
    orders_card->setObjectName("Card");
    auto* orders_lay = new QVBoxLayout(orders_card);
    orders_lay->setContentsMargins(14, 12, 14, 14);
    auto* ord_hdr = new QLabel("Recent Orders");
    ord_hdr->setObjectName("SectionHeader");
    orders_lay->addWidget(ord_hdr);

    recent_orders_table_ = new QTableWidget(0, 4);
    recent_orders_table_->setHorizontalHeaderLabels({"Order ID", "Destination", "Total", "Status"});
    recent_orders_table_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    recent_orders_table_->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    recent_orders_table_->horizontalHeader()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    recent_orders_table_->horizontalHeader()->setSectionResizeMode(3, QHeaderView::Stretch);
    recent_orders_table_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    recent_orders_table_->setAlternatingRowColors(true);
    recent_orders_table_->verticalHeader()->setVisible(false);
    orders_lay->addWidget(recent_orders_table_, 1);

    auto* events_card = new QFrame;
    events_card->setObjectName("Card");
    auto* events_lay = new QVBoxLayout(events_card);
    events_lay->setContentsMargins(14, 12, 14, 14);
    auto* ev_hdr = new QLabel("Recent System Events");
    ev_hdr->setObjectName("SectionHeader");
    events_lay->addWidget(ev_hdr);

    events_table_ = new QTableWidget(0, 3);
    events_table_->setHorizontalHeaderLabels({"Time", "Module", "Event Details"});
    events_table_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    events_table_->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    events_table_->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);
    events_table_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    events_table_->setAlternatingRowColors(true);
    events_table_->verticalHeader()->setVisible(false);
    events_lay->addWidget(events_table_, 1);

    tables_row->addWidget(orders_card, 1);
    tables_row->addWidget(events_card, 1);
    root->addLayout(tables_row, 1);

    refreshOperationalCards();
}

void DashboardPanel::refreshOperationalCards() {
    lbl_kitchen_summary_->setText(
        QString("• Active Terminals: <b style='color:#F8FAFC;'>%1 / 2</b><br>"
                "• Orders Preparing: <b style='color:#F59E0B;'>%2</b><br>"
                "• Free Stove Slots (Semaphore): <b style='color:#F8FAFC;'>%3 / 2</b><br>"
                "• Order Queue Slots Free: <b style='color:#F8FAFC;'>%4 / 10</b>")
            .arg(terminals_up_)
            .arg(preparing_orders_)
            .arg(stoves_free_)
            .arg(order_slots_free_));

    lbl_delivery_summary_->setText(
        QString("• Rider 1: <b style='color:#F8FAFC;'>%1</b><br>"
                "• Rider 2: <b style='color:#F8FAFC;'>%2</b><br>"
                "• Rider Semaphore Free: <b style='color:#22C55E;'>%3 / 2</b><br>"
                "• Delivered (SIGUSR1): <b style='color:#F8FAFC;'>%4</b>")
            .arg(rider1_status_)
            .arg(rider2_status_)
            .arg(riders_avail_)
            .arg(delivered_count_));

    QString health_color = paused_ ? "#EAB308" : "#22C55E";
    QString health_label = paused_ ? "Workers Stopped (SIGSTOP)" : "All Coordinators Healthy";
    lbl_health_summary_->setText(
        QString("• Process State: <b style='color:%1;'>%2</b><br>"
                "• Orders → Kitchen: <code>/tmp/b3_orders</code><br>"
                "• Kitchen → Billing: <code>/tmp/b3_ready</code><br>"
                "• Billing → Orders: <code>/tmp/b3_paid</code>")
            .arg(health_color, health_label));
}

void DashboardPanel::setOrderCounts(int total, int pending, int preparing, int completed) {
    preparing_orders_ = preparing;
    lbl_total_orders_->setText(QString::number(total));
    lbl_pending_orders_->setText(QString::number(pending + preparing));
    lbl_completed_orders_->setText(QString::number(completed));
    refreshOperationalCards();
}

void DashboardPanel::setRevenueCents(int cents) {
    lbl_revenue_->setText(QString("$%1.%2")
                              .arg(cents / 100)
                              .arg(cents % 100, 2, 10, QChar('0')));
}

void DashboardPanel::setActiveResources(int terminals_up, int stations_up,
                                          int riders_avail, int stoves_free,
                                          int order_slots_free) {
    terminals_up_ = terminals_up;
    stations_up_ = stations_up;
    riders_avail_ = riders_avail;
    stoves_free_ = stoves_free;
    order_slots_free_ = order_slots_free;

    lbl_stations_->setText(QString("%1 / 2").arg(stations_up_));
    lbl_riders_->setText(QString("%1 / 2").arg(riders_avail_));
    refreshOperationalCards();
}

void DashboardPanel::setPauseState(bool paused) {
    paused_ = paused;
    if (paused) {
        lbl_pause_banner_->setText(
            "●  RUSH-HOUR PAUSE ACTIVE — Workers stopped via killpg(SIGSTOP); GUI remains responsive");
        lbl_pause_banner_->setStyleSheet(
            "background-color:#34171A; color:#EF4444; border:1px solid #EF4444; "
            "border-radius:8px; padding:9px 14px; font-weight:700;");
    } else {
        lbl_pause_banner_->setText(
            "●  SYSTEM ACTIVE — Order Terminals, Kitchen, and Billing process groups running");
        lbl_pause_banner_->setStyleSheet(
            "background-color:#15281E; color:#22C55E; border:1px solid #22C55E; "
            "border-radius:8px; padding:9px 14px; font-weight:700;");
    }
    refreshOperationalCards();
}

void DashboardPanel::upsertRecentOrder(int order_id, int table_no, bool takeaway,
                                       int total_cents, const QString& status) {
    QString id_text = QString("#%1").arg(order_id);
    QString dest = takeaway ? QString("Take-Away (T%1)").arg(table_no)
                            : QString("Table %1").arg(table_no);
    for (int r = 0; r < recent_orders_table_->rowCount(); ++r) {
        if (recent_orders_table_->item(r, 0)->text() == id_text ||
            recent_orders_table_->item(r, 0)->text().toInt() == order_id) {
            auto* st_item = recent_orders_table_->item(r, 3);
            st_item->setText(status);
            if (status.contains("COMPLETED") || status.contains("READY")) {
                st_item->setForeground(QColor("#22C55E"));
            } else {
                st_item->setForeground(QColor("#F59E0B"));
            }
            return;
        }
    }

    recent_orders_table_->insertRow(0);
    recent_orders_table_->setItem(0, 0, new QTableWidgetItem(id_text));
    recent_orders_table_->setItem(0, 1, new QTableWidgetItem(dest));
    recent_orders_table_->setItem(0, 2, new QTableWidgetItem(
        QString("$%1.%2").arg(total_cents / 100).arg(total_cents % 100, 2, 10, QChar('0'))));
    auto* st_item = new QTableWidgetItem(status);
    st_item->setForeground(QColor("#F59E0B"));
    recent_orders_table_->setItem(0, 3, st_item);

    while (recent_orders_table_->rowCount() > 25) {
        recent_orders_table_->removeRow(recent_orders_table_->rowCount() - 1);
    }
}

void DashboardPanel::updateDeliverySummary(int rider_id, const QString& state,
                                           int order_id, int delivered_count) {
    delivered_count_ = delivered_count;
    QString text = (state == "ON_DELIVERY")
                       ? QString("Delivering #%1").arg(order_id)
                       : "IDLE";
    if (rider_id == 2) rider2_status_ = text;
    else rider1_status_ = text;
    refreshOperationalCards();
}

void DashboardPanel::appendRecentEvent(const QString& time, const QString& module,
                                       const QString& msg) {
    events_table_->insertRow(0);
    events_table_->setItem(0, 0, new QTableWidgetItem(time));
    events_table_->setItem(0, 1, new QTableWidgetItem(module));
    events_table_->setItem(0, 2, new QTableWidgetItem(msg));
    while (events_table_->rowCount() > 50) {
        events_table_->removeRow(events_table_->rowCount() - 1);
    }
}

} // namespace b3::gui
