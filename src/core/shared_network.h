#ifndef SHARED_NETWORK_H
#define SHARED_NETWORK_H

#include <QCoreApplication>
#include <QNetworkAccessManager>
#include <QPointer>

// Every manager keeps its own network thread, so objects that exist many times
// (sidebar tiles, chat connections) share this one. Main thread only.
inline QNetworkAccessManager* sharedNetworkManager()
{
    static QPointer<QNetworkAccessManager> manager;
    if (!manager) {
        manager = new QNetworkAccessManager(qApp);
        manager->setAutoDeleteReplies(true);  // Also when the requesting object is gone
    }
    return manager;
}

#endif // SHARED_NETWORK_H
