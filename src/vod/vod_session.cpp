#include "vod_session.h"
#include <QHash>
#include "vod_api.h"

std::shared_ptr<VodSession> VodSession::get(PlatformType platform, const QString& id)
{
    static QHash<QPair<int, QString>, std::weak_ptr<VodSession>> sessions;
    auto& known = sessions[{static_cast<int>(platform), id}];
    auto session = known.lock();
    if (!session) {
        // Signals of it may still be running when the last one lets go
        session.reset(new VodSession(platform, id), [](VodSession* session) { session->deleteLater(); });
        known = session;
    }
    return session;
}

VodSession::VodSession(PlatformType platform, const QString& id)
{
    m_vod.platform = platform;
    m_vod.id = id;
}

void VodSession::setVod(const Vod& vod)
{
    const QDateTime start = m_vod.start;
    m_vod = vod;
    // Lists only have it in seconds, and the player may have told a better one
    if (start.isValid() && qAbs(start.msecsTo(vod.start)) < 60000) m_vod.start = start;
    m_error.clear();
    emit vodChanged();
}

void VodSession::setStart(const QDateTime& start)
{
    if (!start.isValid() || start == m_vod.start) return;
    m_vod.start = start;
    emit vodChanged();
}

void VodSession::load()
{
    if (m_isLoading || (m_vod.start.isValid() && !m_vod.title.isNull())) return;
    m_isLoading = true;
    VodApi::find(m_vod.platform, m_vod.id, this, [this](const Vod& vod, const QString& error) {
        m_isLoading = false;
        if (vod.isValid()) setVod(vod);
        if (vod.isValid() && vod.start.isValid()) return;
        m_error = vod.isValid() ? VodApi::unreadableAnswer(vod.platform) : error;
        emit vodChanged();
    });
}

void VodSession::seek(double seconds)
{
    m_position = qMax(0.0, seconds);
    emit seeked(m_position);
}

void VodSession::attach(QObject* player)
{
    m_player = player;
}

void VodSession::detach(QObject* player)
{
    if (m_player != player) return;
    m_player.clear();
    if (m_state == State::Closed) return;
    m_state = State::Closed;
    emit stateChanged();
}

void VodSession::report(QObject* player, State state, double position)
{
    if (!m_player) m_player = player;  // The other one was closed
    if (player != m_player) return;
    m_position = position;
    if (m_state != state) {
        m_state = state;
        emit stateChanged();
    }
    emit positionChanged(position);
}
