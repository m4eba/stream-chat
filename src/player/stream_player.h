#ifndef STREAM_PLAYER_H
#define STREAM_PLAYER_H

#include <QElapsedTimer>
#include <QList>
#include <QMap>
#include <QObject>
#include <QTimer>
#include <QUrl>
#include <deque>
#include <memory>
#include "hls_source.h"
#include "play_position.h"
#include "sound_decoder.h"

class MpvWidget;

/**
 * Plays a live stream or a recording. Downloads it only once, for the picture and for speech
 * recognition, so both know the same time.
 */
class StreamPlayer : public QObject {
    Q_OBJECT

public:
    enum class State { Stopped, Playing, Paused };

    // The widget must exist longer
    explicit StreamPlayer(MpvWidget* video, QObject* parent = nullptr);

    // Always continues at the newest part of the stream, also after a pause
    void play(const QUrl& playlist);
    // Recordings can be paused and continue where they were
    void playRecording(const QUrl& playlist, double seconds);
    void seek(double seconds);
    void resume();
    void setRecordingSpeed(double speed);  // Live streams always have the normal one
    bool isRecording() const { return m_isRecording; }
    double recordingPosition() const { return m_recordingPosition; }  // Seconds

    void pause();
    void stop();
    State state() const { return m_state; }

    bool isMuted() const { return m_muted; }
    void setMuted(bool muted);
    float volume() const { return m_volume; }  // 0 to 1
    void setVolume(float volume);

    // Whether to emit soundDecoded
    void setSoundWanted(bool wanted);

signals:
    void stateChanged();
    void positionChanged(const PlayPosition& position);  // Several times a second
    // 16 kHz mono 16-bit samples, some seconds before they are heard. time: when they were
    // broadcast, or about when they arrived if the stream doesn't tell
    void soundDecoded(const QByteArray& samples, const PlayPosition& position, const QDateTime& time);
    void recordingPositionChanged(double seconds);
    void recordingStarted(const QDateTime& time);
    void ended();
    void failed(const QString& error);

private:
    void setState(State state);
    void startAt(double seconds);
    void onSegment(const QByteArray& data, double duration, bool beginsPart, const QDateTime& time, double start);
    void onPosition(const PlayPosition& position);
    void onSound(const QByteArray& samples, const PlayPosition& position, const QDateTime& time);
    void releaseSound();
    double recordingTime(const PlayPosition& position) const;
    void holdDownload();
    void onSourceEnded();
    void onPartFinished(int part, const QString& error);
    void beginPart(std::optional<double> start = {});
    void decodeSound(const QByteArray& data, bool beginsPart, const QDateTime& time);
    void keepReserve(double duration);

    // At normal speed. Faster playback needs more
    static constexpr double DOWNLOADED_AHEAD = 30;
    static constexpr double SOUND_AHEAD = 8;
    static constexpr double MAX_SOUND_AHEAD = 12;  // Speech recognition skips if too much is waiting
    static constexpr int MEASURED_SEGMENTS = 4;
    static constexpr double TOLERANCE = 0.75;
    static constexpr double MAX_EXCESS = 10;

    MpvWidget* m_video;
    HlsSource m_source;
    QUrl m_playlist;
    State m_state = State::Stopped;
    bool m_muted = false;
    float m_volume = 1;

    int m_part = -1;          // Newest part that was downloaded
    int m_playingPart = -1;
    bool m_restarting = false;  // The next segment replaces what is playing
    std::shared_ptr<BytePipe> m_pipe;

    struct PartStart {
        double timestamp;
        double time;  // In the recording
    };
    struct Sound {
        QByteArray samples;
        PlayPosition position;
        QDateTime time;
    };
    bool m_isRecording = false;
    double m_recordingPosition = 0;
    double m_recordingSpeed = 1;
    double m_seekTarget = 0;
    double m_downloadedUntil = 0;
    QMap<int, PartStart> m_partStarts;  // Since the last seek
    std::deque<Sound> m_sound;          // Decoded, but still too early

    bool m_soundWanted = false;
    std::unique_ptr<SoundDecoder> m_decoder;
    std::unique_ptr<SoundDecoder> m_previousDecoder;  // May still be busy with the end of its part

    int m_reserve = 0;        // Seconds that should be left when the next segment arrives
    QList<double> m_reserves;  // How many there were
    QElapsedTimer m_sinceSegment;
    QTimer m_speedTimer;       // Runs while the speed is changed
};

#endif // STREAM_PLAYER_H
