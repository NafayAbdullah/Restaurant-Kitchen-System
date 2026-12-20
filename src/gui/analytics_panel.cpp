#include "gui/analytics_panel.h"
#include "billing/deadlock_algorithms.h"
#include "billing/pause_benchmark.h"
#include "gui/ui_helpers.h"
#include "kitchen/scheduling.h"
#include "orders/page_replacement.h"

#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QPushButton>
#include <QScrollArea>
#include <QVBoxLayout>

namespace b3::gui {

AnalyticsPanel::AnalyticsPanel(QWidget* parent) : QWidget(parent) {
    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);

    auto* scroll = new QScrollArea;
    scroll->setWidgetResizable(true);
    auto* container = new QWidget;
    auto* root = new QVBoxLayout(container);
    root->setSpacing(16);
    root->setContentsMargins(24, 20, 24, 24);

    auto* top_row = new QHBoxLayout;
    auto* title_box = new QVBoxLayout;
    title_box->setSpacing(4);
    auto* hdr = new QLabel("OS Experiments & Algorithm Comparisons");
    hdr->setObjectName("SectionHeader");
    lbl_summary_ = new QLabel(
        "Computed from live algorithm simulations and clock_gettime(CLOCK_MONOTONIC) benchmarks.");
    lbl_summary_->setObjectName("MutedText");
    title_box->addWidget(hdr);
    title_box->addWidget(lbl_summary_);

    auto* btn_run = new QPushButton("Re-Run All Experiments");
    connect(btn_run, &QPushButton::clicked, this, &AnalyticsPanel::runAllExperiments);
    top_row->addLayout(title_box);
    top_row->addStretch();
    top_row->addWidget(btn_run);
    root->addLayout(top_row);

    auto* grid = new QGridLayout;
    grid->setSpacing(16);
    chart_cache_ = new ChartWidget;
    chart_sched_ = new ChartWidget;
    chart_deadlock_ = new ChartWidget;
    chart_pause_ = new ChartWidget;

    grid->addWidget(chart_cache_, 0, 0);
    grid->addWidget(chart_sched_, 0, 1);
    grid->addWidget(chart_deadlock_, 1, 0);
    grid->addWidget(chart_pause_, 1, 1);
    root->addLayout(grid, 3);

    // Presentation Comparison Table
    auto* table_card = new QFrame;
    table_card->setObjectName("Card");
    auto* table_lay = new QVBoxLayout(table_card);
    table_lay->setContentsMargins(18, 16, 18, 18);
    table_lay->setSpacing(10);
    auto* tbl_hdr = new QLabel("Experiment Summary (Exact Calculated / Measured Values)");
    tbl_hdr->setObjectName("SectionHeader");
    table_lay->addWidget(tbl_hdr);

    summary_table_ = new QTableWidget(4, 5);
    summary_table_->setHorizontalHeaderLabels(
        {"Module / Experiment", "Algorithm A", "Algorithm B", "Sample Point", "Key Observation"});
    summary_table_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    summary_table_->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    summary_table_->horizontalHeader()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    summary_table_->horizontalHeader()->setSectionResizeMode(3, QHeaderView::ResizeToContents);
    summary_table_->horizontalHeader()->setSectionResizeMode(4, QHeaderView::Stretch);
    configureReadableTable(summary_table_);
    summary_table_->setMinimumHeight(200);
    table_lay->addWidget(summary_table_);

    root->addWidget(table_card, 1);

    scroll->setWidget(container);
    outer->addWidget(scroll);

    runAllExperiments();
}

void AnalyticsPanel::runAllExperiments() {
    // 1. Member 1: FIFO vs LRU Page Replacement
    auto cache_res = runPageReplacementExperiment(defaultMenuAccessTrace());
    std::vector<double> c_xs, fifo_ys, lru_ys;
    for (const auto& r : cache_res) {
        c_xs.push_back(r.frames);
        fifo_ys.push_back(r.fifo_faults);
        lru_ys.push_back(r.lru_faults);
    }
    chart_cache_->setChartData(
        "M1: Menu Cache Replacement (FIFO vs LRU)",
        "Cache Frames (2-8)", "Page Faults",
        c_xs,
        {
            {"FIFO Faults", QColor("#F59E0B"), fifo_ys},
            {"LRU Faults", QColor("#22C55E"), lru_ys}
        });

    // 2. Member 2: FCFS vs SJF Scheduling
    auto sched_res = runSchedulingExperiment();
    std::vector<double> s_xs, fcfs_ys, sjf_ys;
    for (const auto& r : sched_res) {
        s_xs.push_back(r.order_count);
        fcfs_ys.push_back(r.fcfs_avg_wait_s);
        sjf_ys.push_back(r.sjf_avg_wait_s);
    }
    chart_sched_->setChartData(
        "M2: Kitchen Scheduling (FCFS vs SJF)",
        "Number of Orders (5-30)", "Avg Wait Time (s)",
        s_xs,
        {
            {"FCFS Wait (s)", QColor("#EF4444"), fcfs_ys},
            {"SJF Wait (s)", QColor("#38BDF8"), sjf_ys}
        });

    // 3. Member 3: Banker's Algorithm vs Deadlock Detection
    auto dl_res = runDeadlockExperiment();
    std::vector<double> d_xs, bank_grant_ys, det_deadlock_ys;
    for (const auto& r : dl_res) {
        d_xs.push_back(r.concurrent_requests);
        bank_grant_ys.push_back(r.bankers_granted);
        det_deadlock_ys.push_back(r.detection_deadlocks);
    }
    chart_deadlock_->setChartData(
        "M3: Delivery Resources (Banker's vs Detection)",
        "Concurrent Requests (2-10)", "Count",
        d_xs,
        {
            {"Banker's Safe Grants", QColor("#22C55E"), bank_grant_ys},
            {"Greedy Deadlocks", QColor("#EF4444"), det_deadlock_ys}
        });

    // 4. Group: Real killpg() vs kill() loop timing
    auto pause_res = runPauseBenchmark();
    std::vector<double> p_xs, killpg_ys, loop_ys;
    for (const auto& r : pause_res) {
        p_xs.push_back(r.process_count);
        killpg_ys.push_back(r.killpg_ms);
        loop_ys.push_back(r.loop_kill_ms);
    }
    chart_pause_->setChartData(
        "Group: Pause Speed (killpg vs kill loop)",
        "Worker Processes (2-16)", "Time (ms)",
        p_xs,
        {
            {"killpg() ms", QColor("#F59E0B"), killpg_ys},
            {"kill() loop ms", QColor("#A855F7"), loop_ys}
        });

    // Populate summary comparison table from actual results
    auto setRow = [&](int row, const QString& exp, const QString& a, const QString& b,
                      const QString& sample, const QString& obs) {
        summary_table_->setItem(row, 0, new QTableWidgetItem(exp));
        summary_table_->setItem(row, 1, new QTableWidgetItem(a));
        summary_table_->setItem(row, 2, new QTableWidgetItem(b));
        summary_table_->setItem(row, 3, new QTableWidgetItem(sample));
        summary_table_->setItem(row, 4, new QTableWidgetItem(obs));
    };

    if (cache_res.size() >= 3) {
        const auto& c4 = cache_res[2];
        setRow(0, "M1: Page Replacement",
               QString("FIFO: %1 faults").arg(c4.fifo_faults),
               QString("LRU: %1 faults").arg(c4.lru_faults),
               "4 cache frames",
               "LRU retains frequently ordered dishes, reducing page faults.");
    }
    if (!sched_res.empty()) {
        const auto& s_last = sched_res.back();
        setRow(1, "M2: Dish Scheduling",
               QString("FCFS: %1 s").arg(QString::number(s_last.fcfs_avg_wait_s, 'f', 2)),
               QString("SJF: %1 s").arg(QString::number(s_last.sjf_avg_wait_s, 'f', 2)),
               QString("%1 orders").arg(s_last.order_count),
               "SJF lowers average waiting time by serving short dishes first.");
    }
    if (!dl_res.empty()) {
        const auto& d_last = dl_res.back();
        setRow(2, "M3: Deadlock Handling",
               QString("Banker's: %1 deadlocks").arg(d_last.bankers_deadlocks),
               QString("Detection: %1 deadlocked").arg(d_last.detection_deadlocks),
               QString("%1 requests").arg(d_last.concurrent_requests),
               "Banker's prevents unsafe allocations; Detection flags blocked riders.");
    }
    if (!pause_res.empty()) {
        const auto& p_last = pause_res.back();
        setRow(3, "Group: Process Pause",
               QString("killpg: %1 ms").arg(QString::number(p_last.killpg_ms, 'f', 4)),
               QString("kill loop: %1 ms").arg(QString::number(p_last.loop_kill_ms, 'f', 4)),
               QString("%1 processes").arg(p_last.process_count),
               "killpg() pauses the entire worker group in a single syscall.");
    }

    lbl_summary_->setText(
        "All 4 experiments and summary metrics updated from actual simulations and clock_gettime(CLOCK_MONOTONIC).");
}

} // namespace b3::gui
