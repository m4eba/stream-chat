#include "chat_tab_manager.h"
#include "chat_connection_manager.h"
#include "account_manager.h"
#include "core/logging.h"
#include "settings_manager.h"
#include "database/account_dao.h"
#include "emotes/twemoji.h"
#include <QRegularExpression>

// ChatTab method implementations
const QList<ChatMessage>& ChatTab::messages() const
{
    return ChatConnectionManager::instance()->messages(connectionKey);
}

const QSet<QString>& ChatTab::timedOutUsers() const
{
    static const QSet<QString> empty;
    const ChatConnection* conn = ChatConnectionManager::instance()->getConnection(connectionKey);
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

    // Load global emotes
    EmoteCache::instance()->loadGlobalEmotes();

    // Load saved open tabs
    loadOpenTabs();
}

void ChatTabManager::loadOpenTabs()
{
    QList<ChannelRecord> openChannels = m_channelDao->getOpenChannels();
    AccountDao accountDao;

    for (const ChannelRecord& record : openChannels) {
        ChatTab tab;
        tab.dbId = record.id;
        tab.channel = m_channelDao->toChannel(record);
        tab.accountId = record.accountId;

        // Set up connection key
        tab.connectionKey.platform = record.platform;
        tab.connectionKey.channelId = record.channelId;
        tab.connectionKey.accountId = record.accountId;

        // Load account color if account exists
        if (record.accountId > 0) {
            AccountRecord account = accountDao.getAccountById(record.accountId);
            tab.accountColor = account.color;
        }

        m_tabs.append(tab);
        int tabIndex = m_tabs.size() - 1;

        // Subscribe to connection (creates if needed)
        ChatConnectionManager::instance()->subscribe(tabIndex, tab.connectionKey, record.name);

        // Load channel emotes (use name for Kick since emote API needs slug)
        QString emoteChannelId = (record.platform == PlatformType::Kick) ? record.name : record.channelId;
        EmoteCache::instance()->loadChannelEmotes(emoteChannelId);
    }

    if (!m_tabs.isEmpty()) {
        m_activeTabIndex = 0;
    }
}

int ChatTabManager::openTab(PlatformType platform, const QString& channelId, const QString& channelName, int accountId, const QUrl& profileImageUrl)
{
    // Note: We now allow multiple tabs with the same channel+account
    // They will share the same underlying connection

    AccountDao accountDao;

    // Create or get channel from database (unique by platform + channelId + accountId)
    ChannelRecord record = m_channelDao->getChannelByChannelIdAndAccount(platform, channelId, accountId);
    if (record.id == 0) {
        // No existing record for this channel+account combination - create new
        record.platform = platform;
        record.channelId = channelId;
        record.name = channelName;
        record.displayName = channelName;
        record.profileImageUrl = profileImageUrl;
        record.isOpen = true;
        record.tabOrder = m_tabs.size();
        record.accountId = accountId;
        record.id = m_channelDao->insertChannel(record);
    } else {
        m_channelDao->setChannelOpen(record.id, true);
        m_channelDao->updateTabOrder(record.id, m_tabs.size());
        // Update profile image if changed (only if new URL is not empty)
        if (!profileImageUrl.isEmpty() && record.profileImageUrl != profileImageUrl) {
            record.profileImageUrl = profileImageUrl;
            m_channelDao->updateChannel(record);
        }
    }

    ChatTab tab;
    tab.dbId = record.id;
    tab.channel = m_channelDao->toChannel(record);
    tab.accountId = accountId;

    // Set up connection key
    tab.connectionKey.platform = platform;
    tab.connectionKey.channelId = channelId;
    tab.connectionKey.accountId = accountId;

    // Load account color if account exists
    if (accountId > 0) {
        AccountRecord account = accountDao.getAccountById(accountId);
        tab.accountColor = account.color;
    }

    m_tabs.append(tab);
    int index = m_tabs.size() - 1;

    // Subscribe to connection (creates if needed, or joins existing)
    ChatConnectionManager::instance()->subscribe(index, tab.connectionKey, channelName);

    // Get current connection state
    const ChatConnection* conn = ChatConnectionManager::instance()->getConnection(tab.connectionKey);
    if (conn) {
        m_tabs[index].connectionState = conn->state;
    }

    // Load channel emotes (use name for Kick since emote API needs slug)
    QString emoteChannelId = (platform == PlatformType::Kick) ? channelName : channelId;
    EmoteCache::instance()->loadChannelEmotes(emoteChannelId);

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

    // Unsubscribe from connection (will close connection if no subscribers left)
    ChatConnectionManager::instance()->unsubscribe(index, tab.connectionKey);

    // Update database
    m_channelDao->setChannelOpen(tab.dbId, false);

    // Check if any other tabs still use this channel's emotes
    bool otherTabsUseChannel = false;
    for (int i = 0; i < m_tabs.size(); ++i) {
        if (i != index && m_tabs[i].channel.id() == tab.channel.id() &&
            m_tabs[i].channel.platform() == tab.channel.platform()) {
            otherTabsUseChannel = true;
            break;
        }
    }

    // Only unload emotes if no other tabs use this channel
    if (!otherTabsUseChannel) {
        QString emoteChannelId = (tab.channel.platform() == PlatformType::Kick) ? tab.channel.name() : tab.channel.id();
        EmoteCache::instance()->unloadChannelEmotes(emoteChannelId);
    }

    m_tabs.removeAt(index);
    emit tabClosed(index);

    // Update subscriber IDs in connection manager for tabs that shifted
    for (int i = index; i < m_tabs.size(); ++i) {
        // Re-subscribe with new index (old subscription auto-cleaned on tab removal)
        ChatConnectionManager::instance()->unsubscribe(i + 1, m_tabs[i].connectionKey);
        ChatConnectionManager::instance()->subscribe(i, m_tabs[i].connectionKey, m_tabs[i].channel.name());
    }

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

void ChatTabManager::setChannelFavorite(int index, bool favorite)
{
    if (index < 0 || index >= m_tabs.size()) {
        return;
    }

    ChatTab& t = m_tabs[index];
    t.channel.setFavorite(favorite);
    m_channelDao->setChannelFavorite(t.dbId, favorite);
    emit tabUpdated(index);
}

void ChatTabManager::refreshChannelInfo(int index)
{
    // Would use Twitch API to refresh channel info
    Q_UNUSED(index)
}

void ChatTabManager::sendMessage(int index, const QString& message)
{
    ChatTab* t = tab(index);
    if (!t) return;

    ChatConnectionManager::instance()->sendMessage(t->connectionKey, message);

    // Display sent message locally for Twitch (IRC doesn't echo back)
    if (t->accountId > 0 && t->channel.platform() == PlatformType::Twitch) {
        AccountDao accountDao;
        AccountRecord account = accountDao.getAccountById(t->accountId);
        if (!account.userId.isEmpty()) {
            ChatUser user;
            if (ChatConnectionManager::instance()->hasCachedSelfUser(t->connectionKey)) {
                user = ChatConnectionManager::instance()->getCachedSelfUser(t->connectionKey);
            } else {
                user = ChatUser(account.userId, account.username, account.displayName, t->channel.platform());
                user.setColor(QColor("#9147ff"));
            }

            QString msgId = QString("sent_%1").arg(QDateTime::currentMSecsSinceEpoch());
            ChatMessage chatMsg(msgId, t->channel.id(), user, message, t->channel.platform());
            chatMsg.setTimestamp(QDateTime::currentDateTime());
            parseMessageEmotes(chatMsg, t->channel.id());

            ChatConnectionManager::instance()->appendMessage(t->connectionKey, chatMsg);

            // Emit to all tabs using this connection
            QList<int> tabIndices = findTabsByConnectionKey(t->connectionKey);
            for (int tabIdx : tabIndices) {
                emit messageReceived(tabIdx, chatMsg);
            }
        }
    }
}

void ChatTabManager::sendReply(int index, const QString& message, const QString& replyToId)
{
    ChatTab* t = tab(index);
    if (!t) return;

    ChatConnectionManager::instance()->sendReply(t->connectionKey, message, replyToId);

    // Display sent message locally for Twitch (IRC doesn't echo back)
    if (t->accountId > 0 && t->channel.platform() == PlatformType::Twitch) {
        AccountDao accountDao;
        AccountRecord account = accountDao.getAccountById(t->accountId);
        if (!account.userId.isEmpty()) {
            ChatUser user;
            if (ChatConnectionManager::instance()->hasCachedSelfUser(t->connectionKey)) {
                user = ChatConnectionManager::instance()->getCachedSelfUser(t->connectionKey);
            } else {
                user = ChatUser(account.userId, account.username, account.displayName, t->channel.platform());
                user.setColor(QColor("#9147ff"));
            }

            QString msgId = QString("sent_%1").arg(QDateTime::currentMSecsSinceEpoch());
            ChatMessage chatMsg(msgId, t->channel.id(), user, message, t->channel.platform());
            chatMsg.setTimestamp(QDateTime::currentDateTime());
            chatMsg.setReplyTo(replyToId, "");
            parseMessageEmotes(chatMsg, t->channel.id());

            ChatConnectionManager::instance()->appendMessage(t->connectionKey, chatMsg);

            // Emit to all tabs using this connection
            QList<int> tabIndices = findTabsByConnectionKey(t->connectionKey);
            for (int tabIdx : tabIndices) {
                emit messageReceived(tabIdx, chatMsg);
            }
        }
    }
}

void ChatTabManager::saveTabOrder()
{
    for (int i = 0; i < m_tabs.size(); ++i) {
        m_channelDao->updateTabOrder(m_tabs[i].dbId, i);
    }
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

    // Unsubscribe from old connection
    ChatConnectionManager::instance()->unsubscribe(index, t.connectionKey);

    // Update account ID and connection key
    t.accountId = 0;
    t.accountColor = QColor();
    t.connectionKey.accountId = 0;

    // Update database record
    ChannelRecord record = m_channelDao->getChannelById(t.dbId);
    if (record.id > 0) {
        record.accountId = 0;
        m_channelDao->updateChannel(record);
    }

    // Subscribe to new connection (anonymous)
    ChatConnectionManager::instance()->subscribe(index, t.connectionKey, t.channel.name());

    emit tabUpdated(index);
}

QList<int> ChatTabManager::findTabsByConnectionKey(const ConnectionKey& key) const
{
    QList<int> result;
    for (int i = 0; i < m_tabs.size(); ++i) {
        if (m_tabs[i].connectionKey == key) {
            result.append(i);
        }
    }
    return result;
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
        emit messageReceived(index, parsedMessage);
    }
}

void ChatTabManager::onEventReceived(const ConnectionKey& key, ChatEventPtr event)
{
    // Event handling (timeout/ban tracking, message deletion, etc.) is done in ChatConnectionManager
    // Just forward to all tabs using this connection
    QList<int> tabIndices = findTabsByConnectionKey(key);
    for (int index : tabIndices) {
        emit eventReceived(index, event);
    }
}

void ChatTabManager::onConnectionStateChanged(const ConnectionKey& key, ConnectionState state)
{
    QList<int> tabIndices = findTabsByConnectionKey(key);

    for (int index : tabIndices) {
        m_tabs[index].connectionState = state;
        emit connectionStateChanged(index, state);
    }
}

void ChatTabManager::onSelfUserUpdated(const ConnectionKey& key, const ChatUser& user)
{
    Q_UNUSED(key)
    Q_UNUSED(user)
    // Self user is now cached in ChatConnectionManager
}

void ChatTabManager::onChannelInfoUpdated(const ConnectionKey& key, const QUrl& profileImageUrl, bool isLive, int viewerCount)
{
    QList<int> tabIndices = findTabsByConnectionKey(key);

    for (int index : tabIndices) {
        // Update the channel's profile image URL
        if (!profileImageUrl.isEmpty()) {
            m_tabs[index].channel.setProfileImageUrl(profileImageUrl);

            // Update database
            ChannelRecord record = m_channelDao->getChannelById(m_tabs[index].dbId);
            if (record.id > 0 && record.profileImageUrl.isEmpty()) {
                record.profileImageUrl = profileImageUrl;
                m_channelDao->updateChannel(record);
            }
        }

        // Emit signal for sidebar to update
        emit channelInfoUpdated(index, profileImageUrl, isLive, viewerCount);
    }
}

void ChatTabManager::onGlobalEmotesLoaded()
{
    qCDebug(lcChat) << "[ChatTabManager] Global emotes loaded, re-parsing all messages";

    // Re-parse all messages in all connections
    QList<ConnectionKey> keys = ChatConnectionManager::instance()->allConnectionKeys();
    for (const ConnectionKey& key : keys) {
        QList<ChatMessage>* messages = ChatConnectionManager::instance()->mutableMessages(key);
        if (messages) {
            for (ChatMessage& msg : *messages) {
                parseMessageEmotes(msg, key.channelId);
            }
        }

        // Notify all tabs using this connection
        QList<int> tabIndices = findTabsByConnectionKey(key);
        for (int index : tabIndices) {
            emit messagesUpdated(index);
        }
    }
}

void ChatTabManager::onChannelEmotesLoaded(const QString& channelId)
{
    qCDebug(lcChat) << "[7TV:9] ChatTabManager::onChannelEmotesLoaded for channelId:" << channelId;

    // Re-parse messages in connections for this channel
    QList<ConnectionKey> keys = ChatConnectionManager::instance()->allConnectionKeys();
    for (const ConnectionKey& key : keys) {
        if (key.channelId == channelId) {
            QList<ChatMessage>* messages = ChatConnectionManager::instance()->mutableMessages(key);
            if (messages) {
                qCDebug(lcChat) << "[7TV:11] Re-parsing" << messages->size() << "messages for connection";
                for (ChatMessage& msg : *messages) {
                    parseMessageEmotes(msg, channelId);
                }
            }

            // Notify all tabs using this connection
            QList<int> tabIndices = findTabsByConnectionKey(key);
            for (int index : tabIndices) {
                qCDebug(lcChat) << "[7TV:12] Emitting messagesUpdated for tab" << index;
                emit messagesUpdated(index);
            }
        }
    }
}

void ChatTabManager::parseMessageEmotes(ChatMessage& message, const QString& channelId)
{
    QString text = message.rawContent();
    std::vector<MessageFragment> newFragments;

    // Handle /me action messages - strip the ACTION markers
    QString processText = text;
    if (processText.startsWith("\x01ACTION ") && processText.endsWith("\x01")) {
        processText = processText.mid(8, processText.length() - 9);
    }

    // Get platform native emote positions (sorted by start position)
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

        // First, find all emoji in the text
        QList<EmojiMatch> emojiMatches = Twemoji::findEmoji(txt);

        // Process text segment by segment (text, emoji, text, emoji, etc.)
        int currentPos = 0;
        int emojiIdx = 0;

        auto processTextSegment = [&](const QString& segment) {
            if (segment.isEmpty()) return;

            // Split text into words and check for third-party emotes, links, mentions
            QStringList words = segment.split(' ');
            QString pendingText;

            for (int i = 0; i < words.size(); ++i) {
                const QString& word = words[i];
                if (word.isEmpty()) {
                    pendingText += " ";
                    continue;
                }

                // Check for third-party emote
                Emote emote = EmoteCache::instance()->findEmote(word, channelId);
                if (emote.isValid()) {
                    if (!pendingText.isEmpty()) {
                        newFragments.push_back(MessageFragment::createText(pendingText));
                        pendingText.clear();
                    }
                    newFragments.push_back(MessageFragment::createEmote(emote, word));
                    if (i < words.size() - 1) pendingText = " ";
                }
                // Check for URL
                else if (word.startsWith("http://") || word.startsWith("https://")) {
                    if (!pendingText.isEmpty()) {
                        newFragments.push_back(MessageFragment::createText(pendingText));
                        pendingText.clear();
                    }
                    newFragments.push_back(MessageFragment::createLink(word));
                    if (i < words.size() - 1) pendingText = " ";
                }
                // Check for mention
                else if (word.startsWith("@") && word.length() > 1) {
                    if (!pendingText.isEmpty()) {
                        newFragments.push_back(MessageFragment::createText(pendingText));
                        pendingText.clear();
                    }
                    newFragments.push_back(MessageFragment::createMention(word.mid(1)));
                    if (i < words.size() - 1) pendingText = " ";
                }
                // Regular text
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
                // Add emoji as emote
                const EmojiMatch& emoji = emojiMatches[emojiIdx];
                QString emojiText = txt.mid(emoji.startPos, emoji.length);

                // Create emote for emoji
                Emote emojiEmote(emoji.codepoints, emojiText, EmoteProvider::Twitch,
                                 emoji.url, emoji.url, emoji.url, false, false);
                newFragments.push_back(MessageFragment::createEmote(emojiEmote, emojiText));

                currentPos = emoji.startPos + emoji.length;
                emojiIdx++;
            } else {
                // Find next emoji or end
                int nextEmojiPos = txt.length();
                if (emojiIdx < emojiMatches.size()) {
                    nextEmojiPos = emojiMatches[emojiIdx].startPos;
                }

                // Process text before next emoji
                QString textSegment = txt.mid(currentPos, nextEmojiPos - currentPos);
                processTextSegment(textSegment);
                currentPos = nextEmojiPos;
            }
        }
    };

    // Process text with platform native emotes
    while (currentPos < processText.length()) {
        // Check if we're at a native emote position
        if (nativeEmoteIdx < nativeEmotes.size() &&
            currentPos == nativeEmotes[nativeEmoteIdx].startPos) {

            const NativeEmotePosition& ep = nativeEmotes[nativeEmoteIdx];
            QString emoteCode = processText.mid(ep.startPos, ep.endPos - ep.startPos + 1);
            QString id = ep.emoteId;

            // Create emote with platform-specific CDN URLs
            QUrl url1x, url2x, url4x;
            EmoteProvider provider;

            bool isAnimated = false;
            if (platform == PlatformType::Kick) {
                // Kick emotes use files.kick.com CDN
                // Mark as animated since Kick emotes can be GIFs (we don't know until loaded)
                QString kickUrl = QString("https://files.kick.com/emotes/%1/fullsize").arg(id);
                url1x = url2x = url4x = QUrl(kickUrl);
                provider = EmoteProvider::Kick;
                isAnimated = true;  // Treat all Kick emotes as potentially animated
            } else {
                // Twitch emotes use jtvnw.net CDN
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
            // Find the next native emote or end of string
            int nextEmotePos = processText.length();
            if (nativeEmoteIdx < nativeEmotes.size()) {
                nextEmotePos = nativeEmotes[nativeEmoteIdx].startPos;
            }

            // Extract text before the next emote
            QString textSegment = processText.mid(currentPos, nextEmotePos - currentPos);
            addTextFragment(textSegment);
            currentPos = nextEmotePos;
        }
    }

    message.setFragments(newFragments);
}
