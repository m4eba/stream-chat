import QtQuick

/**
 * Draggable handle for resizing split panes.
 * Place between two panes and connect ratioChanged to update the split ratio.
 */
Rectangle {
    id: root

    property bool isHorizontal: true  // true = left/right split, false = top/bottom
    property real minRatio: 0.15
    property real maxRatio: 0.85
    property real currentRatio: 0.5

    signal ratioChanged(real newRatio)

    // Handle dimensions
    width: isHorizontal ? 6 : parent.width
    height: isHorizontal ? parent.height : 6

    // Handle appearance
    color: dragArea.pressed ? "#6495ED" : (dragArea.containsMouse ? "#555" : "#3f3f46")
    radius: 2

    // Visual indicator line in center
    Rectangle {
        anchors.centerIn: parent
        width: root.isHorizontal ? 2 : 24
        height: root.isHorizontal ? 24 : 2
        color: "#666"
        radius: 1
        visible: dragArea.containsMouse || dragArea.pressed
    }

    MouseArea {
        id: dragArea
        // Much larger touch target for mobile - 40px beyond handle edges
        x: root.isHorizontal ? -20 : 0
        y: root.isHorizontal ? 0 : -20
        width: root.isHorizontal ? root.width + 40 : root.width
        height: root.isHorizontal ? root.height : root.height + 40

        hoverEnabled: true
        cursorShape: root.isHorizontal ? Qt.SizeHorCursor : Qt.SizeVerCursor
        preventStealing: true

        property real startPos: 0
        property real startRatio: 0

        onPressed: function(mouse) {
            // Calculate position relative to parent container
            let posInParent = mapToItem(root.parent, mouse.x, mouse.y)
            startPos = root.isHorizontal ? posInParent.x : posInParent.y
            startRatio = root.currentRatio
            mouse.accepted = true
        }

        onPositionChanged: function(mouse) {
            if (!pressed) return

            // Calculate new position relative to parent container
            let containerSize = root.isHorizontal ? root.parent.width : root.parent.height
            if (containerSize <= 0) return

            let posInParent = mapToItem(root.parent, mouse.x, mouse.y)
            let currentPos = root.isHorizontal ? posInParent.x : posInParent.y
            let delta = currentPos - startPos
            let deltaRatio = delta / containerSize

            // Calculate new ratio with constraints
            let newRatio = startRatio + deltaRatio
            newRatio = Math.max(root.minRatio, Math.min(root.maxRatio, newRatio))

            if (Math.abs(newRatio - root.currentRatio) > 0.001) {
                root.currentRatio = newRatio
                root.ratioChanged(newRatio)
            }
        }
    }

    // Touch-friendly larger hit area visualization on hover/press
    Rectangle {
        visible: dragArea.containsMouse || dragArea.pressed
        anchors.centerIn: parent
        width: root.isHorizontal ? 40 : parent.width
        height: root.isHorizontal ? parent.height : 40
        color: dragArea.pressed ? "#3366AA44" : "transparent"
        border.color: "#6495ED"
        border.width: dragArea.pressed ? 2 : 1
        opacity: 0.5
        radius: 4
    }
}
