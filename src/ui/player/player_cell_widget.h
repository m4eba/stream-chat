#ifndef PLAYER_CELL_WIDGET_H
#define PLAYER_CELL_WIDGET_H

#include <QWidget>
#include <QPushButton>
#include <QLabel>
#include <QSlider>
#include <QTimer>
#include <QHBoxLayout>
#include <memory>
#include "core/models/platform_type.h"
#include "providers/twitch/twitch_video_api.h"
#include "providers/kick/kick_video_api.h"
#include "services/settings_manager.h"
#include "played_video.h"

class CaptionOverlay;
class MpvWidget;
class StreamPlayer;
class StreamPlayerWindow;
class VodSession;
class VodTimeline;

class PlayerCellWidget : public QWidget {
    Q_OBJECT

public:
    explicit PlayerCellWidget(const PlayedVideo& video, PlatformType platform,
                               StreamPlayerWindow* parentWindow, QWidget* parent = nullptr);
    ~PlayerCellWidget() override;

    Channel channel() const { return m_channel; }
    PlatformType platform() const { return m_platform; }

    // Audio control
    bool isMuted() const;
    void setMuted(bool muted);
    // Unmuted, and not offline or failed
    bool hasSound() const;
    float volume() const;
    void setVolume(float volume);

    // Auto-mute control
    bool isInAutoMuteGroup() const { return m_inAutoMuteGroup; }
    void setInAutoMuteGroup(bool inGroup);

    // Grid position (for floating player windows)
    int gridRow() const { return m_gridRow; }
    int gridCol() const { return m_gridCol; }
    void setGridPosition(int row, int col, int totalRows = -1, int totalCols = -1);

    // Null in split panes
    void setParentWindow(StreamPlayerWindow* window) { m_parentWindow = window; }

    // Embedded mode (for split panes - disables drop zones, hides top bar)
    void setEmbeddedMode(bool embedded);
    bool isEmbedded() const { return m_embedded; }

    void showControls();
    void hideControls();
    bool areControlsVisible() const { return m_controlsVisible; }
    bool hasControlsAt(const QPoint& globalPos) const;
    // Leaves that much free above them
    void setControlsTop(int top);

    // Playback control
    void play();
    void stop();
    bool isPlaying() const;

signals:
    void closeRequested();
    void muteAllOthersRequested();
    void draggedOut();  // Emitted when cell is dragged to a split pane
    void droppedOutside(const QPoint& globalPos);  // Outside all our windows

protected:
    void enterEvent(QEnterEvent* event) override;
    void leaveEvent(QEvent* event) override;
    void mouseDoubleClickEvent(QMouseEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void paintEvent(QPaintEvent* event) override;
    void dragEnterEvent(QDragEnterEvent* event) override;
    void dragMoveEvent(QDragMoveEvent* event) override;
    void dragLeaveEvent(QDragLeaveEvent* event) override;
    void dropEvent(QDropEvent* event) override;
    bool eventFilter(QObject* obj, QEvent* event) override;

    // Drop zone detection
    enum class DropZone { None, Replace, Right, Bottom, Left, Top };
    DropZone dropZoneAt(const QPoint& pos) const;
    void updateDropZoneOverlay(const QPoint& pos);
    void hideDropZoneOverlay();

private slots:
    void onStreamPlaylistReceived(const QString& channelName, const QList<StreamQuality>& qualities);
    void onPlaylistError(const QString& error);
    void onProgress();
    void onMuteClicked();
    void onPlayPauseClicked();
    void onVolumeMuteClicked();
    void onCloseClicked();
    void onVolumeChanged(int value);

private:
    void setupUi();
    void updateStreamInfo();
    void setupConnections();
    void fetchStream();
    void showQualities(const QList<StreamQuality>& qualities);
    void showLoading(const QString& text);
    void updateControlsVisibility();
    void showError(const QString& message);
    void stopStallTimers();
    void centerErrorLabel();
    void placeMuteIndicator();
    void updateMuteIndicatorToolTip();
    void updatePlayPauseButton();
    void fitControls();

    // player_cell_captions.cpp
    void addCaptionButton(QHBoxLayout* layout);
    void setCaptionMode(CaptionMode mode);

    // player_cell_settings.cpp
    void addSettingsButton(QHBoxLayout* layout);
    void showSettings();
    void selectQuality(const QString& name);
    void setSpeed(double speed);

    // player_cell_vod.cpp
    void setupVod();
    void addVodBar();
    void addChatButton(QHBoxLayout* layout);
    void showChat();
    void updateVodInfo();
    void updateVodTime();
    void reportVodPosition();
    void onVodPlaylistReceived(const QString& vodId, const QList<StreamQuality>& qualities);
    void startVod(bool isPaused);
    void playVod();

    StreamPlayerWindow* m_parentWindow;
    Channel m_channel;
    PlatformType m_platform;
    int m_gridRow = 0;
    int m_gridCol = 0;
    int m_gridRows = 0;
    int m_gridCols = 0;

    // Video playback
    MpvWidget* m_videoWidget;
    StreamPlayer* m_player;
    TwitchVideoApi* m_videoApi;
    KickVideoApi* m_kickVideoApi;
    QList<StreamQuality> m_qualities;
    int m_currentQualityIndex = 0;

    // Only if it is a VOD
    std::shared_ptr<VodSession> m_vod;
    VodTimeline* m_vodTimeline = nullptr;
    QLabel* m_vodTimeLabel = nullptr;
    QPushButton* m_chatButton = nullptr;

    // UI Controls overlay
    QWidget* m_controlsOverlay;
    QLabel* m_channelLabel;
    QLabel* m_viewersLabel;
    QLabel* m_streamTitleLabel;
    QPushButton* m_closeButton;
    QPushButton* m_playPauseButton;
    QPushButton* m_volumeMuteButton; // Small mute in bottom bar (individual mute only)

    // Always-visible mute indicator (shown when muted, even without hover)
    QPushButton* m_persistentMuteIndicator;
    QWidget* m_volumeBox = nullptr;
    QWidget* m_muteIndicatorSpace;  // Its place in the top bar
    QSlider* m_volumeSlider;
    QWidget* m_rightControls;
    QPushButton* m_captionButton;
    QPushButton* m_settingsButton;
    QPushButton* m_fullScreenButton;
    QLabel* m_errorLabel;
    QLabel* m_loadingLabel;
    CaptionOverlay* m_captions;

    QTimer* m_hideControlsTimer;
    QTimer* m_stallTimer;  // Runs while pictures arrive
    QTimer* m_reconnectTimer;  // Runs while they don't
    bool m_controlsVisible = false;
    bool m_isAtVolume = false;  // The mouse
    int m_controlsTop = 0;
    bool m_inAutoMuteGroup = false;
    bool m_embedded = false;
    QPoint m_dragStartPos;  // For channel label drag

    // Drop zone overlay
    QWidget* m_dropZoneOverlay = nullptr;
    QWidget* m_dropZoneRight = nullptr;
    QWidget* m_dropZoneBottom = nullptr;
    QWidget* m_dropZoneLeft = nullptr;
    QWidget* m_dropZoneTop = nullptr;
    QWidget* m_dropZoneReplace = nullptr;
    DropZone m_currentDropZone = DropZone::None;

    static const int CONTROLS_HIDE_DELAY = 2000;
    static const int TOP_BAR_HEIGHT = 48;
    static const int BOTTOM_BAR_HEIGHT = 50;
    static const int CORNER_MARGIN = 8;
    static const int MUTE_INDICATOR_SIZE = 36;
    static const int VOD_BAR_HEIGHT = 28;
    static const int DROP_ZONE_SIZE = 60;
    // Widths of the player that are needed for these controls
    static const int VOLUME_SLIDER_FITS = 400;
    static const int OPEN_SLIDER_FITS = 300;  // Next to the buttons on the right
    static const int CHAT_BUTTON_FITS = 260;
    static const int CAPTION_BUTTON_FITS = 220;
    static const int STALL_DELAY = 1500;
    static const int RECONNECT_DELAY = 20000;
};

#endif // PLAYER_CELL_WIDGET_H
