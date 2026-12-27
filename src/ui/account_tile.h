#ifndef ACCOUNT_TILE_H
#define ACCOUNT_TILE_H

#include <QPoint>
#include <QWidget>
#include "core/models/platform_type.h"

class QLabel;
class QPushButton;
struct AccountRecord;

// Default account checkbox widget
class DefaultAccountCheckbox : public QWidget {
    Q_OBJECT

public:
    explicit DefaultAccountCheckbox(bool isDefault, QWidget* parent = nullptr);
    void setDefault(bool isDefault);
    bool isDefault() const { return m_isDefault; }

signals:
    void clicked();

protected:
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void enterEvent(QEnterEvent* event) override;
    void leaveEvent(QEvent* event) override;

private:
    bool m_isDefault = false;
    bool m_hovered = false;
};

// Account tile widget
class AccountTileWidget : public QWidget {
    Q_OBJECT

public:
    explicit AccountTileWidget(const AccountRecord& account, QWidget* parent = nullptr);

    void setDefault(bool isDefault);
    int accountId() const { return m_accountId; }
    PlatformType platformType() const { return m_platformType; }

signals:
    void defaultClicked(int accountId);

protected:
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;

private:
    void updateStatus();
    void onEmotesClicked();

    int m_accountId;
    PlatformType m_platformType;
    bool m_isDefault;
    QLabel* m_avatarLabel;
    QLabel* m_nameLabel;
    QPushButton* m_loginButton;
    QPushButton* m_emotesButton;
    DefaultAccountCheckbox* m_defaultCheckbox;
    QPoint m_dragStartPos;
};

#endif // ACCOUNT_TILE_H
