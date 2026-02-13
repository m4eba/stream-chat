import QtQuick
import QtQuick.Controls
// import QtQuick.Controls.Material  -- disabled for Basic style
import QtQuick.Layouts
import QtMultimedia
import StreamChat

Rectangle {
    id: root
    color: "black"

    property int tabId: -1
    property string platform: ""
    property string channelId: ""

    signal closeRequested()

    VideoPlayer {
        id: player
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        // Pane header
        PaneHeader {
            id: paneHeader
            Layout.fillWidth: true
            visible: !Bridge.fullscreenMode
            height: visible ? 32 : 0
            tabId: root.tabId
            isVideoPane: true

            onCloseClicked: {
                player.stop()
                root.closeRequested()
            }
            onPipClicked: {
                player.enterPiP()
            }
        }

        // Video output
        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true

            VideoOutput {
                id: videoOutput
                anchors.fill: parent
                fillMode: VideoOutput.PreserveAspectFit
            }

            // Loading indicator
            BusyIndicator {
                anchors.centerIn: parent
                running: player.source !== "" && !player.playing
                visible: running
            }

            // Error message
            Label {
                anchors.centerIn: parent
                visible: player.error !== ""
                text: player.error
                color: "#ef4444"
                font.pixelSize: 14
            }

            // Tap to show/hide controls
            MouseArea {
                anchors.fill: parent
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
                    ToolButton {
                        Layout.alignment: Qt.AlignHCenter
                        width: 64
                        height: 64

                        contentItem: Label {
                            text: player.playing ? "\u23F8" : "\u25B6"
                            font.pixelSize: 32
                            color: "white"
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                        }

                        background: Rectangle {
                            color: "#40000000"
                            radius: 32
                        }

                        onClicked: {
                            if (player.playing) {
                                player.pause()
                            } else {
                                player.play()
                            }
                        }
                    }

                    // Volume slider
                    RowLayout {
                        Layout.alignment: Qt.AlignHCenter
                        spacing: 8

                        ToolButton {
                            width: 32
                            height: 32
                            contentItem: Label {
                                text: player.muted ? "\uD83D\uDD07" : "\uD83D\uDD0A"
                                font.pixelSize: 18
                                color: "white"
                                horizontalAlignment: Text.AlignHCenter
                            }
                            background: null
                            onClicked: player.muted = !player.muted
                        }

                        Slider {
                            width: 120
                            from: 0
                            to: 1
                            value: player.volume
                            onMoved: player.volume = value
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
    }

    Component.onCompleted: {
        player.videoSink = videoOutput.videoSink
        if (platform !== "" && channelId !== "") {
            player.playChannel(platform, channelId)
        }
    }
}
