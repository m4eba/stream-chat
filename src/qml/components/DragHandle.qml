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
        anchors.fill: parent
        anchors.margins: -8  // Larger touch target
        hoverEnabled: true
        cursorShape: root.isHorizontal ? Qt.SizeHorCursor : Qt.SizeVerCursor
        preventStealing: true

        property real startPos: 0
        property real startRatio: 0

        onPressed: function(mouse) {
            startPos = root.isHorizontal ? mouse.x + root.x : mouse.y + root.y
            startRatio = root.currentRatio
        }

        onPositionChanged: function(mouse) {
            if (!pressed) return

            // Calculate new position
            let containerSize = root.isHorizontal ? root.parent.width : root.parent.height
            if (containerSize <= 0) return

            let currentPos = root.isHorizontal ? mouse.x + root.x : mouse.y + root.y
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

    // Touch-friendly larger hit area visualization on hover
    Rectangle {
        visible: dragArea.containsMouse && !dragArea.pressed
        anchors.centerIn: parent
        width: root.isHorizontal ? 16 : parent.width
        height: root.isHorizontal ? parent.height : 16
        color: "transparent"
        border.color: "#6495ED"
        border.width: 1
        opacity: 0.3
        radius: 2
    }
}
