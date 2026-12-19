#include "translate_button.h"
#include "services/settings_manager.h"
#include "translation/chat_translator.h"

TranslateButton::TranslateButton(PlatformType platform, const QString& channelName, QWidget* parent)
    : QPushButton(parent)
    , m_platform(platform)
    , m_channelName(channelName)
{
    setObjectName("paneTranslate");
    setCheckable(true);
    setFixedSize(20, 20);
    setFlat(true);
    setIcon(QIcon(":/icons/translate.svg"));
    setIconSize(QSize(14, 14));
    setCursor(Qt::PointingHandCursor);

    auto* settings = SettingsManager::instance();
    connect(this, &QPushButton::clicked, settings, [settings, platform, channelName](bool checked) {
        settings->setTranslatesChat(platform, channelName, checked);
    });
    connect(settings, &SettingsManager::chatTranslationToggled, this, &TranslateButton::updateState);
    connect(settings, &SettingsManager::settingsChanged, this, &TranslateButton::updateState);
    connect(ChatTranslator::instance(), &ChatTranslator::errorChanged, this, &TranslateButton::updateState);
    updateState();
}

void TranslateButton::updateState()
{
    const auto* settings = SettingsManager::instance();
    const bool active = settings->translatesChat(m_platform, m_channelName);
    const QString error = active ? ChatTranslator::instance()->error() : QString();

    setChecked(active);
    setToolTip(!error.isEmpty() ? "Can't translate: " + error
               : active ? QString("Translating to %1").arg(settings->translationLanguage())
                        : QString("Translate this chat to %1").arg(settings->translationLanguage()));
    setStyleSheet(QString(
        "QPushButton { border: none; padding: 2px; border-radius: 3px; }"
        "QPushButton:hover { background-color: rgba(255, 255, 255, 0.1); }"
        "QPushButton:checked { background-color: %1; }").arg(error.isEmpty() ? "#9147ff" : "#b91c1c"));
}
