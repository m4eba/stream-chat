#include "chat_window.h"
#include "chat/find_bar.h"
#include "core/models/message_query.h"
#include "emotes/emote_cache.h"
#include "services/chat_tab_manager.h"
#include "services/account_manager.h"
#include "services/settings_manager.h"
#include "full_screen.h"
#include "split/view_drag.h"
#include "core/models/channel.h"
#ifdef HAVE_MULTIMEDIA
#include "player/stream_player_window.h"
#endif
#include <QCloseEvent>
#include <QMessageBox>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QMimeData>
#include <QSettings>
#include <QLoggingCategory>
#include <QShortcut>
#include <algorithm>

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
        if (m_tabs[i].view.isChat()) connMgr->unsubscribe(subscriberIdForTab(i), m_tabs[i].view.channel);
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
    new FullScreen(this, m_tabChatWidget->splitContainer(), {m_tabChatWidget->tabBar()});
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

    // Comes with every change of the panes
    connect(m_tabChatWidget, &TabChatWidget::splitLayoutChanged, this, &ChatWindow::onSplitTreeChanged);

    FindBar::addShortcut(this);
    auto* searchShortcut = new QShortcut(QKeySequence("Ctrl+Shift+S"), this);
    connect(searchShortcut, &QShortcut::activated, this, [this]() { openView(MessageQuery().view(), {}); });
    auto* filterShortcut = new QShortcut(QKeySequence("Ctrl+Shift+F"), this);
    connect(filterShortcut, &QShortcut::activated, this, [this]() {
        openView(MessageQuery({}, MessageQuery::Kind::Filter).view(), {});
    });

    // Connection state changes
    connect(ChatConnectionManager::instance(), &ChatConnectionManager::connectionStateChanged,
            this, &ChatWindow::onConnectionStateChanged);

    connect(ChatConnectionManager::instance(), &ChatConnectionManager::channelIdResolved,
            this, &ChatWindow::onChannelIdResolved);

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

void ChatWindow::onSplitTreeChanged()
{
    if (m_activeTabId >= 0) changeTree(m_activeTabId, m_tabChatWidget->splitContainer()->splitTree());
}

void ChatWindow::changeTree(int tabId, const SplitTree& tree)
{
    m_splitTrees[tabId] = tree;
    refreshTab(tabId);

    for (int i = 0; i < m_tabs.size(); ++i) {
        LocalTab& tab = m_tabs[i];
        if (tab.id != tabId) continue;
        // Also sync to ChatTabManager database if we have a database tab ID
        if (tab.dbTabId >= 0) ChatTabManager::instance()->setSplitTree(tab.dbTabId, tree);
        // The view was edited, replaced or closed
        if (tree.hasRoot() && !tree.views().contains(tab.view)) setMainView(i, tree.mainView());
        break;
    }
}

void ChatWindow::setMainView(int tabIndex, const ViewKey& view)
{
    LocalTab& tab = m_tabs[tabIndex];
    auto* connections = ChatConnectionManager::instance();
    const Channel channel = ChatTabManager::instance()->getChannelForConnection(view.channel);
    if (view.isChat()) connections->subscribe(subscriberIdForTab(tabIndex), view.channel, channel.name());
    if (tab.view.isChat()) connections->unsubscribe(subscriberIdForTab(tabIndex), tab.view.channel);
    tab.view = view;
    tab.channelName = channel.displayName();
    m_tabChatWidget->updateTab(tab.id, channel);
}

void ChatWindow::refreshTab(int tabId)
{
    const SplitTree& tree = m_splitTrees[tabId];
    const auto views = tree.views();
    for (auto& tab : m_tabs) {
        if (tab.id != tabId) continue;
        ViewTypes::updateSessions(tab.sessions, views);
        updateEmotes(tab, views);
    }
    m_tabChatWidget->setTabSplitTree(tabId, tree);
    if (views.size() == 1) {
        const ViewKey& view = views.first();
        m_tabChatWidget->setTabName(tabId, ViewTypes::title(view, ChatTabManager::instance()->channelName(view.channel)));
    }
}

void ChatWindow::updateEmotes(LocalTab& tab, const QList<ViewKey>& views)
{
    QHash<ConnectionKey, std::shared_ptr<void>> emotes;
    for (const ViewKey& view : views) {
        const ConnectionKey& key = view.channel;
        if (!view.isChat() || emotes.contains(key)) continue;
        if (tab.emotes.contains(key)) {
            emotes.insert(key, tab.emotes.value(key));
            continue;
        }
        const QString id = ChatTabManager::instance()->emoteChannelId(key);
        if (!id.isEmpty()) emotes.insert(key, EmoteCache::instance()->keepChannelEmotes(id, key.platform));
    }
    tab.emotes = emotes;
}

void ChatWindow::loadTree(int tabId)
{
    if (m_splitTrees.contains(tabId)) m_tabChatWidget->splitContainer()->loadSplitTree(m_splitTrees[tabId]);
}

void ChatWindow::openView(const ViewKey& view, const QString& channelName)
{
    const auto* manager = ChatTabManager::instance();
    if (!view.hasChannel()) {
        if (activateTabWith(view)) return;
    } else if (const QList<int> existing = manager->findVisibleTabs(view); !existing.isEmpty()) {
        // A tab of the main window with this channel keeps its other panes here
        addTab(view, channelName, existing.first(), manager->tab(existing.first())->splitTree);
        return;
    }
    openPane(view, channelName);
}

void ChatWindow::openPane(const ViewKey& view, const QString& channelName)
{
    SplitTree tree;
    tree.setRootId(tree.createLeaf(view));
    addTab(view, channelName, -1, tree);
}

void ChatWindow::openDropped(int sourceDbId, const ViewKey& view, const QString& channelName)
{
    const ChatTab* source = ChatTabManager::instance()->tab(sourceDbId);
    if (source && source->splitTree.hasRoot()) addTab(view, channelName, sourceDbId, source->splitTree);
    else openView(view, channelName);
}

bool ChatWindow::activateTabWith(const ViewKey& view)
{
    for (const auto& tab : std::as_const(m_tabs)) {
        const int id = tab.id;
        if (!m_splitTrees.value(id).views().contains(view)) continue;
        if (id == m_activeTabId) return true;
        m_tabChatWidget->setCurrentTab(id);
        loadTree(id);  // Also clears the panes, because only the main window's tabs are in ChatTabManager
        return true;
    }
    return false;
}

bool ChatWindow::hasView(const ViewKey& view) const
{
    return std::any_of(m_splitTrees.begin(), m_splitTrees.end(),
                       [&](const SplitTree& tree) { return tree.views().contains(view); });
}

void ChatWindow::removeFromOtherTab(const ViewKey& view)
{
    for (const auto& tab : std::as_const(m_tabs)) {
        const int id = tab.id;
        SplitTree tree = m_splitTrees.value(id);
        const QUuid leaf = tree.leafWith(view);
        if (id == m_activeTabId || leaf.isNull()) continue;
        if (tree.removeLeaf(leaf)) changeTree(id, tree);
        else onTabCloseRequested(id);
        return;
    }
}

void ChatWindow::addTab(const ViewKey& view, const QString& channelName, int dbTabId, const SplitTree& tree)
{
    LocalTab tab;
    tab.id = m_nextTabId++;
    tab.view = view;
    tab.channelName = channelName;
    // Two tabs with the same search are still separate. Editing this one must not change the other
    tab.dbTabId = view.hasChannel() ? dbTabId : -1;
    m_tabs.append(tab);

    const ConnectionKey& key = view.channel;
    m_tabChatWidget->addTab(tab.id, Channel(key.channelId, channelName, channelName, key.platform));

    // Stay connected while other tabs are shown
    if (view.isChat())
        ChatConnectionManager::instance()->subscribe(subscriberIdForTab(m_tabs.size() - 1), key, channelName);

    // Cache channel info for SplitContainer to look up
    ChatTabManager::instance()->cacheChannel(key, channelName);

    m_splitTrees[tab.id] = tree;
    refreshTab(tab.id);

    m_tabChatWidget->setCurrentTab(tab.id);
    loadTree(tab.id);
    m_activeTabId = tab.id;
}

void ChatWindow::onTabCloseRequested(int tabId)
{
    // Find and remove the tab
    for (int i = 0; i < m_tabs.size(); ++i) {
        if (m_tabs[i].id == tabId) {
            if (m_tabs[i].view.isChat())
                ChatConnectionManager::instance()->unsubscribe(subscriberIdForTab(i), m_tabs[i].view.channel);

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
    loadTree(tabId);
}

void ChatWindow::onTabCreatedFromDrop(const ViewKey& view, const QString& channelName, int position, const QUuid& sourceNodeId)
{
    Q_UNUSED(position)
    Q_UNUSED(sourceNodeId)

    openView(view, channelName);
}

void ChatWindow::onTabDroppedFromOtherWindow(int sourceDbId, const ViewKey& view, const QString& channelName, int position, bool isCopy)
{
    Q_UNUSED(position)

    openDropped(sourceDbId, view, channelName);

    // Query current live status from the cache and update the tab
    if (!m_tabs.isEmpty()) {
        LocalTab& tab = m_tabs.last();
        const ConnectionKey& key = view.channel;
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
        if (tab.view == ViewKey::chat(key)) {
            m_tabChatWidget->updateConnectionState(tab.id, state);
        }
    }
}

void ChatWindow::onChannelIdResolved(const ConnectionKey& oldKey, const QString& newChannelId)
{
    ConnectionKey newKey = oldKey;
    newKey.channelId = newChannelId;
    for (auto& tab : m_tabs) {
        if (tab.view.channel == oldKey) tab.view.channel = newKey;
        if (!m_splitTrees[tab.id].replaceChannel(oldKey, newKey)) continue;
        refreshTab(tab.id);
        if (tab.id == m_activeTabId) loadTree(tab.id);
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
    const auto dragged = ViewDrag::read(event->mimeData());
    if (!dragged) return;
    // Tabs of chat windows only come with their main view. Their other panes would be lost
    if (dragged->tabId >= 0 && !ChatTabManager::instance()->tab(dragged->tabId)) return;
    openDropped(dragged->tabId, dragged->view, dragged->channelName);
    event->acceptProposedAction();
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
        // Older versions open these chats, and skip tabs without one. The view itself is in the split tree
        const bool hasChat = tab.view.isChat() || tab.view.isVideo();
        const QString keyStr = hasChat ? tab.view.channel.toString() : QString();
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
        const auto tree = SplitTree::fromJson(QJsonDocument::fromJson(tabSplitTrees.value(i).toUtf8()).object());
        const auto chat = ViewKey::chat(ConnectionKey::fromString(tabKeys[i]));
        if (!tree.hasRoot()) {
            if (chat.hasChannel()) openView(chat, tabNames[i]);
            continue;
        }
        const ViewKey view = tree.views().contains(chat) ? chat : tree.mainView();
        const auto* manager = ChatTabManager::instance();
        const QString name = view.channel == chat.channel ? tabNames[i] : manager->channelName(view.channel);
        addTab(view, name, manager->findVisibleTabs(view).value(0, -1), tree);
    }

    // Query and update live status for all restored tabs
    for (auto& tab : m_tabs) {
        Channel cachedChannel = ChatTabManager::instance()->getChannelForConnection(tab.view.channel);
        if (cachedChannel.isLive()) {
            tab.isLive = true;
            tab.viewerCount = cachedChannel.viewerCount();

            const ConnectionKey& key = tab.view.channel;
            Channel channel(key.channelId, tab.channelName, tab.channelName, key.platform);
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
            loadTree(tabId);
        }
    } else if (!m_tabs.isEmpty()) {
        // Default to first tab
        int tabId = m_tabs.first().id;
        m_tabChatWidget->setCurrentTab(tabId);
        loadTree(tabId);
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
        FullScreen::leave(this);
    }
}

void ChatWindow::saveWindowGeometry()
{
    QSettings settings;
    QString prefix = QString("chatWindows/%1/").arg(m_windowId);
    settings.setValue(prefix + "geometry", saveGeometry());
}
