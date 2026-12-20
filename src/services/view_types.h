#ifndef VIEW_TYPES_H
#define VIEW_TYPES_H

#include "core/models/view_key.h"
#include <QHash>
#include <QList>
#include <functional>
#include <memory>

class PaneView;
class QObject;
class QWidget;

// One kind of pane. registerViews() lists all of them; doc/ARCHITECTURE.md tells how to add one.
struct ViewType {
    QString id;
    QString closeText = "Close this view";
    QString icon;  // Resource path, for the header and the tab. Optional

    // Shows the live channel in ViewKey::channel. The header then has its live status, and the
    // sidebar lists the channel and can bring back a hidden tab.
    bool followsChannel = false;

    // Name in the header and the tab. Without it, the name of the channel
    std::function<QString(const ViewKey& key, const QString& channelName)> title;
    // Shown on the tab, e.g. the whole text of a shortened title. Optional
    std::function<QString(const ViewKey& key)> toolTip;

    // State that has to outlive the widget: panes are built anew on every tab switch. The tab keeps
    // it as long as it has the view. Return the same object while it's in use, so that widgets and
    // other tabs share it.
    std::function<std::shared_ptr<QObject>(const ViewKey& key)> session;

    std::function<PaneView*(const ViewKey& key, const QString& channelName, QWidget* parent)> create;
};

using ViewSessions = QHash<ViewKey, std::shared_ptr<QObject>>;

namespace ViewTypes {
void add(const ViewType& type);
// Null for views of a newer version, or ones this build doesn't have
const ViewType* find(const QString& id);

bool followsChannel(const ViewKey& key);
QString title(const ViewKey& key, const QString& channelName);

// Keeps the sessions of these views and drops all others
void updateSessions(ViewSessions& sessions, const QList<ViewKey>& views);
}

#endif // VIEW_TYPES_H
