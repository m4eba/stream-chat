#include "image_cache.h"
#include "core/logging.h"
#include "http_handler.h"
#include <QMutexLocker>
#include <QBuffer>
#include <QImageReader>
#include <QStandardPaths>
#include <QCryptographicHash>
#include <QFile>
#include <QDir>
#include <QPainter>
#include <QSvgRenderer>
#include <QRegularExpression>

ImageCache* ImageCache::s_instance = nullptr;

// Helper function to detect if image data is animated (GIF or animated WebP)
static bool isAnimatedImage(const QByteArray& data)
{
    // Check for animated GIF
    if (data.startsWith("GIF89a") || data.startsWith("GIF87a")) {
        return true;
    }

    // Check for animated WebP
    // WebP format: RIFF....WEBP followed by chunks
    // Animated WebP has either:
    // - VP8X chunk with animation flag (bit 1) set
    // - ANIM chunk present
    if (data.size() >= 12 && data.startsWith("RIFF") && data.mid(8, 4) == "WEBP") {
        // Search for ANIM chunk (indicates animation)
        int pos = 12;
        while (pos + 8 <= data.size()) {
            QByteArray chunkId = data.mid(pos, 4);
            if (chunkId == "ANIM") {
                return true;
            }
            // VP8X chunk - check animation flag
            if (chunkId == "VP8X" && pos + 8 <= data.size()) {
                // Animation flag is bit 1 of the first byte after chunk size
                if (pos + 12 <= data.size()) {
                    unsigned char flags = static_cast<unsigned char>(data.at(pos + 8));
                    if (flags & 0x02) {  // Animation bit
                        return true;
                    }
                }
            }
            // Move to next chunk (4 byte ID + 4 byte size + size)
            if (pos + 4 > data.size()) break;
            quint32 chunkSize = static_cast<quint32>(
                (static_cast<unsigned char>(data.at(pos + 4))) |
                (static_cast<unsigned char>(data.at(pos + 5)) << 8) |
                (static_cast<unsigned char>(data.at(pos + 6)) << 16) |
                (static_cast<unsigned char>(data.at(pos + 7)) << 24));
            pos += 8 + chunkSize + (chunkSize & 1);  // Chunks are padded to even size
        }
    }

    return false;
}

ImageCache* ImageCache::instance()
{
    if (!s_instance) {
        s_instance = new ImageCache();
    }
    return s_instance;
}

ImageCache::ImageCache(QObject* parent)
    : QObject(parent)
    , m_cleanupTimer(new QTimer(this))
{
    // Setup disk cache directory
    m_cacheDir = QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + "/images";
    QDir().mkpath(m_cacheDir);

    // Start elapsed timer for tracking movie access times
    m_elapsedTimer.start();

    // Periodic cleanup of unused movies (every 5 seconds)
    connect(m_cleanupTimer, &QTimer::timeout, this, &ImageCache::cleanupUnusedMovies);
    m_cleanupTimer->start(5000);
}

QString ImageCache::cacheKey(const QUrl& url) const
{
    return url.toString();
}

QString ImageCache::diskCachePath(const QUrl& url) const
{
    QByteArray hash = QCryptographicHash::hash(url.toString().toUtf8(), QCryptographicHash::Md5);
    return m_cacheDir + "/" + hash.toHex() + ".cache";
}

QByteArray ImageCache::loadFromDiskCache(const QUrl& url)
{
    QFile file(diskCachePath(url));
    if (file.exists() && file.open(QIODevice::ReadOnly)) {
        return file.readAll();
    }
    return QByteArray();
}

void ImageCache::saveToDiskCache(const QUrl& url, const QByteArray& data)
{
    QFile file(diskCachePath(url));
    if (file.open(QIODevice::WriteOnly)) {
        file.write(data);
    }
}

bool ImageCache::hasImage(const QUrl& url) const
{
    QMutexLocker locker(&m_mutex);
    return m_cache.contains(cacheKey(url));
}

bool ImageCache::hasAnimation(const QUrl& url) const
{
    QMutexLocker locker(&m_mutex);
    return m_animationCache.contains(cacheKey(url));
}

QPixmap ImageCache::getImage(const QUrl& url, const QSize& size)
{
    QString key = cacheKey(url);

    // Handle data URIs directly (e.g., data:image/svg+xml;base64,...)
    QString urlStr = url.toString();
    if (urlStr.startsWith("data:image/")) {
        QMutexLocker locker(&m_mutex);
        if (m_cache.contains(key)) {
            QPixmap pixmap = m_cache.value(key);
            if (size.isValid() && !size.isEmpty()) {
                return pixmap.scaled(size, Qt::KeepAspectRatio, Qt::SmoothTransformation);
            }
            return pixmap;
        }

        // Parse and decode data URI
        QPixmap pixmap;
        bool loaded = false;
        int commaPos = urlStr.indexOf(',');
        if (commaPos > 0) {
            QString header = urlStr.left(commaPos);
            QString data = urlStr.mid(commaPos + 1);
            QByteArray imageData;

            if (header.contains("base64")) {
                imageData = QByteArray::fromBase64(data.toLatin1());
            } else {
                imageData = QByteArray::fromPercentEncoding(data.toLatin1());
            }

            if (header.contains("svg")) {
                // Render SVG
                QSvgRenderer renderer(imageData);
                if (renderer.isValid()) {
                    QSize svgSize = renderer.defaultSize();
                    if (svgSize.isEmpty()) {
                        svgSize = QSize(32, 32);
                    }
                    if (svgSize.width() < 32) {
                        svgSize = svgSize.scaled(32, 32, Qt::KeepAspectRatio);
                    }
                    pixmap = QPixmap(svgSize);
                    pixmap.fill(Qt::transparent);
                    QPainter painter(&pixmap);
                    renderer.render(&painter);
                    loaded = true;
                }
            } else {
                loaded = pixmap.loadFromData(imageData);
            }
        }

        if (loaded) {
            if (m_cache.size() >= MAX_CACHE_SIZE) {
                auto it = m_cache.begin();
                if (it != m_cache.end()) {
                    m_cache.erase(it);
                }
            }
            m_cache.insert(key, pixmap);
            if (size.isValid() && !size.isEmpty()) {
                return pixmap.scaled(size, Qt::KeepAspectRatio, Qt::SmoothTransformation);
            }
            return pixmap;
        }
        return QPixmap();
    }

    {
        QMutexLocker locker(&m_mutex);
        if (m_cache.contains(key)) {
            QPixmap pixmap = m_cache.value(key);
            if (size.isValid() && !size.isEmpty()) {
                return pixmap.scaled(size, Qt::KeepAspectRatio, Qt::SmoothTransformation);
            }
            return pixmap;
        }

        // Check if we have cached animation data for this URL
        if (m_animationCache.contains(key)) {
            // Emit signal asynchronously so caller can fetch their own QMovie
            QMetaObject::invokeMethod(this, [this, url]() {
                emit animationLoaded(url, nullptr);
            }, Qt::QueuedConnection);
            return QPixmap();  // Signal will notify that animation is ready
        }

        if (m_loading.contains(key)) {
            return QPixmap(); // Already loading
        }

        m_loading.insert(key);
    }

    // Check disk cache first
    QByteArray diskData = loadFromDiskCache(url);
    if (!diskData.isEmpty()) {
        // Auto-detect animated GIF and redirect to animation handling
        if (isAnimatedImage(diskData)) {
            {
                QMutexLocker locker(&m_mutex);
                m_loading.remove(key);
                if (m_animationCache.size() >= MAX_CACHE_SIZE) {
                    auto it = m_animationCache.begin();
                    if (it != m_animationCache.end()) {
                        m_animationCache.erase(it);
                    }
                }
                m_animationCache.insert(key, diskData);
            }
            qCDebug(lcImage) << "[ImageCache] Auto-detected animated image, treating as animation:" << url.toString().left(60);

            emit animationLoaded(url, nullptr);
            return QPixmap();  // Signal notifies animation data is ready
        }

        QPixmap pixmap;
        bool loaded = false;

        // Check if this is an SVG file
        if (diskData.startsWith("<?xml") || diskData.startsWith("<svg") ||
            url.toString().endsWith(".svg", Qt::CaseInsensitive)) {
            // Preprocess SVG to fix CSS styles that Qt can't handle
            QString svgStr = QString::fromUtf8(diskData);

            // First handle fill URLs with &quot; entities (before converting entities)
            // style="fill: url(&quot;#id&quot;);" -> fill="url(#id)"
            static QRegularExpression fillUrlQuotRe(R"(style="[^"]*fill:\s*url\(&quot;([^&]+)&quot;\)[^"]*")");
            svgStr.replace(fillUrlQuotRe, "fill=\"url(\\1)\"");

            // Convert HTML entities
            svgStr.replace("&quot;", "\"");

            // Convert CSS style="stop-color: rgb(r,g,b);" to stop-color="rgb(r,g,b)"
            static QRegularExpression stopColorRe(R"(style="stop-color:\s*([^;"]+);?")");
            svgStr.replace(stopColorRe, "stop-color=\"\\1\"");

            // Convert CSS style="fill-rule: ...; clip-rule: ...; fill: url(...);"
            static QRegularExpression fillUrlRe(R"(style="[^"]*fill:\s*url\(([^)]+)\)[^"]*")");
            svgStr.replace(fillUrlRe, "fill=\"url(\\1)\"");

            // Convert CSS style="fill: #xxx;" or style="fill: color;" to fill="color"
            static QRegularExpression fillColorRe(R"(style="[^"]*fill:\s*([^;"]+)[^"]*")");
            svgStr.replace(fillColorRe, "fill=\"\\1\"");

            QByteArray processedSvg = svgStr.toUtf8();
            qCDebug(lcImage) << "[ImageCache] Processed SVG:" << processedSvg.left(500);
            QSvgRenderer renderer(processedSvg);
            if (renderer.isValid()) {
                QSize svgSize = renderer.defaultSize();
                if (svgSize.isEmpty()) {
                    svgSize = QSize(32, 32);  // Default badge size
                }
                // Scale up small SVGs for better quality
                if (svgSize.width() < 32) {
                    svgSize = svgSize.scaled(32, 32, Qt::KeepAspectRatio);
                }
                pixmap = QPixmap(svgSize);
                pixmap.fill(Qt::transparent);
                QPainter painter(&pixmap);
                renderer.render(&painter);
                loaded = true;
            }
        }

        // Try regular image loading if SVG failed or not SVG
        if (!loaded) {
            loaded = pixmap.loadFromData(diskData);
        }

        if (loaded) {
            {
                QMutexLocker locker(&m_mutex);
                m_loading.remove(key);
                if (m_cache.size() >= MAX_CACHE_SIZE) {
                    auto it = m_cache.begin();
                    if (it != m_cache.end()) {
                        m_cache.erase(it);
                    }
                }
                m_cache.insert(key, pixmap);
            }
            qCDebug(lcImage) << "[ImageCache] Loaded:" << diskData.size() << "bytes (from disk cache)" << url.toString().left(60);
            emit imageLoaded(url, pixmap);
            if (size.isValid() && !size.isEmpty()) {
                return pixmap.scaled(size, Qt::KeepAspectRatio, Qt::SmoothTransformation);
            }
            return pixmap;
        }
    }

    loadImage(url, false);
    return QPixmap();
}

QMovie* ImageCache::getAnimation(const QUrl& url)
{
    QString key = cacheKey(url);
    qint64 now = m_elapsedTimer.elapsed();

    {
        QMutexLocker locker(&m_mutex);

        // Return existing shared movie if available
        if (m_movieCache.contains(key)) {
            m_movieLastAccess[key] = now;  // Update access time
            return m_movieCache.value(key);
        }

        // Create shared QMovie from cached raw data
        if (m_animationCache.contains(key)) {
            QByteArray data = m_animationCache.value(key);
            QBuffer* buffer = new QBuffer(this);
            buffer->setData(data);
            buffer->open(QIODevice::ReadOnly);
            QMovie* movie = new QMovie(buffer, QByteArray(), this);
            buffer->setParent(movie);  // Buffer will be deleted with movie

            m_movieCache.insert(key, movie);
            m_movieLastAccess[key] = now;  // Track access time
            movie->start();  // Always running for shared movies
            return movie;
        }

        if (m_loading.contains(key)) {
            return nullptr; // Already loading
        }

        m_loading.insert(key);
    }

    // Load from disk cache asynchronously to avoid blocking UI
    (void)QtConcurrent::run([this, url, key]() {
        QByteArray diskData = loadFromDiskCache(url);

        if (!diskData.isEmpty()) {
            {
                QMutexLocker locker(&m_mutex);
                m_loading.remove(key);
                if (m_animationCache.size() >= MAX_CACHE_SIZE) {
                    auto it = m_animationCache.begin();
                    if (it != m_animationCache.end()) {
                        m_animationCache.erase(it);
                    }
                }
                m_animationCache.insert(key, diskData);
            }

            // Emit on main thread
            QMetaObject::invokeMethod(this, [this, url]() {
                emit animationLoaded(url, nullptr);
            }, Qt::QueuedConnection);
            return;
        }

        // Not in disk cache, fetch from network
        QMetaObject::invokeMethod(this, [this, url]() {
            loadImage(url, true);
        }, Qt::QueuedConnection);
    });

    return nullptr;
}

void ImageCache::loadImage(const QUrl& url, bool isAnimated)
{
    QString urlStr = url.toString();
    bool isKickUrl = urlStr.contains("kick.com") || urlStr.contains("files.kick.com");

    QUrl fetchUrl = url;

    auto callback = [this, url, isAnimated](HttpHandler::Result result, const QByteArray& data) {
        QString key = cacheKey(url);

        {
            QMutexLocker locker(&m_mutex);
            m_loading.remove(key);
        }

        if (result != HttpHandler::Result::Success) {
            qCWarning(lcImage) << "ImageCache: Failed to load" << url.toString();
            return;
        }

        if (data.isEmpty()) {
            qCWarning(lcImage) << "ImageCache: Empty response for" << url.toString();
            return;
        }
        qCDebug(lcImage) << "[ImageCache] Loaded:" << data.size() << "bytes (from network)" << url.toString().left(60);

        // Save to disk cache
        saveToDiskCache(url, data);

        // Auto-detect animated image (GIF or animated WebP) even if isAnimated was false
        bool detectedAnimated = isAnimated || isAnimatedImage(data);

        if (detectedAnimated) {
            if (!isAnimated) {
                qCDebug(lcImage) << "[ImageCache] Auto-detected animated image from network:" << url.toString().left(60);
            }
            // Store raw data only - callers create their own QMovie instances
            {
                QMutexLocker locker(&m_mutex);
                if (m_animationCache.size() >= MAX_CACHE_SIZE) {
                    auto it = m_animationCache.begin();
                    if (it != m_animationCache.end()) {
                        m_animationCache.erase(it);
                    }
                }
                m_animationCache.insert(key, data);
            }

            emit animationLoaded(url, nullptr);  // Signal that animation data is ready
        } else {
            // Load as static pixmap
            QPixmap pixmap;
            bool loaded = false;

            // Check if this is an SVG file
            if (data.startsWith("<?xml") || data.startsWith("<svg") ||
                url.toString().endsWith(".svg", Qt::CaseInsensitive)) {
                // Preprocess SVG to fix CSS styles that Qt can't handle
                QString svgStr = QString::fromUtf8(data);

                // First handle fill URLs with &quot; entities (before converting entities)
                // style="fill: url(&quot;#id&quot;);" -> fill="url(#id)"
                static QRegularExpression fillUrlQuotRe(R"(style="[^"]*fill:\s*url\(&quot;([^&]+)&quot;\)[^"]*")");
                svgStr.replace(fillUrlQuotRe, "fill=\"url(\\1)\"");

                // Convert HTML entities
                svgStr.replace("&quot;", "\"");

                // Convert CSS style="stop-color: rgb(r,g,b);" to stop-color="rgb(r,g,b)"
                static QRegularExpression stopColorRe(R"(style="stop-color:\s*([^;"]+);?")");
                svgStr.replace(stopColorRe, "stop-color=\"\\1\"");

                // Convert CSS style="fill-rule: ...; clip-rule: ...; fill: url(...);"
                static QRegularExpression fillUrlRe(R"(style="[^"]*fill:\s*url\(([^)]+)\)[^"]*")");
                svgStr.replace(fillUrlRe, "fill=\"url(\\1)\"");

                // Convert CSS style="fill: #xxx;" or style="fill: color;" to fill="color"
                static QRegularExpression fillColorRe(R"(style="[^"]*fill:\s*([^;"]+)[^"]*")");
                svgStr.replace(fillColorRe, "fill=\"\\1\"");

                QByteArray processedSvg = svgStr.toUtf8();
                QSvgRenderer renderer(processedSvg);
                if (renderer.isValid()) {
                    QSize svgSize = renderer.defaultSize();
                    if (svgSize.isEmpty()) {
                        svgSize = QSize(32, 32);  // Default badge size
                    }
                    // Scale up small SVGs for better quality
                    if (svgSize.width() < 32) {
                        svgSize = svgSize.scaled(32, 32, Qt::KeepAspectRatio);
                    }
                    pixmap = QPixmap(svgSize);
                    pixmap.fill(Qt::transparent);
                    QPainter painter(&pixmap);
                    renderer.render(&painter);
                    loaded = true;
                }
            }

            // Try regular image loading if SVG failed or not SVG
            if (!loaded) {
                loaded = pixmap.loadFromData(data);
            }

            if (loaded) {
                {
                    QMutexLocker locker(&m_mutex);

                    if (m_cache.size() >= MAX_CACHE_SIZE) {
                        auto it = m_cache.begin();
                        if (it != m_cache.end()) {
                            m_cache.erase(it);
                        }
                    }

                    m_cache.insert(key, pixmap);
                }
                emit imageLoaded(url, pixmap);
            } else {
                qWarning() << "[ImageCache] Failed to decode image:" << url.toString().left(60) << "size:" << data.size();
            }
        }
    };

    // Use impersonation for Kick URLs to bypass Cloudflare
#ifdef MOBILE_BUILD
    QString fetchUrlStr = fetchUrl.toString();
#else
    QString fetchUrlStr = urlStr;
#endif

    if (isKickUrl) {
        HttpHandler::instance()->getImpersonated(fetchUrlStr, callback);
    } else {
        HttpHandler::instance()->get(fetchUrlStr, callback);
    }
}

void ImageCache::clear()
{
    QMutexLocker locker(&m_mutex);
    m_cache.clear();
    m_animationCache.clear();
    qDeleteAll(m_movieCache);
    m_movieCache.clear();
    m_movieLastAccess.clear();
}

void ImageCache::clearExpired()
{
    QMutexLocker locker(&m_mutex);

    // Clear static images if too large
    if (m_cache.size() > MAX_CACHE_SIZE * 0.75) {
        int toRemove = m_cache.size() / 4;
        auto it = m_cache.begin();
        while (toRemove > 0 && it != m_cache.end()) {
            it = m_cache.erase(it);
            toRemove--;
        }
    }

    // Clear animation raw data if too large
    if (m_animationCache.size() > MAX_CACHE_SIZE * 0.75) {
        int toRemove = m_animationCache.size() / 4;
        auto it = m_animationCache.begin();
        while (toRemove > 0 && it != m_animationCache.end()) {
            it = m_animationCache.erase(it);
            toRemove--;
        }
    }

    // Movies are cleaned up by cleanupUnusedMovies() based on access time
}

void ImageCache::cleanupUnusedMovies()
{
    QMutexLocker locker(&m_mutex);
    qint64 now = m_elapsedTimer.elapsed();

    QList<QString> toRemove;
    for (auto it = m_movieLastAccess.begin(); it != m_movieLastAccess.end(); ++it) {
        if (now - it.value() > MOVIE_UNUSED_TIMEOUT_MS) {
            toRemove.append(it.key());
        }
    }

    for (const QString& key : toRemove) {
        if (m_movieCache.contains(key)) {
            delete m_movieCache.take(key);
        }
        m_movieLastAccess.remove(key);
    }
}
