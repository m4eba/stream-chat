#include "split_pane_header.h"
#include "core/viewer_count.h"
#include "services/channel_store.h"
#include "services/settings_manager.h"
#include "services/view_types.h"
#include "ui/tear_off_drag.h"
#include "view_drag.h"
#include <QMouseEvent>
#include <QPainter>
#include <QDrag>
#include <QMimeData>
#include <QApplication>
#include <QIcon>

SplitPaneHeader::SplitPaneHeader(const QUuid& nodeId, const ViewKey& view, const QString& channelName,
                                 QWidget* parent)
    : QWidget(parent)
    , m_nodeId(nodeId)
    , m_view(view)
    , m_channelName(channelName)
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

    const auto* type = ViewTypes::find(view.type);
    if (type && !type->icon.isEmpty()) {
        auto* icon = new QLabel(this);
        icon->setObjectName("paneViewIcon");
        icon->setPixmap(QIcon(type->icon).pixmap(14, 14));
        layout->addWidget(icon);
    }

    m_titleLabel = new QLabel(this);
    m_titleLabel->setStyleSheet("color: #ccc; font-size: 12px;");
    layout->addWidget(m_titleLabel);

    if (view.isChat()) {
        m_accountIcon = new AccountIcon(view.channel.accountId, this);
        layout->addWidget(m_accountIcon);
    }

    m_viewersLabel = new QLabel(this);
    m_viewersLabel->setObjectName("paneViewers");
    m_viewersLabel->setStyleSheet("color: #ef4444; font-size: 11px;");
    layout->addWidget(m_viewersLabel);

    m_playButton = new PlayButton(ViewKey::video(view.channel), channelName, this);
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

    m_closeButton = new QPushButton(this);
    m_closeButton->setFixedSize(20, 20);
    m_closeButton->setFlat(true);
    m_closeButton->setObjectName("paneClose");
    m_closeButton->setIcon(QIcon(":/icons/close.svg"));
    m_closeButton->setIconSize(QSize(14, 14));
    m_closeButton->setCursor(Qt::PointingHandCursor);
    m_closeButton->setToolTip(type ? type->closeText : ViewType().closeText);
    m_closeButton->setStyleSheet(
        "QPushButton { border: none; padding: 2px; }"
        "QPushButton:hover { background-color: rgba(255, 255, 255, 0.1); border-radius: 3px; }"
    );
    connect(m_closeButton, &QPushButton::clicked, this, &SplitPaneHeader::closeRequested);
    layout->addWidget(m_closeButton);

    // The store knows the live status of every channel, not only of the tab's first one
    connect(ChannelStore::instance(), &ChannelStore::liveStatusChanged, this, [this](const ChannelKey& changed) {
        if (changed == ChannelKey(m_view.channel.platform, m_view.channel.channelId)) refreshFromStore();
    });

    connect(SettingsManager::instance(), &SettingsManager::settingsChanged, this, &SplitPaneHeader::updateDisplay);

    updateDisplay();
    refreshFromStore();
}

void SplitPaneHeader::refreshFromStore()
{
    if (!ViewTypes::followsChannel(m_view)) return;
    const auto* channel = ChannelStore::instance()->channel({m_view.channel.platform, m_view.channel.channelId});
    if (!channel) return;
    m_viewerCount = channel->viewerCount;
    setLive(channel->isLive);
}

void SplitPaneHeader::setView(const ViewKey& view)
{
    m_view = view;
    updateDisplay();
}

void SplitPaneHeader::addWidgets(const QList<QWidget*>& widgets)
{
    auto* row = static_cast<QHBoxLayout*>(layout());
    int position = row->indexOf(m_titleLabel) + 1;
    for (auto* widget : widgets) row->insertWidget(position++, widget);
}

void SplitPaneHeader::addActions(const QList<QWidget*>& widgets)
{
    auto* row = static_cast<QHBoxLayout*>(layout());
    for (auto* widget : widgets) row->insertWidget(row->indexOf(m_closeButton), widget);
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
    QString text = ViewTypes::title(m_view, m_channelName);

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
    m_liveDot->setVisible(m_isLive && settings->showPaneLiveDot());
    m_viewersLabel->setVisible(m_isLive && m_viewerCount > 0 && settings->showPaneViewers());
    m_viewersLabel->setText(formatViewerCount(m_viewerCount) + " viewers");
    // Video panes already show the stream
    m_playButton->setVisible(m_isLive && !m_view.isVideo());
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

            QDrag* drag = new QDrag(this);
            QMimeData* mimeData = new QMimeData();
            ViewDrag::write(mimeData, {m_view, m_channelName, m_nodeId});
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
            painter.drawText(rect(), Qt::AlignCenter, ViewTypes::title(m_view, m_channelName));
            painter.end();

            drag->setPixmap(pixmap);
            drag->setHotSpot(event->pos());

            const DragEnd end = execTearOffDrag(drag);

            // If drag was accepted (moved), notify that this pane should be removed
            // This handles cross-window drops where the target window doesn't have access
            // to our SplitContainer
            if (end == DragEnd::Moved) {
                emit dragCompletedWithMove(m_nodeId);
            } else if (end == DragEnd::Outside) {
                emit droppedOutside(m_nodeId, QCursor::pos());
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
