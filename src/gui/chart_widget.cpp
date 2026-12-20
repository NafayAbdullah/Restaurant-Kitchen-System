#include "gui/chart_widget.h"

#include <QPainter>
#include <QPainterPath>
#include <algorithm>

namespace b3::gui {

ChartWidget::ChartWidget(QWidget* parent) : QWidget(parent) {
    setMinimumHeight(255);
}

void ChartWidget::setChartData(const QString& title,
                               const QString& x_label,
                               const QString& y_label,
                               const std::vector<double>& xs,
                               const std::vector<ChartSeries>& series) {
    title_ = title;
    x_label_ = x_label;
    y_label_ = y_label;
    xs_ = xs;
    series_ = series;
    update();
}

void ChartWidget::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);

    // Card background matching #1E2430 and #2D3545 border
    p.fillRect(rect(), QColor("#1E2430"));
    p.setPen(QColor("#2D3545"));
    p.drawRoundedRect(rect().adjusted(0, 0, -1, -1), 12, 12);

    // Title
    p.setPen(QColor("#F8FAFC"));
    QFont title_font = font();
    title_font.setBold(true);
    title_font.setPointSize(12);
    p.setFont(title_font);
    p.drawText(18, 28, title_);

    // Legend
    QFont small_font = font();
    small_font.setPointSize(10);
    p.setFont(small_font);
    int lx = width() - 20;
    for (int s = static_cast<int>(series_.size()) - 1; s >= 0; --s) {
        int text_w = p.fontMetrics().horizontalAdvance(series_[s].name);
        lx -= text_w;
        p.setPen(QColor("#CBD5E1"));
        p.drawText(lx, 27, series_[s].name);
        lx -= 18;
        p.setBrush(series_[s].color);
        p.setPen(Qt::NoPen);
        p.drawEllipse(lx, 17, 10, 10);
        lx -= 16;
    }

    const int left = 68;
    const int right = width() - 24;
    const int top = 50;
    const int bottom = height() - 46;
    const int plot_w = std::max(10, right - left);
    const int plot_h = std::max(10, bottom - top);

    if (xs_.empty() || series_.empty()) {
        p.setPen(QColor("#9CA3AF"));
        p.drawText(rect(), Qt::AlignCenter, "No experiment data available");
        return;
    }

    double max_y = 0.0;
    for (const auto& s : series_) {
        for (double y : s.ys) {
            max_y = std::max(max_y, y);
        }
    }
    if (max_y <= 0.0) max_y = 1.0;
    max_y *= 1.12;

    // Grid lines and Y ticks
    p.setPen(QPen(QColor("#2D3545"), 1, Qt::DashLine));
    for (int g = 0; g <= 4; ++g) {
        int gy = bottom - (plot_h * g) / 4;
        p.drawLine(left, gy, right, gy);
        double val = (max_y * g) / 4.0;
        p.setPen(QColor("#9CA3AF"));
        QString label = (max_y >= 10.0) ? QString::number(val, 'f', 1)
                                        : QString::number(val, 'f', 3);
        p.drawText(6, gy - 9, left - 14, 18, Qt::AlignRight | Qt::AlignVCenter, label);
        p.setPen(QPen(QColor("#2D3545"), 1, Qt::DashLine));
    }

    // Axes
    p.setPen(QPen(QColor("#475569"), 1.5));
    p.drawLine(left, top, left, bottom);
    p.drawLine(left, bottom, right, bottom);

    const int n = static_cast<int>(xs_.size());
    auto mapX = [&](int idx) -> double {
        if (n <= 1) return left + plot_w / 2.0;
        return left + (plot_w * static_cast<double>(idx)) / (n - 1);
    };
    auto mapY = [&](double y) -> double {
        return bottom - (y / max_y) * plot_h;
    };

    p.setPen(QColor("#CBD5E1"));
    for (int i = 0; i < n; ++i) {
        double px = mapX(i);
        p.drawText(static_cast<int>(px) - 20, bottom + 5, 40, 18,
                   Qt::AlignCenter, QString::number(xs_[i], 'g', 4));
    }

    // Axis labels
    p.setPen(QColor("#F59E0B"));
    p.drawText(left, height() - 22, plot_w, 18, Qt::AlignCenter, x_label_);
    p.save();
    p.translate(16, top + plot_h / 2);
    p.rotate(-90);
    p.drawText(-plot_h / 2, -8, plot_h, 18, Qt::AlignCenter, y_label_);
    p.restore();

    // Plot series lines + markers
    for (const auto& s : series_) {
        if (s.ys.size() != xs_.size()) continue;
        QPainterPath path;
        for (int i = 0; i < n; ++i) {
            QPointF pt(mapX(i), mapY(s.ys[i]));
            if (i == 0) path.moveTo(pt);
            else path.lineTo(pt);
        }
        p.setPen(QPen(s.color, 2.5));
        p.setBrush(Qt::NoBrush);
        p.drawPath(path);

        p.setBrush(s.color);
        for (int i = 0; i < n; ++i) {
            QPointF pt(mapX(i), mapY(s.ys[i]));
            p.drawEllipse(pt, 4.5, 4.5);
        }
    }
}

} // namespace b3::gui
