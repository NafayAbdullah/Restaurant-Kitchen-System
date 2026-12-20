#include "gui/main_window.h"
#include "common/common_utils.h"
#include "common/constants.h"
#include "common/messages.h"
#include "gui/analytics_panel.h"
#include "gui/billing_panel.h"
#include "gui/dashboard.h"
#include "gui/kitchen_panel.h"
#include "gui/orders_panel.h"
#include "gui/process_monitor.h"

#include <QApplication>
#include <QCloseEvent>
#include <QDateTime>
#include <QFrame>
#include <QHBoxLayout>
#include <QVBoxLayout>
#include <algorithm>
#include <cerrno>
#include <fcntl.h>
#include <signal.h>
#include <sys/wait.h>
#include <unistd.h>

namespace {
int g_sigint_pipe[2] = {-1, -1};

void onGuiSigint(int) {
    if (g_sigint_pipe[1] >= 0) {
        char c = 1;
        ssize_t ignored = write(g_sigint_pipe[1], &c, 1);
        (void)ignored;
    }
}

struct PageMeta {
    const char* nav_label;
    const char* title;
    const char* desc;
};

constexpr PageMeta kPages[7] = {
    {"Dashboard", "Dashboard",
     "Live overview of orders, kitchen stations, delivery riders, and POSIX IPC health"},
    {"Orders", "Orders",
     "Waiter order terminals, menu cache (FIFO / LRU), and 10-slot bounded buffer"},
    {"Kitchen", "Kitchen",
     "Parallel Grill & Salad stations, stove semaphore (2 slots), and FCFS / SJF"},
    {"Billing & Delivery", "Billing & Delivery",
     "Itemized billing, mutex revenue ledger, and SIGUSR1 delivery rider fleet"},
    {"Analytics", "Analytics",
     "Real OS algorithm simulations and killpg() vs kill() timing benchmarks"},
    {"Process Monitor", "Process Monitor",
     "Live PID, PPID, PGID, process states, and waitpid() exit status tracking"},
    {"System Logs", "System Logs",
     "Real-time fork/exec, pipe, FIFO, signal, synchronization, and payment events"}
};

constexpr const char* kNavIcons[7] = {"⊞", "🧾", "🍳", "💳", "📊", "⚙", "📜"};
} // namespace

namespace b3::gui {

MainWindow::MainWindow(const char* argv0, QWidget* parent)
    : QMainWindow(parent), argv0_(QString::fromUtf8(argv0)) {
    setWindowTitle("Restaurant Kitchen System (B3) — Operating Systems Project");
    setMinimumSize(1120, 720);
    resize(1380, 880);

    b3::ignoreSigpipe();
    b3::ensureFifo(b3::FIFO_ORDERS);
    b3::ensureFifo(b3::FIFO_READY);
    b3::ensureFifo(b3::FIFO_PAID);
    b3::ensureFifo(b3::FIFO_CTL);

    if (pipe(g_sigint_pipe) == 0) {
        int fl = fcntl(g_sigint_pipe[1], F_GETFL, 0);
        if (fl >= 0) fcntl(g_sigint_pipe[1], F_SETFL, fl | O_NONBLOCK);
        sigint_notifier_ = new QSocketNotifier(g_sigint_pipe[0], QSocketNotifier::Read, this);
        connect(sigint_notifier_, &QSocketNotifier::activated,
                this, &MainWindow::onSigintPipeReady);
        b3::installSignalHandler(SIGINT, onGuiSigint);
        b3::installSignalHandler(SIGTERM, onGuiSigint);
    }

    auto* central = new QWidget;
    auto* shell_lay = new QHBoxLayout(central);
    shell_lay->setContentsMargins(0, 0, 0, 0);
    shell_lay->setSpacing(0);

    // 1. Left Sidebar
    auto* sidebar = new QFrame;
    sidebar->setObjectName("Sidebar");
    sidebar->setFixedWidth(258);
    auto* side_lay = new QVBoxLayout(sidebar);
    side_lay->setContentsMargins(14, 18, 14, 18);
    side_lay->setSpacing(8);

    auto* brand_box = new QFrame;
    brand_box->setObjectName("SubCard");
    auto* brand_lay = new QVBoxLayout(brand_box);
    brand_lay->setContentsMargins(14, 14, 14, 14);
    brand_lay->setSpacing(4);
    auto* brand_title = new QLabel("Restaurant Kitchen System");
    brand_title->setObjectName("BrandTitle");
    brand_title->setWordWrap(true);
    auto* brand_sub = new QLabel("OS Project B3 • Section V-B");
    brand_sub->setObjectName("BrandSubtitle");
    brand_lay->addWidget(brand_title);
    brand_lay->addWidget(brand_sub);
    side_lay->addWidget(brand_box);
    side_lay->addSpacing(10);

    nav_group_ = new QButtonGroup(this);
    nav_group_->setExclusive(true);

    for (int i = 0; i < 7; ++i) {
        auto* btn = new QPushButton(QString("%1   %2").arg(kNavIcons[i], kPages[i].nav_label));
        btn->setObjectName("NavBtn");
        btn->setCheckable(true);
        btn->setCursor(Qt::PointingHandCursor);
        if (i == 0) btn->setChecked(true);
        nav_group_->addButton(btn, i);
        side_lay->addWidget(btn);
    }
    connect(nav_group_, &QButtonGroup::idClicked, this, &MainWindow::onPageSelected);

    side_lay->addStretch();

    auto* health_box = new QFrame;
    health_box->setObjectName("SubCard");
    auto* health_lay = new QVBoxLayout(health_box);
    health_lay->setContentsMargins(14, 12, 14, 12);
    health_lay->setSpacing(6);
    auto* h_title = new QLabel("Module Coordinators");
    h_title->setObjectName("CardTitle");
    lbl_sidebar_health_ = new QLabel("Orders • Kitchen • Billing\nPOSIX IPC Active");
    lbl_sidebar_health_->setStyleSheet("color:#22C55E; font-size:13px; font-weight:600;");
    health_lay->addWidget(h_title);
    health_lay->addWidget(lbl_sidebar_health_);
    side_lay->addWidget(health_box);

    shell_lay->addWidget(sidebar);

    // 2. Right Content Area (Top Header + Stacked Pages)
    auto* right_col = new QWidget;
    auto* right_lay = new QVBoxLayout(right_col);
    right_lay->setContentsMargins(0, 0, 0, 0);
    right_lay->setSpacing(0);

    // Top Header
    auto* top_bar = new QFrame;
    top_bar->setObjectName("TopBar");
    auto* top_lay = new QHBoxLayout(top_bar);
    top_lay->setContentsMargins(24, 14, 24, 14);
    top_lay->setSpacing(14);

    auto* title_col = new QVBoxLayout;
    title_col->setSpacing(3);
    lbl_page_title_ = new QLabel(kPages[0].title);
    lbl_page_title_->setObjectName("PageTitle");
    lbl_page_desc_ = new QLabel(kPages[0].desc);
    lbl_page_desc_->setObjectName("PageDesc");
    title_col->addWidget(lbl_page_title_);
    title_col->addWidget(lbl_page_desc_);

    lbl_sys_state_ = new QLabel("● RUNNING");
    lbl_sys_state_->setStyleSheet(
        "background-color:#15281E; color:#22C55E; border:1px solid #22C55E; "
        "border-radius:8px; padding:7px 14px; font-weight:700; font-size:14px;");

    lbl_clock_ = new QLabel;
    lbl_clock_->setStyleSheet("color:#CBD5E1; font-weight:600; font-size:14px;");
    onClockTick();

    btn_pause_ = new QPushButton("PAUSE RESTAURANT");
    btn_pause_->setObjectName("PauseBtn");
    btn_pause_->setCursor(Qt::PointingHandCursor);
    btn_resume_ = new QPushButton("RESUME RESTAURANT");
    btn_resume_->setObjectName("ResumeBtn");
    btn_resume_->setCursor(Qt::PointingHandCursor);
    // Display only the relevant action for the current state (initially running -> Pause visible)
    btn_resume_->setVisible(false);

    connect(btn_pause_, &QPushButton::clicked, this, &MainWindow::onPauseRestaurant);
    connect(btn_resume_, &QPushButton::clicked, this, &MainWindow::onResumeRestaurant);

    top_lay->addLayout(title_col, 1);
    top_lay->addWidget(lbl_clock_);
    top_lay->addWidget(lbl_sys_state_);
    top_lay->addWidget(btn_pause_);
    top_lay->addWidget(btn_resume_);
    right_lay->addWidget(top_bar);

    // 7 Stacked Screens
    stack_ = new QStackedWidget;
    dashboard_ = new DashboardPanel;
    orders_panel_ = new OrdersPanel;
    kitchen_panel_ = new KitchenPanel;
    billing_panel_ = new BillingPanel;
    analytics_panel_ = new AnalyticsPanel;
    proc_monitor_ = new ProcessMonitorPanel;
    logs_panel_ = new SystemLogsPanel;

    stack_->addWidget(dashboard_);
    stack_->addWidget(orders_panel_);
    stack_->addWidget(kitchen_panel_);
    stack_->addWidget(billing_panel_);
    stack_->addWidget(analytics_panel_);
    stack_->addWidget(proc_monitor_);
    stack_->addWidget(logs_panel_);
    right_lay->addWidget(stack_, 1);

    shell_lay->addWidget(right_col, 1);
    setCentralWidget(central);

    // Wire GUI actions -> Coordinator pipes
    connect(orders_panel_, &OrdersPanel::submitOrderRequested,
            this, &MainWindow::onSubmitOrder);
    connect(orders_panel_, &OrdersPanel::draftStarted,
            this, &MainWindow::onDraftStarted);
    connect(orders_panel_, &OrdersPanel::cachePolicyChanged,
            this, &MainWindow::onCachePolicyChanged);
    connect(kitchen_panel_, &KitchenPanel::schedulingPolicyChanged,
            this, &MainWindow::onSchedulingPolicyChanged);
    connect(billing_panel_, &BillingPanel::payBillRequested,
            this, &MainWindow::onPayBillRequested);

    clock_timer_ = new QTimer(this);
    connect(clock_timer_, &QTimer::timeout, this, &MainWindow::onClockTick);
    clock_timer_->start(1000);

    // Record main GUI process in Process Monitor
    proc_monitor_->upsertProcess(getpid(), getppid(), getpgrp(),
                                 "restaurant_gui", "GUI", "RUNNING", 0);

    // Launch all 3 module coordinators via fork()+exec()
    launchCoordinator(0, "order_dispatcher");
    launchCoordinator(1, "kitchen_manager");
    launchCoordinator(2, "biller");
}

MainWindow::~MainWindow() {
    shutdownAllModules();
    if (g_sigint_pipe[0] >= 0) ::close(g_sigint_pipe[0]);
    if (g_sigint_pipe[1] >= 0) ::close(g_sigint_pipe[1]);
}

void MainWindow::onPageSelected(int index) {
    if (index < 0 || index >= 7) return;
    stack_->setCurrentIndex(index);
    lbl_page_title_->setText(kPages[index].title);
    lbl_page_desc_->setText(kPages[index].desc);
}

bool MainWindow::launchCoordinator(int idx, const QString& bin_name, const QString& extra_arg) {
    int cmd_pipe[2];
    int tel_pipe[2];
    if (pipe(cmd_pipe) != 0 || pipe(tel_pipe) != 0) {
        return false;
    }

    std::string bin_path = b3::resolveSiblingBinary(argv0_.toUtf8().constData(),
                                                    bin_name.toUtf8().constData());

    pid_t pid = fork();
    if (pid < 0) {
        ::close(cmd_pipe[0]);
        ::close(cmd_pipe[1]);
        ::close(tel_pipe[0]);
        ::close(tel_pipe[1]);
        return false;
    }

    if (pid == 0) {
        ::close(cmd_pipe[1]);
        ::close(tel_pipe[0]);

        std::string tel_str = std::to_string(tel_pipe[1]);
        std::string cmd_str = std::to_string(cmd_pipe[0]);
        if (extra_arg.isEmpty()) {
            char* const argv[] = {
                const_cast<char*>(bin_path.c_str()),
                const_cast<char*>("--telemetry-fd"),
                const_cast<char*>(tel_str.c_str()),
                const_cast<char*>("--cmd-fd"),
                const_cast<char*>(cmd_str.c_str()),
                nullptr
            };
            execv(bin_path.c_str(), argv);
        } else {
            std::string ex = extra_arg.toStdString();
            char* const argv[] = {
                const_cast<char*>(bin_path.c_str()),
                const_cast<char*>("--telemetry-fd"),
                const_cast<char*>(tel_str.c_str()),
                const_cast<char*>("--cmd-fd"),
                const_cast<char*>(cmd_str.c_str()),
                const_cast<char*>(ex.c_str()),
                nullptr
            };
            execv(bin_path.c_str(), argv);
        }
        _exit(127);
    }

    ::close(cmd_pipe[0]);
    ::close(tel_pipe[1]);

    int fl = fcntl(tel_pipe[0], F_GETFL, 0);
    if (fl >= 0) fcntl(tel_pipe[0], F_SETFL, fl | O_NONBLOCK);

    coords_[idx].pid = pid;
    coords_[idx].cmd_write_fd = cmd_pipe[1];
    coords_[idx].telemetry_read_fd = tel_pipe[0];
    coords_[idx].notifier = new QSocketNotifier(tel_pipe[0], QSocketNotifier::Read, this);
    connect(coords_[idx].notifier, &QSocketNotifier::activated,
            this, [this, idx]() { onTelemetryReady(idx); });
    return true;
}

void MainWindow::sendCoordinatorCmd(int idx, const QString& line) {
    if (coords_[idx].cmd_write_fd < 0) return;
    QByteArray data = (line + "\n").toUtf8();
    (void)b3::writeExact(coords_[idx].cmd_write_fd, data.constData(),
                         static_cast<size_t>(data.size()));
}

void MainWindow::onClockTick() {
    lbl_clock_->setText(QDateTime::currentDateTime().toString("ddd dd MMM  HH:mm:ss"));
}

void MainWindow::onTelemetryReady(int module_idx) {
    auto& h = coords_[module_idx];
    char buf[2048];
    while (true) {
        ssize_t n = ::read(h.telemetry_read_fd, buf, sizeof(buf));
        if (n > 0) {
            h.buffer.append(buf, static_cast<int>(n));
            int nl;
            while ((nl = h.buffer.indexOf('\n')) >= 0) {
                QString line = QString::fromUtf8(h.buffer.left(nl)).trimmed();
                h.buffer.remove(0, nl + 1);
                if (!line.isEmpty()) {
                    processTelemetryLine(line);
                }
            }
        } else if (n == 0) {
            if (h.notifier) h.notifier->setEnabled(false);
            break;
        } else {
            if (errno == EAGAIN || errno == EWOULDBLOCK) break;
            if (h.notifier) h.notifier->setEnabled(false);
            break;
        }
    }
}

void MainWindow::processTelemetryLine(const QString& line) {
    const QStringList p = line.split('|');
    if (p.isEmpty()) return;
    const QString& tag = p[0];

    if (tag == "PGID" && p.size() >= 3) {
        if (p[1] == "ORDERS") orders_pgid_ = p[2].toInt();
        else if (p[1] == "KITCHEN") kitchen_pgid_ = p[2].toInt();
        else if (p[1] == "DELIVERY") delivery_pgid_ = p[2].toInt();
    } else if (tag == "PROC" && p.size() >= 8) {
        int pid = p[1].toInt();
        int ppid = p[2].toInt();
        int pgid = p[3].toInt();
        QString name = p[4];
        QString module = p[5];
        QString state = p[6];
        int exit_st = p[7].toInt();
        proc_monitor_->upsertProcess(pid, ppid, pgid, name, module, state, exit_st);

        if (name == "terminal_worker_1") orders_panel_->setTerminalStatus(1, state, pid);
        else if (name == "terminal_worker_2") orders_panel_->setTerminalStatus(2, state, pid);
        else if (name.startsWith("cook_station_")) kitchen_panel_->setStationStatus(name, state, pid);
        updateDashboardCounters();
    } else if (tag == "LOG" && p.size() >= 7) {
        logs_panel_->appendLog(p[1], p[2], p[3], p[4].toInt(), p[5], p[6]);
        dashboard_->appendRecentEvent(p[1], p[2], p[6]);
    } else if (tag == "ORDER" && p.size() >= 8) {
        int oid = p[1].toInt();
        int table = p[2].toInt();
        int term = p[3].toInt();
        bool takeaway = p[4].toInt() != 0;
        int items = p[5].toInt();
        int total_cents = p[6].toInt();
        QString status = p[7];
        all_orders_.insert(oid);
        order_briefs_[oid] = {table, takeaway, total_cents};
        orders_panel_->addOrUpdateOrder(oid, table, term, takeaway, items, total_cents, status);
        dashboard_->upsertRecentOrder(oid, table, takeaway, total_cents, status);
        updateDashboardCounters();
    } else if (tag == "ORDER_STATUS" && p.size() >= 3) {
        int oid = p[1].toInt();
        orders_panel_->updateOrderStatus(oid, p[2]);
        if (p[2] == "SENT_TO_KITCHEN") preparing_orders_.insert(oid);
        if (order_briefs_.count(oid)) {
            const auto& b = order_briefs_[oid];
            dashboard_->upsertRecentOrder(oid, b.table_no, b.takeaway, b.total_cents, p[2]);
        }
        updateDashboardCounters();
    } else if (tag == "ORDER_STATS" && p.size() >= 7) {
        order_slots_free_ = p[2].toInt();
        orders_panel_->setQueueAndCacheStats(p[1].toInt(), p[2].toInt(), p[3].toInt(),
                                             p[4].toInt(), p[5].toInt(), p[6].toDouble());
        updateDashboardCounters();
    } else if (tag == "DRAFT_CLEARED" && p.size() >= 2) {
        orders_panel_->onDraftCleared(p[1].toInt());
    } else if (tag == "KITCHEN_STATS" && p.size() >= 5) {
        stoves_free_ = p[3].toInt();
        kitchen_panel_->setKitchenStats(p[1].toInt(), p[2].toInt(), p[3].toInt(), p[4].toInt());
        updateDashboardCounters();
    } else if (tag == "DISH" && p.size() >= 7) {
        kitchen_panel_->onDishEvent(p[1].toInt(), p[2].toInt(), p[3], p[4], p[5].toInt(), p[6]);
    } else if (tag == "ORDER_READY" && p.size() >= 4) {
        int oid = p[1].toInt();
        preparing_orders_.erase(oid);
        completed_orders_.insert(oid);
        orders_panel_->updateOrderStatus(oid, "READY_FOR_BILLING");
        kitchen_panel_->onOrderReady(oid, p[2].toInt(), p[3].toInt());
        if (order_briefs_.count(oid)) {
            const auto& b = order_briefs_[oid];
            dashboard_->upsertRecentOrder(oid, b.table_no, b.takeaway, b.total_cents, "READY_FOR_BILLING");
        }
        updateDashboardCounters();
    } else if (tag == "BILL" && p.size() >= 9) {
        billing_panel_->onBillCreated(p[1].toInt(), p[2].toInt(), p[3].toInt() != 0,
                                      p[4].toInt(), p[5].toInt(), p[6].toInt(), p[8]);
    } else if (tag == "BILL_PAID" && p.size() >= 3) {
        revenue_cents_ = p[2].toInt();
        billing_panel_->onBillPaid(p[1].toInt(), revenue_cents_);
        dashboard_->setRevenueCents(revenue_cents_);
    } else if (tag == "PAID_ACK" && p.size() >= 5) {
        int oid = p[1].toInt();
        QString ack_st = p[4].toInt() ? "COMPLETED" : "PAID (DELIVERING)";
        orders_panel_->updateOrderStatus(oid, ack_st);
        if (order_briefs_.count(oid)) {
            const auto& b = order_briefs_[oid];
            dashboard_->upsertRecentOrder(oid, b.table_no, b.takeaway, b.total_cents, ack_st);
        }
    } else if (tag == "RIDER" && p.size() >= 6) {
        riders_free_ = p[4].toInt();
        billing_panel_->onRiderUpdate(p[1].toInt(), p[2], p[3].toInt(),
                                      p[4].toInt(), p[5].toInt());
        dashboard_->updateDeliverySummary(p[1].toInt(), p[2], p[3].toInt(), p[5].toInt());
        updateDashboardCounters();
    } else if (tag == "PAUSE_STATE" && p.size() >= 2) {
        paused_ = (p[1] == "PAUSED");
        btn_pause_->setVisible(!paused_);
        btn_resume_->setVisible(paused_);
        lbl_sys_state_->setText(paused_ ? "● PAUSED" : "● RUNNING");
        lbl_sys_state_->setStyleSheet(
            paused_
                ? "background-color:#34171A; color:#EF4444; border:1px solid #EF4444; "
                  "border-radius:8px; padding:7px 14px; font-weight:700; font-size:14px;"
                : "background-color:#15281E; color:#22C55E; border:1px solid #22C55E; "
                  "border-radius:8px; padding:7px 14px; font-weight:700; font-size:14px;");
        lbl_sidebar_health_->setText(
            paused_ ? "Orders • Kitchen • Billing\nWorkers Paused (SIGSTOP)"
                    : "Orders • Kitchen • Billing\nPOSIX IPC Active");
        lbl_sidebar_health_->setStyleSheet(
            paused_ ? "color:#EAB308; font-size:13px; font-weight:600;"
                    : "color:#22C55E; font-size:13px; font-weight:600;");
        dashboard_->setPauseState(paused_);
        orders_panel_->setGlobalPaused(paused_);
        kitchen_panel_->setGlobalPaused(paused_);
        billing_panel_->setGlobalPaused(paused_);
        proc_monitor_->markWorkersPaused(paused_);
    }
}

void MainWindow::updateDashboardCounters() {
    int total = static_cast<int>(all_orders_.size());
    int prep = static_cast<int>(preparing_orders_.size());
    int comp = static_cast<int>(completed_orders_.size());
    int pend = std::max(0, total - prep - comp);
    dashboard_->setOrderCounts(total, pend, prep, comp);

    int term_up = proc_monitor_->countRunningInModule("Orders", "terminal_worker_");
    int st_up = proc_monitor_->countRunningInModule("Kitchen", "cook_station_");
    dashboard_->setActiveResources(term_up, st_up, riders_free_, stoves_free_, order_slots_free_);
}

void MainWindow::sendControlCommand(int action) {
    int fd = open(b3::FIFO_CTL, O_WRONLY | O_NONBLOCK);
    if (fd < 0) {
        logs_panel_->appendLog(QString::fromStdString(b3::formatTimeNow()),
                               "GUI", "CTL_ERROR", getpid(), "WARN",
                               "Could not open /tmp/b3_ctl (Kitchen listener not ready)");
        return;
    }
    b3::ControlCommand cmd{};
    cmd.action = action;
    cmd.orders_pgid = orders_pgid_;
    cmd.kitchen_pgid = kitchen_pgid_;
    cmd.delivery_pgid = delivery_pgid_;
    (void)b3::writeExact(fd, &cmd, sizeof(cmd));
    ::close(fd);
}

void MainWindow::onPauseRestaurant() {
    sendControlCommand(b3::CTL_PAUSE);
}

void MainWindow::onResumeRestaurant() {
    sendControlCommand(b3::CTL_RESUME);
}

void MainWindow::onSubmitOrder(int terminal_id, int table_no, bool takeaway,
                               const QString& items_spec, const QString& address) {
    QString line = QString("SUBMIT|%1|%2|%3|%4|%5")
                       .arg(terminal_id)
                       .arg(table_no)
                       .arg(takeaway ? 1 : 0)
                       .arg(items_spec)
                       .arg(address);
    sendCoordinatorCmd(0, line);
}

void MainWindow::onDraftStarted(int terminal_id) {
    sendCoordinatorCmd(0, QString("DRAFT|%1").arg(terminal_id));
}

void MainWindow::onCachePolicyChanged(const QString& policy) {
    sendCoordinatorCmd(0, QString("POLICY|%1").arg(policy));
}

void MainWindow::onSchedulingPolicyChanged(const QString& policy) {
    sendCoordinatorCmd(1, QString("SCHED|%1").arg(policy));
}

void MainWindow::onPayBillRequested(int order_id) {
    sendCoordinatorCmd(2, QString("PAY|%1").arg(order_id));
}

void MainWindow::onSigintPipeReady() {
    char buf[16];
    ssize_t ignored = ::read(g_sigint_pipe[0], buf, sizeof(buf));
    (void)ignored;
    close();
}

void MainWindow::shutdownAllModules() {
    if (shutting_down_) return;
    shutting_down_ = true;

    if (paused_) {
        sendControlCommand(b3::CTL_RESUME);
    }

    for (int i = 0; i < 3; ++i) {
        if (coords_[i].cmd_write_fd >= 0) {
            sendCoordinatorCmd(i, "SHUTDOWN");
            ::close(coords_[i].cmd_write_fd);
            coords_[i].cmd_write_fd = -1;
        }
    }

    for (int i = 0; i < 3; ++i) {
        if (coords_[i].pid > 0) {
            kill(coords_[i].pid, SIGINT);
        }
    }

    for (int i = 0; i < 3; ++i) {
        if (coords_[i].pid > 0) {
            int st = 0;
            waitpid(coords_[i].pid, &st, 0);
            coords_[i].pid = -1;
        }
        if (coords_[i].telemetry_read_fd >= 0) {
            ::close(coords_[i].telemetry_read_fd);
            coords_[i].telemetry_read_fd = -1;
        }
    }

    b3::unlinkAllFifos();
}

void MainWindow::closeEvent(QCloseEvent* event) {
    shutdownAllModules();
    event->accept();
}

} // namespace b3::gui
