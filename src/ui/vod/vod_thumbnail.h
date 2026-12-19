#ifndef VOD_THUMBNAIL_H
#define VOD_THUMBNAIL_H

#include <QPixmap>
#include <QTimer>
#include <QWidget>
#include "core/models/vod.h"

/**
 * The picture of a VOD. Moving the mouse over it goes through the VOD.
 */
class VodThumbnail : public QWidget {
    Q_OBJECT

public:
    VodThumbnail(const Vod& vod, const QSize& size, QWidget* parent = nullptr);

signals:
    void clicked(double seconds);  // The time that was shown

protected:
    void paintEvent(QPaintEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void leaveEvent(QEvent* event) override;

private:
    double hoveredTime() const;

    static constexpr int SCRUB_DELAY = 150;  // Crossing it on the way elsewhere loads nothing

    const Vod m_vod;
    QPixmap m_picture;
    QTimer m_scrubDelay;
    bool m_isScrubbing = false;
    bool m_isPressed = false;
    int m_mouseX = 0;
};

#endif // VOD_THUMBNAIL_H
