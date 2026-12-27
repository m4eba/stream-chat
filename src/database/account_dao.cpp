#include "account_dao.h"
#include "database.h"
#include <QSqlQuery>
#include <QSqlError>
#include <QDebug>

AccountDao::AccountDao(QObject* parent)
    : QObject(parent)
{
}

QList<AccountRecord> AccountDao::getAllAccounts()
{
    QList<AccountRecord> accounts;
    QSqlQuery query(Database::instance()->db());

    query.exec("SELECT id, platform, user_id, username, display_name, access_token, "
               "refresh_token, expires_at, profile_image_url, is_active, color FROM accounts");

    while (query.next()) {
        AccountRecord record;
        record.id = query.value(0).toInt();
        record.platform = platformTypeFromString(query.value(1).toString());
        record.userId = query.value(2).toString();
        record.username = query.value(3).toString();
        record.displayName = query.value(4).toString();
        record.accessToken = query.value(5).toString();
        record.refreshToken = query.value(6).toString();
        record.expiresAt = QDateTime::fromSecsSinceEpoch(query.value(7).toLongLong());
        record.profileImageUrl = QUrl(query.value(8).toString());
        record.isActive = query.value(9).toBool();
        record.color = QColor::fromRgba(query.value(10).toUInt());
        accounts.append(record);
    }

    return accounts;
}

QList<AccountRecord> AccountDao::getAccountsByPlatform(PlatformType platform)
{
    QList<AccountRecord> accounts;
    QSqlQuery query(Database::instance()->db());

    query.prepare("SELECT id, platform, user_id, username, display_name, access_token, "
                  "refresh_token, expires_at, profile_image_url, is_active, color FROM accounts "
                  "WHERE platform = ?");
    query.addBindValue(platformTypeToString(platform));
    query.exec();

    while (query.next()) {
        AccountRecord record;
        record.id = query.value(0).toInt();
        record.platform = platformTypeFromString(query.value(1).toString());
        record.userId = query.value(2).toString();
        record.username = query.value(3).toString();
        record.displayName = query.value(4).toString();
        record.accessToken = query.value(5).toString();
        record.refreshToken = query.value(6).toString();
        record.expiresAt = QDateTime::fromSecsSinceEpoch(query.value(7).toLongLong());
        record.profileImageUrl = QUrl(query.value(8).toString());
        record.isActive = query.value(9).toBool();
        record.color = QColor::fromRgba(query.value(10).toUInt());
        accounts.append(record);
    }

    return accounts;
}

AccountRecord AccountDao::getActiveAccount(PlatformType platform)
{
    QSqlQuery query(Database::instance()->db());

    query.prepare("SELECT id, platform, user_id, username, display_name, access_token, "
                  "refresh_token, expires_at, profile_image_url, is_active, color FROM accounts "
                  "WHERE platform = ? AND is_active = 1 LIMIT 1");
    query.addBindValue(platformTypeToString(platform));
    query.exec();

    if (query.next()) {
        AccountRecord record;
        record.id = query.value(0).toInt();
        record.platform = platformTypeFromString(query.value(1).toString());
        record.userId = query.value(2).toString();
        record.username = query.value(3).toString();
        record.displayName = query.value(4).toString();
        record.accessToken = query.value(5).toString();
        record.refreshToken = query.value(6).toString();
        record.expiresAt = QDateTime::fromSecsSinceEpoch(query.value(7).toLongLong());
        record.profileImageUrl = QUrl(query.value(8).toString());
        record.isActive = query.value(9).toBool();
        record.color = QColor::fromRgba(query.value(10).toUInt());
        return record;
    }

    return AccountRecord();
}

AccountRecord AccountDao::getAccountById(int id)
{
    QSqlQuery query(Database::instance()->db());

    query.prepare("SELECT id, platform, user_id, username, display_name, access_token, "
                  "refresh_token, expires_at, profile_image_url, is_active, color FROM accounts "
                  "WHERE id = ?");
    query.addBindValue(id);
    query.exec();

    if (query.next()) {
        AccountRecord record;
        record.id = query.value(0).toInt();
        record.platform = platformTypeFromString(query.value(1).toString());
        record.userId = query.value(2).toString();
        record.username = query.value(3).toString();
        record.displayName = query.value(4).toString();
        record.accessToken = query.value(5).toString();
        record.refreshToken = query.value(6).toString();
        record.expiresAt = QDateTime::fromSecsSinceEpoch(query.value(7).toLongLong());
        record.profileImageUrl = QUrl(query.value(8).toString());
        record.isActive = query.value(9).toBool();
        record.color = QColor::fromRgba(query.value(10).toUInt());
        return record;
    }

    return AccountRecord();
}

AccountRecord AccountDao::getAccountByUserId(PlatformType platform, const QString& userId)
{
    QSqlQuery query(Database::instance()->db());

    query.prepare("SELECT id, platform, user_id, username, display_name, access_token, "
                  "refresh_token, expires_at, profile_image_url, is_active, color FROM accounts "
                  "WHERE platform = ? AND user_id = ?");
    query.addBindValue(platformTypeToString(platform));
    query.addBindValue(userId);
    query.exec();

    if (query.next()) {
        AccountRecord record;
        record.id = query.value(0).toInt();
        record.platform = platformTypeFromString(query.value(1).toString());
        record.userId = query.value(2).toString();
        record.username = query.value(3).toString();
        record.displayName = query.value(4).toString();
        record.accessToken = query.value(5).toString();
        record.refreshToken = query.value(6).toString();
        record.expiresAt = QDateTime::fromSecsSinceEpoch(query.value(7).toLongLong());
        record.profileImageUrl = QUrl(query.value(8).toString());
        record.isActive = query.value(9).toBool();
        record.color = QColor::fromRgba(query.value(10).toUInt());
        return record;
    }

    return AccountRecord();
}

int AccountDao::insertAccount(const AccountRecord& account)
{
    QSqlQuery query(Database::instance()->db());

    query.prepare("INSERT INTO accounts (platform, user_id, username, display_name, "
                  "access_token, refresh_token, expires_at, profile_image_url, is_active, color) "
                  "VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?)");
    query.addBindValue(platformTypeToString(account.platform));
    query.addBindValue(account.userId);
    query.addBindValue(account.username);
    query.addBindValue(account.displayName);
    query.addBindValue(account.accessToken);
    query.addBindValue(account.refreshToken);
    query.addBindValue(account.expiresAt.toSecsSinceEpoch());
    query.addBindValue(account.profileImageUrl.toString());
    query.addBindValue(account.isActive ? 1 : 0);
    query.addBindValue(account.color.rgba());

    if (!query.exec()) {
        qWarning() << "Failed to insert account:" << query.lastError().text();
        return -1;
    }

    int id = query.lastInsertId().toInt();
    emit accountsChanged();
    return id;
}

bool AccountDao::updateAccount(const AccountRecord& account)
{
    QSqlQuery query(Database::instance()->db());

    query.prepare("UPDATE accounts SET username = ?, display_name = ?, "
                  "access_token = ?, refresh_token = ?, expires_at = ?, "
                  "profile_image_url = ?, is_active = ?, color = ?, "
                  "updated_at = strftime('%s', 'now') WHERE id = ?");
    query.addBindValue(account.username);
    query.addBindValue(account.displayName);
    query.addBindValue(account.accessToken);
    query.addBindValue(account.refreshToken);
    query.addBindValue(account.expiresAt.toSecsSinceEpoch());
    query.addBindValue(account.profileImageUrl.toString());
    query.addBindValue(account.isActive ? 1 : 0);
    query.addBindValue(account.color.rgba());
    query.addBindValue(account.id);

    if (!query.exec()) {
        qWarning() << "Failed to update account:" << query.lastError().text();
        return false;
    }

    emit accountsChanged();
    return true;
}

bool AccountDao::setProfileImageUrl(int id, const QUrl& url)
{
    QSqlQuery query(Database::instance()->db());
    query.prepare("UPDATE accounts SET profile_image_url = ?, updated_at = strftime('%s', 'now') WHERE id = ?");
    query.addBindValue(url.toString());
    query.addBindValue(id);

    if (!query.exec()) {
        qWarning() << "Failed to update profile image:" << query.lastError().text();
        return false;
    }

    emit accountsChanged();
    return true;
}

bool AccountDao::deleteAccount(int id)
{
    QSqlQuery query(Database::instance()->db());

    query.prepare("DELETE FROM accounts WHERE id = ?");
    query.addBindValue(id);

    if (!query.exec()) {
        qWarning() << "Failed to delete account:" << query.lastError().text();
        return false;
    }

    emit accountsChanged();
    return true;
}

bool AccountDao::setActiveAccount(PlatformType platform, int accountId)
{
    if (accountId < 0) return false;
    if (accountId > 0) {
        const auto account = getAccountById(accountId);
        if (account.id <= 0 || account.platform != platform) return false;
    }
    auto& database = Database::instance()->db();
    if (!database.transaction()) return false;
    QSqlQuery query(database);
    query.prepare("UPDATE accounts SET is_active = CASE WHEN id = ? THEN 1 ELSE 0 END WHERE platform = ?");
    query.addBindValue(accountId);
    query.addBindValue(platformTypeToString(platform));
    if (!query.exec() || !database.commit()) {
        database.rollback();
        return false;
    }
    emit activeAccountChanged(platform);
    return true;
}

bool AccountDao::updateTokens(int id, const QString& accessToken, const QString& refreshToken, const QDateTime& expiresAt)
{
    QSqlQuery query(Database::instance()->db());

    query.prepare("UPDATE accounts SET access_token = ?, refresh_token = ?, expires_at = ?, "
                  "updated_at = strftime('%s', 'now') WHERE id = ?");
    query.addBindValue(accessToken);
    query.addBindValue(refreshToken);
    query.addBindValue(expiresAt.toSecsSinceEpoch());
    query.addBindValue(id);

    if (!query.exec()) {
        qWarning() << "Failed to update tokens:" << query.lastError().text();
        return false;
    }

    return true;
}

QString AccountDao::kickSession(int id)
{
    QSqlQuery query(Database::instance()->db());
    query.prepare("SELECT token FROM kick_sessions WHERE account_id = ?");
    query.addBindValue(id);
    return query.exec() && query.next() ? query.value(0).toString() : QString();
}

bool AccountDao::setKickSession(int id, const QString& token)
{
    QSqlQuery query(Database::instance()->db());
    query.prepare(token.isEmpty() ? "DELETE FROM kick_sessions WHERE account_id = ?"
                                  : "INSERT OR REPLACE INTO kick_sessions (account_id, token) VALUES (?, ?)");
    query.addBindValue(id);
    if (!token.isEmpty()) query.addBindValue(token);

    if (!query.exec()) {
        qWarning() << "Failed to update the Kick session:" << query.lastError().text();
        return false;
    }

    emit accountsChanged();
    return true;
}

AuthenticatedAuthStatePtr AccountDao::toAuthState(const AccountRecord& record)
{
    return std::make_shared<AuthenticatedAuthState>(
        record.platform,
        record.userId,
        record.username,
        record.displayName,
        record.accessToken,
        record.refreshToken,
        record.expiresAt,
        record.profileImageUrl
    );
}
