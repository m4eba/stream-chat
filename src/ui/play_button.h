#ifndef PLAY_BUTTON_H
#define PLAY_BUTTON_H

#include <QPushButton>
#include "core/models/view_key.h"

// Play button that can also be dragged: dropping it on a chat or player puts the stream there.
// Dropping it outside all windows does the same as a click.
class PlayButton : public QPushButton {
    Q_OBJECT

public:
    explicit PlayButton(const ViewKey& video, const QString& channelName, QWidget* parent = nullptr);

    void setVideo(const ViewKey& video, const QString& channelName);

protected:
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;

private:
    ViewKey m_video;
    QString m_channelName;
    QPoint m_dragStartPos;
};

#endif // PLAY_BUTTON_H
