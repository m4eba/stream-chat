// The CC button of players, and what is recognized for it
#include "player_cell_widget.h"
#include <QHBoxLayout>
#include "caption_overlay.h"
#include "captions/caption_service.h"
#include "speech_menus.h"
#include "ui/app_menu.h"

void PlayerCellWidget::addCaptionButton(QHBoxLayout* layout)
{
    m_captionButton = new QPushButton("CC");
    m_captionButton->setObjectName("captionButton");
    m_captionButton->setToolTip("Captions");
    m_captionButton->setFixedSize(32, 24);

    auto* menu = new AppMenu(m_captionButton);
    for (const auto& [mode, text] : {std::pair{CaptionMode::Off, "No captions"},
                                     std::pair{CaptionMode::Original, "Transcribed"},
                                     std::pair{CaptionMode::Translation, "Translated"},
                                     std::pair{CaptionMode::Both, "Transcribed and translated"}}) {
        QAction* action = menu->addAction(text, this, [this, mode = mode] { setCaptionMode(mode); });
        action->setCheckable(true);
        action->setData(static_cast<int>(mode));
    }
    menu->addSeparator();
    addSpeechMenus(menu, m_platform, m_channel.name());
    menu->setTitle("Captions");
    menu->setToolTipsVisible(true);
    connect(menu, &QMenu::aboutToShow, this, [menu] {
        for (QAction* action : menu->actions()) {
            if (!action->data().isValid()) continue;
            const auto mode = static_cast<CaptionMode>(action->data().toInt());
            if (mode == CaptionMode::Off) continue;
            const QString problem = CaptionService::problem(mode != CaptionMode::Original);
            action->setEnabled(problem.isEmpty());
            action->setToolTip(problem.isEmpty() ? QString() : "<qt>" + problem.toHtmlEscaped() + "</qt>");  // Wraps
        }
    });
    m_captionButton->setMenu(menu);
    layout->addWidget(m_captionButton);
}

void PlayerCellWidget::setCaptionMode(CaptionMode mode)
{
    m_captions->setMode(mode);
    for (QAction* action : m_captionButton->menu()->actions())
        if (action->data().isValid()) action->setChecked(action->data().toInt() == static_cast<int>(mode));
    m_captionButton->setStyleSheet(QString(
        "QPushButton { background-color: %1; border: none; border-radius: 4px; color: white; font-weight: bold; }"
        "QPushButton:hover { background-color: rgba(255, 255, 255, 0.25); }"
        "QPushButton::menu-indicator { image: none; width: 0; }")
        .arg(mode == CaptionMode::Off ? "transparent" : "rgba(145, 71, 255, 0.6)"));
}
