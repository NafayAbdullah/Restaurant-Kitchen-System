#pragma once

#include <QButtonGroup>
#include <QLabel>
#include <QMainWindow>
#include <QPushButton>
#include <QSocketNotifier>
#include <QStackedWidget>
#include <QTimer>
#include <array>
#include <map>
#include <set>
#include <sys/types.h>

namespace b3::gui {

class DashboardPanel;
class OrdersPanel;
class KitchenPanel;
class BillingPanel;
class AnalyticsPanel;
class ProcessMonitorPanel;
class SystemLogsPanel;

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(const char* argv0, QWidget* parent = nullptr);
    ~MainWindow() override;

protected:
    void closeEvent(QCloseEvent* event) override;

private slots:
    void onClockTick();
    void onTelemetryReady(int module_idx);
    void onSigintPipeReady();
    void onPauseRestaurant();
    void onResumeRestaurant();
    void onPageSelected(int index);

    void onSubmitOrder(int terminal_id, int table_no, bool takeaway,
                       const QString& items_spec, const QString& address);
    void onDraftStarted(int terminal_id);
    void onCachePolicyChanged(const QString& policy);
    void onSchedulingPolicyChanged(const QString& policy);
    void onPayBillRequested(int order_id);

private:
    struct CoordinatorHandle {
        pid_t pid = -1;
        int cmd_write_fd = -1;
        int telemetry_read_fd = -1;
        QSocketNotifier* notifier = nullptr;
        QByteArray buffer;
    };

    struct OrderBrief {
        int table_no = 0;
        bool takeaway = false;
        int total_cents = 0;
    };

    bool launchCoordinator(int idx, const QString& bin_name, const QString& extra_arg = "");
    void sendCoordinatorCmd(int idx, const QString& line);
    void sendControlCommand(int action);
    void processTelemetryLine(const QString& line);
    void updateDashboardCounters();
    void shutdownAllModules();

    QString argv0_;
    std::array<CoordinatorHandle, 3> coords_{}; // 0=Orders, 1=Kitchen, 2=Billing
    int orders_pgid_ = 0;
    int kitchen_pgid_ = 0;
    int delivery_pgid_ = 0;
    bool paused_ = false;
    bool shutting_down_ = false;

    // Live dashboard counters
    std::set<int> all_orders_;
    std::set<int> preparing_orders_;
    std::set<int> completed_orders_;
    std::map<int, OrderBrief> order_briefs_;
    int revenue_cents_ = 0;
    int order_slots_free_ = 10;
    int stoves_free_ = 2;
    int riders_free_ = 2;

    QLabel* lbl_page_title_ = nullptr;
    QLabel* lbl_page_desc_ = nullptr;
    QLabel* lbl_sys_state_ = nullptr;
    QLabel* lbl_clock_ = nullptr;
    QLabel* lbl_sidebar_health_ = nullptr;
    QPushButton* btn_pause_ = nullptr;
    QPushButton* btn_resume_ = nullptr;
    QButtonGroup* nav_group_ = nullptr;
    QStackedWidget* stack_ = nullptr;
    QTimer* clock_timer_ = nullptr;
    QSocketNotifier* sigint_notifier_ = nullptr;

    DashboardPanel* dashboard_ = nullptr;
    OrdersPanel* orders_panel_ = nullptr;
    KitchenPanel* kitchen_panel_ = nullptr;
    BillingPanel* billing_panel_ = nullptr;
    AnalyticsPanel* analytics_panel_ = nullptr;
    ProcessMonitorPanel* proc_monitor_ = nullptr;
    SystemLogsPanel* logs_panel_ = nullptr;
};

} // namespace b3::gui
