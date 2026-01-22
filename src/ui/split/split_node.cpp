#include "split_node.h"
#include <QResizeEvent>

SplitNode::SplitNode(const QUuid& nodeId, SplitDirection direction, QWidget* parent)
    : QSplitter(parent)
    , m_nodeId(nodeId)
    , m_direction(direction)
{
    setOrientation(direction == SplitDirection::Horizontal
        ? Qt::Horizontal
        : Qt::Vertical);

    setChildrenCollapsible(false);
    setHandleWidth(4);

    // Track when user changes split ratio
    connect(this, &QSplitter::splitterMoved, this, &SplitNode::onSplitterMoved);

    // Style the splitter handle
    setStyleSheet(
        "QSplitter::handle {"
        "    background-color: #333;"
        "}"
        "QSplitter::handle:hover {"
        "    background-color: #555;"
        "}"
    );
}

void SplitNode::setFirstWidget(QWidget* widget)
{
    if (count() > 0) {
        QWidget* existing = this->widget(0);
        if (existing) {
            existing->setParent(nullptr);
        }
    }
    insertWidget(0, widget);
}

void SplitNode::setSecondWidget(QWidget* widget)
{
    if (count() > 1) {
        QWidget* existing = this->widget(1);
        if (existing) {
            existing->setParent(nullptr);
        }
    }

    // Ensure there's at least one widget before adding second
    while (count() < 1) {
        insertWidget(0, new QWidget(this));
    }

    insertWidget(1, widget);
}

QWidget* SplitNode::firstWidget() const
{
    if (count() > 0) {
        return widget(0);
    }
    return nullptr;
}

QWidget* SplitNode::secondWidget() const
{
    if (count() > 1) {
        return widget(1);
    }
    return nullptr;
}

double SplitNode::splitRatio() const
{
    QList<int> sizes = this->sizes();
    if (sizes.size() < 2) {
        return 0.5;
    }

    int total = sizes[0] + sizes[1];
    if (total == 0) {
        return 0.5;
    }

    return static_cast<double>(sizes[0]) / total;
}

void SplitNode::setSplitRatio(double ratio)
{
    if (ratio < 0.0) ratio = 0.0;
    if (ratio > 1.0) ratio = 1.0;

    m_pendingRatio = ratio;
    // Always defer ratio application to resizeEvent
    // The widget needs to have its final size for ratio to apply correctly
    m_ratioApplied = false;
}

void SplitNode::onSplitterMoved()
{
    // Only emit changes if our pending ratio has been applied first
    // This prevents Qt's automatic layout adjustments from overwriting our stored ratio
    if (!m_ratioApplied) {
        return;
    }
    double currentRatio = splitRatio();
    m_pendingRatio = currentRatio;
    emit splitRatioChanged(m_nodeId, currentRatio);
}

void SplitNode::resizeEvent(QResizeEvent* event)
{
    QSplitter::resizeEvent(event);

    // Apply pending ratio once widget has its final size
    if (!m_ratioApplied) {
        int total = (orientation() == Qt::Horizontal) ? width() : height();
        if (total > 0) {
            int first = static_cast<int>(total * m_pendingRatio);
            int second = total - first;
            setSizes({first, second});
            m_ratioApplied = true;
        }
    }
}
