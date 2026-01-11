#include "user_badge_widget.h"
#include "badge_widget.h"

UserBadgeWidget::UserBadgeWidget(const QList<UserBadge>& badges, int size, QWidget* parent)
    : QWidget(parent)
    , m_layout(new QHBoxLayout(this))
{
    m_layout->setContentsMargins(0, 0, 0, 0);
    m_layout->setSpacing(2);

    for (const UserBadge& badge : badges) {
        if (badge.isValid()) {
            BadgeWidget* badgeWidget = new BadgeWidget(badge, size, this);
            m_layout->addWidget(badgeWidget);
        }
    }

    m_layout->addStretch();
    setLayout(m_layout);
}
