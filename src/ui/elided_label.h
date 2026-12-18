#ifndef ELIDED_LABEL_H
#define ELIDED_LABEL_H

#include <QEvent>
#include <QFontMetrics>
#include <QLabel>
#include <QPainter>

// Single-line label that shortens its text with "…" instead of forcing its parent wider
class ElidedLabel : public QLabel {
public:
    using QLabel::QLabel;

    QSize minimumSizeHint() const override {
        return QSize(fontMetrics().horizontalAdvance(QStringLiteral("W…")), QLabel::minimumSizeHint().height());
    }

    bool isElided() const {
        return fontMetrics().horizontalAdvance(text()) > contentsRect().width();
    }

protected:
    void paintEvent(QPaintEvent*) override {
        QPainter painter(this);
        painter.setPen(palette().color(QPalette::WindowText));
        painter.drawText(contentsRect(), Qt::AlignLeft | Qt::AlignVCenter,
                         fontMetrics().elidedText(text(), Qt::ElideRight, contentsRect().width()));
    }

    bool event(QEvent* event) override {
        if (event->type() == QEvent::ToolTip) setToolTip(isElided() ? text() : QString());
        return QLabel::event(event);
    }
};

#endif // ELIDED_LABEL_H
