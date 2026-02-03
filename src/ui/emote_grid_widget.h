#ifndef EMOTE_GRID_WIDGET_H
#define EMOTE_GRID_WIDGET_H

#include <QWidget>
#include <QTimer>
#include <QHash>
#include <QPixmap>
#include <QPointer>
#include "core/models/emote.h"

class QMovie;
class ImageCache;

// Stores layout info for a single emote in the grid
struct EmoteCell {
    Emote emote;
    QRect rect;
    QPixmap pixmap;
    QPointer<QMovie> movie;  // Weak ref - auto-nulls when movie deleted
    int lastFrameNumber = -1;
    QPixmap scaledFrame;
    bool loadRequested = false;
};

// Section header in the grid
struct SectionHeader {
    QString title;
    QRect rect;
};

class EmoteGridWidget : public QWidget {
    Q_OBJECT

public:
    explicit EmoteGridWidget(QWidget* parent = nullptr);
    ~EmoteGridWidget();

    // Set emotes with optional sections
    void setEmotes(const QList<Emote>& emotes);
    void setEmotesWithSections(const QList<Emote>& channelEmotes, const QList<Emote>& globalEmotes);
    void clear();

    int emoteSize() const { return m_emoteSize; }
    void setEmoteSize(int size);

    int spacing() const { return m_spacing; }
    void setSpacing(int spacing);

signals:
    void emoteClicked(const Emote& emote);
    void emoteDoubleClicked(const Emote& emote);
    void emoteHovered(const Emote& emote);
    void emoteContextMenu(const Emote& emote, const QPoint& globalPos);

protected:
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseDoubleClickEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void contextMenuEvent(QContextMenuEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;

private slots:
    void onAnimationFrame();
    void onImageLoaded(const QUrl& url, const QPixmap& pixmap);
    void onAnimationLoaded(const QUrl& url, QMovie* movie);

private:
    void layoutEmotes();
    EmoteCell* cellAt(const QPoint& pos);
    void loadEmoteImage(EmoteCell& cell);
    void cleanupMovies();
    int getEmoteWidth(const EmoteCell& cell) const;

    QList<EmoteCell> m_cells;
    QList<SectionHeader> m_headers;
    QHash<QUrl, QList<int>> m_urlToCellIndices;  // Map URL to cell indices for async loading
    QSet<QMovie*> m_activeMovies;
    QTimer* m_animationTimer;

    int m_emoteSize = 32;
    int m_spacing = 4;
    int m_hoveredIndex = -1;
    int m_globalStartIndex = -1;  // Index where global emotes start

    bool m_needsLayout = true;
};

#endif // EMOTE_GRID_WIDGET_H
