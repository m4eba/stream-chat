#include "message_fragments.h"
#include "emotes/emote_cache.h"
#include "emotes/twemoji.h"
#include <QRegularExpression>
#include <algorithm>

std::vector<MessageFragment> parseMessageFragments(const ChatMessage& message, const QString& channelId,
                                                   bool withEmotes, int senderAccountId)
{
    QString text = message.rawContent();
    std::vector<MessageFragment> newFragments;
    // Punctuation after the name ("@user," or "@user's") is not part of it
    static const QRegularExpression mentionPattern(
        "^@([\\w-]*\\w)(.*)$", QRegularExpression::UseUnicodePropertiesOption);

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
                    // A space at the end was already added with the word before it
                    if (i < words.size() - 1) pendingText += " ";
                    continue;
                }

                const Emote emote = withEmotes ? EmoteCache::instance()->findEmote(word, channelId, senderAccountId) : Emote();
                const auto mention = mentionPattern.match(word);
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
                else if (mention.hasMatch()) {
                    if (!pendingText.isEmpty()) {
                        newFragments.push_back(MessageFragment::createText(pendingText));
                        pendingText.clear();
                    }
                    newFragments.push_back(MessageFragment::createMention(mention.captured(1)));
                    pendingText = mention.captured(2);
                    if (i < words.size() - 1) pendingText += " ";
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

    return newFragments;
}

std::vector<MessageFragment> parseLiveFragments(const ChatMessage& message, const ConnectionKey& chat)
{
    // Twitch marks the emotes in all other messages
    return parseMessageFragments(message, chat.channelId, true, message.isSentFromHere() ? chat.accountId : 0);
}

QString withEmoteTags(const QString& message, PlatformType platform, const QString& emoteChannelId, int accountId)
{
    if (platform != PlatformType::Kick) return message;
    constexpr int KICK_MESSAGE_LIMIT = 500;  // The names of emotes stay names where their tags would exceed it
    qsizetype length = message.size();
    QStringList words = message.split(' ');
    for (QString& word : words) {
        const Emote emote = EmoteCache::instance()->findEmote(word, emoteChannelId, accountId);
        if (!emote.isValid() || emote.provider() != EmoteProvider::Kick) continue;
        const QString tag = QString("[emote:%1:%2]").arg(emote.id(), emote.code());
        if (length + tag.size() - word.size() > KICK_MESSAGE_LIMIT) continue;
        length += tag.size() - word.size();
        word = tag;
    }
    return words.join(' ');
}
