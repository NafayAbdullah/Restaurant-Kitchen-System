#include "gui/process_monitor.h"

#include <QColor>
#include <QFrame>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QPushButton>
#include <QVBoxLayout>

namespace b3::gui {

namespace {
QFrame* makeProcStatCard(const QString& title, const QString& init_val,
                         const QString& color, QLabel** out_val) {
    auto* card = new QFrame;
    card->setObjectName("Card");
    auto* lay = new QVBoxLayout(card);
    lay->setContentsMargins(14, 10, 14, 10);
    lay->setSpacing(4);
    auto* t = new QLabel(title);
    t->setObjectName("CardTitle");
    auto* v = new QLabel(init_val);
    v->setStyleSheet(QString("font-size:20px; font-weight:700; color:%1;").arg(color));
    lay->addWidget(t);
    lay->addWidget(v);
    *out_val = v;
    return card;
}
} // namespace

ProcessMonitorPanel::ProcessMonitorPanel(QWidget* parent) : QWidget(parent) {
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(18, 16, 18, 16);
    root->setSpacing(12);

    auto* summary_row = new QHBoxLayout;
    summary_row->setSpacing(12);
    summary_row->addWidget(makeProcStatCard("Tracked Processes", "0", "#F8FAFC", &lbl_total_), 1);
    summary_row->addWidget(makeProcStatCard("Running", "0", "#22C55E", &lbl_running_), 1);
    summary_row->addWidget(makeProcStatCard("Paused (SIGSTOP)", "0", "#EAB308", &lbl_paused_), 1);
    summary_row->addWidget(makeProcStatCard("Terminated / Reaped", "0", "#EF4444", &lbl_down_), 1);
    root->addLayout(summary_row);

    auto* table_card = new QFrame;
    table_card->setObjectName("Card");
    auto* table_lay = new QVBoxLayout(table_card);
    table_lay->setContentsMargins(14, 12, 14, 14);
    table_lay->setSpacing(8);

    auto* hdr = new QLabel("Live OS Process Table (Coordinators & Fork+Exec Workers)");
    hdr->setObjectName("SectionHeader");
    table_lay->addWidget(hdr);

    proc_table_ = new QTableWidget(0, 8);
    proc_table_->setHorizontalHeaderLabels(
        {"PID", "PPID", "PGID", "Process Name", "Module", "State", "Exit Status", "Availability"});
    proc_table_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    proc_table_->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    proc_table_->horizontalHeader()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    proc_table_->horizontalHeader()->setSectionResizeMode(3, QHeaderView::Stretch);
    proc_table_->horizontalHeader()->setSectionResizeMode(4, QHeaderView::ResizeToContents);
    proc_table_->horizontalHeader()->setSectionResizeMode(5, QHeaderView::ResizeToContents);
    proc_table_->horizontalHeader()->setSectionResizeMode(6, QHeaderView::ResizeToContents);
    proc_table_->horizontalHeader()->setSectionResizeMode(7, QHeaderView::Stretch);
    proc_table_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    proc_table_->setAlternatingRowColors(true);
    proc_table_->verticalHeader()->setVisible(false);
    table_lay->addWidget(proc_table_, 1);

    root->addWidget(table_card, 1);
}

void ProcessMonitorPanel::upsertProcess(int pid, int ppid, int pgid,
                                        const QString& name, const QString& module,
                                        const QString& state, int exit_status) {
    int target_row = -1;
    for (int r = 0; r < proc_table_->rowCount(); ++r) {
        if (proc_table_->item(r, 0)->text().toInt() == pid) {
            target_row = r;
            break;
        }
    }
    if (target_row < 0) {
        target_row = proc_table_->rowCount();
        proc_table_->insertRow(target_row);
    }

    QString avail = (state == "RUNNING") ? "Available"
                  : (state == "PAUSED")  ? "Stopped (SIGSTOP)"
                                         : "Terminated (Reaped)";

    proc_table_->setItem(target_row, 0, new QTableWidgetItem(QString::number(pid)));
    proc_table_->setItem(target_row, 1, new QTableWidgetItem(QString::number(ppid)));
    proc_table_->setItem(target_row, 2, new QTableWidgetItem(QString::number(pgid)));
    proc_table_->setItem(target_row, 3, new QTableWidgetItem(name));
    proc_table_->setItem(target_row, 4, new QTableWidgetItem(module));

    auto* state_item = new QTableWidgetItem(state);
    if (state == "RUNNING") state_item->setForeground(QColor("#22C55E"));
    else if (state == "PAUSED") state_item->setForeground(QColor("#EAB308"));
    else state_item->setForeground(QColor("#EF4444"));
    proc_table_->setItem(target_row, 5, state_item);

    proc_table_->setItem(target_row, 6, new QTableWidgetItem(QString::number(exit_status)));
    proc_table_->setItem(target_row, 7, new QTableWidgetItem(avail));

    refreshCounts();
}

void ProcessMonitorPanel::markWorkersPaused(bool paused) {
    for (int r = 0; r < proc_table_->rowCount(); ++r) {
        QString name = proc_table_->item(r, 3)->text();
        if (name.startsWith("terminal_worker") ||
            name.startsWith("cook_station") ||
            name.startsWith("delivery_rider")) {
            QString cur = proc_table_->item(r, 5)->text();
            if (cur == "DOWN") continue;
            QString next_state = paused ? "PAUSED" : "RUNNING";
            proc_table_->item(r, 5)->setText(next_state);
            proc_table_->item(r, 5)->setForeground(paused ? QColor("#EAB308") : QColor("#22C55E"));
            proc_table_->item(r, 7)->setText(paused ? "Stopped (SIGSTOP)" : "Available");
        }
    }
    refreshCounts();
}

void ProcessMonitorPanel::refreshCounts() {
    int total = proc_table_->rowCount();
    int running = 0;
    int paused = 0;
    int down = 0;
    for (int r = 0; r < total; ++r) {
        QString st = proc_table_->item(r, 5)->text();
        if (st == "RUNNING") ++running;
        else if (st == "PAUSED") ++paused;
        else ++down;
    }
    lbl_total_->setText(QString::number(total));
    lbl_running_->setText(QString::number(running));
    lbl_paused_->setText(QString::number(paused));
    lbl_down_->setText(QString::number(down));
}

int ProcessMonitorPanel::countRunningInModule(const QString& module_prefix,
                                              const QString& name_prefix) const {
    int count = 0;
    for (int r = 0; r < proc_table_->rowCount(); ++r) {
        if (proc_table_->item(r, 4)->text() == module_prefix &&
            proc_table_->item(r, 3)->text().startsWith(name_prefix) &&
            proc_table_->item(r, 5)->text() != "DOWN") {
            ++count;
        }
    }
    return count;
}

SystemLogsPanel::SystemLogsPanel(QWidget* parent) : QWidget(parent) {
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(18, 16, 18, 16);
    root->setSpacing(12);

    auto* table_card = new QFrame;
    table_card->setObjectName("Card");
    auto* table_lay = new QVBoxLayout(table_card);
    table_lay->setContentsMargins(14, 12, 14, 14);
    table_lay->setSpacing(10);

    auto* top_row = new QHBoxLayout;
    auto* hdr = new QLabel("System Event Logs (Fork/Exec, IPC, Signals, Sync, Scheduling, Billing)");
    hdr->setObjectName("SectionHeader");

    combo_severity_ = new QComboBox;
    combo_severity_->addItems({"ALL", "INFO", "WARN", "ERROR"});
    auto* btn_clear = new QPushButton("Clear View");
    btn_clear->setObjectName("SecondaryBtn");

    connect(combo_severity_, &QComboBox::currentTextChanged,
            this, &SystemLogsPanel::onFilterChanged);
    connect(btn_clear, &QPushButton::clicked,
            this, &SystemLogsPanel::onClearClicked);

    top_row->addWidget(hdr);
    top_row->addStretch();
    top_row->addWidget(new QLabel("Severity:"));
    top_row->addWidget(combo_severity_);
    top_row->addWidget(btn_clear);
    table_lay->addLayout(top_row);

    logs_table_ = new QTableWidget(0, 6);
    logs_table_->setHorizontalHeaderLabels(
        {"Timestamp", "Module", "Event", "PID", "Severity", "Message"});
    logs_table_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    logs_table_->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    logs_table_->horizontalHeader()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    logs_table_->horizontalHeader()->setSectionResizeMode(3, QHeaderView::ResizeToContents);
    logs_table_->horizontalHeader()->setSectionResizeMode(4, QHeaderView::ResizeToContents);
    logs_table_->horizontalHeader()->setSectionResizeMode(5, QHeaderView::Stretch);
    logs_table_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    logs_table_->setAlternatingRowColors(true);
    logs_table_->verticalHeader()->setVisible(false);
    table_lay->addWidget(logs_table_, 1);

    root->addWidget(table_card, 1);
}

void SystemLogsPanel::appendLog(const QString& timestamp, const QString& module,
                                const QString& event, int pid,
                                const QString& severity, const QString& message) {
    logs_table_->insertRow(0);
    logs_table_->setItem(0, 0, new QTableWidgetItem(timestamp));
    logs_table_->setItem(0, 1, new QTableWidgetItem(module));
    logs_table_->setItem(0, 2, new QTableWidgetItem(event));
    logs_table_->setItem(0, 3, new QTableWidgetItem(QString::number(pid)));

    auto* sev_item = new QTableWidgetItem(severity);
    if (severity == "ERROR") {
        sev_item->setForeground(QColor("#EF4444"));
        sev_item->setBackground(QColor("#2E161A"));
    } else if (severity == "WARN") {
        sev_item->setForeground(QColor("#EAB308"));
        sev_item->setBackground(QColor("#2B2414"));
    } else {
        sev_item->setForeground(QColor("#22C55E"));
        sev_item->setBackground(QColor("#14281D"));
    }
    logs_table_->setItem(0, 4, sev_item);

    logs_table_->setItem(0, 5, new QTableWidgetItem(message));

    QString filter = combo_severity_->currentText();
    if (filter != "ALL" && severity != filter) {
        logs_table_->setRowHidden(0, true);
    }

    while (logs_table_->rowCount() > 300) {
        logs_table_->removeRow(logs_table_->rowCount() - 1);
    }
}

void SystemLogsPanel::onFilterChanged(const QString& severity) {
    for (int r = 0; r < logs_table_->rowCount(); ++r) {
        QString row_sev = logs_table_->item(r, 4)->text();
        bool hide = (severity != "ALL" && row_sev != severity);
        logs_table_->setRowHidden(r, hide);
    }
}

void SystemLogsPanel::onClearClicked() {
    logs_table_->setRowCount(0);
}

} // namespace b3::gui
