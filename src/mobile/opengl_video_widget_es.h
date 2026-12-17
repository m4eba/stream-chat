#ifndef OPENGL_VIDEO_WIDGET_ES_H
#define OPENGL_VIDEO_WIDGET_ES_H

#include <QQuickItem>
#include <QVideoSink>

/**
 * Video widget wrapper for QML on Android.
 * Uses Qt's built-in video rendering via QVideoSink.
 */
class OpenGLVideoWidgetES : public QQuickItem {
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(QVideoSink* videoSink READ videoSink CONSTANT)

public:
    explicit OpenGLVideoWidgetES(QQuickItem* parent = nullptr);
    ~OpenGLVideoWidgetES() override = default;

    QVideoSink* videoSink() { return m_videoSink; }

private:
    QVideoSink* m_videoSink = nullptr;
};

#endif // OPENGL_VIDEO_WIDGET_ES_H
