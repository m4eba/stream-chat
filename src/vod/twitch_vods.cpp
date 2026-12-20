#include "twitch_vods.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QPointer>
#include <QUrlQuery>
#include "core/logging.h"
#include "core/network_urls.h"
#include "core/shared_network.h"

namespace {

const QString FIELDS = "id title recordedAt lengthSeconds status viewCount "
                       "previewThumbnailURL(width:320,height:180) seekPreviewsURL "
                       "game{displayName} owner{id login displayName}";
const QString OLDER = "older";  // VodList::next for the first request to the proxy
constexpr int MAX_ALIASES = 15;  // Twitch's limit for one query
constexpr int TIMEOUT = 15000;

void finishWith(QNetworkReply* reply, QObject* context, const std::function<void()>& handler)
{
    QObject::connect(reply, &QNetworkReply::finished, context, handler);
}

// Adds what the official API leaves out
void loadDetails(const QStringList& ids, QObject* context, const std::function<void(const QList<Vod>&)>& handler)
{
    QJsonArray requests;
    for (int i = 0; i < ids.size(); i += MAX_ALIASES) {
        QString query;
        for (const QString& id : ids.mid(i, MAX_ALIASES)) query += QString("v%1:video(id:\"%1\"){%2} ").arg(id, FIELDS);
        requests.append(TwitchVods::request("query{" + query + "}", {}));
    }
    TwitchVods::query(requests, context, [ids, handler](const QJsonValue& data, const QString&) {
        QList<Vod> vods;
        for (int i = 0; i < ids.size(); ++i) {
            const Vod vod = TwitchVods::parse(data[i / MAX_ALIASES]["data"]["v" + ids[i]].toObject());
            if (vod.isValid()) vods.append(vod);
        }
        handler(vods);
    });
}

void listOlder(const QString& userId, const QString& cursor, QObject* context, const VodApi::ListHandler& handler)
{
    QUrl url(apiProxyBaseUrl() + "/twitch/videos");
    QUrlQuery query{{"user_id", userId}};
    if (cursor != OLDER) query.addQueryItem("after", cursor);
    url.setQuery(query);
    QNetworkRequest request(url);
    request.setTransferTimeout(TIMEOUT);
    auto* reply = sharedNetworkManager()->get(request);
    finishWith(reply, context, [=] {
        const QJsonObject page = QJsonDocument::fromJson(reply->readAll()).object();
        if (reply->error() != QNetworkReply::NoError || !page["data"].isArray()) {
            qCWarning(lcPlayer) << "[TwitchVods] Older VODs:" << reply->errorString();
            return handler({{}, -1, {}, "The server for older VODs can't be reached"});
        }
        const QString next = page["pagination"]["cursor"].toString();
        // The first page is already known, but not how to get to the second one
        if (cursor == OLDER) return next.isEmpty() ? handler({}) : listOlder(userId, next, context, handler);

        QStringList ids;
        for (const QJsonValue& video : page["data"].toArray()) ids.append(video["id"].toString());
        if (ids.isEmpty()) return handler({});
        loadDetails(ids, context, [next, handler](const QList<Vod>& vods) {
            handler({vods, -1, next, vods.isEmpty() ? "Twitch didn't answer" : ""});
        });
    });
}

}  // namespace

QJsonObject TwitchVods::request(const QString& query, const QJsonObject& variables)
{
    return {{"query", query}, {"variables", variables}};
}

void TwitchVods::query(const QJsonValue& body, QObject* context, const JsonHandler& handler)
{
    QNetworkRequest request(QUrl(qEnvironmentVariable("STREAMCHAT_TWITCH_GQL_URL", "https://gql.twitch.tv/gql")));
    request.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    request.setRawHeader("Client-Id", "kimne78kx3ncx6brgo4mv6wki5h1ko");  // Of Twitch's website
    request.setTransferTimeout(TIMEOUT);
    const QJsonDocument document = body.isArray() ? QJsonDocument(body.toArray()) : QJsonDocument(body.toObject());
    auto* reply = sharedNetworkManager()->post(request, document.toJson(QJsonDocument::Compact));
    finishWith(reply, context, [reply, handler] {
        if (reply->error() != QNetworkReply::NoError) return handler({}, "Can't reach Twitch: " + reply->errorString());
        const QJsonDocument answer = QJsonDocument::fromJson(reply->readAll());
        if (answer.isArray()) return handler(answer.array(), {});
        const QString error = answer["errors"][0]["message"].toString();
        handler(answer.object(), error.isEmpty() ? QString() : "Twitch: " + error);
    });
}

void TwitchVods::list(const QString& channelId, const QString& channelName, const QString& next, QObject* context,
                      const VodApi::ListHandler& handler)
{
    if (!next.isEmpty()) return listOlder(next.section(' ', 0, 0), next.section(' ', 1), context, [=](VodList list) {
        if (!list.next.isEmpty()) list.next = next.section(' ', 0, 0) + ' ' + list.next;
        handler(list);
    });

    bool isNumber = false;
    channelId.toLongLong(&isNumber);  // Channels that never connected only have their name
    const QString text = "query($id:ID,$login:String){user(id:$id,login:$login){id videos(first:100,type:ARCHIVE,"
                         "sort:TIME){totalCount pageInfo{hasNextPage} edges{node{" + FIELDS + "}}}}}";
    const QJsonObject user = isNumber ? QJsonObject{{"id", channelId}} : QJsonObject{{"login", channelName.toLower()}};
    query(request(text, user), context, [handler](const QJsonValue& answer, const QString& error) {
        if (!error.isEmpty()) return handler({{}, -1, {}, error});
        const QJsonValue user = answer["data"]["user"];
        if (!user.isObject()) return handler({{}, -1, {}, "Twitch doesn't know this channel"});
        const QJsonValue videos = user["videos"];
        if (!videos["edges"].isArray()) return handler({{}, -1, {}, VodApi::unreadableAnswer(PlatformType::Twitch)});
        const QJsonArray edges = videos["edges"].toArray();
        VodList list;
        for (const QJsonValue& edge : edges) {
            const Vod vod = parse(edge["node"].toObject());
            if (vod.isValid()) list.vods.append(vod);
        }
        list.error = VodApi::listError(PlatformType::Twitch, list.vods, edges.size());
        list.total = videos["totalCount"].toInt(-1);
        if (videos["pageInfo"]["hasNextPage"].toBool()) list.next = user["id"].toString() + ' ' + OLDER;
        handler(list);
    });
}

void TwitchVods::find(const QString& id, QObject* context, const VodApi::VodHandler& handler)
{
    query(request("query($id:ID){video(id:$id){" + FIELDS + "}}", {{"id", id}}), context,
          [handler](const QJsonValue& answer, const QString& error) {
        const Vod vod = parse(answer["data"]["video"].toObject());
        handler(vod, vod.isValid() ? QString() : error.isEmpty() ? QString("This VOD doesn't exist any more") : error);
    });
}

void TwitchVods::loadStoryboard(const Vod& vod, QObject* context, const VodApi::StoryboardHandler& handler)
{
    if (!vod.storyboard.isValid()) return handler(Storyboard());
    QNetworkRequest request(vod.storyboard);
    request.setTransferTimeout(TIMEOUT);
    auto* reply = sharedNetworkManager()->get(request);
    finishWith(reply, context, [reply, handler] {
        if (reply->error() != QNetworkReply::NoError && !isRefused(*reply)) return handler(std::nullopt);
        handler(parseStoryboard(reply->readAll(), reply->url()));
    });
}

Vod TwitchVods::parse(const QJsonObject& video)
{
    Vod vod;
    vod.platform = PlatformType::Twitch;
    vod.id = video["id"].toString();
    vod.title = video["title"].toString();
    vod.start = QDateTime::fromString(video["recordedAt"].toString(), Qt::ISODate);
    vod.duration = video["lengthSeconds"].toDouble();
    vod.views = video["viewCount"].toInt(-1);
    vod.isRunning = video["status"].toString() == "RECORDING";
    vod.thumbnail = QUrl(video["previewThumbnailURL"].toString());
    vod.storyboard = QUrl(video["seekPreviewsURL"].toString());
    vod.category = video["game"]["displayName"].toString();
    vod.channelId = video["owner"]["id"].toString();
    vod.channelName = video["owner"]["login"].toString();
    vod.displayName = video["owner"]["displayName"].toString(vod.channelName);
    return vod;
}

Storyboard TwitchVods::parseStoryboard(const QByteArray& json, const QUrl& url)
{
    Storyboard best;
    for (const QJsonValue& level : QJsonDocument::fromJson(json).array()) {
        Storyboard storyboard;
        storyboard.tile = {level["width"].toInt(), level["height"].toInt()};
        storyboard.columns = qMax(1, level["cols"].toInt());
        storyboard.rows = qMax(1, level["rows"].toInt());
        storyboard.count = level["count"].toInt();
        storyboard.interval = level["interval"].toDouble();
        for (const QJsonValue& image : level["images"].toArray())
            storyboard.sheets.append(url.resolved(QUrl(image.toString())));
        if (storyboard.isValid() && storyboard.tile.width() > best.tile.width()) best = storyboard;
    }
    return best;
}
