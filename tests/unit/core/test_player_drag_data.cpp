#include <QtTest/QtTest>
#include <QDataStream>
#include <QDropEvent>
#include <QMimeData>
#include <QUuid>
#include "core/models/connection_key.h"
#include "ui/player/player_drag_data.h"

class TestPlayerDragData : public QObject {
    Q_OBJECT
    void setPayload(QMimeData& mime, const QString& format) {
        QByteArray bytes;
        QDataStream stream(&bytes, QIODevice::WriteOnly);
        if (format == "application/x-streamchat-channel") {
            stream << 17 << QString("iceposeidon") << QString("IcePoseidon")
                   << static_cast<int>(PlatformType::Kick) << QString("145224") << 5;
        } else {
            stream << static_cast<int>(PlatformType::Kick) << QString("145224") << 5 << QString("iceposeidon");
            if (format == "application/x-streamchat-pane") stream << QUuid::createUuid() << 0;
        }
        mime.setData(format, bytes);
    }
private slots:
    void copiesSupportedSources_data() {
        QTest::addColumn<QString>("format");
        QTest::newRow("existing-player") << QString("application/x-streamchat-video");
        QTest::newRow("channel-tab") << QString("application/x-streamchat-channel");
        QTest::newRow("chat-pane-or-sidebar") << QString("application/x-streamchat-pane");
    }
    void copiesSupportedSources() {
        QFETCH(QString, format);
        QMimeData mime;
        setPayload(mime, format);
        const auto channel = playerDragChannel(&mime);
        QVERIFY(channel);
        QCOMPARE(channel->id(), QString("145224"));
        QCOMPARE(channel->name(), QString("iceposeidon"));
        QCOMPARE(channel->platform(), PlatformType::Kick);
        QDropEvent event(QPointF(10, 10), Qt::MoveAction | Qt::CopyAction, &mime, Qt::LeftButton, Qt::NoModifier);
        QVERIFY(acceptPlayerCopy(&event));
        QVERIFY(event.isAccepted());
        QCOMPARE(event.dropAction(), Qt::CopyAction);
    }
    void keepsWhichVodItIs() {
        const QString view = ConnectionKey::vod(PlatformType::Kick, "145224", "abc").view;
        for (const QString format : {"application/x-streamchat-video", "application/x-streamchat-channel",
                                     "application/x-streamchat-pane"}) {
            QMimeData mime;
            setPayload(mime, format);
            QByteArray bytes = mime.data(format);
            QDataStream stream(&bytes, QIODevice::Append);
            stream << view;
            mime.setData(format, bytes);
            const auto channel = playerDragChannel(&mime);
            QVERIFY2(channel, qPrintable(format));
            QCOMPARE(channel->view(), view);
        }
    }
    void acceptsLegacyChannelTabs() {
        QByteArray bytes;
        QDataStream stream(&bytes, QIODevice::WriteOnly);
        stream << 1 << QString("example") << QString("Example") << static_cast<int>(PlatformType::Twitch);
        QMimeData mime;
        mime.setData("application/x-streamchat-channel", bytes);
        const auto channel = playerDragChannel(&mime);
        QVERIFY(channel);
        QCOMPARE(channel->id(), QString("example"));
        QCOMPARE(channel->displayName(), QString("Example"));
    }
    void refusesMoveOnlySources() {
        QMimeData mime;
        setPayload(mime, "application/x-streamchat-video");
        QDropEvent event(QPointF(), Qt::MoveAction, &mime, Qt::LeftButton, Qt::NoModifier);
        QVERIFY(!acceptPlayerCopy(&event));
        QVERIFY(!event.isAccepted());
    }
    void acceptsRestoredTabWithoutConnectionId() {
        QByteArray bytes;
        QDataStream stream(&bytes, QIODevice::WriteOnly);
        stream << 136 << QString("iceposeidon") << QString("IcePoseidon")
               << static_cast<int>(PlatformType::Kick) << QString() << 0;
        QMimeData mime;
        mime.setData("application/x-streamchat-channel", bytes);
        const auto channel = playerDragChannel(&mime);
        QVERIFY(channel);
        QCOMPARE(channel->id(), QString("iceposeidon"));
        QCOMPARE(channel->name(), QString("iceposeidon"));
        QDropEvent event(QPointF(), Qt::MoveAction | Qt::CopyAction, &mime, Qt::LeftButton, Qt::NoModifier);
        QVERIFY(acceptPlayerCopy(&event));
        QCOMPARE(event.dropAction(), Qt::CopyAction);
    }
    void rejectsMalformedPayloads() {
        QMimeData mime;
        mime.setText("not a stream");
        QVERIFY(!playerDragChannel(&mime));
        mime.setData("application/x-streamchat-video", QByteArray(1, '\0'));
        QVERIFY(!playerDragChannel(&mime));
        QByteArray bytes;
        QDataStream stream(&bytes, QIODevice::WriteOnly);
        stream << 99 << QString("id") << 0 << QString("example");
        mime.setData("application/x-streamchat-video", bytes);
        QVERIFY(!playerDragChannel(&mime));
        QDropEvent event(QPointF(), Qt::CopyAction, &mime, Qt::LeftButton, Qt::NoModifier);
        QVERIFY(!acceptPlayerCopy(&event));
    }
};
QTEST_MAIN(TestPlayerDragData)
#include "test_player_drag_data.moc"
