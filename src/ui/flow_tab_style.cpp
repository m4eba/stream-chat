#include "flow_tab_bar.h"
#include "services/chat_tab_manager.h"
#include "ui/search/search_style.h"
#include <QHBoxLayout>
#include <QMouseEvent>
#include <QDrag>
#include <QMimeData>
#include <QDataStream>
#include <QApplication>
#include <QCursor>
#include <QPainter>

namespace {
const QString SELECTED_COLOR = "#ffffff";
const QString UNREAD_COLOR = "#d0d0d6";
const QString MENTION_COLOR = "#ffb84d";
const QString IDLE_COLOR = "#9d9da5";
const QString NAME_SEPARATOR = ", ";
const QString ELLIPSIS = "...";
constexpr int NAME_PADDING = 6;
constexpr int SEGMENT_GAP = 4;
}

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
    const bool isQuery = tab.connectionKey.isQuery();
    const bool isFilter = tab.connectionKey.isFilter();
    tab.queryIcon->setVisible(isQuery);
    if (isQuery) tab.queryIcon->setPixmap(QIcon(queryIcon(isFilter)).pixmap(12, 12));
    tab.container->setToolTip(isQuery ? (isFilter ? "Filter: " : "Log search: ") +
                              MessageQuery::fromKey(tab.connectionKey).title() : QString());

    if (isSelected) tab.activity = TabActivity::None;

    bool showCloseButton = isSelected || isHovered;

    const QString nameColor = isSelected ? SELECTED_COLOR
        : tab.activity == TabActivity::Mention ? MENTION_COLOR
        : tab.activity == TabActivity::Messages ? UNREAD_COLOR : IDLE_COLOR;
    tab.button->setStyleSheet(QString(
        "QPushButton { "
        "   background-color: transparent; "
        "   color: %1; "
        "   border: none; "
        "   padding: 4px %2px; "
        "   font-size: 12px; "
        "   font-weight: %3; "
        "   text-align: left; "
        "}").arg(nameColor).arg(NAME_PADDING).arg(isSelected ? 600 : 500));
    updateUnderline(tab, isSelected);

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

void FlowTabBar::updateUnderline(const TabData& tab, bool isSelected)
{
    QList<TabUnderline::Segment> segments;
    auto add = [&](int x, int width, QColor color) {
        if (!color.isValid() || width <= 0) return;
        // Dimmed on other tabs, so it doesn't look like a selection marker
        if (!isSelected) color.setAlpha(90);
        segments.append({NAME_PADDING + x, width, color});
    };

    tab.button->ensurePolished();
    const QFontMetrics metrics = tab.button->fontMetrics();
    const QString name = tab.customName.isEmpty() ? tab.channel.displayName() : tab.customName;

    if (tab.accountColors.size() > 1 && tab.autoNames.size() == tab.accountColors.size()) {
        // Each channel name gets the color of its own account
        const QString fullName = tab.autoNames.join(NAME_SEPARATOR);
        const int visible = name == fullName ? name.size() : name.size() - ELLIPSIS.size();
        int from = 0;
        for (int i = 0; i < tab.autoNames.size(); ++i) {
            const int to = from + tab.autoNames[i].size();
            const int x = metrics.horizontalAdvance(name.left(qMin(from, visible)));
            add(x, metrics.horizontalAdvance(name.left(qMin(to, visible))) - x, tab.accountColors[i]);
            from = to + NAME_SEPARATOR.size();
        }
    } else {
        // The name doesn't tell the chats apart: share the line between the accounts
        QList<QColor> colors;
        for (const auto& color : tab.accountColors)
            if (color.isValid() && !colors.contains(color)) colors.append(color);
        const int width = metrics.horizontalAdvance(name);
        const int count = colors.size();
        for (int i = 0; i < count; ++i) {
            const int x = i * (width + SEGMENT_GAP) / count;
            add(x, (i + 1) * (width + SEGMENT_GAP) / count - SEGMENT_GAP - x, colors[i]);
        }
    }
    tab.underline->setSegments(segments);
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
    m_tabs[dbId].autoNames.clear();
    updateTabStyle(dbId);
}

void FlowTabBar::setAutoTabName(int dbId, const QStringList& channelNames, int maxLength)
{
    if (!m_tabs.contains(dbId)) return;

    // Don't overwrite user-set custom names
    if (m_tabs[dbId].autoNames.isEmpty() && !m_tabs[dbId].customName.isEmpty()) return;

    QString newName = channelNames.join(NAME_SEPARATOR);

    if (newName.length() > maxLength) {
        newName = newName.left(maxLength - ELLIPSIS.size()) + ELLIPSIS;
    }

    m_tabs[dbId].customName = newName;
    m_tabs[dbId].autoNames = channelNames;
    updateTabStyle(dbId);
}

QString FlowTabBar::tabName(int dbId) const
{
    if (!m_tabs.contains(dbId)) return QString();

    const TabData& tab = m_tabs[dbId];
    return tab.customName.isEmpty() ? tab.channel.displayName() : tab.customName;
}
