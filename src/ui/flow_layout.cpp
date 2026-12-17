#include "flow_layout.h"
#include <QWidget>

FlowLayout::FlowLayout(QWidget* parent, int margin, int hSpacing, int vSpacing)
    : QLayout(parent)
    , m_hSpace(hSpacing)
    , m_vSpace(vSpacing)
{
    setContentsMargins(margin, margin, margin, margin);
}

FlowLayout::~FlowLayout()
{
    QLayoutItem* item;
    while ((item = takeAt(0)))
        delete item;
}

void FlowLayout::addItem(QLayoutItem* item)
{
    m_itemList.append(item);
    invalidate();
}

int FlowLayout::horizontalSpacing() const
{
    if (m_hSpace >= 0) {
        return m_hSpace;
    }
    return smartSpacing(QStyle::PM_LayoutHorizontalSpacing);
}

int FlowLayout::verticalSpacing() const
{
    if (m_vSpace >= 0) {
        return m_vSpace;
    }
    return smartSpacing(QStyle::PM_LayoutVerticalSpacing);
}

int FlowLayout::count() const
{
    return m_itemList.size();
}

QLayoutItem* FlowLayout::itemAt(int index) const
{
    return m_itemList.value(index);
}

QLayoutItem* FlowLayout::takeAt(int index)
{
    if (index >= 0 && index < m_itemList.size()) {
        auto* item = m_itemList.takeAt(index);
        invalidate();
        return item;
    }
    return nullptr;
}

Qt::Orientations FlowLayout::expandingDirections() const
{
    return {};
}

bool FlowLayout::hasHeightForWidth() const
{
    return true;
}

int FlowLayout::heightForWidth(int width) const
{
    int height = doLayout(QRect(0, 0, width, 0), true);
    return height;
}

void FlowLayout::setGeometry(const QRect& rect)
{
    QLayout::setGeometry(rect);
    doLayout(rect, false);
}

QSize FlowLayout::sizeHint() const
{
    return minimumSize();
}

QSize FlowLayout::minimumSize() const
{
    QSize size;
    for (const QLayoutItem* item : m_itemList)
        size = size.expandedTo(item->minimumSize());

    const QMargins margins = contentsMargins();
    size += QSize(margins.left() + margins.right(), margins.top() + margins.bottom());
    return size;
}

int FlowLayout::doLayout(const QRect& rect, bool testOnly) const
{
    int left, top, right, bottom;
    getContentsMargins(&left, &top, &right, &bottom);
    QRect effectiveRect = rect.adjusted(+left, +top, -right, -bottom);

    // First pass: calculate row information (which items belong to each row and row heights)
    struct RowInfo {
        int startIndex;
        int endIndex;
        int height;
        int y;
    };
    QList<RowInfo> rows;

    int x = effectiveRect.x();
    int y = effectiveRect.y();
    int lineHeight = 0;
    int rowStart = 0;

    for (int i = 0; i < m_itemList.size(); ++i) {
        QLayoutItem* item = m_itemList[i];
        const QWidget* wid = item->widget();
        int spaceX = horizontalSpacing();
        if (spaceX == -1)
            spaceX = wid ? qMax(0, wid->style()->layoutSpacing(
                QSizePolicy::PushButton, QSizePolicy::PushButton, Qt::Horizontal)) : 0;
        int spaceY = verticalSpacing();
        if (spaceY == -1)
            spaceY = wid ? qMax(0, wid->style()->layoutSpacing(
                QSizePolicy::PushButton, QSizePolicy::PushButton, Qt::Vertical)) : 0;

        int nextX = x + item->sizeHint().width() + spaceX;
        if (nextX - spaceX > effectiveRect.right() + 1 && lineHeight > 0) {
            // End current row
            rows.append({rowStart, i - 1, lineHeight, y});
            rowStart = i;
            x = effectiveRect.x();
            y = y + lineHeight + spaceY;
            nextX = x + item->sizeHint().width() + spaceX;
            lineHeight = 0;
        }

        x = nextX;
        lineHeight = qMax(lineHeight, item->sizeHint().height());
    }
    // Add the last row
    if (rowStart < m_itemList.size()) {
        rows.append({rowStart, static_cast<int>(m_itemList.size() - 1), lineHeight, y});
    }

    // Second pass: position items with vertical centering within each row
    if (!testOnly) {
        for (const RowInfo& row : rows) {
            x = effectiveRect.x();
            for (int i = row.startIndex; i <= row.endIndex; ++i) {
                QLayoutItem* item = m_itemList[i];
                const QWidget* wid = item->widget();
                int spaceX = horizontalSpacing();
                if (spaceX == -1)
                    spaceX = wid ? qMax(0, wid->style()->layoutSpacing(
                        QSizePolicy::PushButton, QSizePolicy::PushButton, Qt::Horizontal)) : 0;

                QSize itemSize = item->sizeHint();
                // Center item vertically within the row
                int yOffset = (row.height - itemSize.height()) / 2;
                item->setGeometry(QRect(QPoint(x, row.y + yOffset), itemSize));

                x += itemSize.width() + spaceX;
            }
        }
    }

    return y + lineHeight - rect.y() + bottom;
}

int FlowLayout::smartSpacing(QStyle::PixelMetric pm) const
{
    QObject* parent = this->parent();
    if (!parent) {
        return -1;
    } else if (parent->isWidgetType()) {
        QWidget* pw = static_cast<QWidget*>(parent);
        return pw->style()->pixelMetric(pm, nullptr, pw);
    } else {
        return static_cast<QLayout*>(parent)->spacing();
    }
}
