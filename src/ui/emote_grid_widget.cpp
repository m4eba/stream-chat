#include "emote_grid_widget.h"
#include "services/image_cache.h"
#include <QPainter>
#include <QMouseEvent>
#include <QContextMenuEvent>
#include <QMovie>
#include <QBuffer>

EmoteGridWidget::EmoteGridWidget(QWidget* parent)
    : QWidget(parent)
    , m_animationTimer(new QTimer(this))
{
    setMouseTracking(true);
    setAttribute(Qt::WA_OpaquePaintEvent, false);

    // Animation timer for animated emotes
    connect(m_animationTimer, &QTimer::timeout, this, &EmoteGridWidget::onAnimationFrame);

    // Connect to image cache
    connect(ImageCache::instance(), &ImageCache::imageLoaded,
            this, &EmoteGridWidget::onImageLoaded);
    connect(ImageCache::instance(), &ImageCache::animationLoaded,
            this, &EmoteGridWidget::onAnimationLoaded);
}

EmoteGridWidget::~EmoteGridWidget()
{
    cleanupMovies();
}

void EmoteGridWidget::setEmotes(const QList<Emote>& emotes)
{
    cleanupMovies();
    m_cells.clear();
    m_headers.clear();
    m_urlToCellIndices.clear();
    m_hoveredIndex = -1;
    m_globalStartIndex = -1;

    m_cells.reserve(emotes.size());
    for (int i = 0; i < emotes.size(); ++i) {
        EmoteCell cell;
        cell.emote = emotes[i];
        m_cells.append(cell);

        // Track URL -> cell index for async loading
        QUrl url = cell.emote.bestUrl(m_emoteSize);
        m_urlToCellIndices[url].append(i);
    }

    m_needsLayout = true;
    layoutEmotes();

    // Images are lazy-loaded in paintEvent when cells become visible
    update();
}

void EmoteGridWidget::setEmotesWithSections(const QList<Emote>& channelEmotes, const QList<Emote>& globalEmotes)
{
    cleanupMovies();
    m_cells.clear();
    m_headers.clear();
    m_urlToCellIndices.clear();
    m_hoveredIndex = -1;

    // Add channel emotes first (no header needed - they come first)
    for (int i = 0; i < channelEmotes.size(); ++i) {
        EmoteCell cell;
        cell.emote = channelEmotes[i];
        m_cells.append(cell);

        QUrl url = cell.emote.bestUrl(m_emoteSize);
        m_urlToCellIndices[url].append(m_cells.size() - 1);
    }

    // Mark where global emotes start
    m_globalStartIndex = m_cells.size();

    // Add global emotes
    for (int i = 0; i < globalEmotes.size(); ++i) {
        EmoteCell cell;
        cell.emote = globalEmotes[i];
        m_cells.append(cell);

        QUrl url = cell.emote.bestUrl(m_emoteSize);
        m_urlToCellIndices[url].append(m_cells.size() - 1);
    }

    m_needsLayout = true;
    layoutEmotes();

    // Images are lazy-loaded in paintEvent when cells become visible
    update();
}

void EmoteGridWidget::clear()
{
    cleanupMovies();
    m_cells.clear();
    m_headers.clear();
    m_urlToCellIndices.clear();
    m_hoveredIndex = -1;
    m_globalStartIndex = -1;
    m_animationTimer->stop();
    setMinimumHeight(0);
    update();
}

void EmoteGridWidget::setEmoteSize(int size)
{
    if (m_emoteSize != size) {
        m_emoteSize = size;
        m_needsLayout = true;
        layoutEmotes();
        update();
    }
}

void EmoteGridWidget::setSpacing(int spacing)
{
    if (m_spacing != spacing) {
        m_spacing = spacing;
        m_needsLayout = true;
        layoutEmotes();
        update();
    }
}

int EmoteGridWidget::getEmoteWidth(const EmoteCell& cell) const
{
    // If we have a loaded pixmap, use its actual width
    if (!cell.pixmap.isNull()) {
        return cell.pixmap.width();
    }
    if (!cell.scaledFrame.isNull()) {
        return cell.scaledFrame.width();
    }
    // Default: assume square emote
    return m_emoteSize;
}

void EmoteGridWidget::layoutEmotes()
{
    if (m_cells.isEmpty()) {
        m_headers.clear();
        setMinimumHeight(0);
        return;
    }

    m_headers.clear();
    int availableWidth = width() - m_spacing * 2;
    if (availableWidth <= 0) availableWidth = 300;  // Default

    int x = m_spacing;
    int y = m_spacing;
    int rowHeight = m_emoteSize;
    const int headerHeight = 20;

    for (int i = 0; i < m_cells.size(); ++i) {
        // Check if we need to add "Global:" header
        if (i == m_globalStartIndex && m_globalStartIndex > 0) {
            // Start new row for header
            if (x > m_spacing) {
                y += rowHeight + m_spacing;
                x = m_spacing;
            }

            SectionHeader header;
            header.title = "Global:";
            header.rect = QRect(m_spacing, y, availableWidth, headerHeight);
            m_headers.append(header);
            y += headerHeight + m_spacing;
        }

        int emoteWidth = getEmoteWidth(m_cells[i]);
        // Clamp width to reasonable bounds
        emoteWidth = qBound(m_emoteSize / 2, emoteWidth, m_emoteSize * 4);

        // Check if emote fits in current row
        if (x + emoteWidth > availableWidth + m_spacing && x > m_spacing) {
            // Wrap to next row
            y += rowHeight + m_spacing;
            x = m_spacing;
        }

        m_cells[i].rect = QRect(x, y, emoteWidth, m_emoteSize);
        x += emoteWidth + m_spacing;
    }

    // Calculate total height
    int totalHeight = y + rowHeight + m_spacing;
    setMinimumHeight(totalHeight);

    m_needsLayout = false;
}

void EmoteGridWidget::loadEmoteImage(EmoteCell& cell)
{
    QUrl url = cell.emote.bestUrl(m_emoteSize);

    if (cell.emote.isAnimated()) {
        // Get shared movie from ImageCache (do NOT delete)
        QMovie* movie = ImageCache::instance()->getAnimation(url);
        if (movie && movie->isValid()) {
            cell.movie = movie;
            m_activeMovies.insert(movie);
            // Movie is already started by ImageCache
        }
    } else {
        QPixmap pixmap = ImageCache::instance()->getImage(url);
        if (!pixmap.isNull()) {
            cell.pixmap = pixmap.scaledToHeight(m_emoteSize, Qt::SmoothTransformation);
            // Re-layout since we now know the actual width
            m_needsLayout = true;
        }
    }
}

void EmoteGridWidget::cleanupMovies()
{
    // Movies are owned by ImageCache, just clear our references
    m_activeMovies.clear();
}

void EmoteGridWidget::paintEvent(QPaintEvent* event)
{
    Q_UNUSED(event);

    QPainter painter(this);
    painter.setRenderHint(QPainter::SmoothPixmapTransform);

    // Calculate visible area (widget is inside QScrollArea)
    QRect visibleRect = visibleRegion().boundingRect();
    if (visibleRect.isEmpty()) {
        visibleRect = rect();
    }

    // Draw section headers (only visible ones)
    painter.setPen(QColor(150, 150, 150));
    QFont headerFont = painter.font();
    headerFont.setPointSize(9);
    headerFont.setBold(true);
    painter.setFont(headerFont);

    for (const SectionHeader& header : m_headers) {
        if (header.rect.intersects(visibleRect)) {
            painter.drawText(header.rect, Qt::AlignLeft | Qt::AlignVCenter, header.title);
        }
    }

    // Draw emotes - only process visible cells
    bool hasRunningAnimations = false;

    for (int i = 0; i < m_cells.size(); ++i) {
        EmoteCell& cell = m_cells[i];

        // Skip cells outside visible area
        if (!cell.rect.intersects(visibleRect)) {
            continue;
        }

        // Lazy load: trigger loading for newly visible cells
        if (!cell.loadRequested) {
            loadEmoteImage(cell);
            cell.loadRequested = true;
        }

        // Draw hover highlight
        if (i == m_hoveredIndex) {
            painter.fillRect(cell.rect.adjusted(-2, -2, 2, 2),
                           QColor(255, 255, 255, 30));
        }

        QPixmap pixmap;

        // Re-fetch movie if it was evicted from cache
        if (!cell.movie && cell.emote.isAnimated()) {
            QUrl url = cell.emote.bestUrl(m_emoteSize);
            cell.movie = ImageCache::instance()->getAnimation(url);
        }

        if (cell.movie && cell.movie->state() == QMovie::Running) {
            hasRunningAnimations = true;
            // Animated emote - get current frame
            int currentFrame = cell.movie->currentFrameNumber();
            if (currentFrame != cell.lastFrameNumber || cell.scaledFrame.isNull()) {
                QImage frame = cell.movie->currentImage();
                if (!frame.isNull()) {
                    pixmap = QPixmap::fromImage(frame).scaledToHeight(m_emoteSize, Qt::SmoothTransformation);
                    cell.scaledFrame = pixmap;
                    cell.lastFrameNumber = currentFrame;
                    // Update rect width if needed
                    if (pixmap.width() != cell.rect.width()) {
                        m_needsLayout = true;
                    }
                }
            } else {
                pixmap = cell.scaledFrame;
            }
        } else if (!cell.pixmap.isNull()) {
            pixmap = cell.pixmap;
        }

        if (!pixmap.isNull()) {
            // Center the pixmap vertically in the cell
            int drawX = cell.rect.x();
            int drawY = cell.rect.y() + (cell.rect.height() - pixmap.height()) / 2;
            painter.drawPixmap(drawX, drawY, pixmap);
        }
    }

    // Start animation timer if visible cells have running animations
    if (hasRunningAnimations && !m_animationTimer->isActive()) {
        m_animationTimer->start(33);
    }

    // Trigger relayout if needed (deferred to avoid layout during paint)
    if (m_needsLayout) {
        QTimer::singleShot(0, this, &EmoteGridWidget::layoutEmotes);
    }
}

void EmoteGridWidget::mousePressEvent(QMouseEvent* event)
{
    if (event->button() == Qt::LeftButton) {
        EmoteCell* cell = cellAt(event->pos());
        if (cell) {
            emit emoteClicked(cell->emote);
        }
    }
    QWidget::mousePressEvent(event);
}

void EmoteGridWidget::mouseDoubleClickEvent(QMouseEvent* event)
{
    if (event->button() == Qt::LeftButton) {
        EmoteCell* cell = cellAt(event->pos());
        if (cell) {
            emit emoteDoubleClicked(cell->emote);
        }
    }
    QWidget::mouseDoubleClickEvent(event);
}

void EmoteGridWidget::mouseMoveEvent(QMouseEvent* event)
{
    int newHovered = -1;
    for (int i = 0; i < m_cells.size(); ++i) {
        if (m_cells[i].rect.contains(event->pos())) {
            newHovered = i;
            break;
        }
    }

    if (newHovered != m_hoveredIndex) {
        m_hoveredIndex = newHovered;
        if (newHovered >= 0) {
            emit emoteHovered(m_cells[newHovered].emote);
            setCursor(Qt::PointingHandCursor);
            setToolTip(m_cells[newHovered].emote.code());
        } else {
            setCursor(Qt::ArrowCursor);
            setToolTip(QString());
        }
        update();
    }

    QWidget::mouseMoveEvent(event);
}

void EmoteGridWidget::contextMenuEvent(QContextMenuEvent* event)
{
    EmoteCell* cell = cellAt(event->pos());
    if (cell) {
        emit emoteContextMenu(cell->emote, event->globalPos());
    }
}

void EmoteGridWidget::resizeEvent(QResizeEvent* event)
{
    QWidget::resizeEvent(event);
    layoutEmotes();
    update();
}

EmoteCell* EmoteGridWidget::cellAt(const QPoint& pos)
{
    for (int i = 0; i < m_cells.size(); ++i) {
        if (m_cells[i].rect.contains(pos)) {
            return &m_cells[i];
        }
    }
    return nullptr;
}

void EmoteGridWidget::onAnimationFrame()
{
    bool hasActiveAnimations = false;

    for (const auto& cell : m_cells) {
        if (cell.movie && cell.movie->state() == QMovie::Running) {
            hasActiveAnimations = true;
            break;
        }
    }

    if (hasActiveAnimations) {
        update();
    } else {
        m_animationTimer->stop();
    }
}

void EmoteGridWidget::onImageLoaded(const QUrl& url, const QPixmap& pixmap)
{
    if (!m_urlToCellIndices.contains(url)) return;

    const auto& indices = m_urlToCellIndices[url];
    for (int i : indices) {
        // Accept image if we don't already have a movie (animation takes priority)
        if (i < m_cells.size() && !m_cells[i].movie) {
            m_cells[i].pixmap = pixmap.scaledToHeight(m_emoteSize, Qt::SmoothTransformation);
            m_needsLayout = true;  // Re-layout with actual width
        }
    }
    layoutEmotes();
    update();
}

void EmoteGridWidget::onAnimationLoaded(const QUrl& url, QMovie* movie)
{
    Q_UNUSED(movie);

    if (!m_urlToCellIndices.contains(url)) return;

    const auto& indices = m_urlToCellIndices[url];
    for (int i : indices) {
        // Accept animation regardless of isAnimated() flag - ImageCache auto-detects
        if (i < m_cells.size() && !m_cells[i].movie) {
            // Get shared movie from ImageCache (do NOT delete)
            QMovie* sharedMovie = ImageCache::instance()->getAnimation(url);
            if (sharedMovie && sharedMovie->isValid()) {
                m_cells[i].movie = sharedMovie;
                m_activeMovies.insert(sharedMovie);
                // Movie is already started by ImageCache
            }
        }
    }

    if (!m_animationTimer->isActive()) {
        m_animationTimer->start(33);
    }
    update();
}
