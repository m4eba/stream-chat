import QtQuick

Item {
    id: root

    property string zone: "none"  // "left", "right", "top", "bottom", "center"
    property bool active: false
    property bool canStack: true  // Has top and bottom zones
    property bool canSplitSideways: true  // Has left and right zones

    visible: active && zone !== "none"

    Rectangle {
        id: highlight
        color: "#4066a3ff"
        border.width: 2
        border.color: "#6495ED"
        radius: 4

        states: [
            State {
                name: "left"
                when: zone === "left"
                PropertyChanges {
                    target: highlight
                    x: 0
                    y: 0
                    width: parent.width / 2
                    height: parent.height
                }
            },
            State {
                name: "right"
                when: zone === "right"
                PropertyChanges {
                    target: highlight
                    x: parent.width / 2
                    y: 0
                    width: parent.width / 2
                    height: parent.height
                }
            },
            State {
                name: "top"
                when: zone === "top"
                PropertyChanges {
                    target: highlight
                    x: 0
                    y: 0
                    width: parent.width
                    height: parent.height / 2
                }
            },
            State {
                name: "bottom"
                when: zone === "bottom"
                PropertyChanges {
                    target: highlight
                    x: 0
                    y: parent.height / 2
                    width: parent.width
                    height: parent.height / 2
                }
            },
            State {
                name: "center"
                when: zone === "center"
                PropertyChanges {
                    target: highlight
                    x: 0
                    y: 0
                    width: parent.width
                    height: parent.height
                }
            }
        ]

        transitions: Transition {
            PropertyAnimation {
                properties: "x,y,width,height"
                duration: 150
                easing.type: Easing.OutQuad
            }
        }
    }

    // Zone detection helper
    function detectZone(localX, localY) {
        let w = width
        let h = height
        let edgeSize = Math.min(w, h) / 4

        if (canSplitSideways && localX < edgeSize) return "left"
        if (canSplitSideways && localX > w - edgeSize) return "right"
        if (canStack && localY < edgeSize) return "top"
        if (canStack && localY > h - edgeSize) return "bottom"
        return "center"
    }
}
