#ifndef VOD_TIMELINE_H
#define VOD_TIMELINE_H

#include <QWidget>
#include "core/models/vod.h"

/**
 * The length of a VOD as a bar. Shows what can be seen at the time under the mouse.
 */
class VodTimeline : public QWidget {
    Q_OBJECT

public:
    explicit VodTimeline(QWidget* parent = nullptr);
    ~VodTimeline() override;

    void setVod(const Vod& vod);
    void setPosition(double seconds);  // Negative: none

    QSize sizeHint() const override { return {200, 20}; }
    QSize minimumSizeHint() const override { return {60, 20}; }

signals:
    void clicked(double seconds);

protected:
    void paintEvent(QPaintEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void leaveEvent(QEvent* event) override;
    void hideEvent(QHideEvent* event) override;

private:
    class Preview;
    double duration() const { return qMax(m_vod.duration, m_position); }  // Running ones become longer
    double timeAt(int x) const;
    int xAt(double seconds) const;
    void showPreview();

    static constexpr int MARGIN = 6;

    Vod m_vod;
    double m_position = -1;
    double m_hovered = -1;
    bool m_isPressed = false;
    Preview* m_preview;
};

#endif // VOD_TIMELINE_H
