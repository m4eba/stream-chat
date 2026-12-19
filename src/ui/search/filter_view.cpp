#include "filter_view.h"
#include "services/chat_connection_manager.h"
#include "services/chat_tab_manager.h"
#include "ui/chat/chat_paint_view.h"
#include "ui/chat/message_layout.h"
#include "ui/chat_window.h"
#include "ui/split/split_pane.h"
#include <QLocale>
#include <QPushButton>
#include <algorithm>
#include <limits>

namespace {

constexpr int TYPING_PAUSE_MS = 200;

// Below those of tabs and panes
int nextSubscriberId()
{
    static int id = std::numeric_limits<int>::min();
    return id++;
}

// Messages that came in live are as complete as those from the raw log
LogEntry toEntry(const LiveFilters::Match& match) { return {match.message, match.channel, true}; }

} // namespace

FilterView::FilterView(const MessageQuery& query, QWidget* parent)
    : QueryView(query, TYPING_PAUSE_MS, parent)
    , m_subscriberId(nextSubscriberId())
{
    setObjectName("filterView");
    m_messageView->setMessagesClickable(true);
    connect(m_messageView, &ChatPaintView::messageClicked, this, &FilterView::jumpToMessage);
    connect(m_messageView, &ChatPaintView::usernameClicked, this, [this](const QString& username, const QPoint& globalPos) {
        QStringList parts{MessageQuery::modifier("from", username)};
        for (const QString& channel : m_query.channels) parts.append(MessageQuery::modifier("in", channel));
        emit userFilterRequested(MessageQuery(parts.join(' '), MessageQuery::Kind::Filter), globalPos);
    });

    auto* searchButton = addLink("filterSearchLogs", "Search logs");
    searchButton->setToolTip("Search the saved chat for the same");
    connect(searchButton, &QPushButton::clicked, this, [this]() { open(this, MessageQuery(m_query.input)); });

    auto* filters = LiveFilters::instance();
    connect(filters, &LiveFilters::changed, this, [this](const ConnectionKey& key) { if (key == m_key) refresh(); });
    connect(filters, &LiveFilters::matched, this, [this](const ConnectionKey& key, const LiveFilters::Match& match) {
        if (key != m_key) return;
        m_messageView->addMessage(displayed(toEntry(match)));
        updateStatus();
    });
    FilterView::run();
}

FilterView::~FilterView()
{
    LiveFilters::instance()->unsubscribe(m_subscriberId, m_key);
}

void FilterView::run()
{
    const ConnectionKey oldKey = m_key;
    m_key = m_query.toKey();
    LiveFilters::instance()->subscribe(m_subscriberId, m_key);
    if (!oldKey.channelId.isEmpty()) LiveFilters::instance()->unsubscribe(m_subscriberId, oldKey);
    m_messageView->scrollToBottom();
    refresh();
}

QList<LogEntry> FilterView::entries() const
{
    QList<LogEntry> entries;
    for (const auto& match : LiveFilters::instance()->matches(m_key)) entries.append(toEntry(match));
    return entries;
}

QString FilterView::rowLabel(const LogEntry& entry) const
{
    const QDateTime time = entry.message.timestamp();
    const bool isToday = time.date() == QDate::currentDate();
    if (isOneChannel() && isToday) return {};
    const QString label = MessageLayout::timeLabel(time, !isToday);
    return isOneChannel() ? label : label + "  " + entry.channel.name;
}

void FilterView::refresh()
{
    refreshMessages();
    updateStatus();
}

void FilterView::updateStatus()
{
    const auto count = LiveFilters::instance()->matches(m_key).size();
    const QDateTime since = LiveFilters::instance()->since(m_key);
    const QString sinceText = "since " + MessageLayout::timeLabel(since, since.date() != QDate::currentDate());

    QStringList status{QString("%1 %2 %3").arg(QLocale().toString(count), count == 1 ? "message" : "messages", sinceText)};
    if (m_query.hasDates()) status.append("dates only work in the search of saved chat");
    showStatus(status);

    QString emptyText = "No messages " + sinceText + ". New ones will show up here.";
    if (LiveFilters::chats(m_query).isEmpty())
        emptyText = m_query.channels.isEmpty() ? "No chat is open." : "This chat is not open. A filter only covers open chats.";
    showMessages(count > 0, emptyText);
}

void FilterView::jumpToMessage(const QString& messageId)
{
    const QString owner = ownerOf(messageId);
    const auto matches = LiveFilters::instance()->matches(m_key);
    const auto match = std::find_if(matches.begin(), matches.end(), [&](const LiveFilters::Match& candidate) {
        return candidate.message.id() == owner;
    });
    if (match == matches.end()) return;

    const ConnectionKey chat = match->chat;
    QWidget* host = hostWindow(this);
    if (!SplitPane::findVisibleChat(chat, host)) {
        auto* window = qobject_cast<ChatWindow*>(host);
        const auto tabs = ChatTabManager::instance()->findVisibleTabsForConnection(chat);
        if (!(window && window->activateTabWith(chat)) && !tabs.isEmpty())
            ChatTabManager::instance()->setActiveTab(tabs.first());
    }
    // A tab that was just shown gets its final size first. This view may be gone by then, if it
    // was the tab before.
    QTimer::singleShot(50, host, [host, chat, messageId]() {
        auto* pane = SplitPane::findVisibleChat(chat, host);
        if (!pane) return;
        pane->chatWidget()->scrollToMessage(messageId);
        if (pane->window() != host) pane->window()->raise();
    });
}
