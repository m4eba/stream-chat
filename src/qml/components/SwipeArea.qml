import QtQuick

// Notices vertical swipes without taking touches from the items below it
Item {
    id: root

    signal swiped(bool up)

    PointHandler {
        property real turnY: NaN  // Not known before the first position of a touch

        // Scene position, because this item may move with the swipe
        readonly property real fingerY: point.scenePosition.y

        onActiveChanged: turnY = NaN
        onFingerYChanged: {
            if (!active) return
            if (isNaN(turnY)) {
                turnY = fingerY
            } else if (Math.abs(fingerY - turnY) > 40) {
                root.swiped(fingerY < turnY)
                turnY = fingerY
            }
        }
    }
}
