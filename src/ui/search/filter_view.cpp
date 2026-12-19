#include "filter_view.h"
#include "services/chat_tab_manager.h"
#include "ui/chat/chat_paint_view.h"
#include "ui/chat/message_layout.h"
#include "ui/chat_widget.h"
#include "ui/chat_window.h"
#include "ui/split/chat_pane.h"
#include <QLocale>
#include <QPushButton>
#include <algorithm>

namespace {

constexpr int TYPING_PAUSE_MS = 200;

// Messages that came in live are as complete as those from the raw log
LogEntry toEntry(const LiveFilter::Match& match) { return {match.message, match.channel, true}; }

} // namespace

FilterView::FilterView(const MessageQuery& query, QWidget* parent)
    : QueryView(query, TYPING_PAUSE_MS, parent)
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

    FilterView::run();
}

void FilterView::run()
{
    if (m_filter) {
        m_filter->disconnect(this);
        m_filter->disconnect(m_messageView);
    }
    m_filter = LiveFilters::instance()->get(m_query.input);
    connect(m_filter.get(), &LiveFilter::changed, this, &FilterView::refresh);
    connect(m_filter.get(), &LiveFilter::translated, m_messageView, &ChatPaintView::setTranslation);
    connect(m_filter.get(), &LiveFilter::matched, this, [this](const LiveFilter::Match& match) {
        m_messageView->addMessage(displayed(toEntry(match)));
        updateStatus();
    });
    m_messageView->scrollToBottom();
    refresh();
}

QList<LogEntry> FilterView::entries() const
{
    QList<LogEntry> entries;
    for (const auto& match : m_filter->matches()) entries.append(toEntry(match));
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
    const auto count = m_filter->matches().size();
    const QDateTime since = m_filter->since();
    const QString sinceText = "since " + MessageLayout::timeLabel(since, since.date() != QDate::currentDate());

    QStringList status{QString("%1 %2 %3").arg(QLocale().toString(count), count == 1 ? "message" : "messages", sinceText)};
    QStringList ignored;
    if (m_query.hasDates()) ignored.append("dates");
    if (!m_query.types.isEmpty()) ignored.append("types");
    if (!ignored.isEmpty()) status.append(ignored.join(" and ") + " only work in the search of saved chat");
    showStatus(status);

    QString emptyText = "No messages " + sinceText + ". New ones will show up here.";
    if (LiveFilters::chats(m_query).isEmpty())
        emptyText = m_query.channels.isEmpty() ? "No chat is open." : "This chat is not open. A filter only covers open chats.";
    showMessages(count > 0, emptyText);
}

void FilterView::jumpToMessage(const QString& messageId)
{
    const QString owner = ownerOf(messageId);
    const auto matches = m_filter->matches();
    const auto match = std::find_if(matches.begin(), matches.end(), [&](const LiveFilter::Match& candidate) {
        return candidate.message.id() == owner;
    });
    if (match == matches.end()) return;

    const ConnectionKey chat = match->chat;
    QWidget* host = hostWindow(this);
    if (!ChatPane::findVisible(chat, host)) {
        auto* window = qobject_cast<ChatWindow*>(host);
        const auto tabs = ChatTabManager::instance()->findVisibleTabs(ViewKey::chat(chat));
        if (!(window && window->activateTabWith(ViewKey::chat(chat))) && !tabs.isEmpty())
            ChatTabManager::instance()->setActiveTab(tabs.first());
    }
    // A tab that was just shown gets its final size first. This view may be gone by then, if it
    // was the tab before.
    QTimer::singleShot(50, host, [host, chat, messageId]() {
        auto* pane = ChatPane::findVisible(chat, host);
        if (!pane) return;
        pane->chat()->scrollToMessage(messageId);
        if (pane->window() != host) pane->window()->raise();
    });
}
