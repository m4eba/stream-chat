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

    // The keyboard lies over the lower part, so the picture moves to the top
    property bool partlyCovered: false

    property bool showHeader: true
    property real volume: 1

    signal closeRequested()
    signal volumeRequested(real volume)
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
        volume: root.volume
    }

    // Autoplay when component is ready and has valid channel
    Component.onCompleted: {
        if (root.platform !== "" && root.channelId !== "") {
            player.playChannel(root.platform, root.channelId)
        }
    }

    // Also autoplay if channelId is set after component creation
    onChannelIdChanged: {
        if (root.platform !== "" && root.channelId !== "") {
            player.playChannel(root.platform, root.channelId)
        }
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        // Header
        Rectangle {
            id: headerRect
            Layout.fillWidth: true
            Layout.preferredHeight: root.showHeader ? 40 : 0
            visible: !root.partlyCovered
            clip: true
            color: root.isBeingDragged ? "#2f2f33" : "#18181b"

            Behavior on Layout.preferredHeight {
                NumberAnimation { duration: 200; easing.type: Easing.OutCubic }
            }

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
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                anchors.leftMargin: 12
                anchors.rightMargin: 8
                height: 40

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
                        text: "PiP"
                        color: "#efeff1"
                        font.pixelSize: 10
                        font.bold: true
                    }
                }

                // Mute button
                Rectangle {
                    id: muteBtn
                    width: 32
                    height: 28
                    radius: 4
                    color: player.muted ? "#ef4444" : "#3f3f46"
                    visible: player.playing

                    Canvas {
                        id: muteIcon
                        anchors.centerIn: parent
                        width: 18
                        height: 14
                        onPaint: {
                            var ctx = getContext("2d")
                            ctx.clearRect(0, 0, width, height)
                            ctx.fillStyle = "#efeff1"
                            ctx.strokeStyle = "#efeff1"
                            ctx.lineWidth = 2
                            // Speaker body
                            ctx.fillRect(0, 4, 5, 6)
                            ctx.beginPath()
                            ctx.moveTo(5, 4)
                            ctx.lineTo(10, 0)
                            ctx.lineTo(10, 14)
                            ctx.lineTo(5, 10)
                            ctx.closePath()
                            ctx.fill()
                            // Sound waves or X for muted
                            if (!player.muted) {
                                ctx.beginPath()
                                ctx.arc(12, 7, 3, -0.8, 0.8)
                                ctx.stroke()
                                ctx.beginPath()
                                ctx.arc(12, 7, 6, -0.6, 0.6)
                                ctx.stroke()
                            }
                        }
                        // Redraw when muted changes
                        Connections {
                            target: player
                            function onMutedChanged() { muteIcon.requestPaint() }
                        }
                    }
                    // X overlay when muted
                    Canvas {
                        anchors.centerIn: parent
                        width: 18
                        height: 14
                        visible: player.muted
                        onPaint: {
                            var ctx = getContext("2d")
                            ctx.clearRect(0, 0, width, height)
                            ctx.strokeStyle = "#efeff1"
                            ctx.lineWidth = 2
                            ctx.beginPath()
                            ctx.moveTo(12, 2)
                            ctx.lineTo(18, 12)
                            ctx.stroke()
                            ctx.beginPath()
                            ctx.moveTo(18, 2)
                            ctx.lineTo(12, 12)
                            ctx.stroke()
                        }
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
                        text: "×"
                        color: "#efeff1"
                        font.pixelSize: 20
                        font.bold: true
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

                    if (muteBtn.visible) {
                        btnPos = muteBtn.mapToItem(headerRect, 0, 0)
                        if (mouse.x >= btnPos.x && mouse.x <= btnPos.x + muteBtn.width &&
                            mouse.y >= btnPos.y && mouse.y <= btnPos.y + muteBtn.height) {
                            player.muted = !player.muted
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

                x: (areaWidth - width) / 2
                y: root.partlyCovered ? 0 : (areaHeight - height) / 2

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

            // Offline or playback error
            ColumnLayout {
                anchors.centerIn: parent
                spacing: 16
                visible: player.error !== ""

                // Offline icon - monitor with slash
                Rectangle {
                    Layout.alignment: Qt.AlignHCenter
                    width: 80
                    height: 80
                    radius: 40
                    color: "#27272a"

                    Canvas {
                        anchors.centerIn: parent
                        width: 40
                        height: 36
                        onPaint: {
                            var ctx = getContext("2d")
                            ctx.clearRect(0, 0, width, height)
                            ctx.strokeStyle = "#71717a"
                            ctx.fillStyle = "#71717a"
                            ctx.lineWidth = 2
                            // Monitor outline
                            ctx.strokeRect(2, 2, 36, 24)
                            // Monitor stand
                            ctx.fillRect(16, 26, 8, 4)
                            ctx.fillRect(12, 30, 16, 3)
                            // Diagonal slash through
                            ctx.strokeStyle = "#ef4444"
                            ctx.lineWidth = 3
                            ctx.beginPath()
                            ctx.moveTo(4, 28)
                            ctx.lineTo(36, 4)
                            ctx.stroke()
                        }
                    }
                }

                Label {
                    text: player.error.endsWith("offline") ? "Offline" : "Can't play this stream"
                    color: "#71717a"
                    font.pixelSize: 18
                    font.bold: true
                    Layout.alignment: Qt.AlignHCenter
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
                        color: parent.pressed ? "#4f4f53" : "#3f3f46"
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
                visible: !player.playing && player.error === ""

                // Play triangle using Canvas for clean look
                Canvas {
                    anchors.centerIn: parent
                    anchors.horizontalCenterOffset: 4
                    width: 36
                    height: 40
                    onPaint: {
                        var ctx = getContext("2d")
                        ctx.fillStyle = "white"
                        ctx.beginPath()
                        ctx.moveTo(0, 0)
                        ctx.lineTo(width, height / 2)
                        ctx.lineTo(0, height)
                        ctx.closePath()
                        ctx.fill()
                    }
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
                anchors.margins: 20  // Leave room for split resize handle
                visible: player.playing
                onClicked: controlsOverlay.visible = !controlsOverlay.visible
            }

            Rectangle {
                id: controlsOverlay
                anchors.fill: parent
                color: "#80000000"
                visible: false

                Row {
                    id: playerButtons
                    anchors.centerIn: parent
                    anchors.verticalCenterOffset: -volumeSlider.height / 2
                    spacing: 24

                    // Mute/unmute button
                    Rectangle {
                        width: 64
                        height: 64
                        radius: 32
                        color: muteOverlayArea.pressed ? "#4f4f53" : (player.muted ? "#ef4444" : "#3f3f46")

                        Canvas {
                            id: overlayMuteIcon
                            anchors.centerIn: parent
                            width: 32
                            height: 24
                            onPaint: {
                                var ctx = getContext("2d")
                                ctx.clearRect(0, 0, width, height)
                                ctx.fillStyle = "white"
                                ctx.strokeStyle = "white"
                                ctx.lineWidth = 3
                                // Speaker body
                                ctx.fillRect(0, 7, 8, 10)
                                ctx.beginPath()
                                ctx.moveTo(8, 7)
                                ctx.lineTo(16, 0)
                                ctx.lineTo(16, 24)
                                ctx.lineTo(8, 17)
                                ctx.closePath()
                                ctx.fill()
                                // Sound waves or X
                                if (!player.muted) {
                                    ctx.beginPath()
                                    ctx.arc(20, 12, 5, -0.8, 0.8)
                                    ctx.stroke()
                                    ctx.beginPath()
                                    ctx.arc(20, 12, 10, -0.6, 0.6)
                                    ctx.stroke()
                                }
                            }
                            Connections {
                                target: player
                                function onMutedChanged() { overlayMuteIcon.requestPaint() }
                            }
                        }
                        // X overlay when muted
                        Canvas {
                            anchors.centerIn: parent
                            anchors.horizontalCenterOffset: 6
                            width: 16
                            height: 16
                            visible: player.muted
                            onPaint: {
                                var ctx = getContext("2d")
                                ctx.clearRect(0, 0, width, height)
                                ctx.strokeStyle = "white"
                                ctx.lineWidth = 3
                                ctx.beginPath()
                                ctx.moveTo(0, 0)
                                ctx.lineTo(16, 16)
                                ctx.stroke()
                                ctx.beginPath()
                                ctx.moveTo(16, 0)
                                ctx.lineTo(0, 16)
                                ctx.stroke()
                            }
                        }

                        MouseArea {
                            id: muteOverlayArea
                            anchors.fill: parent
                            onClicked: player.muted = !player.muted
                        }
                    }

                    // Stop button
                    Rectangle {
                        width: 64
                        height: 64
                        radius: 32
                        color: stopMouseArea.pressed ? "#4f4f53" : "#3f3f46"

                        // Stop square icon
                        Rectangle {
                            anchors.centerIn: parent
                            width: 24
                            height: 24
                            radius: 2
                            color: "white"
                        }

                        MouseArea {
                            id: stopMouseArea
                            anchors.fill: parent
                            onClicked: player.stop()
                        }
                    }
                }

                Slider {
                    id: volumeSlider
                    anchors.top: playerButtons.bottom
                    anchors.horizontalCenter: parent.horizontalCenter
                    width: Math.min(parent.width - 48, 280)
                    value: player.muted ? 0 : root.volume
                    onMoved: {
                        // First, because unmuting sets the slider back to the last volume
                        root.volumeRequested(value)
                        player.muted = false
                    }
                }

                Timer {
                    interval: 3000
                    running: controlsOverlay.visible && !volumeSlider.pressed
                    onTriggered: controlsOverlay.visible = false
                }
            }
        }
    }
}
