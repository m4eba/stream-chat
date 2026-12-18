#ifndef QML_BRIDGE_H
#define QML_BRIDGE_H

#include <QObject>
#include <QQmlEngine>
#include <QVariantMap>
#include <QVariantList>
#include "services/chat_connection_manager.h"
#include "services/chat_tab_manager.h"
#include "services/account_manager.h"
#include "services/channel_store.h"
#include "services/settings_manager.h"
#include "services/sync_manager.h"
#include "emotes/emote_cache.h"

class ChatMessageModel;
class ChannelListModel;
class AccountListModel;
class OAuthLogin;

/**
 * Bridge class to expose C++ services to QML.
 * Registered as a singleton context property.
 */
class QmlBridge : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    // Tab properties
    Q_PROPERTY(int currentTabId READ currentTabId WRITE setCurrentTabId NOTIFY currentTabChanged)
    Q_PROPERTY(int tabCount READ tabCount NOTIFY tabsChanged)
    Q_PROPERTY(QVariantList tabs READ tabs NOTIFY tabsChanged)

    // UI state
    Q_PROPERTY(bool fullscreenMode READ fullscreenMode WRITE setFullscreenMode NOTIFY fullscreenModeChanged)
    Q_PROPERTY(bool sidebarOpen READ sidebarOpen WRITE setSidebarOpen NOTIFY sidebarOpenChanged)

public:
    static QmlBridge* create(QQmlEngine* qmlEngine, QJSEngine* jsEngine);
    static QmlBridge* instance();

    // Tab management
    int currentTabId() const { return m_currentTabId; }
    void setCurrentTabId(int tabId);
    int tabCount() const;
    QVariantList tabs() const;

    // UI state
    bool fullscreenMode() const { return m_fullscreenMode; }
    void setFullscreenMode(bool fullscreen);
    bool sidebarOpen() const { return m_sidebarOpen; }
    void setSidebarOpen(bool open);

    // Tab operations
    Q_INVOKABLE void openChannel(const QString& platform, const QString& channelId,
                                  const QString& channelName, int accountId = 0);
    Q_INVOKABLE void closeTab(int tabId);
    Q_INVOKABLE void switchToTab(int tabId);
    Q_INVOKABLE void nextTab();
    Q_INVOKABLE void prevTab();
    Q_INVOKABLE void moveTab(int tabId, int newIndex);

    // Split operations
    Q_INVOKABLE void splitPane(int tabId, const QString& nodeId, const QString& direction,
                                const QString& platform, const QString& channelId,
                                const QString& channelName);
    Q_INVOKABLE void removePane(int tabId, const QString& nodeId);
    Q_INVOKABLE void addVideoToPane(int tabId, const QString& nodeId);

    // Message operations
    Q_INVOKABLE void sendMessage(int tabId, const QString& message);
    Q_INVOKABLE void sendMessageToConnection(const QString& platform, const QString& channelId,
                                              int accountId, const QString& message);

    // Account operations
    Q_INVOKABLE QVariantList getAccounts() const;
    Q_INVOKABLE void startOAuth(const QString& platform);
    Q_INVOKABLE void cancelOAuth();
    Q_INVOKABLE void removeAccount(int accountId);

    // Channel operations
    Q_INVOKABLE QVariantList getChannels() const;
    Q_INVOKABLE void addChannel(const QString& platform, const QString& channelId,
                                 const QString& channelName);
    Q_INVOKABLE void removeChannel(const QString& platform, const QString& channelId);
    Q_INVOKABLE void setChannelFavorite(const QString& platform, const QString& channelId, bool favorite);

    // Sync operations
    Q_INVOKABLE bool importSyncPayload(const QString& qrData);
    Q_INVOKABLE int syncAccountCount() const;
    Q_INVOKABLE int syncChannelCount() const;

    // Settings
    Q_INVOKABLE QVariant getSetting(const QString& key) const;
    Q_INVOKABLE void setSetting(const QString& key, const QVariant& value);

    // Emote operations
    Q_INVOKABLE QVariantList getEmotes(const QString& channelId, const QString& category) const;
    Q_INVOKABLE QVariantList searchEmotes(const QString& query, const QString& channelId, int limit = 50) const;
    Q_INVOKABLE QVariantList getRecentEmotes(int limit = 20) const;
    Q_INVOKABLE void recordEmoteUsage(const QString& emoteCode);

    // Model access
    ChatMessageModel* messagesForTab(int tabId);
    ChannelListModel* channelListModel() { return m_channelListModel; }
    AccountListModel* accountListModel() { return m_accountListModel; }

signals:
    void currentTabChanged();
    void tabsChanged();
    void fullscreenModeChanged();
    void sidebarOpenChanged();
    void messageReceived(int tabId, const QVariantMap& message);
    void connectionStateChanged(int tabId, const QString& state);
    void accountsChanged();
    void channelsChanged();
    void syncCompleted(int accounts, int channels);
    void syncFailed(const QString& error);
    void oauthFinished();
    void oauthFailed(const QString& error);

private:
    explicit QmlBridge(QObject* parent = nullptr);
    void setupConnections();
    void saveLogin(const AccountRecord& account);
    ConnectionKey parseConnectionKey(const QString& platform, const QString& channelId, int accountId) const;
    QVariantMap tabToVariant(const ChatTab& tab) const;
    QVariantMap messageToVariant(const ChatMessage& msg) const;

    static QmlBridge* s_instance;

    int m_currentTabId = -1;
    bool m_fullscreenMode = false;
    bool m_sidebarOpen = false;

    QHash<int, ChatMessageModel*> m_messageModels;
    ChannelListModel* m_channelListModel;
    AccountListModel* m_accountListModel;
    OAuthLogin* m_oauthLogin;
};

#endif // QML_BRIDGE_H
