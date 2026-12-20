#include "vod_list_session.h"
#include <QHash>
#include <algorithm>
#include "vod_api.h"

std::shared_ptr<VodListSession> VodListSession::get(const ChannelKey& channel)
{
    static QHash<ChannelKey, std::weak_ptr<VodListSession>> sessions;
    auto session = sessions.value(channel).lock();
    if (!session) sessions[channel] = session = std::shared_ptr<VodListSession>(new VodListSession(channel));
    return session;
}

void VodListSession::open(const QString& channelName)
{
    m_channelName = channelName;
    if (!m_time.isValid() || m_time.secsTo(QDateTime::currentDateTime()) > KEPT_SECONDS) refresh();
}

void VodListSession::refresh()
{
    if (m_isLoading) return;
    m_vods.clear();
    m_next.clear();
    m_total = -1;
    m_time = QDateTime::currentDateTime();
    page = scrollPosition = 0;
    loadMore();
}

void VodListSession::loadMore()
{
    if (m_isLoading) return;
    m_isLoading = true;
    m_error.clear();
    emit changed();
    VodApi::list(m_channel, m_channelName, m_next, this, [this](const VodList& list) { onLoaded(list); });
}

void VodListSession::onLoaded(const VodList& list)
{
    m_isLoading = false;
    m_error = list.error;
    if (m_error.isEmpty()) m_next = list.next;
    else if (m_vods.isEmpty()) m_time = {};  // Opening it again tries again
    if (list.total >= 0) m_total = list.total;
    for (const Vod& vod : list.vods) {
        const bool isKnown = std::any_of(m_vods.cbegin(), m_vods.cend(),
                                         [&](const Vod& known) { return known.id == vod.id; });
        if (!isKnown) m_vods.append(vod);
    }
    emit changed();
}
