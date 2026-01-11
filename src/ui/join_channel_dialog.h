#ifndef JOIN_CHANNEL_DIALOG_H
#define JOIN_CHANNEL_DIALOG_H

#include <QDialog>
#include <QLineEdit>
#include <QComboBox>
#include <QPushButton>
#include "core/models/platform_type.h"

class JoinChannelDialog : public QDialog {
    Q_OBJECT

public:
    explicit JoinChannelDialog(QWidget* parent = nullptr);

    PlatformType selectedPlatform() const;
    QString channelName() const;
    int selectedAccountId() const;

private slots:
    void onJoinClicked();
    void onCancelClicked();
    void validateInput();
    void onPlatformChanged(int index);

private:
    void populateAccountCombo();

    QComboBox* m_platformCombo;
    QComboBox* m_accountCombo;
    QLineEdit* m_channelInput;
    QPushButton* m_joinButton;
    QPushButton* m_cancelButton;
};

#endif // JOIN_CHANNEL_DIALOG_H
