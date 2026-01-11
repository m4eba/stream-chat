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

class ImageCache : public QObject {
    Q_OBJECT

public:
    static ImageCache* instance();

    // Get cached image or start loading
    QPixmap getImage(const QUrl& url, const QSize& size = QSize());

    // Get animated image - creates a new QMovie instance (caller owns it)
    QMovie* getAnimation(const QUrl& url, QObject* parent = nullptr);

    // Check if image is cached
    bool hasImage(const QUrl& url) const;
    bool hasAnimation(const QUrl& url) const;

    // Clear cache
    void clear();
    void clearExpired();

signals:
    void imageLoaded(const QUrl& url, const QPixmap& pixmap);
    void animationLoaded(const QUrl& url, QMovie* movie);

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
    QHash<QString, QMovie*> m_movieCache;         // Actual QMovie instances (shared)
    QSet<QString> m_loading;

    static const int MAX_CACHE_SIZE = 1000;
    static const int MAX_MOVIE_CACHE_SIZE = 100;  // Limit active QMovie objects
};

#endif // IMAGE_CACHE_H
