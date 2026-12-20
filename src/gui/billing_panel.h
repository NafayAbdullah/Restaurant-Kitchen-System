#pragma once

#include <QCheckBox>
#include <QLabel>
#include <QProgressBar>
#include <QStackedWidget>
#include <QTableWidget>
#include <QTimer>
#include <QWidget>

namespace b3::gui {

class BillingPanel : public QWidget {
    Q_OBJECT
public:
    explicit BillingPanel(QWidget* parent = nullptr);

    void onBillCreated(int order_id, int table_no, bool takeaway,
                       int subtotal_cents, int tax_cents, int total_cents,
                       const QString& address);
    void onBillPaid(int order_id, int total_revenue_cents);
    void onRiderUpdate(int rider_id, const QString& state, int order_id,
                       int avail_riders, int delivered_count);
    void setGlobalPaused(bool paused);

signals:
    void payBillRequested(int order_id);

private slots:
    void onPaySelectedClicked();
    void onPayAllClicked();
    void onDeliveryTick();

private:
    int findBillRow(int order_id) const;

    QLabel* lbl_revenue_ = nullptr;
    QLabel* lbl_open_bills_ = nullptr;
    QLabel* lbl_riders_avail_ = nullptr;
    QLabel* lbl_delivered_ = nullptr;
    QLabel* lbl_rider1_ = nullptr;
    QLabel* lbl_rider2_ = nullptr;
    QLabel* lbl_pay_feedback_ = nullptr;

    QProgressBar* bar_rider1_ = nullptr;
    QProgressBar* bar_rider2_ = nullptr;
    QCheckBox* chk_auto_pay_ = nullptr;
    QTableWidget* bills_table_ = nullptr;
    QStackedWidget* bills_stack_ = nullptr;
    QTimer* delivery_timer_ = nullptr;

    bool paused_ = false;
    bool r1_busy_ = false;
    bool r2_busy_ = false;
    int r1_order_id_ = 0;
    int r2_order_id_ = 0;
    int open_bills_count_ = 0;
};

} // namespace b3::gui
