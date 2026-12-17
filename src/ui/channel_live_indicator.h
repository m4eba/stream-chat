#ifndef CHANNEL_LIVE_INDICATOR_H
#define CHANNEL_LIVE_INDICATOR_H

#include <QWidget>
#include <QList>
#include "core/models/channel.h"
#include "core/models/channel_key.h"

class ChannelLiveIndicator : public QWidget {
public:
    explicit ChannelLiveIndicator(const Channel& channel, QWidget* parent = nullptr);
    void setChannel(const Channel& channel);
    void setChannels(const QList<ChannelKey>& channels);

private:
    void refresh();
    QList<ChannelKey> m_channels;
    ChannelKey m_primary;
    bool m_fallbackLive = false;
};

#endif
