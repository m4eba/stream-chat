#include "split_pane.h"
#include "services/chat_connection_manager.h"
#include "services/chat_tab_manager.h"
#include "services/channel_store.h"
#include "services/settings_manager.h"
#include "ui/search/filter_view.h"
#include "ui/search/filter_window.h"
#include "ui/search/history_view.h"
#include <QApplication>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QMimeData>
#include <QPainter>
#include <QDataStream>

// Use negative IDs for split panes to avoid collision with tab indices
// Base is -1000000, then subtract nodeId.data1() for uniqueness
static constexpr int SPLIT_PANE_ID_BASE = -1000000;

SplitPane::SplitPane(const QUuid& nodeId, const ConnectionKey& key,
                     const QString& channelName, PaneContentType contentType,
                     QWidget* parent)
    : QWidget(parent)
    , m_nodeId(nodeId)
    , m_connectionKey(key)
    , m_channelName(channelName)
    , m_contentType(contentType)
    , m_contentWidget(nullptr)
{
    fprintf(stderr, "[SplitPane] ctor: start nodeId=%s channel=%s contentType=%d\n",
            nodeId.toString().toUtf8().constData(), channelName.toUtf8().constData(),
            static_cast<int>(contentType));
    setAcceptDrops(true);

    m_layout = new QVBoxLayout(this);
    m_layout->setContentsMargins(0, 0, 0, 0);
    m_layout->setSpacing(0);

    // Create header
    fprintf(stderr, "[SplitPane] ctor: creating header\n");
    m_header = new SplitPaneHeader(nodeId, key, channelName, contentType, this);
    connect(m_header, &SplitPaneHeader::closeRequested, this, [this]() {
        emit closeRequested(m_nodeId);
    });
    connect(m_header, &SplitPaneHeader::playRequested, this, [this]() {
        emit playRequested(m_connectionKey, m_channelName);
    });
    connect(m_header, &SplitPaneHeader::dragStarted, this, [this]() {
        emit dragStarted(m_nodeId);
    });
    connect(m_header, &SplitPaneHeader::dragCompletedWithMove, this, &SplitPane::dragCompletedWithMove);
    m_layout->addWidget(m_header);

    // Create content widget based on type
    if (contentType == PaneContentType::Chat) {
        setupChatContent();
    } else if (contentType == PaneContentType::Query) {
        setupQueryContent();
        return;
    }
#ifdef HAVE_MULTIMEDIA
    else if (contentType == PaneContentType::Video) {
        setupVideoContent();
    }
#endif

    // Channels that aren't in the sidebar get their live status from the database
    if (!ChannelStore::instance()->channel({key.platform, key.channelId}))
        m_header->setLive(ChatTabManager::instance()->isChannelLive(key));
    fprintf(stderr, "[SplitPane] ctor: done\n");
}

void SplitPane::setupChatContent()
{
    auto* connMgr = ChatConnectionManager::instance();

    // Create chat widget with unique ID
    fprintf(stderr, "[SplitPane] ctor: creating ChatWidget with subscriberId=%d\n", subscriberId());
    ChatWidget* chatWidget = new ChatWidget(subscriberId(), this);
    m_contentWidget = chatWidget;
    fprintf(stderr, "[SplitPane] ctor: ChatWidget created\n");
    chatWidget->setChannelName(m_channelName);
    chatWidget->setChannelId(m_connectionKey.channelId);
    chatWidget->setAccountId(m_connectionKey.accountId);
    chatWidget->setPlatform(m_connectionKey.platform);
    chatWidget->setAnonymous(m_connectionKey.accountId == 0);
    m_layout->addWidget(chatWidget);

    // Subscribe to connection
    fprintf(stderr, "[SplitPane] ctor: subscribing to connection\n");
    connMgr->subscribe(subscriberId(), m_connectionKey, m_channelName);
    fprintf(stderr, "[SplitPane] ctor: subscribed\n");

    // Connect signals - use ChatTabManager's parsed messages (with emotes)
    connect(ChatTabManager::instance(), &ChatTabManager::messageReceived,
            this, &SplitPane::onMessageReceived);
    connect(connMgr, &ChatConnectionManager::eventReceived,
            this, &SplitPane::onEventReceived);
    connect(connMgr, &ChatConnectionManager::connectionStateChanged,
            this, &SplitPane::onConnectionStateChanged);
    connect(ChatTabManager::instance(), &ChatTabManager::channelInfoUpdated,
            this, [this](int /*dbId*/, const ConnectionKey& key, const QUrl& profileImageUrl, bool isLive, int viewerCount) {
                onChannelInfoUpdated(key, profileImageUrl, isLive, viewerCount);
            });

    // Connect to messagesUpdated for emote reload handling
    connect(ChatTabManager::instance(), &ChatTabManager::messagesUpdated,
            this, &SplitPane::onMessagesUpdated);

    // Connect chat widget signals — route through ChatTabManager for local echo
    connect(chatWidget, &ChatWidget::messageSent, this, [this](const QString& message) {
        ChatTabManager::instance()->sendMessage(m_connectionKey, message);
    });
    connect(chatWidget, &ChatWidget::replySent, this, [this](const QString& message, const QString& replyToId) {
        ChatTabManager::instance()->sendReply(m_connectionKey, message, replyToId);
    });

    // Forward drops from ChatWidget to SplitPane's handler
    // This way ChatPaintView shows its drop indicator
    connect(chatWidget, &ChatWidget::dropReceived, this, [this](QDropEvent* event, DropZone zone) {
        handleDropWithZone(event, zone);
    });

    connect(chatWidget, &ChatWidget::userClicked, this, [this](const QString& username, const QPoint& globalPos) {
        // The same query can go on to search the logs, so it has to be clear there as well
        auto* settings = SettingsManager::instance();
        const auto channel = channelModifierValue(LiveFilters::channel(m_connectionKey), LiveFilters::openChannels() +
            loggedChannels(settings->chatLogPath(), settings->rawLogPath()));
        FilterWindow::open(this, MessageQuery(MessageQuery::modifier("from", username) + " " +
                                              MessageQuery::modifier("in", channel), MessageQuery::Kind::Filter),
                           globalPos, m_connectionKey);
    });

    // Load existing messages from connection
    fprintf(stderr, "[SplitPane] ctor: loading existing messages\n");
    const auto& messages = connMgr->messages(m_connectionKey);
    fprintf(stderr, "[SplitPane] ctor: got %d messages\n", messages.size());
    chatWidget->refreshMessages(messages);

    // Set initial connection state
    const ChatConnection* conn = connMgr->getConnection(m_connectionKey);
    if (conn) {
        chatWidget->setConnectionState(conn->state);
        m_header->setConnectionState(conn->state);
    }
}

void SplitPane::setupQueryContent()
{
    const auto query = MessageQuery::fromKey(m_connectionKey);
    QueryView* view = nullptr;
    if (query.kind == MessageQuery::Kind::Filter) {
        auto* filterView = new FilterView(query, this);
        connect(filterView, &FilterView::userFilterRequested, this, [this](const MessageQuery& user, const QPoint& globalPos) {
            FilterWindow::open(this, user, globalPos);
        });
        view = filterView;
    } else {
        view = new HistoryView(query, this);
    }
    m_contentWidget = view;
    m_layout->addWidget(view);

    // The query is the pane's identity, so it has to follow every edit
    connect(view, &QueryView::queryChanged, this, [this](const MessageQuery& query) {
        m_connectionKey = query.toKey();
        m_channelName = query.shortTitle();
        m_header->setQuery(m_connectionKey, m_channelName);
        emit queryChanged(m_nodeId, m_connectionKey);
    });
    connect(view, &QueryView::dropReceived, this, &SplitPane::handleDropWithZone);
}

#ifdef HAVE_MULTIMEDIA
void SplitPane::setupVideoContent()
{
    fprintf(stderr, "[SplitPane] ctor: creating EmbeddedPlayerWidget\n");
    EmbeddedPlayerWidget* playerWidget = new EmbeddedPlayerWidget(m_connectionKey, m_channelName, this);
    m_contentWidget = playerWidget;
    m_layout->addWidget(playerWidget);

    // Connect close signal
    connect(playerWidget, &EmbeddedPlayerWidget::closeRequested, this, [this]() {
        emit closeRequested(m_nodeId);
    });

    // Forward drops from EmbeddedPlayerWidget to SplitPane's handler
    connect(playerWidget, &EmbeddedPlayerWidget::dropReceived, this, [this](QDropEvent* event, DropZone zone) {
        handleDropWithZone(event, zone);
    });

    // Video panes don't subscribe to chat - they just play video
    // Live status is updated via header
    connect(ChatTabManager::instance(), &ChatTabManager::channelInfoUpdated,
            this, [this](int /*dbId*/, const ConnectionKey& key, const QUrl& profileImageUrl, bool isLive, int viewerCount) {
                onChannelInfoUpdated(key, profileImageUrl, isLive, viewerCount);
            });

    fprintf(stderr, "[SplitPane] ctor: EmbeddedPlayerWidget created\n");
}
#endif

SplitPane::~SplitPane()
{
    // Only unsubscribe for chat panes (video panes don't subscribe to chat)
    if (m_contentType == PaneContentType::Chat) {
        ChatConnectionManager::instance()->unsubscribe(subscriberId(), m_connectionKey);
    }
}

ChatWidget* SplitPane::chatWidget() const
{
    if (m_contentType == PaneContentType::Chat) {
        return qobject_cast<ChatWidget*>(m_contentWidget);
    }
    return nullptr;
}

#ifdef HAVE_MULTIMEDIA
EmbeddedPlayerWidget* SplitPane::embeddedPlayerWidget() const
{
    if (m_contentType == PaneContentType::Video) {
        return qobject_cast<EmbeddedPlayerWidget*>(m_contentWidget);
    }
    return nullptr;
}
#endif

SplitPane* SplitPane::findVisibleChat(const ConnectionKey& key, QWidget* preferredWindow)
{
    auto windows = QApplication::topLevelWidgets();
    windows.prepend(preferredWindow);
    for (auto* window : windows) {
        for (auto* pane : window->findChildren<SplitPane*>())
            if (pane->isVisible() && pane->chatWidget() && pane->connectionKey() == key) return pane;
    }
    return nullptr;
}

int SplitPane::subscriberId() const
{
    // Use hash of UUID string to create a unique negative ID
    uint hash = qHash(m_nodeId.toString());
    return SPLIT_PANE_ID_BASE - static_cast<int>(hash & 0x7FFFFFFF);
}

void SplitPane::setHeaderVisible(bool visible)
{
    m_headerVisible = visible;
    m_header->setVisible(visible);
}

void SplitPane::setLive(bool live)
{
    m_header->setLive(live);
}

void SplitPane::onMessageReceived(const ConnectionKey& key, const ChatMessage& message)
{
    if (key == m_connectionKey && m_contentType == PaneContentType::Chat) {
        if (auto* chat = chatWidget()) {
            chat->addMessage(message);
        }
    }
}

void SplitPane::onEventReceived(const ConnectionKey& key, ChatEventPtr event)
{
    if (key == m_connectionKey && m_contentType == PaneContentType::Chat) {
        if (auto* chat = chatWidget()) {
            chat->handleEvent(event);
        }
    }
}

void SplitPane::onConnectionStateChanged(const ConnectionKey& key, ConnectionState state)
{
    if (key == m_connectionKey && m_contentType == PaneContentType::Chat) {
        if (auto* chat = chatWidget()) {
            chat->setConnectionState(state);
        }
        m_header->setConnectionState(state);
    }
}

void SplitPane::onChannelInfoUpdated(const ConnectionKey& key, const QUrl& profileImageUrl, bool isLive, int viewerCount)
{
    Q_UNUSED(profileImageUrl);
    Q_UNUSED(viewerCount);

    if (key == m_connectionKey) {
        m_header->setLive(isLive);
    }
}

DropZone SplitPane::detectDropZone(const QPoint& pos) const
{
    int w = width();
    int h = height();
    int edgeSize = qMin(w, h) / 4;

    if (pos.x() < edgeSize) return DropZone::Left;
    if (pos.x() > w - edgeSize) return DropZone::Right;
    if (pos.y() < edgeSize) return DropZone::Top;
    if (pos.y() > h - edgeSize) return DropZone::Bottom;

    return DropZone::Center;
}

bool SplitPane::extractDragData(const QMimeData* mimeData, ConnectionKey& key, QString& channelName,
                                 int& sourceTabDbId, QUuid& sourceNodeId, PaneContentType& contentType) const
{
    sourceTabDbId = -1;      // Default: not from a tab
    sourceNodeId = QUuid();  // Default: no source pane
    contentType = PaneContentType::Chat;  // Default content type

    // Check for video source (player drag)
    if (mimeData->hasFormat("application/x-streamchat-video")) {
        QByteArray data = mimeData->data("application/x-streamchat-video");
        QDataStream stream(&data, QIODevice::ReadOnly);

        int platform;
        stream >> platform >> key.channelId >> key.accountId >> channelName;
        key.platform = static_cast<PlatformType>(platform);

        // Read source window ID (for removal on drop)
        QString sourceWindowId;
        if (!stream.atEnd()) {
            stream >> sourceWindowId;
        }

        contentType = PaneContentType::Video;
        sourceTabDbId = -1;
        return true;
    }

    // Check for pane source (pane-to-pane drag)
    if (mimeData->hasFormat("application/x-streamchat-pane")) {
        QByteArray data = mimeData->data("application/x-streamchat-pane");
        QDataStream stream(&data, QIODevice::ReadOnly);

        int platform;
        stream >> platform >> key.channelId >> key.accountId >> channelName;
        key.platform = static_cast<PlatformType>(platform);

        // Try to read source nodeId (may not be present for sidebar drags)
        if (!stream.atEnd()) {
            stream >> sourceNodeId;
        }

        // Try to read content type (may not be present in older format)
        if (!stream.atEnd()) {
            int contentTypeInt;
            stream >> contentTypeInt;
            contentType = static_cast<PaneContentType>(contentTypeInt);
        }

        sourceTabDbId = -1;  // Not from a tab
        return true;
    }

    // Check for tab source (tab-to-split drag)
    if (mimeData->hasFormat("application/x-streamchat-channel")) {
        QByteArray data = mimeData->data("application/x-streamchat-channel");
        QDataStream stream(&data, QIODevice::ReadOnly);

        // FlowTabBar format: dbId << channelName << displayName << platform << channelId << accountId
        int dbId;
        QString name, displayName;
        int platform;
        QString streamChannelId;
        int streamAccountId = 0;
        stream >> dbId >> name >> displayName >> platform;

        // Read connection key fields if available (new format)
        if (!stream.atEnd()) {
            stream >> streamChannelId >> streamAccountId;
        }

        // Try to get full connection info from tab manager first
        ChatTabManager* manager = ChatTabManager::instance();
        const ChatTab* tab = manager->tab(dbId);
        if (tab) {
            // Tab found in manager - use its data
            sourceTabDbId = dbId;
            key = tab->primaryConnectionKey();

            // Get channel name from cache (more reliable than drag data)
            Channel channel = manager->getChannelForConnection(key);
            if (!channel.displayName().isEmpty()) {
                channelName = channel.displayName();
            } else if (!channel.name().isEmpty()) {
                channelName = channel.name();
            } else {
                channelName = displayName.isEmpty() ? name : displayName;
            }
        } else {
            // Tab not in manager (ChatWindow tabs) - use MIME data directly
            sourceTabDbId = -1;  // Not a ChatTabManager tab
            key.platform = static_cast<PlatformType>(platform);
            key.channelId = streamChannelId.isEmpty() ? name : streamChannelId;
            key.accountId = streamAccountId;
            channelName = displayName.isEmpty() ? name : displayName;
        }

        contentType = PaneContentType::Chat;  // Tabs are always chat
        return true;
    }

    return false;
}

void SplitPane::dragEnterEvent(QDragEnterEvent* event)
{
    fprintf(stderr, "[SplitPane] dragEnterEvent for %s\n", m_channelName.toUtf8().constData());

    // Quick check for acceptable MIME types before full extraction
    if (event->mimeData()->hasFormat("application/x-streamchat-pane") ||
        event->mimeData()->hasFormat("application/x-streamchat-channel") ||
        event->mimeData()->hasFormat("application/x-streamchat-video")) {

        ConnectionKey key;
        QString channelName;
        int sourceTabDbId;
        QUuid sourceNodeId;
        PaneContentType contentType;
        if (extractDragData(event->mimeData(), key, channelName, sourceTabDbId, sourceNodeId, contentType)) {
            fprintf(stderr, "[SplitPane] Accepting drag (contentType=%d)\n", static_cast<int>(contentType));
            event->acceptProposedAction();
            m_currentDropZone = detectDropZone(event->position().toPoint());
            update();
            return;
        }
    }

    fprintf(stderr, "[SplitPane] Rejecting drag - extract failed\n");
}

void SplitPane::dragMoveEvent(QDragMoveEvent* event)
{
    DropZone newZone = detectDropZone(event->position().toPoint());
    if (newZone != m_currentDropZone) {
        fprintf(stderr, "[SplitPane] dragMoveEvent zone changed to %d\n", static_cast<int>(newZone));
        m_currentDropZone = newZone;
        update();
    }
    event->acceptProposedAction();
}

void SplitPane::dragLeaveEvent(QDragLeaveEvent* event)
{
    Q_UNUSED(event);
    m_currentDropZone = DropZone::None;
    update();
}

void SplitPane::dropEvent(QDropEvent* event)
{
    fprintf(stderr, "[SplitPane] dropEvent received\n");
    DropZone zone = detectDropZone(event->position().toPoint());
    fprintf(stderr, "[SplitPane] dropEvent zone=%d\n", static_cast<int>(zone));
    handleDropWithZone(event, zone);
    fprintf(stderr, "[SplitPane] dropEvent done\n");
}

void SplitPane::handleDropWithZone(QDropEvent* event, DropZone zone)
{
    fprintf(stderr, "[SplitPane] handleDropWithZone zone=%d\n", static_cast<int>(zone));
    ConnectionKey key;
    QString channelName;
    int sourceTabDbId;
    QUuid sourceNodeId;
    PaneContentType contentType;
    if (!extractDragData(event->mimeData(), key, channelName, sourceTabDbId, sourceNodeId, contentType)) {
        fprintf(stderr, "[SplitPane] handleDropWithZone extractDragData failed\n");
        return;
    }
    contentType = contentTypeForKey(key, contentType);
    fprintf(stderr, "[SplitPane] handleDropWithZone extracted: %s (sourceTab=%d, sourceNode=%s, contentType=%d)\n",
            channelName.toUtf8().constData(), sourceTabDbId,
            sourceNodeId.isNull() ? "null" : sourceNodeId.toString().toUtf8().constData(),
            static_cast<int>(contentType));

    // Don't allow dropping on itself
    // Check by node ID (for pane drags) or by connection key (for tab/channel drags)
    bool isSelfDrop = false;
    if (!sourceNodeId.isNull() && sourceNodeId == m_nodeId) {
        isSelfDrop = true;
    } else if (sourceNodeId.isNull() && key == m_connectionKey && contentType == m_contentType) {
        // Tab drag onto its own pane - check connection key match
        isSelfDrop = true;
    }

    if (isSelfDrop) {
        fprintf(stderr, "[SplitPane] handleDropWithZone - ignoring drop on self\n");
        m_currentDropZone = DropZone::None;
        update();
        return;
    }

    m_currentDropZone = DropZone::None;
    update();

    if (zone == DropZone::Center) {
        // Center drop: replace this pane with source's primary connection
        fprintf(stderr, "[SplitPane] emitting replaceRequested\n");
        emit replaceRequested(m_nodeId, key, channelName, sourceNodeId, contentType);
    } else {
        SplitDirection dir = (zone == DropZone::Left || zone == DropZone::Right)
            ? SplitDirection::Horizontal : SplitDirection::Vertical;
        bool insertFirst = (zone == DropZone::Left || zone == DropZone::Top);

        if (sourceTabDbId >= 0) {
            // Source is a tab - merge its entire split tree
            fprintf(stderr, "[SplitPane] emitting tabMergeRequested sourceTab=%d dir=%d insertFirst=%d\n",
                    sourceTabDbId, static_cast<int>(dir), insertFirst);
            emit tabMergeRequested(m_nodeId, sourceTabDbId, dir, insertFirst);
        } else {
            // Source is a single channel - create new leaf
            fprintf(stderr, "[SplitPane] emitting splitRequested dir=%d insertFirst=%d sourceNode=%s contentType=%d\n",
                    static_cast<int>(dir), insertFirst,
                    sourceNodeId.isNull() ? "null" : sourceNodeId.toString().toUtf8().constData(),
                    static_cast<int>(contentType));
            emit splitRequested(m_nodeId, dir, key, channelName, insertFirst, sourceNodeId, contentType);
        }
    }
    fprintf(stderr, "[SplitPane] handleDropWithZone done, accepting\n");

    event->acceptProposedAction();
}

void SplitPane::onMessagesUpdated(const ConnectionKey& key)
{
    if (key == m_connectionKey && m_contentType == PaneContentType::Chat) {
        if (auto* chat = chatWidget()) {
            const auto& messages = ChatConnectionManager::instance()->messages(key);
            chat->refreshMessages(messages);
        }
    }
}

void SplitPane::paintEvent(QPaintEvent* event)
{
    QWidget::paintEvent(event);

    if (m_currentDropZone == DropZone::None) {
        return;
    }

    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);

    int w = width();
    int h = height();
    QRect zoneRect;

    switch (m_currentDropZone) {
        case DropZone::Left:
            zoneRect = QRect(0, 0, w / 2, h);
            break;
        case DropZone::Right:
            zoneRect = QRect(w / 2, 0, w / 2, h);
            break;
        case DropZone::Top:
            zoneRect = QRect(0, 0, w, h / 2);
            break;
        case DropZone::Bottom:
            zoneRect = QRect(0, h / 2, w, h / 2);
            break;
        case DropZone::Center:
            zoneRect = rect();
            break;
        default:
            return;
    }

    QColor highlightColor(100, 149, 237, 120);
    painter.fillRect(zoneRect, highlightColor);
    painter.setPen(QPen(QColor(100, 149, 237), 2));
    painter.drawRect(zoneRect.adjusted(1, 1, -1, -1));
}
