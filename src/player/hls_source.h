#ifndef HLS_SOURCE_H
#define HLS_SOURCE_H

#include <QDateTime>
#include <QObject>
#include <QPointer>
#include <QTimer>
#include <QUrl>
#include <deque>
#include <optional>

class QNetworkReply;

/**
 * Downloads an HLS stream, segment by segment.
 */
class HlsSource : public QObject {
    Q_OBJECT

public:
    explicit HlsSource(QObject* parent = nullptr);
    ~HlsSource() override;

    // Begins so far behind the newest segment that about this many seconds stay in reserve
    void start(const QUrl& playlist, double reserve);
    // A recording, from the segment with this time on
    void startAt(const QUrl& playlist, double seconds);
    void stop();
    // Pauses the download after the current segment
    void setHeld(bool held);

    // What a reader needs before the next segment, if it didn't read the earlier ones
    QByteArray header() const { return m_header; }

signals:
    // beginsPart: it doesn't continue the previous one. It includes the header then.
    // time: when it was broadcast, invalid if the stream doesn't tell. start: its time in the playlist
    void segmentArrived(const QByteArray& data, double duration, bool beginsPart, const QDateTime& time, double start);
    void ended();
    // Only for recordings
    void recordingStarted(const QDateTime& time);  // If the playlist tells it
    void failed(const QString& error);

private:
    struct Segment {
        qint64 sequence = 0;
        QUrl url;
        QUrl header;
        double start = 0;
        double duration = 0;
        QDateTime time;
        bool beginsPart = false;
    };
    struct Playlist {
        QList<Segment> segments;
        QUrl variant;  // Set if it only lists other playlists
        QDateTime startTime;
        bool ended = false;
    };

    static Playlist parse(const QString& text, const QUrl& url);
    // QTimer::start(time) would also change the time of every later start()
    void pollLater() { m_pollTimer.start(m_startAt ? RECORDING_POLL_INTERVAL : POLL_INTERVAL); }
    void loadPlaylist();
    void onPlaylist(const Playlist& playlist);
    void downloadNext();
    bool isNext(const Segment& segment) const;
    void onDownloaded(const Segment& segment, bool isHeader, const QByteArray& data);
    void onDownloadFailed(const Segment& segment, bool isMissing);

    static constexpr int POLL_INTERVAL = 700;
    static constexpr int RECORDING_POLL_INTERVAL = 10000;
    static constexpr int FEW_WAITING = 5;
    static constexpr int MAX_MISSING = 5;
    static constexpr int TIMEOUT = 8000;
    static constexpr int ATTEMPTS = 3;
    static constexpr int RETRY_DELAY = 500;

    QUrl m_playlist;
    double m_reserve = 0;
    std::optional<double> m_startAt;  // Set for recordings
    QList<Segment> m_recording;
    bool m_held = false;
    QTimer m_pollTimer;
    QPointer<QNetworkReply> m_playlistReply;
    QPointer<QNetworkReply> m_segmentReply;
    std::deque<Segment> m_waiting;
    qint64 m_last = -1;  // Sequence number of the last segment that was queued
    int m_failures = 0;
    int m_missing = 0;  // Segments in a row
    bool m_beginsPart = true;
    bool m_complete = false;  // The playlist won't grow any more
    QUrl m_headerUrl;
    QByteArray m_header;
};

#endif // HLS_SOURCE_H
