#include "gui/kitchen_panel.h"
#include "gui/ui_helpers.h"

#include <QColor>
#include <QFrame>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QVBoxLayout>
#include <algorithm>

namespace b3::gui {

namespace {
QTableWidget* createStationTable() {
    auto* tbl = new QTableWidget(0, 5);
    tbl->setHorizontalHeaderLabels({"Order", "Dish #", "Item", "Time", "Cooking Progress"});
    tbl->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    tbl->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    tbl->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);
    tbl->horizontalHeader()->setSectionResizeMode(3, QHeaderView::ResizeToContents);
    tbl->horizontalHeader()->setSectionResizeMode(4, QHeaderView::Stretch);
    configureReadableTable(tbl);
    return tbl;
}
} // namespace

KitchenPanel::KitchenPanel(QWidget* parent) : QWidget(parent) {
    auto* root = new QVBoxLayout(this);
    root->setSpacing(16);
    root->setContentsMargins(24, 20, 24, 24);

    // Top Cards: Grill Station | Salad Station | Stoves & Scheduling
    auto* top_row = new QHBoxLayout;
    top_row->setSpacing(14);

    // Grill Card
    auto* grill_card = new QFrame;
    grill_card->setObjectName("Card");
    auto* grill_lay = new QVBoxLayout(grill_card);
    grill_lay->setContentsMargins(18, 14, 18, 14);
    grill_lay->setSpacing(6);
    auto* grill_title = new QLabel("Grill Station (cook_station)");
    grill_title->setObjectName("CardTitle");
    lbl_grill_state_ = new QLabel("STARTING");
    lbl_grill_state_->setStyleSheet("font-size:18px; font-weight:700; color:#F59E0B;");
    lbl_grill_queue_ = new QLabel("Pending Queue: 0 tickets");
    lbl_grill_queue_->setObjectName("MutedText");
    grill_lay->addWidget(grill_title);
    grill_lay->addWidget(lbl_grill_state_);
    grill_lay->addWidget(lbl_grill_queue_);

    // Salad Card
    auto* salad_card = new QFrame;
    salad_card->setObjectName("Card");
    auto* salad_lay = new QVBoxLayout(salad_card);
    salad_lay->setContentsMargins(18, 14, 18, 14);
    salad_lay->setSpacing(6);
    auto* salad_title = new QLabel("Salad Station (cook_station)");
    salad_title->setObjectName("CardTitle");
    lbl_salad_state_ = new QLabel("STARTING");
    lbl_salad_state_->setStyleSheet("font-size:18px; font-weight:700; color:#F59E0B;");
    lbl_salad_queue_ = new QLabel("Pending Queue: 0 tickets");
    lbl_salad_queue_->setObjectName("MutedText");
    salad_lay->addWidget(salad_title);
    salad_lay->addWidget(lbl_salad_state_);
    salad_lay->addWidget(lbl_salad_queue_);

    // Stove Semaphore & Scheduling Card
    auto* sched_card = new QFrame;
    sched_card->setObjectName("Card");
    auto* sched_lay = new QVBoxLayout(sched_card);
    sched_lay->setContentsMargins(18, 14, 18, 14);
    sched_lay->setSpacing(8);
    auto* sched_hdr_row = new QHBoxLayout;
    lbl_stoves_ = new QLabel("Stove Slots (Semaphore): 2 / 2 Free");
    lbl_stoves_->setStyleSheet("font-size:16px; font-weight:700; color:#22C55E;");
    combo_sched_ = new QComboBox;
    combo_sched_->addItem("SJF");
    combo_sched_->addItem("FCFS");
    connect(combo_sched_, &QComboBox::currentTextChanged,
            this, &KitchenPanel::onPolicyComboChanged);
    sched_hdr_row->addWidget(lbl_stoves_, 1);
    sched_hdr_row->addWidget(new QLabel("Policy:"));
    sched_hdr_row->addWidget(combo_sched_);

    lbl_sched_desc_ = new QLabel(
        "SJF: Dispatches shortest cook-time dish first to minimize average waiting time.");
    lbl_sched_desc_->setWordWrap(true);
    lbl_sched_desc_->setObjectName("MutedText");
    sched_lay->addLayout(sched_hdr_row);
    sched_lay->addWidget(lbl_sched_desc_);

    top_row->addWidget(grill_card, 1);
    top_row->addWidget(salad_card, 1);
    top_row->addWidget(sched_card, 2);
    root->addLayout(top_row);

    // Separate Grill and Salad Station Ticket Tables
    auto* stations_row = new QHBoxLayout;
    stations_row->setSpacing(14);

    auto* grill_box = new QFrame;
    grill_box->setObjectName("Card");
    auto* g_lay = new QVBoxLayout(grill_box);
    g_lay->setContentsMargins(18, 14, 18, 16);
    g_lay->setSpacing(10);
    auto* g_hdr = new QLabel("Grill Station Tickets");
    g_hdr->setObjectName("SectionHeader");
    grill_table_ = createStationTable();
    grill_stack_ = wrapTableWithEmptyState(
        grill_table_, "No active Grill dishes right now.");
    g_lay->addWidget(g_hdr);
    g_lay->addWidget(grill_stack_, 1);

    auto* salad_box = new QFrame;
    salad_box->setObjectName("Card");
    auto* s_lay = new QVBoxLayout(salad_box);
    s_lay->setContentsMargins(18, 14, 18, 16);
    s_lay->setSpacing(10);
    auto* s_hdr = new QLabel("Salad Station Tickets");
    s_hdr->setObjectName("SectionHeader");
    salad_table_ = createStationTable();
    salad_stack_ = wrapTableWithEmptyState(
        salad_table_, "No active Salad dishes right now.");
    s_lay->addWidget(s_hdr);
    s_lay->addWidget(salad_stack_, 1);

    stations_row->addWidget(grill_box, 1);
    stations_row->addWidget(salad_box, 1);
    root->addLayout(stations_row, 2);

    // Bottom Row: Completed Dishes | Orders Ready for Billing (/tmp/b3_ready)
    auto* bottom_row = new QHBoxLayout;
    bottom_row->setSpacing(14);

    auto* comp_box = new QFrame;
    comp_box->setObjectName("Card");
    auto* c_lay = new QVBoxLayout(comp_box);
    c_lay->setContentsMargins(18, 14, 18, 16);
    c_lay->setSpacing(10);
    auto* c_hdr = new QLabel("Completed Dishes");
    c_hdr->setObjectName("SectionHeader");
    completed_dishes_table_ = new QTableWidget(0, 4);
    completed_dishes_table_->setHorizontalHeaderLabels({"Order", "Station", "Dish", "Cook Time"});
    completed_dishes_table_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    completed_dishes_table_->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    completed_dishes_table_->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);
    completed_dishes_table_->horizontalHeader()->setSectionResizeMode(3, QHeaderView::ResizeToContents);
    configureReadableTable(completed_dishes_table_);
    completed_stack_ = wrapTableWithEmptyState(
        completed_dishes_table_, "Completed dishes will appear here as stations finish cooking.");
    c_lay->addWidget(c_hdr);
    c_lay->addWidget(completed_stack_, 1);

    auto* ready_box = new QFrame;
    ready_box->setObjectName("Card");
    auto* r_lay = new QVBoxLayout(ready_box);
    r_lay->setContentsMargins(18, 14, 18, 16);
    r_lay->setSpacing(10);
    auto* r_hdr = new QLabel("Orders Ready for Billing (/tmp/b3_ready)");
    r_hdr->setObjectName("SectionHeader");
    ready_table_ = new QTableWidget(0, 4);
    ready_table_->setHorizontalHeaderLabels({"Order ID", "Table #", "Wait Time", "Status"});
    ready_table_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    ready_table_->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    ready_table_->horizontalHeader()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    ready_table_->horizontalHeader()->setSectionResizeMode(3, QHeaderView::Stretch);
    configureReadableTable(ready_table_);
    ready_stack_ = wrapTableWithEmptyState(
        ready_table_, "Orders ready for billing will appear here once all dishes complete.");
    r_lay->addWidget(r_hdr);
    r_lay->addWidget(ready_stack_, 1);

    bottom_row->addWidget(comp_box, 1);
    bottom_row->addWidget(ready_box, 1);
    root->addLayout(bottom_row, 1);

    progress_timer_ = new QTimer(this);
    connect(progress_timer_, &QTimer::timeout, this, &KitchenPanel::onProgressTick);
    progress_timer_->start(100);
}

void KitchenPanel::onPolicyComboChanged(const QString& policy) {
    if (policy == "FCFS") {
        lbl_sched_desc_->setText(
            "FCFS: Dispatches dish tickets strictly in arrival order (may block fast salads behind steaks).");
    } else {
        lbl_sched_desc_->setText(
            "SJF: Dispatches shortest cook-time dish first to minimize average waiting time.");
    }
    emit schedulingPolicyChanged(policy);
}

void KitchenPanel::setStationStatus(const QString& station, const QString& state, int pid) {
    QLabel* target = (station.contains("salad", Qt::CaseInsensitive))
                         ? lbl_salad_state_
                         : lbl_grill_state_;
    QString color = (state == "RUNNING") ? "#22C55E"
                  : (state == "PAUSED")  ? "#EAB308"
                                         : "#EF4444";
    target->setText(QString("PID %1  •  %2").arg(pid).arg(state));
    target->setStyleSheet(QString("font-size:18px; font-weight:700; color:%1;").arg(color));
}

void KitchenPanel::setKitchenStats(int grill_q, int salad_q, int stoves_free, int policy) {
    lbl_grill_queue_->setText(QString("Pending Queue: %1 ticket(s)").arg(grill_q));
    lbl_salad_queue_->setText(QString("Pending Queue: %1 ticket(s)").arg(salad_q));
    lbl_stoves_->setText(QString("Stove Slots (Semaphore): %1 / 2 Free").arg(stoves_free));
    lbl_stoves_->setStyleSheet(
        stoves_free == 0 ? "font-size:16px; font-weight:700; color:#F59E0B;"
                         : "font-size:16px; font-weight:700; color:#22C55E;");

    QString expected = (policy == 0) ? "FCFS" : "SJF";
    if (combo_sched_->currentText() != expected) {
        combo_sched_->blockSignals(true);
        combo_sched_->setCurrentText(expected);
        combo_sched_->blockSignals(false);
    }
}

void KitchenPanel::onDishEvent(int order_id, int dish_seq, const QString& station,
                               const QString& item_name, int cook_time_ms, const QString& status) {
    bool is_salad = station.contains("salad", Qt::CaseInsensitive);
    QTableWidget* tbl = is_salad ? salad_table_ : grill_table_;
    QStackedWidget* stk = is_salad ? salad_stack_ : grill_stack_;
    auto key = std::make_pair(order_id, dish_seq);

    if (active_dishes_.find(key) == active_dishes_.end()) {
        int r = 0;
        tbl->insertRow(r);
        for (auto& kv : active_dishes_) {
            if (kv.second.table == tbl) {
                kv.second.row += 1;
            }
        }
        tbl->setItem(r, 0, new QTableWidgetItem(QString("#%1").arg(order_id)));
        tbl->setItem(r, 1, new QTableWidgetItem(QString::number(dish_seq)));
        tbl->setItem(r, 2, new QTableWidgetItem(item_name));
        tbl->setItem(r, 3, new QTableWidgetItem(QString("%1 ms").arg(cook_time_ms)));

        auto* bar = new QProgressBar;
        bar->setRange(0, 100);
        bar->setValue(status == "DONE" ? 100 : 5);
        tbl->setCellWidget(r, 4, bar);

        active_dishes_[key] = {tbl, r, cook_time_ms, 0, status == "DONE", bar};
        syncTableEmptyState(stk, tbl);
    } else if (status == "DONE") {
        auto& info = active_dishes_[key];
        info.done = true;
        if (info.bar) {
            info.bar->setValue(100);
            info.bar->setStyleSheet("QProgressBar::chunk { background-color: #22C55E; border-radius: 5px; }");
        }
        completed_dishes_table_->insertRow(0);
        completed_dishes_table_->setItem(0, 0, new QTableWidgetItem(QString("#%1").arg(order_id)));
        completed_dishes_table_->setItem(0, 1, new QTableWidgetItem(station));
        completed_dishes_table_->setItem(0, 2, new QTableWidgetItem(item_name));
        completed_dishes_table_->setItem(0, 3, new QTableWidgetItem(QString("%1 ms").arg(cook_time_ms)));
        syncTableEmptyState(completed_stack_, completed_dishes_table_);
    }
}

void KitchenPanel::onOrderReady(int order_id, int table_no, int wait_ms) {
    ready_table_->insertRow(0);
    ready_table_->setItem(0, 0, new QTableWidgetItem(QString("#%1").arg(order_id)));
    ready_table_->setItem(0, 1, new QTableWidgetItem(QString("Table %1").arg(table_no)));
    ready_table_->setItem(0, 2, new QTableWidgetItem(
        QString("%1 s").arg(QString::number(wait_ms / 1000.0, 'f', 2))));
    auto* st_item = new QTableWidgetItem("READY → /tmp/b3_ready");
    st_item->setForeground(QColor("#22C55E"));
    ready_table_->setItem(0, 3, st_item);
    syncTableEmptyState(ready_stack_, ready_table_);
}

void KitchenPanel::onProgressTick() {
    if (paused_) return;
    for (auto& kv : active_dishes_) {
        auto& info = kv.second;
        if (info.done || !info.bar) continue;
        info.elapsed_ms += 100;
        int pct = std::min(95, (info.elapsed_ms * 100) / std::max(1, info.cook_time_ms));
        info.bar->setValue(pct);
    }
}

void KitchenPanel::setGlobalPaused(bool paused) {
    paused_ = paused;
}

} // namespace b3::gui
