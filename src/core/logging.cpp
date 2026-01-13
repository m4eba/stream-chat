#include "logging.h"

// Define logging categories (disabled by default)
// Enable with: QT_LOGGING_RULES="streamchat.*=true" ./StreamChat
// Or specific: QT_LOGGING_RULES="streamchat.emotes.7tv=true" ./StreamChat

Q_LOGGING_CATEGORY(lcChat, "streamchat.chat", QtWarningMsg)
Q_LOGGING_CATEGORY(lcEmotes, "streamchat.emotes", QtWarningMsg)
Q_LOGGING_CATEGORY(lcEmotes7TV, "streamchat.emotes.7tv", QtWarningMsg)
Q_LOGGING_CATEGORY(lcEmotesBTTV, "streamchat.emotes.bttv", QtWarningMsg)
Q_LOGGING_CATEGORY(lcEmotesFFZ, "streamchat.emotes.ffz", QtWarningMsg)
Q_LOGGING_CATEGORY(lcTwitch, "streamchat.twitch", QtWarningMsg)
Q_LOGGING_CATEGORY(lcKick, "streamchat.kick", QtWarningMsg)
Q_LOGGING_CATEGORY(lcAuth, "streamchat.auth", QtWarningMsg)
Q_LOGGING_CATEGORY(lcImage, "streamchat.image", QtWarningMsg)
Q_LOGGING_CATEGORY(lcNetwork, "streamchat.network", QtWarningMsg)
Q_LOGGING_CATEGORY(lcPlayer, "streamchat.player", QtWarningMsg)
Q_LOGGING_CATEGORY(lcUI, "streamchat.ui", QtWarningMsg)
