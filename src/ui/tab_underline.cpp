#include "tab_underline.h"
#include <QPainter>

TabUnderline::TabUnderline(QWidget* parent)
    : QWidget(parent)
{
    setFixedHeight(2);
}

void TabUnderline::setSegments(const QList<Segment>& segments)
{
    if (m_segments == segments) return;
    m_segments = segments;
    update();
}

void TabUnderline::paintEvent(QPaintEvent*)
{
    QPainter painter(this);
    for (const auto& segment : m_segments)
        painter.fillRect(segment.x, 0, segment.width, height(), segment.color);
}
