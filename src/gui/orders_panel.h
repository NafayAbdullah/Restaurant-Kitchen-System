#pragma once

#include <QCheckBox>
#include <QComboBox>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QStackedWidget>
#include <QTableWidget>
#include <QWidget>
#include <deque>
#include <utility>
#include <vector>

namespace b3::gui {

class OrdersPanel : public QWidget {
    Q_OBJECT
public:
    explicit OrdersPanel(QWidget* parent = nullptr);

    void setTerminalStatus(int terminal_id, const QString& state, int pid);
    void setQueueAndCacheStats(int queue_len, int free_slots, int policy,
                               int hits, int misses, double hit_rate);
    void addOrUpdateOrder(int order_id, int table_no, int terminal_id,
                          bool takeaway, int item_count, int total_cents,
                          const QString& status);
    void updateOrderStatus(int order_id, const QString& status);
    void onDraftCleared(int terminal_id);
    void setGlobalPaused(bool paused);

signals:
    void submitOrderRequested(int terminal_id, int table_no, bool takeaway,
                              const QString& items_spec, const QString& address);
    void draftStarted(int terminal_id);
    void cachePolicyChanged(const QString& policy);

private slots:
    void onAddItemClicked();
    void onSubmitClicked();
    void onBurstFiveClicked();
    void onStartDraftClicked();
    void onClearDraftClicked();

private:
    struct PendingOrderMeta {
        QString items_summary;
        QString customer_details;
    };

    void refreshDraftLabel();
    void showFeedback(const QString& msg, const QString& color_hex);
    QString formatItemsSummary(const std::vector<std::pair<int, int>>& items) const;

    QLabel* lbl_term1_ = nullptr;
    QLabel* lbl_term2_ = nullptr;
    QLabel* lbl_queue_len_ = nullptr;
    QLabel* lbl_cache_hit_ = nullptr;
    QLabel* lbl_draft_info_ = nullptr;
    QLabel* lbl_feedback_ = nullptr;

    QComboBox* combo_terminal_ = nullptr;
    QSpinBox* spin_table_ = nullptr;
    QCheckBox* chk_takeaway_ = nullptr;
    QLineEdit* edit_address_ = nullptr;
    QComboBox* combo_menu_item_ = nullptr;
    QSpinBox* spin_qty_ = nullptr;
    QComboBox* combo_cache_policy_ = nullptr;

    QTableWidget* orders_table_ = nullptr;
    QStackedWidget* orders_stack_ = nullptr;
    std::vector<std::pair<int, int>> draft_items_;
    std::deque<PendingOrderMeta> pending_meta_[2];
};

} // namespace b3::gui
