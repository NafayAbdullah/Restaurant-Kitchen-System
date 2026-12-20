#pragma once

#include <QLabel>
#include <QStackedWidget>
#include <QTableWidget>
#include <QWidget>

namespace b3::gui {

class DashboardPanel : public QWidget {
    Q_OBJECT
public:
    explicit DashboardPanel(QWidget* parent = nullptr);

    void setOrderCounts(int total, int pending, int preparing, int completed);
    void setRevenueCents(int cents);
    void setActiveResources(int terminals_up, int stations_up, int riders_avail,
                            int stoves_free, int order_slots_free);
    void setPauseState(bool paused);
    void upsertRecentOrder(int order_id, int table_no, bool takeaway,
                           int total_cents, const QString& status);
    void updateDeliverySummary(int rider_id, const QString& state, int order_id,
                               int delivered_count);
    void appendRecentEvent(const QString& time, const QString& module, const QString& msg);

private:
    void refreshOperationalCards();

    QLabel* lbl_total_orders_ = nullptr;
    QLabel* lbl_pending_orders_ = nullptr;
    QLabel* lbl_completed_orders_ = nullptr;
    QLabel* lbl_revenue_ = nullptr;
    QLabel* lbl_stations_ = nullptr;
    QLabel* lbl_riders_ = nullptr;

    QLabel* lbl_kitchen_summary_ = nullptr;
    QLabel* lbl_delivery_summary_ = nullptr;
    QLabel* lbl_health_summary_ = nullptr;
    QLabel* lbl_pause_banner_ = nullptr;

    QTableWidget* recent_orders_table_ = nullptr;
    QStackedWidget* recent_orders_stack_ = nullptr;
    QTableWidget* events_table_ = nullptr;
    QStackedWidget* events_stack_ = nullptr;

    int terminals_up_ = 0;
    int stations_up_ = 0;
    int preparing_orders_ = 0;
    int riders_avail_ = 2;
    int stoves_free_ = 2;
    int order_slots_free_ = 10;
    int delivered_count_ = 0;
    bool paused_ = false;
    QString rider1_status_ = "IDLE";
    QString rider2_status_ = "IDLE";
};

} // namespace b3::gui
