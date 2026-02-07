#include "chat_window.h"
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
    // Disconnect ALL signals to/from this object to prevent crashes during destruction
    // This must happen before any other cleanup
    disconnect();

    // Unsubscribe from all chat connections
    auto* connMgr = ChatConnectionManager::instance();
    for (int i = 0; i < m_tabs.size(); ++i) {
        connMgr->unsubscribe(subscriberIdForTab(i), m_tabs[i].key);
    }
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

    // Save split tree when structure changes
    connect(m_tabChatWidget, &TabChatWidget::splitStructureChanged, this, [this]() {
        if (m_activeTabId >= 0) {
            m_splitTrees[m_activeTabId] = m_tabChatWidget->splitContainer()->splitTree();
        }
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
    // Always create a new tab (same channel can be open in multiple tabs)

    // Create new tab
    LocalTab tab;
    tab.id = m_nextTabId++;
    tab.key = key;
    tab.channelName = channelName;

    // Get account color if available
    for (const auto& account : AccountManager::instance()->getAllAccounts()) {
        if (account.id == key.accountId) {
            tab.accountColor = account.color;
            break;
        }
    }

    m_tabs.append(tab);

    // Create channel object for tab bar
    Channel channel(key.channelId, channelName, channelName, key.platform);

    // Add to UI
    m_tabChatWidget->addTab(tab.id, channel, tab.accountColor);

    // Set the ConnectionKey for cross-window drag/drop
    m_tabChatWidget->tabBar()->setTabConnectionKey(tab.id, key);

    // Subscribe to connection
    int subscriberId = subscriberIdForTab(m_tabs.size() - 1);
    ChatConnectionManager::instance()->subscribe(subscriberId, key, channelName);

    // Cache channel info for SplitContainer to look up
    ChatTabManager::instance()->cacheChannelForConnection(key, channelName);

    // Create a split tree with a single pane for this channel
    SplitTree tree;
    QUuid leafId = tree.createLeaf(key);
    tree.setRootId(leafId);
    m_splitTrees[tab.id] = tree;

    // Set as active
    m_tabChatWidget->setCurrentTab(tab.id);

    // Load the split tree (SplitContainer::setCurrentTab won't find it in ChatTabManager)
    m_tabChatWidget->splitContainer()->loadSplitTree(tree);

    m_activeTabId = tab.id;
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

    // Save tabs
    QStringList tabKeys;
    QStringList tabNames;
    for (const auto& tab : m_tabs) {
        // Serialize ConnectionKey as "platform:channelId:accountId"
        QString keyStr = QString("%1:%2:%3")
            .arg(static_cast<int>(tab.key.platform))
            .arg(tab.key.channelId)
            .arg(tab.key.accountId);
        tabKeys.append(keyStr);
        tabNames.append(tab.channelName);
        qCDebug(lcChatWindow) << "  Saving tab:" << tab.channelName << "key:" << keyStr;
    }
    settings.setValue(prefix + "tabKeys", tabKeys);
    settings.setValue(prefix + "tabNames", tabNames);
    settings.setValue(prefix + "activeTabId", m_activeTabId);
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

    // Restore active tab
    int activeId = settings.value(prefix + "activeTabId", -1).toInt();
    if (activeId >= 0) {
        m_tabChatWidget->setCurrentTab(activeId);
        // Also load the split tree for the active tab
        if (m_splitTrees.contains(activeId)) {
            m_tabChatWidget->splitContainer()->loadSplitTree(m_splitTrees[activeId]);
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
