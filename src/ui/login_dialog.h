#ifndef LOGIN_DIALOG_H
#define LOGIN_DIALOG_H

#include <QDialog>
#include <QLabel>
#include <QPushButton>
#include <QComboBox>
#include <QTimer>
#include "core/models/platform_type.h"

class LoginDialog : public QDialog {
    Q_OBJECT

public:
    explicit LoginDialog(QWidget* parent = nullptr);

    PlatformType selectedPlatform() const;

private slots:
    void onLoginClicked();
    void onCancelClicked();
    void onPlatformChanged(int index);

private:
    QComboBox* m_platformCombo;
    QLabel* m_statusLabel;
    QPushButton* m_loginButton;
    QPushButton* m_cancelButton;
};

#endif // LOGIN_DIALOG_H
