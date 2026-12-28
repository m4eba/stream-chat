#include "player_cell_widget.h"
#include <QHBoxLayout>
#include "caption_overlay.h"
#include "player/stream_player.h"
#include "speech_menus.h"
#include "ui/app_menu.h"
#include "vod/vod_session.h"

static constexpr double SPEEDS[] = {0.5, 0.75, 1, 1.25, 1.5, 2, 3, 4};

static QString speedText(double speed)
{
    return QString::number(speed) + QString::fromUtf8("\u00d7");
}

void PlayerCellWidget::addSettingsButton(QHBoxLayout* layout)
{
    m_settingsButton = new QPushButton();
    m_settingsButton->setObjectName("playerSettings");
    m_settingsButton->setToolTip(m_vod ? "Quality, speed and sound" : "Quality and sound");
    m_settingsButton->setFixedSize(28, 28);
    m_settingsButton->setIcon(QIcon(":/icons/player-settings.svg"));
    m_settingsButton->setIconSize(QSize(18, 18));
    m_settingsButton->setStyleSheet(
        "QPushButton { background-color: transparent; border: none; }"
        "QPushButton:hover { background-color: rgba(255, 255, 255, 0.1); border-radius: 4px; }");
    connect(m_settingsButton, &QPushButton::clicked, this, &PlayerCellWidget::showSettings);
    layout->addWidget(m_settingsButton);
}

void PlayerCellWidget::showSettings()
{
    auto* menu = new AppMenu(this);
    menu->setObjectName("playerSettingsMenu");
    menu->setAttribute(Qt::WA_DeleteOnClose);

    const QString chosen = m_qualities.value(m_currentQualityIndex).quality;
    auto* qualities = menu->addSubmenu({}, chosen.isEmpty() ? "Quality" : "Quality: " + chosen);
    qualities->setObjectName("playerQualities");
    qualities->setEnabled(!m_qualities.isEmpty());
    for (const StreamQuality& quality : std::as_const(m_qualities)) {
        const QString resolution = quality.resolution.isEmpty() ? QString() : QString(" (%1)").arg(quality.resolution);
        QAction* action = qualities->addAction(quality.quality + resolution, this,
                                               [this, name = quality.quality] { selectQuality(name); });
        action->setCheckable(true);
        action->setChecked(quality.quality == chosen);
    }

    if (m_vod) {
        auto* speeds = menu->addSubmenu({}, "Speed: " + speedText(m_vod->speed()));
        speeds->setObjectName("playerSpeeds");
        for (const double speed : SPEEDS) {
            QAction* action = speeds->addAction(speedText(speed), this, [this, speed] { setSpeed(speed); });
            action->setCheckable(true);
            action->setChecked(speed == m_vod->speed());
        }
    }
    if (m_chatButton && m_chatButton->isHidden())
        menu->addAction("Show chat", this, &PlayerCellWidget::showChat)->setObjectName("playerShowChat");
    if (m_captionButton->isHidden()) menu->addMenu(m_captionButton->menu());
    else addSpeechMenus(menu, m_platform, m_channel.name());

    menu->addSeparator();
    QAction* group = menu->addAction("Link: only one linked player has sound", this, &PlayerCellWidget::setInAutoMuteGroup);
    group->setObjectName("playerAutoMute");
    group->setCheckable(true);
    group->setChecked(m_inAutoMuteGroup);

    const QSize size = menu->sizeHint();
    menu->popup(m_settingsButton->mapToGlobal(QPoint(m_settingsButton->width() - size.width(), -size.height() - 4)));
}

void PlayerCellWidget::selectQuality(const QString& name)
{
    for (int i = 0; i < m_qualities.size(); ++i) {
        if (m_qualities[i].quality != name || i == m_currentQualityIndex) continue;
        m_currentQualityIndex = i;
        if (m_vod && m_player->state() != StreamPlayer::State::Stopped) startVod(!isPlaying());
        else if (!m_vod && isPlaying()) play();
        return;
    }
}

void PlayerCellWidget::setSpeed(double speed)
{
    m_vod->setSpeed(speed);
    m_player->setRecordingSpeed(speed);
    m_captions->setSpeed(speed);
}
