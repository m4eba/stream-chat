#ifndef MAIN_WINDOW_H
#define MAIN_WINDOW_H

#include <QMainWindow>
#include <QSplitter>
#include <QNetworkAccessManager>
#include "channel_sidebar.h"
#include "tab_chat_widget.h"
#include "core/models/connection_state.h"
#include "services/chat_connection_manager.h"  // For ConnectionKey

class PlayerCellWidget;

class MainWindow : public QMainWindow {
    Q_OBJECT

public:
    explicit MainWindow(QWidget* parent = nullptr);
    ~MainWindow();

protected:
    void closeEvent(QCloseEvent* event) override;

private slots:
    void onTabOpened(int dbId);
    void onTabClosed(int dbId);
    void onTabMoved(int dbId);
    void onTabUpdated(int dbId);
    void onActiveTabChanged(int dbId);

    void onConnectionStateChanged(const ConnectionKey& key, ConnectionState state);
    void onChannelInfoUpdated(int dbId, const ConnectionKey& key, const QUrl& profileImageUrl, bool isLive, int viewerCount);

    void onChannelSelected(int dbId);
    void onAddChannelClicked();
    void onSettingsClicked();

    void onTabCloseRequested(int dbId);
    void onTabHideRequested(int dbId);
    void onTabHidden(int dbId);
    void onTabShown(int dbId);
    void onFavoriteToggled(int dbId, bool favorite);
    void onCurrentTabChanged(int dbId);

private:
    void setupUi();
    void setupConnections();
    void loadWindowState();
    void saveWindowState();
    void applyTheme();

    void lookupTwitchUserAndOpenTab(const QString& channelName, PlatformType platform, int accountId);
    void lookupKickUserAndOpenTab(const QString& channelName, PlatformType platform, int accountId);

    // main_window_vods.cpp
    void connectVodChats();
    // Opens the chat of the VOD, or brings it to the front, without interrupting its player
    void showVodChat(PlayerCellWidget* player, const ViewKey& chat);

    QSplitter* m_splitter;
    ChannelSidebar* m_sidebar;
    TabChatWidget* m_tabChatWidget;

    QNetworkAccessManager* m_networkManager;

};

#endif // MAIN_WINDOW_H
