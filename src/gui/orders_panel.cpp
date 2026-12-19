#include "gui/orders_panel.h"
#include "common/constants.h"

#include <QColor>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QStringList>
#include <QTime>
#include <QVBoxLayout>

namespace b3::gui {

namespace {
QFrame* makeStatPill(const QString& title, const QString& initial, QLabel** out_val) {
    auto* card = new QFrame;
    card->setObjectName("Card");
    auto* lay = new QVBoxLayout(card);
    lay->setContentsMargins(14, 10, 14, 10);
    lay->setSpacing(4);
    auto* t = new QLabel(title);
    t->setObjectName("CardTitle");
    auto* v = new QLabel(initial);
    v->setStyleSheet("font-size:14px; font-weight:700; color:#F8FAFC;");
    lay->addWidget(t);
    lay->addWidget(v);
    *out_val = v;
    return card;
}
} // namespace

OrdersPanel::OrdersPanel(QWidget* parent) : QWidget(parent) {
    auto* root = new QVBoxLayout(this);
    root->setSpacing(14);
    root->setContentsMargins(18, 16, 18, 16);

    // Top Status & Queue Summary Cards
    auto* status_row = new QHBoxLayout;
    status_row->setSpacing(12);
    status_row->addWidget(makeStatPill("Terminal 1 Worker", "STARTING", &lbl_term1_), 1);
    status_row->addWidget(makeStatPill("Terminal 2 Worker", "STARTING", &lbl_term2_), 1);
    status_row->addWidget(makeStatPill("Bounded Order Queue (Sem=10)", "0 queued (10 / 10 free)", &lbl_queue_len_), 1);
    status_row->addWidget(makeStatPill("Menu Cache Hit Rate", "0.0% (0 / 0)", &lbl_cache_hit_), 1);
    root->addLayout(status_row);

    // Order Submission Form Card
    auto* form_card = new QFrame;
    form_card->setObjectName("Card");
    auto* form_outer = new QVBoxLayout(form_card);
    form_outer->setContentsMargins(16, 14, 16, 14);
    form_outer->setSpacing(12);

    auto* form_hdr_row = new QHBoxLayout;
    auto* form_hdr = new QLabel("Create & Submit Customer Order");
    form_hdr->setObjectName("SectionHeader");
    auto* policy_lbl = new QLabel("Menu Cache Policy:");
    policy_lbl->setObjectName("MutedText");
    combo_cache_policy_ = new QComboBox;
    combo_cache_policy_->addItem("LRU");
    combo_cache_policy_->addItem("FIFO");
    form_hdr_row->addWidget(form_hdr);
    form_hdr_row->addStretch();
    form_hdr_row->addWidget(policy_lbl);
    form_hdr_row->addWidget(combo_cache_policy_);
    form_outer->addLayout(form_hdr_row);

    auto* grid = new QGridLayout;
    grid->setHorizontalSpacing(12);
    grid->setVerticalSpacing(10);

    combo_terminal_ = new QComboBox;
    combo_terminal_->addItem("Terminal 1", 1);
    combo_terminal_->addItem("Terminal 2", 2);

    spin_table_ = new QSpinBox;
    spin_table_->setRange(1, MAX_TABLES);
    spin_table_->setValue(1);

    chk_takeaway_ = new QCheckBox("Take-Away Delivery");
    edit_address_ = new QLineEdit;
    edit_address_->setPlaceholderText("Enter delivery address (required for take-away)");
    edit_address_->setEnabled(false);
    connect(chk_takeaway_, &QCheckBox::toggled, edit_address_, &QLineEdit::setEnabled);

    combo_menu_item_ = new QComboBox;
    for (const auto& item : MENU_CATALOG) {
        QString label = QString("%1 — $%2.%3 (%4)")
                            .arg(item.name)
                            .arg(item.price_cents / 100)
                            .arg(item.price_cents % 100, 2, 10, QChar('0'))
                            .arg(item.station == STATION_GRILL ? "Grill" : "Salad");
        combo_menu_item_->addItem(label, item.id);
    }

    spin_qty_ = new QSpinBox;
    spin_qty_->setRange(1, 20);
    spin_qty_->setValue(1);

    auto* btn_add = new QPushButton("+ Add Item");
    btn_add->setObjectName("SecondaryBtn");

    grid->addWidget(new QLabel("Order Terminal"), 0, 0);
    grid->addWidget(combo_terminal_, 0, 1);
    grid->addWidget(new QLabel("Table #"), 0, 2);
    grid->addWidget(spin_table_, 0, 3);
    grid->addWidget(chk_takeaway_, 0, 4);
    grid->addWidget(edit_address_, 0, 5, 1, 2);

    grid->addWidget(new QLabel("Menu Item"), 1, 0);
    grid->addWidget(combo_menu_item_, 1, 1, 1, 2);
    grid->addWidget(new QLabel("Quantity"), 1, 3);
    grid->addWidget(spin_qty_, 1, 4);
    grid->addWidget(btn_add, 1, 5, 1, 2);
    grid->setColumnStretch(5, 1);
    form_outer->addLayout(grid);

    // Draft + Validation Feedback Strip
    auto* draft_box = new QFrame;
    draft_box->setObjectName("SubCard");
    auto* draft_lay = new QHBoxLayout(draft_box);
    draft_lay->setContentsMargins(12, 8, 12, 8);
    lbl_draft_info_ = new QLabel("Draft: (empty — add items or click Submit for quick 1-item order)");
    lbl_draft_info_->setWordWrap(true);
    lbl_draft_info_->setStyleSheet("color:#F59E0B; font-weight:600;");
    lbl_feedback_ = new QLabel("");
    lbl_feedback_->setStyleSheet("color:#22C55E; font-weight:600;");
    draft_lay->addWidget(lbl_draft_info_, 1);
    draft_lay->addWidget(lbl_feedback_);
    form_outer->addWidget(draft_box);

    // Action Buttons
    auto* btn_row = new QHBoxLayout;
    btn_row->setSpacing(10);
    auto* btn_submit = new QPushButton("Submit Order");
    auto* btn_burst = new QPushButton("Submit 5 Concurrent Orders (2 Terminals)");
    btn_burst->setObjectName("SecondaryBtn");
    auto* btn_draft = new QPushButton("Start Idle Draft (5s SIGALRM)");
    btn_draft->setObjectName("SecondaryBtn");
    auto* btn_clear = new QPushButton("Clear Draft");
    btn_clear->setObjectName("SecondaryBtn");

    btn_row->addWidget(btn_submit);
    btn_row->addWidget(btn_burst);
    btn_row->addStretch();
    btn_row->addWidget(btn_draft);
    btn_row->addWidget(btn_clear);
    form_outer->addLayout(btn_row);

    root->addWidget(form_card);

    connect(btn_add, &QPushButton::clicked, this, &OrdersPanel::onAddItemClicked);
    connect(btn_submit, &QPushButton::clicked, this, &OrdersPanel::onSubmitClicked);
    connect(btn_burst, &QPushButton::clicked, this, &OrdersPanel::onBurstFiveClicked);
    connect(btn_draft, &QPushButton::clicked, this, &OrdersPanel::onStartDraftClicked);
    connect(btn_clear, &QPushButton::clicked, this, &OrdersPanel::onClearDraftClicked);
    connect(combo_cache_policy_, &QComboBox::currentTextChanged,
            this, &OrdersPanel::cachePolicyChanged);

    // Orders Table Card
    auto* table_card = new QFrame;
    table_card->setObjectName("Card");
    auto* table_lay = new QVBoxLayout(table_card);
    table_lay->setContentsMargins(14, 12, 14, 14);
    table_lay->setSpacing(8);

    auto* hdr = new QLabel("Order Stream (Terminal Worker → Dispatcher → /tmp/b3_orders)");
    hdr->setObjectName("SectionHeader");
    table_lay->addWidget(hdr);

    orders_table_ = new QTableWidget(0, 7);
    orders_table_->setHorizontalHeaderLabels(
        {"Order ID", "Customer / Details", "Items", "Submitted", "Total", "Queue / Terminal", "Status"});
    orders_table_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    orders_table_->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    orders_table_->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);
    orders_table_->horizontalHeader()->setSectionResizeMode(3, QHeaderView::ResizeToContents);
    orders_table_->horizontalHeader()->setSectionResizeMode(4, QHeaderView::ResizeToContents);
    orders_table_->horizontalHeader()->setSectionResizeMode(5, QHeaderView::ResizeToContents);
    orders_table_->horizontalHeader()->setSectionResizeMode(6, QHeaderView::Stretch);
    orders_table_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    orders_table_->setAlternatingRowColors(true);
    orders_table_->verticalHeader()->setVisible(false);
    table_lay->addWidget(orders_table_, 1);

    root->addWidget(table_card, 1);
}

QString OrdersPanel::formatItemsSummary(const std::vector<std::pair<int, int>>& items) const {
    QStringList parts;
    for (const auto& p : items) {
        const MenuItem* m = findMenuItem(p.first);
        QString name = m ? m->name : QString("Item %1").arg(p.first);
        parts << QString("%1 ×%2").arg(name).arg(p.second);
    }
    return parts.join(", ");
}

void OrdersPanel::showFeedback(const QString& msg, const QString& color_hex) {
    lbl_feedback_->setText(msg);
    lbl_feedback_->setStyleSheet(QString("color:%1; font-weight:600;").arg(color_hex));
}

void OrdersPanel::onAddItemClicked() {
    int id = combo_menu_item_->currentData().toInt();
    int qty = spin_qty_->value();
    draft_items_.push_back({id, qty});
    refreshDraftLabel();
    showFeedback("Item added to draft", "#22C55E");
    emit draftStarted(combo_terminal_->currentData().toInt());
}

void OrdersPanel::onStartDraftClicked() {
    if (draft_items_.empty()) {
        draft_items_.push_back({combo_menu_item_->currentData().toInt(), spin_qty_->value()});
    }
    refreshDraftLabel();
    showFeedback("5s SIGALRM draft timer started", "#EAB308");
    emit draftStarted(combo_terminal_->currentData().toInt());
}

void OrdersPanel::onClearDraftClicked() {
    draft_items_.clear();
    refreshDraftLabel();
    showFeedback("Draft cleared", "#9CA3AF");
}

void OrdersPanel::refreshDraftLabel() {
    if (draft_items_.empty()) {
        lbl_draft_info_->setText("Draft: (empty — add items or click Submit for quick 1-item order)");
        return;
    }
    int est_cents = 0;
    for (const auto& p : draft_items_) {
        const MenuItem* m = findMenuItem(p.first);
        if (m) est_cents += m->price_cents * p.second;
    }
    lbl_draft_info_->setText(
        QString("Draft: %1  (Est. $%2.%3)")
            .arg(formatItemsSummary(draft_items_))
            .arg(est_cents / 100)
            .arg(est_cents % 100, 2, 10, QChar('0')));
}

void OrdersPanel::onSubmitClicked() {
    bool takeaway = chk_takeaway_->isChecked();
    QString raw_addr = edit_address_->text().trimmed();
    if (takeaway && raw_addr.isEmpty()) {
        showFeedback("Enter a delivery address for Take-Away!", "#EF4444");
        edit_address_->setFocus();
        return;
    }

    if (draft_items_.empty()) {
        draft_items_.push_back({combo_menu_item_->currentData().toInt(), spin_qty_->value()});
    }
    QStringList pairs;
    for (const auto& p : draft_items_) {
        pairs << QString("%1:%2").arg(p.first).arg(p.second);
    }
    int term_id = combo_terminal_->currentData().toInt();
    int table_no = spin_table_->value();
    QString addr = takeaway ? raw_addr : QString("Table %1").arg(table_no);
    QString customer_desc = takeaway ? QString("Take-Away • %1").arg(addr)
                                     : QString("Dine-In • Table %1").arg(table_no);

    pending_meta_[term_id == 2 ? 1 : 0].push_back(
        {formatItemsSummary(draft_items_), customer_desc});

    emit submitOrderRequested(term_id, table_no, takeaway, pairs.join(","), addr);
    showFeedback(QString("Submitted via Terminal %1").arg(term_id), "#22C55E");
    draft_items_.clear();
    refreshDraftLabel();
}

void OrdersPanel::onBurstFiveClicked() {
    const char* specs[5] = {
        "1:1,6:1",
        "2:1,5:1",
        "3:1,9:1",
        "4:2,7:1",
        "10:1,8:1"
    };
    const std::vector<std::pair<int, int>> parsed[5] = {
        {{1, 1}, {6, 1}},
        {{2, 1}, {5, 1}},
        {{3, 1}, {9, 1}},
        {{4, 2}, {7, 1}},
        {{10, 1}, {8, 1}}
    };
    for (int i = 0; i < 5; ++i) {
        int term = (i % 2) + 1;
        int table = i + 1;
        bool takeaway = (i >= 3);
        QString addr = takeaway ? QString("House %1, Gulberg").arg(10 + i)
                                : QString("Table %1").arg(table);
        QString customer_desc = takeaway ? QString("Take-Away • %1").arg(addr)
                                         : QString("Dine-In • Table %1").arg(table);
        pending_meta_[term == 2 ? 1 : 0].push_back(
            {formatItemsSummary(parsed[i]), customer_desc});
        emit submitOrderRequested(term, table, takeaway, specs[i], addr);
    }
    showFeedback("Dispatched 5 concurrent orders across T1 & T2", "#22C55E");
}

void OrdersPanel::setTerminalStatus(int terminal_id, const QString& state, int pid) {
    QLabel* target = (terminal_id == 2) ? lbl_term2_ : lbl_term1_;
    QString color = (state == "RUNNING") ? "#22C55E"
                  : (state == "PAUSED")  ? "#EAB308"
                                         : "#EF4444";
    target->setText(QString("PID %1  •  %2").arg(pid).arg(state));
    target->setStyleSheet(QString("font-size:14px; font-weight:700; color:%1;").arg(color));
}

void OrdersPanel::setQueueAndCacheStats(int queue_len, int free_slots, int policy,
                                        int hits, int misses, double hit_rate) {
    lbl_queue_len_->setText(
        QString("%1 queued  (%2/10 free)").arg(queue_len).arg(free_slots));
    QString pol_str = (policy == 0) ? "FIFO" : "LRU";
    lbl_cache_hit_->setText(
        QString("%1: %2%  (%3/%4 hits)")
            .arg(pol_str)
            .arg(QString::number(hit_rate, 'f', 1))
            .arg(hits)
            .arg(hits + misses));
}

void OrdersPanel::addOrUpdateOrder(int order_id, int table_no, int terminal_id,
                                   bool takeaway, int item_count, int total_cents,
                                   const QString& status) {
    QString id_text = QString("#%1").arg(order_id);
    for (int r = 0; r < orders_table_->rowCount(); ++r) {
        if (orders_table_->item(r, 0)->text() == id_text ||
            orders_table_->item(r, 0)->text().toInt() == order_id) {
            orders_table_->item(r, 6)->setText(status);
            return;
        }
    }

    int idx = (terminal_id == 2) ? 1 : 0;
    QString customer_str = takeaway ? QString("Take-Away (T%1)").arg(table_no)
                                    : QString("Dine-In • Table %1").arg(table_no);
    QString items_str = QString("%1 item(s)").arg(item_count);
    if (!pending_meta_[idx].empty()) {
        customer_str = pending_meta_[idx].front().customer_details;
        items_str = pending_meta_[idx].front().items_summary;
        pending_meta_[idx].pop_front();
    }

    orders_table_->insertRow(0);
    orders_table_->setItem(0, 0, new QTableWidgetItem(QString("#%1").arg(order_id)));
    orders_table_->setItem(0, 1, new QTableWidgetItem(customer_str));
    orders_table_->setItem(0, 2, new QTableWidgetItem(items_str));
    orders_table_->setItem(0, 3, new QTableWidgetItem(QTime::currentTime().toString("HH:mm:ss")));
    orders_table_->setItem(0, 4, new QTableWidgetItem(
        QString("$%1.%2").arg(total_cents / 100).arg(total_cents % 100, 2, 10, QChar('0'))));
    orders_table_->setItem(0, 5, new QTableWidgetItem(QString("Terminal %1").arg(terminal_id)));

    auto* st_item = new QTableWidgetItem(status);
    st_item->setForeground(QColor("#F59E0B"));
    orders_table_->setItem(0, 6, st_item);
}

void OrdersPanel::updateOrderStatus(int order_id, const QString& status) {
    QString id_text = QString("#%1").arg(order_id);
    for (int r = 0; r < orders_table_->rowCount(); ++r) {
        if (orders_table_->item(r, 0)->text() == id_text ||
            orders_table_->item(r, 0)->text().toInt() == order_id) {
            auto* st_item = orders_table_->item(r, 6);
            st_item->setText(status);
            if (status == "COMPLETED" || status == "READY_FOR_BILLING") {
                st_item->setForeground(QColor("#22C55E"));
            } else {
                st_item->setForeground(QColor("#F59E0B"));
            }
            return;
        }
    }
}

void OrdersPanel::onDraftCleared(int terminal_id) {
    draft_items_.clear();
    lbl_draft_info_->setText(
        QString("Draft cleared by SIGALRM (5s idle timeout on Terminal %1)").arg(terminal_id));
    showFeedback("Idle draft expired (SIGALRM)", "#EAB308");
}

void OrdersPanel::setGlobalPaused(bool paused) {
    if (paused) {
        showFeedback("Workers PAUSED (SIGSTOP)", "#EF4444");
    } else {
        showFeedback("Workers ACTIVE", "#22C55E");
    }
}

} // namespace b3::gui
