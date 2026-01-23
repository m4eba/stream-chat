#include "flow_tab_bar.h"
#include <QHBoxLayout>
#include <QMenu>
#include <QMouseEvent>
#include <QDrag>
#include <QMimeData>
#include <QDataStream>
#include <QApplication>
#include <QPainter>

// DraggableTabWidget implementation
DraggableTabWidget::DraggableTabWidget(FlowTabBar* tabBar, QWidget* parent)
    : QWidget(parent)
    , m_tabBar(tabBar)
{
    setCursor(Qt::PointingHandCursor);
    setMouseTracking(true);
}

void DraggableTabWidget::mousePressEvent(QMouseEvent* event)
{
    if (event->button() == Qt::LeftButton) {
        m_dragStartPos = event->pos();
        m_dragging = false;
    }
    QWidget::mousePressEvent(event);
}

void DraggableTabWidget::mouseMoveEvent(QMouseEvent* event)
{
    if (!(event->buttons() & Qt::LeftButton)) {
        QWidget::mouseMoveEvent(event);
        return;
    }

    if ((event->pos() - m_dragStartPos).manhattanLength() < QApplication::startDragDistance()) {
        QWidget::mouseMoveEvent(event);
        return;
    }

    m_dragging = true;

    QDrag* drag = new QDrag(this);
    QMimeData* mimeData = new QMimeData;

    int index = m_tabBar->indexOfWidget(this);
    mimeData->setData("application/x-flowtab-index", QByteArray::number(index));

    // Also add channel data for sidebar drops and player window drops
    // Format: tabIndex, name, displayName, platform (same as ChannelTileWidget)
    Channel ch = m_tabBar->channelAt(index);
    if (!ch.name().isEmpty()) {
        QByteArray channelData;
        QDataStream stream(&channelData, QIODevice::WriteOnly);
        stream << index << ch.name() << ch.displayName() << static_cast<int>(ch.platform());
        mimeData->setData("application/x-streamchat-channel", channelData);
    }

    drag->setMimeData(mimeData);

    // Create a pixmap of the tab for the drag visual
    QPixmap pixmap = grab();
    drag->setPixmap(pixmap);
    drag->setHotSpot(event->pos());

    m_tabBar->setDragging(true);
    drag->exec(Qt::MoveAction | Qt::CopyAction);
    m_tabBar->setDragging(false);
    m_dragging = false;
}

void DraggableTabWidget::mouseReleaseEvent(QMouseEvent* event)
{
    if (!m_dragging && event->button() == Qt::LeftButton) {
        // It was a click, not a drag - select the tab
        int index = m_tabBar->indexOfWidget(this);
        if (index >= 0) {
            m_tabBar->setCurrentIndex(index);
        }
    }
    m_dragging = false;
    QWidget::mouseReleaseEvent(event);
}

void DraggableTabWidget::enterEvent(QEnterEvent* event)
{
    QWidget::enterEvent(event);
    m_tabBar->setHoveredTab(m_tabBar->indexOfWidget(this));
}

void DraggableTabWidget::leaveEvent(QEvent* event)
{
    QWidget::leaveEvent(event);
    m_tabBar->setHoveredTab(-1);
}

// FlowTabBar implementation
FlowTabBar::FlowTabBar(QWidget* parent)
    : QWidget(parent)
    , m_layout(new FlowLayout(this, 4, 6, 4))
{
    setLayout(m_layout);
    setAcceptDrops(true);
    setMouseTracking(true);
}

int FlowTabBar::addTab(const Channel& channel, const QColor& accountColor)
{
    TabData tab;
    tab.channel = channel;
    tab.isFavorite = channel.isFavorite();
    tab.accountColor = accountColor;

    // Container for tab button + close button
    tab.container = new DraggableTabWidget(this, this);
    QHBoxLayout* containerLayout = new QHBoxLayout(tab.container);
    containerLayout->setContentsMargins(6, 0, 2, 0);
    containerLayout->setSpacing(2);

    // Live indicator dot
    tab.liveIndicator = new QWidget(tab.container);
    tab.liveIndicator->setFixedSize(6, 6);
    tab.liveIndicator->setStyleSheet(
        "background-color: #eb0400; border-radius: 3px;"
    );
    tab.liveIndicator->setVisible(channel.isLive());

    // Button area with name and color underline
    QWidget* buttonArea = new QWidget(tab.container);
    buttonArea->setStyleSheet("background: transparent;");
    QVBoxLayout* buttonAreaLayout = new QVBoxLayout(buttonArea);
    buttonAreaLayout->setContentsMargins(0, 2, 0, 2);
    buttonAreaLayout->setSpacing(0);

    // Main tab button (just for the text)
    tab.button = new QPushButton(buttonArea);
    tab.button->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
    tab.button->setFocusPolicy(Qt::NoFocus);
    tab.button->setAttribute(Qt::WA_TransparentForMouseEvents); // Let container handle clicks
    buttonAreaLayout->addWidget(tab.button);

    // Color indicator (underline under the name)
    tab.colorIndicator = new QWidget(buttonArea);
    tab.colorIndicator->setFixedHeight(2);
    if (accountColor.isValid()) {
        tab.colorIndicator->setStyleSheet(
            QString("background-color: %1;").arg(accountColor.name())
        );
    } else {
        tab.colorIndicator->setVisible(false);
    }
    buttonAreaLayout->addWidget(tab.colorIndicator);

    // Player button - hidden but kept for signal compatibility
    tab.playerButton = new QPushButton(tab.container);
    tab.playerButton->hide();

    // Close button with X icon (always sized, visibility controlled by opacity)
    tab.closeButton = new QPushButton(tab.container);
    tab.closeButton->setFixedSize(16, 16);
    tab.closeButton->setCursor(Qt::PointingHandCursor);
    tab.closeButton->setToolTip("Close tab");
    tab.closeButton->setText(QString::fromUtf8("\u2715")); // X Unicode cross

    containerLayout->addWidget(tab.liveIndicator);
    containerLayout->addWidget(buttonArea);
    containerLayout->addWidget(tab.closeButton);
    tab.container->setLayout(containerLayout);

    int index = m_tabs.size();
    m_tabs.append(tab);

    updateTabStyle(index);
    m_layout->addWidget(tab.container);

    // Connect player button
    connect(tab.playerButton, &QPushButton::clicked, this, [this]() {
        for (int i = 0; i < m_tabs.size(); ++i) {
            if (m_tabs[i].playerButton == sender()) {
                emit openInPlayerRequested(i);
                break;
            }
        }
    });

    // Connect close button
    connect(tab.closeButton, &QPushButton::clicked, this, [this]() {
        for (int i = 0; i < m_tabs.size(); ++i) {
            if (m_tabs[i].closeButton == sender()) {
                emit tabCloseRequested(i);
                break;
            }
        }
    });

    // Context menu on the container
    tab.container->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(tab.container, &QWidget::customContextMenuRequested, this, [this, index](const QPoint& pos) {
        // Find the actual current index of this tab
        int actualIndex = -1;
        QWidget* senderWidget = qobject_cast<QWidget*>(sender());
        for (int i = 0; i < m_tabs.size(); ++i) {
            if (m_tabs[i].container == senderWidget) {
                actualIndex = i;
                break;
            }
        }
        if (actualIndex < 0) return;

        QMenu menu(this);

        QAction* renameAction = menu.addAction("Rename Tab");
        connect(renameAction, &QAction::triggered, this, [this, actualIndex]() {
            emit tabRenameRequested(actualIndex);
        });

        QAction* hideAction = menu.addAction("Hide Tab");
        connect(hideAction, &QAction::triggered, this, [this, actualIndex]() {
            emit tabHideRequested(actualIndex);
        });

        menu.addSeparator();

        QAction* closeAction = menu.addAction("Close Tab");
        connect(closeAction, &QAction::triggered, this, [this, actualIndex]() {
            emit tabCloseRequested(actualIndex);
        });

        menu.exec(senderWidget->mapToGlobal(pos));
    });

    if (m_currentIndex < 0) {
        setCurrentIndex(0);
    }

    return index;
}

void FlowTabBar::removeTab(int index)
{
    if (index < 0 || index >= m_tabs.size()) return;

    TabData& tab = m_tabs[index];
    m_layout->removeWidget(tab.container);
    tab.container->deleteLater();
    m_tabs.removeAt(index);

    // Update current index
    if (m_currentIndex >= m_tabs.size()) {
        m_currentIndex = m_tabs.size() - 1;
    }
    if (m_currentIndex >= 0) {
        updateTabStyle(m_currentIndex);
        emit currentChanged(m_currentIndex);
    }
}

void FlowTabBar::updateTab(int index, const Channel& channel)
{
    if (index < 0 || index >= m_tabs.size()) return;

    m_tabs[index].channel = channel;
    m_tabs[index].isFavorite = channel.isFavorite();
    updateTabStyle(index);
}

void FlowTabBar::updateConnectionState(int index, ConnectionState state)
{
    if (index < 0 || index >= m_tabs.size()) return;

    m_tabs[index].connectionState = state;
    updateTabStyle(index);
}

void FlowTabBar::setTabFavorite(int index, bool favorite)
{
    if (index < 0 || index >= m_tabs.size()) return;

    m_tabs[index].isFavorite = favorite;
    updateTabStyle(index);
}

void FlowTabBar::setTabAccountColor(int index, const QColor& color)
{
    if (index < 0 || index >= m_tabs.size()) return;

    m_tabs[index].accountColor = color;
    TabData& tab = m_tabs[index];

    if (color.isValid()) {
        tab.colorIndicator->setStyleSheet(
            QString("background-color: %1;").arg(color.name())
        );
        tab.colorIndicator->setVisible(true);
    } else {
        tab.colorIndicator->setVisible(false);
    }
}

void FlowTabBar::setCurrentIndex(int index)
{
    if (index < 0 || index >= m_tabs.size()) return;
    if (index == m_currentIndex) return;

    int oldIndex = m_currentIndex;
    m_currentIndex = index;

    if (oldIndex >= 0 && oldIndex < m_tabs.size()) {
        updateTabStyle(oldIndex);
    }
    updateTabStyle(index);

    emit currentChanged(index);
}

void FlowTabBar::setHoveredTab(int index)
{
    if (m_hoveredIndex == index) return;

    int oldHovered = m_hoveredIndex;
    m_hoveredIndex = index;

    if (oldHovered >= 0 && oldHovered < m_tabs.size()) {
        updateTabStyle(oldHovered);
    }
    if (index >= 0 && index < m_tabs.size()) {
        updateTabStyle(index);
    }
}

void FlowTabBar::setDragging(bool dragging)
{
    m_isDragging = dragging;
    if (!dragging) {
        m_dropIndicatorIndex = -1;
        update();
    }
}

int FlowTabBar::indexOfWidget(QWidget* widget) const
{
    for (int i = 0; i < m_tabs.size(); ++i) {
        if (m_tabs[i].container == widget) {
            return i;
        }
    }
    return -1;
}

void FlowTabBar::moveTab(int from, int to)
{
    if (from < 0 || from >= m_tabs.size()) return;
    if (to < 0 || to > m_tabs.size()) return;
    if (from == to || from == to - 1) return;

    // Adjust 'to' if moving forward
    int actualTo = (from < to) ? to - 1 : to;

    // Move in our list
    TabData tab = m_tabs.takeAt(from);
    m_tabs.insert(actualTo, tab);

    // Rebuild the layout
    while (m_layout->count() > 0) {
        m_layout->takeAt(0);
    }
    for (const TabData& t : m_tabs) {
        m_layout->addWidget(t.container);
    }

    // Update current index
    if (m_currentIndex == from) {
        m_currentIndex = actualTo;
    } else if (from < actualTo && m_currentIndex > from && m_currentIndex <= actualTo) {
        m_currentIndex--;
    } else if (from > actualTo && m_currentIndex >= actualTo && m_currentIndex < from) {
        m_currentIndex++;
    }

    // Update all tab styles
    for (int i = 0; i < m_tabs.size(); ++i) {
        updateTabStyle(i);
    }

    emit tabMoved(from, actualTo);
}

int FlowTabBar::dropIndexAtPosition(const QPoint& pos) const
{
    if (m_tabs.isEmpty()) return 0;

    // Find tabs on the same row as the cursor (by y position)
    int firstTabInRow = -1;
    int lastTabInRow = -1;

    for (int i = 0; i < m_tabs.size(); ++i) {
        QRect rect = m_tabs[i].container->geometry();

        // Check if this tab is on the same row as cursor
        if (pos.y() >= rect.top() && pos.y() <= rect.bottom()) {
            if (firstTabInRow < 0) {
                firstTabInRow = i;
            }
            lastTabInRow = i;
        } else if (firstTabInRow >= 0) {
            // We've moved past the row, stop
            break;
        }
    }

    if (firstTabInRow < 0) {
        // Cursor not on any row, return end
        return m_tabs.size();
    }

    // Find insertion point in this row based on x position
    // Use center of each tab as the decision boundary
    for (int i = firstTabInRow; i <= lastTabInRow; ++i) {
        QRect rect = m_tabs[i].container->geometry();

        // If cursor x is before this tab's center, insert before this tab
        if (pos.x() < rect.center().x()) {
            return i;
        }
    }

    // Cursor is past all tabs in row, insert after last tab in row
    return lastTabInRow + 1;
}

void FlowTabBar::dragEnterEvent(QDragEnterEvent* event)
{
    if (event->mimeData()->hasFormat("application/x-flowtab-index") ||
        event->mimeData()->hasFormat("application/x-streamchat-channel")) {
        event->acceptProposedAction();
        m_isDragging = true;
    }
}

void FlowTabBar::dragMoveEvent(QDragMoveEvent* event)
{
    if (event->mimeData()->hasFormat("application/x-flowtab-index") ||
        event->mimeData()->hasFormat("application/x-streamchat-channel")) {
        event->acceptProposedAction();
        int newDropIndex = dropIndexAtPosition(event->position().toPoint());
        if (newDropIndex != m_dropIndicatorIndex) {
            m_dropIndicatorIndex = newDropIndex;
            update(); // Trigger repaint to show drop indicator
        }
    }
}

void FlowTabBar::dragLeaveEvent(QDragLeaveEvent* event)
{
    Q_UNUSED(event);
    m_dropIndicatorIndex = -1;
    m_isDragging = false;
    update();
}

void FlowTabBar::dropEvent(QDropEvent* event)
{
    int fromIndex = -1;

    // Get source index from either format
    if (event->mimeData()->hasFormat("application/x-flowtab-index")) {
        fromIndex = event->mimeData()->data("application/x-flowtab-index").toInt();
    } else if (event->mimeData()->hasFormat("application/x-streamchat-channel")) {
        QByteArray data = event->mimeData()->data("application/x-streamchat-channel");
        QDataStream stream(&data, QIODevice::ReadOnly);
        stream >> fromIndex;
    } else {
        return;
    }

    int toIndex = dropIndexAtPosition(event->position().toPoint());

    m_dropIndicatorIndex = -1;
    m_isDragging = false;
    update();

    if (fromIndex >= 0 && fromIndex < m_tabs.size() && toIndex >= 0) {
        moveTab(fromIndex, toIndex);
    }

    event->acceptProposedAction();
}

void FlowTabBar::paintEvent(QPaintEvent* event)
{
    QWidget::paintEvent(event);

    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);

    // Draw drop indicator
    if (m_isDragging && m_dropIndicatorIndex >= 0) {
        int x = 0;
        int top = 0;
        int bottom = height();

        if (m_dropIndicatorIndex < m_tabs.size()) {
            // Insert before this tab
            QWidget* container = m_tabs[m_dropIndicatorIndex].container;
            QRect rect = container->geometry();
            x = rect.left() - 3;
            top = rect.top();
            bottom = rect.bottom();
        } else if (!m_tabs.isEmpty()) {
            // Insert after last tab
            QWidget* lastContainer = m_tabs.last().container;
            QRect rect = lastContainer->geometry();
            x = rect.right() + 3;
            top = rect.top();
            bottom = rect.bottom();
        }

        // Draw a vertical line as drop indicator
        painter.setPen(QPen(QColor("#9147ff"), 3));
        painter.drawLine(x, top + 2, x, bottom - 2);

        // Draw small triangles at top and bottom
        painter.setBrush(QColor("#9147ff"));
        painter.setPen(Qt::NoPen);

        QPolygon topArrow;
        topArrow << QPoint(x - 5, top) << QPoint(x + 5, top) << QPoint(x, top + 6);
        painter.drawPolygon(topArrow);

        QPolygon bottomArrow;
        bottomArrow << QPoint(x - 5, bottom) << QPoint(x + 5, bottom) << QPoint(x, bottom - 6);
        painter.drawPolygon(bottomArrow);
    }
}

void FlowTabBar::updateTabStyle(int index)
{
    if (index < 0 || index >= m_tabs.size()) return;

    TabData& tab = m_tabs[index];
    bool isSelected = (index == m_currentIndex);
    bool isHovered = (index == m_hoveredIndex);

    tab.button->setText(getTabText(index));

    // Update live indicator visibility
    tab.liveIndicator->setVisible(tab.channel.isLive());

    // Close button always present for sizing, but only visible (via color) when hovered or selected
    bool showCloseButton = isSelected || isHovered;

    // Container style - active tab stands out more
    QString containerStyle;
    if (isSelected) {
        containerStyle =
            "DraggableTabWidget { "
            "   background-color: #2d2d35; "
            "   border: 1px solid #9147ff; "
            "   border-bottom: 2px solid #9147ff; "
            "   border-radius: 4px 4px 0 0; "
            "}";
    } else if (isHovered) {
        containerStyle =
            "DraggableTabWidget { "
            "   background-color: rgba(255, 255, 255, 0.06); "
            "   border: 1px solid #4d4d55; "
            "   border-bottom: none; "
            "   border-radius: 4px 4px 0 0; "
            "}";
    } else {
        containerStyle =
            "DraggableTabWidget { "
            "   background-color: transparent; "
            "   border: 1px solid transparent; "
            "   border-bottom: none; "
            "   border-radius: 4px 4px 0 0; "
            "}";
    }
    tab.container->setStyleSheet(containerStyle);

    // Button style - compact padding
    QString buttonStyle;
    if (isSelected) {
        buttonStyle =
            "QPushButton { "
            "   background-color: transparent; "
            "   color: #ffffff; "
            "   border: none; "
            "   padding: 4px 6px; "
            "   font-size: 12px; "
            "   font-weight: 600; "
            "   text-align: left; "
            "}";
    } else {
        buttonStyle =
            "QPushButton { "
            "   background-color: transparent; "
            "   color: #9d9da5; "
            "   border: none; "
            "   padding: 4px 6px; "
            "   font-size: 12px; "
            "   font-weight: 500; "
            "   text-align: left; "
            "}";
    }
    tab.button->setStyleSheet(buttonStyle);

    // Close button style - compact
    QString closeStyle;
    if (showCloseButton) {
        closeStyle =
            "QPushButton { "
            "   background-color: transparent; "
            "   color: #7d7d85; "
            "   border: none; "
            "   border-radius: 8px; "
            "   font-size: 12px; "
            "   font-weight: bold; "
            "   padding: 0; "
            "   margin: 0; "
            "} "
            "QPushButton:hover { "
            "   background-color: rgba(255, 255, 255, 0.12); "
            "   color: #efeff1; "
            "}";
    } else {
        // Hidden state - fully transparent but still takes up space
        closeStyle =
            "QPushButton { "
            "   background-color: transparent; "
            "   color: transparent; "
            "   border: none; "
            "   padding: 0; "
            "   margin: 0; "
            "}";
    }
    tab.closeButton->setStyleSheet(closeStyle);
}

QString FlowTabBar::getTabText(int index) const
{
    if (index < 0 || index >= m_tabs.size()) return QString();

    const TabData& tab = m_tabs[index];
    QString text = tab.customName.isEmpty() ? tab.channel.displayName() : tab.customName;

    // Connection state indicator
    if (tab.connectionState == ConnectionState::Error) {
        text += " !";
    }

    return text;
}

void FlowTabBar::setTabName(int index, const QString& name)
{
    if (index < 0 || index >= m_tabs.size()) return;

    m_tabs[index].customName = name;
    m_tabs[index].autoName = false;
    updateTabStyle(index);
}

void FlowTabBar::setAutoTabName(int index, const QStringList& channelNames, int maxLength)
{
    if (index < 0 || index >= m_tabs.size()) return;

    QString newName = channelNames.join(", ");

    if (newName.length() > maxLength) {
        newName = newName.left(maxLength - 3) + "...";
    }

    m_tabs[index].customName = newName;
    m_tabs[index].autoName = true;
    updateTabStyle(index);
}

void FlowTabBar::clearAutoName(int index)
{
    if (index < 0 || index >= m_tabs.size()) return;

    if (m_tabs[index].autoName) {
        m_tabs[index].customName.clear();
        m_tabs[index].autoName = false;
        updateTabStyle(index);
    }
}

bool FlowTabBar::isAutoName(int index) const
{
    if (index < 0 || index >= m_tabs.size()) return false;
    return m_tabs[index].autoName;
}

QString FlowTabBar::tabName(int index) const
{
    if (index < 0 || index >= m_tabs.size()) return QString();

    const TabData& tab = m_tabs[index];
    return tab.customName.isEmpty() ? tab.channel.displayName() : tab.customName;
}

Channel FlowTabBar::channelAt(int index) const
{
    if (index < 0 || index >= m_tabs.size()) {
        return Channel();
    }
    return m_tabs[index].channel;
}
