#ifndef FLOW_TAB_BAR_H
#define FLOW_TAB_BAR_H

#include <QWidget>
#include <QList>
#include <QColor>
#include <QPushButton>
#include <QLabel>
#include "flow_layout.h"
#include "core/models/channel.h"
#include "core/models/connection_state.h"

class DraggableTabWidget;

class FlowTabBar : public QWidget {
    Q_OBJECT

public:
    explicit FlowTabBar(QWidget* parent = nullptr);

    int addTab(const Channel& channel, const QColor& accountColor = QColor());
    void removeTab(int index);
    void updateTab(int index, const Channel& channel);
    void updateConnectionState(int index, ConnectionState state);
    void setTabFavorite(int index, bool favorite);
    void setTabAccountColor(int index, const QColor& color);
    void setTabName(int index, const QString& name);
    void setAutoTabName(int index, const QStringList& channelNames, int maxLength = 25);
    void clearAutoName(int index);
    bool isAutoName(int index) const;
    QString tabName(int index) const;

    int currentIndex() const { return m_currentIndex; }
    void setCurrentIndex(int index);
    int count() const { return m_tabs.size(); }

    int indexOfWidget(QWidget* widget) const;
    void moveTab(int from, int to);
    void setHoveredTab(int index);
    void setDragging(bool dragging);
    Channel channelAt(int index) const;

signals:
    void currentChanged(int index);
    void tabCloseRequested(int index);
    void tabHideRequested(int index);
    void tabRenameRequested(int index);
    void favoriteToggled(int index, bool favorite);
    void tabMoved(int from, int to);
    void openInPlayerRequested(int index);

protected:
    void dragEnterEvent(QDragEnterEvent* event) override;
    void dragMoveEvent(QDragMoveEvent* event) override;
    void dragLeaveEvent(QDragLeaveEvent* event) override;
    void dropEvent(QDropEvent* event) override;
    void paintEvent(QPaintEvent* event) override;

private:
    void updateTabStyle(int index);
    QString getTabText(int index) const;
    int dropIndexAtPosition(const QPoint& pos) const;

    struct TabData {
        DraggableTabWidget* container;
        QWidget* colorIndicator;
        QWidget* liveIndicator;
        QPushButton* button;
        QPushButton* playerButton;
        QPushButton* closeButton;
        Channel channel;
        ConnectionState connectionState = ConnectionState::Disconnected;
        bool isFavorite = false;
        QColor accountColor;
        QString customName;    // If set, overrides channel displayName
        bool autoName = false; // True = name was auto-generated from split channels
    };

    FlowLayout* m_layout;
    QList<TabData> m_tabs;
    int m_currentIndex = -1;
    int m_hoveredIndex = -1;
    int m_dropIndicatorIndex = -1;
    bool m_isDragging = false;
};

// Draggable container widget for tabs
class DraggableTabWidget : public QWidget {
    Q_OBJECT

public:
    explicit DraggableTabWidget(FlowTabBar* tabBar, QWidget* parent = nullptr);

protected:
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void enterEvent(QEnterEvent* event) override;
    void leaveEvent(QEvent* event) override;

private:
    FlowTabBar* m_tabBar;
    QPoint m_dragStartPos;
    bool m_dragging = false;
};

#endif // FLOW_TAB_BAR_H
