#include "history_chart.h"
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QToolTip>
#include <algorithm>

namespace {

const QColor SERIES("#338ced");
const QColor HOVERED("#84b9f3");
const QColor GRID("#34343b");
const QColor TITLE("#c9c9d1");
const QColor AXIS_TEXT("#9d9da5");
constexpr int COLUMN_WIDTH = 4;
constexpr int HOVER_DISTANCE = 12;

}  // namespace

HistoryChart::HistoryChart(const QString& title, Style style, QWidget* parent)
    : QWidget(parent)
    , m_title(title)
    , m_style(style)
{
    setStyleSheet("background: transparent;");
    setMouseTracking(true);
    setMinimumHeight(120);
    setAccessibleName(title);
}

void HistoryChart::setSamples(const QList<ModelStats::Sample>& samples)
{
    m_samples = samples;
    m_now = ModelStats::now();
    update();
}

QRectF HistoryChart::plotArea() const
{
    return QRectF(rect()).adjusted(38, 24, -4, -18);
}

double HistoryChart::highest() const
{
    if (m_style == Style::Area) return 1;
    double value = 0;
    for (const auto& sample : m_samples) value = std::max(value, sample.value);
    for (const double end : {1.0, 2.0, 4.0, 6.0, 10.0, 20.0, 40.0, 60.0})
        if (value <= end) return end;
    return value;
}

double HistoryChart::xOf(qint64 time) const
{
    const QRectF plot = plotArea();
    return plot.right() - double(m_now - time) / double(ModelStats::KEPT) * plot.width();
}

QString HistoryChart::textOf(double value) const
{
    if (m_style == Style::Area) return QString::number(qRound(value * 100)) + " %";
    return QString::number(value, 'f', value == qRound(value) ? 0 : 1) + " s";
}

void HistoryChart::paintEvent(QPaintEvent*)
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    const QRectF plot = plotArea();
    const double top = highest();
    const auto yOf = [&](double value) { return plot.bottom() - std::min(value / top, 1.0) * plot.height(); };

    QFont font = painter.font();
    font.setPixelSize(12);
    painter.setFont(font);
    painter.setPen(TITLE);
    painter.drawText(QRectF(0, 0, width(), 18), Qt::AlignLeft | Qt::AlignVCenter, m_title);

    font.setPixelSize(10);
    painter.setFont(font);
    for (const double value : {0.0, top / 2, top}) {
        const double y = qRound(yOf(value)) + 0.5;
        painter.setPen(GRID);
        painter.drawLine(QPointF(plot.left(), y), QPointF(plot.right(), y));
        painter.setPen(AXIS_TEXT);
        painter.drawText(QRectF(0, y - 7, plot.left() - 6, 14), Qt::AlignRight | Qt::AlignVCenter, textOf(value));
    }
    const QRectF times(plot.left(), plot.bottom() + 4, plot.width(), 14);
    painter.drawText(times, Qt::AlignLeft, QString("%1 min ago").arg(ModelStats::KEPT / 60000));
    painter.drawText(times, Qt::AlignRight, "now");
    if (m_samples.isEmpty()) {
        painter.drawText(plot.adjusted(0, plot.height() / 2, 0, 0), Qt::AlignCenter, "Nothing yet");  // Between the lines
        return;
    }

    painter.setClipRect(plot.adjusted(-COLUMN_WIDTH, -1, COLUMN_WIDTH, 0));
    if (m_style == Style::Columns) {
        painter.setPen(Qt::NoPen);
        for (const auto& sample : m_samples) {
            const double height = std::max(2.0, plot.bottom() - yOf(sample.value));
            // Round at the top, the clipping makes it square at the bottom
            const QRectF column(xOf(sample.time) - COLUMN_WIDTH / 2.0, plot.bottom() - height, COLUMN_WIDTH, height + 4);
            painter.setBrush(sample.time == m_hoveredTime ? HOVERED : SERIES);
            painter.drawRoundedRect(column, 2, 2);
        }
        return;
    }

    QPainterPath line(QPointF(xOf(m_samples.first().time), yOf(m_samples.first().value)));
    for (const auto& sample : m_samples) line.lineTo(xOf(sample.time), yOf(sample.value));
    QPainterPath area = line;
    area.lineTo(xOf(m_samples.last().time), plot.bottom());
    area.lineTo(xOf(m_samples.first().time), plot.bottom());
    QColor wash = SERIES;
    wash.setAlphaF(0.15f);
    painter.fillPath(area, wash);
    painter.setPen(QPen(SERIES, 2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    painter.drawPath(line);
    for (const auto& sample : m_samples) {
        if (sample.time != m_hoveredTime) continue;
        const double x = xOf(sample.time);
        painter.setPen(AXIS_TEXT);
        painter.drawLine(QPointF(x, plot.top()), QPointF(x, plot.bottom()));
        painter.setPen(Qt::NoPen);
        painter.setBrush(HOVERED);
        painter.drawEllipse(QPointF(x, yOf(sample.value)), 4, 4);
    }
}

int HistoryChart::sampleAt(double x) const
{
    int nearest = -1;
    double distance = HOVER_DISTANCE;
    for (int i = 0; i < m_samples.size(); ++i) {
        const double other = std::abs(xOf(m_samples[i].time) - x);
        if (other > distance) continue;
        distance = other;
        nearest = i;
    }
    return nearest;
}

void HistoryChart::mouseMoveEvent(QMouseEvent* event)
{
    const int index = sampleAt(event->position().x());
    m_hoveredTime = index < 0 ? -1 : m_samples[index].time;
    update();
    if (index < 0) return QToolTip::hideText();
    const qint64 ago = (m_now - m_hoveredTime) / 1000;
    QToolTip::showText(event->globalPosition().toPoint(),
                       QString("%1, %2:%3 min ago").arg(textOf(m_samples[index].value)).arg(ago / 60)
                           .arg(ago % 60, 2, 10, QChar('0')), this);
}

void HistoryChart::leaveEvent(QEvent*)
{
    m_hoveredTime = -1;
    update();
}
