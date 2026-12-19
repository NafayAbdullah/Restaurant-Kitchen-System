#include "gui/billing_panel.h"

#include <QColor>
#include <QFrame>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QPushButton>
#include <QVBoxLayout>
#include <algorithm>

namespace b3::gui {

namespace {
QString fmtMoney(int cents) {
    return QString("$%1.%2").arg(cents / 100).arg(cents % 100, 2, 10, QChar('0'));
}

QFrame* makeBillingMetricCard(const QString& title, const QString& init_val,
                              const QString& accent_hex, QLabel** out_val) {
    auto* card = new QFrame;
    card->setObjectName("Card");
    auto* lay = new QVBoxLayout(card);
    lay->setContentsMargins(16, 12, 16, 12);
    lay->setSpacing(4);
    auto* t = new QLabel(title);
    t->setObjectName("CardTitle");
    auto* v = new QLabel(init_val);
    v->setStyleSheet(QString("font-size:20px; font-weight:700; color:%1;").arg(accent_hex));
    lay->addWidget(t);
    lay->addWidget(v);
    *out_val = v;
    return card;
}
} // namespace

BillingPanel::BillingPanel(QWidget* parent) : QWidget(parent) {
    auto* root = new QVBoxLayout(this);
    root->setSpacing(14);
    root->setContentsMargins(18, 16, 18, 16);

    // Top Summary Cards
    auto* top_row = new QHBoxLayout;
    top_row->setSpacing(12);
    top_row->addWidget(makeBillingMetricCard("Total Revenue (Mutex)", "$0.00", "#22C55E", &lbl_revenue_), 1);
    top_row->addWidget(makeBillingMetricCard("Open Bills", "0", "#F59E0B", &lbl_open_bills_), 1);
    top_row->addWidget(makeBillingMetricCard("Available Riders (Sem=2)", "2 / 2", "#22C55E", &lbl_riders_avail_), 1);
    top_row->addWidget(makeBillingMetricCard("Completed Deliveries (SIGUSR1)", "0", "#F8FAFC", &lbl_delivered_), 1);
    root->addLayout(top_row);

    // Visually distinct Payment Actions Card & Delivery Fleet Card
    auto* split_actions = new QHBoxLayout;
    split_actions->setSpacing(12);

    // Left: Payment Actions
    auto* pay_card = new QFrame;
    pay_card->setObjectName("Card");
    auto* pay_lay = new QVBoxLayout(pay_card);
    pay_lay->setContentsMargins(16, 12, 16, 12);
    pay_lay->setSpacing(10);

    auto* pay_hdr = new QLabel("Cashier Payment Controls");
    pay_hdr->setObjectName("SectionHeader");
    pay_lay->addWidget(pay_hdr);

    auto* pay_btn_row = new QHBoxLayout;
    auto* btn_pay = new QPushButton("Pay Selected Bill");
    btn_pay->setObjectName("SuccessBtn");
    btn_pay->setToolTip("Process payment for the selected bill (click again on PAID bill to test duplicate guard)");
    auto* btn_pay_all = new QPushButton("Pay All Open Bills");
    btn_pay_all->setObjectName("SecondaryBtn");
    chk_auto_pay_ = new QCheckBox("Auto-Pay Ready Orders");

    pay_btn_row->addWidget(btn_pay);
    pay_btn_row->addWidget(btn_pay_all);
    pay_btn_row->addWidget(chk_auto_pay_);
    pay_lay->addLayout(pay_btn_row);

    lbl_pay_feedback_ = new QLabel("Select an OPEN bill below and click Pay Selected Bill.");
    lbl_pay_feedback_->setObjectName("MutedText");
    pay_lay->addWidget(lbl_pay_feedback_);

    // Right: Delivery Fleet Card
    auto* rider_card = new QFrame;
    rider_card->setObjectName("Card");
    auto* rider_outer = new QVBoxLayout(rider_card);
    rider_outer->setContentsMargins(16, 12, 16, 12);
    rider_outer->setSpacing(8);

    auto* rider_hdr = new QLabel("Delivery Riders (fork+exec ×2 • SIGUSR1)");
    rider_hdr->setObjectName("SectionHeader");
    rider_outer->addWidget(rider_hdr);

    auto* rider_bars = new QHBoxLayout;
    rider_bars->setSpacing(14);
    auto makeRiderBox = [&](const QString& title, QLabel** lbl, QProgressBar** bar) {
        auto* box = new QVBoxLayout;
        *lbl = new QLabel(title + ": IDLE");
        (*lbl)->setStyleSheet("font-weight:700; color:#22C55E;");
        *bar = new QProgressBar;
        (*bar)->setRange(0, 100);
        (*bar)->setValue(0);
        box->addWidget(*lbl);
        box->addWidget(*bar);
        rider_bars->addLayout(box, 1);
    };
    makeRiderBox("Rider 1", &lbl_rider1_, &bar_rider1_);
    makeRiderBox("Rider 2", &lbl_rider2_, &bar_rider2_);
    rider_outer->addLayout(rider_bars);

    split_actions->addWidget(pay_card, 1);
    split_actions->addWidget(rider_card, 1);
    root->addLayout(split_actions);

    connect(btn_pay, &QPushButton::clicked, this, &BillingPanel::onPaySelectedClicked);
    connect(btn_pay_all, &QPushButton::clicked, this, &BillingPanel::onPayAllClicked);

    // Billing & Delivery Table
    auto* table_card = new QFrame;
    table_card->setObjectName("Card");
    auto* table_lay = new QVBoxLayout(table_card);
    table_lay->setContentsMargins(14, 12, 14, 14);
    table_lay->setSpacing(8);

    auto* hdr = new QLabel("Billing Ledger & Delivery Tracking (/tmp/b3_ready → biller → /tmp/b3_paid)");
    hdr->setObjectName("SectionHeader");
    table_lay->addWidget(hdr);

    bills_table_ = new QTableWidget(0, 9);
    bills_table_->setHorizontalHeaderLabels(
        {"Order ID", "Table / Type", "Subtotal", "Tax (10%)", "Total",
         "Payment Status", "Rider Assignment", "Delivery Progress", "Address"});
    bills_table_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    bills_table_->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    bills_table_->horizontalHeader()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    bills_table_->horizontalHeader()->setSectionResizeMode(3, QHeaderView::ResizeToContents);
    bills_table_->horizontalHeader()->setSectionResizeMode(4, QHeaderView::ResizeToContents);
    bills_table_->horizontalHeader()->setSectionResizeMode(5, QHeaderView::ResizeToContents);
    bills_table_->horizontalHeader()->setSectionResizeMode(6, QHeaderView::ResizeToContents);
    bills_table_->horizontalHeader()->setSectionResizeMode(7, QHeaderView::Stretch);
    bills_table_->horizontalHeader()->setSectionResizeMode(8, QHeaderView::Stretch);
    bills_table_->setSelectionBehavior(QAbstractItemView::SelectRows);
    bills_table_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    bills_table_->setAlternatingRowColors(true);
    bills_table_->verticalHeader()->setVisible(false);
    table_lay->addWidget(bills_table_, 1);

    root->addWidget(table_card, 1);

    delivery_timer_ = new QTimer(this);
    connect(delivery_timer_, &QTimer::timeout, this, &BillingPanel::onDeliveryTick);
    delivery_timer_->start(120);
}

int BillingPanel::findBillRow(int order_id) const {
    QString id_str = QString("#%1").arg(order_id);
    for (int r = 0; r < bills_table_->rowCount(); ++r) {
        if (bills_table_->item(r, 0)->text() == id_str ||
            bills_table_->item(r, 0)->text().toInt() == order_id) {
            return r;
        }
    }
    return -1;
}

void BillingPanel::onBillCreated(int order_id, int table_no, bool takeaway,
                                 int subtotal_cents, int tax_cents, int total_cents,
                                 const QString& address) {
    if (findBillRow(order_id) >= 0) return;

    ++open_bills_count_;
    lbl_open_bills_->setText(QString::number(open_bills_count_));

    bills_table_->insertRow(0);
    bills_table_->setItem(0, 0, new QTableWidgetItem(QString("#%1").arg(order_id)));
    bills_table_->setItem(0, 1, new QTableWidgetItem(
        takeaway ? QString("Take-Away (T%1)").arg(table_no) : QString("Dine-In (T%1)").arg(table_no)));
    bills_table_->setItem(0, 2, new QTableWidgetItem(fmtMoney(subtotal_cents)));
    bills_table_->setItem(0, 3, new QTableWidgetItem(fmtMoney(tax_cents)));
    bills_table_->setItem(0, 4, new QTableWidgetItem(fmtMoney(total_cents)));

    auto* pay_item = new QTableWidgetItem("OPEN");
    pay_item->setForeground(QColor("#F59E0B"));
    bills_table_->setItem(0, 5, pay_item);

    bills_table_->setItem(0, 6, new QTableWidgetItem(takeaway ? "Pending Rider" : "— (Dine-In)"));
    bills_table_->setItem(0, 7, new QTableWidgetItem(takeaway ? "Awaiting Payment" : "Table Service"));
    bills_table_->setItem(0, 8, new QTableWidgetItem(address));

    if (chk_auto_pay_->isChecked()) {
        emit payBillRequested(order_id);
    }
}

void BillingPanel::onBillPaid(int order_id, int total_revenue_cents) {
    lbl_revenue_->setText(fmtMoney(total_revenue_cents));
    int r = findBillRow(order_id);
    if (r >= 0) {
        if (bills_table_->item(r, 5)->text() == "OPEN") {
            open_bills_count_ = std::max(0, open_bills_count_ - 1);
            lbl_open_bills_->setText(QString::number(open_bills_count_));
        }
        bills_table_->item(r, 5)->setText("PAID");
        bills_table_->item(r, 5)->setForeground(QColor("#22C55E"));

        if (bills_table_->item(r, 1)->text().startsWith("Take-Away")) {
            bills_table_->item(r, 7)->setText("Queued for Rider");
            bills_table_->item(r, 7)->setForeground(QColor("#EAB308"));
        } else {
            bills_table_->item(r, 7)->setText("Completed (Table Freed)");
            bills_table_->item(r, 7)->setForeground(QColor("#22C55E"));
        }
    }
    lbl_pay_feedback_->setText(QString("Payment recorded for Order #%1").arg(order_id));
    lbl_pay_feedback_->setStyleSheet("color:#22C55E; font-weight:600;");
}

void BillingPanel::onRiderUpdate(int rider_id, const QString& state, int order_id,
                                 int avail_riders, int delivered_count) {
    lbl_riders_avail_->setText(QString("%1 / 2").arg(avail_riders));
    lbl_riders_avail_->setStyleSheet(
        avail_riders == 0 ? "font-size:20px; font-weight:700; color:#EAB308;"
                          : "font-size:20px; font-weight:700; color:#22C55E;");
    lbl_delivered_->setText(QString::number(delivered_count));

    QLabel* lbl = (rider_id == 2) ? lbl_rider2_ : lbl_rider1_;
    QProgressBar* bar = (rider_id == 2) ? bar_rider2_ : bar_rider1_;
    int& tracked_oid = (rider_id == 2) ? r2_order_id_ : r1_order_id_;
    bool busy = (state == "ON_DELIVERY");

    if (rider_id == 2) r2_busy_ = busy;
    else r1_busy_ = busy;

    if (busy) {
        tracked_oid = order_id;
        lbl->setText(QString("Rider %1: ON DELIVERY (#%2)").arg(rider_id).arg(order_id));
        lbl->setStyleSheet("font-weight:700; color:#F59E0B;");
        bar->setValue(12);

        int r = findBillRow(order_id);
        if (r >= 0) {
            bills_table_->item(r, 6)->setText(QString("Rider %1").arg(rider_id));
            bills_table_->item(r, 7)->setText("Out for Delivery (In Transit)");
            bills_table_->item(r, 7)->setForeground(QColor("#F59E0B"));
        }
    } else {
        if (tracked_oid > 0) {
            int r = findBillRow(tracked_oid);
            if (r >= 0) {
                bills_table_->item(r, 7)->setText("Delivered (SIGUSR1)");
                bills_table_->item(r, 7)->setForeground(QColor("#22C55E"));
            }
            tracked_oid = 0;
        }
        lbl->setText(QString("Rider %1: IDLE").arg(rider_id));
        lbl->setStyleSheet("font-weight:700; color:#22C55E;");
        bar->setValue(0);
    }
}

void BillingPanel::onPaySelectedClicked() {
    if (bills_table_->rowCount() == 0) {
        lbl_pay_feedback_->setText("No bills available yet.");
        lbl_pay_feedback_->setStyleSheet("color:#EAB308; font-weight:600;");
        return;
    }

    int row = 0;
    auto selected = bills_table_->selectedItems();
    if (!selected.isEmpty()) {
        row = selected.first()->row();
    }

    QString id_str = bills_table_->item(row, 0)->text();
    int oid = id_str.startsWith('#') ? id_str.mid(1).toInt() : id_str.toInt();
    if (bills_table_->item(row, 5)->text() == "PAID") {
        lbl_pay_feedback_->setText(
            QString("Order #%1 is already PAID — sending duplicate check to biller mutex").arg(oid));
        lbl_pay_feedback_->setStyleSheet("color:#EAB308; font-weight:600;");
    }
    emit payBillRequested(oid);
}

void BillingPanel::onPayAllClicked() {
    int triggered = 0;
    for (int r = bills_table_->rowCount() - 1; r >= 0; --r) {
        if (bills_table_->item(r, 5)->text() == "OPEN") {
            QString id_str = bills_table_->item(r, 0)->text();
            int oid = id_str.startsWith('#') ? id_str.mid(1).toInt() : id_str.toInt();
            emit payBillRequested(oid);
            ++triggered;
        }
    }
    if (triggered == 0) {
        lbl_pay_feedback_->setText("All bills are already paid.");
        lbl_pay_feedback_->setStyleSheet("color:#9CA3AF; font-weight:600;");
    } else {
        lbl_pay_feedback_->setText(QString("Submitted payment for %1 open bill(s)").arg(triggered));
        lbl_pay_feedback_->setStyleSheet("color:#22C55E; font-weight:600;");
    }
}

void BillingPanel::onDeliveryTick() {
    if (paused_) return;
    if (r1_busy_ && bar_rider1_->value() < 95) {
        bar_rider1_->setValue(bar_rider1_->value() + 5);
    }
    if (r2_busy_ && bar_rider2_->value() < 95) {
        bar_rider2_->setValue(bar_rider2_->value() + 5);
    }
}

void BillingPanel::setGlobalPaused(bool paused) {
    paused_ = paused;
}

} // namespace b3::gui
