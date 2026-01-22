#include "split_node.h"
#include <QShowEvent>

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

    int total = (orientation() == Qt::Horizontal) ? width() : height();
    if (total == 0) {
        // Widget not yet laid out - ratio will be applied in showEvent
        m_ratioApplied = false;
        return;
    }

    int first = static_cast<int>(total * ratio);
    int second = total - first;

    setSizes({first, second});
    m_ratioApplied = true;
}

void SplitNode::onSplitterMoved()
{
    m_pendingRatio = splitRatio();
    m_ratioApplied = true;
    emit splitRatioChanged(m_nodeId, m_pendingRatio);
}

void SplitNode::showEvent(QShowEvent* event)
{
    QSplitter::showEvent(event);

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
