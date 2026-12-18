#include "qml_bridge.h"
#include "chat_message_model.h"
#include "channel_list_model.h"
#include "channel_lookup.h"
#include "account_list_model.h"
#include "core/models/chat_message.h"
#include "services/live_status_service.h"
#include "services/oauth_login.h"
#include "core/color_utils.h"
#include "database/emote_usage_dao.h"
#include <QClipboard>
#include <QDesktopServices>
#include <QGuiApplication>
#include <QUrl>

QmlBridge* QmlBridge::s_instance = nullptr;

namespace {
// Kick channel emotes are cached under the channel name
QString emoteChannelId(const ConnectionKey& key)
{
    if (key.platform != PlatformType::Kick) return key.channelId;
    const auto* channel = ChannelStore::instance()->channel(ChannelKey(key.platform, key.channelId));
    return channel ? channel->name : key.channelId;
}
}

QmlBridge* QmlBridge::create(QQmlEngine* qmlEngine, QJSEngine* jsEngine)
{
    Q_UNUSED(qmlEngine)
    Q_UNUSED(jsEngine)
    return instance();
}

QmlBridge* QmlBridge::instance()
{
    if (!s_instance) {
        s_instance = new QmlBridge();
    }
    return s_instance;
}

QmlBridge::QmlBridge(QObject* parent)
    : QObject(parent)
    , m_channelListModel(new ChannelListModel(this))
    , m_accountListModel(new AccountListModel(this))
    , m_oauthLogin(new OAuthLogin(this))
    , m_channelLookup(new ChannelLookup(QUrl("https://kick.com/api/v2/channels/"), this))
{
    setupConnections();

    // Set initial tab if available
    if (ChatTabManager::instance()->tabCount() > 0) {
        m_currentTabId = ChatTabManager::instance()->activeTabId();
    }
}

void QmlBridge::setupConnections()
{
    auto* tabManager = ChatTabManager::instance();

    connect(tabManager, &ChatTabManager::tabOpened, this, [this](int) {
        emit tabsChanged();
    });

    connect(tabManager, &ChatTabManager::tabClosed, this, [this](int tabId) {
        // Clean up message model
        if (m_messageModels.contains(tabId)) {
            m_messageModels[tabId]->deleteLater();
            m_messageModels.remove(tabId);
        }
        emit tabsChanged();
    });

    connect(tabManager, &ChatTabManager::activeTabChanged, this, [this](int tabId) {
        m_currentTabId = tabId;
        emit currentTabChanged();
    });

    connect(tabManager, &ChatTabManager::tabMoved, this, [this](int) {
        emit tabsChanged();
    });

    connect(tabManager, &ChatTabManager::messageReceived, this,
            [this](const ConnectionKey& key, const ChatMessage& msg) {
        QVariantMap msgMap = messageToVariant(msg);
        // Find tabs with this connection
        auto tabs = ChatTabManager::instance()->findTabsByConnectionKey(key);
        for (int tabId : tabs) {
            emit messageReceived(tabId, msgMap);
        }
    });

    connect(tabManager, &ChatTabManager::connectionStateChanged, this,
            [this](const ConnectionKey& key, ConnectionState state) {
        QString stateStr;
        switch (state) {
            case ConnectionState::Disconnected: stateStr = "disconnected"; break;
            case ConnectionState::Connecting: stateStr = "connecting"; break;
            case ConnectionState::Connected: stateStr = "connected"; break;
            case ConnectionState::Reconnecting: stateStr = "reconnecting"; break;
            case ConnectionState::Error: stateStr = "error"; break;
        }
        auto tabs = ChatTabManager::instance()->findTabsByConnectionKey(key);
        for (int tabId : tabs) {
            emit connectionStateChanged(tabId, stateStr);
        }
    });

    connect(SettingsManager::instance(), &SettingsManager::settingsChanged, this, &QmlBridge::settingsChanged);

    // Account changes
    connect(AccountManager::instance(), &AccountManager::accountsChanged, this, [this]() {
        m_accountListModel->refresh();
        emit accountsChanged();
    });

    connect(AccountManager::instance(), &AccountManager::activeAccountChanged, this, [this]() {
        m_accountListModel->refresh();
        emit accountsChanged();
    });

    // Login
    connect(m_oauthLogin, &OAuthLogin::browserRequired, this, [](const QUrl& url) {
        QDesktopServices::openUrl(url);
    });
    connect(m_oauthLogin, &OAuthLogin::succeeded, this, &QmlBridge::saveLogin);
    connect(m_oauthLogin, &OAuthLogin::failed, this, &QmlBridge::oauthFailed);

    // Joining channels
    connect(m_channelLookup, &ChannelLookup::failed, this, &QmlBridge::channelJoinFailed);
    connect(m_channelLookup, &ChannelLookup::found, this, [this](const ChannelLookup::Channel& channel) {
        ChannelStore::instance()->addChannel(ChannelKey(channel.platform, channel.id), channel.name,
                                             channel.displayName, channel.profileImageUrl);
        openChannel(platformTypeToString(channel.platform), channel.id);
        emit channelJoined();
    });

    // Channel changes
    connect(ChannelStore::instance(), &ChannelStore::channelAdded, this, [this](const ChannelKey&) {
        m_channelListModel->refresh();
    });
    connect(ChannelStore::instance(), &ChannelStore::channelRemoved, this, [this](const ChannelKey&) {
        m_channelListModel->refresh();
    });
    connect(ChannelStore::instance(), &ChannelStore::channelUpdated, this, [this](const ChannelKey&) {
        m_channelListModel->refresh();
    });

    // Live status updates - refresh tabs to update isLive property
    connect(ChannelStore::instance(), &ChannelStore::liveStatusChanged, this, [this](const ChannelKey&) {
        emit liveChannelsChanged();
        emit tabsChanged();
        m_channelListModel->refresh();
    });

    // Sync
    connect(SyncManager::instance(), &SyncManager::importCompleted, this, &QmlBridge::syncCompleted);
    connect(SyncManager::instance(), &SyncManager::importFailed, this, &QmlBridge::syncFailed);
}

void QmlBridge::setCurrentTabId(int tabId)
{
    if (m_currentTabId != tabId) {
        m_currentTabId = tabId;
        ChatTabManager::instance()->setActiveTab(tabId);
        emit currentTabChanged();
    }
}

int QmlBridge::tabCount() const
{
    return ChatTabManager::instance()->tabCount();
}

QVariantList QmlBridge::tabs() const
{
    QVariantList result;
    const auto& order = ChatTabManager::instance()->tabOrder();
    for (int tabId : order) {
        const ChatTab* tab = ChatTabManager::instance()->tab(tabId);
        if (tab) {
            result.append(tabToVariant(*tab));
        }
    }
    return result;
}

QStringList QmlBridge::liveChannels() const
{
    QStringList result;
    for (const auto& channel : ChannelStore::instance()->channels()) {
        if (channel.isLive)
            result.append(platformTypeToString(channel.key.platform) + ":" + channel.key.channelId);
    }
    return result;
}

QStringList QmlBridge::loggedInPlatforms() const
{
    QStringList result;
    for (const auto platform : {PlatformType::Twitch, PlatformType::Kick}) {
        if (AccountManager::instance()->getActiveAccount(platform).id > 0)
            result.append(platformTypeToString(platform));
    }
    return result;
}

void QmlBridge::setFullscreenMode(bool fullscreen)
{
    if (m_fullscreenMode != fullscreen) {
        m_fullscreenMode = fullscreen;
        emit fullscreenModeChanged();
    }
}

void QmlBridge::setSidebarOpen(bool open)
{
    if (m_sidebarOpen != open) {
        m_sidebarOpen = open;
        emit sidebarOpenChanged();
    }
}

void QmlBridge::openChannel(const QString& platform, const QString& channelId)
{
    auto* tabs = ChatTabManager::instance();
    const ConnectionKey key = parseConnectionKey(platform, channelId, 0);
    const QList<int> open = tabs->findVisibleTabsForConnection(key);
    if (!open.isEmpty()) {
        setCurrentTabId(open.first());
        return;
    }
    const auto* channel = ChannelStore::instance()->channel(ChannelKey(key.platform, channelId));
    if (channel) tabs->openTab(key.platform, channelId, channel->name, 0, channel->profileImageUrl);
}

void QmlBridge::closeTab(int tabId)
{
    ChatTabManager::instance()->closeTab(tabId);
}

void QmlBridge::switchToTab(int tabId)
{
    setCurrentTabId(tabId);
}

void QmlBridge::nextTab()
{
    const auto& order = ChatTabManager::instance()->tabOrder();
    if (order.isEmpty()) return;

    int currentPos = order.indexOf(m_currentTabId);
    int nextPos = (currentPos + 1) % order.size();
    setCurrentTabId(order[nextPos]);
}

void QmlBridge::prevTab()
{
    const auto& order = ChatTabManager::instance()->tabOrder();
    if (order.isEmpty()) return;

    int currentPos = order.indexOf(m_currentTabId);
    int prevPos = (currentPos - 1 + order.size()) % order.size();
    setCurrentTabId(order[prevPos]);
}

void QmlBridge::moveTab(int tabId, int newIndex)
{
    ChatTabManager::instance()->moveTab(tabId, newIndex);
    emit tabsChanged();
}

void QmlBridge::splitPane(int tabId, const QString& nodeId, const QString& direction,
                          const QString& platform, const QString& channelId,
                          const QString& channelName)
{
    QUuid uuid = QUuid::fromString(nodeId);
    SplitDirection dir = (direction == "horizontal") ? SplitDirection::Horizontal : SplitDirection::Vertical;
    ConnectionKey key = parseConnectionKey(platform, channelId, 0);

    ChatTabManager::instance()->addPaneToTab(tabId, key, channelName, uuid, dir, false);
}

void QmlBridge::removePane(int tabId, const QString& nodeId)
{
    QUuid uuid = QUuid::fromString(nodeId);
    ChatTabManager::instance()->removePaneFromTab(tabId, uuid);
}

void QmlBridge::addVideoToPane(int tabId, const QString& nodeId)
{
    // TODO: Implement video pane
    Q_UNUSED(tabId)
    Q_UNUSED(nodeId)
}

void QmlBridge::sendMessage(int tabId, const QString& message)
{
    ChatTab* tab = ChatTabManager::instance()->tab(tabId);
    if (tab) {
        ConnectionKey key = tab->primaryConnectionKey();
        ChatTabManager::instance()->sendMessage(key, message);
        recordEmoteUsage(key, message);
    }
}

void QmlBridge::sendReply(const QString& connectionKey, const QString& messageId, const QString& message)
{
    const ConnectionKey key = ConnectionKey::fromString(connectionKey);
    ChatTabManager::instance()->sendReply(key, message, messageId);
    recordEmoteUsage(key, message);
}

void QmlBridge::copyText(const QString& text)
{
    QGuiApplication::clipboard()->setText(text);
}

void QmlBridge::sendMessageToConnection(const QString& platform, const QString& channelId,
                                         int accountId, const QString& message)
{
    ConnectionKey key = parseConnectionKey(platform, channelId, accountId);
    ChatTabManager::instance()->sendMessage(key, message);
}

QVariantList QmlBridge::getAccounts() const
{
    QVariantList result;
    auto accounts = AccountManager::instance()->getAllAccounts();
    for (const auto& acc : accounts) {
        QVariantMap map;
        map["id"] = acc.id;
        map["platform"] = platformTypeToString(acc.platform);
        map["username"] = acc.username;
        map["displayName"] = acc.displayName;
        map["profileImageUrl"] = acc.profileImageUrl.toString();
        map["isActive"] = acc.isActive;
        result.append(map);
    }
    return result;
}

void QmlBridge::startOAuth(const QString& platform)
{
    m_oauthLogin->start(platformTypeFromString(platform));
}

void QmlBridge::cancelOAuth()
{
    m_oauthLogin->cancel();
}

void QmlBridge::saveLogin(const AccountRecord& login)
{
    auto* manager = AccountManager::instance();
    AccountRecord account = login;
    QList<QColor> colors;
    for (const auto& existing : manager->getAllAccounts()) colors.append(existing.color);
    account.color = ColorUtils::generateDistinctiveColor(colors);

    if (!manager->saveAccount(account)) {
        emit oauthFailed("The account could not be saved.");
        return;
    }
    // Use the account right away: chats on mobile follow the active account
    for (const auto& saved : manager->getAccountsForPlatform(account.platform)) {
        if (saved.userId == account.userId) manager->setActiveAccount(saved.platform, saved.id);
    }
    emit oauthFinished();
}

void QmlBridge::removeAccount(int accountId)
{
    AccountManager::instance()->deleteAccount(accountId);
}

void QmlBridge::joinChannel(const QString& platform, const QString& nameOrUrl)
{
    m_channelLookup->find(nameOrUrl, platformTypeFromString(platform));
}

void QmlBridge::cancelJoin()
{
    m_channelLookup->cancel();
}

void QmlBridge::removeChannel(const QString& platform, const QString& channelId)
{
    ChannelKey key(platformTypeFromString(platform), channelId);
    ChannelStore::instance()->removeChannel(key);
}

bool QmlBridge::importSyncPayload(const QString& qrData)
{
    SyncPayload payload = SyncManager::instance()->parseSyncPayload(qrData.toUtf8());
    if (!payload.isValid()) {
        emit syncFailed("Invalid QR code data");
        return false;
    }
    return SyncManager::instance()->importPayload(payload);
}

int QmlBridge::syncAccountCount() const
{
    return SyncManager::instance()->accountCount();
}

int QmlBridge::syncChannelCount() const
{
    return SyncManager::instance()->channelCount();
}

QVariant QmlBridge::getSetting(const QString& key) const
{
    SettingsManager* settings = SettingsManager::instance();

    if (key == "chatFontSize") return settings->chatFontSize();
    if (key == "emoteSize") return static_cast<int>(settings->emoteSize());
    if (key == "timestampFormat") return static_cast<int>(settings->timestampFormat());
    if (key == "showBadges") return settings->showBadges();
    if (key == "showDeletedMessages") return settings->showDeletedMessages();
    if (key == "messageHistoryLimit") return settings->messageHistoryLimit();
    if (key == "scrollOnNewMessage") return settings->scrollOnNewMessage();
    if (key == "splitLayoutData") return QString::fromUtf8(settings->splitLayoutData());

    return QVariant();
}

void QmlBridge::setSetting(const QString& key, const QVariant& value)
{
    SettingsManager* settings = SettingsManager::instance();

    if (key == "chatFontSize") settings->setChatFontSize(value.toInt());
    else if (key == "emoteSize") settings->setEmoteSize(static_cast<EmoteSize>(value.toInt()));
    else if (key == "timestampFormat") settings->setTimestampFormat(static_cast<TimestampFormat>(value.toInt()));
    else if (key == "showBadges") settings->setShowBadges(value.toBool());
    else if (key == "showDeletedMessages") settings->setShowDeletedMessages(value.toBool());
    else if (key == "messageHistoryLimit") settings->setMessageHistoryLimit(value.toInt());
    else if (key == "scrollOnNewMessage") settings->setScrollOnNewMessage(value.toBool());
    else if (key == "splitLayoutData") settings->setSplitLayoutData(value.toString().toUtf8());
}

ChatMessageModel* QmlBridge::messagesForTab(int tabId)
{
    if (!m_messageModels.contains(tabId)) {
        ChatTab* tab = ChatTabManager::instance()->tab(tabId);
        if (tab) {
            m_messageModels[tabId] = new ChatMessageModel(tab->primaryConnectionKey(), this);
        }
    }
    return m_messageModels.value(tabId, nullptr);
}

ConnectionKey QmlBridge::parseConnectionKey(const QString& platform, const QString& channelId, int accountId) const
{
    ConnectionKey key;
    key.platform = platformTypeFromString(platform);
    key.channelId = channelId;
    key.accountId = accountId;
    return key;
}

QVariantMap QmlBridge::tabToVariant(const ChatTab& tab) const
{
    QVariantMap map;
    map["id"] = tab.dbId;
    map["accountId"] = tab.accountId;
    map["isHidden"] = tab.isHidden;
    map["customName"] = tab.customName;

    // Get channel names for display
    QStringList names = ChatTabManager::instance()->getTabChannelNames(tab.dbId);
    map["displayName"] = names.isEmpty() ? "Unknown" : names.join(" + ");

    // Primary connection info
    ConnectionKey primaryKey = tab.primaryConnectionKey();
    map["platform"] = platformTypeToString(primaryKey.platform);
    map["channelId"] = primaryKey.channelId;

    // Get channel login name (for video API which needs login, not numeric ID)
    ChannelKey chKey(primaryKey.platform, primaryKey.channelId);
    const SidebarChannel* ch = ChannelStore::instance()->channel(chKey);
    map["channelName"] = ch ? ch->name : primaryKey.channelId;
    map["emoteChannelId"] = emoteChannelId(primaryKey);

    // Check if live
    map["isLive"] = ChatTabManager::instance()->isChannelLive(primaryKey);

    // Get split tree structure for UI
    QVariantList panes;
    // TODO: Serialize split tree to QML-friendly format
    map["panes"] = panes;

    return map;
}

QVariantMap QmlBridge::messageToVariant(const ChatMessage& msg) const
{
    QVariantMap map;
    const ChatUser& user = msg.user();

    map["id"] = msg.id();
    map["userId"] = user.id();
    map["username"] = user.username();
    map["displayName"] = user.displayName();
    map["message"] = msg.rawContent();
    map["timestamp"] = msg.timestamp();
    map["usernameColor"] = user.color().name();
    map["isAction"] = (msg.messageType() == MessageType::Action);
    map["isFirstMessage"] = msg.isFirstMessage();
    map["isHighlighted"] = msg.isHighlighted();

    // Badges
    QVariantList badges;
    for (const auto& badge : user.badges()) {
        QVariantMap badgeMap;
        badgeMap["id"] = badge.id;
        badgeMap["name"] = badge.name;
        badgeMap["url"] = badge.imageUrl.toString();
        badges.append(badgeMap);
    }
    map["badges"] = badges;

    // Emotes (extract from fragments)
    QVariantList emotes;
    int pos = 0;
    for (const auto& fragment : msg.fragments()) {
        if (fragment.type == FragmentType::Emote) {
            QVariantMap emoteMap;
            emoteMap["id"] = fragment.emote.id();
            emoteMap["code"] = fragment.emote.code();
            emoteMap["url"] = fragment.emote.bestUrl().toString();
            emoteMap["start"] = pos;
            emoteMap["end"] = pos + fragment.text.length();
            emotes.append(emoteMap);
        }
        pos += fragment.text.length();
    }
    map["emotes"] = emotes;

    return map;
}

// Emote operations
namespace {
QVariantMap emoteToVariant(const Emote& emote)
{
    return {{"id", emote.id()}, {"code", emote.code()}, {"url", emote.bestUrl().toString()},
            {"provider", static_cast<int>(emote.provider())}, {"isAnimated", emote.isAnimated()}};
}

QVariantList emotesToVariant(const QList<Emote>& emotes)
{
    QVariantList result;
    for (const auto& emote : emotes) result.append(emoteToVariant(emote));
    return result;
}
}

QVariantList QmlBridge::getEmotes(const QString& channelId, const QString& category) const
{
    EmoteCache* cache = EmoteCache::instance();
    if (category == "channel") return emotesToVariant(cache->getChannelEmotes(channelId));
    if (category == "all") return emotesToVariant(cache->getAllEmotes(channelId));
    return emotesToVariant(cache->getGlobalEmotes());
}

QVariantList QmlBridge::searchEmotes(const QString& query, const QString& channelId, int limit) const
{
    return emotesToVariant(EmoteCache::instance()->searchEmotes(query, channelId, limit));
}

QVariantList QmlBridge::getRecentEmotes(const QString& channelId, int limit) const
{
    QVariantList result;
    for (const auto& usage : EmoteUsageDao().getRecent(channelId, 0, limit)) {
        // Emotes a channel no longer has are skipped
        const Emote emote = EmoteCache::instance()->findEmote(usage.emoteCode, channelId);
        if (emote.isValid()) result.append(emoteToVariant(emote));
    }
    return result;
}

void QmlBridge::recordEmoteUsage(const ConnectionKey& key, const QString& message)
{
    EmoteUsageDao usage;
    const QString channelId = emoteChannelId(key);
    for (const QString& word : message.split(' ', Qt::SkipEmptyParts)) {
        const Emote emote = EmoteCache::instance()->findEmote(word, channelId);
        // Recent emotes are per channel and shared by all accounts (id 0)
        if (emote.isValid()) usage.recordUsage(emote.code(), emote.id(), emote.provider(), channelId, 0);
    }
}
