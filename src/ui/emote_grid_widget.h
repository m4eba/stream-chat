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
    bool animated = false;   // Kick emotes turn out to be animated only after loading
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

    void setEmotes(const QList<Emote>& emotes);
    // Sections without a title get no header
    void setSections(const QList<EmoteSection>& sections);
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
    int getEmoteWidth(const EmoteCell& cell) const;

    QList<EmoteCell> m_cells;
    QList<SectionHeader> m_headers;
    QHash<QUrl, QList<int>> m_urlToCellIndices;  // Map URL to cell indices for async loading
    QTimer* m_animationTimer;

    int m_emoteSize = 32;
    int m_spacing = 4;
    int m_hoveredIndex = -1;
    QHash<int, QString> m_sectionTitles;  // Keyed by the index of the first emote

    bool m_needsLayout = true;
};

#endif // EMOTE_GRID_WIDGET_H
