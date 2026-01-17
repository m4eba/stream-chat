#include "chat_tab_manager.h"
#include "account_manager.h"
#include "core/logging.h"
#include "settings_manager.h"
#include "database/account_dao.h"
#include "providers/twitch/twitch_chat_provider.h"
#include "providers/kick/kick_chat_provider.h"
#include "emotes/twemoji.h"
#include <QRegularExpression>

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

        // Load account color if account exists
        if (record.accountId > 0) {
            AccountRecord account = accountDao.getAccountById(record.accountId);
            tab.accountColor = account.color;
        }

        // Create provider and connect
        tab.provider = createProvider(record.platform);
        if (tab.provider) {
            // Use specific account's auth state if accountId is set
            if (record.accountId > 0) {
                AccountRecord account = accountDao.getAccountById(record.accountId);
                tab.provider->setAuthState(accountDao.toAuthState(account));
            } else {
                tab.provider->setAuthState(AccountManager::instance()->getAuthState(record.platform));
            }

            connect(tab.provider, &ChatProvider::messageReceived,
                    this, &ChatTabManager::onMessageReceived);
            connect(tab.provider, &ChatProvider::eventReceived,
                    this, &ChatTabManager::onEventReceived);
            connect(tab.provider, &ChatProvider::connectionStateChanged,
                    this, &ChatTabManager::onConnectionStateChanged);
            connect(tab.provider, &ChatProvider::selfUserUpdated,
                    this, &ChatTabManager::onSelfUserUpdated);
            connect(tab.provider, &ChatProvider::channelInfoUpdated,
                    this, &ChatTabManager::onChannelInfoUpdated);

            // Connect to channel
            tab.provider->connectToChannel(record.channelId, record.name);
        }

        m_tabs.append(tab);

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
    // Check if tab already exists with the same channel AND account
    // Allow opening same channel with different accounts
    for (int i = 0; i < m_tabs.size(); ++i) {
        if (m_tabs[i].channel.id() == channelId &&
            m_tabs[i].channel.platform() == platform &&
            m_tabs[i].accountId == accountId) {
            setActiveTabIndex(i);
            return i;
        }
    }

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

    // Load account color if account exists
    if (accountId > 0) {
        AccountRecord account = accountDao.getAccountById(accountId);
        tab.accountColor = account.color;
    }

    // Create provider
    tab.provider = createProvider(platform);
    if (tab.provider) {
        // Use specific account's auth state if accountId is set
        if (accountId > 0) {
            AccountRecord account = accountDao.getAccountById(accountId);
            tab.provider->setAuthState(accountDao.toAuthState(account));
        } else {
            tab.provider->setAuthState(AccountManager::instance()->getAuthState(platform));
        }

        connect(tab.provider, &ChatProvider::messageReceived,
                this, &ChatTabManager::onMessageReceived);
        connect(tab.provider, &ChatProvider::eventReceived,
                this, &ChatTabManager::onEventReceived);
        connect(tab.provider, &ChatProvider::connectionStateChanged,
                this, &ChatTabManager::onConnectionStateChanged);
        connect(tab.provider, &ChatProvider::selfUserUpdated,
                this, &ChatTabManager::onSelfUserUpdated);
        connect(tab.provider, &ChatProvider::channelInfoUpdated,
                this, &ChatTabManager::onChannelInfoUpdated);

        tab.provider->connectToChannel(channelId, channelName);
    }

    m_tabs.append(tab);
    int index = m_tabs.size() - 1;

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

    // Disconnect and cleanup provider
    if (tab.provider) {
        tab.provider->disconnectFromChannel();
        tab.provider->deleteLater();
    }

    // Update database
    m_channelDao->setChannelOpen(tab.dbId, false);

    // Unload channel emotes (use name for Kick since emote API needs slug)
    QString emoteChannelId = (tab.channel.platform() == PlatformType::Kick) ? tab.channel.name() : tab.channel.id();
    EmoteCache::instance()->unloadChannelEmotes(emoteChannelId);

    m_tabs.removeAt(index);
    emit tabClosed(index);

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
    if (t && t->provider) {
        t->provider->sendMessage(message);

        // Display sent message locally for Twitch (IRC doesn't echo back)
        if (t->accountId > 0 && t->channel.platform() == PlatformType::Twitch) {
            AccountDao accountDao;
            AccountRecord account = accountDao.getAccountById(t->accountId);
            if (!account.userId.isEmpty()) {
                ChatUser user;
                if (t->hasCachedSelfUser) {
                    user = t->cachedSelfUser;
                } else {
                    user = ChatUser(account.userId, account.username, account.displayName, t->channel.platform());
                    user.setColor(QColor("#9147ff"));
                }

                QString msgId = QString("sent_%1").arg(QDateTime::currentMSecsSinceEpoch());
                ChatMessage chatMsg(msgId, t->channel.id(), user, message, t->channel.platform());
                chatMsg.setTimestamp(QDateTime::currentDateTime());
                parseMessageEmotes(chatMsg, t->channel.id());

                t->messages.append(chatMsg);
                emit messageReceived(index, chatMsg);
            }
        }
    }
}

void ChatTabManager::sendReply(int index, const QString& message, const QString& replyToId)
{
    ChatTab* t = tab(index);
    if (t && t->provider) {
        t->provider->sendReply(message, replyToId);

        // Display sent message locally for Twitch (IRC doesn't echo back)
        if (t->accountId > 0 && t->channel.platform() == PlatformType::Twitch) {
            AccountDao accountDao;
            AccountRecord account = accountDao.getAccountById(t->accountId);
            if (!account.userId.isEmpty()) {
                ChatUser user;
                if (t->hasCachedSelfUser) {
                    user = t->cachedSelfUser;
                } else {
                    user = ChatUser(account.userId, account.username, account.displayName, t->channel.platform());
                    user.setColor(QColor("#9147ff"));
                }

                QString msgId = QString("sent_%1").arg(QDateTime::currentMSecsSinceEpoch());
                ChatMessage chatMsg(msgId, t->channel.id(), user, message, t->channel.platform());
                chatMsg.setTimestamp(QDateTime::currentDateTime());
                chatMsg.setReplyTo(replyToId, "");
                parseMessageEmotes(chatMsg, t->channel.id());

                t->messages.append(chatMsg);
                emit messageReceived(index, chatMsg);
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

    ChatTab& tab = m_tabs[index];

    // Update account ID
    tab.accountId = 0;
    tab.accountColor = QColor();

    // Update database record
    ChannelRecord record = m_channelDao->getChannelById(tab.dbId);
    if (record.id > 0) {
        record.accountId = 0;
        m_channelDao->updateChannel(record);
    }

    // Reconnect with anonymous auth
    if (tab.provider) {
        tab.provider->disconnectFromChannel();
        tab.provider->setAuthState(AccountManager::instance()->getAuthState(tab.channel.platform()));
        tab.provider->connectToChannel(tab.channel.id(), tab.channel.name());
    }

    emit tabUpdated(index);
}

ChatProvider* ChatTabManager::createProvider(PlatformType platform)
{
    switch (platform) {
        case PlatformType::Twitch: {
            auto* provider = new TwitchChatProvider(this);
            provider->setClientId(SettingsManager::instance()->twitchClientId());
            return provider;
        }
        case PlatformType::Kick:
            return new KickChatProvider(this);
        case PlatformType::YouTube:
            return nullptr; // Not implemented
    }
    return nullptr;
}

int ChatTabManager::findTabByProvider(ChatProvider* provider) const
{
    for (int i = 0; i < m_tabs.size(); ++i) {
        if (m_tabs[i].provider == provider) {
            return i;
        }
    }
    return -1;
}

void ChatTabManager::onMessageReceived(const ChatMessage& message)
{
    ChatProvider* provider = qobject_cast<ChatProvider*>(sender());
    int index = findTabByProvider(provider);

    if (index >= 0) {
        ChatMessage parsedMessage = message;
        parseMessageEmotes(parsedMessage, m_tabs[index].channel.id());

        // Cache user info if this message is from the logged-in account
        // This allows sent messages to have correct badges and color
        if (m_tabs[index].accountId > 0) {
            AccountDao accountDao;
            AccountRecord account = accountDao.getAccountById(m_tabs[index].accountId);
            if (message.user().id() == account.userId ||
                message.user().username().toLower() == account.username.toLower()) {
                m_tabs[index].cachedSelfUser = message.user();
                m_tabs[index].hasCachedSelfUser = true;
            }
        }

        // Check message history limit
        int limit = SettingsManager::instance()->messageHistoryLimit();
        if (m_tabs[index].messages.size() >= limit) {
            m_tabs[index].messages.removeFirst();
        }

        m_tabs[index].messages.append(parsedMessage);
        emit messageReceived(index, parsedMessage);
    }
}

void ChatTabManager::onEventReceived(ChatEventPtr event)
{
    ChatProvider* provider = qobject_cast<ChatProvider*>(sender());
    int index = findTabByProvider(provider);

    if (index >= 0) {
        // Handle timeout/ban tracking
        if (event->type() == ChatEventType::Timeout || event->type() == ChatEventType::Ban) {
            QString odDd;
            if (auto* timeout = dynamic_cast<TimeoutEvent*>(event.data())) {
                odDd = timeout->userId();
            } else if (auto* ban = dynamic_cast<BanEvent*>(event.data())) {
                odDd = ban->userId();
            }

            if (!odDd.isEmpty()) {
                m_tabs[index].timedOutUsers.insert(odDd);
            }
        } else if (event->type() == ChatEventType::Unban) {
            if (auto* unban = dynamic_cast<UnbanEvent*>(event.data())) {
                m_tabs[index].timedOutUsers.remove(unban->userId());
            }
        } else if (event->type() == ChatEventType::MessageDeleted) {
            if (auto* deleted = dynamic_cast<MessageDeletedEvent*>(event.data())) {
                // Mark message as deleted
                for (ChatMessage& msg : m_tabs[index].messages) {
                    if (msg.id() == deleted->messageId()) {
                        msg.setDeleted(true);
                        break;
                    }
                }
            }
        } else if (event->type() == ChatEventType::ChatCleared) {
            // Clear all messages
            m_tabs[index].messages.clear();
        }

        emit eventReceived(index, event);
    }
}

void ChatTabManager::onConnectionStateChanged(ConnectionState state)
{
    ChatProvider* provider = qobject_cast<ChatProvider*>(sender());
    int index = findTabByProvider(provider);

    if (index >= 0) {
        m_tabs[index].connectionState = state;
        emit connectionStateChanged(index, state);
    }
}

void ChatTabManager::onSelfUserUpdated(const ChatUser& user)
{
    ChatProvider* provider = qobject_cast<ChatProvider*>(sender());
    int index = findTabByProvider(provider);

    if (index >= 0) {
        // Cache the user info for sent messages (badges, color, etc.)
        m_tabs[index].cachedSelfUser = user;
        m_tabs[index].hasCachedSelfUser = true;
    }
}

void ChatTabManager::onChannelInfoUpdated(const QUrl& profileImageUrl, bool isLive, int viewerCount)
{
    ChatProvider* provider = qobject_cast<ChatProvider*>(sender());
    int index = findTabByProvider(provider);

    if (index >= 0) {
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

    // Re-parse all messages in all tabs
    for (int i = 0; i < m_tabs.size(); ++i) {
        ChatTab& tab = m_tabs[i];
        for (ChatMessage& msg : tab.messages) {
            parseMessageEmotes(msg, tab.channel.id());
        }
        emit messagesUpdated(i);
    }
}

void ChatTabManager::onChannelEmotesLoaded(const QString& channelId)
{
    qCDebug(lcChat) << "[7TV:9] ChatTabManager::onChannelEmotesLoaded for channelId:" << channelId;

    // Find tabs for this channel and re-parse their messages
    for (int i = 0; i < m_tabs.size(); ++i) {
        ChatTab& tab = m_tabs[i];
        qCDebug(lcChat) << "[7TV:10] Tab" << i << "has channel.id():" << tab.channel.id();
        if (tab.channel.id() == channelId) {
            qCDebug(lcChat) << "[7TV:11] Match! Re-parsing" << tab.messages.size() << "messages";
            for (ChatMessage& msg : tab.messages) {
                parseMessageEmotes(msg, channelId);
            }
            qCDebug(lcChat) << "[7TV:12] Emitting messagesUpdated for tab" << i;
            emit messagesUpdated(i);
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
