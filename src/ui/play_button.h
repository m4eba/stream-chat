#ifndef PLAY_BUTTON_H
#define PLAY_BUTTON_H

#include <QPushButton>
#include "core/models/connection_key.h"

// Play button that can also be dragged: dropping it on a chat or player puts the stream there.
// Dropping it outside all windows does the same as a click.
class PlayButton : public QPushButton {
    Q_OBJECT

public:
    explicit PlayButton(const ConnectionKey& key, const QString& channelName, QWidget* parent = nullptr);

    void setChannel(const ConnectionKey& key, const QString& channelName);

protected:
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;

private:
    ConnectionKey m_key;
    QString m_channelName;
    QPoint m_dragStartPos;
};

#endif // PLAY_BUTTON_H
