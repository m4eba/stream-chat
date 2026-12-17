#include "channel_live_indicator.h"
#include "services/channel_store.h"

ChannelLiveIndicator::ChannelLiveIndicator(const Channel& channel, QWidget* parent)
    : QWidget(parent)
    , m_channels{ChannelKey(channel.platform(), channel.id())}
{
    setObjectName("channelLiveIndicator");
    setFixedSize(6, 6);
    setStyleSheet("background-color: #eb0400; border-radius: 3px;");

    auto* store = ChannelStore::instance();
    connect(store, &ChannelStore::liveStatusChanged, this, [this](const ChannelKey& key) {
        if (m_channels.contains(key)) refresh();
    });
    connect(store, &ChannelStore::channelAdded, this, [this](const ChannelKey& key) {
        if (m_channels.contains(key)) refresh();
    });
    connect(store, &ChannelStore::channelKeyChanged, this,
            [this](const ChannelKey& oldKey, const ChannelKey& newKey) {
        for (auto& key : m_channels) {
            if (key == oldKey) key = newKey;
        }
        if (m_primary == oldKey) m_primary = newKey;
        refresh();
    });
    setChannel(channel);
}

void ChannelLiveIndicator::setChannel(const Channel& channel)
{
    m_primary = ChannelKey(channel.platform(), channel.id());
    m_fallbackLive = channel.isLive();
    refresh();
}

void ChannelLiveIndicator::setChannels(const QList<ChannelKey>& channels)
{
    m_channels = channels;
    refresh();
}

void ChannelLiveIndicator::refresh()
{
    for (const auto& key : m_channels) {
        const auto* channel = ChannelStore::instance()->channel(key);
        if (channel ? channel->isLive : (key == m_primary && m_fallbackLive)) {
            show();
            return;
        }
    }
    hide();
}
