#ifndef LANGUAGE_CHIP_H
#define LANGUAGE_CHIP_H

#include <QPushButton>
#include "core/models/channel_key.h"

// Shows the language in which messages are sent to a chat, and lets the user choose another one
class LanguageChip : public QPushButton {
    Q_OBJECT

public:
    LanguageChip(const ChannelKey& channel, const QString& channelName, QWidget* parent = nullptr);

    // Chosen by the user, otherwise that of the stream. Empty if it isn't known
    static QString language(const ChannelKey& channel, const QString& channelName);

    void openMenu();

private:
    void updateText();
    static QString streamLanguage(const ChannelKey& channel);

    const ChannelKey m_channel;
    const QString m_channelName;
};

#endif // LANGUAGE_CHIP_H
