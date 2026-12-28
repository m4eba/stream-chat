#ifndef STREAM_PLAYER_WINDOW_H
#define STREAM_PLAYER_WINDOW_H

#include <QWidget>
#include <QGridLayout>
#include <QPoint>
#include <QList>
#include <QMenu>
#include <QPushButton>
#include <QSet>
#include "core/models/channel_key.h"
#include "core/models/platform_type.h"
#include "core/models/view_key.h"
#include "core/models/vod.h"
#include "played_video.h"
#include "ui/full_screen.h"

class PlayerCellWidget;
class EmptyCellWidget;
class QResizeEvent;
class QMouseEvent;

// Manager for all open player windows
class StreamPlayerManager : public QObject {
    Q_OBJECT

public:
    static StreamPlayerManager* instance();

    // Open a new player window with the given stream
    void openPlayer(const PlayedVideo& video, PlatformType platform);

    // Move a running player to a new window, by default in the center of the screen
    void popOut(PlayerCellWidget* cell, const QPoint& globalPos = {});

    // Play a VOD from this time, in its player if there is one already
    void openVod(const Vod& vod, double seconds);

    // Get all open player windows
    QList<class StreamPlayerWindow*> windows() const { return m_windows; }

    // Close all open player windows
    void closeAllWindows();

    // Mute all linked streams except the given cell
    void muteAllExcept(PlayerCellWidget* cell);

    // Whether a linked stream other than the given cell has sound
    bool hasOtherUnmutedCell(PlayerCellWidget* cell) const;

    // Remembers linked channels, so that their new players are linked too
    bool isLinked(const Channel& channel) const;
    void setLinked(const Channel& channel, bool linked);

    // Register/unregister cells for auto-mute
    void registerAutoMuteCell(PlayerCellWidget* cell);
    void unregisterAutoMuteCell(PlayerCellWidget* cell);

signals:
    void vodOpened(const Vod& vod);
    void vodChatRequested(PlayerCellWidget* player, const ViewKey& chat);
    void windowOpened(StreamPlayerWindow* window);
    void windowClosed(StreamPlayerWindow* window);

private:
    explicit StreamPlayerManager(QObject* parent = nullptr);
    void showWindow(StreamPlayerWindow* window);
    void removeWindow(StreamPlayerWindow* window);

    static StreamPlayerManager* s_instance;
    QList<StreamPlayerWindow*> m_windows;
    QList<PlayerCellWidget*> m_autoMuteCells;
    QSet<ChannelKey> m_linkedChannels;

    friend class StreamPlayerWindow;
};

// Borderless, movable picture-in-picture style window
class StreamPlayerWindow : public QWidget, public FullScreenContent {
    Q_OBJECT

public:
    explicit StreamPlayerWindow(QWidget* parent = nullptr);
    ~StreamPlayerWindow() override;

    // Add a stream to the grid
    void addStream(const PlayedVideo& video, PlatformType platform, int row = -1, int col = -1);

    // Take over a running player, as the first one of this window
    void addPlayer(PlayerCellWidget* cell);

    // Move to this point, but stay on its screen
    void moveOnScreen(const QPoint& globalPos);

    // Replace stream at position
    void replaceStream(int row, int col, const PlayedVideo& video, PlatformType platform);

    // Expand grid to the right
    void expandRight(const PlayedVideo& video, PlatformType platform);

    // Expand grid to the bottom
    void expandBottom(const PlayedVideo& video, PlatformType platform);

    // Expand grid to the left (inserts column at 0)
    void expandLeft(const PlayedVideo& video, PlatformType platform);

    // Expand grid to the top (inserts row at 0)
    void expandTop(const PlayedVideo& video, PlatformType platform);

    // Insert at specific position, shifting existing cells
    void insertStreamAt(int row, int col, const PlayedVideo& video, PlatformType platform);

    // Fill an empty cell with a stream
    void fillEmptyCell(int row, int col, const PlayedVideo& video, PlatformType platform);

    // Remove a cell
    void removeCell(int row, int col);

    // Check if a row/column is empty
    bool isRowEmpty(int row) const;
    bool isColumnEmpty(int col) const;

    // Remove empty row/column
    void removeRow(int row);
    void removeColumn(int col);

    // Grid dimensions
    int rows() const { return m_rows; }
    int columns() const { return m_cols; }

    // Get cell at position
    PlayerCellWidget* cellAt(int row, int col) const;

    void setFullScreen(bool isFullScreen) override;
    void showControlsAt(const QPoint& globalPos) override;
    void hideControls() override;
    bool keepsControlsAt(const QPoint& globalPos) const override;

protected:
    bool event(QEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void closeEvent(QCloseEvent* event) override;
    void paintEvent(QPaintEvent* event) override;
    void dragEnterEvent(QDragEnterEvent* event) override;
    void dragMoveEvent(QDragMoveEvent* event) override;
    void dragLeaveEvent(QDragLeaveEvent* event) override;
    void dropEvent(QDropEvent* event) override;

private:
    void setupUi();
    void tearOff(PlayerCellWidget* cell, const QPoint& globalPos);
    void startGrid();
    void placeCell(PlayerCellWidget* cell, int row, int col);
    void updateLayout();
    bool showDropMenu(const QPoint& pos, const PlayedVideo& video, PlatformType platform, QWidget* source);
    QPair<int, int> findDropPosition(const QPoint& pos) const;
    void updateRemoveRowColumnButtons();

    QGridLayout* m_gridLayout;
    QWidget* m_gridWidget;
    QList<QList<PlayerCellWidget*>> m_cells; // row x col
    QList<QList<EmptyCellWidget*>> m_emptyCells; // row x col for empty placeholders
    QList<QPushButton*> m_removeRowButtons;
    QList<QPushButton*> m_removeColButtons;

    int m_rows = 0;
    int m_cols = 0;

    // Drag tracking
    QPoint m_dragStartPos;
    bool m_isDragging = false;
    bool m_isResizing = false;
    QPoint m_resizeStartPos;
    QPoint m_resizeStartWindowPos;
    QSize m_resizeStartSize;
    int m_resizeEdge = 0; // Bitfield: 1=left, 2=right, 4=top, 8=bottom

    // Drop overlay
    bool m_showDropOverlay = false;
    QRect m_dropTargetRect;
    int m_dropRow = -1;
    int m_dropCol = -1;

    static const int WINDOW_MARGIN = 4;
    static const int GRID_MARGIN = 2;
    static const int RESIZE_MARGIN = 8;
    static const int MIN_CELL_SIZE = 160;
};

#endif // STREAM_PLAYER_WINDOW_H
