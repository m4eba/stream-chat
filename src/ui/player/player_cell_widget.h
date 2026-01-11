#ifndef PLAYER_CELL_WIDGET_H
#define PLAYER_CELL_WIDGET_H

#include <QWidget>
#include <QMediaPlayer>
#include <QVideoWidget>
#include <QAudioOutput>
#include <QPushButton>
#include <QLabel>
#include <QSlider>
#include <QTimer>
#include <QComboBox>
#include "core/models/channel.h"
#include "core/models/platform_type.h"
#include "providers/twitch/twitch_video_api.h"

class StreamPlayerWindow;

class PlayerCellWidget : public QWidget {
    Q_OBJECT

public:
    explicit PlayerCellWidget(const Channel& channel, PlatformType platform,
                               StreamPlayerWindow* parentWindow, QWidget* parent = nullptr);
    ~PlayerCellWidget() override;

    Channel channel() const { return m_channel; }
    PlatformType platform() const { return m_platform; }

    // Audio control
    bool isMuted() const;
    void setMuted(bool muted);
    float volume() const;
    void setVolume(float volume);

    // Auto-mute control
    bool isInAutoMuteGroup() const { return m_inAutoMuteGroup; }
    void setInAutoMuteGroup(bool inGroup);

    // Grid position
    int gridRow() const { return m_gridRow; }
    int gridCol() const { return m_gridCol; }
    void setGridPosition(int row, int col);

    // Playback control
    void play();
    void stop();
    bool isPlaying() const;

signals:
    void closeRequested();
    void muteAllOthersRequested();

protected:
    void enterEvent(QEnterEvent* event) override;
    void leaveEvent(QEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void paintEvent(QPaintEvent* event) override;
    void dragEnterEvent(QDragEnterEvent* event) override;
    void dragMoveEvent(QDragMoveEvent* event) override;
    void dragLeaveEvent(QDragLeaveEvent* event) override;
    void dropEvent(QDropEvent* event) override;

private slots:
    void onStreamPlaylistReceived(const QString& channelName, const QList<StreamQuality>& qualities);
    void onPlaylistError(const QString& error);
    void onMediaStatusChanged(QMediaPlayer::MediaStatus status);
    void onMediaErrorOccurred(QMediaPlayer::Error error, const QString& message);
    void onMuteClicked();
    void onVolumeMuteClicked();
    void onAutoMuteClicked();
    void onCloseClicked();
    void onVolumeChanged(int value);
    void onQualityChanged(int index);
    void hideControls();

private:
    void setupUi();
    void setupConnections();
    void fetchStream();
    void updateControlsVisibility();
    void showError(const QString& message);

    StreamPlayerWindow* m_parentWindow;
    Channel m_channel;
    PlatformType m_platform;
    int m_gridRow = 0;
    int m_gridCol = 0;

    // Video playback
    QMediaPlayer* m_mediaPlayer;
    QAudioOutput* m_audioOutput;
    QVideoWidget* m_videoWidget;
    TwitchVideoApi* m_videoApi;
    QList<StreamQuality> m_qualities;
    int m_currentQualityIndex = 0;

    // UI Controls overlay
    QWidget* m_controlsOverlay;
    QWidget* m_topBar;
    QLabel* m_channelLabel;
    QPushButton* m_closeButton;
    QPushButton* m_muteButton;       // Main mute in top-right (triggers auto-mute for others)
    QPushButton* m_volumeMuteButton; // Small mute in bottom bar (individual mute only)
    QPushButton* m_autoMuteButton;   // Toggle auto-mute participation

    // Always-visible mute indicator (shown when muted, even without hover)
    QPushButton* m_persistentMuteIndicator;
    QSlider* m_volumeSlider;
    QComboBox* m_qualityCombo;
    QLabel* m_errorLabel;
    QLabel* m_loadingLabel;

    QTimer* m_hideControlsTimer;
    bool m_controlsVisible = false;
    bool m_inAutoMuteGroup = true;

    static const int CONTROLS_HIDE_DELAY = 2000;
};

#endif // PLAYER_CELL_WIDGET_H
