import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import StreamChat

Rectangle {
    id: root
    color: "black"

    property string platform: ""
    property string channelId: ""

    signal closeRequested()

    VideoPlayer {
        id: player
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        // Header
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 40
            color: "#18181b"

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
                    width: 32
                    height: 28
                    radius: 4
                    color: bgAudioMouseArea.pressed ? "#4f4f53" : "#3f3f46"
                    visible: player.playing

                    Label {
                        anchors.centerIn: parent
                        text: "\uD83C\uDFA7" // Headphones emoji
                        font.pixelSize: 14
                    }

                    MouseArea {
                        id: bgAudioMouseArea
                        anchors.fill: parent
                        onClicked: {
                            player.startBackgroundAudio()
                            root.closeRequested()
                        }
                    }
                }

                // Floating window button
                Rectangle {
                    width: 32
                    height: 28
                    radius: 4
                    color: floatMouseArea.pressed ? "#4f4f53" : "#3f3f46"
                    visible: player.playing && player.hasOverlayPermission()

                    Label {
                        anchors.centerIn: parent
                        text: "\u2B1C" // Square
                        color: "#efeff1"
                        font.pixelSize: 14
                    }

                    MouseArea {
                        id: floatMouseArea
                        anchors.fill: parent
                        onClicked: {
                            player.createFloatingWindow()
                            root.closeRequested()
                        }
                    }
                }

                // PiP button
                Rectangle {
                    width: 32
                    height: 28
                    radius: 4
                    color: pipMouseArea.pressed ? "#4f4f53" : "#3f3f46"
                    visible: player.playing && player.isPiPSupported()

                    Label {
                        anchors.centerIn: parent
                        text: "\u25A3" // PiP icon (square with smaller square)
                        color: "#efeff1"
                        font.pixelSize: 14
                    }

                    MouseArea {
                        id: pipMouseArea
                        anchors.fill: parent
                        onClicked: player.enterPiP()
                    }
                }

                // Close button
                Rectangle {
                    width: 32
                    height: 28
                    radius: 4
                    color: closeMouseArea.pressed ? "#4f4f53" : "#3f3f46"

                    Label {
                        anchors.centerIn: parent
                        text: "\u00D7"
                        color: "#efeff1"
                        font.pixelSize: 18
                    }

                    MouseArea {
                        id: closeMouseArea
                        anchors.fill: parent
                        onClicked: {
                            player.stop()
                            root.closeRequested()
                        }
                    }
                }
            }
        }

        // Video area
        Item {
            id: videoArea
            Layout.fillWidth: true
            Layout.fillHeight: true

            // OpenGL video texture rendering - maintain 16:9 aspect ratio
            VideoTextureItem {
                id: videoTexture
                anchors.centerIn: parent
                // Calculate size to fit within parent while maintaining 16:9 aspect ratio
                property real aspectRatio: 16.0 / 9.0
                property real parentAspect: parent.width / Math.max(parent.height, 1)
                width: parentAspect > aspectRatio ? parent.height * aspectRatio : parent.width
                height: parentAspect > aspectRatio ? parent.height : parent.width / aspectRatio
                playerId: player.playing ? player.exoPlayerId : -1
                visible: player.playing  // Must be visible for render() to be called
            }

            // Loading indicator
            BusyIndicator {
                anchors.centerIn: parent
                running: player.source !== "" && !player.playing && player.error === ""
                visible: running
            }

            // Buffering indicator (when playing but no frame yet)
            BusyIndicator {
                anchors.centerIn: parent
                running: player.playing && !videoTexture.hasFrame
                visible: running
            }

            // Error message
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

            // Play button (when not playing and no error)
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

            // Tap to show controls when playing
            MouseArea {
                anchors.fill: parent
                visible: player.playing
                onClicked: controlsOverlay.visible = !controlsOverlay.visible
            }

            // Controls overlay
            Rectangle {
                id: controlsOverlay
                anchors.fill: parent
                color: "#80000000"
                visible: false

                ColumnLayout {
                    anchors.centerIn: parent
                    spacing: 16

                    // Play/Pause button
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

                    // Stop button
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

                // Auto-hide timer
                Timer {
                    id: hideTimer
                    interval: 3000
                    onTriggered: controlsOverlay.visible = false
                }

                onVisibleChanged: {
                    if (visible) {
                        hideTimer.restart()
                    }
                }
            }
        }

        // Status bar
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

    Component.onCompleted: {
        console.log("VideoPane loaded for " + platform + "/" + channelId)
    }
}
