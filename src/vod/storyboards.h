#ifndef STORYBOARDS_H
#define STORYBOARDS_H

#include <QCache>
#include <QHash>
#include <QImage>
#include <QObject>
#include <QSet>
#include <QUrl>
#include "core/models/vod.h"

/**
 * The small pictures of VODs. Loads them when they are asked for, and keeps
 * those that were used last.
 */
class Storyboards : public QObject {
    Q_OBJECT

public:
    static Storyboards* instance();
    static void shutdown();  // Must run before QApplication is destroyed

    // What could be seen at that time. While it loads, the picture before it. Null if there is none
    QImage picture(const Vod& vod, double seconds);
    bool isMissing(const Vod& vod) const;

signals:
    void loaded(PlatformType platform, const QString& id);

private:
    using Key = QPair<int, QString>;
    static Key keyOf(const Vod& vod) { return {static_cast<int>(vod.platform), vod.id}; }

    Storyboards();
    void loadSheet(const Vod& vod, const QUrl& url);
    void onSheet(const Vod& vod, const QUrl& url, const QByteArray& data, bool canRetry);
    void sheetDone(const Key& key, const QUrl& url);
    void onMissingSheet(const Vod& vod);

    static constexpr int KEPT_KILOBYTES = 120 * 1024;
    static constexpr int KEPT_STORYBOARDS = 200;
    static constexpr int RETRY_DELAY = 10000;
    static constexpr int TIMEOUT = 20000;

    static Storyboards* s_instance;
    QHash<Key, Storyboard> m_storyboards;  // Invalid ones too, so they aren't asked for again
    QSet<Key> m_loading;
    QHash<Key, QSet<QUrl>> m_loadingSheets;
    QSet<QUrl> m_missingSheets;
    QPair<Key, QImage> m_lastPicture;
    QCache<QUrl, QImage> m_sheets;
};

#endif // STORYBOARDS_H
