#include "chat_pane.h"
#include "services/chat_connection_manager.h"
#include "services/chat_tab_manager.h"
#include "services/live_filters.h"
#include "services/log_file.h"
#include "services/settings_manager.h"
#include "translation/chat_translator.h"
#include "ui/chat_widget.h"
#include "ui/search/filter_window.h"
#include <QApplication>
#include <QPushButton>
#include <QVBoxLayout>

// Negative, because tabs subscribe with their database ID. Never used twice: the new pane of a
// rebuilt view subscribes before the old one is deleted and unsubscribes.
static int nextSubscriberId()
{
    static int id = 0;
    return --id;
}

ChatPane::ChatPane(const ConnectionKey& key, const QString& channelName, QWidget* parent)
    : PaneView(parent)
    , m_key(key)
    , m_channelName(channelName)
    , m_subscriberId(nextSubscriberId())
    , m_chat(new ChatWidget(m_subscriberId, this))
{
    m_chat->setChannelName(channelName);
    m_chat->setChannelId(key.channelId);
    m_chat->setAccountId(key.accountId);
    m_chat->setPlatform(key.platform);
    m_chat->setAnonymous(key.accountId == 0);
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(m_chat);

    auto* connections = ChatConnectionManager::instance();
    auto* manager = ChatTabManager::instance();
    connections->subscribe(m_subscriberId, key, channelName);

    // From ChatTabManager, whose messages have their emotes
    connect(manager, &ChatTabManager::messageReceived, this, [this](const ConnectionKey& from, const ChatMessage& message) {
        if (from == m_key) m_chat->addMessage(message);
    });
    connect(manager, &ChatTabManager::messagesUpdated, this, [this](const ConnectionKey& from) {
        if (from == m_key) m_chat->refreshMessages(ChatConnectionManager::instance()->messages(m_key));
    });
    connect(connections, &ChatConnectionManager::eventReceived, this, [this](const ConnectionKey& from, ChatEventPtr event) {
        if (from == m_key) m_chat->handleEvent(event);
    });
    connect(connections, &ChatConnectionManager::connectionStateChanged, this,
            [this](const ConnectionKey& from, ConnectionState state) {
        if (from == m_key) showState(state);
    });
    connect(ChatTranslator::instance(), &ChatTranslator::messageTranslated, this,
            [this](const ConnectionKey& from, const QString& messageId, const QString& translation) {
        if (from == m_key) m_chat->setTranslation(messageId, translation);
    });
    // A new pane takes over. This one still has to unsubscribe from the connection it was using
    connect(connections, &ChatConnectionManager::channelIdResolved, this,
            [this](const ConnectionKey& oldKey, const QString& newChannelId) {
        if (oldKey == m_key) m_key.channelId = newChannelId;
    });

    // Through ChatTabManager, which shows sent messages right away
    connect(m_chat, &ChatWidget::messageSent, this, [this](const QString& message) {
        ChatTabManager::instance()->sendMessage(m_key, message);
    });
    connect(m_chat, &ChatWidget::replySent, this, [this](const QString& message, const QString& replyToId) {
        ChatTabManager::instance()->sendReply(m_key, message, replyToId);
    });
    connect(m_chat, &ChatWidget::dropReceived, this, &PaneView::dropReceived);
    connect(m_chat, &ChatWidget::userClicked, this, &ChatPane::openFilter);

    m_chat->refreshMessages(connections->messages(key));
    if (const auto* connection = connections->getConnection(key)) showState(connection->state);
}

ChatPane::~ChatPane()
{
    ChatConnectionManager::instance()->unsubscribe(m_subscriberId, m_key);
}

QList<QWidget*> ChatPane::headerWidgets()
{
    auto* button = new QPushButton(this);
    button->setObjectName("paneTranslate");
    button->setCheckable(true);
    button->setFixedSize(20, 20);
    button->setFlat(true);
    button->setIcon(QIcon(":/icons/translate.svg"));
    button->setIconSize(QSize(14, 14));
    button->setCursor(Qt::PointingHandCursor);

    const auto update = [button, platform = m_key.platform, channelName = m_channelName] {
        const auto* settings = SettingsManager::instance();
        const bool active = settings->translatesChat(platform, channelName);
        const QString error = active ? ChatTranslator::instance()->error() : QString();
        button->setChecked(active);
        button->setToolTip(!error.isEmpty() ? "Can't translate: " + error
                           : active ? QString("Translating to %1").arg(settings->translationLanguage())
                                    : QString("Translate this chat to %1").arg(settings->translationLanguage()));
        button->setStyleSheet(QString(
            "QPushButton { border: none; padding: 2px; border-radius: 3px; }"
            "QPushButton:hover { background-color: rgba(255, 255, 255, 0.1); }"
            "QPushButton:checked { background-color: %1; }").arg(error.isEmpty() ? "#9147ff" : "#b91c1c"));
    };
    connect(button, &QPushButton::clicked, button,
            [platform = m_key.platform, channelName = m_channelName](bool checked) {
        SettingsManager::instance()->setTranslatesChat(platform, channelName, checked);
    });
    connect(SettingsManager::instance(), &SettingsManager::chatTranslationToggled, button, update);
    connect(SettingsManager::instance(), &SettingsManager::settingsChanged, button, update);
    connect(ChatTranslator::instance(), &ChatTranslator::errorChanged, button, update);
    update();
    return {button};
}

void ChatPane::showState(ConnectionState state)
{
    m_chat->setConnectionState(state);
    setConnectionState(state);
}

void ChatPane::openFilter(const QString& username, const QPoint& globalPos)
{
    // The same query can go on to search the logs, so it has to be clear there as well
    auto* settings = SettingsManager::instance();
    const auto channel = channelModifierValue(LiveFilters::channel(m_key), LiveFilters::openChannels() +
        loggedChannels(settings->chatLogPath(), settings->rawLogPath()));
    FilterWindow::open(this, MessageQuery(MessageQuery::modifier("from", username) + " " +
                                          MessageQuery::modifier("in", channel), MessageQuery::Kind::Filter),
                       globalPos, m_key);
}

ChatPane* ChatPane::findVisible(const ConnectionKey& key, QWidget* preferredWindow)
{
    auto windows = QApplication::topLevelWidgets();
    windows.prepend(preferredWindow);
    for (auto* window : windows) {
        for (auto* pane : window->findChildren<ChatPane*>())
            if (pane->isVisible() && pane->m_key == key) return pane;
    }
    return nullptr;
}
