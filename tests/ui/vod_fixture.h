#ifndef VOD_FIXTURE_H
#define VOD_FIXTURE_H

#include <QtTest>
#include <QBuffer>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLabel>
#include "helpers/desktop_test_harness.h"
#include "core/models/vod.h"
#include "player/stream_player.h"
#include "providers/twitch/twitch_video_api.h"
#include "ui/player/player_cell_widget.h"

// Twitch VODs of the channel alpha. They are 6 seconds long, see test_stream_player.cpp
namespace VodFixture {

inline QJsonObject vod(int number)
{
    return {{"id", QString::number(number)}, {"title", QString("VOD %1").arg(number)},
            {"recordedAt", "2026-05-01T10:00:00Z"}, {"lengthSeconds", 6}, {"status", "RECORDED"}, {"viewCount", 1500},
            {"previewThumbnailURL", "http://fixture.test/thumbnail.png"},
            {"seekPreviewsURL", "http://fixture.test/storyboard/info.json"},
            {"game", QJsonObject{{"displayName", "Chess"}}},
            {"owner", QJsonObject{{"id", "alpha"}, {"login", "alpha"}, {"displayName", "Alpha"}}}};
}
inline QByteArray answer(const QByteArray& body)
{
    const QJsonDocument request = QJsonDocument::fromJson(body);
    if (request.isArray()) {  // Older ones
        QJsonArray answers;
        for (const QJsonValue& query : request.array()) {
            QJsonObject found;
            static const QRegularExpression id("id:\"(\\d+)\"");
            for (const auto& match : id.globalMatch(query["query"].toString()))
                found.insert("v" + match.captured(1), vod(match.captured(1).toInt()));
            answers.append(QJsonObject{{"data", found}});
        }
        return QJsonDocument(answers).toJson();
    }
    const QString query = request["query"].toString();
    if (query.contains("comments(")) {
        QJsonArray edges;
        for (int i = 0; i < 6; ++i) {
            edges.append(QJsonObject{{"node", QJsonObject{
                {"id", QString("comment-%1").arg(i)},
                {"createdAt", QString("2026-05-01T10:00:0%1.500Z").arg(i)},
                {"commenter", QJsonObject{{"id", "5"}, {"login", "viewer"}, {"displayName", "Viewer"}}},
                {"message", QJsonObject{{"userColor", "#ff0000"}, {"userBadges", QJsonArray()},
                    {"fragments", QJsonArray{QJsonObject{{"text", QString("message %1").arg(i)}}}}}}}}});
        }
        return QJsonDocument(QJsonObject{{"data", QJsonObject{{"video", QJsonObject{{"comments", QJsonObject{
            {"pageInfo", QJsonObject{{"hasNextPage", false}}}, {"edges", edges}}}}}}}}).toJson();
    }
    QJsonArray edges;
    for (int i = 0; i < 50; ++i) edges.append(QJsonObject{{"node", vod(1000 - i)}});
    return QJsonDocument(QJsonObject{{"data", QJsonObject{{"user", QJsonObject{{"id", "alpha"},
        {"videos", QJsonObject{{"totalCount", 70}, {"pageInfo", QJsonObject{{"hasNextPage", true}}},
                               {"edges", edges}}}}}}}}).toJson();
}
inline QByteArray png(const QSize& size, const QColor& left, const QColor& right)
{
    QImage image(size, QImage::Format_RGB32);
    image.fill(left);
    for (int y = 0; y < size.height(); ++y)
        for (int x = size.width() / 2; x < size.width(); ++x) image.setPixelColor(x, y, right);
    QByteArray bytes;
    QBuffer buffer(&bytes);
    image.save(&buffer, "PNG");
    return bytes;
}

inline Vod twitchVod(const QString& id)
{
    Vod vod;
    vod.platform = PlatformType::Twitch;
    vod.id = id;
    vod.channelId = vod.channelName = vod.displayName = "alpha";
    vod.title = "VOD " + id;
    vod.start = QDateTime::fromString("2026-05-01T10:00:00Z", Qt::ISODate);
    vod.duration = 6;
    return vod;
}
inline void sendPlaylist(PlayerCellWidget* cell, const QString& id)
{
    auto* error = cell->findChild<QLabel*>("playerError");
    QTRY_VERIFY(!error->isHidden());  // The real address is blocked
    cell->setMuted(true);
    StreamQuality quality;
    quality.quality = "160p";
    quality.url = "http://fixture.test/vod.m3u8";
    emit cell->findChild<TwitchVideoApi*>()->vodPlaylistReceived(id, {quality});
    QTRY_VERIFY(cell->findChild<StreamPlayer*>()->recordingPosition() > 0.1);
}
inline void serve(DesktopTestHarness& app)
{
    app.twitchGql = &answer;
    app.files["/thumbnail.png"] = png({320, 180}, Qt::gray, Qt::gray);
    app.files["/storyboard/sheet.png"] = png({160, 45}, Qt::green, Qt::blue);
    app.files["/storyboard/info.json"] = R"([{"count":2,"width":80,"rows":1,"images":["sheet.png"],
        "interval":3,"quality":"high","cols":2,"height":45}])";
    for (const QString& name : QDir(STREAM_FIXTURES).entryList(QDir::Files)) {
        QFile file(STREAM_FIXTURES + name);
        if (file.open(QIODevice::ReadOnly)) app.files.insert("/" + name, file.readAll());
    }
    app.files["/vod.m3u8"] = "#EXTM3U\n#EXTINF:1,\ngreen0.ts\n#EXTINF:1,\ngreen1.ts\n#EXTINF:1,\ngreen2.ts\n"
                              "#EXTINF:1,\ngreen3.ts\n#EXT-X-DISCONTINUITY\n#EXT-X-MAP:URI=\"blue.mp4\"\n"
                              "#EXTINF:1,\nblue0.m4s\n#EXTINF:1,\nblue1.m4s\n#EXT-X-ENDLIST\n";
}

}  // namespace VodFixture

#endif // VOD_FIXTURE_H
