#include "split_pane.h"
#include "services/chat_connection_manager.h"
#include "services/chat_tab_manager.h"
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QMimeData>
#include <QPainter>
#include <QDataStream>

// Use negative IDs for split panes to avoid collision with tab indices
// Base is -1000000, then subtract nodeId.data1() for uniqueness
static constexpr int SPLIT_PANE_ID_BASE = -1000000;

SplitPane::SplitPane(const QUuid& nodeId, const ConnectionKey& key,
                     const QString& channelName, QWidget* parent)
    : QWidget(parent)
    , m_nodeId(nodeId)
    , m_connectionKey(key)
    , m_channelName(channelName)
{
    fprintf(stderr, "[SplitPane] ctor: start nodeId=%s channel=%s\n",
            nodeId.toString().toUtf8().constData(), channelName.toUtf8().constData());
    setAcceptDrops(true);

    m_layout = new QVBoxLayout(this);
    m_layout->setContentsMargins(0, 0, 0, 0);
    m_layout->setSpacing(0);

    // Create header
    fprintf(stderr, "[SplitPane] ctor: creating header\n");
    m_header = new SplitPaneHeader(nodeId, key, channelName, this);
    connect(m_header, &SplitPaneHeader::closeRequested, this, [this]() {
        emit closeRequested(m_nodeId);
    });
    connect(m_header, &SplitPaneHeader::playRequested, this, [this]() {
        emit playRequested(m_connectionKey, m_channelName);
    });
    connect(m_header, &SplitPaneHeader::dragStarted, this, [this]() {
        emit dragStarted(m_nodeId);
    });
    m_layout->addWidget(m_header);

    // Create chat widget with unique ID
    fprintf(stderr, "[SplitPane] ctor: creating ChatWidget with subscriberId=%d\n", subscriberId());
    m_chatWidget = new ChatWidget(subscriberId(), this);
    fprintf(stderr, "[SplitPane] ctor: ChatWidget created\n");
    m_chatWidget->setChannelName(channelName);
    m_chatWidget->setChannelId(key.channelId);
    m_chatWidget->setAccountId(key.accountId);
    m_chatWidget->setPlatform(key.platform);
    m_chatWidget->setAnonymous(key.accountId == 0);
    m_layout->addWidget(m_chatWidget);

    // Subscribe to connection
    fprintf(stderr, "[SplitPane] ctor: subscribing to connection\n");
    auto* connMgr = ChatConnectionManager::instance();
    connMgr->subscribe(subscriberId(), key, channelName);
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
    connect(m_chatWidget, &ChatWidget::messageSent, this, [this](const QString& message) {
        ChatTabManager::instance()->sendMessage(m_connectionKey, message);
    });
    connect(m_chatWidget, &ChatWidget::replySent, this, [this](const QString& message, const QString& replyToId) {
        ChatTabManager::instance()->sendReply(m_connectionKey, message, replyToId);
    });

    // Forward drops from ChatWidget to SplitPane's handler
    // This way ChatPaintView shows its drop indicator
    connect(m_chatWidget, &ChatWidget::dropReceived, this, [this](QDropEvent* event, DropZone zone) {
        handleDropWithZone(event, zone);
    });

    // Load existing messages from connection
    fprintf(stderr, "[SplitPane] ctor: loading existing messages\n");
    const auto& messages = connMgr->messages(key);
    fprintf(stderr, "[SplitPane] ctor: got %d messages\n", messages.size());
    m_chatWidget->refreshMessages(messages);

    // Set initial connection state and live status
    const ChatConnection* conn = connMgr->getConnection(key);
    if (conn) {
        m_chatWidget->setConnectionState(conn->state);
        m_header->setConnectionState(conn->state);
    }
    bool isLive = ChatTabManager::instance()->isChannelLive(key);
    m_header->setLive(isLive);
    fprintf(stderr, "[SplitPane] ctor: done\n");
}

SplitPane::~SplitPane()
{
    ChatConnectionManager::instance()->unsubscribe(subscriberId(), m_connectionKey);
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
    if (key == m_connectionKey) {
        m_chatWidget->addMessage(message);
    }
}

void SplitPane::onEventReceived(const ConnectionKey& key, ChatEventPtr event)
{
    if (key == m_connectionKey) {
        m_chatWidget->handleEvent(event);
    }
}

void SplitPane::onConnectionStateChanged(const ConnectionKey& key, ConnectionState state)
{
    if (key == m_connectionKey) {
        m_chatWidget->setConnectionState(state);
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

    // Edge zones: 20% for left/right, 25% for top/bottom
    int edgeX = w / 5;
    int edgeY = h / 4;

    if (pos.x() < edgeX) return DropZone::Left;
    if (pos.x() > w - edgeX) return DropZone::Right;
    if (pos.y() < edgeY) return DropZone::Top;
    if (pos.y() > h - edgeY) return DropZone::Bottom;

    return DropZone::Center;
}

bool SplitPane::extractDragData(const QMimeData* mimeData, ConnectionKey& key, QString& channelName,
                                 int& sourceTabDbId, QUuid& sourceNodeId) const
{
    sourceTabDbId = -1;      // Default: not from a tab
    sourceNodeId = QUuid();  // Default: no source pane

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

        sourceTabDbId = -1;  // Not from a tab
        return true;
    }

    // Check for tab source (tab-to-split drag)
    if (mimeData->hasFormat("application/x-streamchat-channel")) {
        QByteArray data = mimeData->data("application/x-streamchat-channel");
        QDataStream stream(&data, QIODevice::ReadOnly);

        // FlowTabBar format: dbId << channelName << displayName << platform
        int dbId;
        QString name, displayName;
        int platform;
        stream >> dbId >> name >> displayName >> platform;

        // Get full connection info from tab manager
        ChatTabManager* manager = ChatTabManager::instance();
        const ChatTab* tab = manager->tab(dbId);
        if (!tab) {
            return false;
        }

        // Set source tab dbId for potential merge
        sourceTabDbId = dbId;
        key = tab->primaryConnectionKey();

        // Get channel name from cache (more reliable than drag data)
        Channel channel = manager->getChannelForConnection(key);
        if (!channel.displayName().isEmpty()) {
            channelName = channel.displayName();
        } else if (!channel.name().isEmpty()) {
            channelName = channel.name();
        } else {
            // Fallback to drag data
            channelName = displayName.isEmpty() ? name : displayName;
        }

        return true;
    }

    return false;
}

void SplitPane::dragEnterEvent(QDragEnterEvent* event)
{
    fprintf(stderr, "[SplitPane] dragEnterEvent for %s\n", m_channelName.toUtf8().constData());

    // Quick check for acceptable MIME types before full extraction
    if (event->mimeData()->hasFormat("application/x-streamchat-pane") ||
        event->mimeData()->hasFormat("application/x-streamchat-channel")) {

        ConnectionKey key;
        QString channelName;
        int sourceTabDbId;
        QUuid sourceNodeId;
        if (extractDragData(event->mimeData(), key, channelName, sourceTabDbId, sourceNodeId)) {
            fprintf(stderr, "[SplitPane] Accepting drag\n");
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
    if (!extractDragData(event->mimeData(), key, channelName, sourceTabDbId, sourceNodeId)) {
        fprintf(stderr, "[SplitPane] handleDropWithZone extractDragData failed\n");
        return;
    }
    fprintf(stderr, "[SplitPane] handleDropWithZone extracted: %s (sourceTab=%d, sourceNode=%s)\n",
            channelName.toUtf8().constData(), sourceTabDbId,
            sourceNodeId.isNull() ? "null" : sourceNodeId.toString().toUtf8().constData());

    m_currentDropZone = DropZone::None;
    update();

    if (zone == DropZone::Center) {
        // Center drop: replace this pane with source's primary connection
        fprintf(stderr, "[SplitPane] emitting replaceRequested\n");
        emit replaceRequested(m_nodeId, key, channelName, sourceNodeId);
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
            fprintf(stderr, "[SplitPane] emitting splitRequested dir=%d insertFirst=%d sourceNode=%s\n",
                    static_cast<int>(dir), insertFirst,
                    sourceNodeId.isNull() ? "null" : sourceNodeId.toString().toUtf8().constData());
            emit splitRequested(m_nodeId, dir, key, channelName, insertFirst, sourceNodeId);
        }
    }
    fprintf(stderr, "[SplitPane] handleDropWithZone done, accepting\n");

    event->acceptProposedAction();
}

void SplitPane::onMessagesUpdated(const ConnectionKey& key)
{
    if (key == m_connectionKey) {
        const auto& messages = ChatConnectionManager::instance()->messages(key);
        m_chatWidget->refreshMessages(messages);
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

    QColor highlightColor(100, 149, 237, 128); // Cornflower blue, semi-transparent
    QPen pen(highlightColor.darker(120), 3);
    QBrush brush(highlightColor);

    QRect zoneRect;
    int w = width();
    int h = height();
    int edgeX = w / 5;
    int edgeY = h / 4;

    switch (m_currentDropZone) {
        case DropZone::Left:
            zoneRect = QRect(0, 0, edgeX, h);
            break;
        case DropZone::Right:
            zoneRect = QRect(w - edgeX, 0, edgeX, h);
            break;
        case DropZone::Top:
            zoneRect = QRect(0, 0, w, edgeY);
            break;
        case DropZone::Bottom:
            zoneRect = QRect(0, h - edgeY, w, edgeY);
            break;
        case DropZone::Center:
            zoneRect = rect().adjusted(edgeX, edgeY, -edgeX, -edgeY);
            break;
        default:
            return;
    }

    painter.setPen(pen);
    painter.setBrush(brush);
    painter.drawRect(zoneRect);
}
