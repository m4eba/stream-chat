#ifndef BADGE_WIDGET_H
#define BADGE_WIDGET_H

#include <QLabel>
#include "core/models/chat_user.h"

class BadgeWidget : public QLabel {
    Q_OBJECT

public:
    explicit BadgeWidget(const UserBadge& badge, int size = 18, QWidget* parent = nullptr);

    UserBadge badge() const { return m_badge; }

private slots:
    void onImageLoaded(const QUrl& url, const QPixmap& pixmap);

private:
    void loadBadge();

    UserBadge m_badge;
    int m_size;
};

#endif // BADGE_WIDGET_H
