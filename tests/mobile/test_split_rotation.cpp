#include <QtTest/QtTest>
#include <QQuickItem>
#include <QQuickView>
#include <QtQml>

class FakeBridge : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool fullscreenMode MEMBER off CONSTANT)
    Q_PROPERTY(bool showBadges MEMBER off CONSTANT)
    Q_PROPERTY(bool showDeletedMessages MEMBER off CONSTANT)
    Q_PROPERTY(int chatFontSize MEMBER size CONSTANT)
    Q_PROPERTY(int emoteSizePixels MEMBER size CONSTANT)
    Q_PROPERTY(QStringList liveChannels MEMBER none CONSTANT)
    Q_PROPERTY(QStringList loggedInPlatforms MEMBER none CONSTANT)

public:
    Q_INVOKABLE void setSetting(const QString&, const QVariant&) {}

    bool off = false;
    int size = 14;
    QStringList none;
};

/**
 * The real split view with empty panes: stacked panes move side by side in
 * landscape and back again in portrait.
 */
class TestSplitRotation : public QObject {
    Q_OBJECT

private slots:
    void initTestCase();
    void init();

    void stacked_panes_are_side_by_side_in_landscape();
    void side_by_side_panes_stay_so();
    void landscape_splits_stack_in_portrait();
    void landscape_has_no_top_and_bottom_drop_zones();

private:
    void split(const QString& direction);
    void rotate(bool landscape);
    QList<QRectF> panes() const;  // In tree order

    QTemporaryDir m_dir;
    FakeBridge m_bridge;
    std::unique_ptr<QQuickView> m_view;
};

void TestSplitRotation::initTestCase()
{
    qmlRegisterSingletonInstance("StreamChat", 1, 0, "Bridge", &m_bridge);
    for (const char* name : {"SplitContainer", "SplitNodeView", "SplitTreeModel", "DragHandle", "DropZoneOverlay"}) {
        const QString file = QString("/%1.qml").arg(name);
        QVERIFY(QFile::copy(QML_COMPONENTS + file, m_dir.path() + file));
    }
    for (const char* name : {"ChatPane", "VideoPane"}) {
        QFile stub(m_dir.filePath(QString("%1.qml").arg(name)));
        QVERIFY(stub.open(QIODevice::WriteOnly));
        stub.write(R"(import QtQuick
            Item {
                objectName: "pane"
                property string paneId; property string connectionKey; property string displayName
                property string platform; property string channelId; property string channelName
                property bool isLive; property bool canClose; property bool showBadges
                property bool showDeletedMessages; property bool canReply; property bool hideVideoTexture
                property int fontSize; property int emoteSize; property var splitContainer
                signal copyRequested(string text)
                signal replyRequested(string messageId, string author)
                signal closeRequested()
                signal videoRequested(string platform, string channelName)
                signal paneDragStarted(string paneId, real globalX, real globalY)
                signal paneDragPositionChanged(real globalX, real globalY)
                signal paneDragEnded()
            })");
    }
}

void TestSplitRotation::init()
{
    m_view = std::make_unique<QQuickView>();
    m_view->setResizeMode(QQuickView::SizeRootObjectToView);
    m_view->setSource(QUrl::fromLocalFile(m_dir.filePath("SplitContainer.qml")));
    QVERIFY(m_view->rootObject());
    m_view->show();
    rotate(false);
    QMetaObject::invokeMethod(m_view->rootObject(), "setFromTab",
                              Q_ARG(QVariant, (QVariantMap{{"channelId", "1"}})));
    QCOMPARE(panes().size(), 1);
}

void TestSplitRotation::rotate(bool landscape)
{
    m_view->rootObject()->setProperty("isLandscape", landscape);
    m_view->resize(landscape ? QSize(800, 300) : QSize(400, 700));
    QTRY_COMPARE(m_view->rootObject()->width(), landscape ? 800.0 : 400.0);
}

void TestSplitRotation::split(const QString& direction)
{
    const auto tree = m_view->rootObject()->property("splitTree").value<QJSValue>();
    QMetaObject::invokeMethod(m_view->rootObject(), "splitPane",
                              Q_ARG(QVariant, tree.property("id").toString()), Q_ARG(QVariant, direction),
                              Q_ARG(QVariant, (QVariantMap{{"channelId", "2"}})), Q_ARG(QVariant, false));
    QTRY_COMPARE(panes().size(), 2);
}

QList<QRectF> TestSplitRotation::panes() const
{
    QList<QRectF> result;
    QList<QQuickItem*> items{m_view->rootObject()};
    for (qsizetype i = 0; i < items.size(); i++) {
        items.append(items[i]->childItems());
        if (items[i]->objectName() == "pane")
            result.append(items[i]->mapRectToItem(m_view->rootObject(), items[i]->boundingRect()));
    }
    return result;
}

void TestSplitRotation::stacked_panes_are_side_by_side_in_landscape()
{
    split("vertical");
    QCOMPARE(panes().at(0), QRectF(0, 0, 400, 347));
    QCOMPARE(panes().at(1), QRectF(0, 353, 400, 347));

    rotate(true);
    QCOMPARE(panes().at(0), QRectF(0, 0, 397, 300));
    QCOMPARE(panes().at(1), QRectF(403, 0, 397, 300));

    rotate(false);
    QCOMPARE(panes().at(1), QRectF(0, 353, 400, 347));
}

void TestSplitRotation::side_by_side_panes_stay_so()
{
    split("horizontal");
    QCOMPARE(panes().at(1), QRectF(203, 0, 197, 700));
    rotate(true);
    QCOMPARE(panes().at(1), QRectF(403, 0, 397, 300));
}

void TestSplitRotation::landscape_splits_stack_in_portrait()
{
    QVariant direction;
    QMetaObject::invokeMethod(m_view->rootObject(), "splitDirection",
                              Q_RETURN_ARG(QVariant, direction), Q_ARG(QVariant, true));
    QCOMPARE(direction.toString(), QString("horizontal"));

    rotate(true);
    QMetaObject::invokeMethod(m_view->rootObject(), "splitDirection",
                              Q_RETURN_ARG(QVariant, direction), Q_ARG(QVariant, true));
    split(direction.toString());
    QCOMPARE(panes().at(1), QRectF(403, 0, 397, 300));
    rotate(false);
    QCOMPARE(panes().at(1), QRectF(0, 353, 400, 347));
}

void TestSplitRotation::landscape_has_no_top_and_bottom_drop_zones()
{
    QObject* overlay = nullptr;
    for (auto* object : m_view->rootObject()->findChildren<QObject*>()) {
        if (object->property("sideBySideOnly").isValid()) overlay = object;
    }
    QVERIFY(overlay);
    const auto zone = [overlay](int x, int y) {
        QVariant result;
        QMetaObject::invokeMethod(overlay, "detectZone", Q_RETURN_ARG(QVariant, result),
                                  Q_ARG(QVariant, x), Q_ARG(QVariant, y));
        return result.toString();
    };
    QCOMPARE(zone(200, 5), QString("top"));
    QCOMPARE(zone(5, 350), QString("left"));
    rotate(true);
    QCOMPARE(zone(400, 5), QString("center"));
    QCOMPARE(zone(5, 150), QString("left"));
}

QTEST_MAIN(TestSplitRotation)
#include "test_split_rotation.moc"
