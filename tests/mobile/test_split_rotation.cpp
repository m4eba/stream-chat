#include <QtTest/QtTest>
#include <QQuickItem>
#include <QQuickView>
#include <QtQml>

class FakeBridge : public QObject {
    Q_OBJECT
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

class FakePlayer : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool playing MEMBER playing CONSTANT)
    Q_PROPERTY(bool muted MEMBER muted NOTIFY mutedChanged)
    Q_PROPERTY(float volume MEMBER volume NOTIFY volumeChanged)
    Q_PROPERTY(QString source MEMBER none CONSTANT)
    Q_PROPERTY(QString error MEMBER none CONSTANT)
    Q_PROPERTY(int exoPlayerId MEMBER id CONSTANT)

public:
    Q_INVOKABLE bool hasOverlayPermission() const { return false; }
    Q_INVOKABLE bool isPiPSupported() const { return false; }

    bool playing = true;
    bool muted = false;
    float volume = 1;
    QString none;
    int id = 0;

signals:
    void mutedChanged();
    void volumeChanged();
};

class FakeVideo : public QQuickItem {
    Q_OBJECT
    Q_PROPERTY(int playerId MEMBER id)
    Q_PROPERTY(bool hasFrame MEMBER hasFrame CONSTANT)

public:
    int id = 0;
    bool hasFrame = true;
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
    void chats_next_to_a_video_stack_in_landscape();
    void chats_next_to_a_video_have_no_left_and_right_drop_zones();
    void tapped_chat_is_selected();
    void vertical_swipes_are_noticed();
    void headers_are_hidden_together();
    void every_video_has_its_own_volume();
    void volume_slider_sets_the_volume_and_unmutes();
    void message_box_is_only_below_the_chats_next_to_a_video();
    void keyboard_leaves_room_for_the_video_and_one_chat();

private:
    void split(const QString& direction);
    void playVideo();
    QString zone(int pane, int x, int y) const;
    QList<QQuickItem*> items(const char* property) const;  // In tree order
    void rotate(bool landscape);
    QList<QRectF> panes() const;  // In tree order

    QTemporaryDir m_dir;
    std::unique_ptr<QQuickView> m_view;
};

void TestSplitRotation::initTestCase()
{
    // Every test has its own engine, and an instance can only be used by one
    qmlRegisterSingletonType<FakeBridge>("StreamChat", 1, 0, "Bridge",
                                         [](QQmlEngine*, QJSEngine*) -> QObject* { return new FakeBridge; });
    qmlRegisterType<FakePlayer>("StreamChat", 1, 0, "VideoPlayer");
    qmlRegisterType<FakeVideo>("StreamChat", 1, 0, "VideoTextureItem");
    for (const char* name : {"SplitContainer", "SplitNodeView", "SplitTreeModel", "DragHandle", "DropZoneOverlay",
                             "SwipeArea"}) {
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
                property bool marked; property bool showWriteButton; property bool partlyCovered
                property bool showHeader; property real volume
                signal volumeRequested(real volume)
                signal selected()
                signal writeRequested()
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
                              Q_ARG(QVariant, (QVariantMap{{"channelId", "2"}, {"connectionKey", "0:2:0"}})),
                              Q_ARG(QVariant, false));
    QTRY_COMPARE(panes().size(), 2);
}

// Opened from the last chat
void TestSplitRotation::playVideo()
{
    const auto count = panes().size();
    QMetaObject::invokeMethod(items("paneId").last(), "videoRequested",
                              Q_ARG(QString, "twitch"), Q_ARG(QString, "name"));
    QTRY_COMPARE(panes().size(), count + 1);
}

QList<QQuickItem*> TestSplitRotation::items(const char* property) const
{
    QList<QQuickItem*> result;
    std::function<void(QQuickItem*)> visit = [&](QQuickItem* item) {
        if (item->property(property).isValid()) result.append(item);
        for (auto* child : item->childItems()) visit(child);
    };
    visit(m_view->rootObject());
    return result;
}

QList<QRectF> TestSplitRotation::panes() const
{
    QList<QRectF> result;
    for (auto* pane : items("paneId"))
        result.append(pane->mapRectToItem(m_view->rootObject(), pane->boundingRect()));
    return result;
}

QString TestSplitRotation::zone(int pane, int x, int y) const
{
    QVariant result;
    QMetaObject::invokeMethod(items("canStack").at(pane), "detectZone", Q_RETURN_ARG(QVariant, result),
                              Q_ARG(QVariant, x), Q_ARG(QVariant, y));
    return result.toString();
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
    QCOMPARE(zone(0, 200, 5), QString("top"));
    QCOMPARE(zone(0, 5, 350), QString("left"));
    rotate(true);
    QCOMPARE(zone(0, 400, 5), QString("center"));
    QCOMPARE(zone(0, 5, 150), QString("left"));
}

void TestSplitRotation::chats_next_to_a_video_stack_in_landscape()
{
    split("horizontal");
    playVideo();
    QCOMPARE(panes().at(0), QRectF(0, 0, 400, 347));
    QCOMPARE(panes().at(1), QRectF(0, 353, 197, 347));
    QCOMPARE(panes().at(2), QRectF(203, 353, 197, 347));

    rotate(true);
    QCOMPARE(panes().at(0), QRectF(0, 0, 397, 300));
    QCOMPARE(panes().at(1), QRectF(403, 0, 397, 147));
    QCOMPARE(panes().at(2), QRectF(403, 153, 397, 147));
}

void TestSplitRotation::chats_next_to_a_video_have_no_left_and_right_drop_zones()
{
    playVideo();
    rotate(true);
    QCOMPARE(zone(0, 5, 150), QString("left"));
    QCOMPARE(zone(0, 200, 5), QString("center"));
    QCOMPARE(zone(1, 5, 150), QString("center"));
    QCOMPARE(zone(1, 200, 5), QString("top"));
}

void TestSplitRotation::tapped_chat_is_selected()
{
    auto* container = m_view->rootObject();
    const auto selected = [container] {
        return container->property("selectedChat").value<QJSValue>().property("connectionKey").toString();
    };
    const auto marked = [this](int pane) { return items("marked").at(pane)->property("marked").toBool(); };
    container->setProperty("messageBoxHeight", 56);
    QCOMPARE(selected(), QString("0:1:0"));
    QVERIFY(!marked(0));  // The only chat

    split("vertical");
    QCOMPARE(selected(), QString("0:1:0"));
    QVERIFY(marked(0) && !marked(1));

    QMetaObject::invokeMethod(items("marked").at(1), "selected");
    QCOMPARE(selected(), QString("0:2:0"));
    QVERIFY(!marked(0) && marked(1));

    // Stays selected with a new pane, which is not a chat
    playVideo();
    QCOMPARE(selected(), QString("0:2:0"));

    container->setProperty("messageBoxHeight", 0);
    QVERIFY(!marked(2));

    const QString id = items("paneId").last()->property("paneId").toString();
    QMetaObject::invokeMethod(container, "removePane", Q_ARG(QVariant, id));
    QTRY_COMPARE(panes().size(), 2);
    QCOMPARE(selected(), QString("0:1:0"));
}

void TestSplitRotation::vertical_swipes_are_noticed()
{
    QSignalSpy swiped(m_view->rootObject(), SIGNAL(swiped(bool)));
    const auto drag = [this](QPoint from, QPoint to) {
        QTest::mousePress(m_view.get(), Qt::LeftButton, {}, from);
        for (int i = 1; i <= 10; i++) QTest::mouseMove(m_view.get(), from + (to - from) * i / 10, 5);
        QTest::mouseRelease(m_view.get(), Qt::LeftButton, {}, to);
    };
    drag({200, 400}, {200, 350});
    QCOMPARE(swiped.size(), 1);
    QCOMPARE(swiped.takeFirst().at(0).toBool(), true);
    drag({200, 350}, {200, 400});
    QCOMPARE(swiped.size(), 1);
    QCOMPARE(swiped.takeFirst().at(0).toBool(), false);

    drag({50, 350}, {300, 360});  // Sideways
    drag({200, 400}, {200, 380});  // Short
    drag({200, 10}, {200, 300});  // Header
    split("vertical");
    drag({200, 350}, {200, 450});  // Resize handle
    QCOMPARE(panes().at(0).height(), 447.0);
    QCOMPARE(swiped.size(), 0);
}

void TestSplitRotation::headers_are_hidden_together()
{
    playVideo();
    for (auto* pane : items("showHeader")) QVERIFY(pane->property("showHeader").toBool());
    m_view->rootObject()->setProperty("showHeaders", false);
    for (auto* pane : items("showHeader")) QVERIFY(!pane->property("showHeader").toBool());

    // A swipe may start where the header was
    QSignalSpy swiped(m_view->rootObject(), SIGNAL(swiped(bool)));
    QTest::mousePress(m_view.get(), Qt::LeftButton, {}, {200, 20});
    for (int y = 20; y <= 80; y += 10) QTest::mouseMove(m_view.get(), {200, y}, 5);
    QTest::mouseRelease(m_view.get(), Qt::LeftButton, {}, {200, 80});
    QCOMPARE(swiped.size(), 1);

    // The picture keeps its size while typing
    m_view->rootObject()->setProperty("messageBoxHeight", 56);
    m_view->rootObject()->setProperty("typing", true);
    QCOMPARE(panes().at(0).height(), 225.0);
}

void TestSplitRotation::every_video_has_its_own_volume()
{
    const auto openVideo = [this](const QString& channel) {
        QMetaObject::invokeMethod(items("paneId").last(), "videoRequested",
                                  Q_ARG(QString, "twitch"), Q_ARG(QString, channel));
    };
    const auto volumes = [this] {
        QMap<QString, double> result;
        for (auto* pane : items("volume")) {
            if (pane->property("channelId").toString() != "1")  // The chat
                result[pane->property("channelId").toString()] = pane->property("volume").toDouble();
        }
        return result;
    };
    openVideo("first");
    QTRY_COMPARE(volumes(), (QMap<QString, double>{{"first", 1.0}}));
    QMetaObject::invokeMethod(items("volume").first(), "volumeRequested", Q_ARG(double, 0.25));
    QTRY_COMPARE(volumes(), (QMap<QString, double>{{"first", 0.25}}));

    // The first pane is created again here
    openVideo("second");
    QTRY_COMPARE(volumes(), (QMap<QString, double>{{"first", 0.25}, {"second", 1.0}}));
}

void TestSplitRotation::volume_slider_sets_the_volume_and_unmutes()
{
    QFile file(m_dir.filePath("RealVideoPane.qml"));
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write("import \"file://" QML_COMPONENTS "\" as Real\n"
               "Real.VideoPane { onVolumeRequested: (requested) => volume = requested }");
    file.close();

    QQuickView view;
    QSignalSpy warnings(view.engine(), &QQmlEngine::warnings);
    view.setResizeMode(QQuickView::SizeRootObjectToView);
    view.resize(400, 300);
    view.setSource(QUrl::fromLocalFile(file.fileName()));
    QVERIFY(view.rootObject());
    view.show();
    QVERIFY(QTest::qWaitForWindowExposed(&view));
    auto* player = view.rootObject()->findChild<FakePlayer*>();
    QQuickItem* slider = nullptr;
    for (auto* item : view.rootObject()->findChildren<QQuickItem*>())
        if (item->inherits("QQuickSlider")) slider = item;
    QVERIFY(player && slider);

    QTest::mouseClick(&view, Qt::LeftButton, {}, {60, 100});
    QTRY_VERIFY(slider->isVisible());
    player->setProperty("muted", true);
    QCOMPARE(slider->property("value").toDouble(), 0.0);

    const auto middle = slider->mapToScene({slider->width() / 2, slider->height() / 2}).toPoint();
    QTest::mousePress(&view, Qt::LeftButton, {}, middle);
    QVERIFY(!player->muted);
    QCOMPARE(player->volume, 0.5f);
    QCOMPARE(slider->property("value").toDouble(), 0.5);
    QTest::mouseRelease(&view, Qt::LeftButton, {}, middle);
    QCOMPARE(warnings.size(), 0);
}

void TestSplitRotation::message_box_is_only_below_the_chats_next_to_a_video()
{
    m_view->rootObject()->setProperty("messageBoxHeight", 56);
    split("vertical");
    rotate(true);
    QCOMPARE(panes().at(0).height(), 300.0);  // Below everything, so not part of this item

    rotate(false);
    playVideo();
    QCOMPARE(panes().at(0).height(), 347.0);
    rotate(true);
    QCOMPARE(panes().at(0), QRectF(0, 0, 397, 300));
    QCOMPARE(panes().at(1), QRectF(403, 0, 397, 119));
    QCOMPARE(panes().at(2), QRectF(403, 125, 397, 119));
}

void TestSplitRotation::keyboard_leaves_room_for_the_video_and_one_chat()
{
    split("vertical");
    playVideo();
    rotate(true);
    QMetaObject::invokeMethod(items("marked").at(2), "selected");
    m_view->rootObject()->setProperty("messageBoxHeight", 56);
    m_view->rootObject()->setProperty("keyboardHeight", 100);
    m_view->rootObject()->setProperty("typing", true);
    const auto shown = [this](int pane) { return items("paneId").at(pane)->isVisible(); };
    QVERIFY(shown(0) && !shown(1) && shown(2));
    QCOMPARE(panes().at(0), QRectF(0, 0, 397, 300));  // The keyboard covers the video
    const auto covered = [this] { return items("partlyCovered").at(0)->property("partlyCovered").toBool(); };
    QVERIFY(covered());
    QCOMPARE(panes().at(2), QRectF(403, 3, 397, 141));

    // This item ends above the keyboard in portrait
    rotate(false);
    m_view->resize(400, 544);
    QTRY_COMPARE(panes().at(2), QRectF(0, 274, 400, 270));
    QCOMPARE(panes().at(0), QRectF(0, 0, 400, 265));
    QVERIFY(!covered());
    QVERIFY(shown(0) && !shown(1) && shown(2));

    m_view->rootObject()->setProperty("typing", false);
    QVERIFY(shown(0) && shown(1) && shown(2));
}

QTEST_MAIN(TestSplitRotation)
#include "test_split_rotation.moc"
