#ifndef VOD_LIST_SESSION_H
#define VOD_LIST_SESSION_H

#include <QDateTime>
#include <QObject>
#include <memory>
#include "core/models/channel_key.h"
#include "core/models/vod.h"

struct VodList;

/**
 * The VODs of a channel as far as they are loaded, and where the user is in them.
 */
class VodListSession : public QObject {
    Q_OBJECT

public:
    // The same one for everybody who holds it
    static std::shared_ptr<VodListSession> get(const ChannelKey& channel);

    void open(const QString& channelName);  // Loads them unless they are recent
    void refresh();
    void loadMore();

    const QList<Vod>& vods() const { return m_vods; }  // Newest first
    int total() const { return m_next.isEmpty() ? int(m_vods.size()) : qMax(m_total, int(m_vods.size())); }
    bool isComplete() const { return m_next.isEmpty(); }
    bool isLoading() const { return m_isLoading; }
    QString error() const { return m_error; }

    int page = 0;
    int scrollPosition = 0;

signals:
    void changed();

private:
    explicit VodListSession(const ChannelKey& channel) : m_channel(channel) {}
    void onLoaded(const VodList& list);

    static constexpr int KEPT_SECONDS = 10 * 60;

    const ChannelKey m_channel;
    QString m_channelName;
    QList<Vod> m_vods;
    QString m_next;  // To load more. Empty: these are all
    int m_total = -1;
    QDateTime m_time;
    bool m_isLoading = false;
    QString m_error;
};

#endif // VOD_LIST_SESSION_H
