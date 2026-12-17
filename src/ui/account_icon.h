#ifndef ACCOUNT_ICON_H
#define ACCOUNT_ICON_H

#include <QPixmap>
#include <QUrl>
#include <QWidget>

class QPainter;

// Draws an account's round picture: the profile image, else the initial of its
// name, else (no name) a silhouette for anonymous reading
void paintAccountIcon(QPainter& painter, const QRectF& rect, const QPixmap& picture, const QString& name);

// Shows which account a chat uses
class AccountIcon : public QWidget {
    Q_OBJECT

public:
    explicit AccountIcon(int accountId, QWidget* parent = nullptr);

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    void loadAccount();

    int m_accountId;
    QString m_name;
    QUrl m_pictureUrl;
    QPixmap m_picture;
};

#endif // ACCOUNT_ICON_H
