#pragma once

#include <QColor>
#include <QString>
#include <QWidget>
#include <vector>

namespace b3::gui {

struct ChartSeries {
    QString name;
    QColor color;
    std::vector<double> ys;
};

class ChartWidget : public QWidget {
    Q_OBJECT
public:
    explicit ChartWidget(QWidget* parent = nullptr);

    void setChartData(const QString& title,
                      const QString& x_label,
                      const QString& y_label,
                      const std::vector<double>& xs,
                      const std::vector<ChartSeries>& series);

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    QString title_;
    QString x_label_;
    QString y_label_;
    std::vector<double> xs_;
    std::vector<ChartSeries> series_;
};

} // namespace b3::gui
