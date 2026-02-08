#include "channel_list_model.h"
#include "services/chat_tab_manager.h"

ChannelListModel::ChannelListModel(QObject* parent)
    : QAbstractListModel(parent)
{
    auto* store = ChannelStore::instance();

    connect(store, &ChannelStore::channelAdded, this, &ChannelListModel::onChannelAdded);
    connect(store, &ChannelStore::channelRemoved, this, &ChannelListModel::onChannelRemoved);
    connect(store, &ChannelStore::channelUpdated, this, &ChannelListModel::onChannelUpdated);
    connect(store, &ChannelStore::liveStatusChanged, this, &ChannelListModel::onLiveStatusChanged);
}

int ChannelListModel::rowCount(const QModelIndex& parent) const
{
    if (parent.isValid()) return 0;
    return ChannelStore::instance()->channelCount();
}

QVariant ChannelListModel::data(const QModelIndex& index, int role) const
{
    if (!index.isValid()) return QVariant();

    const auto& channels = ChannelStore::instance()->channels();
    if (index.row() >= channels.size()) return QVariant();

    const SidebarChannel& ch = channels.at(index.row());

    switch (role) {
    case PlatformRole:
        return platformTypeToString(ch.key.platform);
    case ChannelIdRole:
        return ch.key.channelId;
    case NameRole:
        return ch.name;
    case DisplayNameRole:
        return ch.displayName;
    case ProfileImageUrlRole:
        return ch.profileImageUrl.toString();
    case IsFavoriteRole:
        return ch.isFavorite;
    case IsLiveRole:
        return ch.isLive;
    case ViewerCountRole:
        return ch.viewerCount;
    case GameNameRole:
        return ch.gameName;
    case StreamTitleRole:
        return ch.streamTitle;
    case HasOpenTabsRole:
        return ChannelStore::instance()->hasOpenTabs(ch.key);
    default:
        return QVariant();
    }
}

QHash<int, QByteArray> ChannelListModel::roleNames() const
{
    QHash<int, QByteArray> roles;
    roles[PlatformRole] = "platform";
    roles[ChannelIdRole] = "channelId";
    roles[NameRole] = "name";
    roles[DisplayNameRole] = "displayName";
    roles[ProfileImageUrlRole] = "profileImageUrl";
    roles[IsFavoriteRole] = "isFavorite";
    roles[IsLiveRole] = "isLive";
    roles[ViewerCountRole] = "viewerCount";
    roles[GameNameRole] = "gameName";
    roles[StreamTitleRole] = "streamTitle";
    roles[HasOpenTabsRole] = "hasOpenTabs";
    return roles;
}

void ChannelListModel::refresh()
{
    beginResetModel();
    endResetModel();
    emit countChanged();
}

void ChannelListModel::openChannel(int index, int accountId)
{
    const auto& channels = ChannelStore::instance()->channels();
    if (index < 0 || index >= channels.size()) return;

    const SidebarChannel& ch = channels.at(index);
    ChatTabManager::instance()->openTab(ch.key.platform, ch.key.channelId, ch.displayName, accountId);
}

void ChannelListModel::setFavorite(int index, bool favorite)
{
    const auto& channels = ChannelStore::instance()->channels();
    if (index < 0 || index >= channels.size()) return;

    ChannelStore::instance()->setFavorite(channels.at(index).key, favorite);
}

void ChannelListModel::removeChannel(int index)
{
    const auto& channels = ChannelStore::instance()->channels();
    if (index < 0 || index >= channels.size()) return;

    ChannelStore::instance()->removeChannel(channels.at(index).key);
}

void ChannelListModel::onChannelAdded(const ChannelKey& key)
{
    Q_UNUSED(key)
    int newRow = ChannelStore::instance()->channelCount() - 1;
    beginInsertRows(QModelIndex(), newRow, newRow);
    endInsertRows();
    emit countChanged();
}

void ChannelListModel::onChannelRemoved(const ChannelKey& key)
{
    Q_UNUSED(key)
    // Channel already removed, just reset
    beginResetModel();
    endResetModel();
    emit countChanged();
}

void ChannelListModel::onChannelUpdated(const ChannelKey& key)
{
    int idx = findIndex(key);
    if (idx >= 0) {
        emit dataChanged(index(idx), index(idx));
    }
}

void ChannelListModel::onLiveStatusChanged(const ChannelKey& key)
{
    int idx = findIndex(key);
    if (idx >= 0) {
        emit dataChanged(index(idx), index(idx), {IsLiveRole, ViewerCountRole, GameNameRole, StreamTitleRole});
    }
}

int ChannelListModel::findIndex(const ChannelKey& key) const
{
    const auto& channels = ChannelStore::instance()->channels();
    for (int i = 0; i < channels.size(); ++i) {
        if (channels[i].key == key) {
            return i;
        }
    }
    return -1;
}
