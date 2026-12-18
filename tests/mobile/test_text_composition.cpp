#include <QtTest/QtTest>
#include <QInputMethodEvent>
#include <QQuickItem>
#include <QQuickView>
#include <QtQml>

class FakeBridge : public QObject {
    Q_OBJECT

public:
    Q_INVOKABLE void joinChannel(const QString& platform, const QString& name)
    {
        joined = platform + "/" + name;
    }
    Q_INVOKABLE void cancelJoin() {}

    QString joined;

signals:
    void channelJoined();
    void channelJoinFailed(const QString& error);
};

/**
 * Phone keyboards keep the last word in composition until a space or another
 * key ends it. Buttons must work with that word as well.
 */
class TestTextComposition : public QObject {
    Q_OBJECT

private slots:
    void initTestCase();
    void cleanup();

    void composed_channel_name_can_be_joined();
    void composed_word_is_sent();

private:
    void load(const QString& file);
    void compose(const QString& word);
    QQuickItem* button(const char* property, const QVariant& value) const;

    FakeBridge m_bridge;
    std::unique_ptr<QQuickView> m_view;
};

void TestTextComposition::initTestCase()
{
    qmlRegisterSingletonInstance("StreamChat", 1, 0, "Bridge", &m_bridge);
}

void TestTextComposition::cleanup()
{
    m_view.reset();
}

void TestTextComposition::load(const QString& file)
{
    m_view = std::make_unique<QQuickView>();
    m_view->setResizeMode(QQuickView::SizeRootObjectToView);
    m_view->resize(360, 500);
    m_view->setSource(QUrl::fromLocalFile(QStringLiteral(QML_COMPONENTS "/") + file));
    QVERIFY(m_view->rootObject());
    m_view->show();
    m_view->requestActivate();
    QVERIFY(QTest::qWaitForWindowActive(m_view.get()));
}

void TestTextComposition::compose(const QString& word)
{
    QInputMethodEvent event(word, {});
    QCoreApplication::sendEvent(m_view->focusObject(), &event);
}

QQuickItem* TestTextComposition::button(const char* property, const QVariant& value) const
{
    QList<QQuickItem*> items{m_view->contentItem()};
    for (qsizetype i = 0; i < items.size(); i++) {
        items.append(items[i]->childItems());
        if (items[i]->inherits("QQuickAbstractButton")
            && QQmlProperty::read(items[i], property) == value) {
            return items[i];
        }
    }
    return nullptr;
}

void TestTextComposition::composed_channel_name_can_be_joined()
{
    load("ChannelList.qml");
    QObject* dialog = nullptr;
    for (auto* object : m_view->rootObject()->findChildren<QObject*>()) {
        if (object->property("channelName").isValid()) dialog = object;
    }
    QVERIFY(dialog);
    QMetaObject::invokeMethod(dialog, "open");
    QTRY_VERIFY(dialog->property("opened").toBool());

    QQuickItem* join = button("text", "Join");
    QVERIFY(join);
    QVERIFY(!join->isEnabled());

    compose("taketv");
    QVERIFY(join->isEnabled());
    QMetaObject::invokeMethod(join, "clicked");
    QCOMPARE(m_bridge.joined, QString("twitch/taketv"));
    QCOMPARE(dialog->property("channelName").toString(), QString("taketv"));
}

void TestTextComposition::composed_word_is_sent()
{
    load("ChatInputBar.qml");
    QSignalSpy sent(m_view->rootObject(), SIGNAL(sendMessage(QString)));
    QMetaObject::invokeMethod(m_view->rootObject(), "startReply",
                              Q_ARG(QVariant, ""), Q_ARG(QVariant, ""), Q_ARG(QVariant, ""));
    QQuickItem* send = button("icon.source", QUrl("qrc:/icons/send.svg"));
    QVERIFY(send);
    QVERIFY(!send->isEnabled());

    compose("hello");
    QVERIFY(send->isEnabled());
    QMetaObject::invokeMethod(send, "clicked");
    QCOMPARE(sent.size(), 1);
    QCOMPARE(sent[0][0].toString(), QString("hello"));
    QVERIFY(!send->isEnabled());

    for (const char key : {'g', 'o', 'o', 'd', ' '}) QTest::keyClick(m_view.get(), key);
    compose("bye");
    QTest::keyClick(m_view.get(), Qt::Key_Return);
    QCOMPARE(sent.size(), 2);
    QCOMPARE(sent[1][0].toString(), QString("good bye"));
    QVERIFY(!send->isEnabled());
}

QTEST_MAIN(TestTextComposition)
#include "test_text_composition.moc"
