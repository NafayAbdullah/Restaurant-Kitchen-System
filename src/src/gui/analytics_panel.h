#pragma once

#include "gui/chart_widget.h"
#include <QLabel>
#include <QTableWidget>
#include <QWidget>

namespace b3::gui {

class AnalyticsPanel : public QWidget {
    Q_OBJECT
public:
    explicit AnalyticsPanel(QWidget* parent = nullptr);

public slots:
    void runAllExperiments();

private:
    ChartWidget* chart_cache_ = nullptr;
    ChartWidget* chart_sched_ = nullptr;
    ChartWidget* chart_deadlock_ = nullptr;
    ChartWidget* chart_pause_ = nullptr;
    QTableWidget* summary_table_ = nullptr;
    QLabel* lbl_summary_ = nullptr;
};

} // namespace b3::gui
