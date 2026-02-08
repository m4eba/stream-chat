#include "account_list_model.h"

AccountListModel::AccountListModel(QObject* parent)
    : QAbstractListModel(parent)
{
    connect(AccountManager::instance(), &AccountManager::accountsChanged, this, &AccountListModel::refresh);

    refresh();
}

int AccountListModel::rowCount(const QModelIndex& parent) const
{
    if (parent.isValid()) return 0;
    return m_accounts.size();
}

QVariant AccountListModel::data(const QModelIndex& index, int role) const
{
    if (!index.isValid() || index.row() >= m_accounts.size()) return QVariant();

    const AccountRecord& acc = m_accounts.at(index.row());

    switch (role) {
    case IdRole:
        return acc.id;
    case PlatformRole:
        return platformTypeToString(acc.platform);
    case UserIdRole:
        return acc.userId;
    case UsernameRole:
        return acc.username;
    case DisplayNameRole:
        return acc.displayName;
    case ProfileImageUrlRole:
        return acc.profileImageUrl.toString();
    case IsActiveRole:
        return acc.isActive;
    case ColorRole:
        return acc.color.name();
    default:
        return QVariant();
    }
}

QHash<int, QByteArray> AccountListModel::roleNames() const
{
    QHash<int, QByteArray> roles;
    roles[IdRole] = "accountId";
    roles[PlatformRole] = "platform";
    roles[UserIdRole] = "userId";
    roles[UsernameRole] = "username";
    roles[DisplayNameRole] = "displayName";
    roles[ProfileImageUrlRole] = "profileImageUrl";
    roles[IsActiveRole] = "isActive";
    roles[ColorRole] = "accountColor";
    return roles;
}

void AccountListModel::refresh()
{
    beginResetModel();
    m_accounts = AccountManager::instance()->getAllAccounts();
    endResetModel();
    emit countChanged();
}

void AccountListModel::setActive(int index)
{
    if (index < 0 || index >= m_accounts.size()) return;

    const AccountRecord& acc = m_accounts.at(index);
    AccountManager::instance()->setActiveAccount(acc.platform, acc.id);
}

void AccountListModel::remove(int index)
{
    if (index < 0 || index >= m_accounts.size()) return;

    AccountManager::instance()->deleteAccount(m_accounts.at(index).id);
}

int AccountListModel::accountIdAt(int index) const
{
    if (index < 0 || index >= m_accounts.size()) return 0;
    return m_accounts.at(index).id;
}
