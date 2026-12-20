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
#include <algorithm>

static const QString SENT_MESSAGE_PREFIX = QStringLiteral("sent_");

QSet<ConnectionKey> ChatTab::chats() const
{
    QSet<ConnectionKey> keys;
    for (const ViewKey& view : splitTree.views())
        if (view.isChat()) keys.insert(view.channel);
    return keys;
}

bool ChatTab::follows(const ConnectionKey& channel) const
{
    const auto views = splitTree.views();
    return std::any_of(views.begin(), views.end(), [&](const ViewKey& view) {
        return view.channel == channel && ViewTypes::followsChannel(view);
    });
}

bool ChatTab::canHide() const
{
    const auto views = splitTree.views();
    return std::any_of(views.begin(), views.end(), ViewTypes::followsChannel);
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
    connect(ChatConnectionManager::instance(), &ChatConnectionManager::historyRestored,
            this, &ChatTabManager::onHistoryRestored);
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

    // Load the emotes of each account, and again after a new sign-in
    auto loadAccountEmotes = [] { EmoteCache::instance()->setAccounts(AccountManager::instance()->getAllAccounts()); };
    connect(AccountManager::instance(), &AccountManager::accountsChanged, this, loadAccountEmotes);
    connect(AccountManager::instance(), &AccountManager::authStateChanged, this, loadAccountEmotes);
    loadAccountEmotes();

    // Load saved open tabs
    loadOpenTabs();
}

void ChatTabManager::loadOpenTabs()
{
    for (const TabRecord& record : m_tabDao->getAllTabs()) {
        ChatTab tab;
        tab.dbId = record.id;
        tab.splitTree = SplitTree::fromJson(record.splitTree);
        tab.isHidden = record.isHidden;
        tab.customName = record.customName;

        const auto views = tab.splitTree.views();
        for (const ViewKey& view : views) {
            if (!view.hasChannel()) continue;
            // Channels that aren't in the sidebar only have their ID
            const ConnectionKey& key = view.channel;
            const ChannelRecord channelRecord = m_channelDao->getChannelByChannelId(key.platform, key.channelId);
            m_channelCache[key] = channelRecord.id > 0
                ? m_channelDao->toChannel(channelRecord)
                : Channel(key.channelId, key.channelId, key.channelId, key.platform);
        }

        m_tabs.insert(tab.dbId, tab);
        if (!tab.isHidden) m_tabOrder.append(tab.dbId);

        ViewTypes::updateSessions(m_tabs[tab.dbId].sessions, views);
        updateChats(tab.dbId, {}, tab.chats());
        updateSidebar(views);
        if (!tab.isHidden) emit tabOpened(tab.dbId);
    }

    if (!m_tabOrder.isEmpty()) {
        m_activeTabId = m_tabOrder.first();
        emit activeTabChanged(m_activeTabId);
    }
}

int ChatTabManager::openTab(PlatformType platform, const QString& channelId, const QString& channelName, int accountId, const QUrl& profileImageUrl)
{
    return openTab(ViewKey::chat({platform, channelId, accountId}), channelName, profileImageUrl);
}

int ChatTabManager::openTab(const ViewKey& view, const QString& channelName, const QUrl& profileImageUrl)
{
    const ConnectionKey& key = view.channel;
    if (view.hasChannel()) {
        // Look up channel info from channels table (sidebar entries)
        ChannelRecord channelRecord = m_channelDao->getChannelByChannelId(key.platform, key.channelId);
        Channel channel;
        if (channelRecord.id > 0) {
            channel = m_channelDao->toChannel(channelRecord);
            if (!profileImageUrl.isEmpty()) channel.setProfileImageUrl(profileImageUrl);
        } else {
            // Channel not in sidebar yet, create minimal channel object
            channel = Channel(key.channelId, channelName, channelName, key.platform);
            channel.setProfileImageUrl(profileImageUrl);
        }
        m_channelCache[key] = channel;
    }

    ChatTab tab;
    tab.splitTree.setRootId(tab.splitTree.createLeaf(view));

    // Save tab to database
    TabRecord tabRecord;
    tabRecord.tabOrder = m_tabOrder.size();
    tabRecord.splitTree = tab.splitTree.toJson();
    tab.dbId = m_tabDao->insertTab(tabRecord);

    // Insert into hash and order
    m_tabs.insert(tab.dbId, tab);
    m_tabOrder.append(tab.dbId);

    ViewTypes::updateSessions(m_tabs[tab.dbId].sessions, {view});
    updateChats(tab.dbId, {}, tab.chats());

    if (ViewTypes::followsChannel(view)) {
        const ChannelKey channelKey(key.platform, key.channelId);
        if (!ChannelStore::instance()->hasChannel(channelKey)) {
            // Add to sidebar if not already there
            ChannelStore::instance()->addChannel(channelKey, channelName, channelName, profileImageUrl);
        } else {
            ChannelStore::instance()->setProfileImageUrl(channelKey, profileImageUrl);
        }
    }
    updateSidebar({view});

    emit tabOpened(tab.dbId);
    setActiveTab(tab.dbId);

    return tab.dbId;
}

int ChatTabManager::openView(const ViewKey& view, const QString& channelName, const QUrl& profileImageUrl)
{
    const QList<int> visible = findVisibleTabs(view);
    if (!visible.isEmpty()) {
        const int next = visible[(visible.indexOf(m_activeTabId) + 1) % visible.size()];
        setActiveTab(next);
        return next;
    }
    const int shown = showHiddenTab(view);
    return shown >= 0 ? shown : openTab(view, channelName, profileImageUrl);
}

void ChatTabManager::activateLastTab()
{
    m_activeTabId = m_tabOrder.isEmpty() ? -1 : m_tabOrder.last();
    if (m_activeTabId >= 0) emit activeTabChanged(m_activeTabId);
}

void ChatTabManager::closeTab(int dbId)
{
    if (!m_tabs.contains(dbId)) {
        return;
    }

    // Keeps the sessions until its widgets are gone
    const ChatTab tab = m_tabs.take(dbId);
    m_tabOrder.removeOne(dbId);
    m_tabDao->deleteTab(dbId);

    updateChats(dbId, tab.chats(), {});
    updateSidebar(tab.splitTree.views());

    // Only chats need emotes. The chat of a video may have been closed before, with its emotes still loaded
    for (const ViewKey& view : tab.splitTree.views()) {
        if (!ViewTypes::followsChannel(view)) continue;
        const bool isChatOpen = std::any_of(m_tabs.cbegin(), m_tabs.cend(), [&](const ChatTab& other) {
            const auto chats = other.chats();
            return std::any_of(chats.begin(), chats.end(), [&](const ConnectionKey& key) {
                return key.platform == view.channel.platform && key.channelId == view.channel.channelId;
            });
        });
        if (!isChatOpen) EmoteCache::instance()->unloadChannelEmotes(emoteChannelId(view.channel));
    }

    emit tabClosed(dbId);

    if (m_activeTabId == dbId) activateLastTab();

    saveTabOrder();
}

void ChatTabManager::hideTab(int dbId)
{
    if (!m_tabs.contains(dbId) || !m_tabOrder.contains(dbId)) {
        return;
    }

    ChatTab& tab = m_tabs[dbId];
    tab.isHidden = true;
    m_tabDao->updateHidden(dbId, true);

    // Remove from visible order (its chats stay connected)
    m_tabOrder.removeOne(dbId);
    updateSidebar(tab.splitTree.views());

    emit tabHidden(dbId);

    if (m_activeTabId == dbId) activateLastTab();

    saveTabOrder();
}

int ChatTabManager::showHiddenTab(const ViewKey& view)
{
    const int dbId = findHiddenTab(view);
    if (dbId < 0) return -1;

    ChatTab& tab = m_tabs[dbId];
    tab.isHidden = false;
    m_tabDao->updateHidden(dbId, false);

    m_tabOrder.append(dbId);
    updateSidebar(tab.splitTree.views());

    emit tabOpened(dbId);
    emit tabShown(dbId);

    // Activate the shown tab
    m_activeTabId = dbId;
    emit activeTabChanged(m_activeTabId);

    saveTabOrder();
    return dbId;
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

QList<int> ChatTabManager::findVisibleTabs(const ViewKey& view) const
{
    QList<int> result;
    for (int dbId : m_tabOrder) {
        if (m_tabs[dbId].splitTree.views().contains(view)) result.append(dbId);
    }
    return result;
}

int ChatTabManager::findHiddenTab(const ViewKey& view) const
{
    int sameChannel = -1;
    for (const ChatTab& tab : m_tabs) {
        if (!tab.isHidden) continue;
        if (tab.splitTree.views().contains(view)) return tab.dbId;
        // The sidebar asks for the chat, also if only the video is hidden
        if (view.isChat() && tab.follows(view.channel)) sameChannel = tab.dbId;
    }
    return sameChannel;
}

void ChatTabManager::addPaneToTab(int dbId, const ViewKey& view, const QString& channelName,
                                   const QUuid& targetNodeId, SplitDirection direction, bool insertFirst)
{
    if (!m_tabs.contains(dbId)) return;

    cacheChannel(view.channel, channelName);
    SplitTree tree = m_tabs[dbId].splitTree;
    const QUuid leafId = tree.createLeaf(view);
    tree.replaceNode(targetNodeId, tree.createBranch(direction, insertFirst ? leafId : targetNodeId,
                                                     insertFirst ? targetNodeId : leafId));
    setSplitTree(dbId, tree);
}

void ChatTabManager::replacePaneInTab(int dbId, const QUuid& nodeId, const ViewKey& view, const QString& channelName)
{
    if (!m_tabs.contains(dbId)) return;

    SplitTree tree = m_tabs[dbId].splitTree;
    SplitNodeData* node = tree.node(nodeId);
    if (!node || !node->isLeaf()) return;
    cacheChannel(view.channel, channelName);
    node->view = view;
    setSplitTree(dbId, tree);
}

void ChatTabManager::removePaneFromTab(int dbId, const QUuid& nodeId)
{
    if (!m_tabs.contains(dbId)) return;

    SplitTree tree = m_tabs[dbId].splitTree;
    const SplitNodeData* node = tree.node(nodeId);
    if (!node || !node->isLeaf()) return;
    if (tree.removeLeaf(nodeId)) setSplitTree(dbId, tree);
    else closeTab(dbId);  // It was the last pane
}

void ChatTabManager::setSplitTree(int dbId, const SplitTree& tree)
{
    if (!m_tabs.contains(dbId)) {
        return;
    }

    ChatTab& tab = m_tabs[dbId];
    const auto previousViews = tab.splitTree.views();
    const auto previousChats = tab.chats();
    tab.splitTree = tree;

    ViewTypes::updateSessions(tab.sessions, tree.views());
    updateChats(dbId, previousChats, tab.chats());
    updateSidebar(previousViews + tree.views());

    // Save to database
    m_tabDao->updateSplitTree(tab.dbId, tab.splitTree.toJson());

    emit tabSplitChanged(dbId);
}

void ChatTabManager::updateChats(int dbId, const QSet<ConnectionKey>& previous, const QSet<ConnectionKey>& current)
{
    auto* connections = ChatConnectionManager::instance();
    for (const ConnectionKey& key : previous - current) connections->unsubscribe(dbId, key);
    for (const ConnectionKey& key : current - previous) {
        connections->subscribe(dbId, key, m_channelCache.contains(key) ? m_channelCache[key].name() : key.channelId);
        loadEmotes(key);
    }
}

void ChatTabManager::updateSidebar(const QList<ViewKey>& views)
{
    QSet<ConnectionKey> open, hidden;
    for (const ChatTab& tab : std::as_const(m_tabs)) {
        if (!tab.isHidden) {
            open += tab.chats();
            continue;
        }
        for (const ViewKey& view : tab.splitTree.views())
            if (ViewTypes::followsChannel(view)) hidden.insert(view.channel);
    }
    for (const ViewKey& view : views) {
        if (!ViewTypes::followsChannel(view)) continue;
        const ConnectionKey& key = view.channel;
        ChannelStore::instance()->markAccountOpen({key.platform, key.channelId}, key.accountId, open.contains(key));
        ChannelStore::instance()->markAccountHidden({key.platform, key.channelId}, key.accountId, hidden.contains(key));
    }
}

// Kick's emotes are listed by the name of the channel
QString ChatTabManager::emoteChannelId(const ConnectionKey& key) const
{
    return key.platform == PlatformType::Kick ? m_channelCache.value(key).name() : key.channelId;
}

void ChatTabManager::loadEmotes(const ConnectionKey& key)
{
    EmoteCache::instance()->loadChannelEmotes(emoteChannelId(key), key.platform);
}

Channel ChatTabManager::getChannelForConnection(const ConnectionKey& key) const
{
    return m_channelCache.value(key, Channel());
}

bool ChatTabManager::isChannelLive(const ConnectionKey& key) const
{
    ChannelRecord record = m_channelDao->getChannelByChannelId(key.platform, key.channelId);
    return record.isLive;
}

QString ChatTabManager::channelName(const ConnectionKey& key) const
{
    const Channel channel = getChannelForConnection(key);
    if (!channel.displayName().isEmpty()) return channel.displayName();
    return channel.name().isEmpty() ? key.channelId : channel.name();
}

void ChatTabManager::cacheChannel(const ConnectionKey& key, const QString& channelName)
{
    if (key.channelId.isEmpty() || m_channelCache.contains(key)) return;
    m_channelCache[key] = Channel(key.channelId, channelName, channelName, key.platform);
}

void ChatTabManager::setTabCustomName(int dbId, const QString& name)
{
    if (!m_tabs.contains(dbId)) return;

    m_tabs[dbId].customName = name;
    m_tabDao->updateCustomName(dbId, name);
    emit tabUpdated(dbId);
}

QStringList ChatTabManager::tabTitles(int dbId) const
{
    QStringList titles;
    for (const ViewKey& view : m_tabs.value(dbId).splitTree.views())
        titles.append(ViewTypes::title(view, channelName(view.channel)));
    return titles;
}

void ChatTabManager::setChannelFavorite(int dbId, bool favorite)
{
    if (!m_tabs.contains(dbId)) {
        return;
    }

    ChatTab& t = m_tabs[dbId];
    ConnectionKey primaryKey = t.mainView().channel;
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

void ChatTabManager::sendMessage(const ConnectionKey& key, const QString& message)
{
    ChatConnectionManager::instance()->sendMessage(key, message);

    // Local echo for Twitch (IRC doesn't support echo-message cap)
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

            QString msgId = SENT_MESSAGE_PREFIX + QString::number(QDateTime::currentMSecsSinceEpoch());
            ChatMessage chatMsg(msgId, key.channelId, user, message, key.platform);
            chatMsg.setTimestamp(QDateTime::currentDateTime());
            parseMessageEmotes(chatMsg, key);

            ChatConnectionManager::instance()->appendMessage(key, chatMsg);
            emit messageReceived(key, chatMsg);
        }
    }
}

void ChatTabManager::sendReply(const ConnectionKey& key, const QString& message, const QString& replyToId)
{
    ChatConnectionManager::instance()->sendReply(key, message, replyToId);

    // Local echo for Twitch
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

            QString msgId = SENT_MESSAGE_PREFIX + QString::number(QDateTime::currentMSecsSinceEpoch());
            ChatMessage chatMsg(msgId, key.channelId, user, message, key.platform);
            chatMsg.setTimestamp(QDateTime::currentDateTime());
            chatMsg.setReplyTo(replyToId, "");
            parseMessageEmotes(chatMsg, key);

            ChatConnectionManager::instance()->appendMessage(key, chatMsg);
            emit messageReceived(key, chatMsg);
        }
    }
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
        for (const ViewKey& view : m_tabs[dbId].splitTree.views()) {
            if (view.channel.accountId != accountId) continue;
            result.append(dbId);
            break;
        }
    }
    return result;
}

void ChatTabManager::setAccountToAnonymous(int dbId, int accountId)
{
    if (!m_tabs.contains(dbId)) return;

    SplitTree tree = m_tabs[dbId].splitTree;
    for (const QUuid& leafId : tree.allLeaves()) {
        ConnectionKey& key = tree.node(leafId)->view.channel;
        if (key.accountId != accountId) continue;
        const QString name = channelName(key);
        key.accountId = 0;
        cacheChannel(key, name);
    }
    setSplitTree(dbId, tree);
}

void ChatTabManager::onMessageReceived(const ConnectionKey& key, const ChatMessage& message)
{
    // Parse emotes and store in connection (shared by all tabs)
    ChatMessage parsedMessage = message;
    parseMessageEmotes(parsedMessage, key);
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
        ChannelStore::instance()->setProfileImageUrl({key.platform, key.channelId}, profileImageUrl);
        // Update live status in sidebar
        m_channelDao->updateLiveStatus(record.id, isLive, viewerCount, record.gameName, record.streamTitle);
    }

    for (int id : std::as_const(m_tabOrder)) {
        if (m_tabs[id].follows(key)) emit channelInfoUpdated(id, key, profileImageUrl, isLive, viewerCount);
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
    ConnectionKey newKey = oldKey;
    newKey.channelId = newChannelId;
    QList<int> tabIds;
    for (ChatTab& tab : m_tabs) {
        if (!tab.splitTree.replaceChannel(oldKey, newKey)) continue;
        ViewTypes::updateSessions(tab.sessions, tab.splitTree.views());
        m_tabDao->updateSplitTree(tab.dbId, tab.splitTree.toJson());
        tabIds.append(tab.dbId);
    }

    // Update channel cache with new key
    if (m_channelCache.contains(oldKey)) {
        Channel channel = m_channelCache.take(oldKey);
        channel.setId(newChannelId);
        m_channelCache.insert(newKey, channel);
    }

    // Now load channel emotes with the correct numeric ID
    EmoteCache::instance()->loadChannelEmotes(newChannelId, oldKey.platform);

    // Builds the panes anew, which still have the old key
    for (int id : std::as_const(tabIds)) emit tabSplitChanged(id);
}

void ChatTabManager::onGlobalEmotesLoaded()
{
    qCDebug(lcChat) << "[ChatTabManager] Global emotes loaded, re-parsing all messages";

    QList<ConnectionKey> keys = ChatConnectionManager::instance()->allConnectionKeys();
    for (const ConnectionKey& key : keys) {
        reparseMessages(key);
    }
}

void ChatTabManager::onChannelEmotesLoaded(const QString& channelId)
{
    qCDebug(lcChat) << "[ChatTabManager] Channel emotes loaded for:" << channelId;

    QList<ConnectionKey> keys = ChatConnectionManager::instance()->allConnectionKeys();
    for (const ConnectionKey& key : keys) {
        if (key.channelId == channelId) {
            reparseMessages(key);
        }
    }
}

void ChatTabManager::onHistoryRestored(const ConnectionKey& key)
{
    // Not messageReceived: these are not new, so no tab lights up for them
    reparseMessages(key);
}

void ChatTabManager::reparseMessages(const ConnectionKey& key)
{
    if (QList<ChatMessage>* messages = ChatConnectionManager::instance()->mutableMessages(key)) {
        for (ChatMessage& message : *messages) {
            parseMessageEmotes(message, key);
        }
    }
    emit messagesUpdated(key);
}

void ChatTabManager::parseMessageEmotes(ChatMessage& message, const ConnectionKey& key)
{
    // The account's own emotes only count in what it sent from here. Twitch
    // marks the emotes in all other messages.
    const int senderAccountId = message.id().startsWith(SENT_MESSAGE_PREFIX) ? key.accountId : 0;
    QString text = message.rawContent();
    std::vector<MessageFragment> newFragments;

    // Handle /me action messages
    QString processText = text;
    if (processText.startsWith("\x01" "ACTION ") && processText.endsWith("\x01")) {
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

                Emote emote = EmoteCache::instance()->findEmote(word, key.channelId, senderAccountId);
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
