#ifndef STREAM_PLAYER_H
#define STREAM_PLAYER_H

#include <QElapsedTimer>
#include <QList>
#include <QObject>
#include <QTimer>
#include <QUrl>
#include <memory>
#include "hls_source.h"
#include "play_position.h"
#include "sound_decoder.h"

class MpvWidget;

/**
 * Plays a live stream. Downloads it only once, for the picture and for speech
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
    void ended();
    void failed(const QString& error);

private:
    void setState(State state);
    void onSegment(const QByteArray& data, double duration, bool beginsPart, const QDateTime& time);
    void onSourceEnded();
    void onPartFinished(int part, const QString& error);
    void beginPart();
    void decodeSound(const QByteArray& data, bool beginsPart, const QDateTime& time);
    void keepReserve(double duration);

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

    bool m_soundWanted = false;
    std::unique_ptr<SoundDecoder> m_decoder;
    std::unique_ptr<SoundDecoder> m_previousDecoder;  // May still be busy with the end of its part

    int m_reserve = 0;        // Seconds that should be left when the next segment arrives
    QList<double> m_reserves;  // How many there were
    QElapsedTimer m_sinceSegment;
    QTimer m_speedTimer;       // Runs while the speed is changed
};

#endif // STREAM_PLAYER_H
