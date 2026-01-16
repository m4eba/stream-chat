#include "channel_sidebar.h"
#include "core/logging.h"
#include "services/account_manager.h"
#include "services/chat_tab_manager.h"
#include "services/settings_manager.h"
#include "database/channel_dao.h"
#include <QPainter>
#include <QPainterPath>
#include <QMouseEvent>
#include <QContextMenuEvent>
#include <QMenu>
#include <QNetworkRequest>
#include <QNetworkReply>
#include <QJsonDocument>
#include <QJsonArray>
#include <QJsonObject>
#include <QDrag>
#include <QMimeData>
#include <QApplication>
#include <QIcon>
#include <QDragEnterEvent>
#include <QDropEvent>

const QString ChannelSidebar::PROXY_URL = "http://localhost:8688";

ChannelSidebar::ChannelSidebar(QWidget* parent)
    : QWidget(parent)
    , m_networkManager(new QNetworkAccessManager(this))
    , m_streamStatusTimer(new QTimer(this))
{
    setupUi();

    // Update stream statuses every 60 seconds
    connect(m_streamStatusTimer, &QTimer::timeout, this, &ChannelSidebar::onStreamStatusUpdate);
    m_streamStatusTimer->start(60000);

    refreshAccounts();
}

void ChannelSidebar::setupUi()
{
    setMinimumWidth(200);
    setMaximumWidth(400);
    setStyleSheet("background-color: #18181b;");

    m_mainLayout = new QVBoxLayout(this);
    m_mainLayout->setContentsMargins(0, 0, 0, 0);
    m_mainLayout->setSpacing(0);

    // Channels header
    QWidget* channelsHeader = new QWidget(this);
    channelsHeader->setFixedHeight(32);
    channelsHeader->setStyleSheet("background: transparent;");
    QHBoxLayout* channelsHeaderLayout = new QHBoxLayout(channelsHeader);
    channelsHeaderLayout->setContentsMargins(16, 8, 16, 4);

    QLabel* channelsLabel = new QLabel("CHANNELS", channelsHeader);
    channelsLabel->setStyleSheet("color: #71717a; font-size: 11px; font-weight: bold; letter-spacing: 1px; background: transparent; border: none;");
    channelsHeaderLayout->addWidget(channelsLabel);
    channelsHeaderLayout->addStretch();

    m_mainLayout->addWidget(channelsHeader);

    // Filter panel
    m_filterWidget = new QWidget(this);
    m_filterWidget->setStyleSheet("background-color: rgba(31, 31, 35, 0.5); border-bottom: 1px solid #2f2f35;");
    QVBoxLayout* filterLayout = new QVBoxLayout(m_filterWidget);
    filterLayout->setContentsMargins(12, 12, 12, 12);
    filterLayout->setSpacing(8);

    // Search bar
    m_searchEdit = new QLineEdit(m_filterWidget);
    m_searchEdit->setPlaceholderText("Search channels...");
    m_searchEdit->setStyleSheet(
        "QLineEdit { background-color: #27272a; border: 1px solid #3f3f46; border-radius: 6px; "
        "padding: 6px 10px; color: #efeff1; font-size: 12px; }"
        "QLineEdit:focus { border: 1px solid #9147ff; }"
        "QLineEdit::placeholder { color: #71717a; }"
    );
    connect(m_searchEdit, &QLineEdit::textChanged, this, &ChannelSidebar::onSearchTextChanged);
    filterLayout->addWidget(m_searchEdit);

    // Filter buttons row
    QHBoxLayout* filterButtonsLayout = new QHBoxLayout();
    filterButtonsLayout->setSpacing(6);

    auto createFilterButton = [this](const QString& text) {
        QPushButton* btn = new QPushButton(text, m_filterWidget);
        btn->setCheckable(true);
        btn->setStyleSheet(
            "QPushButton { background-color: #27272a; color: #a1a1aa; border: 1px solid #3f3f46; "
            "border-radius: 12px; padding: 4px 10px; font-size: 11px; }"
            "QPushButton:hover { background-color: #3f3f46; }"
            "QPushButton:checked { background-color: rgba(145, 71, 255, 0.2); color: #a78bfa; border-color: #9147ff; }"
        );
        return btn;
    };

    m_filterAll = createFilterButton("All (0)");
    m_filterAll->setChecked(true);
    m_filterLive = createFilterButton("Live (0)");
    m_filterLive->setStyleSheet(
        "QPushButton { background-color: #27272a; color: #a1a1aa; border: 1px solid #3f3f46; "
        "border-radius: 12px; padding: 4px 10px; font-size: 11px; }"
        "QPushButton:hover { background-color: #3f3f46; }"
        "QPushButton:checked { background-color: rgba(239, 68, 68, 0.2); color: #ef4444; border-color: #ef4444; }"
    );
    m_filterOffline = createFilterButton("Offline (0)");
    m_filterFavorites = createFilterButton("★ (0)");
    m_filterFavorites->setStyleSheet(
        "QPushButton { background-color: #27272a; color: #a1a1aa; border: 1px solid #3f3f46; "
        "border-radius: 12px; padding: 4px 10px; font-size: 11px; }"
        "QPushButton:hover { background-color: #3f3f46; }"
        "QPushButton:checked { background-color: rgba(251, 191, 36, 0.2); color: #fbbf24; border-color: #fbbf24; }"
    );

    connect(m_filterAll, &QPushButton::clicked, this, [this]() { onFilterChanged(ChannelFilter::All); });
    connect(m_filterLive, &QPushButton::clicked, this, [this]() { onFilterChanged(ChannelFilter::Live); });
    connect(m_filterOffline, &QPushButton::clicked, this, [this]() { onFilterChanged(ChannelFilter::Offline); });
    connect(m_filterFavorites, &QPushButton::clicked, this, [this]() { onFilterChanged(ChannelFilter::Favorites); });

    filterButtonsLayout->addWidget(m_filterAll);
    filterButtonsLayout->addWidget(m_filterLive);
    filterButtonsLayout->addWidget(m_filterOffline);
    filterButtonsLayout->addWidget(m_filterFavorites);
    filterButtonsLayout->addStretch();

    filterLayout->addLayout(filterButtonsLayout);
    m_mainLayout->addWidget(m_filterWidget);

    // Create splitter for channels and accounts
    m_sidebarSplitter = new QSplitter(Qt::Vertical, this);
    m_sidebarSplitter->setStyleSheet(
        "QSplitter { background: transparent; }"
        "QSplitter::handle { background-color: #2f2f35; height: 4px; }"
        "QSplitter::handle:hover { background-color: #9147ff; }"
    );
    m_sidebarSplitter->setHandleWidth(4);

    // Top section: Channels
    QWidget* channelsSection = new QWidget();
    channelsSection->setStyleSheet("background: transparent;");
    QVBoxLayout* channelsSectionLayout = new QVBoxLayout(channelsSection);
    channelsSectionLayout->setContentsMargins(0, 0, 0, 0);
    channelsSectionLayout->setSpacing(0);

    // Channel scroll area
    m_channelScrollArea = new QScrollArea();
    m_channelScrollArea->setWidgetResizable(true);
    m_channelScrollArea->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_channelScrollArea->setStyleSheet(
        "QScrollArea { border: none; background: transparent; }"
        "QScrollBar:vertical { background: #18181b; width: 8px; }"
        "QScrollBar::handle:vertical { background: #3f3f46; border-radius: 4px; min-height: 20px; }"
        "QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height: 0; }"
    );

    m_channelContainer = new QWidget();
    m_channelContainer->setStyleSheet("background: transparent;");
    m_channelLayout = new QVBoxLayout(m_channelContainer);
    m_channelLayout->setContentsMargins(0, 8, 0, 8);
    m_channelLayout->setSpacing(2);
    m_channelLayout->addStretch();

    // Enable drag and drop
    setAcceptDrops(true);
    m_channelContainer->setAcceptDrops(true);
    m_channelScrollArea->setAcceptDrops(true);
    m_channelScrollArea->viewport()->setAcceptDrops(true);

    // Install event filter to handle drag events from scroll area
    m_channelContainer->installEventFilter(this);
    m_channelScrollArea->viewport()->installEventFilter(this);

    // Create drop indicator (hidden by default)
    m_dropIndicator = new QWidget(m_channelContainer);
    m_dropIndicator->setFixedHeight(3);
    m_dropIndicator->setStyleSheet("background-color: #9147ff; border-radius: 1px;");
    m_dropIndicator->hide();

    m_channelScrollArea->setWidget(m_channelContainer);
    channelsSectionLayout->addWidget(m_channelScrollArea, 1);

    // Add Channel button
    m_addButton = new QPushButton("+ Add Channel", channelsSection);
    m_addButton->setStyleSheet(
        "QPushButton { color: #9147ff; background: transparent; border: none; font-size: 12px; "
        "padding: 8px 16px; text-align: left; }"
        "QPushButton:hover { background-color: rgba(145, 71, 255, 0.1); }"
    );
    connect(m_addButton, &QPushButton::clicked, this, &ChannelSidebar::addChannelClicked);
    channelsSectionLayout->addWidget(m_addButton);

    m_sidebarSplitter->addWidget(channelsSection);

    // Bottom section: Accounts
    m_accountsWidget = new QWidget();
    m_accountsWidget->setStyleSheet("background-color: transparent;");
    QVBoxLayout* accountsMainLayout = new QVBoxLayout(m_accountsWidget);
    accountsMainLayout->setContentsMargins(0, 0, 0, 0);
    accountsMainLayout->setSpacing(0);

    // Accounts header
    QWidget* accountsHeader = new QWidget();
    accountsHeader->setFixedHeight(32);
    accountsHeader->setStyleSheet("background: transparent;");
    QHBoxLayout* accountsHeaderLayout = new QHBoxLayout(accountsHeader);
    accountsHeaderLayout->setContentsMargins(16, 8, 16, 4);

    m_accountsLabel = new QLabel("ACCOUNTS", accountsHeader);
    m_accountsLabel->setStyleSheet("color: #71717a; font-size: 11px; font-weight: bold; letter-spacing: 1px; background: transparent; border: none;");
    accountsHeaderLayout->addWidget(m_accountsLabel);
    accountsHeaderLayout->addStretch();

    accountsMainLayout->addWidget(accountsHeader);

    // Accounts scroll area
    QScrollArea* accountsScrollArea = new QScrollArea();
    accountsScrollArea->setWidgetResizable(true);
    accountsScrollArea->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    accountsScrollArea->setStyleSheet(
        "QScrollArea { border: none; background: transparent; }"
        "QScrollBar:vertical { background: #18181b; width: 8px; }"
        "QScrollBar::handle:vertical { background: #3f3f46; border-radius: 4px; min-height: 20px; }"
        "QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height: 0; }"
    );

    m_accountsContainer = new QWidget();
    m_accountsContainer->setStyleSheet("background: transparent;");
    m_accountsLayout = new QVBoxLayout(m_accountsContainer);
    m_accountsLayout->setContentsMargins(8, 0, 8, 8);
    m_accountsLayout->setSpacing(2);
    m_accountsLayout->addStretch();

    accountsScrollArea->setWidget(m_accountsContainer);
    accountsMainLayout->addWidget(accountsScrollArea, 1);

    // Add Account button
    m_addAccountButton = new QPushButton("+ Add Account", m_accountsWidget);
    m_addAccountButton->setStyleSheet(
        "QPushButton { color: #9147ff; background: transparent; border: none; font-size: 12px; "
        "padding: 8px 16px; text-align: left; }"
        "QPushButton:hover { background-color: rgba(145, 71, 255, 0.1); }"
    );
    connect(m_addAccountButton, &QPushButton::clicked, this, &ChannelSidebar::addAccountClicked);
    accountsMainLayout->addWidget(m_addAccountButton);

    m_sidebarSplitter->addWidget(m_accountsWidget);

    // Restore splitter state or set default sizes
    QByteArray splitterState = SettingsManager::instance()->sidebarSplitterState();
    if (!splitterState.isEmpty()) {
        m_sidebarSplitter->restoreState(splitterState);
    } else {
        m_sidebarSplitter->setSizes({400, 150});
    }

    m_mainLayout->addWidget(m_sidebarSplitter, 1);

    // Footer with settings button
    m_footerWidget = new QWidget(this);
    m_footerWidget->setFixedHeight(48);
    m_footerWidget->setStyleSheet("background-color: #1f1f23; border-top: 1px solid #2f2f35;");
    QHBoxLayout* footerLayout = new QHBoxLayout(m_footerWidget);
    footerLayout->setContentsMargins(12, 0, 12, 0);

    m_settingsButton = new QPushButton("⚙  Settings", m_footerWidget);
    m_settingsButton->setStyleSheet(
        "QPushButton { color: #a1a1aa; background: transparent; border: 1px solid #3f3f46; font-size: 13px; padding: 10px; text-align: center; border-radius: 6px; }"
        "QPushButton:hover { color: #efeff1; background-color: #2f2f35; border-color: #52525b; }"
    );
    m_settingsButton->setToolTip("Open Settings");
    m_settingsButton->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    connect(m_settingsButton, &QPushButton::clicked, this, &ChannelSidebar::settingsClicked);

    footerLayout->addWidget(m_settingsButton);

    m_mainLayout->addWidget(m_footerWidget);
}

void ChannelSidebar::addChannel(int tabIndex, const Channel& channel, const QColor& accountColor)
{
    if (m_channelTiles.contains(tabIndex)) {
        updateChannel(tabIndex, channel);
        return;
    }

    ChannelTileWidget* tile = new ChannelTileWidget(tabIndex, channel, accountColor, m_channelContainer);
    connect(tile, &ChannelTileWidget::clicked, this, &ChannelSidebar::onChannelClicked);
    connect(tile, &ChannelTileWidget::favoriteClicked, this, &ChannelSidebar::favoriteToggled);
    connect(tile, &ChannelTileWidget::openPlayerClicked, this, [this](int tabIndex) {
        qCDebug(lcUI) << "[Player] ChannelSidebar received openPlayerClicked for tab" << tabIndex;
        emit openPlayerRequested(tabIndex);
    });

    // Insert before the stretch
    m_channelLayout->insertWidget(m_channelLayout->count() - 1, tile);
    m_channelTiles[tabIndex] = tile;

    // Update filter counts and apply filter
    updateFilterCounts();
    applyFilter();

    // Trigger stream status update
    QTimer::singleShot(500, this, &ChannelSidebar::onStreamStatusUpdate);
}

void ChannelSidebar::updateChannel(int tabIndex, const Channel& channel)
{
    if (m_channelTiles.contains(tabIndex)) {
        m_channelTiles[tabIndex]->setChannel(channel);
    }
}

void ChannelSidebar::removeChannel(int tabIndex)
{
    if (m_channelTiles.contains(tabIndex)) {
        ChannelTileWidget* tile = m_channelTiles.take(tabIndex);
        m_channelLayout->removeWidget(tile);
        tile->deleteLater();
        updateFilterCounts();
    }
}

void ChannelSidebar::moveChannel(int from, int to)
{
    if (!m_channelTiles.contains(from)) return;

    // Re-map indices (same logic as MainWindow::onTabMoved)
    QHash<int, ChannelTileWidget*> newTiles;
    for (auto it = m_channelTiles.begin(); it != m_channelTiles.end(); ++it) {
        int oldIndex = it.key();
        int newIndex = oldIndex;

        if (oldIndex == from) {
            newIndex = to;
        } else if (from < to && oldIndex > from && oldIndex <= to) {
            newIndex = oldIndex - 1;
        } else if (from > to && oldIndex >= to && oldIndex < from) {
            newIndex = oldIndex + 1;
        }

        ChannelTileWidget* tile = it.value();
        tile->setTabIndex(newIndex);
        newTiles.insert(newIndex, tile);
    }
    m_channelTiles = newTiles;

    // Reorder widgets in the layout to match new indices
    // First, collect all tiles in order by their new index
    QList<int> sortedIndices = m_channelTiles.keys();
    std::sort(sortedIndices.begin(), sortedIndices.end());

    // Remove all tiles from layout (but keep the stretch at the end)
    for (ChannelTileWidget* tile : m_channelTiles.values()) {
        m_channelLayout->removeWidget(tile);
    }

    // Re-add in sorted order (insert before the stretch which is at the end)
    for (int idx : sortedIndices) {
        m_channelLayout->insertWidget(m_channelLayout->count() - 1, m_channelTiles[idx]);
    }

    // Update active channel indicator if needed
    if (m_activeTabIndex == from) {
        m_activeTabIndex = to;
    } else if (from < to && m_activeTabIndex > from && m_activeTabIndex <= to) {
        m_activeTabIndex--;
    } else if (from > to && m_activeTabIndex >= to && m_activeTabIndex < from) {
        m_activeTabIndex++;
    }
}

void ChannelSidebar::setActiveChannel(int tabIndex)
{
    if (m_activeTabIndex >= 0 && m_channelTiles.contains(m_activeTabIndex)) {
        m_channelTiles[m_activeTabIndex]->setActive(false);
    }

    m_activeTabIndex = tabIndex;

    if (tabIndex >= 0 && m_channelTiles.contains(tabIndex)) {
        m_channelTiles[tabIndex]->setActive(true);
    }
}

void ChannelSidebar::updateConnectionState(int tabIndex, ConnectionState state)
{
    if (m_channelTiles.contains(tabIndex)) {
        m_channelTiles[tabIndex]->setConnectionState(state);
    }
}

void ChannelSidebar::updateChannelInfo(int tabIndex, const QUrl& profileImageUrl, bool isLive, int viewerCount)
{
    if (m_channelTiles.contains(tabIndex)) {
        ChannelTileWidget* tile = m_channelTiles[tabIndex];

        // Update profile image if provided
        if (!profileImageUrl.isEmpty()) {
            tile->loadProfileImage(profileImageUrl);
        }

        // Update live status
        tile->setLiveStatus(isLive, viewerCount);

        // Update filter counts since live status may have changed
        updateFilterCounts();
        applyFilter();
    }
}

void ChannelSidebar::refreshAccounts()
{
    // Clear existing account tiles
    for (AccountTileWidget* tile : m_accountTiles) {
        m_accountsLayout->removeWidget(tile);
        tile->deleteLater();
    }
    m_accountTiles.clear();

    // Add accounts for each platform (insert before the stretch)
    for (PlatformType platform : {PlatformType::Twitch, PlatformType::Kick}) {
        QList<AccountRecord> accounts = AccountManager::instance()->getAccountsForPlatform(platform);
        for (const AccountRecord& account : accounts) {
            QString platformName = (platform == PlatformType::Twitch) ? "Twitch" : "Kick";
            AccountTileWidget* tile = new AccountTileWidget(
                account.id,
                account.displayName,
                platformName,
                account.color,
                account.isActive,
                account.profileImageUrl,
                m_accountsContainer
            );
            connect(tile, &AccountTileWidget::defaultClicked, this, &ChannelSidebar::onDefaultAccountClicked);
            // Insert before the stretch (which is at the end)
            m_accountsLayout->insertWidget(m_accountsLayout->count() - 1, tile);
            m_accountTiles.append(tile);
        }
    }
}

void ChannelSidebar::onChannelClicked(int tabIndex)
{
    emit channelSelected(tabIndex);
}

void ChannelSidebar::onDefaultAccountClicked(int accountId)
{
    // Find the platform for this account and update UI
    AccountRecord account = AccountManager::instance()->getAllAccounts().value(0); // temp
    for (const AccountRecord& acc : AccountManager::instance()->getAllAccounts()) {
        if (acc.id == accountId) {
            // Set this account as the default for its platform
            AccountManager::instance()->setActiveAccount(acc.platform, accountId);

            // Update all account tiles for this platform
            for (AccountTileWidget* tile : m_accountTiles) {
                // Check if this tile belongs to the same platform by looking up its account
                for (const AccountRecord& tileAcc : AccountManager::instance()->getAllAccounts()) {
                    if (tileAcc.id == tile->accountId() && tileAcc.platform == acc.platform) {
                        tile->setDefault(tileAcc.id == accountId);
                        break;
                    }
                }
            }

            emit defaultAccountChanged(accountId);
            break;
        }
    }
}

void ChannelSidebar::onStreamStatusUpdate()
{
    updateStreamStatuses();

    // Only fetch profile images once on initial load
    if (!m_initialProfileFetchDone) {
        m_initialProfileFetchDone = true;
        fetchMissingProfileImages();
    }
}

void ChannelSidebar::updateStreamStatuses()
{
    if (m_channelTiles.isEmpty()) return;

    ChatTabManager* tabManager = ChatTabManager::instance();

    // Collect channel names by platform
    QStringList twitchLogins;
    QStringList kickSlugs;

    for (auto it = m_channelTiles.begin(); it != m_channelTiles.end(); ++it) {
        int tabIndex = it.key();
        QString name = it.value()->channelName();
        if (name.isEmpty()) continue;

        const ChatTab* tab = tabManager->tab(tabIndex);
        if (!tab) continue;

        if (tab->channel.platform() == PlatformType::Twitch) {
            twitchLogins.append(name);
        } else if (tab->channel.platform() == PlatformType::Kick) {
            kickSlugs.append(name);
        }
    }

    // Fetch Twitch streams
    if (!twitchLogins.isEmpty()) {
        QString urlStr = PROXY_URL + "/twitch/streams?logins=" + twitchLogins.join(",");
        QNetworkRequest request{QUrl(urlStr)};
        QNetworkReply* reply = m_networkManager->get(request);

        connect(reply, &QNetworkReply::finished, this, [this, reply]() {
            reply->deleteLater();

            if (reply->error() != QNetworkReply::NoError) {
                qWarning() << "Failed to fetch Twitch stream statuses:" << reply->errorString();
                return;
            }

            QJsonDocument doc = QJsonDocument::fromJson(reply->readAll());
            QJsonObject root = doc.object();
            QJsonObject streams = root["streams"].toObject();

            ChatTabManager* tabManager = ChatTabManager::instance();

            // Update Twitch tiles
            for (auto it = m_channelTiles.begin(); it != m_channelTiles.end(); ++it) {
                const ChatTab* tab = tabManager->tab(it.key());
                if (!tab || tab->channel.platform() != PlatformType::Twitch) continue;

                QString channelName = it.value()->channelName().toLower();
                bool isLive = false;
                int viewers = 0;
                if (streams.contains(channelName)) {
                    QJsonObject stream = streams[channelName].toObject();
                    viewers = stream["viewer_count"].toInt();
                    isLive = true;
                }
                it.value()->setLiveStatus(isLive, viewers);
                emit liveStatusChanged(it.key(), isLive, viewers);
            }

            updateFilterCounts();
            applyFilter();
        });
    }

    // Fetch Kick streams
    if (!kickSlugs.isEmpty()) {
        QString urlStr = PROXY_URL + "/kick/streams?slugs=" + kickSlugs.join(",");
        QNetworkRequest request{QUrl(urlStr)};
        QNetworkReply* reply = m_networkManager->get(request);

        connect(reply, &QNetworkReply::finished, this, [this, reply]() {
            reply->deleteLater();

            if (reply->error() != QNetworkReply::NoError) {
                qWarning() << "Failed to fetch Kick stream statuses:" << reply->errorString();
                return;
            }

            QJsonDocument doc = QJsonDocument::fromJson(reply->readAll());
            QJsonObject root = doc.object();
            QJsonObject streams = root["streams"].toObject();

            ChatTabManager* tabManager = ChatTabManager::instance();

            // Update Kick tiles
            for (auto it = m_channelTiles.begin(); it != m_channelTiles.end(); ++it) {
                const ChatTab* tab = tabManager->tab(it.key());
                if (!tab || tab->channel.platform() != PlatformType::Kick) continue;

                QString channelName = it.value()->channelName().toLower();
                bool isLive = false;
                int viewers = 0;
                if (streams.contains(channelName)) {
                    QJsonObject stream = streams[channelName].toObject();
                    viewers = stream["viewer_count"].toInt();
                    isLive = true;
                }
                it.value()->setLiveStatus(isLive, viewers);
                emit liveStatusChanged(it.key(), isLive, viewers);
            }

            updateFilterCounts();
            applyFilter();
        });
    }
}

void ChannelSidebar::fetchMissingProfileImages()
{
    if (m_channelTiles.isEmpty()) return;

    // Find channels without profile images
    ChatTabManager* tabManager = ChatTabManager::instance();

    for (auto it = m_channelTiles.begin(); it != m_channelTiles.end(); ++it) {
        int tabIndex = it.key();
        ChannelTileWidget* tile = it.value();

        // Skip if we're already fetching this one
        if (m_pendingProfileImageRequests.contains(tabIndex)) {
            continue;
        }

        const ChatTab* tab = tabManager->tab(tabIndex);
        if (!tab) continue;

        // Skip if we already have a profile image URL
        if (!tab->channel.profileImageUrl().isEmpty()) {
            continue;
        }

        QString channelName = tile->channelName();
        if (channelName.isEmpty()) continue;

        m_pendingProfileImageRequests.insert(tabIndex);

        // Fetch user info from proxy based on platform
        QString urlStr;
        if (tab->channel.platform() == PlatformType::Kick) {
            urlStr = PROXY_URL + "/kick/users/" + channelName.toLower();
        } else {
            urlStr = PROXY_URL + "/twitch/users/" + channelName.toLower();
        }

        QNetworkRequest request{QUrl(urlStr)};
        QNetworkReply* reply = m_networkManager->get(request);

        connect(reply, &QNetworkReply::finished, this, [this, reply, tabIndex, channelName]() {
            reply->deleteLater();
            m_pendingProfileImageRequests.remove(tabIndex);

            if (reply->error() != QNetworkReply::NoError) {
                qWarning() << "Failed to fetch user info for" << channelName << ":" << reply->errorString();
                return;
            }

            QJsonDocument doc = QJsonDocument::fromJson(reply->readAll());
            QJsonObject user = doc.object();

            if (user.contains("profile_image_url")) {
                QUrl profileUrl = QUrl(user["profile_image_url"].toString());

                // Update the tile directly
                if (m_channelTiles.contains(tabIndex)) {
                    m_channelTiles[tabIndex]->loadProfileImage(profileUrl);
                }

                // Also update the channel in the tab manager and database
                ChatTabManager* tabManager = ChatTabManager::instance();
                ChatTab* tab = tabManager->tab(tabIndex);
                if (tab) {
                    tab->channel.setProfileImageUrl(profileUrl);

                    // Update database
                    ChannelDao channelDao;
                    ChannelRecord record = channelDao.getChannelById(tab->dbId);
                    if (record.id > 0 && record.profileImageUrl.isEmpty()) {
                        record.profileImageUrl = profileUrl;
                        channelDao.updateChannel(record);
                    }
                }
            }
        });
    }
}

QString ChannelSidebar::formatViewerCount(int count)
{
    if (count >= 1000000) {
        return QString("%1M").arg(count / 1000000.0, 0, 'f', 1);
    } else if (count >= 1000) {
        return QString("%1K").arg(count / 1000.0, 0, 'f', 1);
    }
    return QString::number(count);
}

void ChannelSidebar::setChannelFavorite(int tabIndex, bool favorite)
{
    if (m_channelTiles.contains(tabIndex)) {
        m_channelTiles[tabIndex]->setFavorite(favorite);
        updateFilterCounts();
        applyFilter();
    }
}

void ChannelSidebar::saveSplitterState()
{
    SettingsManager::instance()->setSidebarSplitterState(m_sidebarSplitter->saveState());
}

void ChannelSidebar::updateAccountColor(int accountId, const QColor& color)
{
    // Update channel tiles that use this account
    ChatTabManager* tabManager = ChatTabManager::instance();
    for (int i = 0; i < tabManager->tabCount(); ++i) {
        const ChatTab* tab = tabManager->tab(i);
        if (tab && tab->accountId == accountId) {
            if (m_channelTiles.contains(i)) {
                m_channelTiles[i]->setAccountColor(color);
            }
        }
    }

    // Refresh accounts section to update account tiles
    refreshAccounts();
}

void ChannelSidebar::updateChannelAccountColor(int tabIndex, const QColor& color)
{
    if (m_channelTiles.contains(tabIndex)) {
        m_channelTiles[tabIndex]->setAccountColor(color);
    }
}

void ChannelSidebar::onFilterChanged(ChannelFilter filter)
{
    m_currentFilter = filter;

    // Update button states
    m_filterAll->setChecked(filter == ChannelFilter::All);
    m_filterLive->setChecked(filter == ChannelFilter::Live);
    m_filterOffline->setChecked(filter == ChannelFilter::Offline);
    m_filterFavorites->setChecked(filter == ChannelFilter::Favorites);

    applyFilter();
}

void ChannelSidebar::onSearchTextChanged(const QString& text)
{
    m_searchText = text.toLower().trimmed();
    applyFilter();
}

void ChannelSidebar::applyFilter()
{
    for (auto it = m_channelTiles.begin(); it != m_channelTiles.end(); ++it) {
        ChannelTileWidget* tile = it.value();
        bool visible = true;

        // Apply status filter
        switch (m_currentFilter) {
            case ChannelFilter::Live:
                visible = tile->isLive();
                break;
            case ChannelFilter::Offline:
                visible = !tile->isLive();
                break;
            case ChannelFilter::Favorites:
                visible = tile->isFavorite();
                break;
            case ChannelFilter::All:
            default:
                visible = true;
                break;
        }

        // Apply search filter
        if (visible && !m_searchText.isEmpty()) {
            QString channelName = tile->channelName().toLower();
            visible = channelName.contains(m_searchText);
        }

        tile->setVisible(visible);
    }
}

void ChannelSidebar::updateFilterCounts()
{
    int total = 0, live = 0, offline = 0, favorites = 0;

    for (auto it = m_channelTiles.begin(); it != m_channelTiles.end(); ++it) {
        ChannelTileWidget* tile = it.value();
        total++;
        if (tile->isLive()) {
            live++;
        } else {
            offline++;
        }
        if (tile->isFavorite()) {
            favorites++;
        }
    }

    m_filterAll->setText(QString("All (%1)").arg(total));
    m_filterLive->setText(QString("Live (%1)").arg(live));
    m_filterOffline->setText(QString("Offline (%1)").arg(offline));
    m_filterFavorites->setText(QString("★ (%1)").arg(favorites));
}

void ChannelSidebar::dragEnterEvent(QDragEnterEvent* event)
{
    if (event->mimeData()->hasFormat("application/x-streamchat-channel")) {
        // Extract source tab index from drag data
        QByteArray data = event->mimeData()->data("application/x-streamchat-channel");
        QDataStream stream(&data, QIODevice::ReadOnly);
        stream >> m_dragSourceIndex;

        event->acceptProposedAction();
    }
}

void ChannelSidebar::dragMoveEvent(QDragMoveEvent* event)
{
    if (event->mimeData()->hasFormat("application/x-streamchat-channel")) {
        // Map position to channel container coordinates
        QPoint containerPos = m_channelContainer->mapFrom(this, event->position().toPoint());
        int dropIndex = getDropIndex(containerPos);
        updateDropIndicator(dropIndex);
        event->acceptProposedAction();
    }
}

void ChannelSidebar::dragLeaveEvent(QDragLeaveEvent* event)
{
    Q_UNUSED(event)
    m_dropIndicator->hide();
    m_dropIndex = -1;
    m_dragSourceIndex = -1;
}

void ChannelSidebar::dropEvent(QDropEvent* event)
{
    m_dropIndicator->hide();

    if (!event->mimeData()->hasFormat("application/x-streamchat-channel")) {
        return;
    }

    // Get the drop target index
    QPoint containerPos = m_channelContainer->mapFrom(this, event->position().toPoint());
    int dropIndex = getDropIndex(containerPos);

    // Emit raw drop position like FlowTabBar does - let moveTab handle adjustment
    if (m_dragSourceIndex >= 0 && dropIndex >= 0 && m_dragSourceIndex != dropIndex) {
        emit channelMoved(m_dragSourceIndex, dropIndex);
    }

    m_dragSourceIndex = -1;
    m_dropIndex = -1;
    event->acceptProposedAction();
}

bool ChannelSidebar::eventFilter(QObject* obj, QEvent* event)
{
    // Forward drag events from scroll area viewport/container to this widget
    if (obj == m_channelScrollArea->viewport() || obj == m_channelContainer) {
        switch (event->type()) {
            case QEvent::DragEnter: {
                auto* e = static_cast<QDragEnterEvent*>(event);
                dragEnterEvent(e);
                return true;
            }
            case QEvent::DragMove: {
                auto* e = static_cast<QDragMoveEvent*>(event);
                // Map position to sidebar coordinates
                QPoint sidebarPos = mapFromGlobal(static_cast<QWidget*>(obj)->mapToGlobal(e->position().toPoint()));
                QDragMoveEvent mappedEvent(sidebarPos, e->dropAction(), e->mimeData(), e->buttons(), e->modifiers());
                dragMoveEvent(&mappedEvent);
                if (mappedEvent.isAccepted()) {
                    e->acceptProposedAction();
                }
                return true;
            }
            case QEvent::DragLeave: {
                auto* e = static_cast<QDragLeaveEvent*>(event);
                dragLeaveEvent(e);
                return true;
            }
            case QEvent::Drop: {
                auto* e = static_cast<QDropEvent*>(event);
                // Map position to sidebar coordinates
                QPoint sidebarPos = mapFromGlobal(static_cast<QWidget*>(obj)->mapToGlobal(e->position().toPoint()));
                QDropEvent mappedEvent(sidebarPos, e->dropAction(), e->mimeData(), e->buttons(), e->modifiers());
                dropEvent(&mappedEvent);
                if (mappedEvent.isAccepted()) {
                    e->acceptProposedAction();
                }
                return true;
            }
            default:
                break;
        }
    }
    return QWidget::eventFilter(obj, event);
}

int ChannelSidebar::getDropIndex(const QPoint& pos) const
{
    // Get sorted list of tab indices
    QList<int> sortedIndices = m_channelTiles.keys();
    std::sort(sortedIndices.begin(), sortedIndices.end());

    // Only consider visible tiles for drop position
    int lastVisibleTabIndex = -1;
    for (int tabIndex : sortedIndices) {
        ChannelTileWidget* tile = m_channelTiles[tabIndex];
        if (!tile->isVisible()) {
            continue;
        }

        QRect tileRect = tile->geometry();
        int tileMidY = tileRect.top() + tileRect.height() / 2;

        if (pos.y() < tileMidY) {
            return tabIndex;
        }
        lastVisibleTabIndex = tabIndex;
    }

    // Past all visible tiles - return position after the last visible one
    return (lastVisibleTabIndex >= 0) ? lastVisibleTabIndex + 1 : 0;
}

void ChannelSidebar::updateDropIndicator(int dropTabIndex)
{
    if (dropTabIndex == m_dropIndex) {
        return;
    }

    m_dropIndex = dropTabIndex;

    // Get sorted list of visible tiles
    QList<int> sortedIndices = m_channelTiles.keys();
    std::sort(sortedIndices.begin(), sortedIndices.end());

    // Find the Y position for the drop indicator based on tab index
    int yPos = 8; // Start after top margin

    for (int tabIndex : sortedIndices) {
        ChannelTileWidget* tile = m_channelTiles[tabIndex];
        if (!tile->isVisible()) {
            continue;
        }

        if (tabIndex >= dropTabIndex) {
            yPos = tile->geometry().top();
            break;
        }

        yPos = tile->geometry().bottom() + 2; // +2 for spacing
    }

    // Position and show the drop indicator
    m_dropIndicator->setGeometry(12, yPos - 2, m_channelContainer->width() - 24, 3);
    m_dropIndicator->raise();
    m_dropIndicator->show();
}

// ChannelTileWidget implementation

ChannelTileWidget::ChannelTileWidget(int tabIndex, const Channel& channel,
                                      const QColor& accountColor, QWidget* parent)
    : QWidget(parent)
    , m_tabIndex(tabIndex)
    , m_channel(channel)
    , m_accountColor(accountColor)
{
    setFixedHeight(52);
    setCursor(Qt::PointingHandCursor);
    setProperty("channelName", channel.name());

    QHBoxLayout* layout = new QHBoxLayout(this);
    layout->setContentsMargins(12, 6, 8, 6);
    layout->setSpacing(10);

    // Avatar with live indicator (no left line)
    QWidget* avatarContainer = new QWidget(this);
    avatarContainer->setFixedSize(36, 36);

    m_avatarLabel = new QLabel(avatarContainer);
    m_avatarLabel->setFixedSize(36, 36);
    m_avatarLabel->setAlignment(Qt::AlignCenter);
    m_avatarLabel->setStyleSheet(
        "background-color: #3f3f46; border-radius: 18px; color: #efeff1; font-weight: bold;"
    );
    QString initial = channel.displayName().isEmpty() ? "?" : channel.displayName().left(1).toUpper();
    m_avatarLabel->setText(initial);

    // Load profile image if available
    loadProfileImage(channel.profileImageUrl());

    m_liveIndicator = new QWidget(avatarContainer);
    m_liveIndicator->setFixedSize(8, 8);
    m_liveIndicator->move(28, 28);
    m_liveIndicator->setStyleSheet(
        "background-color: #ef4444; border-radius: 4px; border: 1px solid #18181b;"
    );
    m_liveIndicator->setVisible(false);  // Only show when live

    layout->addWidget(avatarContainer);

    // Name and status
    QWidget* infoWidget = new QWidget(this);
    QVBoxLayout* infoLayout = new QVBoxLayout(infoWidget);
    infoLayout->setContentsMargins(0, 0, 0, 0);
    infoLayout->setSpacing(2);

    // Name container with underline
    QWidget* nameContainer = new QWidget(infoWidget);
    nameContainer->setStyleSheet("background: transparent;");
    QVBoxLayout* nameContainerLayout = new QVBoxLayout(nameContainer);
    nameContainerLayout->setContentsMargins(0, 0, 0, 0);
    nameContainerLayout->setSpacing(1);

    m_nameLabel = new QLabel(channel.displayName(), nameContainer);
    m_nameLabel->setStyleSheet("color: #efeff1; font-size: 13px; font-weight: 500; background: transparent;");
    nameContainerLayout->addWidget(m_nameLabel);

    // Account color underline under the name
    m_accountColorIndicator = new QWidget(nameContainer);
    m_accountColorIndicator->setFixedHeight(2);
    if (accountColor.isValid()) {
        m_accountColorIndicator->setStyleSheet(
            QString("background-color: %1;").arg(accountColor.name())
        );
    } else {
        m_accountColorIndicator->setVisible(false);
    }
    nameContainerLayout->addWidget(m_accountColorIndicator);

    QHBoxLayout* nameRow = new QHBoxLayout();
    nameRow->setContentsMargins(0, 0, 0, 0);
    nameRow->setSpacing(0);
    nameRow->addWidget(nameContainer);
    nameRow->addStretch();

    infoLayout->addLayout(nameRow);

    m_statusLabel = new QLabel("Offline", infoWidget);
    m_statusLabel->setStyleSheet("color: #71717a; font-size: 11px; background: transparent;");
    infoLayout->addWidget(m_statusLabel);

    layout->addWidget(infoWidget, 1);

    // Player button (open stream in player window)
    m_playerButton = new QPushButton(this);
    m_playerButton->setIcon(QIcon(":/icons/play.svg"));
    m_playerButton->setIconSize(QSize(12, 12));
    m_playerButton->setFixedSize(28, 28);
    m_playerButton->setCursor(Qt::PointingHandCursor);
    m_playerButton->setToolTip("Open in video player");
    m_playerButton->setStyleSheet(
        "QPushButton { background: rgba(145, 71, 255, 0.2); border: 1px solid #9147ff; border-radius: 4px; }"
        "QPushButton:hover { background: #9147ff; }"
    );
    connect(m_playerButton, &QPushButton::clicked, this, [this]() {
        qCDebug(lcUI) << "[Player] Player button clicked for tab" << m_tabIndex << "channel:" << m_channel.name();
        emit openPlayerClicked(m_tabIndex);
    });
    connect(m_playerButton, &QPushButton::pressed, this, [this]() {
        qCDebug(lcUI) << "[Player] Player button PRESSED for tab" << m_tabIndex;
    });
    m_playerButton->setFocusPolicy(Qt::NoFocus);  // Don't take focus from main app
    m_playerButton->setAttribute(Qt::WA_TransparentForMouseEvents, false);  // Ensure it receives mouse events
    m_playerButton->setVisible(false);  // Only show when stream is live
    layout->addWidget(m_playerButton);

    qCDebug(lcUI) << "[Player] Created play button for channel:" << channel.name() << "tab:" << tabIndex;

    // Favorite button (bigger icon)
    m_favoriteButton = new QPushButton(this);
    m_favoriteButton->setFixedSize(28, 28);
    m_favoriteButton->setCursor(Qt::PointingHandCursor);
    m_favoriteButton->setIcon(QIcon(":/icons/star-outline.svg"));
    m_favoriteButton->setIconSize(QSize(18, 18));
    m_favoriteButton->setStyleSheet(
        "QPushButton { background: transparent; border: none; }"
        "QPushButton:hover { background-color: rgba(255, 255, 255, 0.1); border-radius: 4px; }"
    );
    connect(m_favoriteButton, &QPushButton::clicked, this, [this]() {
        m_isFavorite = !m_isFavorite;
        // m_favoriteButton->setText(m_isFavorite ? QStringLiteral("\u2605") : QStringLiteral("\u2606"));
        m_favoriteButton->setIcon(m_isFavorite ? QIcon(":/icons/star-filled.svg") : QIcon(":/icons/star-outline.svg"));
        m_favoriteButton->setStyleSheet(
            m_isFavorite
                ? "QPushButton { background: transparent; border: none; }"
                : "QPushButton { background: transparent; border: none; }"
                  "QPushButton:hover { background-color: rgba(255, 255, 255, 0.1); border-radius: 4px; }"
        );
        emit favoriteClicked(m_tabIndex, m_isFavorite);
    });
    layout->addWidget(m_favoriteButton);
}

void ChannelTileWidget::setChannel(const Channel& channel)
{
    // Check if profile image URL has changed
    QUrl newProfileUrl = channel.profileImageUrl();
    if (!newProfileUrl.isEmpty() && newProfileUrl != m_loadedProfileImageUrl) {
        loadProfileImage(newProfileUrl);
    }

    m_channel = channel;
    setProperty("channelName", channel.name());
    updateDisplay();
}

void ChannelTileWidget::setActive(bool active)
{
    m_isActive = active;
    update();
}

void ChannelTileWidget::setLiveStatus(bool isLive, int viewerCount)
{
    m_isLive = isLive;
    m_viewerCount = viewerCount;
    updateDisplay();
}

void ChannelTileWidget::setConnectionState(ConnectionState state)
{
    m_connectionState = state;
    updateDisplay();
}

void ChannelTileWidget::setFavorite(bool favorite)
{
    m_isFavorite = favorite;
    // m_favoriteButton->setText(favorite ? QStringLiteral("\u2605") : QStringLiteral("\u2606"));
    m_favoriteButton->setIcon(favorite ? QIcon(":/icons/star-filled.svg") : QIcon(":/icons/star-outline.svg"));
    m_favoriteButton->setStyleSheet(
        favorite
            ? "QPushButton { background: transparent; border: none; }"
            : "QPushButton { background: transparent; border: none; }"
              "QPushButton:hover { background-color: rgba(255, 255, 255, 0.1); border-radius: 4px; }"
    );
}

void ChannelTileWidget::setAccountColor(const QColor& color)
{
    m_accountColor = color;
    if (m_accountColorIndicator) {
        if (color.isValid()) {
            m_accountColorIndicator->setStyleSheet(
                QString("background-color: %1;").arg(color.name())
            );
            m_accountColorIndicator->show();
        } else {
            m_accountColorIndicator->hide();
        }
    }
}

void ChannelTileWidget::updateDisplay()
{
    m_nameLabel->setText(m_channel.displayName());

    // Update live indicator and player button - only visible when live
    if (m_isLive) {
        m_liveIndicator->setVisible(true);
        m_playerButton->setVisible(true);
        // Format viewer count
        QString viewerText;
        if (m_viewerCount >= 1000000) {
            viewerText = QString("%1M viewers").arg(m_viewerCount / 1000000.0, 0, 'f', 1);
        } else if (m_viewerCount >= 1000) {
            viewerText = QString("%1K viewers").arg(m_viewerCount / 1000.0, 0, 'f', 1);
        } else {
            viewerText = QString("%1 viewers").arg(m_viewerCount);
        }
        m_statusLabel->setText(viewerText);
        m_statusLabel->setStyleSheet("color: #ef4444; font-size: 11px;");
    } else {
        m_liveIndicator->setVisible(false);
        m_playerButton->setVisible(false);
        m_statusLabel->setText("Offline");
        m_statusLabel->setStyleSheet("color: #71717a; font-size: 11px;");
    }

    // Show connection state if connecting
    if (m_connectionState == ConnectionState::Connecting) {
        m_statusLabel->setText("Connecting...");
        m_statusLabel->setStyleSheet("color: #fbbf24; font-size: 11px;");
    }
}

void ChannelTileWidget::loadProfileImage(const QUrl& url)
{
    if (url.isEmpty() || url == m_loadedProfileImageUrl) {
        return;
    }

    m_loadedProfileImageUrl = url;

    QNetworkAccessManager* nam = new QNetworkAccessManager(this);
    QNetworkRequest request(url);
    QNetworkReply* reply = nam->get(request);
    connect(reply, &QNetworkReply::finished, this, [this, reply, url]() {
        reply->deleteLater();
        if (reply->error() == QNetworkReply::NoError) {
            QByteArray data = reply->readAll();
            QPixmap pixmap;
            if (pixmap.loadFromData(data)) {
                // Create circular mask
                QPixmap rounded(36, 36);
                rounded.fill(Qt::transparent);
                QPainter painter(&rounded);
                painter.setRenderHint(QPainter::Antialiasing);
                QPainterPath path;
                path.addEllipse(0, 0, 36, 36);
                painter.setClipPath(path);
                painter.drawPixmap(0, 0, pixmap.scaled(36, 36, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation));
                m_avatarLabel->setPixmap(rounded);
                m_avatarLabel->setText("");
            }
        }
    });
}

void ChannelTileWidget::paintEvent(QPaintEvent* event)
{
    Q_UNUSED(event)
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);

    // Background
    if (m_isActive) {
        painter.fillRect(rect(), QColor(63, 63, 70, 100));
        painter.fillRect(QRect(0, 0, 3, height()), QColor(145, 71, 255));
    } else if (m_isHovered) {
        painter.fillRect(rect(), QColor(63, 63, 70, 50));
    }
}

void ChannelTileWidget::mousePressEvent(QMouseEvent* event)
{
    if (event->button() == Qt::LeftButton) {
        m_dragStartPos = event->pos();

        // Check if click was on a child widget (like the player button or favorite button)
        QWidget* child = childAt(event->pos());
        if (child && (child == m_playerButton || child == m_favoriteButton)) {
            // Let the button handle it - don't emit tile clicked
            qCDebug(lcUI) << "[Player] Click on button, not emitting tile click";
        } else {
            emit clicked(m_tabIndex);
        }
    }
    QWidget::mousePressEvent(event);
}

void ChannelTileWidget::mouseMoveEvent(QMouseEvent* event)
{
    if (!(event->buttons() & Qt::LeftButton)) {
        QWidget::mouseMoveEvent(event);
        return;
    }

    if ((event->pos() - m_dragStartPos).manhattanLength() < QApplication::startDragDistance()) {
        QWidget::mouseMoveEvent(event);
        return;
    }

    // Start drag operation
    QDrag* drag = new QDrag(this);
    QMimeData* mimeData = new QMimeData();

    // Serialize channel data with tab index for reordering
    QByteArray data;
    QDataStream stream(&data, QIODevice::WriteOnly);
    stream << m_tabIndex << m_channel.name() << m_channel.displayName() << static_cast<int>(m_channel.platform());

    mimeData->setData("application/x-streamchat-channel", data);
    drag->setMimeData(mimeData);

    // Create drag pixmap
    QPixmap pixmap(size());
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.fillRect(rect(), QColor(63, 63, 70, 200));
    painter.setPen(QColor(145, 71, 255));
    painter.drawRect(rect().adjusted(0, 0, -1, -1));
    painter.setPen(Qt::white);
    painter.drawText(rect(), Qt::AlignCenter, m_channel.displayName());
    painter.end();

    drag->setPixmap(pixmap);
    drag->setHotSpot(event->pos());

    drag->exec(Qt::CopyAction);
}

void ChannelTileWidget::enterEvent(QEnterEvent* event)
{
    m_isHovered = true;
    update();
    QWidget::enterEvent(event);
}

void ChannelTileWidget::leaveEvent(QEvent* event)
{
    m_isHovered = false;
    update();
    QWidget::leaveEvent(event);
}

void ChannelTileWidget::contextMenuEvent(QContextMenuEvent* event)
{
    QMenu menu(this);

    QAction* openPlayerAction = menu.addAction("Open in Video Player");
    openPlayerAction->setIcon(QIcon::fromTheme("media-playback-start"));

    menu.addSeparator();

    QAction* favoriteAction = menu.addAction(m_isFavorite ? "Remove from Favorites" : "Add to Favorites");

    QAction* selected = menu.exec(event->globalPos());

    if (selected == openPlayerAction) {
        qCDebug(lcUI) << "[Player] Context menu: Open in Video Player for" << m_channel.name();
        emit openPlayerClicked(m_tabIndex);
    } else if (selected == favoriteAction) {
        m_isFavorite = !m_isFavorite;
        m_favoriteButton->setText(m_isFavorite ? QStringLiteral("\u2605") : QStringLiteral("\u2606"));
        emit favoriteClicked(m_tabIndex, m_isFavorite);
    }
}

// AccountTileWidget implementation

AccountTileWidget::AccountTileWidget(int accountId, const QString& username, const QString& platform,
                                      const QColor& accountColor, bool isDefault,
                                      const QUrl& profileImageUrl, QWidget* parent)
    : QWidget(parent)
    , m_accountId(accountId)
    , m_isDefault(isDefault)
{
    setFixedHeight(44);
    setStyleSheet("background: transparent; border: none;");

    QHBoxLayout* layout = new QHBoxLayout(this);
    layout->setContentsMargins(8, 4, 8, 4);
    layout->setSpacing(8);

    // Avatar (with profile image support)
    m_avatarLabel = new QLabel(this);
    m_avatarLabel->setFixedSize(28, 28);
    m_avatarLabel->setAlignment(Qt::AlignCenter);
    m_avatarLabel->setStyleSheet(
        "background-color: #3f3f46; border-radius: 14px; color: #efeff1; font-weight: bold; font-size: 11px; border: none;"
    );
    m_avatarLabel->setScaledContents(true);
    m_avatarLabel->setText(username.left(1).toUpper());

    // Load profile image if available
    if (profileImageUrl.isValid() && !profileImageUrl.isEmpty()) {
        QNetworkAccessManager* nam = new QNetworkAccessManager(this);
        QNetworkRequest request(profileImageUrl);
        QNetworkReply* reply = nam->get(request);
        connect(reply, &QNetworkReply::finished, this, [this, reply]() {
            reply->deleteLater();
            if (reply->error() == QNetworkReply::NoError) {
                QPixmap pixmap;
                if (pixmap.loadFromData(reply->readAll())) {
                    // Create circular mask
                    QPixmap rounded(28, 28);
                    rounded.fill(Qt::transparent);
                    QPainter painter(&rounded);
                    painter.setRenderHint(QPainter::Antialiasing);
                    QPainterPath path;
                    path.addEllipse(0, 0, 28, 28);
                    painter.setClipPath(path);
                    painter.drawPixmap(0, 0, pixmap.scaled(28, 28, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation));
                    m_avatarLabel->setPixmap(rounded);
                    m_avatarLabel->setText("");
                }
            }
        });
    }
    layout->addWidget(m_avatarLabel);

    // Name and platform
    QWidget* infoWidget = new QWidget(this);
    infoWidget->setStyleSheet("background: transparent; border: none;");
    QVBoxLayout* infoLayout = new QVBoxLayout(infoWidget);
    infoLayout->setContentsMargins(0, 0, 0, 0);
    infoLayout->setSpacing(1);

    // Name with color underline
    QWidget* nameContainer = new QWidget(infoWidget);
    nameContainer->setStyleSheet("background: transparent;");
    QVBoxLayout* nameContainerLayout = new QVBoxLayout(nameContainer);
    nameContainerLayout->setContentsMargins(0, 0, 0, 0);
    nameContainerLayout->setSpacing(1);

    m_nameLabel = new QLabel(username, nameContainer);
    m_nameLabel->setStyleSheet("color: #efeff1; font-size: 12px; background: transparent; border: none;");
    nameContainerLayout->addWidget(m_nameLabel);

    // Account color underline under the name
    QWidget* colorUnderline = new QWidget(nameContainer);
    colorUnderline->setFixedHeight(2);
    if (accountColor.isValid()) {
        colorUnderline->setStyleSheet(
            QString("background-color: %1;").arg(accountColor.name())
        );
    } else {
        colorUnderline->setVisible(false);
    }
    nameContainerLayout->addWidget(colorUnderline);

    QHBoxLayout* nameRow = new QHBoxLayout();
    nameRow->setContentsMargins(0, 0, 0, 0);
    nameRow->setSpacing(0);
    nameRow->addWidget(nameContainer);
    nameRow->addStretch();

    infoLayout->addLayout(nameRow);

    m_platformLabel = new QLabel(platform, infoWidget);
    m_platformLabel->setStyleSheet("color: #71717a; font-size: 10px; background: transparent; border: none;");
    infoLayout->addWidget(m_platformLabel);

    layout->addWidget(infoWidget, 1);

    // Default checkbox
    m_defaultCheckbox = new DefaultAccountCheckbox(isDefault, this);
    connect(m_defaultCheckbox, &DefaultAccountCheckbox::clicked, this, [this]() {
        if (!m_isDefault) {
            emit defaultClicked(m_accountId);
        }
    });
    layout->addWidget(m_defaultCheckbox);
}

void AccountTileWidget::setDefault(bool isDefault)
{
    m_isDefault = isDefault;
    m_defaultCheckbox->setDefault(isDefault);
}

// DefaultAccountCheckbox implementation

DefaultAccountCheckbox::DefaultAccountCheckbox(bool isDefault, QWidget* parent)
    : QWidget(parent)
    , m_isDefault(isDefault)
{
    setFixedSize(22, 22);
    setCursor(Qt::PointingHandCursor);
    setAttribute(Qt::WA_Hover);
}

void DefaultAccountCheckbox::setDefault(bool isDefault)
{
    m_isDefault = isDefault;
    setCursor(isDefault ? Qt::ArrowCursor : Qt::PointingHandCursor);
    update();
}

void DefaultAccountCheckbox::paintEvent(QPaintEvent* event)
{
    Q_UNUSED(event)
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);

    QRect rect = this->rect();
    int size = qMin(rect.width(), rect.height());
    QRectF circle((rect.width() - size) / 2.0, (rect.height() - size) / 2.0, size, size);

    if (m_isDefault) {
        // Filled purple circle with gradient
        QLinearGradient gradient(circle.topLeft(), circle.bottomRight());
        gradient.setColorAt(0, QColor("#a855f7"));
        gradient.setColorAt(1, QColor("#7c3aed"));
        painter.setPen(Qt::NoPen);
        painter.setBrush(gradient);
        painter.drawEllipse(circle.adjusted(1, 1, -1, -1));

        // Draw elegant checkmark
        QPen checkPen(Qt::white, 2.0, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
        painter.setPen(checkPen);

        qreal cx = rect.center().x();
        qreal cy = rect.center().y() + 2;

        QPainterPath checkPath;
        checkPath.moveTo(cx - 4, cy);
        checkPath.lineTo(cx - 1, cy + 3);
        checkPath.lineTo(cx + 5, cy - 4);
        painter.drawPath(checkPath);
    } else {
        // Empty circle with border
        QColor borderColor = m_hovered ? QColor("#9147ff") : QColor("#52525b");
        painter.setPen(QPen(borderColor, 1.5));
        painter.setBrush(m_hovered ? QColor(145, 71, 255, 30) : Qt::transparent);
        painter.drawEllipse(circle.adjusted(2, 2, -2, -2));
    }
}

void DefaultAccountCheckbox::mousePressEvent(QMouseEvent* event)
{
    if (event->button() == Qt::LeftButton && !m_isDefault) {
        emit clicked();
    }
    QWidget::mousePressEvent(event);
}

void DefaultAccountCheckbox::enterEvent(QEnterEvent* event)
{
    m_hovered = true;
    update();
    QWidget::enterEvent(event);
}

void DefaultAccountCheckbox::leaveEvent(QEvent* event)
{
    m_hovered = false;
    update();
    QWidget::leaveEvent(event);
}
