#ifndef LIVE_STATUS_SERVICE_H
#define LIVE_STATUS_SERVICE_H

#include <QObject>
#include <QTimer>
#include <QNetworkAccessManager>
#include "core/models/channel_key.h"

/**
 * Service that polls for live status of channels.
 * Used on mobile where the desktop sidebar's live polling isn't available.
 */
class LiveStatusService : public QObject {
    Q_OBJECT

public:
    static LiveStatusService* instance();

    void start();
    void stop();
    void refreshNow();

    void setPollingInterval(int msec);

signals:
    void liveStatusUpdated();

private:
    explicit LiveStatusService(QObject* parent = nullptr);

    void pollTwitchStreams();
    void pollKickStreams();

    QTimer* m_pollTimer = nullptr;
    QNetworkAccessManager* m_networkManager = nullptr;
    int m_pollingInterval = 60000;  // 60 seconds default

    // Client ID for unauthenticated stream status (public API)
    static const QString TWITCH_CLIENT_ID;
};

#endif // LIVE_STATUS_SERVICE_H
