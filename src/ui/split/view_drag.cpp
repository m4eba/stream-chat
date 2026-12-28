#include "view_drag.h"
#include "services/chat_tab_manager.h"
#include <QDataStream>
#include <QMimeData>

// Data from older versions and players ends after the first few fields, so new ones go to the end
static const QString PANE_FORMAT = "application/x-streamchat-pane";        // Also from the sidebar
static const QString VIDEO_FORMAT = "application/x-streamchat-video";
static const QString TAB_FORMAT = "application/x-streamchat-channel";
static const QString TAB_ID_FORMAT = "application/x-flowtab-dbid";

bool ViewDrag::accepts(const QMimeData* mimeData)
{
    return mimeData->hasFormat(PANE_FORMAT) || mimeData->hasFormat(VIDEO_FORMAT) ||
           mimeData->hasFormat(TAB_FORMAT) || mimeData->hasFormat(TAB_ID_FORMAT);
}

void ViewDrag::write(QMimeData* mimeData, const DraggedView& dragged)
{
    const ConnectionKey& channel = dragged.view.channel;
    QByteArray data;
    QDataStream stream(&data, QIODevice::WriteOnly);
    stream << static_cast<int>(channel.platform) << channel.channelId << channel.accountId << dragged.channelName;
    if (dragged.view.isVideo() && dragged.nodeId.isNull()) {
        mimeData->setData(VIDEO_FORMAT, data);
        return;
    }
    stream << dragged.nodeId << static_cast<int>(dragged.view.isVideo()) << dragged.view.type << dragged.view.argument;
    mimeData->setData(PANE_FORMAT, data);
    // Not for panes: a text field that takes it would count as a new place for the pane
    if (dragged.nodeId.isNull()) mimeData->setText(dragged.channelName);
}

void ViewDrag::writeTab(QMimeData* mimeData, int tabId, const ViewKey& view, const Channel& channel)
{
    mimeData->setData(TAB_ID_FORMAT, QByteArray::number(tabId));
    QByteArray data;
    QDataStream stream(&data, QIODevice::WriteOnly);
    stream << tabId << channel.name() << channel.displayName() << static_cast<int>(view.channel.platform)
           << view.channel.channelId << view.channel.accountId << view.type << view.argument;
    mimeData->setData(TAB_FORMAT, data);
}

static void readTab(QDataStream& stream, DraggedView& dragged, int& platform)
{
    QString name, displayName;
    stream >> dragged.tabId >> name >> displayName >> platform;
    if (!stream.atEnd()) stream >> dragged.view.channel.channelId >> dragged.view.channel.accountId;
    if (!stream.atEnd()) stream >> dragged.view.type >> dragged.view.argument;
    if (!dragged.view.hasChannel()) dragged.view.channel.channelId = name;
    dragged.channelName = displayName.isEmpty() ? name : displayName;

    // The manager knows its own tabs better. Those of chat windows aren't in it
    const auto* manager = ChatTabManager::instance();
    if (const ChatTab* tab = manager->tab(dragged.tabId); tab && tab->splitTree.hasRoot()) {
        dragged.view = tab->splitTree.mainView();
        dragged.channelName = manager->channelName(dragged.view.channel);
        platform = static_cast<int>(dragged.view.channel.platform);
    }
}

static void readPane(QDataStream& stream, DraggedView& dragged, int& platform)
{
    ConnectionKey& channel = dragged.view.channel;
    stream >> platform >> channel.channelId >> channel.accountId >> dragged.channelName;
    if (!stream.atEnd()) stream >> dragged.nodeId;
    int isVideo = 0;
    if (!stream.atEnd()) stream >> isVideo;
    if (isVideo) dragged.view.type = ViewKey::VIDEO;
    if (!stream.atEnd()) stream >> dragged.view.type >> dragged.view.argument;
}

std::optional<DraggedView> ViewDrag::read(const QMimeData* mimeData)
{
    DraggedView dragged;
    QString format;
    for (const auto& candidate : {VIDEO_FORMAT, PANE_FORMAT, TAB_FORMAT}) {
        if (mimeData->hasFormat(candidate)) { format = candidate; break; }
    }
    if (format.isEmpty()) return std::nullopt;

    QByteArray data = mimeData->data(format);
    QDataStream stream(&data, QIODevice::ReadOnly);
    int platform = -1;
    if (format == TAB_FORMAT) {
        readTab(stream, dragged, platform);
    } else if (format == PANE_FORMAT) {
        readPane(stream, dragged, platform);
    } else {
        ConnectionKey& channel = dragged.view.channel;
        stream >> platform >> channel.channelId >> channel.accountId >> dragged.channelName;
        dragged.view.type = ViewKey::VIDEO;
    }

    const bool needsChannel = dragged.view.isChat() || dragged.view.isVideo();
    if (stream.status() != QDataStream::Ok || platform < 0 || platform > static_cast<int>(PlatformType::YouTube) ||
        (needsChannel && !dragged.view.hasChannel())) return std::nullopt;
    dragged.view.channel.platform = static_cast<PlatformType>(platform);
    return dragged;
}
