#include "split_pane_header.h"
#include "core/viewer_count.h"
#include "services/channel_store.h"
#include "services/settings_manager.h"
#include "translation/chat_translator.h"
#include "ui/vod/replay_settings_button.h"
#include <QMouseEvent>
#include <QPainter>
#include <QDrag>
#include <QMimeData>
#include <QApplication>
#include <QIcon>
#include <cstdio>

SplitPaneHeader::SplitPaneHeader(const QUuid& nodeId, const ConnectionKey& key, const QString& channelName,
                                   PaneContentType contentType, QWidget* parent)
    : QWidget(parent)
    , m_nodeId(nodeId)
    , m_connectionKey(key)
    , m_channelName(channelName)
    , m_contentType(contentType)
{
    setFixedHeight(28);
    setMouseTracking(true);

    auto* layout = new QHBoxLayout(this);
    layout->setContentsMargins(8, 2, 4, 2);
    layout->setSpacing(6);

    m_liveDot = new QWidget(this);
    m_liveDot->setObjectName("paneLiveDot");
    m_liveDot->setFixedSize(6, 6);
    m_liveDot->setStyleSheet("background-color: #eb0400; border-radius: 3px;");
    m_liveDot->setToolTip("Live");
    layout->addWidget(m_liveDot);

    m_titleLabel = new QLabel(this);
    m_titleLabel->setStyleSheet("color: #ccc; font-size: 12px;");
    layout->addWidget(m_titleLabel);

    if (contentType == PaneContentType::Chat && key.isLive()) {
        m_accountIcon = new AccountIcon(key.accountId, this);
        layout->addWidget(m_accountIcon);
    }

    m_viewersLabel = new QLabel(this);
    m_viewersLabel->setObjectName("paneViewers");
    m_viewersLabel->setStyleSheet("color: #ef4444; font-size: 11px;");
    layout->addWidget(m_viewersLabel);

    m_playButton = new PlayButton(key, channelName, this);
    m_playButton->setFixedSize(20, 20);
    m_playButton->setFlat(true);
    m_playButton->setIconSize(QSize(14, 14));
    m_playButton->setStyleSheet(
        "QPushButton { border: none; padding: 2px; }"
        "QPushButton:hover { background-color: rgba(255, 255, 255, 0.1); border-radius: 3px; }"
    );
    connect(m_playButton, &QPushButton::clicked, this, &SplitPaneHeader::playRequested);
    layout->addWidget(m_playButton);

    layout->addStretch();

    if (contentType == PaneContentType::Chat && !key.isVodList()) addTranslateButton();
    if (contentType == PaneContentType::Chat && key.isVod()) layout->addWidget(new ReplaySettingsButton(key, this));

    m_closeButton = new QPushButton(this);
    m_closeButton->setFixedSize(20, 20);
    m_closeButton->setFlat(true);
    m_closeButton->setObjectName("paneClose");
    m_closeButton->setIcon(QIcon(":/icons/close.svg"));
    m_closeButton->setIconSize(QSize(14, 14));
    m_closeButton->setCursor(Qt::PointingHandCursor);
    m_closeButton->setToolTip(contentType == PaneContentType::Video ? "Close this stream"
                              : key.isVodList() ? "Close this list" : "Close this chat");
    m_closeButton->setStyleSheet(
        "QPushButton { border: none; padding: 2px; }"
        "QPushButton:hover { background-color: rgba(255, 255, 255, 0.1); border-radius: 3px; }"
    );
    connect(m_closeButton, &QPushButton::clicked, this, [this]() {
        fprintf(stderr, "[SplitPaneHeader] Close button clicked for %s\n", m_channelName.toUtf8().constData());
        emit closeRequested();
    });
    layout->addWidget(m_closeButton);

    // The store knows the live status of every channel, not only of the tab's first one
    connect(ChannelStore::instance(), &ChannelStore::liveStatusChanged, this, [this](const ChannelKey& changed) {
        if (changed.platform == m_connectionKey.platform && changed.channelId == m_connectionKey.channelId)
            refreshFromStore();
    });

    connect(SettingsManager::instance(), &SettingsManager::settingsChanged, this, &SplitPaneHeader::updateDisplay);

    updateDisplay();
    refreshFromStore();
}

void SplitPaneHeader::addTranslateButton()
{
    m_translateButton = new QPushButton(this);
    m_translateButton->setObjectName("paneTranslate");
    m_translateButton->setCheckable(true);
    m_translateButton->setFixedSize(20, 20);
    m_translateButton->setFlat(true);
    m_translateButton->setIcon(QIcon(":/icons/translate.svg"));
    m_translateButton->setIconSize(QSize(14, 14));
    m_translateButton->setCursor(Qt::PointingHandCursor);
    layout()->addWidget(m_translateButton);

    connect(m_translateButton, &QPushButton::clicked, this, [this](bool checked) {
        SettingsManager::instance()->setTranslatesChat(m_connectionKey.platform, m_channelName, checked);
    });
    connect(SettingsManager::instance(), &SettingsManager::chatTranslationToggled,
            this, &SplitPaneHeader::updateTranslateButton);
    connect(SettingsManager::instance(), &SettingsManager::settingsChanged,
            this, &SplitPaneHeader::updateTranslateButton);
    connect(ChatTranslator::instance(), &ChatTranslator::errorChanged,
            this, &SplitPaneHeader::updateTranslateButton);
    updateTranslateButton();
}

void SplitPaneHeader::updateTranslateButton()
{
    const auto* settings = SettingsManager::instance();
    const bool active = settings->translatesChat(m_connectionKey.platform, m_channelName);
    const QString error = active ? ChatTranslator::instance()->error() : QString();

    m_translateButton->setChecked(active);
    m_translateButton->setToolTip(!error.isEmpty() ? "Can't translate: " + error
                                  : active ? QString("Translating to %1").arg(settings->translationLanguage())
                                           : QString("Translate this chat to %1").arg(settings->translationLanguage()));
    m_translateButton->setStyleSheet(QString(
        "QPushButton { border: none; padding: 2px; border-radius: 3px; }"
        "QPushButton:hover { background-color: rgba(255, 255, 255, 0.1); }"
        "QPushButton:checked { background-color: %1; }").arg(error.isEmpty() ? "#9147ff" : "#b91c1c"));
}

void SplitPaneHeader::refreshFromStore()
{
    const auto* channel = ChannelStore::instance()->channel({m_connectionKey.platform, m_connectionKey.channelId});
    if (!channel) return;
    m_viewerCount = channel->viewerCount;
    setLive(channel->isLive);
}

void SplitPaneHeader::setChannelName(const QString& name)
{
    m_channelName = name;
    m_playButton->setChannel(m_connectionKey, name);
    if (m_translateButton) updateTranslateButton();
    updateDisplay();
}

void SplitPaneHeader::setConnectionState(ConnectionState state)
{
    m_connectionState = state;
    updateDisplay();
}

void SplitPaneHeader::setLive(bool live)
{
    m_isLive = live;
    updateDisplay();
}

void SplitPaneHeader::setCombined(bool combined)
{
    m_isCombined = combined;
    updateDisplay();
}

void SplitPaneHeader::updateDisplay()
{
    const auto* settings = SettingsManager::instance();
    QString text = m_connectionKey.title(m_channelName);

    // Add connection state indicator
    if (m_connectionState == ConnectionState::Connecting) {
        text += " ...";
    } else if (m_connectionState == ConnectionState::Error) {
        text += " !";
    }

    m_titleLabel->setText(text);
    if (m_accountIcon) {
        const auto mode = settings->paneAccountIcon();
        m_accountIcon->setVisible(mode == PaneAccountIcon::Always
                                  || (mode == PaneAccountIcon::CombinedTabs && m_isCombined));
    }
    const bool showsLive = m_isLive && m_connectionKey.isLive();
    m_liveDot->setVisible(showsLive && settings->showPaneLiveDot());
    m_viewersLabel->setVisible(showsLive && m_viewerCount > 0 && settings->showPaneViewers());
    m_viewersLabel->setText(formatViewerCount(m_viewerCount) + " viewers");
    // Video panes already show the stream
    m_playButton->setVisible((showsLive || m_connectionKey.isVod()) && m_contentType != PaneContentType::Video);
}

void SplitPaneHeader::mousePressEvent(QMouseEvent* event)
{
    if (event->button() == Qt::LeftButton) {
        m_dragStartPos = event->pos();
        m_isDragging = false;
    }
    QWidget::mousePressEvent(event);
}

void SplitPaneHeader::mouseMoveEvent(QMouseEvent* event)
{
    if (!(event->buttons() & Qt::LeftButton)) {
        return;
    }

    if (!m_isDragging) {
        int distance = (event->pos() - m_dragStartPos).manhattanLength();
        if (distance >= QApplication::startDragDistance()) {
            m_isDragging = true;

            // Create drag data with pane-specific MIME type
            QDrag* drag = new QDrag(this);
            QMimeData* mimeData = new QMimeData();

            // Use dedicated pane MIME type for split pane drags
            // Include source nodeId so we can remove the source pane after drop
            QByteArray paneData;
            QDataStream stream(&paneData, QIODevice::WriteOnly);
            stream << static_cast<int>(m_connectionKey.platform)
                   << m_connectionKey.channelId
                   << m_connectionKey.accountId
                   << m_channelName
                   << m_nodeId  // Source pane's nodeId for removal after drop
                   << static_cast<int>(m_contentType)  // Content type for proper widget creation
                   << m_connectionKey.view;

            mimeData->setData("application/x-streamchat-pane", paneData);
            mimeData->setText(m_channelName);

            drag->setMimeData(mimeData);

            // Create visual for drag
            QPixmap pixmap(size());
            pixmap.fill(Qt::transparent);
            QPainter painter(&pixmap);
            painter.setRenderHint(QPainter::Antialiasing);
            painter.setBrush(QColor(60, 60, 60, 200));
            painter.setPen(Qt::NoPen);
            painter.drawRoundedRect(rect(), 4, 4);
            painter.setPen(Qt::white);
            painter.drawText(rect(), Qt::AlignCenter, m_connectionKey.title(m_channelName));
            painter.end();

            drag->setPixmap(pixmap);
            drag->setHotSpot(event->pos());

            emit dragStarted(m_connectionKey, m_channelName);

            Qt::DropAction result = drag->exec(Qt::MoveAction | Qt::CopyAction);

            // If drag was accepted (moved), notify that this pane should be removed
            // This handles cross-window drops where the target window doesn't have access
            // to our SplitContainer
            if (result == Qt::MoveAction) {
                emit dragCompletedWithMove(m_nodeId);
            }

            m_isDragging = false;
        }
    }

    QWidget::mouseMoveEvent(event);
}

void SplitPaneHeader::paintEvent(QPaintEvent* event)
{
    Q_UNUSED(event);

    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);

    // Draw background
    QColor bgColor(45, 45, 45);
    painter.fillRect(rect(), bgColor);

    // Draw bottom border
    painter.setPen(QColor(60, 60, 60));
    painter.drawLine(0, height() - 1, width(), height() - 1);
}
