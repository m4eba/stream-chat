import QtQuick
import QtQuick.Controls
// import QtQuick.Controls.Material  -- disabled for Basic style
import QtQuick.Layouts

Rectangle {
    id: root
    width: Math.min(contentRow.width + 24, 160)
    height: 36

    property string text: ""
    property bool isActive: false
    property bool isLive: false
    property string platform: "twitch"
    property int tabId: -1
    property bool isDragging: false

    // Additional properties for split drops
    property string channelId: ""
    property string channelName: ""
    property int accountId: 0

    signal clicked()
    signal closeClicked()
    signal longPressed()
    signal dragStarted(int tabId, string text, real globalX, real globalY)
    signal dragPositionChanged(real globalX, real globalY)
    signal dragEnded()
    signal swipeDown()
    signal swipeUp()

    property bool isBeingDragged: false
    property real swipeStartY: 0

    // Qt Quick Drag support for split drops
    Drag.active: isBeingDragged
    Drag.keys: ["streamchat/tab"]
    Drag.mimeData: ({
        "tabId": root.tabId.toString(),
        "displayName": root.text,
        "platform": root.platform,
        "channelId": root.channelId,
        "channelName": root.channelName,
        "isLive": root.isLive ? "true" : "false",
        "accountId": root.accountId.toString()
    })
    Drag.hotSpot.x: width / 2
    Drag.hotSpot.y: height / 2

    color: isDragging ? "#4f4f53" : (isActive ? "#2f2f33" : "transparent")
    radius: 4
    opacity: isDragging ? 0.5 : 1.0
    scale: isDragging ? 0.95 : 1.0

    Behavior on scale { NumberAnimation { duration: 150 } }
    Behavior on opacity { NumberAnimation { duration: 150 } }

    // Long-press timer (1 second)
    Timer {
        id: longPressTimer
        interval: 1000
        onTriggered: {
            if (tabMouseArea.pressed) {
                root.isBeingDragged = true
                var globalPos = root.mapToGlobal(tabMouseArea.mouseX, tabMouseArea.mouseY)
                root.dragStarted(root.tabId, root.text, globalPos.x, globalPos.y)
            }
        }
    }

    // Tab click area
    MouseArea {
        id: tabMouseArea
        anchors.fill: parent

        onPressed: function(mouse) {
            longPressTimer.start()
            root.swipeStartY = mouse.y
        }

        onPositionChanged: function(mouse) {
            if (root.isBeingDragged) {
                var globalPos = root.mapToGlobal(mouse.x, mouse.y)
                root.dragPositionChanged(globalPos.x, globalPos.y)
            }
        }

        onReleased: function(mouse) {
            longPressTimer.stop()
            if (root.isBeingDragged) {
                root.Drag.drop()  // Complete the Qt Quick drag operation
                root.dragEnded()
                root.isBeingDragged = false
            } else {
                // Check for vertical swipe
                var dy = mouse.y - root.swipeStartY
                if (Math.abs(dy) > 30) {
                    if (dy > 0) {
                        root.swipeDown()
                    } else {
                        root.swipeUp()
                    }
                }
            }
        }

        onCanceled: {
            longPressTimer.stop()
            if (root.isBeingDragged) {
                root.Drag.cancel()  // Cancel the Qt Quick drag operation
                root.dragEnded()
                root.isBeingDragged = false
            }
        }

        onClicked: function(mouse) {
            // Don't handle click if we were dragging
            if (root.isBeingDragged) return

            // Check if click is in close button area
            if (closeBtn.visible) {
                var btnPos = closeBtn.mapToItem(root, 0, 0)
                if (mouse.x >= btnPos.x && mouse.x <= btnPos.x + closeBtn.width &&
                    mouse.y >= btnPos.y && mouse.y <= btnPos.y + closeBtn.height) {
                    root.closeClicked()
                    return
                }
            }
            root.clicked()
        }
        onPressAndHold: root.longPressed()
    }

    RowLayout {
        id: contentRow
        anchors.centerIn: parent
        spacing: 6

        // Platform, as the same name is often used on both
        Rectangle {
            width: 3
            height: 14
            radius: 1.5
            color: root.platform === "kick" ? "#53fc18" : "#9147ff"
        }

        // Live indicator
        Rectangle {
            visible: isLive
            width: 6
            height: 6
            radius: 3
            color: "#eb0400"
        }

        // Tab name
        Label {
            text: root.text
            font.pixelSize: 13
            color: isActive ? "#efeff1" : "#adadb8"
            elide: Text.ElideRight
            Layout.maximumWidth: 100
        }

        // Close button (only on active tab)
        Rectangle {
            id: closeBtn
            visible: isActive
            width: 20
            height: 20
            color: "transparent"
            radius: 2

            Text {
                anchors.centerIn: parent
                text: "\u00D7"
                font.pixelSize: 16
                color: "#adadb8"
            }
        }
    }

    // Active indicator
    Rectangle {
        visible: isActive
        anchors.bottom: parent.bottom
        anchors.horizontalCenter: parent.horizontalCenter
        width: parent.width - 8
        height: 2
        color: "#9147ff"
        radius: 1
    }
}
