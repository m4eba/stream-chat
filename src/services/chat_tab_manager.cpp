#include "chat_tab_manager.h"
#include "chat_connection_manager.h"
#include "account_manager.h"
#include "channel_store.h"
#include "core/logging.h"
#include "core/models/channel_key.h"
#include "settings_manager.h"
#include "database/account_dao.h"
#include "emotes/twemoji.h"
#include <QRegularExpression>

// ChatTab helper method implementations
QList<ConnectionKey> ChatTab::connectionKeys() const
{
    QList<ConnectionKey> keys;
    QList<QUuid> leaves = splitTree.allLeaves();
    for (const QUuid& leafId : leaves) {
        const SplitNodeData* node = splitTree.node(leafId);
        if (node && node->isLeaf()) {
            keys.append(node->connectionKey);
        }
    }
    return keys;
}

ConnectionKey ChatTab::primaryConnectionKey() const
{
    if (!splitTree.hasRoot()) {
        return ConnectionKey();
    }

    // Find first leaf (leftmost/topmost in tree)
    QUuid nodeId = splitTree.rootId();
    while (true) {
        const SplitNodeData* node = splitTree.node(nodeId);
        if (!node) break;
        if (node->isLeaf()) {
            return node->connectionKey;
        }
        nodeId = node->childA;  // Follow left/top child
    }
    return ConnectionKey();
}

bool ChatTab::hasConnection(const ConnectionKey& key) const
{
    QList<QUuid> leaves = splitTree.allLeaves();
    for (const QUuid& leafId : leaves) {
        const SplitNodeData* node = splitTree.node(leafId);
        if (node && node->isLeaf() && node->connectionKey == key) {
            return true;
        }
    }
    return false;
}

const QList<ChatMessage>& ChatTab::messages() const
{
    return ChatConnectionManager::instance()->messages(primaryConnectionKey());
}

const QSet<QString>& ChatTab::timedOutUsers() const
{
    static const QSet<QString> empty;
    const ChatConnection* conn = ChatConnectionManager::instance()->getConnection(primaryConnectionKey());
    if (conn) {
        return conn->timedOutUsers;
    }
    return empty;
}

ChatTabManager* ChatTabManager::s_instance = nullptr;

ChatTabManager* ChatTabManager::instance()
{
    if (!s_instance) {
        s_instance = new ChatTabManager();
    }
    return s_instance;
}

ChatTabManager::ChatTabManager(QObject* parent)
    : QObject(parent)
    , m_channelDao(new ChannelDao(this))
    , m_tabDao(new TabDao(this))
{
    // Connect to emote cache signals to re-parse messages when emotes load
    connect(EmoteCache::instance(), &EmoteCache::globalEmotesLoaded,
            this, &ChatTabManager::onGlobalEmotesLoaded);
    connect(EmoteCache::instance(), &EmoteCache::channelEmotesLoaded,
            this, &ChatTabManager::onChannelEmotesLoaded);

    // Connect to connection manager signals
    connect(ChatConnectionManager::instance(), &ChatConnectionManager::messageReceived,
            this, &ChatTabManager::onMessageReceived);
    connect(ChatConnectionManager::instance(), &ChatConnectionManager::eventReceived,
            this, &ChatTabManager::onEventReceived);
    connect(ChatConnectionManager::instance(), &ChatConnectionManager::connectionStateChanged,
            this, &ChatTabManager::onConnectionStateChanged);
    connect(ChatConnectionManager::instance(), &ChatConnectionManager::selfUserUpdated,
            this, &ChatTabManager::onSelfUserUpdated);
    connect(ChatConnectionManager::instance(), &ChatConnectionManager::channelInfoUpdated,
            this, &ChatTabManager::onChannelInfoUpdated);
    connect(ChatConnectionManager::instance(), &ChatConnectionManager::channelIdResolved,
            this, &ChatTabManager::onChannelIdResolved);

    // Load global emotes
    EmoteCache::instance()->loadGlobalEmotes();

    // Load saved open tabs
    loadOpenTabs();
}

void ChatTabManager::loadOpenTabs()
{
    QList<TabRecord> savedTabs = m_tabDao->getAllTabs();
    AccountDao accountDao;

    for (const TabRecord& record : savedTabs) {
        ChatTab tab;
        tab.dbId = record.id;
        tab.splitTree = SplitTree::fromJson(record.splitTree);

        // Get primary connection to determine account
        ConnectionKey primaryKey = tab.primaryConnectionKey();
        tab.accountId = primaryKey.accountId;

        // Cache channel info for all leaves and determine account color
        QList<QUuid> leaves = tab.splitTree.allLeaves();
        for (const QUuid& leafId : leaves) {
            const SplitNodeData* node = tab.splitTree.node(leafId);
            if (node && node->isLeaf()) {
                const ConnectionKey& key = node->connectionKey;

                // Look up channel info from channels table
                ChannelRecord channelRecord = m_channelDao->getChannelByChannelId(key.platform, key.channelId);
                if (channelRecord.id > 0) {
                    Channel channel = m_channelDao->toChannel(channelRecord);
                    m_channelCache[key] = channel;
                } else {
                    // Channel not in sidebar, create minimal cache entry
                    Channel channel(key.channelId, key.channelId, key.channelId, key.platform);
                    m_channelCache[key] = channel;
                }
            }
        }

        // Load account color if account exists
        if (tab.accountId > 0) {
            AccountRecord account = accountDao.getAccountById(tab.accountId);
            tab.accountColor = account.color;
        }

        m_tabs.append(tab);
        int tabIndex = m_tabs.size() - 1;

        // Subscribe to all leaves
        subscribeToAllLeaves(tabIndex);

        // Load channel emotes and mark accounts open for all connections
        for (const QUuid& leafId : leaves) {
            const SplitNodeData* node = tab.splitTree.node(leafId);
            if (node && node->isLeaf()) {
                const ConnectionKey& key = node->connectionKey;
                QString emoteChannelId = (key.platform == PlatformType::Kick) ?
                    m_channelCache[key].name() : key.channelId;
                EmoteCache::instance()->loadChannelEmotes(emoteChannelId);

                // Mark account as having an open tab for this channel
                ChannelKey channelKey(key.platform, key.channelId);
                ChannelStore::instance()->markAccountOpen(channelKey, key.accountId, true);
            }
        }

        // Emit tabOpened so MainWindow creates the ChatWidget
        emit tabOpened(tabIndex);
    }

    if (!m_tabs.isEmpty()) {
        m_activeTabIndex = 0;
        emit activeTabChanged(0);
    }
}

int ChatTabManager::openTab(PlatformType platform, const QString& channelId, const QString& channelName, int accountId, const QUrl& profileImageUrl)
{
    AccountDao accountDao;

    // Create connection key
    ConnectionKey key;
    key.platform = platform;
    key.channelId = channelId;
    key.accountId = accountId;

    // Look up channel info from channels table (sidebar entries)
    ChannelRecord channelRecord = m_channelDao->getChannelByChannelId(platform, channelId);
    Channel channel;
    if (channelRecord.id > 0) {
        channel = m_channelDao->toChannel(channelRecord);
        // Update profile image if we have a better one
        if (!profileImageUrl.isEmpty() && channelRecord.profileImageUrl.isEmpty()) {
            channelRecord.profileImageUrl = profileImageUrl;
            m_channelDao->updateChannel(channelRecord);
            channel.setProfileImageUrl(profileImageUrl);
        }
    } else {
        // Channel not in sidebar yet, create minimal channel object
        channel = Channel(channelId, channelName, channelName, platform);
        channel.setProfileImageUrl(profileImageUrl);
    }
    m_channelCache[key] = channel;

    ChatTab tab;
    tab.accountId = accountId;

    // Create single-leaf split tree
    QUuid leafId = tab.splitTree.createLeaf(key);
    tab.splitTree.setRootId(leafId);

    // Load account color if account exists
    if (accountId > 0) {
        AccountRecord account = accountDao.getAccountById(accountId);
        tab.accountColor = account.color;
    }

    // Save tab to database
    TabRecord tabRecord;
    tabRecord.tabOrder = m_tabs.size();
    tabRecord.splitTree = tab.splitTree.toJson();
    tab.dbId = m_tabDao->insertTab(tabRecord);

    m_tabs.append(tab);
    int index = m_tabs.size() - 1;

    // Subscribe to connection
    subscribeToAllLeaves(index);

    // Load channel emotes
    QString emoteChannelId = (platform == PlatformType::Kick) ? channelName : channelId;
    EmoteCache::instance()->loadChannelEmotes(emoteChannelId);

    // Notify ChannelStore that this account is now viewing this channel
    ChannelKey channelKey(platform, channelId);
    if (!ChannelStore::instance()->hasChannel(channelKey)) {
        // Add to sidebar if not already there
        ChannelStore::instance()->addChannel(channelKey, channelName, channelName, profileImageUrl);
    }
    ChannelStore::instance()->markAccountOpen(channelKey, accountId, true);

    emit tabOpened(index);
    setActiveTabIndex(index);

    return index;
}

void ChatTabManager::closeTab(int index)
{
    if (index < 0 || index >= m_tabs.size()) {
        return;
    }

    ChatTab& tab = m_tabs[index];

    // Notify ChannelStore that this account is no longer viewing this channel
    // (must be done BEFORE removing the tab to get the info)
    ConnectionKey primaryKey = tab.primaryConnectionKey();
    if (!primaryKey.channelId.isEmpty()) {
        ChannelKey channelKey(primaryKey.platform, primaryKey.channelId);
        ChannelStore::instance()->markAccountOpen(channelKey, tab.accountId, false);
    }

    // Unsubscribe from all connections in this tab
    unsubscribeFromAllLeaves(index);

    // Delete tab from database
    m_tabDao->deleteTab(tab.dbId);

    // Check emote cleanup for all connections in this tab
    QList<ConnectionKey> keys = tab.connectionKeys();
    for (const ConnectionKey& key : keys) {
        bool otherTabsUseChannel = false;
        for (int i = 0; i < m_tabs.size(); ++i) {
            if (i != index && m_tabs[i].hasConnection(key)) {
                otherTabsUseChannel = true;
                break;
            }
        }
        if (!otherTabsUseChannel) {
            QString emoteChannelId = (key.platform == PlatformType::Kick) ?
                m_channelCache[key].name() : key.channelId;
            EmoteCache::instance()->unloadChannelEmotes(emoteChannelId);
        }
    }

    m_tabs.removeAt(index);
    m_tabSubscriptions.remove(index);

    emit tabClosed(index);

    // Re-index subscriptions for shifted tabs
    QHash<int, QSet<ConnectionKey>> newSubscriptions;
    for (auto it = m_tabSubscriptions.begin(); it != m_tabSubscriptions.end(); ++it) {
        int oldIndex = it.key();
        if (oldIndex > index) {
            newSubscriptions[oldIndex - 1] = it.value();
        } else {
            newSubscriptions[oldIndex] = it.value();
        }
    }
    m_tabSubscriptions = newSubscriptions;

    // Update active index
    if (m_activeTabIndex >= m_tabs.size()) {
        m_activeTabIndex = m_tabs.size() - 1;
    }
    if (m_activeTabIndex >= 0) {
        emit activeTabChanged(m_activeTabIndex);
    }

    saveTabOrder();
}

void ChatTabManager::moveTab(int from, int to)
{
    if (from < 0 || from >= m_tabs.size() || to < 0 || to >= m_tabs.size()) {
        return;
    }

    m_tabs.move(from, to);

    // Update active index if needed
    if (m_activeTabIndex == from) {
        m_activeTabIndex = to;
    } else if (from < m_activeTabIndex && to >= m_activeTabIndex) {
        m_activeTabIndex--;
    } else if (from > m_activeTabIndex && to <= m_activeTabIndex) {
        m_activeTabIndex++;
    }

    emit tabMoved(from, to);
    saveTabOrder();
}

ChatTab* ChatTabManager::tab(int index)
{
    if (index < 0 || index >= m_tabs.size()) {
        return nullptr;
    }
    return &m_tabs[index];
}

const ChatTab* ChatTabManager::tab(int index) const
{
    if (index < 0 || index >= m_tabs.size()) {
        return nullptr;
    }
    return &m_tabs[index];
}

void ChatTabManager::setActiveTabIndex(int index)
{
    if (index < -1 || index >= m_tabs.size()) {
        return;
    }
    if (m_activeTabIndex != index) {
        m_activeTabIndex = index;
        emit activeTabChanged(index);
    }
}

ChatTab* ChatTabManager::activeTab()
{
    return tab(m_activeTabIndex);
}

void ChatTabManager::addPaneToTab(int tabIndex, const ConnectionKey& key, const QString& channelName,
                                   const QUuid& targetNodeId, SplitDirection direction, bool insertFirst)
{
    if (tabIndex < 0 || tabIndex >= m_tabs.size()) {
        return;
    }

    ChatTab& tab = m_tabs[tabIndex];

    // Create new leaf for the connection
    QUuid newLeafId = tab.splitTree.createLeaf(key);

    // Create branch replacing target node
    QUuid childA = insertFirst ? newLeafId : targetNodeId;
    QUuid childB = insertFirst ? targetNodeId : newLeafId;
    QUuid branchId = tab.splitTree.createBranch(direction, childA, childB, 0.5);

    // Replace target with branch
    tab.splitTree.replaceNode(targetNodeId, branchId);

    // Subscribe to new connection
    subscribeToLeaf(tabIndex, key, channelName);

    // Cache channel info (will be updated when connection provides info)
    if (!m_channelCache.contains(key)) {
        Channel channel(key.channelId, channelName, channelName, key.platform);
        m_channelCache[key] = channel;
    }

    // Load emotes for new channel
    QString emoteChannelId = (key.platform == PlatformType::Kick) ? channelName : key.channelId;
    EmoteCache::instance()->loadChannelEmotes(emoteChannelId);

    // Save updated split tree to database
    m_tabDao->updateSplitTree(tab.dbId, tab.splitTree.toJson());

    emit tabSplitChanged(tabIndex);
}

void ChatTabManager::replacePaneInTab(int tabIndex, const QUuid& nodeId, const ConnectionKey& newKey, const QString& channelName)
{
    if (tabIndex < 0 || tabIndex >= m_tabs.size()) {
        return;
    }

    ChatTab& tab = m_tabs[tabIndex];
    SplitNodeData* node = tab.splitTree.node(nodeId);
    if (!node || !node->isLeaf()) {
        return;
    }

    // Unsubscribe from old connection
    ConnectionKey oldKey = node->connectionKey;
    unsubscribeFromLeaf(tabIndex, oldKey);

    // Update node
    node->connectionKey = newKey;

    // Subscribe to new connection
    subscribeToLeaf(tabIndex, newKey, channelName);

    // Cache channel info
    if (!m_channelCache.contains(newKey)) {
        Channel channel(newKey.channelId, channelName, channelName, newKey.platform);
        m_channelCache[newKey] = channel;
    }

    // Load emotes for new channel
    QString emoteChannelId = (newKey.platform == PlatformType::Kick) ? channelName : newKey.channelId;
    EmoteCache::instance()->loadChannelEmotes(emoteChannelId);

    // Save updated split tree to database
    m_tabDao->updateSplitTree(tab.dbId, tab.splitTree.toJson());

    emit tabSplitChanged(tabIndex);
}

void ChatTabManager::removePaneFromTab(int tabIndex, const QUuid& nodeId)
{
    if (tabIndex < 0 || tabIndex >= m_tabs.size()) {
        return;
    }

    ChatTab& tab = m_tabs[tabIndex];
    SplitNodeData* node = tab.splitTree.node(nodeId);
    if (!node || !node->isLeaf()) {
        return;
    }

    // Unsubscribe from this connection
    unsubscribeFromLeaf(tabIndex, node->connectionKey);

    // Find parent
    QUuid parentId = tab.splitTree.findParent(nodeId);

    if (parentId.isNull()) {
        // This is the root - closing last pane closes tab
        closeTab(tabIndex);
        return;
    }

    // Get sibling
    const SplitNodeData* parent = tab.splitTree.node(parentId);
    QUuid siblingId = (parent->childA == nodeId) ? parent->childB : parent->childA;

    // Replace parent with sibling in grandparent
    QUuid grandparentId = tab.splitTree.findParent(parentId);
    if (grandparentId.isNull()) {
        // Parent is root, sibling becomes new root
        tab.splitTree.setRootId(siblingId);
    } else {
        SplitNodeData* grandparent = tab.splitTree.node(grandparentId);
        if (grandparent->childA == parentId) {
            grandparent->childA = siblingId;
        } else {
            grandparent->childB = siblingId;
        }
    }

    // Remove closed node and parent
    tab.splitTree.removeNode(nodeId);
    tab.splitTree.removeNode(parentId);

    // Save updated split tree to database
    m_tabDao->updateSplitTree(tab.dbId, tab.splitTree.toJson());

    emit tabSplitChanged(tabIndex);
}

void ChatTabManager::setSplitTree(int tabIndex, const SplitTree& tree)
{
    if (tabIndex < 0 || tabIndex >= m_tabs.size()) {
        return;
    }

    ChatTab& tab = m_tabs[tabIndex];
    tab.splitTree = tree;

    // Debug: print the JSON being saved
    QJsonObject json = tab.splitTree.toJson();
    qDebug() << "[ChatTabManager] setSplitTree: saving tree for tab" << tabIndex
             << "dbId=" << tab.dbId;

    // Save to database
    m_tabDao->updateSplitTree(tab.dbId, json);

    emit tabSplitChanged(tabIndex);
}

Channel ChatTabManager::getChannelForConnection(const ConnectionKey& key) const
{
    return m_channelCache.value(key, Channel());
}

void ChatTabManager::setChannelFavorite(int index, bool favorite)
{
    if (index < 0 || index >= m_tabs.size()) {
        return;
    }

    ChatTab& t = m_tabs[index];
    ConnectionKey primaryKey = t.primaryConnectionKey();
    if (m_channelCache.contains(primaryKey)) {
        m_channelCache[primaryKey].setFavorite(favorite);
    }

    // Look up channel by platform/channelId to update favorite in sidebar
    ChannelRecord record = m_channelDao->getChannelByChannelId(primaryKey.platform, primaryKey.channelId);
    if (record.id > 0) {
        m_channelDao->setChannelFavorite(record.id, favorite);
    }

    emit tabUpdated(index);
}

void ChatTabManager::refreshChannelInfo(int index)
{
    Q_UNUSED(index)
}

void ChatTabManager::sendMessage(int tabIndex, const ConnectionKey& key, const QString& message)
{
    ChatTab* t = tab(tabIndex);
    if (!t || !t->hasConnection(key)) return;

    ChatConnectionManager::instance()->sendMessage(key, message);

    // Display sent message locally for Twitch (IRC doesn't echo back)
    if (key.accountId > 0 && key.platform == PlatformType::Twitch) {
        AccountDao accountDao;
        AccountRecord account = accountDao.getAccountById(key.accountId);
        if (!account.userId.isEmpty()) {
            ChatUser user;
            if (ChatConnectionManager::instance()->hasCachedSelfUser(key)) {
                user = ChatConnectionManager::instance()->getCachedSelfUser(key);
            } else {
                user = ChatUser(account.userId, account.username, account.displayName, key.platform);
                user.setColor(QColor("#9147ff"));
            }

            QString msgId = QString("sent_%1").arg(QDateTime::currentMSecsSinceEpoch());
            ChatMessage chatMsg(msgId, key.channelId, user, message, key.platform);
            chatMsg.setTimestamp(QDateTime::currentDateTime());
            parseMessageEmotes(chatMsg, key.channelId);

            ChatConnectionManager::instance()->appendMessage(key, chatMsg);

            // Emit to all tabs using this connection
            QList<int> tabIndices = findTabsByConnectionKey(key);
            for (int idx : tabIndices) {
                emit messageReceived(idx, key, chatMsg);
            }
        }
    }
}

void ChatTabManager::sendReply(int tabIndex, const ConnectionKey& key, const QString& message, const QString& replyToId)
{
    ChatTab* t = tab(tabIndex);
    if (!t || !t->hasConnection(key)) return;

    ChatConnectionManager::instance()->sendReply(key, message, replyToId);

    // Display sent message locally for Twitch
    if (key.accountId > 0 && key.platform == PlatformType::Twitch) {
        AccountDao accountDao;
        AccountRecord account = accountDao.getAccountById(key.accountId);
        if (!account.userId.isEmpty()) {
            ChatUser user;
            if (ChatConnectionManager::instance()->hasCachedSelfUser(key)) {
                user = ChatConnectionManager::instance()->getCachedSelfUser(key);
            } else {
                user = ChatUser(account.userId, account.username, account.displayName, key.platform);
                user.setColor(QColor("#9147ff"));
            }

            QString msgId = QString("sent_%1").arg(QDateTime::currentMSecsSinceEpoch());
            ChatMessage chatMsg(msgId, key.channelId, user, message, key.platform);
            chatMsg.setTimestamp(QDateTime::currentDateTime());
            chatMsg.setReplyTo(replyToId, "");
            parseMessageEmotes(chatMsg, key.channelId);

            ChatConnectionManager::instance()->appendMessage(key, chatMsg);

            QList<int> tabIndices = findTabsByConnectionKey(key);
            for (int idx : tabIndices) {
                emit messageReceived(idx, key, chatMsg);
            }
        }
    }
}

void ChatTabManager::saveTabOrder()
{
    QList<QPair<int, int>> idOrderPairs;
    for (int i = 0; i < m_tabs.size(); ++i) {
        idOrderPairs.append(qMakePair(m_tabs[i].dbId, i));
    }
    m_tabDao->updateTabOrders(idOrderPairs);
}

QList<int> ChatTabManager::getTabsUsingAccount(int accountId) const
{
    QList<int> result;
    for (int i = 0; i < m_tabs.size(); ++i) {
        if (m_tabs[i].accountId == accountId) {
            result.append(i);
        }
    }
    return result;
}

void ChatTabManager::updateAccountColor(int accountId, const QColor& color)
{
    for (int i = 0; i < m_tabs.size(); ++i) {
        if (m_tabs[i].accountId == accountId) {
            m_tabs[i].accountColor = color;
            emit tabUpdated(i);
        }
    }
}

void ChatTabManager::setTabToAnonymous(int index)
{
    if (index < 0 || index >= m_tabs.size()) {
        return;
    }

    ChatTab& t = m_tabs[index];

    // Unsubscribe from all current connections
    unsubscribeFromAllLeaves(index);

    // Update account ID
    t.accountId = 0;
    t.accountColor = QColor();

    // Update all connection keys in tree to anonymous
    QList<QUuid> leaves = t.splitTree.allLeaves();
    for (const QUuid& leafId : leaves) {
        SplitNodeData* node = t.splitTree.node(leafId);
        if (node) {
            node->connectionKey.accountId = 0;
        }
    }

    // Update database - save updated split tree
    m_tabDao->updateSplitTree(t.dbId, t.splitTree.toJson());

    // Re-subscribe with anonymous connections
    subscribeToAllLeaves(index);

    emit tabUpdated(index);
}

QList<int> ChatTabManager::findTabsByConnectionKey(const ConnectionKey& key) const
{
    QList<int> result;
    for (int i = 0; i < m_tabs.size(); ++i) {
        if (m_tabs[i].hasConnection(key)) {
            result.append(i);
        }
    }
    return result;
}

void ChatTabManager::subscribeToAllLeaves(int tabIndex)
{
    if (tabIndex < 0 || tabIndex >= m_tabs.size()) {
        return;
    }

    const ChatTab& tab = m_tabs[tabIndex];
    QList<QUuid> leaves = tab.splitTree.allLeaves();

    for (const QUuid& leafId : leaves) {
        const SplitNodeData* node = tab.splitTree.node(leafId);
        if (node && node->isLeaf()) {
            QString channelName = m_channelCache.contains(node->connectionKey) ?
                m_channelCache[node->connectionKey].name() : node->connectionKey.channelId;
            subscribeToLeaf(tabIndex, node->connectionKey, channelName);
        }
    }
}

void ChatTabManager::unsubscribeFromAllLeaves(int tabIndex)
{
    if (!m_tabSubscriptions.contains(tabIndex)) {
        return;
    }

    QSet<ConnectionKey> keys = m_tabSubscriptions[tabIndex];
    for (const ConnectionKey& key : keys) {
        ChatConnectionManager::instance()->unsubscribe(tabIndex, key);
    }
    m_tabSubscriptions[tabIndex].clear();
}

void ChatTabManager::subscribeToLeaf(int tabIndex, const ConnectionKey& key, const QString& channelName)
{
    ChatConnectionManager::instance()->subscribe(tabIndex, key, channelName);
    m_tabSubscriptions[tabIndex].insert(key);
}

void ChatTabManager::unsubscribeFromLeaf(int tabIndex, const ConnectionKey& key)
{
    ChatConnectionManager::instance()->unsubscribe(tabIndex, key);
    if (m_tabSubscriptions.contains(tabIndex)) {
        m_tabSubscriptions[tabIndex].remove(key);
    }
}

void ChatTabManager::onMessageReceived(const ConnectionKey& key, const ChatMessage& message)
{
    // Parse emotes and store in connection (shared by all tabs)
    ChatMessage parsedMessage = message;
    parseMessageEmotes(parsedMessage, key.channelId);
    ChatConnectionManager::instance()->appendMessage(key, parsedMessage);

    // Emit to all tabs using this connection
    QList<int> tabIndices = findTabsByConnectionKey(key);
    for (int index : tabIndices) {
        emit messageReceived(index, key, parsedMessage);
    }
}

void ChatTabManager::onEventReceived(const ConnectionKey& key, ChatEventPtr event)
{
    QList<int> tabIndices = findTabsByConnectionKey(key);
    for (int index : tabIndices) {
        emit eventReceived(index, key, event);
    }
}

void ChatTabManager::onConnectionStateChanged(const ConnectionKey& key, ConnectionState state)
{
    QList<int> tabIndices = findTabsByConnectionKey(key);
    for (int index : tabIndices) {
        emit connectionStateChanged(index, key, state);
    }
}

void ChatTabManager::onSelfUserUpdated(const ConnectionKey& key, const ChatUser& user)
{
    Q_UNUSED(key)
    Q_UNUSED(user)
}

void ChatTabManager::onChannelInfoUpdated(const ConnectionKey& key, const QUrl& profileImageUrl, bool isLive, int viewerCount)
{
    // Update channel cache
    if (m_channelCache.contains(key)) {
        if (!profileImageUrl.isEmpty()) {
            m_channelCache[key].setProfileImageUrl(profileImageUrl);
        }
        m_channelCache[key].setLive(isLive);
        m_channelCache[key].setViewerCount(viewerCount);
    }

    // Update channel in sidebar (channels table)
    ChannelRecord record = m_channelDao->getChannelByChannelId(key.platform, key.channelId);
    if (record.id > 0) {
        if (record.profileImageUrl.isEmpty() && !profileImageUrl.isEmpty()) {
            record.profileImageUrl = profileImageUrl;
            m_channelDao->updateChannel(record);
        }
        // Update live status in sidebar
        m_channelDao->updateLiveStatus(record.id, isLive, viewerCount, record.gameName, record.streamTitle);
    }

    QList<int> tabIndices = findTabsByConnectionKey(key);
    for (int index : tabIndices) {
        emit channelInfoUpdated(index, key, profileImageUrl, isLive, viewerCount);
    }
}

void ChatTabManager::onChannelIdResolved(const ConnectionKey& oldKey, const QString& newChannelId)
{
    qCDebug(lcChat) << "[ChatTabManager] Channel ID resolved from" << oldKey.channelId << "to" << newChannelId;

    // Update channel in sidebar (channels table)
    ChannelRecord record = m_channelDao->getChannelByChannelId(oldKey.platform, oldKey.channelId);
    if (record.id > 0) {
        m_channelDao->updateChannelId(record.id, newChannelId);
    }

    // Update ChannelStore's in-memory data
    ChannelKey oldChannelKey(oldKey.platform, oldKey.channelId);
    ChannelStore::instance()->updateChannelId(oldChannelKey, newChannelId);

    // Update tabs that were using the old key
    QList<int> tabIndices = findTabsByConnectionKey(oldKey);
    for (int index : tabIndices) {
        // Update split tree with new channel ID
        ChatTab& tab = m_tabs[index];
        for (const QUuid& leafId : tab.splitTree.allLeaves()) {
            SplitNodeData* leaf = tab.splitTree.node(leafId);
            if (leaf && leaf->connectionKey == oldKey) {
                leaf->connectionKey.channelId = newChannelId;
            }
        }

        // Save updated split tree to database
        m_tabDao->updateSplitTree(tab.dbId, tab.splitTree.toJson());
    }

    // Update channel cache with new key
    if (m_channelCache.contains(oldKey)) {
        Channel channel = m_channelCache.take(oldKey);
        channel.setId(newChannelId);
        ConnectionKey newKey = oldKey;
        newKey.channelId = newChannelId;
        m_channelCache.insert(newKey, channel);
    }

    // Now load channel emotes with the correct numeric ID
    EmoteCache::instance()->loadChannelEmotes(newChannelId);

    emit tabUpdated(tabIndices.isEmpty() ? -1 : tabIndices.first());
}

void ChatTabManager::onGlobalEmotesLoaded()
{
    qCDebug(lcChat) << "[ChatTabManager] Global emotes loaded, re-parsing all messages";

    QList<ConnectionKey> keys = ChatConnectionManager::instance()->allConnectionKeys();
    for (const ConnectionKey& key : keys) {
        QList<ChatMessage>* messages = ChatConnectionManager::instance()->mutableMessages(key);
        if (messages) {
            for (ChatMessage& msg : *messages) {
                parseMessageEmotes(msg, key.channelId);
            }
        }

        QList<int> tabIndices = findTabsByConnectionKey(key);
        for (int index : tabIndices) {
            emit messagesUpdated(index, key);
        }
    }
}

void ChatTabManager::onChannelEmotesLoaded(const QString& channelId)
{
    qCDebug(lcChat) << "[ChatTabManager] Channel emotes loaded for:" << channelId;

    QList<ConnectionKey> keys = ChatConnectionManager::instance()->allConnectionKeys();
    for (const ConnectionKey& key : keys) {
        if (key.channelId == channelId) {
            QList<ChatMessage>* messages = ChatConnectionManager::instance()->mutableMessages(key);
            if (messages) {
                for (ChatMessage& msg : *messages) {
                    parseMessageEmotes(msg, channelId);
                }
            }

            QList<int> tabIndices = findTabsByConnectionKey(key);
            for (int index : tabIndices) {
                emit messagesUpdated(index, key);
            }
        }
    }
}

void ChatTabManager::parseMessageEmotes(ChatMessage& message, const QString& channelId)
{
    QString text = message.rawContent();
    std::vector<MessageFragment> newFragments;

    // Handle /me action messages
    QString processText = text;
    if (processText.startsWith("\x01ACTION ") && processText.endsWith("\x01")) {
        processText = processText.mid(8, processText.length() - 9);
    }

    // Get platform native emote positions
    QList<NativeEmotePosition> nativeEmotes = message.nativeEmotes();
    std::sort(nativeEmotes.begin(), nativeEmotes.end(),
              [](const NativeEmotePosition& a, const NativeEmotePosition& b) {
                  return a.startPos < b.startPos;
              });

    int currentPos = 0;
    int nativeEmoteIdx = 0;
    PlatformType platform = message.platform();

    auto addTextFragment = [&](const QString& txt) {
        if (txt.isEmpty()) return;

        QList<EmojiMatch> emojiMatches = Twemoji::findEmoji(txt);

        int currentPos = 0;
        int emojiIdx = 0;

        auto processTextSegment = [&](const QString& segment) {
            if (segment.isEmpty()) return;

            QStringList words = segment.split(' ');
            QString pendingText;

            for (int i = 0; i < words.size(); ++i) {
                const QString& word = words[i];
                if (word.isEmpty()) {
                    pendingText += " ";
                    continue;
                }

                Emote emote = EmoteCache::instance()->findEmote(word, channelId);
                if (emote.isValid()) {
                    if (!pendingText.isEmpty()) {
                        newFragments.push_back(MessageFragment::createText(pendingText));
                        pendingText.clear();
                    }
                    newFragments.push_back(MessageFragment::createEmote(emote, word));
                    if (i < words.size() - 1) pendingText = " ";
                }
                else if (word.startsWith("http://") || word.startsWith("https://")) {
                    if (!pendingText.isEmpty()) {
                        newFragments.push_back(MessageFragment::createText(pendingText));
                        pendingText.clear();
                    }
                    newFragments.push_back(MessageFragment::createLink(word));
                    if (i < words.size() - 1) pendingText = " ";
                }
                else if (word.startsWith("@") && word.length() > 1) {
                    if (!pendingText.isEmpty()) {
                        newFragments.push_back(MessageFragment::createText(pendingText));
                        pendingText.clear();
                    }
                    newFragments.push_back(MessageFragment::createMention(word.mid(1)));
                    if (i < words.size() - 1) pendingText = " ";
                }
                else {
                    if (!pendingText.isEmpty() && !pendingText.endsWith(' ')) {
                        pendingText += " ";
                    }
                    pendingText += word;
                    if (i < words.size() - 1) pendingText += " ";
                }
            }

            if (!pendingText.isEmpty()) {
                newFragments.push_back(MessageFragment::createText(pendingText));
            }
        };

        while (currentPos < txt.length()) {
            if (emojiIdx < emojiMatches.size() && currentPos == emojiMatches[emojiIdx].startPos) {
                const EmojiMatch& emoji = emojiMatches[emojiIdx];
                QString emojiText = txt.mid(emoji.startPos, emoji.length);

                Emote emojiEmote(emoji.codepoints, emojiText, EmoteProvider::Twitch,
                                 emoji.url, emoji.url, emoji.url, false, false);
                newFragments.push_back(MessageFragment::createEmote(emojiEmote, emojiText));

                currentPos = emoji.startPos + emoji.length;
                emojiIdx++;
            } else {
                int nextEmojiPos = txt.length();
                if (emojiIdx < emojiMatches.size()) {
                    nextEmojiPos = emojiMatches[emojiIdx].startPos;
                }

                QString textSegment = txt.mid(currentPos, nextEmojiPos - currentPos);
                processTextSegment(textSegment);
                currentPos = nextEmojiPos;
            }
        }
    };

    while (currentPos < processText.length()) {
        if (nativeEmoteIdx < nativeEmotes.size() &&
            currentPos == nativeEmotes[nativeEmoteIdx].startPos) {

            const NativeEmotePosition& ep = nativeEmotes[nativeEmoteIdx];
            QString emoteCode = processText.mid(ep.startPos, ep.endPos - ep.startPos + 1);
            QString id = ep.emoteId;

            QUrl url1x, url2x, url4x;
            EmoteProvider provider;
            bool isAnimated = false;

            if (platform == PlatformType::Kick) {
                QString kickUrl = QString("https://files.kick.com/emotes/%1/fullsize").arg(id);
                url1x = url2x = url4x = QUrl(kickUrl);
                provider = EmoteProvider::Kick;
                isAnimated = true;
            } else {
                url1x = QUrl(QString("https://static-cdn.jtvnw.net/emoticons/v2/%1/default/dark/1.0").arg(id));
                url2x = QUrl(QString("https://static-cdn.jtvnw.net/emoticons/v2/%1/default/dark/2.0").arg(id));
                url4x = QUrl(QString("https://static-cdn.jtvnw.net/emoticons/v2/%1/default/dark/3.0").arg(id));
                provider = EmoteProvider::Twitch;
            }

            Emote nativeEmote(id, emoteCode, provider, url1x, url2x, url4x, isAnimated);
            newFragments.push_back(MessageFragment::createEmote(nativeEmote, emoteCode));

            currentPos = ep.endPos + 1;
            nativeEmoteIdx++;
        } else {
            int nextEmotePos = processText.length();
            if (nativeEmoteIdx < nativeEmotes.size()) {
                nextEmotePos = nativeEmotes[nativeEmoteIdx].startPos;
            }

            QString textSegment = processText.mid(currentPos, nextEmotePos - currentPos);
            addTextFragment(textSegment);
            currentPos = nextEmotePos;
        }
    }

    message.setFragments(newFragments);
}
