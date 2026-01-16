#include "main_window.h"
#include "core/logging.h"
#include "join_channel_dialog.h"
#include "add_account_dialog.h"
#include "settings_dialog.h"
#ifdef HAVE_MULTIMEDIA
#include "player/stream_player_window.h"
#endif
#include "services/chat_tab_manager.h"
#include "services/settings_manager.h"
#include "services/curl_multi_handler.h"
#include "database/database.h"
#include <QVBoxLayout>
#include <QApplication>
#include <QCloseEvent>
#include <QLabel>
#include <QMessageBox>
#include <QShortcut>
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

    // Set active tab - need to update both tab bar and chat stack
    int activeIndex = manager->activeTabIndex();
    if (activeIndex >= 0 && m_chatWidgets.contains(activeIndex)) {
        m_tabBar->setCurrentIndex(activeIndex);
        m_chatStack->setCurrentWidget(m_chatWidgets[activeIndex]);
        m_sidebar->setActiveChannel(activeIndex);
    }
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

    // Chat stack
    m_chatStack = new QStackedWidget(m_chatArea);
    chatLayout->addWidget(m_chatStack, 1);

    // Empty state
    QLabel* emptyLabel = new QLabel("No channels open.\nClick '+ Join Channel' to get started.", m_chatStack);
    emptyLabel->setAlignment(Qt::AlignCenter);
    emptyLabel->setStyleSheet("color: #888888; font-size: 14px;");
    m_chatStack->addWidget(emptyLabel);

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
    connect(m_sidebar, &ChannelSidebar::channelMoved, this, [this](int from, int to) {
        // When sidebar initiates the move, update the tab bar
        // FlowTabBar::moveTab emits tabMoved which triggers manager->moveTab
        // which in turn triggers onTabMoved to update the sidebar
        m_tabBar->moveTab(from, to);
    });
    connect(m_sidebar, &ChannelSidebar::liveStatusChanged, this, [this](int tabIndex, bool isLive, int viewerCount) {
        // Update tab bar when sidebar fetches stream status
        ChatTabManager* manager = ChatTabManager::instance();
        const ChatTab* tab = manager->tab(tabIndex);
        if (tab) {
            Channel updatedChannel = tab->channel;
            updatedChannel.setLive(isLive);
            updatedChannel.setViewerCount(viewerCount);
            m_tabBar->updateTab(tabIndex, updatedChannel);
        }
    });
#ifdef HAVE_MULTIMEDIA
    connect(m_sidebar, &ChannelSidebar::openPlayerRequested, this, [](int tabIndex) {
        qCDebug(lcUI) << "[Player] openPlayerRequested received for tab" << tabIndex;
        ChatTabManager* manager = ChatTabManager::instance();
        const ChatTab* tab = manager->tab(tabIndex);
        if (tab) {
            qCDebug(lcUI) << "[Player] Opening player for channel:" << tab->channel.name();
            StreamPlayerManager::instance()->openPlayer(tab->channel, tab->channel.platform());
        } else {
            qCDebug(lcUI) << "[Player] Tab not found!";
        }
    });
    qCDebug(lcUI) << "[Player] Player signal connected (HAVE_MULTIMEDIA defined)";
#else
    qCDebug(lcUI) << "[Player] Player NOT enabled (HAVE_MULTIMEDIA not defined)";
#endif

    // Tab bar signals
    connect(m_tabBar, &FlowTabBar::tabCloseRequested, this, &MainWindow::onTabCloseRequested);
    connect(m_tabBar, &FlowTabBar::favoriteToggled, this, &MainWindow::onFavoriteToggled);
    connect(m_tabBar, &FlowTabBar::currentChanged, this, &MainWindow::onCurrentTabChanged);
    connect(m_tabBar, &FlowTabBar::tabMoved, manager, &ChatTabManager::moveTab);
#ifdef HAVE_MULTIMEDIA
    connect(m_tabBar, &FlowTabBar::openInPlayerRequested, this, [this](int tabIndex) {
        qCDebug(lcUI) << "[Player] openInPlayerRequested from tab bar for tab" << tabIndex;
        ChatTabManager* manager = ChatTabManager::instance();
        const ChatTab* tab = manager->tab(tabIndex);
        if (!tab) {
            qCDebug(lcUI) << "[Player] Tab not found!";
            return;
        }
        if (tab->channel.platform() != PlatformType::Twitch && tab->channel.platform() != PlatformType::Kick) {
            qCDebug(lcUI) << "[Player] Not a Twitch or Kick channel, showing message";
            QMessageBox::information(this, "Video Player",
                "Video player is currently only supported for Twitch and Kick channels.");
            return;
        }
        qCDebug(lcUI) << "[Player] Opening player for:" << tab->channel.name();
        StreamPlayerManager::instance()->openPlayer(tab->channel, tab->channel.platform());
    });

    // Keyboard shortcut Ctrl+P to open current tab in video player
    QShortcut* playerShortcut = new QShortcut(QKeySequence("Ctrl+P"), this);
    connect(playerShortcut, &QShortcut::activated, this, [this]() {
        int currentIndex = m_tabBar->currentIndex();
        if (currentIndex < 0) return;

        ChatTabManager* manager = ChatTabManager::instance();
        const ChatTab* tab = manager->tab(currentIndex);
        if (!tab) return;

        if (tab->channel.platform() != PlatformType::Twitch && tab->channel.platform() != PlatformType::Kick) {
            QMessageBox::information(this, "Video Player",
                "Video player is currently only supported for Twitch and Kick channels.");
            return;
        }

        qCDebug(lcUI) << "[Player] Keyboard shortcut opening player for:" << tab->channel.name();
        StreamPlayerManager::instance()->openPlayer(tab->channel, tab->channel.platform());
    });
#endif

    // Settings changes
    connect(SettingsManager::instance(), &SettingsManager::darkModeChanged, this, [this](bool) {
        applyTheme();
    });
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
}

void MainWindow::applyTheme()
{
    bool dark = SettingsManager::instance()->isDarkMode();

    if (dark) {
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
    } else {
        // Light theme
        qApp->setStyleSheet(R"(
            QWidget {
                background-color: #ffffff;
                color: #0e0e10;
                font-family: 'Inter', 'Segoe UI', 'Roboto', sans-serif;
                font-size: 13px;
            }
            QScrollArea {
                border: none;
                background-color: #f7f7f8;
            }
            QTabBar::tab {
                background-color: transparent;
                color: #53535f;
                padding: 10px 20px;
                border: none;
                border-bottom: 2px solid transparent;
            }
            QTabBar::tab:selected {
                color: #0e0e10;
                border-bottom: 2px solid #9147ff;
            }
            QLineEdit {
                background-color: #f7f7f8;
                border: 2px solid #dedee3;
                border-radius: 6px;
                padding: 10px 14px;
            }
            QLineEdit:focus {
                border-color: #9147ff;
            }
            QPushButton {
                background-color: #9147ff;
                color: white;
                border: none;
                border-radius: 6px;
                padding: 10px 16px;
                font-weight: 600;
            }
            QPushButton:hover {
                background-color: #772ce8;
            }
            QListWidget {
                background-color: #ffffff;
                border: none;
            }
            QListWidget::item:hover {
                background-color: #f7f7f8;
            }
            QListWidget::item:selected {
                background-color: #efeff1;
            }
        )");
    }
}

void MainWindow::createChatWidget(int index)
{
    if (m_chatWidgets.contains(index)) {
        return;
    }

    ChatWidget* widget = new ChatWidget(index, m_chatStack);

    connect(widget, &ChatWidget::messageSent, this, &MainWindow::onMessageSent);
    connect(widget, &ChatWidget::replySent, this, &MainWindow::onReplySent);

    m_chatWidgets.insert(index, widget);
    m_chatStack->addWidget(widget);

    // Load existing messages
    ChatTabManager* manager = ChatTabManager::instance();
    const ChatTab* tab = manager->tab(index);
    if (tab) {
        // Set channel name for badge lookups
        widget->setChannelName(tab->channel.name());

        // Hide input for anonymous (not logged in) channels
        widget->setAnonymous(tab->accountId == 0);

        for (const ChatMessage& msg : tab->messages) {
            widget->addMessage(msg);
        }
        widget->setConnectionState(tab->connectionState);
    }
}

void MainWindow::onTabOpened(int index)
{
    ChatTabManager* manager = ChatTabManager::instance();
    const ChatTab* tab = manager->tab(index);
    if (!tab) return;

    m_tabBar->addTab(tab->channel, tab->accountColor);
    m_sidebar->addChannel(index, tab->channel, tab->accountColor);
    createChatWidget(index);
}

void MainWindow::onTabClosed(int index)
{
    m_tabBar->removeTab(index);
    m_sidebar->removeChannel(index);

    if (m_chatWidgets.contains(index)) {
        ChatWidget* widget = m_chatWidgets.take(index);
        m_chatStack->removeWidget(widget);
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

    // Also update sidebar order
    m_sidebar->moveChannel(from, to);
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

void MainWindow::onMessageReceived(int tabIndex, const ChatMessage& message)
{
    if (m_chatWidgets.contains(tabIndex)) {
        m_chatWidgets[tabIndex]->addMessage(message);
    }
}

void MainWindow::onEventReceived(int tabIndex, ChatEventPtr event)
{
    if (m_chatWidgets.contains(tabIndex)) {
        m_chatWidgets[tabIndex]->handleEvent(event);
    }
}

void MainWindow::onConnectionStateChanged(int tabIndex, ConnectionState state)
{
    m_tabBar->updateConnectionState(tabIndex, state);
    m_sidebar->updateConnectionState(tabIndex, state);

    if (m_chatWidgets.contains(tabIndex)) {
        m_chatWidgets[tabIndex]->setConnectionState(state);
    }
}

void MainWindow::onMessagesUpdated(int tabIndex)
{
    // Emotes were loaded - refresh all messages in this tab
    if (m_chatWidgets.contains(tabIndex)) {
        ChatTabManager* manager = ChatTabManager::instance();
        const ChatTab* tab = manager->tab(tabIndex);
        if (tab) {
            m_chatWidgets[tabIndex]->refreshMessages(tab->messages);
        }
    }
}

void MainWindow::onChannelInfoUpdated(int tabIndex, const QUrl& profileImageUrl, bool isLive, int viewerCount)
{
    // Update sidebar with channel info (profile pic, live status, viewer count)
    m_sidebar->updateChannelInfo(tabIndex, profileImageUrl, isLive, viewerCount);

    // Update tab bar with live status
    ChatTabManager* manager = ChatTabManager::instance();
    const ChatTab* tab = manager->tab(tabIndex);
    if (tab) {
        Channel updatedChannel = tab->channel;
        updatedChannel.setLive(isLive);
        updatedChannel.setViewerCount(viewerCount);
        m_tabBar->updateTab(tabIndex, updatedChannel);
    }
}

void MainWindow::onChannelSelected(int tabIndex)
{
    ChatTabManager::instance()->setActiveTabIndex(tabIndex);
    m_tabBar->setCurrentIndex(tabIndex);
    // Use setCurrentWidget since index 0 in stack is the empty state label
    if (m_chatWidgets.contains(tabIndex)) {
        m_chatStack->setCurrentWidget(m_chatWidgets[tabIndex]);
    }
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
    ChatTabManager::instance()->closeTab(index);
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

    if (index >= 0 && m_chatWidgets.contains(index)) {
        m_chatStack->setCurrentWidget(m_chatWidgets[index]);
    } else {
        m_chatStack->setCurrentIndex(0); // Empty state
    }
}

void MainWindow::onMessageSent(const QString& message)
{
    int index = m_tabBar->currentIndex();
    ChatTabManager::instance()->sendMessage(index, message);
}

void MainWindow::onReplySent(const QString& message, const QString& replyToId)
{
    int index = m_tabBar->currentIndex();
    ChatTabManager::instance()->sendReply(index, message, replyToId);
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
