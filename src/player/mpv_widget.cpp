#include "mpv_widget.h"
#include <QGuiApplication>
#include <QOpenGLContext>
#include <clocale>
#include <cmath>
#include <mpv/client.h>
#include <mpv/render_gl.h>
#include <mpv/stream_cb.h>
#include "core/logging.h"

namespace {

const QByteArray PROTOCOL = "streamchat";

// Values of reply_userdata for the observed properties
enum Observed : uint64_t { Position = 1, Buffered };

const std::pair<const char*, const char*> OPTIONS[] = {
    {"profile", "fast"},
    {"vo", "libmpv"},
    {"vid", "no"},  // Until initializeGL(), playing would fail
    {"hwdec", "auto-safe"},
    {"rebase-start-time", "no"},  // Captions need the stream's own timestamps
    {"sid", "no"},
    {"cache", "yes"},
    {"demuxer-readahead-secs", "60"},
    {"demuxer-lavf-analyzeduration", "0.5"},  // Starts sooner
    {"demuxer-max-back-bytes", "0"},
    {"audio-client-name", "StreamChat"},
    {"audio-fallback-to-null", "yes"},  // Without a sound device the end is never reported otherwise
    {"osc", "no"},
    {"load-scripts", "no"},
    {"ytdl", "no"},
    {"config", "no"},
    {"terminal", "no"},
};

}  // namespace

MpvWidget::MpvWidget(QWidget* parent)
    : QOpenGLWidget(parent)
{
    std::setlocale(LC_NUMERIC, "C");  // mpv refuses to start without it
    m_mpv = mpv_create();
    if (!m_mpv) qFatal("Can't create the video player");
    for (const auto& [name, value] : OPTIONS)
        if (mpv_set_option_string(m_mpv, name, value) < 0) qCWarning(lcPlayer) << "[Mpv] Unknown option" << name;
    mpv_request_log_messages(m_mpv, "warn");
    if (mpv_initialize(m_mpv) < 0) qFatal("Can't initialize the video player");

    mpv_set_wakeup_callback(m_mpv, [](void* self) {
        QMetaObject::invokeMethod(static_cast<MpvWidget*>(self), &MpvWidget::onEvents, Qt::QueuedConnection);
    }, this);
    mpv_observe_property(m_mpv, Position, "time-pos", MPV_FORMAT_DOUBLE);
    mpv_observe_property(m_mpv, Buffered, "demuxer-cache-duration", MPV_FORMAT_DOUBLE);

    // Called in a thread of mpv
    mpv_stream_cb_add_ro(m_mpv, PROTOCOL, this, [](void* self, char* uri, mpv_stream_cb_info* info) -> int {
        auto* widget = static_cast<MpvWidget*>(self);
        std::lock_guard lock(widget->m_pipesMutex);
        const auto pipe = widget->m_pipes.value(QByteArray(uri).mid(PROTOCOL.size() + 3).toInt());
        if (!pipe) return MPV_ERROR_LOADING_FAILED;
        info->cookie = pipe.get();
        info->read_fn = [](void* pipe, char* target, uint64_t size) -> int64_t {
            return static_cast<BytePipe*>(pipe)->read(target, int(std::min<uint64_t>(size, 1 << 20)));
        };
        // mpv may cancel during and after closing, so closing doesn't delete the pipe
        info->cancel_fn = info->close_fn = [](void* pipe) { static_cast<BytePipe*>(pipe)->close(); };
        return 0;
    });
}

MpvWidget::~MpvWidget()
{
    freeRenderer();
    mpv_set_wakeup_callback(m_mpv, nullptr, nullptr);
    mpv_terminate_destroy(m_mpv);
}

void MpvWidget::play(int part, std::shared_ptr<BytePipe> data, bool instead, std::optional<double> start)
{
    if (!m_renderer) grabFramebuffer();  // Calls initializeGL(), also while the widget is hidden
    {
        std::lock_guard lock(m_pipesMutex);
        if (instead)
            for (const auto& pipe : std::as_const(m_pipes)) pipe->close();
        m_pipes.insert(part, std::move(data));
    }
    const QByteArray uri = PROTOCOL + "://" + QByteArray::number(part);
    // It can skip forwards in what is already downloaded, although the pipe isn't seekable
    const QByteArray options = start ? "force-seekable=yes,start=" + QByteArray::number(*start, 'f', 3) : QByteArray();

    // By name, as the order of the arguments depends on mpv's version
    const std::pair<const char*, const char*> arguments[] = {{"name", "loadfile"},
                                                             {"url", uri.constData()},
                                                             {"flags", instead ? "replace" : "append-play"},
                                                             {"options", options.constData()}};
    char* names[std::size(arguments)];
    mpv_node values[std::size(arguments)];
    for (size_t i = 0; i < std::size(arguments); ++i) {
        names[i] = const_cast<char*>(arguments[i].first);
        values[i].format = MPV_FORMAT_STRING;
        values[i].u.string = const_cast<char*>(arguments[i].second);
    }
    mpv_node_list list{int(std::size(arguments)), values, names};
    mpv_node command;
    command.format = MPV_FORMAT_NODE_MAP;
    command.u.list = &list;
    mpv_command_node_async(m_mpv, 0, &command);
}

void MpvWidget::stop()
{
    const char* command[] = {"stop", nullptr};
    mpv_command_async(m_mpv, 0, command);
}

void MpvWidget::setPaused(bool paused) { setFlag("pause", paused); }

void MpvWidget::setMuted(bool muted) { setFlag("mute", muted); }

void MpvWidget::setVolume(float volume)
{
    setNumber("volume", 100 * std::cbrt(volume));  // mpv applies the third power
}

void MpvWidget::setSpeed(double speed) { setNumber("speed", speed); }

void MpvWidget::setFlag(const char* property, bool value)
{
    int flag = value;
    mpv_set_property_async(m_mpv, 0, property, MPV_FORMAT_FLAG, &flag);
}

void MpvWidget::setNumber(const char* property, double value)
{
    mpv_set_property_async(m_mpv, 0, property, MPV_FORMAT_DOUBLE, &value);
}

void MpvWidget::initializeGL()
{
    mpv_opengl_init_params gl{[](void*, const char* name) {
        return reinterpret_cast<void*>(QOpenGLContext::currentContext()->getProcAddress(name));
    }, nullptr};
    mpv_render_param params[] = {{MPV_RENDER_PARAM_API_TYPE, const_cast<char*>(MPV_RENDER_API_TYPE_OPENGL)},
                                 {MPV_RENDER_PARAM_OPENGL_INIT_PARAMS, &gl},
                                 {MPV_RENDER_PARAM_INVALID, nullptr},
                                 {MPV_RENDER_PARAM_INVALID, nullptr}};
#if QT_CONFIG(xcb)
    // Lets the GPU's decoder share its pictures
    if (auto* x11 = qGuiApp->nativeInterface<QNativeInterface::QX11Application>())
        params[2] = {MPV_RENDER_PARAM_X11_DISPLAY, x11->display()};
#endif
    if (const int error = mpv_render_context_create(&m_renderer, m_mpv, params); error < 0) {
        qCWarning(lcPlayer) << "[Mpv] Can't show video:" << mpv_error_string(error);
        m_renderer = nullptr;
        return;
    }
    connect(context(), &QOpenGLContext::aboutToBeDestroyed, this, &MpvWidget::freeRenderer, Qt::DirectConnection);
    mpv_render_context_set_update_callback(m_renderer, [](void* self) {
        auto* widget = static_cast<MpvWidget*>(self);
        QMetaObject::invokeMethod(widget, [widget] { widget->update(); }, Qt::QueuedConnection);
    }, this);
    const char* command[] = {"set", "vid", "1", nullptr};
    mpv_command_async(m_mpv, 0, command);
}

void MpvWidget::freeRenderer()
{
    if (!m_renderer) return;
    disconnect(context(), &QOpenGLContext::aboutToBeDestroyed, this, nullptr);
    makeCurrent();
    mpv_render_context_free(m_renderer);
    m_renderer = nullptr;
    doneCurrent();
}

void MpvWidget::paintGL()
{
    if (!m_renderer) return;
    mpv_opengl_fbo target{int(defaultFramebufferObject()), int(width() * devicePixelRatioF()),
                          int(height() * devicePixelRatioF()), 0};
    int flip = 1;
    int wait = 0;  // For the frame's time. It would block the whole app
    mpv_render_param params[] = {{MPV_RENDER_PARAM_OPENGL_FBO, &target},
                                 {MPV_RENDER_PARAM_FLIP_Y, &flip},
                                 {MPV_RENDER_PARAM_BLOCK_FOR_TARGET_TIME, &wait},
                                 {MPV_RENDER_PARAM_INVALID, nullptr}};
    mpv_render_context_render(m_renderer, params);
}

void MpvWidget::onEvents()
{
    for (const mpv_event* event = mpv_wait_event(m_mpv, 0); event->event_id != MPV_EVENT_NONE;
         event = mpv_wait_event(m_mpv, 0))
        onEvent(*event);
}

void MpvWidget::onEvent(const mpv_event& event)
{
    switch (event.event_id) {
        case MPV_EVENT_LOG_MESSAGE: {
            const auto* message = static_cast<const mpv_event_log_message*>(event.data);
            qCWarning(lcPlayer).noquote() << "[Mpv]" << message->prefix << QString::fromUtf8(message->text).trimmed();
            break;
        }
        case MPV_EVENT_START_FILE: {
            char* uri = mpv_get_property_string(m_mpv, "path");
            m_part = uri ? QByteArray(uri).mid(PROTOCOL.size() + 3).toInt() : -1;
            m_buffered = 0;
            m_started = false;
            mpv_free(uri);
            break;
        }
        case MPV_EVENT_PLAYBACK_RESTART:
            m_started = true;  // The position is 0 until then
            break;
        case MPV_EVENT_END_FILE: {
            const auto* end = static_cast<const mpv_event_end_file*>(event.data);
            const int part = std::exchange(m_part, -1);
            if (end->reason == MPV_END_FILE_REASON_EOF) emit partFinished(part, {});
            if (end->reason == MPV_END_FILE_REASON_ERROR) emit partFinished(part, mpv_error_string(end->error));
            break;
        }
        case MPV_EVENT_PROPERTY_CHANGE: {
            const auto* property = static_cast<const mpv_event_property*>(event.data);
            if (property->format != MPV_FORMAT_DOUBLE || m_part < 0) break;
            const double value = *static_cast<const double*>(property->data);
            if (event.reply_userdata == Buffered) m_buffered = value;
            else if (m_started) emit positionChanged({m_part, value});
            break;
        }
        default:
            break;
    }
}
