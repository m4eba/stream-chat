#ifndef ACCOUNT_LIST_MODEL_H
#define ACCOUNT_LIST_MODEL_H

#include <QAbstractListModel>
#include <QQmlEngine>
#include "services/account_manager.h"

/**
 * QML model for the account list.
 */
class AccountListModel : public QAbstractListModel {
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(int count READ count NOTIFY countChanged)

public:
    enum Roles {
        IdRole = Qt::UserRole + 1,
        PlatformRole,
        UserIdRole,
        UsernameRole,
        DisplayNameRole,
        ProfileImageUrlRole,
        IsActiveRole,
        ColorRole
    };
    Q_ENUM(Roles)

    explicit AccountListModel(QObject* parent = nullptr);

    int rowCount(const QModelIndex& parent = QModelIndex()) const override;
    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;
    QHash<int, QByteArray> roleNames() const override;

    int count() const { return m_accounts.size(); }

    Q_INVOKABLE void refresh();
    Q_INVOKABLE void setActive(int index);
    Q_INVOKABLE void remove(int index);
    Q_INVOKABLE int accountIdAt(int index) const;

signals:
    void countChanged();

private:
    QList<AccountRecord> m_accounts;
};

#endif // ACCOUNT_LIST_MODEL_H
