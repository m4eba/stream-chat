#ifndef VOD_SESSION_H
#define VOD_SESSION_H

#include <QObject>
#include <QPointer>
#include <memory>
#include "core/models/vod.h"

/**
 * A VOD that is being watched. Connects its player with the chat replays, and
 * remembers the position while the player moves to another window.
 */
class VodSession : public QObject {
    Q_OBJECT

public:
    enum class State { Closed, Paused, Playing };

    // The same one for everybody who holds it
    static std::shared_ptr<VodSession> get(PlatformType platform, const QString& id);

    const Vod& vod() const { return m_vod; }
    void setVod(const Vod& vod);
    void setStart(const QDateTime& start);  // The exact one, which only the player learns
    void load();  // Gets the details unless they are known
    QString error() const { return m_error; }

    State state() const { return m_state; }
    double position() const { return m_position; }  // Seconds

    // Continues there, also before there is a player
    void seek(double seconds);

    // Stays when the player moves or starts again
    double speed() const { return m_speed; }
    void setSpeed(double speed) { m_speed = speed; }

    // The player that was attached last is the one that counts
    QObject* player() const { return m_player; }
    void attach(QObject* player);
    void detach(QObject* player);
    void report(QObject* player, State state, double position);

signals:
    void vodChanged();
    void stateChanged();
    void positionChanged(double seconds);
    void seeked(double seconds);

private:
    VodSession(PlatformType platform, const QString& id);

    Vod m_vod;
    QString m_error;
    bool m_isLoading = false;
    State m_state = State::Closed;
    double m_position = 0;
    double m_speed = 1;
    QPointer<QObject> m_player;
};

#endif // VOD_SESSION_H
