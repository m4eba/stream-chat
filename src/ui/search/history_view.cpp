#include "history_view.h"
#include "emotes/emote_cache.h"
#include "services/badge_cache.h"
#include "services/settings_manager.h"
#include "ui/chat/chat_paint_view.h"
#include "ui/chat/message_layout.h"
#include <QHash>
#include <QLocale>
#include <QPushButton>
#include <QtConcurrent>

namespace {

constexpr int PAGE_SIZE = 1000;
constexpr int TYPING_PAUSE_MS = 500;

} // namespace

std::shared_ptr<SearchSession> SearchSession::get(const QString& input)
{
    static QHash<QString, std::weak_ptr<SearchSession>> sessions;
    auto session = sessions.value(input).lock();
    if (!session) {
        sessions.removeIf([](const auto& entry) { return entry.value().expired(); });
        sessions[input] = session = std::make_shared<SearchSession>();
    }
    return session;
}

HistoryView::HistoryView(const MessageQuery& query, QWidget* parent)
    : QueryView(query, TYPING_PAUSE_MS, parent)
{
    setObjectName("historyView");
    m_messageView->setStaticList(true);
    connect(m_messageView, &ChatPaintView::usernameClicked, this, [this](const QString& username) {
        setQuery(m_query.withModifier("from", username));
    });
    m_moreButton = addLink("historyMore", "Load older");
    connect(m_moreButton, &QPushButton::clicked, this, [this]() { startSearch(m_limit + PAGE_SIZE); });
    m_refreshButton = addLink("historyRefresh", "Refresh");
    connect(m_refreshButton, &QPushButton::clicked, this, [this]() { startSearch(qMax(m_limit, PAGE_SIZE)); });

    m_refreshTimer.setSingleShot(true);
    m_refreshTimer.setInterval(300);
    connect(&m_refreshTimer, &QTimer::timeout, this, [this]() { refreshMessages(); });
    connect(&m_watcher, &QFutureWatcherBase::finished, this, &HistoryView::onSearchFinished);

    const auto refreshLater = [this]() { if (!m_result.entries.isEmpty()) m_refreshTimer.start(); };
    connect(EmoteCache::instance(), &EmoteCache::globalEmotesLoaded, this, refreshLater);
    connect(EmoteCache::instance(), &EmoteCache::channelEmotesLoaded, this, refreshLater);
    connect(BadgeCache::instance(), &BadgeCache::globalBadgesLoaded, this, refreshLater);
    connect(BadgeCache::instance(), &BadgeCache::channelBadgesLoaded, this, refreshLater);

    if (const auto session = SearchSession::get(m_query.input); session->searchedAt.isValid()) {
        m_result = session->result;
        m_searchedAt = session->searchedAt;
        m_limit = session->limit;
        showResult();
    } else {
        startSearch(PAGE_SIZE);
    }
}

HistoryView::~HistoryView()
{
    if (m_cancelled) *m_cancelled = true;
}

void HistoryView::run()
{
    m_messageView->scrollToBottom();
    startSearch(PAGE_SIZE);
}

void HistoryView::startSearch(int limit)
{
    if (m_cancelled) *m_cancelled = true;
    m_cancelled = std::make_shared<std::atomic_bool>(false);
    if (m_query.isBlank() || !m_query.invalidDate().isEmpty()) {
        m_watcher.setFuture({});
        m_result = {};
        m_searchedAt = {};
        showResult();
        return;
    }

    auto* settings = SettingsManager::instance();
    LogSearchRequest request;
    request.query = m_query;
    request.chatLogPath = settings->chatLogPath();
    request.rawLogPath = settings->rawLogPath();
    request.limit = limit;
    request.kickBadges = kickSubscriberBadges();
    m_limit = limit;
    m_watcher.setFuture(QtConcurrent::run([request, cancelled = m_cancelled]() {
        return searchChatLogs(request, *cancelled);
    }));
    updateStatus();
}

void HistoryView::onSearchFinished()
{
    if (m_watcher.future().resultCount() == 0) return;
    m_result = m_watcher.result();
    m_searchedAt = QDateTime::currentDateTime();
    const auto session = SearchSession::get(m_query.input);
    session->result = m_result;
    session->searchedAt = m_searchedAt;
    session->limit = m_limit;
    showResult();
}

void HistoryView::showResult()
{
    loadChannelAssets();
    refreshMessages();
    updateStatus();
}

// Loads the emotes and badges of the channels that were found, unless they already are
void HistoryView::loadChannelAssets()
{
    QSet<QString> channelIds, channelNames;
    for (const auto& entry : m_result.entries) {
        if (!entry.fromRawLog || entry.channel.platform != PlatformType::Twitch) continue;
        channelIds.insert(entry.message.channelId());
        channelNames.insert(entry.channel.name);
    }
    channelIds.remove(QString());
    for (const auto& id : channelIds) EmoteCache::instance()->loadChannelEmotes(id, PlatformType::Twitch);
    if (!channelNames.isEmpty()) BadgeCache::instance()->loadGlobalBadges();
    for (const auto& name : channelNames) BadgeCache::instance()->loadChannelBadges(name);
}

QString HistoryView::rowLabel(const LogEntry& entry) const
{
    const QString time = MessageLayout::timeLabel(entry.message.timestamp(), true);
    return isOneChannel() ? time : time + "  " + entry.channel.name;
}

void HistoryView::updateStatus()
{
    const bool searching = m_watcher.isRunning();
    const auto count = m_result.entries.size();
    const auto plainCount = std::count_if(m_result.entries.begin(), m_result.entries.end(),
                                          [](const LogEntry& entry) { return !entry.fromRawLog; });
    const QLocale locale;

    QStringList status;
    if (searching) {
        status.append("Searching...");
    } else if (count > 0) {
        status.append(m_result.limited ? QString("Newest %1 messages").arg(locale.toString(count))
                      : QString("%1 %2").arg(locale.toString(count), count == 1 ? "message" : "messages"));
        if (plainCount == count) status.append("text log only, no emotes");
        else if (plainCount > 0) status.append(QString("%1 from the text log, no emotes").arg(locale.toString(plainCount)));
    }
    showStatus(status);
    m_moreButton->setVisible(!searching && m_result.limited);
    m_refreshButton->setVisible(!searching && !m_query.isBlank());
    m_refreshButton->setToolTip(m_searchedAt.isValid() ? "Last searched " + MessageLayout::timeLabel(m_searchedAt, true) : QString());

    auto* settings = SettingsManager::instance();
    QString emptyText = searching ? "Searching..." : "No messages found.";
    if (m_query.isBlank()) {
        emptyText = settings->enableChatLogging() || settings->enableRawLogging()
            ? "Type a word, or click the search bar to pick a modifier."
            : "Chat logging is off, so no new messages are saved. You can turn it on in the settings.";
    } else if (const QString date = m_query.invalidDate(); !date.isEmpty()) {
        emptyText = QString("\"%1\" is not a date. Try today, 7d, 2026-03 or 2026-03-01.").arg(date);
    }
    showMessages(count > 0, emptyText);
}
