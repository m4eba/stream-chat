#ifndef CHANNEL_SIDEBAR_H
#define CHANNEL_SIDEBAR_H

#include <QWidget>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QListWidget>
#include <QPushButton>
#include <QLabel>
#include <QScrollArea>
#include <QSplitter>
#include <QTimer>
#include <QLineEdit>
#include <QUrl>
#include <QSet>
#include <QNetworkAccessManager>
#include "core/models/channel.h"
#include "core/models/channel_key.h"
#include "core/models/platform_type.h"
#include "core/models/connection_state.h"

class ChannelTileWidget;
class ChannelStore;
class AccountTileWidget;

enum class ChannelFilter {
    All,
    Live,
    Offline,
    Favorites
};

class ChannelSidebar : public QWidget {
    Q_OBJECT

public:
    explicit ChannelSidebar(QWidget* parent = nullptr);

    // Initialize and connect to ChannelStore
    void initialize();

    // Channel management (using ChannelKey)
    void setActiveChannel(const ChannelKey& key);
    void updateConnectionState(const ChannelKey& key, ConnectionState state);

    // Legacy methods (for backward compatibility during transition)
    void addChannel(int tabIndex, const Channel& channel, const QColor& accountColor = QColor());
    void updateChannel(int tabIndex, const Channel& channel);
    void removeChannel(int tabIndex);
    void moveChannel(int from, int to);
    void setActiveChannel(int tabIndex);
    void updateConnectionState(int tabIndex, ConnectionState state);
    void updateChannelInfo(int tabIndex, const QUrl& profileImageUrl, bool isLive, int viewerCount);
    void setChannelFavorite(int tabIndex, bool favorite);
    void updateChannelAccountColor(int tabIndex, const QColor& color);

    void refreshAccounts();
    void updateAccountColor(int accountId, const QColor& color);
    void saveSplitterState();

signals:
    // New signals using ChannelKey
    void openChannelRequested(const ChannelKey& key, int accountId);
    void removeChannelRequested(const ChannelKey& key);
    void openPlayerRequested(const ChannelKey& key);

    // Legacy signals
    void channelSelected(int tabIndex);
    void addChannelClicked();
    void addAccountClicked();
    void settingsClicked();
    void favoriteToggled(int tabIndex, bool favorite);
    void defaultAccountChanged(int accountId);
    void channelMoved(int from, int to);
    void liveStatusChanged(int tabIndex, bool isLive, int viewerCount);

private slots:
    void onChannelClicked(const ChannelKey& key);
    void onChannelClickedLegacy(int tabIndex);
    void onStreamStatusUpdate();
    void onFilterChanged(ChannelFilter filter);
    void onSearchTextChanged(const QString& text);
    void onDefaultAccountClicked(int accountId);

    // ChannelStore slots
    void onChannelAdded(const ChannelKey& key);
    void onChannelRemoved(const ChannelKey& key);
    void onChannelUpdated(const ChannelKey& key);
    void onChannelKeyChanged(const ChannelKey& oldKey, const ChannelKey& newKey);
    void onChannelMoved(int fromIndex, int toIndex);
    void onLiveStatusChanged(const ChannelKey& key);

protected:
    void dragEnterEvent(QDragEnterEvent* event) override;
    void dragMoveEvent(QDragMoveEvent* event) override;
    void dragLeaveEvent(QDragLeaveEvent* event) override;
    void dropEvent(QDropEvent* event) override;
    bool eventFilter(QObject* obj, QEvent* event) override;

private:
    void setupUi();
    void updateStreamStatuses();
    void fetchMissingProfileImages();
    void applyFilter();
    void updateFilterCounts();
    QString formatViewerCount(int count);
    int getDropIndex(const QPoint& pos) const;
    void updateDropIndicator(int index);
    ChannelTileWidget* getTileAtPosition(const QPoint& pos) const;

    QVBoxLayout* m_mainLayout;

    // Header
    QWidget* m_headerWidget;
    QLabel* m_titleLabel;

    // Filter panel
    QWidget* m_filterWidget;
    QLineEdit* m_searchEdit;
    QPushButton* m_filterAll;
    QPushButton* m_filterLive;
    QPushButton* m_filterOffline;
    QPushButton* m_filterFavorites;
    ChannelFilter m_currentFilter = ChannelFilter::All;
    QString m_searchText;

    // Channel list
    QScrollArea* m_channelScrollArea;
    QWidget* m_channelContainer;
    QVBoxLayout* m_channelLayout;

    // Accounts section
    QWidget* m_accountsWidget;
    QLabel* m_accountsLabel;
    QVBoxLayout* m_accountsLayout;
    QWidget* m_accountsContainer;
    QPushButton* m_addAccountButton;

    // Footer
    QWidget* m_footerWidget;
    QPushButton* m_addButton;
    QPushButton* m_settingsButton;

    QHash<ChannelKey, ChannelTileWidget*> m_channelTiles;
    QHash<int, ChannelKey> m_tabIndexToKey;  // Legacy mapping for transition
    QList<AccountTileWidget*> m_accountTiles;
    ChannelKey m_activeChannelKey;
    int m_activeTabIndex = -1;  // Legacy, kept for transition

    // Drag and drop
    QWidget* m_dropIndicator = nullptr;
    int m_dropIndex = -1;
    ChannelKey m_dragSourceKey;  // ChannelKey of dragged tile (sidebar ordering is independent from tabs)

    QSplitter* m_sidebarSplitter;
    QTimer* m_streamStatusTimer;
    QNetworkAccessManager* m_networkManager;
    QSet<QString> m_pendingProfileImageRequests;  // Uses channelId string for tracking
    bool m_initialProfileFetchDone = false;

    static const QString PROXY_URL;
};

class AccountAvatarWidget;

// Channel tile widget
class ChannelTileWidget : public QWidget {
    Q_OBJECT

public:
    explicit ChannelTileWidget(const ChannelKey& key, const Channel& channel,
                                const QColor& accountColor = QColor(), QWidget* parent = nullptr);

    void setChannel(const Channel& channel);
    void setActive(bool active);
    void setLiveStatus(bool isLive, int viewerCount = 0);
    void setConnectionState(ConnectionState state);
    void setFavorite(bool favorite);
    void setAccountColor(const QColor& color);
    void loadProfileImage(const QUrl& url);
    void updateOpenAccounts(const QSet<int>& openAccountIds, const QSet<int>& hiddenAccountIds);
    void refreshAccounts();
    ChannelKey channelKey() const { return m_key; }
    void setKey(const ChannelKey& key) { m_key = key; }
    int tabIndex() const { return m_tabIndex; }  // Legacy
    void setTabIndex(int index) { m_tabIndex = index; }  // Legacy
    bool isLive() const { return m_isLive; }
    bool isFavorite() const { return m_isFavorite; }
    QString channelName() const { return m_channel.name(); }
    PlatformType platform() const { return m_key.platform; }

signals:
    void clicked(const ChannelKey& key);
    void clickedLegacy(int tabIndex);  // Legacy for transition
    void favoriteClicked(const ChannelKey& key, bool favorite);
    void openPlayerClicked(const ChannelKey& key);
    void accountAvatarClicked(const ChannelKey& key, int accountId);
    void removeRequested(const ChannelKey& key);

protected:
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseDoubleClickEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void enterEvent(QEnterEvent* event) override;
    void leaveEvent(QEvent* event) override;
    void contextMenuEvent(QContextMenuEvent* event) override;

private:
    void updateDisplay();
    void setupAccountAvatars();

    ChannelKey m_key;
    int m_tabIndex = -1;  // Legacy, kept for transition
    Channel m_channel;
    QColor m_accountColor;
    bool m_isActive = false;
    bool m_isHovered = false;
    bool m_isLive = false;
    bool m_isFavorite = false;
    int m_viewerCount = 0;
    ConnectionState m_connectionState = ConnectionState::Disconnected;
    QUrl m_loadedProfileImageUrl;
    QSet<int> m_openAccountIds;
    QSet<int> m_hiddenAccountIds;

    QLabel* m_avatarLabel;
    QWidget* m_liveIndicator;
    QLabel* m_nameLabel;
    QLabel* m_statusLabel;
    QLabel* m_favoriteLabel;
    QPushButton* m_favoriteButton;
    QPushButton* m_playerButton;
    QWidget* m_accountColorIndicator;
    QWidget* m_accountAvatarsWidget;
    QHBoxLayout* m_accountAvatarsLayout;
    QList<AccountAvatarWidget*> m_accountAvatars;
    QPoint m_dragStartPos;
};

// Small clickable account avatar
class AccountAvatarWidget : public QWidget {
    Q_OBJECT

public:
    explicit AccountAvatarWidget(int accountId, const QUrl& profileImageUrl,
                                  const QColor& color, bool isAnonymous = false,
                                  QWidget* parent = nullptr);
    void setOpen(bool open);
    void setHidden(bool hidden);
    int accountId() const { return m_accountId; }

signals:
    void clicked(int accountId);

protected:
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void enterEvent(QEnterEvent* event) override;
    void leaveEvent(QEvent* event) override;

private:
    int m_accountId;
    QColor m_color;
    bool m_isAnonymous;
    bool m_isOpen = false;
    bool m_isHidden = false;
    bool m_isHovered = false;
    QPixmap m_profilePixmap;
};

// Default account checkbox widget
class DefaultAccountCheckbox : public QWidget {
    Q_OBJECT

public:
    explicit DefaultAccountCheckbox(bool isDefault, QWidget* parent = nullptr);
    void setDefault(bool isDefault);
    bool isDefault() const { return m_isDefault; }

signals:
    void clicked();

protected:
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void enterEvent(QEnterEvent* event) override;
    void leaveEvent(QEvent* event) override;

private:
    bool m_isDefault = false;
    bool m_hovered = false;
};

// Account tile widget
class AccountTileWidget : public QWidget {
    Q_OBJECT

public:
    explicit AccountTileWidget(int accountId, const QString& username, const QString& platform,
                                const QColor& accountColor, bool isDefault,
                                const QUrl& profileImageUrl = QUrl(),
                                QWidget* parent = nullptr);

    void setDefault(bool isDefault);
    int accountId() const { return m_accountId; }
    PlatformType platformType() const { return m_platformType; }

signals:
    void defaultClicked(int accountId);

protected:
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;

private:
    int m_accountId;
    PlatformType m_platformType;
    bool m_isDefault;
    QLabel* m_avatarLabel;
    QLabel* m_nameLabel;
    QLabel* m_platformLabel;
    DefaultAccountCheckbox* m_defaultCheckbox;
    QPoint m_dragStartPos;
};

#endif // CHANNEL_SIDEBAR_H
