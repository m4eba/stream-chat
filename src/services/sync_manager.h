#ifndef SYNC_MANAGER_H
#define SYNC_MANAGER_H

#include <QObject>
#include "sync_payload.h"

/**
 * Copies channels and logins from the desktop to the phone.
 */
class SyncManager : public QObject {
    Q_OBJECT

public:
    static SyncManager* instance();

    // Desktop: what the codes contain
    SyncPayload createPayload(bool includeAccounts) const;

    // Phone: saves scanned data. Ends with importCompleted() or importFailed().
    void importData(const QByteArray& data);

signals:
    // Only counts what the phone did not have yet
    void importCompleted(int accountsImported, int channelsImported);
    void importFailed(const QString& error);

private:
    explicit SyncManager(QObject* parent = nullptr);
    bool importAccount(const SyncPayload::Account& account);
};

#endif // SYNC_MANAGER_H
