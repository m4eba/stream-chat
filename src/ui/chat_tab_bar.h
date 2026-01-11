#ifndef CHAT_TAB_BAR_H
#define CHAT_TAB_BAR_H

#include <QTabBar>
#include <QHash>
#include "core/models/channel.h"
#include "core/models/connection_state.h"

class ChatTabBar : public QTabBar {
    Q_OBJECT

public:
    explicit ChatTabBar(QWidget* parent = nullptr);

    int addTab(const Channel& channel);
    void updateTab(int index, const Channel& channel);
    void updateConnectionState(int index, ConnectionState state);
    void setTabFavorite(int index, bool favorite);

signals:
    void tabCloseRequested(int index);
    void favoriteToggled(int index, bool favorite);

protected:
    void mousePressEvent(QMouseEvent* event) override;
    void contextMenuEvent(QContextMenuEvent* event) override;

private slots:
    void onTabMoved(int from, int to);

private:
    void updateTabText(int index);

    struct TabData {
        Channel channel;
        ConnectionState connectionState = ConnectionState::Disconnected;
        bool isFavorite = false;
    };

    QHash<int, TabData> m_tabData;
};

#endif // CHAT_TAB_BAR_H
