#include <QtTest/QtTest>
#include <QJsonDocument>
#include "ui/split/split_tree.h"

Q_DECLARE_METATYPE(ViewKey)

class TestSplitTree : public QObject {
    Q_OBJECT
private:
    SplitTree layout() {
        SplitTree tree;
        const auto left = tree.createLeaf(ViewKey::chat({PlatformType::Kick, "668", 7}));
        const auto right = tree.createLeaf(ViewKey::video({PlatformType::Twitch, "xqc", 0}));
        tree.setRootId(tree.createBranch(SplitDirection::Horizontal, left, right, 0.35));
        return tree;
    }
private slots:
    void roundTrip() {
        const auto tree = layout();
        const auto restored = SplitTree::fromJson(tree.toJson());
        QCOMPARE(restored.rootId(), tree.rootId());
        QCOMPARE(restored.allLeaves(), tree.allLeaves());
        QCOMPARE(restored.node(restored.rootId())->splitRatio, 0.35);
        QVERIFY(restored.views().last().isVideo());
        QCOMPARE(restored.views().first().channel.accountId, 7);
    }
    // What versions before view types write and read
    void channelsKeepTheOldFormat() {
        const auto json = layout().toJson();
        QCOMPARE(json["version"].toInt(), 1);
        QStringList types;
        for (const auto& node : json["nodes"].toArray()) {
            const auto leaf = node.toObject();
            if (leaf["type"] != "leaf") continue;
            QCOMPARE(leaf.keys(), (QStringList{"accountId", "channelId", "contentType", "id", "platform", "type"}));
            types.append(leaf["contentType"].toString());
        }
        types.sort();
        QCOMPARE(types, (QStringList{"chat", "video"}));
    }
    void otherViewsAreKeptFromOldVersions() {
        auto tree = layout();
        const ViewKey vod{"vod", {PlatformType::Kick, "668", 0}, "a/b:c"};
        tree.node(tree.allLeaves().first())->view = vod;
        const auto json = tree.toJson();
        QCOMPARE(json["version"].toInt(), 2);
        QCOMPARE(SplitTree::fromJson(json).views().first(), vod);
    }
    void leavesWithoutAnythingOptionalAreChats() {
        const auto view = ViewKey::fromJson({{"platform", 1}, {"channelId", "668"}});
        QVERIFY(view);
        QCOMPARE(*view, ViewKey::chat({PlatformType::Kick, "668", 0}));
        QVERIFY(!ViewKey::fromJson({{"platform", 7}, {"channelId", "668"}}));
    }
    void testBuildsWithoutViewTypes_data() {
        QTest::addColumn<QJsonObject>("json");
        QTest::addColumn<ViewKey>("view");
        const QString input = "from:anna \"two words\"";
        const QString encoded = QJsonDocument(QJsonObject{{"input", input}}).toJson(QJsonDocument::Compact)
            .toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals);
        for (const QString type : {"search", "filter"}) {
            QTest::newRow(qPrintable(type)) << QJsonObject{{"platform", 0}, {"accountId", 0}, {"contentType", "query"},
                    {"channelId", "@" + type + "/" + encoded}}
                << ViewKey{type, {}, input};
        }
        const ConnectionKey channel{PlatformType::Kick, "668", 0};
        auto vod = [](const QString& contentType, const QString& view) {
            return QJsonObject{{"platform", 1}, {"channelId", "668"}, {"contentType", contentType}, {"view", view}};
        };
        QTest::newRow("vod list") << vod("chat", "vods") << ViewKey{"vod-list", channel, {}};
        QTest::newRow("vod player") << vod("video", "vod/12") << ViewKey{"vod", channel, "12"};
        QTest::newRow("vod chat") << vod("chat", "vod/12") << ViewKey{"vod-chat", channel, "12"};
        QTest::newRow("app page") << QJsonObject{{"platform", 3}, {"channelId", "model-status"}}
            << ViewKey{"model-status", {}, {}};
    }
    void testBuildsWithoutViewTypes() {
        QFETCH(QJsonObject, json);
        QFETCH(ViewKey, view);
        const auto read = ViewKey::fromJson(json);
        QVERIFY(read);
        QCOMPARE(*read, view);
    }
    void aChatStandsForATabWithItsVideo() {
        const ConnectionKey channel{PlatformType::Twitch, "xqc", 0};
        SplitTree tree;
        const auto video = tree.createLeaf(ViewKey::video(channel));
        tree.setRootId(video);
        QCOMPARE(tree.mainView(), ViewKey::video(channel));
        const auto chat = tree.createLeaf(ViewKey::chat({PlatformType::Kick, "668", 7}));
        const auto both = tree.createBranch(SplitDirection::Horizontal, video, chat);
        tree.setRootId(both);
        QCOMPARE(tree.mainView(), ViewKey::video(channel));
        const auto own = tree.createLeaf(ViewKey::chat(channel));
        tree.setRootId(tree.createBranch(SplitDirection::Horizontal, both, own));
        QCOMPARE(tree.mainView(), ViewKey::chat(channel));
    }
    void malformed_data() {
        QTest::addColumn<QString>("mutation");
        for (auto mutation : {"cycle", "missing-child", "shared-child", "duplicate-id", "null-id",
                              "missing-root", "direction", "type", "ratio-zero", "ratio-one", "version"})
            QTest::newRow(mutation) << QString(mutation);
    }
    void malformed() {
        QFETCH(QString, mutation);
        auto tree = layout();
        auto json = tree.toJson();
        auto nodes = json["nodes"].toArray();
        int branch = 0;
        while (nodes[branch].toObject()["type"] != "branch") ++branch;
        auto object = nodes[branch].toObject();
        if (mutation == "cycle") object["childA"] = tree.rootId().toString();
        if (mutation == "missing-child") object["childA"] = QUuid::createUuid().toString();
        if (mutation == "shared-child") object["childA"] = object["childB"];
        if (mutation == "null-id") object["id"] = QString();
        if (mutation == "direction") object["direction"] = "diagonal";
        if (mutation == "type") object["type"] = "unknown";
        if (mutation == "ratio-zero") object["splitRatio"] = 0;
        if (mutation == "ratio-one") object["splitRatio"] = 1;
        nodes[branch] = object;
        if (mutation == "duplicate-id") nodes.append(object);
        if (mutation == "missing-root") json["rootId"] = QUuid::createUuid().toString();
        if (mutation == "version") json["version"] = 99;
        json["nodes"] = nodes;
        QVERIFY(SplitTree::fromJson(json).isEmpty());
    }
    void cyclicRuntimeTreeDoesNotRecurse() {
        auto tree = layout();
        tree.node(tree.rootId())->childA = tree.rootId();
        QCOMPARE(tree.allLeaves().size(), 1);
    }
    void emptyRoundTrip() {
        QVERIFY(SplitTree::fromJson(SplitTree().toJson()).isEmpty());
    }
};
QTEST_GUILESS_MAIN(TestSplitTree)
#include "test_split_tree.moc"
