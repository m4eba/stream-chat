#include "hls_source.h"
#include <QNetworkReply>
#include <QRegularExpression>
#include <algorithm>
#include "core/logging.h"
#include "core/shared_network.h"

namespace {

bool isMissing(const QNetworkReply& reply)
{
    const int status = reply.attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    return status >= 400 && status < 500;
}

}  // namespace

HlsSource::HlsSource(QObject* parent)
    : QObject(parent)
{
    m_pollTimer.setSingleShot(true);
    m_pollTimer.setInterval(POLL_INTERVAL);
    connect(&m_pollTimer, &QTimer::timeout, this, [this] {
        if (m_startAt && m_waiting.size() > FEW_WAITING) m_pollTimer.start();
        else loadPlaylist();
    });
}

HlsSource::~HlsSource()
{
    stop();
}

void HlsSource::start(const QUrl& playlist, double reserve)
{
    stop();
    m_playlist = playlist;
    m_reserve = reserve;
    m_pollTimer.setInterval(POLL_INTERVAL);
    loadPlaylist();
}

void HlsSource::startAt(const QUrl& playlist, double seconds)
{
    Playlist known;
    if (playlist == m_playlist) {
        known.segments = m_recording;
        known.ended = m_complete;
    }
    stop();
    m_playlist = playlist;
    m_startAt = seconds;
    m_pollTimer.setInterval(RECORDING_POLL_INTERVAL);
    if (known.segments.isEmpty()) return loadPlaylist();
    m_pollTimer.start();
    onPlaylist(known);
}

void HlsSource::stop()
{
    m_pollTimer.stop();
    for (const auto& reply : {m_playlistReply, m_segmentReply}) {
        if (!reply) continue;
        reply->disconnect(this);
        reply->abort();
    }
    m_playlistReply.clear();
    m_segmentReply.clear();
    m_waiting.clear();
    m_last = -1;
    m_startAt.reset();
    m_recording.clear();
    m_held = false;
    m_failures = 0;
    m_missing = 0;
    m_beginsPart = true;
    m_complete = false;
    m_headerUrl.clear();
    m_header.clear();
}

void HlsSource::setHeld(bool held)
{
    if (std::exchange(m_held, held) && !held) downloadNext();
}

void HlsSource::loadPlaylist()
{
    QNetworkRequest request(m_playlist);
    request.setTransferTimeout(TIMEOUT);
    auto* reply = sharedNetworkManager()->get(request);
    m_playlistReply = reply;
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        m_playlistReply.clear();
        m_pollTimer.start();
        if (reply->error() == QNetworkReply::NoError)
            return onPlaylist(parse(QString::fromUtf8(reply->readAll()), reply->url()));
        qCDebug(lcPlayer) << "[HlsSource] Playlist:" << reply->errorString();
        if (!m_startAt || !m_recording.isEmpty()) return;
        // It won't appear later. Maybe only the connection is down, though
        if (isMissing(*reply)) emit failed(reply->errorString());
        else m_pollTimer.start(RETRY_DELAY);
    });
}

HlsSource::Playlist HlsSource::parse(const QString& text, const QUrl& url)
{
    static const QRegularExpression uri("URI=\"([^\"]+)\"");
    Playlist playlist;
    Segment next;
    bool isVariant = false;
    const QStringList lines = text.split('\n');
    for (const QString& untrimmed : lines) {
        const QString line = untrimmed.trimmed();
        const QString value = line.section(':', 1);
        if (line.isEmpty()) continue;
        if (line.startsWith("#EXT-X-MEDIA-SEQUENCE:")) {
            next.sequence = value.toLongLong();
        } else if (line == "#EXT-X-DISCONTINUITY") {
            next.beginsPart = true;
        } else if (line.startsWith("#EXT-X-PROGRAM-DATE-TIME:")) {
            if (!playlist.startTime.isValid())
                playlist.startTime = QDateTime::fromString(value, Qt::ISODateWithMs).addMSecs(-qRound64(1000 * next.start));
        } else if (line.startsWith("#EXTINF:")) {
            next.duration = value.section(',', 0, 0).toDouble();
        } else if (line.startsWith("#EXT-X-MAP:")) {
            next.header = url.resolved(QUrl(uri.match(line).captured(1)));
        } else if (line.startsWith("#EXT-X-STREAM-INF")) {
            isVariant = true;
        } else if (line == "#EXT-X-ENDLIST") {
            playlist.ended = true;
        } else if (!line.startsWith('#')) {
            if (isVariant) {
                playlist.variant = url.resolved(QUrl(line));
                break;
            }
            // Recordings on Twitch list these, but only the muted ones can be downloaded
            next.url = url.resolved(QUrl(QString(line).replace("-unmuted", "-muted")));
            playlist.segments.append(next);
            ++next.sequence;
            next.start += next.duration;
            next.beginsPart = false;
        }
    }
    return playlist;
}

void HlsSource::onPlaylist(const Playlist& playlist)
{
    if (playlist.variant.isValid()) {
        m_playlist = playlist.variant;
        m_pollTimer.start(0);
        return;
    }
    const QList<Segment>& segments = playlist.segments;
    if (segments.isEmpty()) {
        if (m_startAt) emit failed("The recording is empty");
        return;
    }
    if (m_startAt) {
        if (playlist.startTime.isValid()) emit recordingStarted(playlist.startTime);
        m_recording = segments;
        if (m_last < 0) {
            const auto after = std::find_if(segments.cbegin(), segments.cend(),
                                            [this](const Segment& segment) { return segment.start > *m_startAt; });
            m_last = segments[qMax<qsizetype>(0, after - segments.cbegin() - 1)].sequence - 1;
        }
    }

    // At first, after a long interruption, and when the numbers start anew
    if (!m_startAt && (m_last < 0 || segments.first().sequence > m_last + 1 || segments.last().sequence < m_last)) {
        // The newest segment is already some time old, on average half of its duration
        double missing = m_reserve + segments.last().duration / 2;
        int first = segments.size() - 1;
        while (first > 0 && (missing -= segments[first].duration) > 0) --first;
        m_last = segments[first].sequence - 1;
        m_waiting.clear();
        m_beginsPart = true;
    }
    for (const Segment& segment : segments) {
        if (segment.sequence <= m_last) continue;
        m_last = segment.sequence;
        m_waiting.push_back(segment);
    }
    m_complete = playlist.ended;
    if (m_complete) m_pollTimer.stop();
    downloadNext();
}

void HlsSource::downloadNext()
{
    if (m_segmentReply) return;
    if (m_waiting.empty()) {
        if (m_complete) emit ended();
        return;
    }
    if (m_held) return;
    const Segment segment = m_waiting.front();
    const bool isHeader = segment.header != m_headerUrl;
    if (isHeader && segment.header.isEmpty()) {
        m_headerUrl.clear();
        m_header.clear();
        m_beginsPart = true;
        return downloadNext();
    }

    QNetworkRequest request(isHeader ? segment.header : segment.url);
    request.setTransferTimeout(TIMEOUT);
    auto* reply = sharedNetworkManager()->get(request);
    m_segmentReply = reply;
    connect(reply, &QNetworkReply::finished, this, [this, reply, segment, isHeader] {
        m_segmentReply.clear();
        if (reply->error() == QNetworkReply::NoError) {
            onDownloaded(segment, isHeader, reply->readAll());
            return downloadNext();
        }
        qCDebug(lcPlayer) << "[HlsSource] Segment:" << reply->errorString();
        onDownloadFailed(segment, isMissing(*reply));
        QTimer::singleShot(RETRY_DELAY, this, &HlsSource::downloadNext);
    });
}

// A new playlist can have replaced the queue meanwhile
bool HlsSource::isNext(const Segment& segment) const
{
    return !m_waiting.empty() && m_waiting.front().sequence == segment.sequence;
}

void HlsSource::onDownloadFailed(const Segment& segment, bool isMissing)
{
    // A live stream continues without it, but there is no hurry with a recording
    if (m_startAt && !isMissing) return;
    if (++m_failures < ATTEMPTS) return;
    m_failures = 0;
    if (isNext(segment)) m_waiting.pop_front();
    m_beginsPart = true;
    if (!m_startAt || ++m_missing < MAX_MISSING) return;
    m_waiting.clear();
    m_complete = false;
    m_pollTimer.stop();
    emit failed("The recording can't be downloaded");
}

void HlsSource::onDownloaded(const Segment& segment, bool isHeader, const QByteArray& data)
{
    m_failures = 0;
    if (isHeader) {
        m_headerUrl = segment.header;
        m_header = data;
        m_beginsPart = true;
        return;
    }
    if (!isNext(segment)) return;
    m_missing = 0;
    m_waiting.pop_front();
    const bool beginsPart = std::exchange(m_beginsPart, false) || segment.beginsPart;
    emit segmentArrived(beginsPart ? m_header + data : data, segment.duration, beginsPart, segment.start);
}
