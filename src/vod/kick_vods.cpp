#include "kick_vods.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include "services/http_handler.h"

namespace {

const QString VIDEOS = "https://web.kick.com/api/v1/channels/%1/videos";

void getJson(const QString& url, QObject* context, const std::function<void(const QJsonDocument&)>& handler)
{
    HttpHandler::instance()->getImpersonated(url, context, [handler](HttpHandler::Result result, const QByteArray& data) {
        handler(result == HttpHandler::Result::Success ? QJsonDocument::fromJson(data) : QJsonDocument());
    });
}

void listById(const QString& channelId, QObject* context, const VodApi::ListHandler& handler)
{
    getJson(VIDEOS.arg(channelId), context,
            [handler](const QJsonDocument& answer) { handler(KickVods::parseList(answer)); });
}

}  // namespace

void KickVods::list(const QString& channelId, const QString& channelName, QObject* context,
                    const VodApi::ListHandler& handler)
{
    bool isNumber = false;
    channelId.toLongLong(&isNumber);
    if (isNumber) return listById(channelId, context, handler);

    // Channels that never connected only have their name
    getJson("https://kick.com/api/v2/channels/" + channelName.toLower(), context, [=](const QJsonDocument& answer) {
        const qint64 id = answer["id"].toInteger();
        if (id > 0) listById(QString::number(id), context, handler);
        else handler({{}, -1, {}, "Kick doesn't know this channel"});
    });
}

void KickVods::find(const QString& id, QObject* context, const VodApi::VodHandler& handler)
{
    // Kick doesn't look at the channel in this address
    getJson(VIDEOS.arg(0) + '/' + id, context, [handler](const QJsonDocument& answer) {
        const QJsonObject video = answer["data"].toObject();
        const Vod vod = parse(video);
        handler(vod, vod.isValid() ? QString()
                     : !video.isEmpty() ? VodApi::unreadableAnswer(PlatformType::Kick)
                     : QString("This VOD doesn't exist any more, or Kick can't be reached"));
    });
}

VodList KickVods::parseList(const QJsonDocument& answer)
{
    if (answer.isNull()) return {{}, -1, {}, "Can't reach Kick"};
    if (!answer["data"].isArray()) return {{}, -1, {}, VodApi::unreadableAnswer(PlatformType::Kick)};
    const QJsonArray videos = answer["data"].toArray();
    VodList list;
    for (const QJsonValue& video : videos) {
        const Vod vod = parse(video.toObject());
        if (vod.isValid()) list.vods.append(vod);
    }
    std::stable_sort(list.vods.begin(), list.vods.end(),
                     [](const Vod& a, const Vod& b) { return a.start > b.start; });
    list.total = list.vods.size();
    list.error = VodApi::listError(PlatformType::Kick, list.vods, videos.size());
    return list;
}

Vod KickVods::parse(const QJsonObject& video)
{
    Vod vod;
    vod.platform = PlatformType::Kick;
    vod.id = video["id"].toString();
    vod.title = video["title"].toString();
    vod.start = QDateTime::fromString(video["start_time"].toString(), Qt::ISODate);
    vod.duration = video["duration"].toDouble();
    vod.views = video["viewer_count"].toInt(-1);
    vod.isRunning = video["is_live"].toBool();
    if (vod.isRunning && vod.duration <= 0) vod.duration = qMax<qint64>(0, vod.start.secsTo(QDateTime::currentDateTime()));
    vod.thumbnail = QUrl(video["thumbnail"]["src"].toString());
    vod.playlist = QUrl(video["recording_url"].toString());
    vod.category = video["category"]["name"].toString();
    vod.channelId = QString::number(video["channel"]["id"].toInteger());
    vod.channelName = video["channel"]["slug"].toString();
    vod.displayName = video["channel"]["username"].toString(vod.channelName);
    return vod;
}

Storyboard KickVods::storyboard(const Vod& vod)
{
    constexpr int SECONDS = 60;
    const QString playlist = vod.playlist.toString();
    const int folder = playlist.indexOf("/hls/");
    if (folder < 0) return {};

    Storyboard storyboard;
    storyboard.tile = {180, 101};
    storyboard.columns = 5;
    storyboard.rows = 50;
    storyboard.interval = SECONDS;
    storyboard.count = int(vod.duration) / SECONDS;
    for (int i = 0; i * storyboard.columns * storyboard.rows < storyboard.count; ++i)
        storyboard.sheets.append(QUrl(playlist.left(folder) + QString("/thumbnails/thumbnail-sheet-%1.webp").arg(i)));
    return vod.isRunning ? singlePictures(storyboard) : storyboard;
}

Storyboard KickVods::singlePictures(const Storyboard& sheets)
{
    Storyboard storyboard = sheets;
    storyboard.tile = {320, 180};
    storyboard.columns = storyboard.rows = 1;
    storyboard.sheets.clear();
    for (int i = 0; i < storyboard.count; ++i)
        storyboard.sheets.append(sheets.sheets.first().resolved(QUrl(QString("thumb%1.jpg").arg(i))));
    return storyboard;
}
