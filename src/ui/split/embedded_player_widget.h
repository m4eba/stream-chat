#ifndef EMBEDDED_PLAYER_WIDGET_H
#define EMBEDDED_PLAYER_WIDGET_H

#include "pane_view.h"

class PlayerCellWidget;
class QDropEvent;

/**
 * Wrapper widget for embedding a PlayerCellWidget in a split pane.
 *
 * Key differences from floating PlayerCellWidget:
 * - Top bar is hidden (SplitPaneHeader handles channel name/close)
 * - Drop zones are disabled (SplitPane handles drops)
 * - Can be linked for auto-mute via StreamPlayerManager
 */
class EmbeddedPlayerWidget : public PaneView {
    Q_OBJECT

public:
    // Plays the stream, or the VOD of a VodViews::player()
    explicit EmbeddedPlayerWidget(const ViewKey& view,
                                   const QString& channelName,
                                   QWidget* parent = nullptr);
    ~EmbeddedPlayerWidget() override;

    // Moves it to a floating window
    QList<QWidget*> headerActions() override;
    bool moveToOwnWindow(const QPoint& globalPos) override;

    ConnectionKey connectionKey() const { return m_key; }
    QString channelName() const { return m_channelName; }
    void showControls(bool isShown, int top) override;
    bool hasControlsAt(const QPoint& globalPos) const override;

    // Forward playback controls
    void play();
    void stop();
    bool isPlaying() const;
    void setMuted(bool muted);
    bool isMuted() const;
    void setVolume(float volume);
    float volume() const;

signals:
    void playbackError(const QString& error);

protected:
    void dragEnterEvent(QDragEnterEvent* event) override;
    void dragMoveEvent(QDragMoveEvent* event) override;
    void dragLeaveEvent(QDragLeaveEvent* event) override;
    void dropEvent(QDropEvent* event) override;
    void paintEvent(QPaintEvent* event) override;

private:
    DropZone detectDropZone(const QPoint& pos) const;
    void updateDropZoneOverlay();

    PlayerCellWidget* m_player;
    QWidget* m_dropZoneOverlay;  // Overlay widget for drop zone visualization
    ConnectionKey m_key;
    QString m_channelName;
    DropZone m_currentDropZone = DropZone::None;
};

#endif // EMBEDDED_PLAYER_WIDGET_H
