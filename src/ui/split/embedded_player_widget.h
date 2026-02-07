#ifndef EMBEDDED_PLAYER_WIDGET_H
#define EMBEDDED_PLAYER_WIDGET_H

#include <QWidget>
#include <QMimeData>
#include "services/chat_connection_manager.h"
#include "ui/split/split_tree.h"  // For DropZone enum

class PlayerCellWidget;
class QDropEvent;

/**
 * Wrapper widget for embedding a PlayerCellWidget in a split pane.
 *
 * Key differences from floating PlayerCellWidget:
 * - Top bar is hidden (SplitPaneHeader handles channel name/close)
 * - Drop zones are disabled (SplitPane handles drops)
 * - Still participates in auto-mute via StreamPlayerManager
 */
class EmbeddedPlayerWidget : public QWidget {
    Q_OBJECT

public:
    explicit EmbeddedPlayerWidget(const ConnectionKey& key,
                                   const QString& channelName,
                                   QWidget* parent = nullptr);
    ~EmbeddedPlayerWidget() override;

    ConnectionKey connectionKey() const { return m_key; }
    QString channelName() const { return m_channelName; }

    // Forward playback controls
    void play();
    void stop();
    bool isPlaying() const;
    void setMuted(bool muted);
    bool isMuted() const;
    void setVolume(float volume);
    float volume() const;

signals:
    void closeRequested();
    void playbackError(const QString& error);
    void dropReceived(QDropEvent* event, DropZone zone);

protected:
    void dragEnterEvent(QDragEnterEvent* event) override;
    void dragMoveEvent(QDragMoveEvent* event) override;
    void dragLeaveEvent(QDragLeaveEvent* event) override;
    void dropEvent(QDropEvent* event) override;
    void paintEvent(QPaintEvent* event) override;

private:
    DropZone detectDropZone(const QPoint& pos) const;
    bool isAcceptableDrag(const QMimeData* mimeData) const;
    void updateDropZoneOverlay();

    PlayerCellWidget* m_player;
    QWidget* m_dropZoneOverlay;  // Overlay widget for drop zone visualization
    ConnectionKey m_key;
    QString m_channelName;
    DropZone m_currentDropZone = DropZone::None;
};

#endif // EMBEDDED_PLAYER_WIDGET_H
