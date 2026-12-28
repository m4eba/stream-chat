#ifndef TEAR_OFF_DRAG_H
#define TEAR_OFF_DRAG_H

class QDrag;

// How a drag ended of something that can move to another window of the app, or to a new one
enum class DragEnd {
    Kept,    // Cancelled, copied, or released where one of our windows doesn't take it
    Moved,   // One of our windows took it, so it leaves its old place
    Outside  // Released outside all our windows, whatever is there
};

DragEnd execTearOffDrag(QDrag* drag);

#endif // TEAR_OFF_DRAG_H
