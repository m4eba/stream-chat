#ifndef SHARED_NETWORK_H
#define SHARED_NETWORK_H

#include <QCoreApplication>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QPointer>

// Every manager keeps its own network thread, so objects that exist many times
// (sidebar tiles, chat connections) share this one. Main thread only.
inline QPointer<QNetworkAccessManager>& sharedNetworkInstance()
{
    static QPointer<QNetworkAccessManager> manager;
    return manager;
}

inline QNetworkAccessManager* sharedNetworkManager()
{
    QPointer<QNetworkAccessManager>& manager = sharedNetworkInstance();
    if (!manager) {
        manager = new QNetworkAccessManager(qApp);
        manager->setAutoDeleteReplies(true);  // Also when the requesting object is gone
    }
    return manager;
}

// The server doesn't have it or doesn't give it. Trying again is pointless, unlike after other errors
inline bool isRefused(const QNetworkReply& reply)
{
    const int status = reply.attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    return status >= 400 && status < 500;
}

// Must run before QApplication is destroyed, because the network thread still uses it
inline void shutdownSharedNetwork()
{
    delete sharedNetworkInstance();
}

#endif // SHARED_NETWORK_H
