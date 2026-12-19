#ifndef SYNC_CODE_WIDGET_H
#define SYNC_CODE_WIDGET_H

#include <QDateTime>
#include <QImage>
#include <QStringList>
#include <QTimer>
#include <QWidget>

class QCheckBox;
class QLabel;
class QPushButton;

/**
 * Shows QR codes that copy channels and logins to the phone app. They take
 * turns, and go away when they expire or the page is left.
 */
class SyncCodeWidget : public QWidget {
    Q_OBJECT

public:
    explicit SyncCodeWidget(QWidget* parent = nullptr);

    static QImage renderCode(const QString& code);

protected:
    void showEvent(QShowEvent* event) override;
    void hideEvent(QHideEvent* event) override;

private:
    void showCodes();
    void hideCodes();
    void showNextCode();

    QCheckBox* m_accountsCheck;
    QPushButton* m_toggleButton;
    QLabel* m_codeLabel;
    QLabel* m_statusLabel;
    QTimer m_timer;
    QStringList m_codes;
    int m_current = 0;
    QDateTime m_expiresAt;
};

#endif // SYNC_CODE_WIDGET_H
