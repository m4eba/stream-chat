#include "chat_tab_bar.h"
#include <QMouseEvent>
#include <QMenu>

ChatTabBar::ChatTabBar(QWidget* parent)
    : QTabBar(parent)
{
    setMovable(true);
    setTabsClosable(true);
    setExpanding(false);
    setDocumentMode(true);

    connect(this, &QTabBar::tabCloseRequested, this, [this](int index) {
        emit tabCloseRequested(index);
    });

    // Handle tab moves to update our data mapping
    connect(this, &QTabBar::tabMoved, this, &ChatTabBar::onTabMoved);
}

void ChatTabBar::onTabMoved(int from, int to)
{
    // Remap the tab data when tabs are moved
    QHash<int, TabData> newData;

    for (auto it = m_tabData.begin(); it != m_tabData.end(); ++it) {
        int oldIndex = it.key();
        int newIndex = oldIndex;

        if (oldIndex == from) {
            newIndex = to;
        } else if (from < to && oldIndex > from && oldIndex <= to) {
            newIndex = oldIndex - 1;
        } else if (from > to && oldIndex >= to && oldIndex < from) {
            newIndex = oldIndex + 1;
        }

        newData.insert(newIndex, it.value());
    }

    m_tabData = newData;
}

int ChatTabBar::addTab(const Channel& channel)
{
    int index = QTabBar::addTab(channel.displayName());

    TabData data;
    data.channel = channel;
    data.isFavorite = channel.isFavorite();
    m_tabData.insert(index, data);

    updateTabText(index);
    return index;
}

void ChatTabBar::updateTab(int index, const Channel& channel)
{
    if (index < 0 || index >= count()) return;

    if (m_tabData.contains(index)) {
        m_tabData[index].channel = channel;
        m_tabData[index].isFavorite = channel.isFavorite();
    }

    updateTabText(index);
}

void ChatTabBar::updateConnectionState(int index, ConnectionState state)
{
    if (index < 0 || index >= count()) return;

    if (m_tabData.contains(index)) {
        m_tabData[index].connectionState = state;
    }

    updateTabText(index);
}

void ChatTabBar::setTabFavorite(int index, bool favorite)
{
    if (index < 0 || index >= count()) return;

    if (m_tabData.contains(index)) {
        m_tabData[index].isFavorite = favorite;
    }

    updateTabText(index);
}

void ChatTabBar::updateTabText(int index)
{
    if (!m_tabData.contains(index)) return;

    const TabData& data = m_tabData[index];
    QString text = data.channel.displayName();

    // Add live indicator
    if (data.channel.isLive()) {
        text = QString::fromUtf8("\u25CF ") + text; // Red dot
    }

    // Add favorite indicator
    if (data.isFavorite) {
        text = QString::fromUtf8("\u2605 ") + text; // Star
    }

    // Connection state indicator
    switch (data.connectionState) {
        case ConnectionState::Connecting:
        case ConnectionState::Reconnecting:
            text += " ...";
            break;
        case ConnectionState::Error:
            text += " !";
            break;
        default:
            break;
    }

    setTabText(index, text);

    // Set tooltip
    QString tooltip = data.channel.displayName();
    if (data.channel.isLive()) {
        tooltip += QString("\nLive: %1 viewers").arg(data.channel.viewerCount());
        if (!data.channel.gameName().isEmpty()) {
            tooltip += QString("\nPlaying: %1").arg(data.channel.gameName());
        }
    }
    setTabToolTip(index, tooltip);
}

void ChatTabBar::mousePressEvent(QMouseEvent* event)
{
    if (event->button() == Qt::MiddleButton) {
        int index = tabAt(event->pos());
        if (index >= 0) {
            emit tabCloseRequested(index);
            return;
        }
    }

    QTabBar::mousePressEvent(event);
}

void ChatTabBar::contextMenuEvent(QContextMenuEvent* event)
{
    int index = tabAt(event->pos());
    if (index < 0) return;

    QMenu menu(this);

    // Favorite toggle
    bool isFavorite = m_tabData.contains(index) ? m_tabData[index].isFavorite : false;
    QAction* favoriteAction = menu.addAction(isFavorite ? "Remove from Favorites" : "Add to Favorites");
    connect(favoriteAction, &QAction::triggered, this, [this, index, isFavorite]() {
        emit favoriteToggled(index, !isFavorite);
    });

    menu.addSeparator();

    // Close tab
    QAction* closeAction = menu.addAction("Close Tab");
    connect(closeAction, &QAction::triggered, this, [this, index]() {
        emit tabCloseRequested(index);
    });

    // Close other tabs
    if (count() > 1) {
        QAction* closeOthersAction = menu.addAction("Close Other Tabs");
        connect(closeOthersAction, &QAction::triggered, this, [this, index]() {
            for (int i = count() - 1; i >= 0; --i) {
                if (i != index) {
                    emit tabCloseRequested(i);
                }
            }
        });
    }

    menu.exec(event->globalPos());
}
