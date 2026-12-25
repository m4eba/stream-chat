#include "translate_button.h"
#include "local_models/local_model.h"
#include "services/settings_manager.h"
#include "translation/chat_translator.h"
#include "translation/translation_client.h"
#include "ui/state_icon.h"

TranslateButton::TranslateButton(PlatformType platform, const QString& channelName, QWidget* parent)
    : QPushButton(parent)
    , m_platform(platform)
    , m_channelName(channelName)
{
    setObjectName("paneTranslate");
    setCheckable(true);
    setFixedSize(20, 20);
    setFlat(true);
    setIcon(stateIcon("translate", 14));
    setIconSize(QSize(14, 14));
    setCursor(Qt::PointingHandCursor);

    auto* settings = SettingsManager::instance();
    connect(this, &QPushButton::clicked, settings, [settings, platform, channelName](bool checked) {
        settings->setTranslatesChat(platform, channelName, checked);
    });
    connect(settings, &SettingsManager::chatTranslationToggled, this, &TranslateButton::updateState);
    connect(settings, &SettingsManager::settingsChanged, this, &TranslateButton::updateState);
    connect(ChatTranslator::instance(), &ChatTranslator::errorChanged, this, &TranslateButton::updateState);
    connect(ModelDownload::shared(), &ModelDownload::finished, this, &TranslateButton::updateState);
    updateState();
}

// Nothing tells when a missing program was installed
void TranslateButton::enterEvent(QEnterEvent* event)
{
    updateState();
    QPushButton::enterEvent(event);
}

void TranslateButton::updateState()
{
    const auto* settings = SettingsManager::instance();
    const bool active = settings->translatesChat(m_platform, m_channelName);
    QString error = TranslationClient::problem();
    setEnabled(active || error.isEmpty());  // It can always be turned off
    if (active && error.isEmpty()) error = ChatTranslator::instance()->error();

    setChecked(active);
    setToolTip(!error.isEmpty() ? "<qt>Can't translate: " + error.toHtmlEscaped() + "</qt>"  // Wraps
               : active ? QString("Translating to %1").arg(settings->translationLanguage())
                        : QString("Translate this chat to %1").arg(settings->translationLanguage()));
    setStyleSheet(QString(
        "QPushButton { border: none; padding: 2px; border-radius: 3px; }"
        "QPushButton:hover { background-color: rgba(255, 255, 255, 0.1); }"
        "QPushButton:checked { background-color: %1; }").arg(error.isEmpty() ? "#9147ff" : "#b91c1c"));
}
