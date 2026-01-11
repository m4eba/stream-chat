#ifndef USER_BADGE_WIDGET_H
#define USER_BADGE_WIDGET_H

#include <QWidget>
#include <QHBoxLayout>
#include "core/models/chat_user.h"

class UserBadgeWidget : public QWidget {
    Q_OBJECT

public:
    explicit UserBadgeWidget(const QList<UserBadge>& badges, int size = 18, QWidget* parent = nullptr);

private:
    QHBoxLayout* m_layout;
};

#endif // USER_BADGE_WIDGET_H
