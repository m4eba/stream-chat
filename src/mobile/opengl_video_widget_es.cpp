#include "opengl_video_widget_es.h"

OpenGLVideoWidgetES::OpenGLVideoWidgetES(QQuickItem* parent)
    : QQuickItem(parent)
    , m_videoSink(new QVideoSink(this))
{
    setFlag(ItemHasContents, false);
}
