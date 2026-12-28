#include "speech_menus.h"
#include <QMouseEvent>
#include <algorithm>
#include "local_models/local_model.h"
#include "services/settings_manager.h"
#include "ui/app_menu.h"

namespace {

const QString AUTOMATIC = "auto";
constexpr int MAX_LANGUAGES = 3;  // Speech is recognized once in each of them

// Stays open while languages are chosen
class LanguageMenu : public AppMenu {
public:
    LanguageMenu(QWidget* parent, PlatformType platform, const QString& channelName)
        : AppMenu(parent)
        , m_platform(platform)
        , m_channelName(channelName)
    {
        setObjectName("speechLanguages");
        connect(this, &QMenu::aboutToShow, this, &LanguageMenu::fill);
    }

    QStringList chosen() const
    {
        QStringList codes = SettingsManager::instance()->speechLanguage(m_platform, m_channelName).split(',');
        codes.removeAll(AUTOMATIC);
        return codes;
    }

protected:
    void mouseReleaseEvent(QMouseEvent* event) override
    {
        QAction* action = actionAt(event->position().toPoint());
        if (action && action->isEnabled() && action->isCheckable()) action->trigger();
        else AppMenu::mouseReleaseEvent(event);
    }

private:
    void fill()
    {
        clear();
        QAction* automatic = addAction("Detect automatically", this, [this] { choose({}); });
        automatic->setData(AUTOMATIC);
        addSeparator();
        QStringList codes = SettingsManager::languageCodes();
        const QStringList first = chosen();
        std::sort(codes.begin(), codes.end(), [&first](const QString& a, const QString& b) {
            if (first.contains(a) != first.contains(b)) return first.contains(a);
            return SettingsManager::languageName(a) < SettingsManager::languageName(b);
        });
        for (const QString& code : std::as_const(codes)) {
            addAction(SettingsManager::languageName(code), this, [this, code] {
                QStringList languages = chosen();
                if (!languages.removeOne(code)) languages.append(code);
                choose(languages);
            })->setData(code);
        }
        for (QAction* action : actions()) action->setCheckable(!action->isSeparator());
        showChosen();
    }

    void choose(const QStringList& codes)
    {
        SettingsManager::instance()->setSpeechLanguage(m_platform, m_channelName,
                                                       codes.isEmpty() ? AUTOMATIC : codes.join(','));
        showChosen();
    }

    void showChosen()
    {
        const QStringList codes = chosen();
        for (QAction* action : actions()) {
            const QString code = action->data().toString();
            action->setChecked(code == AUTOMATIC ? codes.isEmpty() : codes.contains(code));
            action->setEnabled(code == AUTOMATIC || codes.size() < MAX_LANGUAGES || codes.contains(code));
        }
    }

    const PlatformType m_platform;
    const QString m_channelName;
};

}  // namespace

void addSpeechMenus(AppMenu* menu, PlatformType platform, const QString& channelName)
{
    AppMenu* detection = menu->addSubmenu({}, "Speech detection");
    detection->setObjectName("speechDetection");
    for (const auto& [mode, text] : {std::pair{SpeechDetectionMode::Automatic, "Automatic"},
                                     std::pair{SpeechDetectionMode::On, "On, only what sounds like speech"},
                                     std::pair{SpeechDetectionMode::Off, "Off, for noisy streams"}}) {
        QAction* action = detection->addAction(text, menu, [=, mode = mode] {
            SettingsManager::instance()->setSpeechDetection(platform, channelName, mode);
        });
        action->setCheckable(true);
        action->setData(static_cast<int>(mode));
    }
    auto* languages = new LanguageMenu(menu, platform, channelName);
    menu->addMenu(languages);

    menu->setToolTipsVisible(true);

    // The titles tell what is chosen
    const auto update = [=] {
        const auto* settings = SettingsManager::instance();
        const SpeechDetectionMode chosen = settings->speechDetection(platform, channelName);
        for (QAction* action : detection->actions())
            action->setChecked(action->data().toInt() == static_cast<int>(chosen));
        detection->setTitle(chosen == SpeechDetectionMode::On ? "Speech detection: On"
                            : chosen == SpeechDetectionMode::Off ? "Speech detection: Off"
                            : settings->missesSpeech(platform, channelName) ? "Speech detection: Automatic (now off)"
                            : "Speech detection: Automatic");
        const bool whisper = !LocalModel::speech(settings->speechModel()).isStreaming();
        detection->menuAction()->setEnabled(whisper);
        detection->menuAction()->setToolTip(whisper ? QString() : "Only for Whisper models");

        QStringList names;
        for (const QString& code : languages->chosen()) names.append(SettingsManager::languageName(code));
        languages->setTitle("Spoken: " + (names.isEmpty() ? "Detect automatically" : names.join(", ")));
    };
    QObject::connect(menu, &QMenu::aboutToShow, languages, update);
    QObject::connect(languages, &QMenu::aboutToHide, languages, update);
}
