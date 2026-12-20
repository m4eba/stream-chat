#ifndef MPV_WIDGET_H
#define MPV_WIDGET_H

#include <QHash>
#include <QOpenGLWidget>
#include <memory>
#include <mutex>
#include <optional>
#include "byte_pipe.h"
#include "play_position.h"

struct mpv_handle;
struct mpv_event;
struct mpv_render_context;

/**
 * Plays the parts of a stream with libmpv, and shows the picture. With
 * Qt::AA_ShareOpenGLContexts it keeps the picture when it moves to another window.
 */
class MpvWidget : public QOpenGLWidget {
    Q_OBJECT

public:
    explicit MpvWidget(QWidget* parent = nullptr);
    ~MpvWidget() override;

    // After the current part, or instead of it. start: skips what has earlier timestamps
    void play(int part, std::shared_ptr<BytePipe> data, bool instead, std::optional<double> start = {});
    void stop();
    void setPaused(bool paused);
    void setMuted(bool muted);
    void setVolume(float volume);  // 0 to 1
    void setSpeed(double speed);

    double bufferedSeconds() const { return m_buffered; }

signals:
    void positionChanged(const PlayPosition& position);
    void partFinished(int part, const QString& error);

protected:
    void initializeGL() override;
    void paintGL() override;

private:
    void freeRenderer();
    void onEvents();
    void onEvent(const mpv_event& event);
    void setFlag(const char* property, bool value);
    void setNumber(const char* property, double value);

    mpv_handle* m_mpv;
    mpv_render_context* m_renderer = nullptr;
    std::mutex m_pipesMutex;
    QHash<int, std::shared_ptr<BytePipe>> m_pipes;  // By part. mpv uses them until it is destroyed
    int m_part = -1;
    bool m_started = false;
    double m_buffered = 0;
};

#endif // MPV_WIDGET_H
