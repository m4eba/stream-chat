#ifndef CHANNEL_LIST_MODEL_H
#define CHANNEL_LIST_MODEL_H

#include <QAbstractListModel>
#include <QQmlEngine>
#include "services/channel_store.h"

/**
 * QML model for the channel sidebar list.
 */
class ChannelListModel : public QAbstractListModel {
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(int count READ count NOTIFY countChanged)

public:
    enum Roles {
        PlatformRole = Qt::UserRole + 1,
        ChannelIdRole,
        NameRole,
        DisplayNameRole,
        ProfileImageUrlRole,
        IsFavoriteRole,
        IsLiveRole,
        ViewerCountRole,
        GameNameRole,
        StreamTitleRole,
        HasOpenTabsRole
    };
    Q_ENUM(Roles)

    explicit ChannelListModel(QObject* parent = nullptr);

    int rowCount(const QModelIndex& parent = QModelIndex()) const override;
    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;
    QHash<int, QByteArray> roleNames() const override;

    int count() const { return rowCount(); }

    Q_INVOKABLE void refresh();
    Q_INVOKABLE void openChannel(int index, int accountId = 0);
    Q_INVOKABLE void setFavorite(int index, bool favorite);
    Q_INVOKABLE void removeChannel(int index);

signals:
    void countChanged();

private slots:
    void onChannelAdded(const ChannelKey& key);
    void onChannelRemoved(const ChannelKey& key);
    void onChannelUpdated(const ChannelKey& key);
    void onLiveStatusChanged(const ChannelKey& key);

private:
    int findIndex(const ChannelKey& key) const;
};

#endif // CHANNEL_LIST_MODEL_H
