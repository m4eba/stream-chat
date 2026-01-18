#ifndef IMAGE_CACHE_H
#define IMAGE_CACHE_H

#include <QObject>
#include <QHash>
#include <QPixmap>
#include <QUrl>
#include <QMutex>
#include <QMovie>
#include <QBuffer>
#include <QDir>
#include <QTimer>
#include <QElapsedTimer>
#include <QtConcurrent>

class ImageCache : public QObject {
    Q_OBJECT

public:
    static ImageCache* instance();

    // Get cached image or start loading
    QPixmap getImage(const QUrl& url, const QSize& size = QSize());

    // Get shared animated image - may return nullptr if evicted, re-fetch if needed
    QMovie* getAnimation(const QUrl& url);

    // Check if image is cached
    bool hasImage(const QUrl& url) const;
    bool hasAnimation(const QUrl& url) const;

    // Clear cache
    void clear();
    void clearExpired();

signals:
    void imageLoaded(const QUrl& url, const QPixmap& pixmap);
    void animationLoaded(const QUrl& url, QMovie* movie);

private slots:
    void cleanupUnusedMovies();

private:
    explicit ImageCache(QObject* parent = nullptr);
    void loadImage(const QUrl& url, bool isAnimated = false);
    QString cacheKey(const QUrl& url) const;
    QString diskCachePath(const QUrl& url) const;
    QByteArray loadFromDiskCache(const QUrl& url);
    void saveToDiskCache(const QUrl& url, const QByteArray& data);

    static ImageCache* s_instance;
    QString m_cacheDir;

    mutable QMutex m_mutex;
    QHash<QString, QPixmap> m_cache;
    QHash<QString, QByteArray> m_animationCache;  // Raw data for animations
    QHash<QString, QMovie*> m_movieCache;         // Shared QMovie instances
    QHash<QString, qint64> m_movieLastAccess;     // Last access time (ms since epoch)
    QSet<QString> m_loading;

    QTimer* m_cleanupTimer;
    QElapsedTimer m_elapsedTimer;  // For tracking time

    static const int MAX_CACHE_SIZE = 1000;
    static const int MOVIE_UNUSED_TIMEOUT_MS = 10000;  // 10 seconds
};

#endif // IMAGE_CACHE_H
