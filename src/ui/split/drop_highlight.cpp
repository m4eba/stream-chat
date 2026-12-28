#include "drop_highlight.h"

DropHighlight::DropHighlight(const QString& name, QWidget* parent)
    : QWidget(parent)
{
    setObjectName(name);
    setAttribute(Qt::WA_TransparentForMouseEvents);
    setAttribute(Qt::WA_StyledBackground);
    setStyleSheet("background-color: rgba(100, 149, 237, 120); border: 2px solid #6495ed;");
    hide();
}

void DropHighlight::setZone(DropZone zone)
{
    if (zone == m_zone) return;
    m_zone = zone;

    const int w = parentWidget()->width();
    const int h = parentWidget()->height();
    QRect area = parentWidget()->rect();
    if (zone == DropZone::Top) area.setHeight(h / 2);
    if (zone == DropZone::Bottom) area.setTop(h / 2);
    if (zone == DropZone::Left) area.setWidth(w / 2);
    if (zone == DropZone::Right) area.setLeft(w / 2);
    setGeometry(area);
    setVisible(zone != DropZone::None);
    raise();
}
