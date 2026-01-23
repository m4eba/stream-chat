#include "main_window.h"
#include "core/logging.h"
#include "join_channel_dialog.h"
#include "add_account_dialog.h"
#include "settings_dialog.h"
#ifdef HAVE_MULTIMEDIA
#include "player/stream_player_window.h"
#endif
#include "services/chat_tab_manager.h"
#include "services/channel_store.h"
#include "services/settings_manager.h"
#include "services/curl_multi_handler.h"
#include "core/models/channel_key.h"
#include "database/database.h"
#include <QVBoxLayout>
#include <QApplication>
#include <QCloseEvent>
#include <QLabel>
#include <QMessageBox>
#include <QShortcut>
#include <QInputDialog>
#include <QNetworkRequest>
#include <QNetworkReply>
#include <QJsonDocument>
#include <QJsonObject>

const QString MainWindow::PROXY_URL = "http://localhost:8688";

MainWindow::MainWindow(QWidget* parent)
    : QMainWindow(parent)
    , m_networkManager(new QNetworkAccessManager(this))
{
    setWindowTitle("Stream Chat");
    setMinimumSize(400, 300);

    setupUi();
    setupConnections();
    loadWindowState();
    applyTheme();

    // Load existing tabs
    ChatTabManager* manager = ChatTabManager::instance();
    for (int i = 0; i < manager->tabCount(); ++i) {
        onTabOpened(i);
    }

    // Set active tab - need to update both tab bar and split container
    int activeIndex = manager->activeTabIndex();
    if (activeIndex >= 0 && m_chatWidgets.contains(activeIndex)) {
        m_tabBar->setCurrentIndex(activeIndex);
        m_splitContainer->setCurrentTab(activeIndex);
        m_sidebar->setActiveChannel(activeIndex);
    } else {
        m_splitContainer->setCurrentTab(-1); // Show empty state
    }

    // Load saved split layout (after tabs are loaded)
    loadSplitLayout();
}

MainWindow::~MainWindow()
{
    saveWindowState();
}

void MainWindow::setupUi()
{
    QWidget* central = new QWidget(this);
    QHBoxLayout* mainLayout = new QHBoxLayout(central);
    mainLayout->setContentsMargins(0, 0, 0, 0);
    mainLayout->setSpacing(0);

    m_splitter = new QSplitter(Qt::Horizontal, central);

    // Sidebar
    m_sidebar = new ChannelSidebar(m_splitter);
    m_splitter->addWidget(m_sidebar);

    // Chat area
    m_chatArea = new QWidget(m_splitter);
    QVBoxLayout* chatLayout = new QVBoxLayout(m_chatArea);
    chatLayout->setContentsMargins(0, 0, 0, 0);
    chatLayout->setSpacing(0);

    // Tab bar
    m_tabBar = new FlowTabBar(m_chatArea);
    chatLayout->addWidget(m_tabBar);

    // Split container (replaces QStackedWidget)
    m_splitContainer = new SplitContainer(m_chatArea);
    chatLayout->addWidget(m_splitContainer, 1);

    // Empty state (managed separately)
    m_emptyState = new QLabel("No channels open.\nClick '+ Join Channel' to get started.", m_splitContainer);
    qobject_cast<QLabel*>(m_emptyState)->setAlignment(Qt::AlignCenter);
    m_emptyState->setStyleSheet("color: #888888; font-size: 14px;");
    m_splitContainer->setChatWidget(-1, m_emptyState); // Use -1 as empty state index

    m_chatArea->setLayout(chatLayout);
    m_splitter->addWidget(m_chatArea);

    // Set splitter sizes
    m_splitter->setSizes({200, 600});
    m_splitter->setStretchFactor(0, 0);
    m_splitter->setStretchFactor(1, 1);

    mainLayout->addWidget(m_splitter);
    central->setLayout(mainLayout);
    setCentralWidget(central);
}

void MainWindow::setupConnections()
{
    ChatTabManager* manager = ChatTabManager::instance();

    // Manager signals
    connect(manager, &ChatTabManager::tabOpened, this, &MainWindow::onTabOpened);
    connect(manager, &ChatTabManager::tabClosed, this, &MainWindow::onTabClosed);
    connect(manager, &ChatTabManager::tabMoved, this, &MainWindow::onTabMoved);
    connect(manager, &ChatTabManager::tabUpdated, this, &MainWindow::onTabUpdated);
    connect(manager, &ChatTabManager::activeTabChanged, this, &MainWindow::onActiveTabChanged);
    connect(manager, &ChatTabManager::tabHidden, this, &MainWindow::onTabHidden);
    connect(manager, &ChatTabManager::tabShown, this, &MainWindow::onTabShown);
    connect(manager, &ChatTabManager::messageReceived, this, &MainWindow::onMessageReceived);
    connect(manager, &ChatTabManager::eventReceived, this, &MainWindow::onEventReceived);
    connect(manager, &ChatTabManager::connectionStateChanged, this, &MainWindow::onConnectionStateChanged);
    connect(manager, &ChatTabManager::messagesUpdated, this, &MainWindow::onMessagesUpdated);
    connect(manager, &ChatTabManager::channelInfoUpdated, this, &MainWindow::onChannelInfoUpdated);

    // Sidebar signals
    connect(m_sidebar, &ChannelSidebar::channelSelected, this, &MainWindow::onChannelSelected);
    connect(m_sidebar, &ChannelSidebar::addChannelClicked, this, &MainWindow::onAddChannelClicked);
    connect(m_sidebar, &ChannelSidebar::addAccountClicked, this, [this]() {
        AddAccountDialog dialog(this);
        connect(&dialog, &AddAccountDialog::accountAdded, this, [this]() {
            m_sidebar->refreshAccounts();
        });
        dialog.exec();
    });
    connect(m_sidebar, &ChannelSidebar::settingsClicked, this, &MainWindow::onSettingsClicked);
    connect(m_sidebar, &ChannelSidebar::favoriteToggled, this, &MainWindow::onFavoriteToggled);
    // Note: channelMoved signal is NOT connected to tab bar - sidebar ordering is independent
    // The sidebar uses ChannelStore for its own ordering, tabs use ChatTabManager
    connect(m_sidebar, &ChannelSidebar::liveStatusChanged, this, [this](int tabIndex, bool isLive, int viewerCount) {
        // Update tab bar when sidebar fetches stream status
        ChatTabManager* manager = ChatTabManager::instance();
        const ChatTab* tab = manager->tab(tabIndex);
        if (tab) {
            Channel updatedChannel = manager->getChannelForConnection(tab->primaryConnectionKey());
            updatedChannel.setLive(isLive);
            updatedChannel.setViewerCount(viewerCount);
            m_tabBar->updateTab(tabIndex, updatedChannel);
        }
    });
#ifdef HAVE_MULTIMEDIA
    connect(m_sidebar, &ChannelSidebar::openPlayerRequested, this, [](const ChannelKey& key) {
        qCDebug(lcUI) << "[Player] openPlayerRequested received for channel:" << key.channelId;
        // Find channel info from ChannelStore or ChatTabManager
        ChatTabManager* manager = ChatTabManager::instance();
        // Find any tab with this channel key
        for (int i = 0; i < manager->tabCount(); ++i) {
            const ChatTab* tab = manager->tab(i);
            if (tab) {
                Channel channel = manager->getChannelForConnection(tab->primaryConnectionKey());
                if (channel.platform() == key.platform && channel.id() == key.channelId) {
                    qCDebug(lcUI) << "[Player] Opening player for channel:" << channel.name();
                    StreamPlayerManager::instance()->openPlayer(channel, channel.platform());
                    return;
                }
            }
        }
        qCDebug(lcUI) << "[Player] Channel not found in any tab!";
    });
    qCDebug(lcUI) << "[Player] Player signal connected (HAVE_MULTIMEDIA defined)";
#endif

    // Handle channel removal from sidebar
    connect(m_sidebar, &ChannelSidebar::removeChannelRequested, this, [](const ChannelKey& key) {
        qCDebug(lcUI) << "[Sidebar] Remove channel requested:" << key.channelId;
        ChatTabManager* manager = ChatTabManager::instance();

        // Close all visible tabs for this channel
        for (int i = manager->tabCount() - 1; i >= 0; --i) {
            const ChatTab* tab = manager->tab(i);
            if (tab) {
                ConnectionKey connKey = tab->primaryConnectionKey();
                if (connKey.platform == key.platform && connKey.channelId == key.channelId) {
                    manager->closeTab(i);
                }
            }
        }

        // Also close any hidden tabs for this channel
        // Try all account IDs that might have hidden tabs
        const SidebarChannel* sidebarChannel = ChannelStore::instance()->channel(key);
        if (sidebarChannel) {
            for (int accountId : sidebarChannel->hiddenAccountIds) {
                ConnectionKey connKey;
                connKey.platform = key.platform;
                connKey.channelId = key.channelId;
                connKey.accountId = accountId;
                int hiddenIdx = manager->findHiddenTabForConnection(connKey);
                if (hiddenIdx >= 0) {
                    // Show it first (adds back to m_tabs), then close it
                    int visibleIdx = manager->showHiddenTab(connKey);
                    if (visibleIdx >= 0) {
                        manager->closeTab(visibleIdx);
                    }
                }
            }
        }

        // Remove from ChannelStore (this will update sidebar via signals)
        ChannelStore::instance()->removeChannel(key);
    });

    // Handle opening channel with specific account (3 scenarios)
    connect(m_sidebar, &ChannelSidebar::openChannelRequested, this, [this](const ChannelKey& key, int accountId) {
        qCDebug(lcUI) << "[Sidebar] Open channel requested:" << key.channelId << "with account:" << accountId;
        ChatTabManager* manager = ChatTabManager::instance();

        // Build ConnectionKey for lookup
        ConnectionKey connKey;
        connKey.platform = key.platform;
        connKey.channelId = key.channelId;
        connKey.accountId = accountId;

        // Scenario 3: Visible tabs exist → cycle through them
        QList<int> visibleTabs = manager->findVisibleTabsForConnection(connKey);
        if (!visibleTabs.isEmpty()) {
            // Find current active tab in the list, activate the next one
            int currentActive = manager->activeTabIndex();
            int currentPos = visibleTabs.indexOf(currentActive);
            int nextPos = (currentPos + 1) % visibleTabs.size();
            manager->setActiveTabIndex(visibleTabs[nextPos]);
            m_tabBar->setCurrentIndex(visibleTabs[nextPos]);
            m_splitContainer->setCurrentTab(visibleTabs[nextPos]);
            m_sidebar->setActiveChannel(visibleTabs[nextPos]);
            return;
        }

        // Scenario 2: Hidden tab exists → restore it
        int hiddenIdx = manager->findHiddenTabForConnection(connKey);
        if (hiddenIdx >= 0) {
            int newIndex = manager->showHiddenTab(connKey);
            if (newIndex >= 0) {
                manager->setActiveTabIndex(newIndex);
                return;
            }
        }

        // Scenario 1: No connection → create new tab
        const SidebarChannel* sidebarChannel = ChannelStore::instance()->channel(key);
        if (!sidebarChannel) {
            qCWarning(lcUI) << "[Sidebar] Channel not found in store:" << key.channelId;
            return;
        }

        manager->openTab(key.platform, key.channelId, sidebarChannel->displayName, accountId, sidebarChannel->profileImageUrl);
    });

    // Tab bar signals
    connect(m_tabBar, &FlowTabBar::tabCloseRequested, this, &MainWindow::onTabCloseRequested);
    connect(m_tabBar, &FlowTabBar::tabHideRequested, this, &MainWindow::onTabHideRequested);
    connect(m_tabBar, &FlowTabBar::favoriteToggled, this, &MainWindow::onFavoriteToggled);
    connect(m_tabBar, &FlowTabBar::currentChanged, this, &MainWindow::onCurrentTabChanged);
    connect(m_tabBar, &FlowTabBar::tabMoved, manager, &ChatTabManager::moveTab);
    connect(m_tabBar, &FlowTabBar::tabRenameRequested, this, [this](int tabIndex) {
        QString currentName = m_tabBar->tabName(tabIndex);
        bool ok;
        QString newName = QInputDialog::getText(this, "Rename Tab",
            "Enter new tab name:", QLineEdit::Normal, currentName, &ok);
        if (ok && !newName.isEmpty()) {
            m_tabBar->setTabName(tabIndex, newName);
        }
    });

    // Split container signals
    connect(m_splitContainer, &SplitContainer::paneReturnedToTabBar, this, [this](const ConnectionKey& key, const QString& channelName) {
        // When a pane is closed in split mode, we need to restore it as a tab
        // For now, we just log this - full implementation would reopen the tab
        qCDebug(lcUI) << "[Split] Pane returned to tab bar:" << channelName;
    });
    connect(m_splitContainer, &SplitContainer::splitModeChanged, this, [this](bool splitMode) {
        qCDebug(lcUI) << "[Split] Split mode changed:" << splitMode;
        if (!splitMode) {
            // Exiting split mode - clear auto-generated tab name
            int tabIndex = m_splitContainer->currentTabIndex();
            if (tabIndex >= 0) {
                m_tabBar->clearAutoName(tabIndex);
            }
        }
        saveSplitLayout();
    });
    connect(m_splitContainer, &SplitContainer::splitLayoutChanged, this, [this]() {
        // Sync split tree from SplitContainer to ChatTabManager
        int tabIndex = m_splitContainer->currentTabIndex();
        if (tabIndex >= 0) {
            ChatTabManager::instance()->setSplitTree(tabIndex, m_splitContainer->splitTree());
        }
        saveSplitLayout();
    });
    connect(m_splitContainer, &SplitContainer::splitStructureChanged, this, [this]() {
        // Update auto-generated tab name when panes are added/removed
        int tabIndex = m_splitContainer->currentTabIndex();
        if (tabIndex >= 0) {
            QStringList names = m_splitContainer->paneChannelNames();
            if (names.size() > 1) {
                m_tabBar->setAutoTabName(tabIndex, names, 25);
            } else {
                m_tabBar->clearAutoName(tabIndex);
            }
        }
    });
#ifdef HAVE_MULTIMEDIA
    connect(m_tabBar, &FlowTabBar::openInPlayerRequested, this, [this](int tabIndex) {
        qCDebug(lcUI) << "[Player] openInPlayerRequested from tab bar for tab" << tabIndex;
        ChatTabManager* manager = ChatTabManager::instance();
        const ChatTab* tab = manager->tab(tabIndex);
        if (!tab) {
            qCDebug(lcUI) << "[Player] Tab not found!";
            return;
        }
        Channel channel = manager->getChannelForConnection(tab->primaryConnectionKey());
        if (channel.platform() != PlatformType::Twitch && channel.platform() != PlatformType::Kick) {
            qCDebug(lcUI) << "[Player] Not a Twitch or Kick channel, showing message";
            QMessageBox::information(this, "Video Player",
                "Video player is currently only supported for Twitch and Kick channels.");
            return;
        }
        qCDebug(lcUI) << "[Player] Opening player for:" << channel.name();
        StreamPlayerManager::instance()->openPlayer(channel, channel.platform());
    });

    // Keyboard shortcut Ctrl+P to open current tab in video player
    QShortcut* playerShortcut = new QShortcut(QKeySequence("Ctrl+P"), this);
    connect(playerShortcut, &QShortcut::activated, this, [this]() {
        int currentIndex = m_tabBar->currentIndex();
        if (currentIndex < 0) return;

        ChatTabManager* manager = ChatTabManager::instance();
        const ChatTab* tab = manager->tab(currentIndex);
        if (!tab) return;

        Channel channel = manager->getChannelForConnection(tab->primaryConnectionKey());
        if (channel.platform() != PlatformType::Twitch && channel.platform() != PlatformType::Kick) {
            QMessageBox::information(this, "Video Player",
                "Video player is currently only supported for Twitch and Kick channels.");
            return;
        }

        qCDebug(lcUI) << "[Player] Keyboard shortcut opening player for:" << channel.name();
        StreamPlayerManager::instance()->openPlayer(channel, channel.platform());
    });
#endif

    // Initialize sidebar with channels from store (after all connections are set up)
    m_sidebar->initialize();
}

void MainWindow::loadWindowState()
{
    SettingsManager* settings = SettingsManager::instance();
    QByteArray geometry = settings->windowGeometry();
    QByteArray state = settings->windowState();
    QByteArray splitterState = settings->mainSplitterState();

    if (!geometry.isEmpty()) {
        restoreGeometry(geometry);
    }
    if (!state.isEmpty()) {
        restoreState(state);
    }
    if (!splitterState.isEmpty()) {
        m_splitter->restoreState(splitterState);
    }
}

void MainWindow::saveWindowState()
{
    SettingsManager* settings = SettingsManager::instance();
    settings->setWindowGeometry(saveGeometry());
    settings->setWindowState(saveState());
    settings->setMainSplitterState(m_splitter->saveState());
    m_sidebar->saveSplitterState();
    saveSplitLayout();
}

void MainWindow::loadSplitLayout()
{
    SettingsManager* settings = SettingsManager::instance();
    QByteArray data = settings->splitLayoutData();
    if (data.isEmpty()) {
        return;
    }

    QJsonDocument doc = QJsonDocument::fromJson(data);
    if (doc.isNull() || !doc.isObject()) {
        return;
    }

    SplitTree tree = SplitTree::fromJson(doc.object());
    if (!tree.isEmpty()) {
        m_splitContainer->loadSplitTree(tree);
    }
}

void MainWindow::saveSplitLayout()
{
    SettingsManager* settings = SettingsManager::instance();

    if (!m_splitContainer->isSplitMode()) {
        // Clear saved layout when not in split mode
        settings->setSplitLayoutData(QByteArray());
        return;
    }

    QJsonDocument doc(m_splitContainer->splitTree().toJson());
    settings->setSplitLayoutData(doc.toJson(QJsonDocument::Compact));
}

void MainWindow::applyTheme()
{
    // Always apply dark theme
    qApp->setStyleSheet(R"(
            /* Base colors - Twitch-inspired dark theme */
            QWidget {
                background-color: #0e0e10;
                color: #efeff1;
                font-family: 'Inter', 'Segoe UI', 'Roboto', sans-serif;
                font-size: 13px;
            }

            QMainWindow {
                background-color: #0e0e10;
            }

            /* Scroll areas */
            QScrollArea {
                border: none;
                background-color: #18181b;
            }
            QScrollArea > QWidget > QWidget {
                background-color: #18181b;
            }
            QScrollBar:vertical {
                background-color: #18181b;
                width: 8px;
                margin: 0;
            }
            QScrollBar::handle:vertical {
                background-color: #3d3d3d;
                border-radius: 4px;
                min-height: 30px;
            }
            QScrollBar::handle:vertical:hover {
                background-color: #53535f;
            }
            QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical {
                height: 0;
            }
            QScrollBar:horizontal {
                background-color: #18181b;
                height: 8px;
            }
            QScrollBar::handle:horizontal {
                background-color: #3d3d3d;
                border-radius: 4px;
            }

            /* Tab bar - modern flat style */
            QTabBar {
                background-color: #0e0e10;
            }
            QTabBar::tab {
                background-color: transparent;
                color: #adadb8;
                padding: 10px 20px;
                border: none;
                border-bottom: 2px solid transparent;
                font-weight: 500;
            }
            QTabBar::tab:selected {
                color: #efeff1;
                border-bottom: 2px solid #9147ff;
            }
            QTabBar::tab:hover:!selected {
                color: #dedee3;
                background-color: rgba(255, 255, 255, 0.05);
            }
            QTabBar::close-button {
                image: url(close.png);
                subcontrol-position: right;
                padding: 4px;
            }

            /* Text input - chat style */
            QLineEdit {
                background-color: #18181b;
                border: 2px solid #3d3d3d;
                border-radius: 6px;
                padding: 10px 14px;
                color: #efeff1;
                font-size: 14px;
                selection-background-color: #9147ff;
            }
            QLineEdit:focus {
                border-color: #9147ff;
            }
            QLineEdit:hover:!focus {
                border-color: #53535f;
            }

            /* Primary buttons */
            QPushButton {
                background-color: #9147ff;
                color: white;
                border: none;
                border-radius: 6px;
                padding: 10px 16px;
                font-weight: 600;
                font-size: 13px;
            }
            QPushButton:hover {
                background-color: #772ce8;
            }
            QPushButton:pressed {
                background-color: #5c16c5;
            }
            QPushButton:disabled {
                background-color: #3d3d3d;
                color: #636366;
            }

            /* Secondary/ghost buttons */
            QPushButton[flat="true"], QPushButton#secondaryButton {
                background-color: transparent;
                color: #bf94ff;
                border: 1px solid #bf94ff;
            }
            QPushButton[flat="true"]:hover, QPushButton#secondaryButton:hover {
                background-color: rgba(145, 71, 255, 0.1);
            }

            /* Sidebar list */
            QListWidget {
                background-color: #0e0e10;
                border: none;
                outline: none;
            }
            QListWidget::item {
                padding: 10px 12px;
                border-radius: 6px;
                margin: 2px 6px;
            }
            QListWidget::item:hover {
                background-color: #26262c;
            }
            QListWidget::item:selected {
                background-color: #1f1f23;
                color: #efeff1;
            }

            /* Splitter */
            QSplitter::handle {
                background-color: #1f1f23;
                width: 1px;
            }
            QSplitter::handle:hover {
                background-color: #9147ff;
            }

            /* Combo box */
            QComboBox {
                background-color: #18181b;
                border: 2px solid #3d3d3d;
                border-radius: 6px;
                padding: 8px 12px;
                color: #efeff1;
                min-width: 120px;
            }
            QComboBox:hover {
                border-color: #53535f;
            }
            QComboBox:focus {
                border-color: #9147ff;
            }
            QComboBox::drop-down {
                border: none;
                padding-right: 8px;
            }
            QComboBox QAbstractItemView {
                background-color: #1f1f23;
                border: 1px solid #3d3d3d;
                border-radius: 6px;
                selection-background-color: #9147ff;
            }

            /* Spin box */
            QSpinBox {
                background-color: #18181b;
                border: 2px solid #3d3d3d;
                border-radius: 6px;
                padding: 8px 12px;
                color: #efeff1;
            }
            QSpinBox:hover {
                border-color: #53535f;
            }
            QSpinBox:focus {
                border-color: #9147ff;
            }

            /* Check boxes */
            QCheckBox {
                spacing: 8px;
            }
            QCheckBox::indicator {
                width: 18px;
                height: 18px;
                border-radius: 4px;
                border: 2px solid #53535f;
                background-color: transparent;
            }
            QCheckBox::indicator:checked {
                background-color: #9147ff;
                border-color: #9147ff;
            }
            QCheckBox::indicator:hover {
                border-color: #9147ff;
            }

            /* Group box */
            QGroupBox {
                border: 1px solid #3d3d3d;
                border-radius: 8px;
                margin-top: 16px;
                padding: 16px;
                padding-top: 24px;
                font-weight: 600;
            }
            QGroupBox::title {
                subcontrol-origin: margin;
                subcontrol-position: top left;
                left: 12px;
                padding: 0 6px;
                color: #adadb8;
            }

            /* Dialogs */
            QDialog {
                background-color: #18181b;
            }

            /* Labels */
            QLabel {
                background-color: transparent;
            }
            QLabel#headerLabel {
                font-size: 18px;
                font-weight: 700;
                color: #efeff1;
            }
            QLabel#subtitleLabel {
                font-size: 13px;
                color: #adadb8;
            }

            /* Menu */
            QMenu {
                background-color: #1f1f23;
                border: 1px solid #3d3d3d;
                border-radius: 8px;
                padding: 6px;
            }
            QMenu::item {
                padding: 8px 24px;
                border-radius: 4px;
            }
            QMenu::item:selected {
                background-color: #9147ff;
            }
            QMenu::separator {
                height: 1px;
                background-color: #3d3d3d;
                margin: 6px 12px;
            }

            /* Tooltips */
            QToolTip {
                background-color: #1f1f23;
                color: #efeff1;
                border: 1px solid #3d3d3d;
                border-radius: 4px;
                padding: 6px 10px;
            }

            /* Stacked widget */
            QStackedWidget {
                background-color: #18181b;
            }
        )");
}

void MainWindow::createChatWidget(int index)
{
    if (m_chatWidgets.contains(index)) {
        return;
    }

    ChatWidget* widget = new ChatWidget(index, m_splitContainer);
    widget->hide();  // Hide initially until shown by setCurrentTab

    connect(widget, &ChatWidget::messageSent, this, &MainWindow::onMessageSent);
    connect(widget, &ChatWidget::replySent, this, &MainWindow::onReplySent);

    m_chatWidgets.insert(index, widget);
    m_splitContainer->setChatWidget(index, widget);

    // Load existing messages
    ChatTabManager* manager = ChatTabManager::instance();
    const ChatTab* tab = manager->tab(index);
    if (tab) {
        ConnectionKey key = tab->primaryConnectionKey();
        Channel channel = manager->getChannelForConnection(key);

        // Set channel info for badge lookups and emote picker
        // Use channel name for Kick since emote API needs slug
        QString emoteChannelId = (channel.platform() == PlatformType::Kick) ? channel.name() : channel.id();
        widget->setChannelName(channel.name());
        widget->setChannelId(emoteChannelId);
        widget->setAccountId(tab->accountId);
        widget->setPlatform(channel.platform());

        // Hide input for anonymous (not logged in) channels
        widget->setAnonymous(tab->accountId == 0);

        for (const ChatMessage& msg : tab->messages()) {
            widget->addMessage(msg);
        }

        // Get connection state from connection manager
        const ChatConnection* conn = ChatConnectionManager::instance()->getConnection(key);
        if (conn) {
            widget->setConnectionState(conn->state);
        }
    }
}

void MainWindow::onTabOpened(int index)
{
    ChatTabManager* manager = ChatTabManager::instance();
    const ChatTab* tab = manager->tab(index);
    if (!tab) return;

    Channel channel = manager->getChannelForConnection(tab->primaryConnectionKey());
    m_tabBar->addTab(channel, tab->accountColor);
    m_sidebar->addChannel(index, channel, tab->accountColor);
    createChatWidget(index);
}

void MainWindow::onTabClosed(int index)
{
    m_tabBar->removeTab(index);
    // Note: No longer removing channel from sidebar - channels persist independently
    // The ChannelStore is notified by ChatTabManager and will update the sidebar via signals

    if (m_chatWidgets.contains(index)) {
        ChatWidget* widget = m_chatWidgets.take(index);
        m_splitContainer->removeChatWidget(index);
        widget->deleteLater();
    }

    // Re-map indices for widgets with higher indices
    QHash<int, ChatWidget*> newWidgets;
    for (auto it = m_chatWidgets.begin(); it != m_chatWidgets.end(); ++it) {
        int oldIndex = it.key();
        if (oldIndex > index) {
            newWidgets.insert(oldIndex - 1, it.value());
        } else {
            newWidgets.insert(oldIndex, it.value());
        }
    }
    m_chatWidgets = newWidgets;
}

void MainWindow::onTabMoved(int from, int to)
{
    // Note: Don't call m_tabBar->moveTab() here - the tab bar already moved
    // the tab (that's what triggered this signal chain). We only need to
    // update our widget mapping.

    // Re-map chat widgets
    QHash<int, ChatWidget*> newWidgets;
    for (auto it = m_chatWidgets.begin(); it != m_chatWidgets.end(); ++it) {
        int oldIndex = it.key();
        int newIndex = oldIndex;

        if (oldIndex == from) {
            newIndex = to;
        } else if (from < to && oldIndex > from && oldIndex <= to) {
            newIndex = oldIndex - 1;
        } else if (from > to && oldIndex >= to && oldIndex < from) {
            newIndex = oldIndex + 1;
        }

        newWidgets.insert(newIndex, it.value());
    }
    m_chatWidgets = newWidgets;

    // Re-map split container's widget indices
    m_splitContainer->moveChatWidget(from, to);

    // Note: Sidebar ordering is independent from tabs - don't update sidebar here
}

void MainWindow::onTabUpdated(int index)
{
    ChatTabManager* manager = ChatTabManager::instance();
    const ChatTab* tab = manager->tab(index);
    if (!tab) return;

    // Update account color in tab bar and sidebar
    m_tabBar->setTabAccountColor(index, tab->accountColor);
    m_sidebar->updateChannelAccountColor(index, tab->accountColor);

    // Update anonymous state in chat widget
    if (m_chatWidgets.contains(index)) {
        m_chatWidgets[index]->setAnonymous(tab->accountId == 0);
    }
}

void MainWindow::onActiveTabChanged(int index)
{
    if (index >= 0 && index < m_tabBar->count()) {
        m_tabBar->setCurrentIndex(index);
    }
}

void MainWindow::onMessageReceived(int tabIndex, const ConnectionKey& key, const ChatMessage& message)
{
    Q_UNUSED(key)  // TODO: Route to specific pane in split mode
    if (m_chatWidgets.contains(tabIndex)) {
        m_chatWidgets[tabIndex]->addMessage(message);
    }
}

void MainWindow::onEventReceived(int tabIndex, const ConnectionKey& key, ChatEventPtr event)
{
    Q_UNUSED(key)  // TODO: Route to specific pane in split mode
    if (m_chatWidgets.contains(tabIndex)) {
        m_chatWidgets[tabIndex]->handleEvent(event);
    }
}

void MainWindow::onConnectionStateChanged(int tabIndex, const ConnectionKey& key, ConnectionState state)
{
    Q_UNUSED(key)  // TODO: Route to specific pane in split mode
    m_tabBar->updateConnectionState(tabIndex, state);
    m_sidebar->updateConnectionState(tabIndex, state);

    if (m_chatWidgets.contains(tabIndex)) {
        m_chatWidgets[tabIndex]->setConnectionState(state);
    }
}

void MainWindow::onMessagesUpdated(int tabIndex, const ConnectionKey& key)
{
    // Emotes were loaded - refresh all messages in this tab
    if (m_chatWidgets.contains(tabIndex)) {
        ChatTabManager* manager = ChatTabManager::instance();
        const QList<ChatMessage>& messages = ChatConnectionManager::instance()->messages(key);
        m_chatWidgets[tabIndex]->refreshMessages(messages);
    }
}

void MainWindow::onChannelInfoUpdated(int tabIndex, const ConnectionKey& key, const QUrl& profileImageUrl, bool isLive, int viewerCount)
{
    // Update sidebar with channel info (profile pic, live status, viewer count)
    m_sidebar->updateChannelInfo(tabIndex, profileImageUrl, isLive, viewerCount);

    // Update tab bar with live status
    ChatTabManager* manager = ChatTabManager::instance();
    Channel channel = manager->getChannelForConnection(key);
    channel.setLive(isLive);
    channel.setViewerCount(viewerCount);
    m_tabBar->updateTab(tabIndex, channel);
}

void MainWindow::onChannelSelected(int tabIndex)
{
    ChatTabManager::instance()->setActiveTabIndex(tabIndex);
    m_tabBar->setCurrentIndex(tabIndex);
    m_splitContainer->setCurrentTab(tabIndex);
    m_sidebar->setActiveChannel(tabIndex);
}

void MainWindow::onAddChannelClicked()
{
    JoinChannelDialog dialog(this);
    if (dialog.exec() == QDialog::Accepted) {
        QString channelName = dialog.channelName();
        PlatformType platform = dialog.selectedPlatform();
        int accountId = dialog.selectedAccountId();

        if (platform == PlatformType::Twitch) {
            lookupTwitchUserAndOpenTab(channelName, platform, accountId);
        } else if (platform == PlatformType::Kick) {
            lookupKickUserAndOpenTab(channelName, platform, accountId);
        } else {
            // For other platforms, use channel name as ID
            ChatTabManager::instance()->openTab(platform, channelName, channelName, accountId);
        }
    }
}

void MainWindow::lookupTwitchUserAndOpenTab(const QString& channelName, PlatformType platform, int accountId)
{
    QNetworkRequest request(QUrl(PROXY_URL + "/twitch/users/" + channelName.toLower()));
    QNetworkReply* reply = m_networkManager->get(request);

    connect(reply, &QNetworkReply::finished, this, [this, reply, channelName, platform, accountId]() {
        reply->deleteLater();

        QString channelId = channelName; // Fallback to name if lookup fails
        QUrl profileImageUrl;

        if (reply->error() == QNetworkReply::NoError) {
            QJsonDocument doc = QJsonDocument::fromJson(reply->readAll());
            QJsonObject user = doc.object();
            if (user.contains("id")) {
                channelId = user["id"].toString();
                qCDebug(lcUI) << "Resolved" << channelName << "to Twitch ID:" << channelId;
            }
            if (user.contains("profile_image_url")) {
                profileImageUrl = QUrl(user["profile_image_url"].toString());
            }
        } else {
            qWarning() << "Failed to lookup Twitch user" << channelName << ":" << reply->errorString();
        }

        ChatTabManager::instance()->openTab(platform, channelId, channelName, accountId, profileImageUrl);
    });
}

void MainWindow::lookupKickUserAndOpenTab(const QString& channelName, PlatformType platform, int accountId)
{
    QString url = "https://kick.com/api/v2/channels/" + channelName.toLower();

    CurlMultiHandler::instance()->getImpersonated(url, [this, channelName, platform, accountId](CURLcode code, const std::string& response) {
        QString channelId = channelName; // Fallback to name if lookup fails
        QUrl profileImageUrl;

        if (code == CURLE_OK) {
            QJsonDocument doc = QJsonDocument::fromJson(QByteArray::fromStdString(response));
            QJsonObject obj = doc.object();
            if (obj.contains("id")) {
                channelId = QString::number(obj["id"].toInt());
                qCDebug(lcUI) << "Resolved" << channelName << "to Kick ID:" << channelId;
            }
            if (obj.contains("user")) {
                QString profilePic = obj["user"].toObject()["profile_pic"].toString();
                if (!profilePic.isEmpty()) {
                    profileImageUrl = QUrl(profilePic);
                }
            }
        } else {
            qWarning() << "Failed to lookup Kick user" << channelName << ":" << curl_easy_strerror(code);
        }

        // Must invoke on main thread since curl callback may be on different thread
        QMetaObject::invokeMethod(this, [=]() {
            ChatTabManager::instance()->openTab(platform, channelId, channelName, accountId, profileImageUrl);
        }, Qt::QueuedConnection);
    }, "chrome136");
}

void MainWindow::onSettingsClicked()
{
    SettingsDialog dialog(this);
    connect(&dialog, &SettingsDialog::accountRemoved, m_sidebar, &ChannelSidebar::refreshAccounts);
    connect(&dialog, &SettingsDialog::accountColorChanged, this, [this](int accountId, const QColor& color) {
        // Update tab manager
        ChatTabManager::instance()->updateAccountColor(accountId, color);
        // Update sidebar
        m_sidebar->updateAccountColor(accountId, color);
        // Update tab bar
        for (int i = 0; i < ChatTabManager::instance()->tabCount(); ++i) {
            const ChatTab* tab = ChatTabManager::instance()->tab(i);
            if (tab && tab->accountId == accountId) {
                m_tabBar->setTabAccountColor(i, color);
            }
        }
    });
    dialog.exec();
}

void MainWindow::onTabCloseRequested(int index)
{
    if (SettingsManager::instance()->tabCloseHides()) {
        ChatTabManager::instance()->hideTab(index);
    } else {
        ChatTabManager::instance()->closeTab(index);
    }
}

void MainWindow::onTabHideRequested(int index)
{
    ChatTabManager::instance()->hideTab(index);
}

void MainWindow::onTabHidden(int index)
{
    // Remove tab from tab bar (but don't destroy chat widget or unsubscribe)
    m_tabBar->removeTab(index);

    if (m_chatWidgets.contains(index)) {
        ChatWidget* widget = m_chatWidgets.take(index);
        m_splitContainer->removeChatWidget(index);
        widget->deleteLater();
    }

    // Re-map indices for widgets with higher indices
    QHash<int, ChatWidget*> newWidgets;
    for (auto it = m_chatWidgets.begin(); it != m_chatWidgets.end(); ++it) {
        int oldIndex = it.key();
        if (oldIndex > index) {
            newWidgets.insert(oldIndex - 1, it.value());
        } else {
            newWidgets.insert(oldIndex, it.value());
        }
    }
    m_chatWidgets = newWidgets;
}

void MainWindow::onTabShown(int index)
{
    // Tab was restored from hidden state - tabOpened already handled UI creation
    // Just ensure it's activated
    Q_UNUSED(index)
}

void MainWindow::onFavoriteToggled(int index, bool favorite)
{
    ChatTabManager::instance()->setChannelFavorite(index, favorite);
    m_tabBar->setTabFavorite(index, favorite);
    m_sidebar->setChannelFavorite(index, favorite);
}

void MainWindow::onCurrentTabChanged(int index)
{
    ChatTabManager::instance()->setActiveTabIndex(index);
    m_sidebar->setActiveChannel(index);
    m_splitContainer->setCurrentTab(index);
}

void MainWindow::onMessageSent(const QString& message)
{
    int index = m_tabBar->currentIndex();
    ChatTabManager* manager = ChatTabManager::instance();
    const ChatTab* tab = manager->tab(index);
    if (tab) {
        manager->sendMessage(index, tab->primaryConnectionKey(), message);
    }
}

void MainWindow::onReplySent(const QString& message, const QString& replyToId)
{
    int index = m_tabBar->currentIndex();
    ChatTabManager* manager = ChatTabManager::instance();
    const ChatTab* tab = manager->tab(index);
    if (tab) {
        manager->sendReply(index, tab->primaryConnectionKey(), message, replyToId);
    }
}

void MainWindow::closeEvent(QCloseEvent* event)
{
    saveWindowState();
#ifdef HAVE_MULTIMEDIA
    // Close all player windows when the main window closes
    StreamPlayerManager::instance()->closeAllWindows();
#endif
    event->accept();
}
