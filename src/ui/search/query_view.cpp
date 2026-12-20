#include "query_view.h"
#include "search_bar.h"
#include "search_style.h"
#include "database/database.h"
#include "services/badge_cache.h"
#include "services/chat_tab_manager.h"
#include "services/log_context.h"
#include "services/message_fragments.h"
#include "services/settings_manager.h"
#include "ui/chat/chat_paint_view.h"
#include "ui/chat_window.h"
#include <QCursor>
#include <QDropEvent>
#include <QJsonDocument>
#include <QLabel>
#include <QPushButton>
#include <QSqlQuery>
#include <QToolTip>
#include <QVBoxLayout>
#include <algorithm>

namespace {

constexpr int CONTEXT_SIZE = 10;  // Messages on each side

qsizetype indexOf(const QList<LogEntry>& entries, const QString& messageId)
{
    const auto it = std::find_if(entries.begin(), entries.end(), [&](const LogEntry& entry) {
        return entry.message.id() == messageId;
    });
    return it == entries.end() ? -1 : it - entries.begin();
}

} // namespace

QueryView::QueryView(const MessageQuery& query, int typingPauseMs, QWidget* parent)
    : PaneView(parent)
    , m_query(query)
{
    setupUi();
    m_applyTimer.setSingleShot(true);
    m_applyTimer.setInterval(typingPauseMs);
    connect(&m_applyTimer, &QTimer::timeout, this, [this]() {
        if (!m_searchBar->isTypingModifier()) applyInput();
    });
    if (m_query.isBlank()) QTimer::singleShot(0, m_searchBar, [bar = m_searchBar]() { bar->setFocus(); });
}

void QueryView::setupUi()
{
    setStyleSheet(COMPACT_CONTROLS_STYLE);
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    auto* top = new QWidget(this);
    top->setObjectName("queryTop");
    top->setStyleSheet("#queryTop { background-color: #1f1f23; border-bottom: 1px solid #2f2f35; }");
    auto* topLayout = new QVBoxLayout(top);
    topLayout->setContentsMargins(10, 10, 10, 8);
    topLayout->setSpacing(6);
    m_searchBar = new SearchBar(m_query, this);
    m_searchBar->setObjectName("searchBar");
    topLayout->addWidget(m_searchBar);
    m_statusRow = new QHBoxLayout();
    m_statusRow->setSpacing(4);
    m_statusLabel = new QLabel(top);
    m_statusLabel->setObjectName("queryStatus");
    m_statusLabel->setWordWrap(true);
    m_statusRow->addWidget(m_statusLabel, 1);
    topLayout->addLayout(m_statusRow);
    layout->addWidget(top);

    m_emptyLabel = new QLabel(this);
    m_emptyLabel->setObjectName("queryEmpty");
    m_emptyLabel->setAlignment(Qt::AlignCenter);
    m_emptyLabel->setWordWrap(true);
    m_emptyLabel->setMargin(24);
    m_emptyLabel->setStyleSheet("background-color: #18181b; color: #888888; font-size: 14px;");
    layout->addWidget(m_emptyLabel, 1);
    m_messageView = new ChatPaintView(this);
    layout->addWidget(m_messageView, 1);

    connect(m_searchBar, &QLineEdit::textChanged, &m_applyTimer, qOverload<>(&QTimer::start));
    connect(m_searchBar, &SearchBar::searchRequested, this, &QueryView::applyInput);
    connect(m_messageView, &ChatPaintView::dropReceived, this, &QueryView::dropReceived);
    m_messageView->enableContextButton();
    connect(m_messageView, &ChatPaintView::contextClicked, this, &QueryView::toggleContext);
}

QWidget* QueryView::hostWindow(QWidget* widget)
{
    QWidget* window = widget->window();
    return window->parentWidget() ? window->parentWidget()->window() : window;
}

void QueryView::open(QWidget* origin, const MessageQuery& query)
{
    if (auto* window = qobject_cast<ChatWindow*>(hostWindow(origin))) window->openView(query.view(), {});
    else ChatTabManager::instance()->openView(query.view());
}

void QueryView::setQuery(const MessageQuery& query)
{
    m_searchBar->setText(query.input);
    applyInput();
}

void QueryView::setDropsEnabled(bool enabled) { m_messageView->setAcceptDrops(enabled); }

void QueryView::applyInput()
{
    m_applyTimer.stop();
    const MessageQuery query(m_searchBar->text(), m_query.kind);
    if (query.input == m_query.input) return;

    m_query = query;
    m_expanded.clear();
    run();
    emit keyChanged(query.view());
}

void QueryView::refreshMessages(const QString& keepId)
{
    auto rows = entries();
    QSet<QString> own;
    for (const auto& entry : std::as_const(rows)) own.insert(entry.message.id());
    m_expanded.removeIf([&](const auto& expanded) { return !own.contains(expanded.key()); });

    QSet<QString> expandedIds;
    QHash<QString, QString> channelIds;  // Kick's raw log doesn't have them
    for (auto it = m_expanded.constBegin(); it != m_expanded.constEnd(); ++it) {
        const auto index = indexOf(rows, it.key());
        const auto middle = indexOf(it.value(), it.key());
        for (const auto& entry : it.value()) channelIds.insert(entry.message.id(), rows[index].message.channelId());
        insertLogContext(rows, index, {it->mid(0, middle), it->mid(middle + 1)});
        expandedIds.insert(it.key());
    }

    QSet<QString> contextIds;
    QList<ChatMessage> messages;
    messages.reserve(rows.size());
    for (const auto& entry : std::as_const(rows)) {
        const QString id = entry.message.id();
        if (!own.contains(id)) contextIds.insert(id);
        messages.append(displayed(entry, channelIds.value(id)));
    }
    m_messageView->setContextRows(contextIds, expandedIds);
    m_messageView->refreshMessages(messages, keepId);
}

QString QueryView::ownerOf(const QString& messageId) const
{
    if (indexOf(entries(), messageId) >= 0) return messageId;
    for (auto it = m_expanded.constBegin(); it != m_expanded.constEnd(); ++it)
        if (indexOf(it.value(), messageId) >= 0) return it.key();
    return {};
}

void QueryView::toggleContext(const QString& messageId)
{
    if (m_expanded.remove(messageId)) {
        refreshMessages(messageId);
        return;
    }
    const QString owner = ownerOf(messageId);
    const auto all = entries();
    const auto ownerIndex = indexOf(all, owner);
    if (ownerIndex < 0) return;

    auto shown = m_expanded.value(owner, {all[ownerIndex]});
    const auto index = indexOf(shown, messageId);
    const auto oldSize = shown.size();
    insertLogContext(shown, index, findLogContext(shown[index], CONTEXT_SIZE, LogPaths::fromSettings(),
                                                  kickSubscriberBadges()));
    if (shown.size() == oldSize) {
        const auto* settings = SettingsManager::instance();
        const bool isLogging = settings->enableChatLogging() || settings->enableRawLogging();
        QToolTip::showText(QCursor::pos(), owner != messageId ? "There are no more messages here in the saved chat."
            : isLogging ? "The saved chat has no messages around this one."
                        : "This needs chat logging, which is off. You can turn it on in the settings.", this);
        return;
    }
    m_expanded.insert(owner, shown);
    refreshMessages(messageId);
}

ChatMessage QueryView::displayed(const LogEntry& entry, const QString& channelId) const
{
    ChatMessage message = entry.message;
    message.setContextLabel(rowLabel(entry));
    if (message.messageType() == MessageType::Speech) {
        message.setFragments({MessageFragment::createText(message.rawContent())});  // Words, never emotes
        return message;
    }
    if (message.fragments().empty())
        message.setFragments(parseMessageFragments(
            message, message.channelId().isEmpty() ? channelId : message.channelId(), entry.fromRawLog));

    // Badge images that weren't known yet when the line was parsed
    ChatUser user = message.user();
    QList<UserBadge> badges = user.badges();
    bool changed = false;
    for (auto& badge : badges) {
        if (!badge.imageUrl.isEmpty()) continue;
        badge.imageUrl = BadgeCache::instance()->getBadgeUrl(badge.id, entry.channel.name);
        changed |= !badge.imageUrl.isEmpty();
    }
    if (changed) {
        user.setBadges(badges);
        message.setUser(user);
    }
    return message;
}

// Kick's raw log names subscriber badges only by month, their images are per channel
KickBadges QueryView::kickSubscriberBadges()
{
    KickBadges badges;
    QSqlQuery query(Database::instance()->db());
    query.exec("SELECT channel_name, subscriber_badges FROM kick_channel_cache WHERE subscriber_badges IS NOT NULL");
    while (query.next()) {
        badges[query.value(0).toString().toLower()] = KickMessage::parseSubscriberBadges(
            QJsonDocument::fromJson(query.value(1).toByteArray()).array());
    }
    return badges;
}

bool QueryView::isOneChannel() const
{
    return m_query.channels.size() == 1 && !m_query.channels.first().contains('*');
}

QPushButton* QueryView::addLink(const QString& name, const QString& text)
{
    auto* button = new QPushButton(text, this);
    button->setObjectName(name);
    button->setProperty("link", true);
    button->setCursor(Qt::PointingHandCursor);
    m_statusRow->addWidget(button);
    return button;
}

void QueryView::showStatus(const QStringList& parts)
{
    m_statusLabel->setText(parts.join(QString::fromUtf8(" \u00B7 ")));
}

void QueryView::showMessages(bool hasMessages, const QString& emptyText)
{
    m_emptyLabel->setText(emptyText);
    m_emptyLabel->setVisible(!hasMessages);
    m_messageView->setVisible(hasMessages);
}
