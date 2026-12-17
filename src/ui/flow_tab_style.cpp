#include "flow_tab_bar.h"
#include "services/chat_tab_manager.h"
#include <QHBoxLayout>
#include <QMenu>
#include <QMouseEvent>
#include <QDrag>
#include <QMimeData>
#include <QDataStream>
#include <QApplication>
#include <QCursor>
#include <QPainter>

void FlowTabBar::paintEvent(QPaintEvent* event)
{
    QWidget::paintEvent(event);

    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);

    // Draw drop indicator
    if (m_isDragging && m_dropIndicatorIndex >= 0) {
        int x = 0;
        int top = 0;
        int bottom = height();

        if (m_dropIndicatorIndex < m_tabOrder.size()) {
            int id = m_tabOrder[m_dropIndicatorIndex];
            QWidget* container = m_tabs[id].container;
            QRect rect = container->geometry();
            x = rect.left() - 3;
            top = rect.top();
            bottom = rect.bottom();
        } else if (!m_tabOrder.isEmpty()) {
            int lastId = m_tabOrder.last();
            QWidget* lastContainer = m_tabs[lastId].container;
            QRect rect = lastContainer->geometry();
            x = rect.right() + 3;
            top = rect.top();
            bottom = rect.bottom();
        }

        painter.setPen(QPen(QColor("#9147ff"), 3));
        painter.drawLine(x, top + 2, x, bottom - 2);

        painter.setBrush(QColor("#9147ff"));
        painter.setPen(Qt::NoPen);

        QPolygon topArrow;
        topArrow << QPoint(x - 5, top) << QPoint(x + 5, top) << QPoint(x, top + 6);
        painter.drawPolygon(topArrow);

        QPolygon bottomArrow;
        bottomArrow << QPoint(x - 5, bottom) << QPoint(x + 5, bottom) << QPoint(x, bottom - 6);
        painter.drawPolygon(bottomArrow);
    }
}

void FlowTabBar::updateTabStyle(int dbId)
{
    if (!m_tabs.contains(dbId)) return;

    TabData& tab = m_tabs[dbId];
    bool isSelected = (dbId == m_currentTabId);
    bool isHovered = (dbId == m_hoveredTabId);

    tab.button->setText(getTabText(dbId));
    tab.liveIndicator->setChannel(tab.channel);

    // Dim the account color on other tabs, so it doesn't look like a selection marker
    tab.colorIndicator->setVisible(tab.accountColor.isValid());
    if (tab.accountColor.isValid()) {
        QColor color = tab.accountColor;
        color.setAlpha(isSelected ? 255 : 90);
        tab.colorIndicator->setStyleSheet(
            QString("background-color: rgba(%1, %2, %3, %4);")
                .arg(color.red()).arg(color.green()).arg(color.blue()).arg(color.alpha()));
    }

    bool showCloseButton = isSelected || isHovered;

    QString containerStyle;
    if (isSelected) {
        containerStyle =
            "DraggableTabWidget { "
            "   background-color: #2d2d35; "
            "   border: 1px solid #9147ff; "
            "   border-bottom: 2px solid #9147ff; "
            "   border-radius: 4px 4px 0 0; "
            "}";
    } else if (isHovered) {
        containerStyle =
            "DraggableTabWidget { "
            "   background-color: rgba(255, 255, 255, 0.06); "
            "   border: 1px solid #4d4d55; "
            "   border-bottom: none; "
            "   border-radius: 4px 4px 0 0; "
            "}";
    } else {
        containerStyle =
            "DraggableTabWidget { "
            "   background-color: transparent; "
            "   border: 1px solid transparent; "
            "   border-bottom: none; "
            "   border-radius: 4px 4px 0 0; "
            "}";
    }
    tab.container->setStyleSheet(containerStyle);

    QString buttonStyle;
    if (isSelected) {
        buttonStyle =
            "QPushButton { "
            "   background-color: transparent; "
            "   color: #ffffff; "
            "   border: none; "
            "   padding: 4px 6px; "
            "   font-size: 12px; "
            "   font-weight: 600; "
            "   text-align: left; "
            "}";
    } else {
        buttonStyle =
            "QPushButton { "
            "   background-color: transparent; "
            "   color: #9d9da5; "
            "   border: none; "
            "   padding: 4px 6px; "
            "   font-size: 12px; "
            "   font-weight: 500; "
            "   text-align: left; "
            "}";
    }
    tab.button->setStyleSheet(buttonStyle);

    QString closeStyle;
    if (showCloseButton) {
        closeStyle =
            "QPushButton { "
            "   background-color: transparent; "
            "   color: #7d7d85; "
            "   border: none; "
            "   border-radius: 8px; "
            "   font-size: 12px; "
            "   font-weight: bold; "
            "   padding: 0; "
            "   margin: 0; "
            "} "
            "QPushButton:hover { "
            "   background-color: rgba(255, 255, 255, 0.12); "
            "   color: #efeff1; "
            "}";
    } else {
        closeStyle =
            "QPushButton { "
            "   background-color: transparent; "
            "   color: transparent; "
            "   border: none; "
            "   padding: 0; "
            "   margin: 0; "
            "}";
    }
    tab.closeButton->setStyleSheet(closeStyle);
}

QString FlowTabBar::getTabText(int dbId) const
{
    if (!m_tabs.contains(dbId)) return QString();

    const TabData& tab = m_tabs[dbId];
    QString text = tab.customName.isEmpty() ? tab.channel.displayName() : tab.customName;

    if (tab.connectionState == ConnectionState::Error) {
        text += " !";
    }

    return text;
}

void FlowTabBar::setTabName(int dbId, const QString& name)
{
    if (!m_tabs.contains(dbId)) return;

    m_tabs[dbId].customName = name;
    m_tabs[dbId].autoName = false;
    updateTabStyle(dbId);
}

void FlowTabBar::setAutoTabName(int dbId, const QStringList& channelNames, int maxLength)
{
    if (!m_tabs.contains(dbId)) return;

    // Don't overwrite user-set custom names
    if (!m_tabs[dbId].autoName && !m_tabs[dbId].customName.isEmpty()) return;

    QString newName = channelNames.join(", ");

    if (newName.length() > maxLength) {
        newName = newName.left(maxLength - 3) + "...";
    }

    m_tabs[dbId].customName = newName;
    m_tabs[dbId].autoName = true;
    updateTabStyle(dbId);
}

void FlowTabBar::clearAutoName(int dbId)
{
    if (!m_tabs.contains(dbId)) return;

    if (m_tabs[dbId].autoName) {
        m_tabs[dbId].customName.clear();
        m_tabs[dbId].autoName = false;
        updateTabStyle(dbId);
    }
}

bool FlowTabBar::isAutoName(int dbId) const
{
    if (!m_tabs.contains(dbId)) return false;
    return m_tabs[dbId].autoName;
}

QString FlowTabBar::tabName(int dbId) const
{
    if (!m_tabs.contains(dbId)) return QString();

    const TabData& tab = m_tabs[dbId];
    return tab.customName.isEmpty() ? tab.channel.displayName() : tab.customName;
}
