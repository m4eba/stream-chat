#include "replay_chat_pane.h"
#include <QVBoxLayout>
#include "replay_settings_button.h"
#include "ui/chat_widget.h"
#include "ui/play_button.h"
#include "ui/translate_button.h"
#include "vod/chat_replay.h"
#include "vod/vod_views.h"
#ifdef HAVE_MULTIMEDIA
#include "ui/player/stream_player_window.h"
#endif

ReplayChatPane::ReplayChatPane(const ViewKey& view, const QString& channelName, QWidget* parent)
    : PaneView(parent)
    , m_view(view)
    , m_channelName(channelName)
    , m_replay(ChatReplay::get(view))
    , m_chat(new ChatWidget(-1, this))
{
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(m_chat);

    m_chat->setReadOnly();
    m_chat->setChannelName(channelName);
    m_chat->setPlatform(view.channel.platform);
    connect(m_chat, &ChatWidget::dropReceived, this, &PaneView::dropReceived);
    connect(m_replay.get(), &ChatReplay::messageAdded, m_chat, &ChatWidget::addMessage);
    connect(m_replay.get(), &ChatReplay::messagesReset, this, [this] { m_chat->refreshMessages(m_replay->messages()); });
    connect(m_replay.get(), &ChatReplay::messageTranslated, m_chat, &ChatWidget::setTranslation);
    connect(m_replay.get(), &ChatReplay::statusChanged, this, &ReplayChatPane::updateStatus);
    m_chat->refreshMessages(m_replay->messages());
    m_replay->start(channelName);
    updateStatus();
}

QList<QWidget*> ReplayChatPane::headerWidgets()
{
#ifdef HAVE_MULTIMEDIA
    auto* playButton = new PlayButton(
        VodViews::player(m_view.channel.platform, m_view.channel.channelId, m_view.argument), m_channelName);
    playButton->setObjectName("replayPlay");
    playButton->setFixedSize(20, 20);
    playButton->setFlat(true);
    playButton->setIconSize(QSize(14, 14));
    playButton->setStyleSheet("QPushButton { border: none; padding: 2px; border-radius: 3px; }"
                              "QPushButton:hover { background-color: rgba(255, 255, 255, 0.1); }");
    connect(playButton, &QPushButton::clicked, this, &ReplayChatPane::play);
    return {playButton};
#else
    return {};
#endif
}

QList<QWidget*> ReplayChatPane::headerActions()
{
    return {new TranslateButton(m_view.channel.platform, m_channelName), new ReplaySettingsButton(m_replay)};
}

void ReplayChatPane::showControls(bool, int top)
{
    m_chat->setControlsTop(top);
}

void ReplayChatPane::updateStatus()
{
    m_chat->showStatus(m_replay->status());
}

void ReplayChatPane::play()
{
#ifdef HAVE_MULTIMEDIA
    const ConnectionKey& channel = m_view.channel;
    StreamPlayerManager::instance()->openPlayer(
        {Channel(channel.channelId, m_channelName, m_channelName, channel.platform), m_view.argument}, channel.platform);
#endif
}
