#pragma once

#include <QComboBox>
#include <QLabel>
#include <QStackedWidget>
#include <QTableWidget>
#include <QWidget>

namespace b3::gui {

class ProcessMonitorPanel : public QWidget {
    Q_OBJECT
public:
    explicit ProcessMonitorPanel(QWidget* parent = nullptr);

    void upsertProcess(int pid, int ppid, int pgid,
                       const QString& name, const QString& module,
                       const QString& state, int exit_status);
    void markWorkersPaused(bool paused);
    int countRunningInModule(const QString& module_prefix, const QString& name_prefix) const;

private:
    void refreshCounts();

    QLabel* lbl_total_ = nullptr;
    QLabel* lbl_running_ = nullptr;
    QLabel* lbl_paused_ = nullptr;
    QLabel* lbl_down_ = nullptr;
    QTableWidget* proc_table_ = nullptr;
    QStackedWidget* proc_stack_ = nullptr;
};

class SystemLogsPanel : public QWidget {
    Q_OBJECT
public:
    explicit SystemLogsPanel(QWidget* parent = nullptr);

    void appendLog(const QString& timestamp, const QString& module,
                   const QString& event, int pid,
                   const QString& severity, const QString& message);

private slots:
    void onFilterChanged(const QString& severity);
    void onClearClicked();

private:
    QComboBox* combo_severity_ = nullptr;
    QTableWidget* logs_table_ = nullptr;
    QStackedWidget* logs_stack_ = nullptr;
};

} // namespace b3::gui
