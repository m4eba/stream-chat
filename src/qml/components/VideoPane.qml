import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import StreamChat

Rectangle {
    id: root
    color: "black"

    property string paneId: ""
    property string platform: ""
    property string channelId: ""

    // Reference to parent split container for drag coordination
    property var splitContainer: null

    // Hide video texture when drawers are open (OpenGL z-order fix)
    property bool hideVideoTexture: false

    signal closeRequested()
    signal paneDragStarted(string paneId, real globalX, real globalY)
    signal paneDragPositionChanged(real globalX, real globalY)
    signal paneDragEnded()

    // Drag support - activated by long press on header
    property bool isBeingDragged: false
    Drag.active: isBeingDragged
    Drag.keys: ["streamchat/pane"]
    Drag.mimeData: ({ "paneId": root.paneId })
    Drag.hotSpot.x: width / 2
    Drag.hotSpot.y: 20

    // Direct video player
    VideoPlayer {
        id: player
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        // Header
        Rectangle {
            id: headerRect
            Layout.fillWidth: true
            Layout.preferredHeight: 40
            color: root.isBeingDragged ? "#2f2f33" : "#18181b"

            // Long-press timer for drag
            Timer {
                id: headerLongPressTimer
                interval: 1000
                onTriggered: {
                    if (headerMouseArea.pressed) {
                        root.isBeingDragged = true
                        if (root.splitContainer) {
                            root.splitContainer.startDrag(root.paneId)
                        }
                        var globalPos = headerRect.mapToGlobal(headerMouseArea.mouseX, headerMouseArea.mouseY)
                        root.paneDragStarted(root.paneId, globalPos.x, globalPos.y)
                    }
                }
            }

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 12
                anchors.rightMargin: 8

                Label {
                    text: root.platform + "/" + root.channelId
                    color: "#efeff1"
                    font.pixelSize: 14
                    Layout.fillWidth: true
                }

                // Background audio button
                Rectangle {
                    id: bgAudioBtn
                    width: 32
                    height: 28
                    radius: 4
                    color: "#3f3f46"
                    visible: player.playing

                    Label {
                        anchors.centerIn: parent
                        text: "\uD83C\uDFA7"
                        font.pixelSize: 14
                    }
                }

                // Floating window button
                Rectangle {
                    id: floatBtn
                    width: 32
                    height: 28
                    radius: 4
                    color: "#3f3f46"
                    visible: player.playing && player.hasOverlayPermission()

                    Label {
                        anchors.centerIn: parent
                        text: "\u2B1C"
                        color: "#efeff1"
                        font.pixelSize: 14
                    }
                }

                // PiP button
                Rectangle {
                    id: pipBtn
                    width: 32
                    height: 28
                    radius: 4
                    color: "#3f3f46"
                    visible: player.playing && player.isPiPSupported()

                    Label {
                        anchors.centerIn: parent
                        text: "\u25A3"
                        color: "#efeff1"
                        font.pixelSize: 14
                    }
                }

                // Close button
                Rectangle {
                    id: closeBtn
                    width: 32
                    height: 28
                    radius: 4
                    color: "#3f3f46"

                    Label {
                        anchors.centerIn: parent
                        text: "\u00D7"
                        color: "#efeff1"
                        font.pixelSize: 18
                    }
                }
            }

            // Header mouse area for drag
            MouseArea {
                id: headerMouseArea
                anchors.fill: parent
                z: 10

                onPressed: headerLongPressTimer.start()

                onPositionChanged: function(mouse) {
                    if (root.isBeingDragged) {
                        var globalPos = headerRect.mapToGlobal(mouse.x, mouse.y)
                        root.paneDragPositionChanged(globalPos.x, globalPos.y)
                    }
                }

                onReleased: {
                    headerLongPressTimer.stop()
                    if (root.isBeingDragged) {
                        if (root.splitContainer) {
                            root.splitContainer.dropDrag()
                            root.splitContainer.endDrag()
                        }
                        root.paneDragEnded()
                        root.isBeingDragged = false
                    }
                }

                onCanceled: {
                    headerLongPressTimer.stop()
                    if (root.isBeingDragged) {
                        if (root.splitContainer) {
                            root.splitContainer.endDrag()
                        }
                        root.paneDragEnded()
                        root.isBeingDragged = false
                    }
                }

                onClicked: function(mouse) {
                    if (root.isBeingDragged) return

                    var btnPos = closeBtn.mapToItem(headerRect, 0, 0)
                    if (mouse.x >= btnPos.x && mouse.x <= btnPos.x + closeBtn.width &&
                        mouse.y >= btnPos.y && mouse.y <= btnPos.y + closeBtn.height) {
                        player.stop()
                        root.closeRequested()
                        return
                    }

                    if (pipBtn.visible) {
                        btnPos = pipBtn.mapToItem(headerRect, 0, 0)
                        if (mouse.x >= btnPos.x && mouse.x <= btnPos.x + pipBtn.width &&
                            mouse.y >= btnPos.y && mouse.y <= btnPos.y + pipBtn.height) {
                            player.enterPiP()
                            return
                        }
                    }

                    if (floatBtn.visible) {
                        btnPos = floatBtn.mapToItem(headerRect, 0, 0)
                        if (mouse.x >= btnPos.x && mouse.x <= btnPos.x + floatBtn.width &&
                            mouse.y >= btnPos.y && mouse.y <= btnPos.y + floatBtn.height) {
                            player.createFloatingWindow()
                            root.closeRequested()
                            return
                        }
                    }

                    if (bgAudioBtn.visible) {
                        btnPos = bgAudioBtn.mapToItem(headerRect, 0, 0)
                        if (mouse.x >= btnPos.x && mouse.x <= btnPos.x + bgAudioBtn.width &&
                            mouse.y >= btnPos.y && mouse.y <= btnPos.y + bgAudioBtn.height) {
                            player.startBackgroundAudio()
                            root.closeRequested()
                            return
                        }
                    }
                }
            }

            Rectangle {
                anchors.bottom: parent.bottom
                width: parent.width
                height: 1
                color: "#2f2f33"
            }
        }

        // Video area
        Item {
            id: videoArea
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true

            VideoTextureItem {
                id: videoTexture
                property real aspectRatio: 16.0 / 9.0
                property real areaWidth: videoArea.width
                property real areaHeight: videoArea.height
                property real parentAspect: areaWidth / Math.max(areaHeight, 1)

                // Calculate size maintaining aspect ratio
                width: parentAspect > aspectRatio ? areaHeight * aspectRatio : areaWidth
                height: parentAspect > aspectRatio ? areaHeight : areaWidth / aspectRatio

                // Center in parent
                x: (areaWidth - width) / 2
                y: (areaHeight - height) / 2

                playerId: player.playing ? player.exoPlayerId : -1
                visible: player.playing && !root.hideVideoTexture  // Hide when drawers open
            }

            BusyIndicator {
                anchors.centerIn: parent
                running: player.source !== "" && !player.playing && player.error === ""
                visible: running
            }

            BusyIndicator {
                anchors.centerIn: parent
                running: player.playing && !videoTexture.hasFrame
                visible: running
            }

            ColumnLayout {
                anchors.centerIn: parent
                spacing: 12
                visible: player.error !== ""

                Label {
                    text: "\u26A0"
                    font.pixelSize: 48
                    color: "#ef4444"
                    Layout.alignment: Qt.AlignHCenter
                }

                Label {
                    text: player.error
                    color: "#ef4444"
                    font.pixelSize: 14
                    Layout.alignment: Qt.AlignHCenter
                    wrapMode: Text.Wrap
                    Layout.maximumWidth: root.width - 40
                }

                Button {
                    text: "Retry"
                    Layout.alignment: Qt.AlignHCenter
                    onClicked: {
                        if (root.platform !== "" && root.channelId !== "") {
                            player.playChannel(root.platform, root.channelId)
                        }
                    }
                    background: Rectangle {
                        color: parent.pressed ? "#7c3aed" : "#9147ff"
                        radius: 4
                    }
                    contentItem: Text {
                        text: parent.text
                        color: "white"
                        font.pixelSize: 14
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                    }
                }
            }

            Rectangle {
                anchors.centerIn: parent
                width: 80
                height: 80
                radius: 40
                color: playMouseArea.pressed ? "#7c3aed" : "#9147ff"
                visible: !player.playing && player.error === "" && player.source === ""

                Label {
                    anchors.centerIn: parent
                    anchors.horizontalCenterOffset: 4
                    text: "\u25B6"
                    font.pixelSize: 36
                    color: "white"
                }

                MouseArea {
                    id: playMouseArea
                    anchors.fill: parent
                    onClicked: {
                        if (root.platform !== "" && root.channelId !== "") {
                            player.playChannel(root.platform, root.channelId)
                        }
                    }
                }
            }

            // MouseArea for toggling controls overlay - leave margins for resize handle
            MouseArea {
                anchors.fill: parent
                anchors.margins: 45  // Leave room for split resize handle (DragHandle extends 20px + buffer)
                visible: player.playing
                onClicked: controlsOverlay.visible = !controlsOverlay.visible
            }

            Rectangle {
                id: controlsOverlay
                anchors.fill: parent
                color: "#80000000"
                visible: false

                ColumnLayout {
                    anchors.centerIn: parent
                    spacing: 16

                    Rectangle {
                        Layout.alignment: Qt.AlignHCenter
                        width: 64
                        height: 64
                        radius: 32
                        color: pauseMouseArea.pressed ? "#4f4f53" : "#3f3f46"

                        Label {
                            anchors.centerIn: parent
                            text: player.playing ? "\u23F8" : "\u25B6"
                            font.pixelSize: 28
                            color: "white"
                        }

                        MouseArea {
                            id: pauseMouseArea
                            anchors.fill: parent
                            onClicked: {
                                if (player.playing) {
                                    player.pause()
                                } else {
                                    player.play()
                                }
                            }
                        }
                    }

                    Rectangle {
                        Layout.alignment: Qt.AlignHCenter
                        width: 48
                        height: 48
                        radius: 24
                        color: stopMouseArea.pressed ? "#4f4f53" : "#3f3f46"

                        Label {
                            anchors.centerIn: parent
                            text: "\u23F9"
                            font.pixelSize: 20
                            color: "white"
                        }

                        MouseArea {
                            id: stopMouseArea
                            anchors.fill: parent
                            onClicked: player.stop()
                        }
                    }
                }

                Timer {
                    id: hideTimer
                    interval: 3000
                    onTriggered: controlsOverlay.visible = false
                }

                onVisibleChanged: {
                    if (visible) hideTimer.restart()
                }
            }
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: player.source !== "" ? 32 : 0
            color: "#27272a"
            visible: player.source !== ""

            Label {
                anchors.centerIn: parent
                text: player.playing ? "Playing" : "Paused"
                color: "#71717a"
                font.pixelSize: 12
            }
        }
    }
}
