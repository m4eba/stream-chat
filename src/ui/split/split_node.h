#ifndef SPLIT_NODE_H
#define SPLIT_NODE_H

#include <QSplitter>
#include <QUuid>
#include "split_tree.h"

class SplitNode : public QSplitter
{
    Q_OBJECT

public:
    explicit SplitNode(const QUuid& nodeId, SplitDirection direction, QWidget* parent = nullptr);

    QUuid nodeId() const { return m_nodeId; }
    SplitDirection splitDirection() const { return m_direction; }

    void setFirstWidget(QWidget* widget);
    void setSecondWidget(QWidget* widget);

    QWidget* firstWidget() const;
    QWidget* secondWidget() const;

    double splitRatio() const;
    void setSplitRatio(double ratio);

signals:
    void splitRatioChanged(const QUuid& nodeId, double ratio);

protected:
    void resizeEvent(QResizeEvent* event) override;

private slots:
    void onSplitterMoved();

private:
    QUuid m_nodeId;
    SplitDirection m_direction;
    double m_pendingRatio = 0.5;
    bool m_ratioApplied = false;
};

#endif // SPLIT_NODE_H
