#ifndef MAIN_WINDOW_H
#define MAIN_WINDOW_H

#include <QMainWindow>
#include <QStackedWidget>
#include <QSplitter>
#include <QHash>
#include <QNetworkAccessManager>
#include "channel_sidebar.h"
#include "flow_tab_bar.h"
#include "chat_widget.h"
#include "split/split_container.h"
#include "core/models/chat_message.h"
#include "core/models/chat_event.h"
#include "core/models/connection_state.h"
#include "services/chat_connection_manager.h"  // For ConnectionKey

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

    void onMessageReceived(int dbId, const ConnectionKey& key, const ChatMessage& message);
    void onEventReceived(int dbId, const ConnectionKey& key, ChatEventPtr event);
    void onConnectionStateChanged(int dbId, const ConnectionKey& key, ConnectionState state);
    void onMessagesUpdated(int dbId, const ConnectionKey& key);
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

    void onMessageSent(const QString& message);
    void onReplySent(const QString& message, const QString& replyToId);

private:
    void setupUi();
    void setupConnections();
    void loadWindowState();
    void saveWindowState();
    void loadSplitLayout();
    void saveSplitLayout();
    void applyTheme();
    void createChatWidget(int dbId);

    void lookupTwitchUserAndOpenTab(const QString& channelName, PlatformType platform, int accountId);
    void lookupKickUserAndOpenTab(const QString& channelName, PlatformType platform, int accountId);

    QSplitter* m_splitter;
    ChannelSidebar* m_sidebar;
    QWidget* m_chatArea;
    FlowTabBar* m_tabBar;
    SplitContainer* m_splitContainer;
    QWidget* m_emptyState;

    QHash<int, ChatWidget*> m_chatWidgets;
    QNetworkAccessManager* m_networkManager;

    static const QString PROXY_URL;
};

#endif // MAIN_WINDOW_H
