#ifndef EMOTE_WIDGET_H
#define EMOTE_WIDGET_H

#include <QLabel>
#include <QMovie>
#include "core/models/emote.h"

class EmoteWidget : public QLabel {
    Q_OBJECT

public:
    explicit EmoteWidget(const Emote& emote, int height = 28, QWidget* parent = nullptr);
    ~EmoteWidget();

    Emote emote() const { return m_emote; }

private slots:
    void onImageLoaded(const QUrl& url, const QPixmap& pixmap);
    void onAnimationLoaded(const QUrl& url, QMovie* movie);

private:
    void loadEmote();

    Emote m_emote;
    int m_height;
    QMovie* m_movie = nullptr;
};

#endif // EMOTE_WIDGET_H
