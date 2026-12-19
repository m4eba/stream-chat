#include "chat_tab_manager.h"
#include "chat_connection_manager.h"
#include "account_manager.h"
#include "channel_store.h"
#include "core/logging.h"
#include "core/models/channel_key.h"
#include "settings_manager.h"
#include "database/account_dao.h"
#include "live_filters.h"
#include "message_fragments.h"
#include <algorithm>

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

bool ChatTab::isQueryOnly() const
{
    const auto keys = connectionKeys();
    return !keys.isEmpty() && std::all_of(keys.begin(), keys.end(), [](const ConnectionKey& key) { return key.isQuery(); });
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

    // Filters see a message after its chat has stored it
    auto* filters = LiveFilters::instance();
    connect(this, &ChatTabManager::messageReceived, filters, &LiveFilters::addMessage);
    connect(this, &ChatTabManager::eventReceived, filters, &LiveFilters::applyEvent);
    connect(this, &ChatTabManager::messagesUpdated, filters, &LiveFilters::reparseMessages);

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
        tab.isHidden = record.isHidden;
        tab.customName = record.customName;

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

        // Insert into hash
        m_tabs.insert(tab.dbId, tab);

        // Subscribe to keep connection alive
        subscribeTab(tab.dbId);

        if (tab.isHidden) {
            // Hidden tab: mark accounts hidden in ChannelStore
            for (const QUuid& leafId : leaves) {
                const SplitNodeData* node = tab.splitTree.node(leafId);
                if (node && node->isLeaf()) {
                    const ConnectionKey& key = node->connectionKey;
                    loadChannelEmotes(key, m_channelCache[key].name());

                    ChannelKey channelKey(key.platform, key.channelId);
                    ChannelStore::instance()->markAccountHidden(channelKey, key.accountId, true);
                }
            }
            // Hidden tabs are NOT added to m_tabOrder
        } else {
            // Visible tab: add to display order and mark accounts open
            m_tabOrder.append(tab.dbId);

            for (const QUuid& leafId : leaves) {
                const SplitNodeData* node = tab.splitTree.node(leafId);
                if (node && node->isLeaf()) {
                    const ConnectionKey& key = node->connectionKey;
                    loadChannelEmotes(key, m_channelCache[key].name());

                    ChannelKey channelKey(key.platform, key.channelId);
                    ChannelStore::instance()->markAccountOpen(channelKey, key.accountId, true);
                }
            }

            emit tabOpened(tab.dbId);
        }
    }

    if (!m_tabOrder.isEmpty()) {
        m_activeTabId = m_tabOrder.first();
        emit activeTabChanged(m_activeTabId);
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
    tabRecord.tabOrder = m_tabOrder.size();
    tabRecord.splitTree = tab.splitTree.toJson();
    tab.dbId = m_tabDao->insertTab(tabRecord);

    // Insert into hash and order
    m_tabs.insert(tab.dbId, tab);
    m_tabOrder.append(tab.dbId);

    // Subscribe to connection
    subscribeTab(tab.dbId);

    // Load channel emotes
    loadChannelEmotes(key, channelName);

    // Notify ChannelStore that this account is now viewing this channel
    ChannelKey channelKey(platform, channelId);
    if (!key.isQuery() && !ChannelStore::instance()->hasChannel(channelKey)) {
        // Add to sidebar if not already there
        ChannelStore::instance()->addChannel(channelKey, channelName, channelName, profileImageUrl);
    }
    ChannelStore::instance()->markAccountOpen(channelKey, accountId, true);

    emit tabOpened(tab.dbId);
    setActiveTab(tab.dbId);

    return tab.dbId;
}

int ChatTabManager::openQuery(const MessageQuery& query)
{
    const ConnectionKey key = query.toKey();
    for (int dbId : m_tabOrder) {
        if (m_tabs[dbId].isQueryOnly() && m_tabs[dbId].hasConnection(key)) {
            setActiveTab(dbId);
            return dbId;
        }
    }
    return openTab(key.platform, key.channelId, query.shortTitle());
}

void ChatTabManager::closeTab(int dbId)
{
    if (!m_tabs.contains(dbId)) {
        return;
    }

    ChatTab& tab = m_tabs[dbId];

    // Notify ChannelStore for each connection in this tab
    QList<ConnectionKey> tabKeys = tab.connectionKeys();
    for (const ConnectionKey& connKey : tabKeys) {
        if (connKey.channelId.isEmpty()) continue;
        // Check if any other visible tab has this connection
        bool otherVisibleTabExists = false;
        for (int otherId : m_tabOrder) {
            if (otherId != dbId && m_tabs[otherId].hasConnection(connKey)) {
                otherVisibleTabExists = true;
                break;
            }
        }
        if (!otherVisibleTabExists) {
            ChannelKey channelKey(connKey.platform, connKey.channelId);
            ChannelStore::instance()->markAccountOpen(channelKey, connKey.accountId, false);
        }
    }

    // Unsubscribe from all connections
    unsubscribeTab(dbId);

    // Delete tab from database
    m_tabDao->deleteTab(dbId);

    // Check emote cleanup for all connections
    for (const ConnectionKey& key : tabKeys) {
        bool otherTabsUseChannel = false;
        for (auto it = m_tabs.begin(); it != m_tabs.end(); ++it) {
            if (it.key() != dbId && it.value().hasConnection(key)) {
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

    // Remove from order and hash
    m_tabOrder.removeOne(dbId);
    m_tabSubscriptions.remove(dbId);
    m_tabs.remove(dbId);

    emit tabClosed(dbId);

    // Update active tab
    if (m_activeTabId == dbId) {
        m_activeTabId = m_tabOrder.isEmpty() ? -1 : m_tabOrder.last();
        if (m_activeTabId >= 0) {
            emit activeTabChanged(m_activeTabId);
        }
    }

    saveTabOrder();
}

void ChatTabManager::hideTab(int dbId)
{
    if (!m_tabs.contains(dbId) || !m_tabOrder.contains(dbId)) {
        return;
    }

    ChatTab& tab = m_tabs[dbId];

    // Notify ChannelStore for each connection
    QList<ConnectionKey> tabKeys = tab.connectionKeys();
    for (const ConnectionKey& connKey : tabKeys) {
        if (connKey.channelId.isEmpty()) continue;
        // Only transition open->hidden if no other visible tab has this connection
        bool otherVisibleTabExists = false;
        for (int otherId : m_tabOrder) {
            if (otherId != dbId && m_tabs[otherId].hasConnection(connKey)) {
                otherVisibleTabExists = true;
                break;
            }
        }
        if (!otherVisibleTabExists) {
            ChannelKey channelKey(connKey.platform, connKey.channelId);
            ChannelStore::instance()->markAccountOpen(channelKey, connKey.accountId, false);
            ChannelStore::instance()->markAccountHidden(channelKey, connKey.accountId, true);
        }
    }

    // Mark as hidden
    tab.isHidden = true;
    m_tabDao->updateHidden(dbId, true);

    // Remove from visible order (subscription stays alive)
    m_tabOrder.removeOne(dbId);

    emit tabHidden(dbId);

    // Update active tab
    if (m_activeTabId == dbId) {
        m_activeTabId = m_tabOrder.isEmpty() ? -1 : m_tabOrder.last();
        if (m_activeTabId >= 0) {
            emit activeTabChanged(m_activeTabId);
        }
    }

    saveTabOrder();
}

int ChatTabManager::showHiddenTab(const ConnectionKey& key)
{
    // Find a hidden tab matching this connection key
    int foundDbId = -1;
    for (auto it = m_tabs.begin(); it != m_tabs.end(); ++it) {
        if (it.value().isHidden && it.value().hasConnection(key)) {
            foundDbId = it.key();
            break;
        }
    }

    if (foundDbId < 0) {
        return -1;
    }

    ChatTab& tab = m_tabs[foundDbId];

    // Mark as visible
    tab.isHidden = false;
    m_tabDao->updateHidden(foundDbId, false);

    // Add back to visible order
    m_tabOrder.append(foundDbId);

    // Notify ChannelStore for each connection
    QList<ConnectionKey> tabKeys = tab.connectionKeys();
    for (const ConnectionKey& connKey : tabKeys) {
        if (connKey.channelId.isEmpty()) continue;
        ChannelKey channelKey(connKey.platform, connKey.channelId);
        // Only remove hidden state if no other hidden tabs have this connection
        bool otherHiddenTabExists = false;
        for (auto it = m_tabs.begin(); it != m_tabs.end(); ++it) {
            if (it.key() != foundDbId && it.value().isHidden && it.value().hasConnection(connKey)) {
                otherHiddenTabExists = true;
                break;
            }
        }
        if (!otherHiddenTabExists) {
            ChannelStore::instance()->markAccountHidden(channelKey, connKey.accountId, false);
        }
        ChannelStore::instance()->markAccountOpen(channelKey, connKey.accountId, true);
    }

    emit tabOpened(foundDbId);
    emit tabShown(foundDbId);

    // Activate the shown tab
    m_activeTabId = foundDbId;
    emit activeTabChanged(m_activeTabId);

    saveTabOrder();
    return foundDbId;
}

void ChatTabManager::moveTab(int dbId, int newPosition)
{
    int oldPos = m_tabOrder.indexOf(dbId);
    if (oldPos < 0 || newPosition < 0 || newPosition >= m_tabOrder.size()) {
        return;
    }
    if (oldPos == newPosition) {
        return;
    }

    m_tabOrder.move(oldPos, newPosition);

    emit tabMoved(dbId);
    saveTabOrder();
}

int ChatTabManager::tabIdAtPosition(int position) const
{
    if (position < 0 || position >= m_tabOrder.size()) {
        return -1;
    }
    return m_tabOrder.at(position);
}

int ChatTabManager::tabPositionById(int dbId) const
{
    return m_tabOrder.indexOf(dbId);
}

ChatTab* ChatTabManager::tab(int dbId)
{
    if (!m_tabs.contains(dbId)) {
        return nullptr;
    }
    return &m_tabs[dbId];
}

const ChatTab* ChatTabManager::tab(int dbId) const
{
    auto it = m_tabs.find(dbId);
    if (it == m_tabs.end()) {
        return nullptr;
    }
    return &it.value();
}

void ChatTabManager::setActiveTab(int dbId)
{
    if (dbId != -1 && !m_tabOrder.contains(dbId)) {
        return;
    }
    if (m_activeTabId != dbId) {
        m_activeTabId = dbId;
        emit activeTabChanged(dbId);
    }
}

ChatTab* ChatTabManager::activeTab()
{
    return tab(m_activeTabId);
}

QList<int> ChatTabManager::findVisibleTabsForConnection(const ConnectionKey& key) const
{
    QList<int> result;
    for (int dbId : m_tabOrder) {
        if (m_tabs[dbId].hasConnection(key)) {
            result.append(dbId);
        }
    }
    return result;
}

int ChatTabManager::findHiddenTabForConnection(const ConnectionKey& key) const
{
    for (auto it = m_tabs.begin(); it != m_tabs.end(); ++it) {
        if (it.value().isHidden && it.value().hasConnection(key)) {
            return it.key();
        }
    }
    return -1;
}

void ChatTabManager::addPaneToTab(int dbId, const ConnectionKey& key, const QString& channelName,
                                   const QUuid& targetNodeId, SplitDirection direction, bool insertFirst)
{
    if (!m_tabs.contains(dbId)) {
        return;
    }

    ChatTab& tab = m_tabs[dbId];

    // Create new leaf for the connection
    QUuid newLeafId = tab.splitTree.createLeaf(key);

    // Create branch replacing target node
    QUuid childA = insertFirst ? newLeafId : targetNodeId;
    QUuid childB = insertFirst ? targetNodeId : newLeafId;
    QUuid branchId = tab.splitTree.createBranch(direction, childA, childB, 0.5);

    // Replace target with branch
    tab.splitTree.replaceNode(targetNodeId, branchId);

    // Subscribe to new connection
    subscribeToLeaf(dbId, key, channelName);

    // Mark account as open in ChannelStore
    if (!key.channelId.isEmpty()) {
        ChannelKey channelKey(key.platform, key.channelId);
        ChannelStore::instance()->markAccountOpen(channelKey, key.accountId, true);
    }

    // Cache channel info
    if (!m_channelCache.contains(key)) {
        Channel channel(key.channelId, channelName, channelName, key.platform);
        m_channelCache[key] = channel;
    }

    // Load emotes for new channel
    loadChannelEmotes(key, channelName);

    // Save updated split tree to database
    m_tabDao->updateSplitTree(tab.dbId, tab.splitTree.toJson());

    emit tabSplitChanged(dbId);
}

void ChatTabManager::replacePaneInTab(int dbId, const QUuid& nodeId, const ConnectionKey& newKey, const QString& channelName)
{
    if (!m_tabs.contains(dbId)) {
        return;
    }

    ChatTab& tab = m_tabs[dbId];
    SplitNodeData* node = tab.splitTree.node(nodeId);
    if (!node || !node->isLeaf()) {
        return;
    }

    // Unsubscribe from old connection
    ConnectionKey oldKey = node->connectionKey;
    unsubscribeFromLeaf(dbId, oldKey);

    // Update ChannelStore for old connection
    if (!oldKey.channelId.isEmpty()) {
        bool otherVisibleExists = false;
        for (int otherId : m_tabOrder) {
            if (otherId == dbId) {
                // Check other leaves in same tab
                QList<QUuid> leaves = m_tabs[otherId].splitTree.allLeaves();
                for (const QUuid& leafId : leaves) {
                    if (leafId == nodeId) continue;
                    const SplitNodeData* leaf = m_tabs[otherId].splitTree.node(leafId);
                    if (leaf && leaf->connectionKey == oldKey) {
                        otherVisibleExists = true;
                        break;
                    }
                }
            } else if (m_tabs[otherId].hasConnection(oldKey)) {
                otherVisibleExists = true;
            }
            if (otherVisibleExists) break;
        }
        if (!otherVisibleExists) {
            ChannelKey channelKey(oldKey.platform, oldKey.channelId);
            ChannelStore::instance()->markAccountOpen(channelKey, oldKey.accountId, false);
        }
    }

    // Update node
    node->connectionKey = newKey;
    node->contentType = contentTypeForKey(newKey, node->contentType);

    // Subscribe to new connection
    subscribeToLeaf(dbId, newKey, channelName);

    // Mark new account as open
    if (!newKey.channelId.isEmpty()) {
        ChannelKey channelKey(newKey.platform, newKey.channelId);
        ChannelStore::instance()->markAccountOpen(channelKey, newKey.accountId, true);
    }

    // Cache channel info
    if (!m_channelCache.contains(newKey)) {
        Channel channel(newKey.channelId, channelName, channelName, newKey.platform);
        m_channelCache[newKey] = channel;
    }

    // Load emotes for new channel
    loadChannelEmotes(newKey, channelName);

    // Save updated split tree
    m_tabDao->updateSplitTree(tab.dbId, tab.splitTree.toJson());

    emit tabSplitChanged(dbId);
}

void ChatTabManager::removePaneFromTab(int dbId, const QUuid& nodeId)
{
    if (!m_tabs.contains(dbId)) {
        return;
    }

    ChatTab& tab = m_tabs[dbId];
    SplitNodeData* node = tab.splitTree.node(nodeId);
    if (!node || !node->isLeaf()) {
        return;
    }

    ConnectionKey removedKey = node->connectionKey;

    // Unsubscribe from this connection
    unsubscribeFromLeaf(dbId, removedKey);

    // Update ChannelStore
    if (!removedKey.channelId.isEmpty()) {
        bool otherVisibleExists = false;
        for (int otherId : m_tabOrder) {
            if (otherId == dbId) {
                QList<QUuid> leaves = m_tabs[otherId].splitTree.allLeaves();
                for (const QUuid& leafId : leaves) {
                    if (leafId == nodeId) continue;
                    const SplitNodeData* leaf = m_tabs[otherId].splitTree.node(leafId);
                    if (leaf && leaf->connectionKey == removedKey) {
                        otherVisibleExists = true;
                        break;
                    }
                }
            } else if (m_tabs[otherId].hasConnection(removedKey)) {
                otherVisibleExists = true;
            }
            if (otherVisibleExists) break;
        }
        if (!otherVisibleExists) {
            ChannelKey channelKey(removedKey.platform, removedKey.channelId);
            ChannelStore::instance()->markAccountOpen(channelKey, removedKey.accountId, false);
        }
    }

    // Find parent
    QUuid parentId = tab.splitTree.findParent(nodeId);

    if (parentId.isNull()) {
        // This is the root - closing last pane closes tab
        closeTab(dbId);
        return;
    }

    // Get sibling
    const SplitNodeData* parent = tab.splitTree.node(parentId);
    QUuid siblingId = (parent->childA == nodeId) ? parent->childB : parent->childA;

    // Replace parent with sibling in grandparent
    QUuid grandparentId = tab.splitTree.findParent(parentId);
    if (grandparentId.isNull()) {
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

    // Save updated split tree
    m_tabDao->updateSplitTree(tab.dbId, tab.splitTree.toJson());

    emit tabSplitChanged(dbId);
}

void ChatTabManager::setSplitTree(int dbId, const SplitTree& tree)
{
    if (!m_tabs.contains(dbId)) {
        return;
    }

    ChatTab& tab = m_tabs[dbId];

    // Find connections in old and new trees
    QSet<ConnectionKey> oldKeys;
    for (const QUuid& leafId : tab.splitTree.allLeaves()) {
        const SplitNodeData* node = tab.splitTree.node(leafId);
        if (node && node->isLeaf()) {
            oldKeys.insert(node->connectionKey);
        }
    }

    QSet<ConnectionKey> newKeys;
    for (const QUuid& leafId : tree.allLeaves()) {
        const SplitNodeData* node = tree.node(leafId);
        if (node && node->isLeaf()) {
            newKeys.insert(node->connectionKey);
        }
    }

    tab.splitTree = tree;

    // Unsubscribe connections that were removed
    for (const ConnectionKey& key : oldKeys - newKeys) {
        unsubscribeFromLeaf(dbId, key);
    }

    // Subscribe connections that were added
    for (const ConnectionKey& key : newKeys - oldKeys) {
        QString channelName = m_channelCache.contains(key) ?
            m_channelCache[key].name() : key.channelId;
        subscribeToLeaf(dbId, key, channelName);
    }

    // Save to database
    m_tabDao->updateSplitTree(tab.dbId, tab.splitTree.toJson());

    emit tabSplitChanged(dbId);
}

Channel ChatTabManager::getChannelForConnection(const ConnectionKey& key) const
{
    if (key.isQuery()) {
        const auto query = MessageQuery::fromKey(key);
        return Channel(key.channelId, query.title(), query.shortTitle(), key.platform);
    }
    return m_channelCache.value(key, Channel());
}

bool ChatTabManager::isChannelLive(const ConnectionKey& key) const
{
    ChannelRecord record = m_channelDao->getChannelByChannelId(key.platform, key.channelId);
    return record.isLive;
}

void ChatTabManager::cacheChannelForConnection(const ConnectionKey& key, const QString& channelName)
{
    if (!m_channelCache.contains(key)) {
        Channel channel(key.channelId, channelName, channelName, key.platform);
        m_channelCache[key] = channel;
    }
}

void ChatTabManager::setTabCustomName(int dbId, const QString& name)
{
    if (!m_tabs.contains(dbId)) return;

    m_tabs[dbId].customName = name;
    m_tabDao->updateCustomName(dbId, name);
    emit tabUpdated(dbId);
}

QStringList ChatTabManager::getTabChannelNames(int dbId) const
{
    QStringList names;
    if (!m_tabs.contains(dbId)) return names;

    const ChatTab& tab = m_tabs[dbId];
    for (const QUuid& leafId : tab.splitTree.allLeaves()) {
        const SplitNodeData* leaf = tab.splitTree.node(leafId);
        if (leaf) {
            Channel channel = getChannelForConnection(leaf->connectionKey);
            QString name = channel.displayName();
            if (name.isEmpty()) {
                name = channel.name();
            }
            if (name.isEmpty()) {
                name = leaf->connectionKey.channelId;
            }
            if (!name.isEmpty()) {
                names.append(name);
            }
        }
    }
    return names;
}

void ChatTabManager::setChannelFavorite(int dbId, bool favorite)
{
    if (!m_tabs.contains(dbId)) {
        return;
    }

    ChatTab& t = m_tabs[dbId];
    ConnectionKey primaryKey = t.primaryConnectionKey();
    if (m_channelCache.contains(primaryKey)) {
        m_channelCache[primaryKey].setFavorite(favorite);
    }

    // Look up channel by platform/channelId to update favorite in sidebar
    ChannelRecord record = m_channelDao->getChannelByChannelId(primaryKey.platform, primaryKey.channelId);
    if (record.id > 0) {
        m_channelDao->setChannelFavorite(record.id, favorite);
    }

    emit tabUpdated(dbId);
}

void ChatTabManager::refreshChannelInfo(int dbId)
{
    Q_UNUSED(dbId)
}

void ChatTabManager::sendMessage(int dbId, const ConnectionKey& key, const QString& message)
{
    ChatTab* t = tab(dbId);
    if (!t || !t->hasConnection(key)) return;
    sendMessage(key, message);
}

void ChatTabManager::sendMessage(const ConnectionKey& key, const QString& message)
{
    ChatConnectionManager::instance()->sendMessage(key, message);
    echoOwnMessage(key, message);
}

void ChatTabManager::sendReply(int dbId, const ConnectionKey& key, const QString& message, const QString& replyToId)
{
    ChatTab* t = tab(dbId);
    if (!t || !t->hasConnection(key)) return;
    sendReply(key, message, replyToId);
}

void ChatTabManager::sendReply(const ConnectionKey& key, const QString& message, const QString& replyToId)
{
    ChatConnectionManager::instance()->sendReply(key, message, replyToId);
    echoOwnMessage(key, message, replyToId);
}

void ChatTabManager::echoOwnMessage(const ConnectionKey& key, const QString& message, const QString& replyToId)
{
    // Twitch doesn't send a message back to the connection it came from
    if (key.accountId <= 0 || key.platform != PlatformType::Twitch) return;
    AccountDao accountDao;
    AccountRecord account = accountDao.getAccountById(key.accountId);
    if (account.userId.isEmpty()) return;

    auto* connections = ChatConnectionManager::instance();
    ChatUser user;
    if (connections->hasCachedSelfUser(key)) {
        user = connections->getCachedSelfUser(key);
    } else {
        user = ChatUser(account.userId, account.username, account.displayName, key.platform);
        user.setColor(QColor("#9147ff"));
    }

    const QString msgId = "sent_" + QUuid::createUuid().toString(QUuid::WithoutBraces);
    ChatMessage chatMsg(msgId, key.channelId, user, message, key.platform);
    chatMsg.setTimestamp(QDateTime::currentDateTime());
    if (!replyToId.isEmpty()) chatMsg.setReplyTo(replyToId, "");
    chatMsg.setFragments(parseMessageFragments(chatMsg, key.channelId));

    connections->logOwnMessage(key, chatMsg);
    connections->appendMessage(key, chatMsg);
    emit messageReceived(key, chatMsg);
}

void ChatTabManager::loadChannelEmotes(const ConnectionKey& key, const QString& channelName)
{
    if (key.isQuery()) return;
    EmoteCache::instance()->loadChannelEmotes(
        key.platform == PlatformType::Kick ? channelName : key.channelId, key.platform);
}

void ChatTabManager::saveTabOrder()
{
    QList<QPair<int, int>> idOrderPairs;
    for (int i = 0; i < m_tabOrder.size(); ++i) {
        idOrderPairs.append(qMakePair(m_tabOrder[i], i));
    }
    m_tabDao->updateTabOrders(idOrderPairs);
}

QList<int> ChatTabManager::getTabsUsingAccount(int accountId) const
{
    QList<int> result;
    for (int dbId : m_tabOrder) {
        if (m_tabs[dbId].accountId == accountId) {
            result.append(dbId);
        }
    }
    return result;
}

void ChatTabManager::updateAccountColor(int accountId, const QColor& color)
{
    for (auto it = m_tabs.begin(); it != m_tabs.end(); ++it) {
        if (it.value().accountId == accountId) {
            it.value().accountColor = color;
            if (m_tabOrder.contains(it.key())) {
                emit tabUpdated(it.key());
            }
        }
    }
}

void ChatTabManager::setTabToAnonymous(int dbId)
{
    if (!m_tabs.contains(dbId)) {
        return;
    }

    ChatTab& t = m_tabs[dbId];

    // Unsubscribe from all current connections
    unsubscribeTab(dbId);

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
    subscribeTab(dbId);

    emit tabUpdated(dbId);
}

QList<int> ChatTabManager::findTabsByConnectionKey(const ConnectionKey& key) const
{
    QList<int> result;
    for (int dbId : m_tabOrder) {
        if (m_tabs[dbId].hasConnection(key)) {
            result.append(dbId);
        }
    }
    return result;
}

void ChatTabManager::subscribeTab(int dbId)
{
    if (!m_tabs.contains(dbId)) {
        return;
    }

    const ChatTab& tab = m_tabs[dbId];
    QList<QUuid> leaves = tab.splitTree.allLeaves();

    for (const QUuid& leafId : leaves) {
        const SplitNodeData* node = tab.splitTree.node(leafId);
        if (node && node->isLeaf()) {
            QString channelName = m_channelCache.contains(node->connectionKey) ?
                m_channelCache[node->connectionKey].name() : node->connectionKey.channelId;
            subscribeToLeaf(dbId, node->connectionKey, channelName);
        }
    }
}

void ChatTabManager::unsubscribeTab(int dbId)
{
    if (!m_tabSubscriptions.contains(dbId)) {
        return;
    }

    QSet<ConnectionKey> keys = m_tabSubscriptions[dbId];
    for (const ConnectionKey& key : keys) {
        ChatConnectionManager::instance()->unsubscribe(dbId, key);
    }
    m_tabSubscriptions[dbId].clear();
}

void ChatTabManager::subscribeToLeaf(int dbId, const ConnectionKey& key, const QString& channelName)
{
    ChatConnectionManager::instance()->subscribe(dbId, key, channelName);
    m_tabSubscriptions[dbId].insert(key);
}

void ChatTabManager::unsubscribeFromLeaf(int dbId, const ConnectionKey& key)
{
    ChatConnectionManager::instance()->unsubscribe(dbId, key);
    if (m_tabSubscriptions.contains(dbId)) {
        m_tabSubscriptions[dbId].remove(key);
    }
}

void ChatTabManager::onMessageReceived(const ConnectionKey& key, const ChatMessage& message)
{
    // Parse emotes and store in connection (shared by all tabs)
    ChatMessage parsedMessage = message;
    parsedMessage.setFragments(parseMessageFragments(parsedMessage, key.channelId));
    ChatConnectionManager::instance()->appendMessage(key, parsedMessage);

    // Emit once - all panes with this key will receive it
    emit messageReceived(key, parsedMessage);
}

void ChatTabManager::onEventReceived(const ConnectionKey& key, ChatEventPtr event)
{
    emit eventReceived(key, event);
}

void ChatTabManager::onConnectionStateChanged(const ConnectionKey& key, ConnectionState state)
{
    emit connectionStateChanged(key, state);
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

    QList<int> tabIds = findTabsByConnectionKey(key);
    for (int id : tabIds) {
        emit channelInfoUpdated(id, key, profileImageUrl, isLive, viewerCount);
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
    QList<int> tabIds = findTabsByConnectionKey(oldKey);
    for (int id : tabIds) {
        ChatTab& tab = m_tabs[id];
        for (const QUuid& leafId : tab.splitTree.allLeaves()) {
            SplitNodeData* leaf = tab.splitTree.node(leafId);
            if (leaf && leaf->connectionKey == oldKey) {
                leaf->connectionKey.channelId = newChannelId;
            }
        }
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
    EmoteCache::instance()->loadChannelEmotes(newChannelId, oldKey.platform);

    emit tabUpdated(tabIds.isEmpty() ? -1 : tabIds.first());
}

void ChatTabManager::onGlobalEmotesLoaded()
{
    qCDebug(lcChat) << "[ChatTabManager] Global emotes loaded, re-parsing all messages";

    QList<ConnectionKey> keys = ChatConnectionManager::instance()->allConnectionKeys();
    for (const ConnectionKey& key : keys) {
        QList<ChatMessage>* messages = ChatConnectionManager::instance()->mutableMessages(key);
        if (messages) {
            for (ChatMessage& msg : *messages) {
                msg.setFragments(parseMessageFragments(msg, key.channelId));
            }
        }

        emit messagesUpdated(key);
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
                    msg.setFragments(parseMessageFragments(msg, channelId));
                }
            }

            emit messagesUpdated(key);
        }
    }
}
