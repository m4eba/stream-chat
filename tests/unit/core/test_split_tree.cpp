#include <QtTest/QtTest>
#include "core/models/message_query.h"
#include "ui/split/split_tree.h"

class TestSplitTree : public QObject {
    Q_OBJECT
private:
    SplitTree layout() {
        SplitTree tree;
        const auto left = tree.createLeaf({PlatformType::Kick, "668", 7});
        const auto right = tree.createLeaf({PlatformType::Twitch, "xqc", 0}, PaneContentType::Video);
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
        QCOMPARE(restored.node(restored.allLeaves().last())->contentType, PaneContentType::Video);
        QCOMPARE(restored.node(restored.allLeaves().first())->connectionKey.accountId, 7);
    }
    void searchPaneKeepsItsTypeAndQuery() {
        const MessageQuery query("pog: champ");
        SplitTree tree;
        // Drags and tabs only know the key, so the type has to follow from it
        const auto leaf = tree.createLeaf(query.toKey(), PaneContentType::Chat);
        tree.setRootId(leaf);
        const auto restored = SplitTree::fromJson(tree.toJson());
        QCOMPARE(restored.node(leaf)->contentType, PaneContentType::Query);
        QCOMPARE(MessageQuery::fromKey(restored.node(leaf)->connectionKey).input, query.input);
        QCOMPARE(contentTypeForKey({PlatformType::Twitch, "xqc", 0}, PaneContentType::Query), PaneContentType::Chat);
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
