#ifndef DROP_HIGHLIGHT_H
#define DROP_HIGHLIGHT_H

#include <QWidget>
#include "split_tree.h"

// Covers the part of its parent that a dropped pane will take. A widget on top of all others, because
// they cover whatever the parent itself paints
class DropHighlight : public QWidget {
public:
    explicit DropHighlight(const QString& name, QWidget* parent);

    DropZone zone() const { return m_zone; }
    void setZone(DropZone zone);

private:
    DropZone m_zone = DropZone::None;
};

#endif // DROP_HIGHLIGHT_H
