#include "chat_window.h"
#include "chat/find_bar.h"
#include "services/chat_tab_manager.h"
#include "services/account_manager.h"
#include "services/settings_manager.h"
#include "core/models/channel.h"
#ifdef HAVE_MULTIMEDIA
#include "player/stream_player_window.h"
#endif
#include <QCloseEvent>
#include <QMessageBox>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QMimeData>
#include <QDataStream>
#include <QSettings>
#include <QLoggingCategory>
#include <QShortcut>

Q_LOGGING_CATEGORY(lcChatWindow, "ui.chatwindow")

// Base ID for ChatWindow subscriber IDs (negative, distinct from MainWindow tabs)
static constexpr int CHAT_WINDOW_SUBSCRIBER_BASE = -2000000;

ChatWindow::ChatWindow(const QString& windowId, QWidget* parent)
    : QMainWindow(parent)
    , m_windowId(windowId.isEmpty() ? QUuid::createUuid().toString(QUuid::WithoutBraces) : windowId)
{
    setWindowTitle("Stream Chat");
    setMinimumSize(400, 300);
    setAcceptDrops(true);

    setupUi();
    setupConnections();
    loadWindowGeometry();
}

ChatWindow::~ChatWindow()
{
    ChatConnectionManager::instance()->disconnect(this);
    ChatTabManager::instance()->disconnect(this);
    // Disconnect signals FROM child widgets TO this object first
    // disconnect() alone only disconnects signals where 'this' is the sender
    if (m_tabChatWidget) {
        m_tabChatWidget->disconnect(this);
        if (m_tabChatWidget->splitContainer()) {
            m_tabChatWidget->splitContainer()->disconnect(this);
        }
    }

    // Disconnect signals where 'this' is the sender
    disconnect();

    // Unsubscribe from all chat connections
    auto* connMgr = ChatConnectionManager::instance();
    for (int i = 0; i < m_tabs.size(); ++i) {
        connMgr->unsubscribe(subscriberIdForTab(i), m_tabs[i].key);
    }

    // Explicitly delete TabChatWidget before base class destructor runs
    // This prevents signals from being emitted during QMainWindow's child cleanup
    delete m_tabChatWidget;
    m_tabChatWidget = nullptr;
}

void ChatWindow::setupUi()
{
    m_tabChatWidget = new TabChatWidget(m_windowId, false, this);
    setCentralWidget(m_tabChatWidget);
}

void ChatWindow::setupConnections()
{
    // TabChatWidget signals
    connect(m_tabChatWidget, &TabChatWidget::tabCloseRequested, this, &ChatWindow::onTabCloseRequested);
    connect(m_tabChatWidget, &TabChatWidget::currentTabChanged, this, &ChatWindow::onCurrentTabChanged);
    connect(m_tabChatWidget, &TabChatWidget::tabCreatedFromDrop, this, &ChatWindow::onTabCreatedFromDrop);
    connect(m_tabChatWidget, &TabChatWidget::tabDroppedFromOtherWindow, this, &ChatWindow::onTabDroppedFromOtherWindow);
    connect(m_tabChatWidget, &TabChatWidget::lastPaneClosed, this, &ChatWindow::onLastPaneClosed);

    // Tab drag completed with move - remove the source tab
    connect(m_tabChatWidget, &TabChatWidget::tabDragCompletedWithMove, this, [this](int tabId) {
        qDebug() << "[ChatWindow] tabDragCompletedWithMove: removing tab" << tabId;
        onTabCloseRequested(tabId);
    });

    // Tab reordering (signal is actually tabId, newPosition despite parameter names)
    connect(m_tabChatWidget, &TabChatWidget::tabMoved, this, [this](int tabId, int newPosition) {
        // Find the tab in our list and move it
        int fromIndex = -1;
        for (int i = 0; i < m_tabs.size(); ++i) {
            if (m_tabs[i].id == tabId) {
                fromIndex = i;
                break;
            }
        }
        if (fromIndex >= 0 && newPosition >= 0 && newPosition < m_tabs.size() && fromIndex != newPosition) {
            m_tabs.move(fromIndex, newPosition);
        }
    });

    // Keep the split tree up to date
    connect(m_tabChatWidget, &TabChatWidget::splitStructureChanged, this, &ChatWindow::onSplitTreeChanged);
    connect(m_tabChatWidget, &TabChatWidget::splitLayoutChanged, this, &ChatWindow::onSplitTreeChanged);

    FindBar::addShortcut(this);
    auto* searchShortcut = new QShortcut(QKeySequence("Ctrl+Shift+S"), this);
    connect(searchShortcut, &QShortcut::activated, this, [this]() { openQuery({}); });
    auto* filterShortcut = new QShortcut(QKeySequence("Ctrl+Shift+F"), this);
    connect(filterShortcut, &QShortcut::activated, this, [this]() {
        openQuery(MessageQuery({}, MessageQuery::Kind::Filter));
    });

    // Connection state changes
    connect(ChatConnectionManager::instance(), &ChatConnectionManager::connectionStateChanged,
            this, &ChatWindow::onConnectionStateChanged);

    // Note: Live status updates are handled by TabChatWidget

#ifdef HAVE_MULTIMEDIA
    // Play button in pane header
    connect(m_tabChatWidget->splitContainer(), &SplitContainer::openInPlayerRequested,
            this, [this](const ConnectionKey& key, const QString& channelName) {
        Q_UNUSED(channelName)
        Channel channel = ChatTabManager::instance()->getChannelForConnection(key);
        if (channel.platform() != PlatformType::Twitch && channel.platform() != PlatformType::Kick) {
            QMessageBox::information(this, "Video Player",
                "Video player is currently only supported for Twitch and Kick channels.");
            return;
        }
        StreamPlayerManager::instance()->openPlayer(channel, channel.platform());
    });
#endif
}

void ChatWindow::openChannel(const ConnectionKey& key, const QString& channelName)
{
    // Check if there's an existing tab in ChatTabManager with this connection key
    // This preserves split trees (including video panes) across restarts
    QList<int> existingTabIds = ChatTabManager::instance()->findTabsByConnectionKey(key);
    addTab(key, channelName, existingTabIds.isEmpty() ? -1 : existingTabIds.first());
}

void ChatWindow::addTab(const ConnectionKey& key, const QString& channelName, int dbTabId)
{
    // Create new local tab
    LocalTab tab;
    tab.id = m_nextTabId++;
    tab.key = key;
    tab.channelName = channelName;
    // Store database tab ID for split tree lookup. Equal searches are still separate tabs, so
    // editing this one must not change the other.
    tab.dbTabId = key.isQuery() ? -1 : dbTabId;

    m_tabs.append(tab);

    // Create channel object for tab bar
    const Channel channel = key.isQuery() ? ChatTabManager::instance()->getChannelForConnection(key)
        : Channel(key.channelId, channelName, channelName, key.platform);

    // Add to UI
    m_tabChatWidget->addTab(tab.id, channel);

    // Set the ConnectionKey for cross-window drag/drop
    m_tabChatWidget->tabBar()->setTabConnectionKey(tab.id, key);

    // Subscribe to connection
    int subscriberId = subscriberIdForTab(m_tabs.size() - 1);
    ChatConnectionManager::instance()->subscribe(subscriberId, key, channelName);

    // Cache channel info for SplitContainer to look up
    ChatTabManager::instance()->cacheChannelForConnection(key, channelName);

    // Get or create split tree
    SplitTree tree;
    if (dbTabId >= 0) {
        // Use existing split tree from ChatTabManager (preserves video panes)
        const ChatTab* existingTab = ChatTabManager::instance()->tab(dbTabId);
        if (existingTab && existingTab->splitTree.hasRoot()) {
            tree = existingTab->splitTree;
        }
    }

    if (!tree.hasRoot()) {
        // Create a new split tree with a single pane for this channel
        QUuid leafId = tree.createLeaf(key);
        tree.setRootId(leafId);
    }
    m_splitTrees[tab.id] = tree;
    m_tabChatWidget->setTabSplitTree(tab.id, tree);

    // Set as active
    m_tabChatWidget->setCurrentTab(tab.id);

    // Load the split tree
    m_tabChatWidget->splitContainer()->loadSplitTree(tree);

    m_activeTabId = tab.id;
}

void ChatWindow::openQuery(const MessageQuery& query)
{
    const ConnectionKey key = query.toKey();
    for (const auto& tab : m_tabs) {
        if (tab.key == key) {
            m_tabChatWidget->setCurrentTab(tab.id);
            return;
        }
    }
    addTab(key, query.shortTitle(), -1);  // Only the query, not what is next to it in the main window
}

bool ChatWindow::activateTabWith(const ConnectionKey& key)
{
    for (const auto& tab : m_tabs) {
        const SplitTree tree = m_splitTrees.value(tab.id);
        for (const QUuid& leafId : tree.allLeaves()) {
            const SplitNodeData* leaf = tree.node(leafId);
            if (leaf->connectionKey != key || leaf->contentType != PaneContentType::Chat) continue;
            m_tabChatWidget->setCurrentTab(tab.id);
            return true;
        }
    }
    return false;
}

void ChatWindow::onSplitTreeChanged()
{
    if (m_activeTabId < 0) return;
    const SplitTree tree = m_tabChatWidget->splitContainer()->splitTree();
    m_splitTrees[m_activeTabId] = tree;
    m_tabChatWidget->setTabSplitTree(m_activeTabId, tree);

    for (int i = 0; i < m_tabs.size(); ++i) {
        LocalTab& tab = m_tabs[i];
        if (tab.id != m_activeTabId) continue;

        // Also sync to ChatTabManager database if we have a database tab ID
        if (tab.dbTabId >= 0) ChatTabManager::instance()->setSplitTree(tab.dbTabId, tree);

        // An edited search, or a search that was replaced by a chat or the other way round
        const ConnectionKey key = m_tabChatWidget->tabBar()->connectionKeyForTab(tab.id);
        if (key != tab.key && !key.channelId.isEmpty() && (key.isQuery() || tab.key.isQuery())) {
            const Channel channel = ChatTabManager::instance()->getChannelForConnection(key);
            auto* connections = ChatConnectionManager::instance();
            connections->subscribe(subscriberIdForTab(i), key, channel.name());
            connections->unsubscribe(subscriberIdForTab(i), tab.key);
            tab.key = key;
            tab.channelName = channel.displayName();
            m_tabChatWidget->updateTab(tab.id, channel);
        }
        break;
    }
}

void ChatWindow::onTabCloseRequested(int tabId)
{
    // Find and remove the tab
    for (int i = 0; i < m_tabs.size(); ++i) {
        if (m_tabs[i].id == tabId) {
            // Unsubscribe from connection
            ChatConnectionManager::instance()->unsubscribe(subscriberIdForTab(i), m_tabs[i].key);

            // Remove from list
            m_tabs.removeAt(i);

            // Remove split tree
            m_splitTrees.remove(tabId);

            // Remove from UI
            m_tabChatWidget->removeTab(tabId);

            // If no tabs left, close the window
            if (m_tabs.isEmpty()) {
                close();
            }

            break;
        }
    }
}

void ChatWindow::onCurrentTabChanged(int tabId)
{
    m_activeTabId = tabId;

    // Load the split tree for this tab
    if (m_splitTrees.contains(tabId)) {
        m_tabChatWidget->splitContainer()->loadSplitTree(m_splitTrees[tabId]);
    }
}

void ChatWindow::onTabCreatedFromDrop(const ConnectionKey& key, const QString& channelName, int position, const QUuid& sourceNodeId)
{
    Q_UNUSED(position)
    Q_UNUSED(sourceNodeId)

    // Open the dropped channel
    openChannel(key, channelName);
}

void ChatWindow::onTabDroppedFromOtherWindow(int sourceDbId, const ConnectionKey& key, const QString& channelName, int position, bool isCopy)
{
    Q_UNUSED(position)

    // Open the dropped channel in this window
    openChannel(key, channelName);

    // Query current live status from the cache and update the tab
    if (!m_tabs.isEmpty()) {
        LocalTab& tab = m_tabs.last();
        Channel cachedChannel = ChatTabManager::instance()->getChannelForConnection(key);
        tab.isLive = cachedChannel.isLive();
        tab.viewerCount = cachedChannel.viewerCount();

        if (tab.isLive) {
            // Update the tab bar display with live status
            Channel channel(key.channelId, channelName, channelName, key.platform);
            channel.setLive(tab.isLive);
            channel.setViewerCount(tab.viewerCount);
            m_tabChatWidget->updateTab(tab.id, channel);
        }
    }

    // If not copy (i.e., move), close the source tab
    if (!isCopy && sourceDbId >= 0) {
        ChatTabManager::instance()->closeTab(sourceDbId);
    }
}

void ChatWindow::onLastPaneClosed(int tabId)
{
    onTabCloseRequested(tabId);
}

void ChatWindow::onConnectionStateChanged(const ConnectionKey& key, ConnectionState state)
{
    // Update any tabs with this connection
    for (const auto& tab : m_tabs) {
        if (tab.key == key) {
            m_tabChatWidget->updateConnectionState(tab.id, state);
        }
    }
}

int ChatWindow::subscriberIdForTab(int tabIndex) const
{
    // Create unique subscriber ID based on window ID hash and tab index
    uint windowHash = qHash(m_windowId);
    return CHAT_WINDOW_SUBSCRIBER_BASE - static_cast<int>((windowHash & 0x7FFFFF) << 8) - tabIndex;
}

void ChatWindow::closeEvent(QCloseEvent* event)
{
    // Explicitly closing via X button - don't save state
    m_shouldSaveOnQuit = false;

    emit windowClosed(m_windowId);
    event->accept();
}

void ChatWindow::dragEnterEvent(QDragEnterEvent* event)
{
    // Accept drops from sidebar or tab bar
    if (event->mimeData()->hasFormat("application/x-streamchat-channel") ||
        event->mimeData()->hasFormat("application/x-streamchat-pane")) {
        event->acceptProposedAction();
    }
}

void ChatWindow::dropEvent(QDropEvent* event)
{
    ConnectionKey key;
    QString channelName;

    // Try pane format first
    if (event->mimeData()->hasFormat("application/x-streamchat-pane")) {
        QByteArray data = event->mimeData()->data("application/x-streamchat-pane");
        QDataStream stream(&data, QIODevice::ReadOnly);

        int platform;
        stream >> platform >> key.channelId >> key.accountId >> channelName;
        key.platform = static_cast<PlatformType>(platform);
    }
    // Try channel format (from tab bar)
    else if (event->mimeData()->hasFormat("application/x-streamchat-channel")) {
        QByteArray data = event->mimeData()->data("application/x-streamchat-channel");
        QDataStream stream(&data, QIODevice::ReadOnly);

        int dbId;
        QString name, displayName;
        int platform;
        stream >> dbId >> name >> displayName >> platform;

        // Get connection key from ChatTabManager
        const ChatTab* tab = ChatTabManager::instance()->tab(dbId);
        if (tab) {
            key = tab->primaryConnectionKey();
            channelName = displayName.isEmpty() ? name : displayName;
        }
    }

    if (!key.channelId.isEmpty()) {
        openChannel(key, channelName);
        event->acceptProposedAction();
    }
}

void ChatWindow::saveState()
{
    QSettings settings;
    QString prefix = QString("chatWindows/%1/").arg(m_windowId);

    qCDebug(lcChatWindow) << "saveState:" << m_windowId << "with" << m_tabs.size() << "tabs";

    // Save geometry
    settings.setValue(prefix + "geometry", saveGeometry());

    // Save tabs with their split trees
    QStringList tabKeys;
    QStringList tabNames;
    QStringList tabSplitTrees;
    for (const auto& tab : m_tabs) {
        // Serialize ConnectionKey as "platform:channelId:accountId"
        QString keyStr = QString("%1:%2:%3")
            .arg(static_cast<int>(tab.key.platform))
            .arg(tab.key.channelId)
            .arg(tab.key.accountId);
        tabKeys.append(keyStr);
        tabNames.append(tab.channelName);

        // Serialize split tree as JSON
        if (m_splitTrees.contains(tab.id)) {
            QJsonDocument doc(m_splitTrees[tab.id].toJson());
            tabSplitTrees.append(QString::fromUtf8(doc.toJson(QJsonDocument::Compact)));
        } else {
            tabSplitTrees.append(QString());
        }

        qCDebug(lcChatWindow) << "  Saving tab:" << tab.channelName << "key:" << keyStr
                              << "hasTree:" << m_splitTrees.contains(tab.id);
    }
    settings.setValue(prefix + "tabKeys", tabKeys);
    settings.setValue(prefix + "tabNames", tabNames);
    settings.setValue(prefix + "tabSplitTrees", tabSplitTrees);
    // Saved as a position, because IDs are assigned anew
    int activePosition = -1;
    for (int i = 0; i < m_tabs.size(); ++i)
        if (m_tabs[i].id == m_activeTabId) activePosition = i + 1;
    settings.setValue(prefix + "activeTabId", activePosition);
    settings.sync();  // Ensure settings are written to disk
}

void ChatWindow::restoreState()
{
    QSettings settings;
    QString prefix = QString("chatWindows/%1/").arg(m_windowId);

    qCDebug(lcChatWindow) << "restoreState:" << m_windowId;

    // Restore tabs
    QStringList tabKeys = settings.value(prefix + "tabKeys").toStringList();
    QStringList tabNames = settings.value(prefix + "tabNames").toStringList();
    QStringList tabSplitTrees = settings.value(prefix + "tabSplitTrees").toStringList();

    qCDebug(lcChatWindow) << "  Found" << tabKeys.size() << "saved tabs";

    for (int i = 0; i < tabKeys.size() && i < tabNames.size(); ++i) {
        qCDebug(lcChatWindow) << "  Restoring tab:" << tabNames[i] << "key:" << tabKeys[i];
        QStringList parts = tabKeys[i].split(':');
        if (parts.size() == 3) {
            ConnectionKey key;
            key.platform = static_cast<PlatformType>(parts[0].toInt());
            key.channelId = parts[1];
            key.accountId = parts[2].toInt();

            openChannel(key, tabNames[i]);

            // Restore saved split tree if available (overrides the default single-pane tree)
            if (i < tabSplitTrees.size() && !tabSplitTrees[i].isEmpty()) {
                QJsonDocument doc = QJsonDocument::fromJson(tabSplitTrees[i].toUtf8());
                if (!doc.isNull()) {
                    SplitTree tree = SplitTree::fromJson(doc.object());
                    if (tree.hasRoot()) {
                        // Find the tab we just created (it's the last one)
                        if (!m_tabs.isEmpty()) {
                            int tabId = m_tabs.last().id;
                            m_splitTrees[tabId] = tree;
                            qCDebug(lcChatWindow) << "    Restored split tree with"
                                                  << tree.allLeaves().size() << "leaves";
                        }
                    }
                }
            }
        }
    }

    // Query and update live status for all restored tabs
    for (auto& tab : m_tabs) {
        Channel cachedChannel = ChatTabManager::instance()->getChannelForConnection(tab.key);
        if (cachedChannel.isLive()) {
            tab.isLive = true;
            tab.viewerCount = cachedChannel.viewerCount();

            Channel channel(tab.key.channelId, tab.channelName, tab.channelName, tab.key.platform);
            channel.setLive(tab.isLive);
            channel.setViewerCount(tab.viewerCount);
            m_tabChatWidget->updateTab(tab.id, channel);
        }
    }

    // Restore active tab and load its split tree
    int activeId = settings.value(prefix + "activeTabId", -1).toInt();
    if (activeId >= 0 && activeId <= m_tabs.size()) {
        // Saved as a 1-based position; the tabs are restored in order
        if (activeId <= m_tabs.size() && activeId > 0) {
            int tabId = m_tabs[activeId - 1].id;
            m_tabChatWidget->setCurrentTab(tabId);
            if (m_splitTrees.contains(tabId)) {
                m_tabChatWidget->splitContainer()->loadSplitTree(m_splitTrees[tabId]);
            }
        }
    } else if (!m_tabs.isEmpty()) {
        // Default to first tab
        int tabId = m_tabs.first().id;
        m_tabChatWidget->setCurrentTab(tabId);
        if (m_splitTrees.contains(tabId)) {
            m_tabChatWidget->splitContainer()->loadSplitTree(m_splitTrees[tabId]);
        }
    }

    qCDebug(lcChatWindow) << "  Restored" << m_tabs.size() << "tabs";
}

void ChatWindow::loadWindowGeometry()
{
    QSettings settings;
    QString prefix = QString("chatWindows/%1/").arg(m_windowId);

    QByteArray geometry = settings.value(prefix + "geometry").toByteArray();
    if (!geometry.isEmpty()) {
        restoreGeometry(geometry);
    }
}

void ChatWindow::saveWindowGeometry()
{
    QSettings settings;
    QString prefix = QString("chatWindows/%1/").arg(m_windowId);
    settings.setValue(prefix + "geometry", saveGeometry());
}
