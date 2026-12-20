#ifndef HISTORY_CHART_H
#define HISTORY_CHART_H

#include <QWidget>
#include "local_models/model_stats.h"

// Measurements of the last minutes. The right edge is now
class HistoryChart : public QWidget {
public:
    enum class Style {
        Columns,  // One for each measurement, in seconds
        Area      // A share that changes all the time
    };

    HistoryChart(const QString& title, Style style, QWidget* parent = nullptr);

    void setSamples(const QList<ModelStats::Sample>& samples);
    QSize sizeHint() const override { return {320, 120}; }

protected:
    void paintEvent(QPaintEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void leaveEvent(QEvent* event) override;

private:
    QRectF plotArea() const;
    double highest() const;  // End of the vertical axis
    double xOf(qint64 time) const;
    QString textOf(double value) const;
    int sampleAt(double x) const;  // -1 if there is none nearby

    const QString m_title;
    const Style m_style;
    QList<ModelStats::Sample> m_samples;
    qint64 m_now = 0;
    qint64 m_hoveredTime = -1;  // Of the sample under the mouse
};

#endif // HISTORY_CHART_H
