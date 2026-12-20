#include "view_types.h"
#include <QObject>

static QHash<QString, ViewType>& types()
{
    static QHash<QString, ViewType> all;
    return all;
}

void ViewTypes::add(const ViewType& type)
{
    types().insert(type.id, type);
}

const ViewType* ViewTypes::find(const QString& id)
{
    const auto it = types().constFind(id);
    return it == types().constEnd() ? nullptr : &it.value();
}

bool ViewTypes::followsChannel(const ViewKey& key)
{
    const auto* type = find(key.type);
    return type && type->followsChannel && key.hasChannel();
}

QString ViewTypes::title(const ViewKey& key, const QString& channelName)
{
    const auto* type = find(key.type);
    if (type && type->title) return type->title(key, channelName);
    return channelName.isEmpty() ? key.type : channelName;
}

void ViewTypes::updateSessions(ViewSessions& sessions, const QList<ViewKey>& views)
{
    ViewSessions kept;
    for (const ViewKey& key : views) {
        const auto* type = find(key.type);
        if (!type || !type->session || kept.contains(key)) continue;
        kept.insert(key, sessions.contains(key) ? sessions.value(key) : type->session(key));
    }
    sessions = kept;
}
