#include <QtTest>
#include <QDropEvent>
#include <QJsonArray>
#include <QJsonDocument>
#include <QMimeData>
#include <QTextEdit>
#include <QWindow>
#include "core/models/message_query.h"
#include "helpers/desktop_test_harness.h"
#include "ui/split/split_pane.h"
#include "ui/views/model_status_view.h"
#include "vod/vod_views.h"

Q_DECLARE_METATYPE(ViewKey)

// While something is dragged over a pane, a blue rectangle shows where it will go. Looks at the pixels,
// because the rectangle is no use behind the content of the pane.
class TestDropPreview : public QObject {
    Q_OBJECT
    std::unique_ptr<DesktopTestHarness> app;
    QMimeData mime;

    SplitContainer* container() { return app->tabs()->splitContainer(); }
    static QByteArray vods()
    {
        QJsonArray edges;
        for (int i = 0; i < 20; ++i) {
            edges.append(QJsonObject{{"node", QJsonObject{
                {"id", QString::number(1000 - i)}, {"title", QString("VOD %1").arg(i)},
                {"recordedAt", "2026-05-01T10:00:00Z"}, {"lengthSeconds", 6}, {"status", "RECORDED"},
                {"owner", QJsonObject{{"id", "alpha"}, {"login", "alpha"}, {"displayName", "Alpha"}}}}}});
        }
        return QJsonDocument(QJsonObject{{"data", QJsonObject{{"user", QJsonObject{{"id", "alpha"},
            {"videos", QJsonObject{{"totalCount", 20}, {"pageInfo", QJsonObject{{"hasNextPage", false}}},
                                   {"edges", edges}}}}}}}}).toJson();
    }
    static ViewKey vodList() { return VodViews::list(PlatformType::Twitch, "alpha"); }

    // Sends the events to the window, so Qt picks the target widgets like in a real drag
    void moveTo(const QPoint& pos)
    {
        QWidget* window = container()->window();
        QDragMoveEvent move(container()->mapTo(window, pos), Qt::MoveAction, &mime, Qt::LeftButton, Qt::NoModifier);
        QCoreApplication::sendEvent(window->windowHandle(), &move);
    }
    void enter(const QPoint& pos)
    {
        QWidget* window = container()->window();
        QDragEnterEvent event(container()->mapTo(window, pos), Qt::MoveAction, &mime, Qt::LeftButton, Qt::NoModifier);
        QCoreApplication::sendEvent(window->windowHandle(), &event);
        moveTo(pos);
    }
    void leave()
    {
        QDragLeaveEvent event;
        QCoreApplication::sendEvent(container()->window()->windowHandle(), &event);
    }
    QImage picture() { return container()->grab().toImage().convertToFormat(QImage::Format_RGB32); }
    // Once nothing loads anymore
    QImage calmPicture()
    {
        QImage last = picture();
        for (int calm = 0, tries = 0; calm < 5 && tries < 100; ++tries) {
            QTest::qWait(60);
            const QImage next = picture();
            calm = next == last ? calm + 1 : 0;
            last = next;
        }
        return last;
    }

    static bool isNear(QRgb a, QRgb b, int tolerance)
    {
        return qAbs(qRed(a) - qRed(b)) <= tolerance && qAbs(qGreen(a) - qGreen(b)) <= tolerance
            && qAbs(qBlue(a) - qBlue(b)) <= tolerance;
    }
    static QRgb tinted(QRgb color)
    {
        const auto mix = [](int below, int above) { return (below * 135 + above * 120) / 255; };
        return qRgb(mix(qRed(color), 100), mix(qGreen(color), 149), mix(qBlue(color), 237));
    }
    // Empty if `area` got the tint once and everything else is as before. No area: all is as before
    static QString problem(const QImage& before, const QImage& after, const QRect& area)
    {
        if (before.size() != after.size()) return "The size changed";
        int missing = 0, wrong = 0, outside = 0;
        const QRect inside = area.isNull() ? area : area.adjusted(3, 3, -3, -3);
        const QRect around = area.isNull() ? area : area.adjusted(-2, -2, 2, 2);
        for (int y = 0; y < before.height(); y += 3) {
            for (int x = 0; x < before.width(); x += 3) {
                const QRgb old = before.pixel(x, y), now = after.pixel(x, y);
                if (inside.contains(x, y) && !isNear(now, tinted(old), 6)) ++(isNear(now, old, 2) ? missing : wrong);
                if (!around.contains(x, y) && !isNear(now, old, 2)) ++outside;
            }
        }
        const int total = inside.width() * inside.height() / 9;
        if (missing <= total / 100 && wrong <= total / 100 && outside <= 20) return {};
        return QString("of %1 points %2 without a preview, %3 with another color, %4 outside of it")
            .arg(total).arg(missing).arg(wrong).arg(outside);
    }
    // Half of the widget that takes the drag, or all of it
    QRect expectedArea(const QPoint& pos)
    {
        QWidget* target = container()->childAt(pos);
        // The message field accepts only text
        while (target && (!target->acceptDrops() || qobject_cast<QTextEdit*>(target->parentWidget())
                          || qobject_cast<QTextEdit*>(target))) target = target->parentWidget();
        if (!target) return {};
        const QPoint local = target->mapFrom(container(), pos);
        const int w = target->width(), h = target->height(), edge = qMin(w, h) / 4;
        QRect area = target->rect();
        if (local.x() < edge) area.setWidth(w / 2);
        else if (local.x() > w - edge) area.setLeft(w / 2);
        else if (local.y() < edge) area.setHeight(h / 2);
        else if (local.y() > h - edge) area.setTop(h / 2);
        return area.translated(target->mapTo(container(), QPoint()));
    }

private slots:
    void initTestCase()
    {
        app = std::make_unique<DesktopTestHarness>();
        app->twitchGql = [](const QByteArray&) { return vods(); };
    }
    void init()
    {
        mime.clear();
        ViewDrag::write(&mime, {ViewKey::chat({PlatformType::Twitch, "dragged", 0}), "dragged", {}});
    }
    void cleanup() { app->clear(); }

    void everyPaneShowsWhereTheDropGoes_data()
    {
        const ConnectionKey channel{PlatformType::Twitch, "alpha", 0};
        QTest::addColumn<ViewKey>("view");
        QTest::newRow("chat") << ViewKey::chat(channel);
        QTest::newRow("VOD list") << vodList();
        QTest::newRow("model status") << ViewKey{ModelStatusView::TYPE, {}, {}};
        QTest::newRow("VOD chat") << VodViews::chat(PlatformType::Twitch, "alpha", "1000");
        QTest::newRow("search") << MessageQuery("hello").view();
        QTest::newRow("filter") << MessageQuery("hello", MessageQuery::Kind::Filter).view();
        QTest::newRow("of a newer version") << ViewKey{"unknown", channel, {}};
#ifdef HAVE_MULTIMEDIA
        QTest::newRow("player") << ViewKey::video(channel);
        QTest::newRow("VOD player") << VodViews::player(PlatformType::Twitch, "alpha", "1000");
#endif
    }
    void everyPaneShowsWhereTheDropGoes()
    {
        QFETCH(ViewKey, view);
        ChatTabManager::instance()->openTab(view, "alpha");
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        QCOMPARE(container()->findChildren<SplitPane*>().size(), 1);
        const QImage before = calmPicture();
        const int w = container()->width(), h = container()->height();
        const QList<QPair<const char*, QPoint>> points{
            {"left", {10, h / 2}}, {"right", {w - 10, h / 2}}, {"top", {w / 2, 60}}, {"header", {w / 2, 10}},
            {"bottom", {w / 2, h - 110}}, {"lowest", {w / 2, h - 20}}, {"center", {w / 2, h / 2}}};
        enter({w / 2, h / 2});
        QStringList problems;
        for (const auto& [name, pos] : points) {
            moveTo(pos);
            const QString found = problem(before, picture(), expectedArea(pos));
            if (!found.isEmpty()) problems.append(QString("%1: %2").arg(name, found));
        }
        QVERIFY2(problems.isEmpty(), qPrintable("\n" + problems.join('\n')));
        leave();
        QCOMPARE(problem(before, picture(), {}), QString());

        // Onto itself, which changes nothing
        const QUuid own = container()->splitTree().rootId();
        mime.clear();
        ViewDrag::write(&mime, {view, "alpha", own});
        enter({w / 2, h / 2});
        QCOMPARE(problem(before, picture(), expectedArea({w / 2, h / 2})), QString());
        QWidget* window = container()->window();
        QDropEvent drop(container()->mapTo(window, QPoint(w / 2, h / 2)), Qt::MoveAction, &mime, Qt::LeftButton,
                        Qt::NoModifier);
        QCoreApplication::sendEvent(window->windowHandle(), &drop);
        QCOMPARE(problem(before, picture(), {}), QString());
        QCOMPARE(container()->splitTree().rootId(), own);
    }
    void everythingThatCanBeDraggedHasAPreview()
    {
        ChatTabManager::instance()->openTab(vodList(), "alpha");
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        const QImage before = calmPicture();
        const QPoint pos(container()->width() - 10, container()->height() / 2);
        const ConnectionKey channel{PlatformType::Twitch, "dragged", 0};
        const auto check = [&] {
            enter(pos);
            const QString found = problem(before, picture(), expectedArea(pos));
            leave();
            return found;
        };
        QCOMPARE(check(), QString());  // Channel
        mime.clear();
        ViewDrag::write(&mime, {ViewKey::chat(channel), "dragged", QUuid::createUuid()});
        QCOMPARE(check(), QString());  // Pane
        mime.clear();
        ViewDrag::write(&mime, {ViewKey::video(channel), "dragged", {}});
        QCOMPARE(check(), QString());  // Player
        mime.clear();
        ViewDrag::writeTab(&mime, 12345, ViewKey::chat(channel),
                           Channel("dragged", "dragged", "dragged", PlatformType::Twitch));
        QCOMPARE(check(), QString());  // Tab
    }
    void theEdgesOfTheTabReplaceThePreviewOfThePane()
    {
        auto* manager = ChatTabManager::instance();
        const int id = manager->openTab(vodList(), "alpha");
        manager->addPaneToTab(id, ViewKey{ModelStatusView::TYPE, {}, {}}, "", manager->tab(id)->splitTree.rootId(),
                              SplitDirection::Horizontal, false);
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        QCOMPARE(container()->findChildren<SplitPane*>().size(), 2);
        const QImage before = calmPicture();
        const QRect all = container()->rect();
        const QPoint first(all.width() / 4, all.height() / 2), second(all.width() * 3 / 4, all.height() / 2);
        enter(first);
        QCOMPARE(problem(before, picture(), expectedArea(first)), QString());
        moveTo(second);
        QCOMPARE(problem(before, picture(), expectedArea(second)), QString());
        moveTo({all.width() - 5, all.height() / 2});
        QCOMPARE(problem(before, picture(), all.adjusted(all.width() / 2, 0, 0, 0)), QString());
        moveTo(second);
        QCOMPARE(problem(before, picture(), expectedArea(second)), QString());
        leave();
        QCOMPARE(problem(before, picture(), {}), QString());
    }
};
QTEST_MAIN(TestDropPreview)
#include "test_drop_preview.moc"
