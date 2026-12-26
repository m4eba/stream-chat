#include "language_chip.h"
#include "app_menu.h"
#include "services/channel_store.h"
#include "services/settings_manager.h"

LanguageChip::LanguageChip(const ChannelKey& channel, const QString& channelName, QWidget* parent)
    : QPushButton(parent)
    , m_channel(channel)
    , m_channelName(channelName)
{
    setObjectName("inputLanguage");
    setCursor(Qt::PointingHandCursor);
    setFocusPolicy(Qt::NoFocus);
    setFixedHeight(22);
    setStyleSheet(
        "QPushButton { background-color: rgba(145, 71, 255, 0.2); color: #bf94ff; border: none; "
        "border-radius: 11px; padding: 0 10px; font-size: 12px; font-weight: 600; }"
        "QPushButton:hover { background-color: rgba(145, 71, 255, 0.35); }");
    connect(this, &QPushButton::clicked, this, &LanguageChip::openMenu);
    connect(SettingsManager::instance(), &SettingsManager::inputTranslationChanged, this, &LanguageChip::updateText);
    connect(ChannelStore::instance(), &ChannelStore::liveStatusChanged, this, [this](const ChannelKey& key) {
        if (key == m_channel) updateText();
    });
    updateText();
}

QString LanguageChip::streamLanguage(const ChannelKey& channel)
{
    const SidebarChannel* found = std::as_const(*ChannelStore::instance()).channel(channel);
    return found ? SettingsManager::languageName(found->language) : QString();
}

QString LanguageChip::language(const ChannelKey& channel, const QString& channelName)
{
    const QString chosen = SettingsManager::instance()->inputLanguage(channel.platform, channelName);
    return chosen.isEmpty() ? streamLanguage(channel) : chosen;
}

void LanguageChip::updateText()
{
    const QString name = language(m_channel, m_channelName);
    const bool isChosen = !SettingsManager::instance()->inputLanguage(m_channel.platform, m_channelName).isEmpty();
    setText((name.isEmpty() ? QString("Choose language") : name) + QString::fromUtf8(" ▾"));
    setToolTip(isChosen ? "Chosen for this chat"
               : name.isEmpty() ? "The language of the stream is only known while it is live"
                                : "The language of the stream");
}

void LanguageChip::openMenu()
{
    AppMenu menu(this);
    const QString chosen = SettingsManager::instance()->inputLanguage(m_channel.platform, m_channelName);
    const QString detected = streamLanguage(m_channel);
    auto add = [&](const QString& text, const QString& language) {
        QAction* action = menu.addAction(text);
        action->setData(language);
        action->setCheckable(true);
        action->setChecked(language == chosen);
    };
    add(QString("Language of the stream (%1)").arg(detected.isEmpty() ? "unknown" : detected), {});
    menu.addSeparator();
    for (const QString& name : SettingsManager::languageNames()) add(name, name);
    const QAction* action = menu.exec(mapToGlobal(QPoint(0, 0)));
    if (action) SettingsManager::instance()->setInputLanguage(m_channel.platform, m_channelName, action->data().toString());
}
