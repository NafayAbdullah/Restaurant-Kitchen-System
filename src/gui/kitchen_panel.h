#pragma once

#include <QComboBox>
#include <QLabel>
#include <QProgressBar>
#include <QStackedWidget>
#include <QTableWidget>
#include <QTimer>
#include <QWidget>
#include <map>

namespace b3::gui {

class KitchenPanel : public QWidget {
    Q_OBJECT
public:
    explicit KitchenPanel(QWidget* parent = nullptr);

    void setStationStatus(const QString& station, const QString& state, int pid);
    void setKitchenStats(int grill_q, int salad_q, int stoves_free, int policy);
    void onDishEvent(int order_id, int dish_seq, const QString& station,
                     const QString& item_name, int cook_time_ms, const QString& status);
    void onOrderReady(int order_id, int table_no, int wait_ms);
    void setGlobalPaused(bool paused);

signals:
    void schedulingPolicyChanged(const QString& policy);

private slots:
    void onProgressTick();
    void onPolicyComboChanged(const QString& policy);

private:
    struct DishRow {
        QTableWidget* table = nullptr;
        int row = 0;
        int cook_time_ms = 1000;
        int elapsed_ms = 0;
        bool done = false;
        QProgressBar* bar = nullptr;
    };

    QLabel* lbl_grill_state_ = nullptr;
    QLabel* lbl_grill_queue_ = nullptr;
    QLabel* lbl_salad_state_ = nullptr;
    QLabel* lbl_salad_queue_ = nullptr;
    QLabel* lbl_stoves_ = nullptr;
    QLabel* lbl_sched_desc_ = nullptr;
    QComboBox* combo_sched_ = nullptr;

    QTableWidget* grill_table_ = nullptr;
    QStackedWidget* grill_stack_ = nullptr;
    QTableWidget* salad_table_ = nullptr;
    QStackedWidget* salad_stack_ = nullptr;
    QTableWidget* completed_dishes_table_ = nullptr;
    QStackedWidget* completed_stack_ = nullptr;
    QTableWidget* ready_table_ = nullptr;
    QStackedWidget* ready_stack_ = nullptr;

    QTimer* progress_timer_ = nullptr;
    bool paused_ = false;
    std::map<std::pair<int, int>, DishRow> active_dishes_;
};

} // namespace b3::gui
