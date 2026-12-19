import QtQuick
import QtQuick.Controls
// import QtQuick.Controls.Material  -- disabled for Basic style
import QtQuick.Layouts
import StreamChat

Page {
    id: root

    signal closeRequested()

    function login(platform) {
        oauthWaitingDialog.error = ""
        oauthWaitingDialog.open()
        bridge.startOAuth(platform)
    }

    background: Rectangle {
        color: "#0e0e10"
    }

    header: ToolBar {
        height: 56
        background: Rectangle { color: "#18181b" }

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 8
            anchors.rightMargin: 8

            ToolButton {
                icon.source: "qrc:/icons/close.svg"
                icon.color: "#efeff1"
                onClicked: root.closeRequested()
            }

            Label {
                text: "Accounts"
                font.pixelSize: 18
                font.bold: true
                color: "#efeff1"
                Layout.fillWidth: true
            }
        }
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        // Account list
        ListView {
            id: accountList
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true

            model: accountModel

            delegate: SwipeDelegate {
                id: swipeDelegate
                width: accountList.width
                height: 72

                background: Rectangle {
                    color: swipeDelegate.pressed ? "#27272a" : "transparent"
                }

                contentItem: RowLayout {
                    spacing: 12

                    // Profile image
                    Rectangle {
                        width: 48
                        height: 48
                        radius: 24
                        color: "#3f3f46"

                        Image {
                            anchors.fill: parent
                            anchors.margins: 2
                            source: model.profileImageUrl
                            fillMode: Image.PreserveAspectCrop
                            visible: model.profileImageUrl !== ""
                        }
                    }

                    // Account info
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 2

                        Label {
                            text: model.displayName || model.username
                            font.pixelSize: 15
                            font.bold: true
                            color: "#efeff1"
                        }

                        Label {
                            text: model.platform
                            font.pixelSize: 13
                            color: "#71717a"
                        }
                    }

                    // Active indicator
                    Rectangle {
                        visible: model.isActive
                        width: 8
                        height: 8
                        radius: 4
                        color: "#22c55e"
                    }
                }

                swipe.right: Rectangle {
                    width: 80
                    height: parent.height
                    anchors.right: parent.right
                    color: "#dc2626"

                    Label {
                        anchors.centerIn: parent
                        text: "Delete"
                        color: "white"
                        font.bold: true
                    }

                    MouseArea {
                        anchors.fill: parent
                        onClicked: {
                            deleteConfirmDialog.accountIndex = index
                            deleteConfirmDialog.accountName = model.displayName || model.username
                            deleteConfirmDialog.open()
                        }
                    }
                }

                onClicked: {
                    accountModel.setActive(index)
                }
            }

            // Empty state
            Label {
                visible: accountList.count === 0
                anchors.centerIn: parent
                text: "No accounts linked"
                color: "#71717a"
                font.pixelSize: 14
            }
        }

        // Add account section
        Rectangle {
            Layout.fillWidth: true
            height: 120
            color: "#18181b"

            ColumnLayout {
                anchors.fill: parent
                anchors.margins: 16
                spacing: 12

                Label {
                    text: "Add Account"
                    font.pixelSize: 15
                    font.bold: true
                    color: "#efeff1"
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 12

                    Button {
                        text: "Twitch"
                        Layout.fillWidth: true
                        background: Rectangle { color: "#9147ff"; radius: 4 }
                        contentItem: Text {
                            text: parent.text
                            font: parent.font
                            color: "white"
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                        }
                        onClicked: root.login("twitch")
                    }

                    Button {
                        text: "Kick"
                        Layout.fillWidth: true
                        background: Rectangle { color: "#53fc18"; radius: 4 }
                        contentItem: Text {
                            text: parent.text
                            font: parent.font
                            color: "black"
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                        }
                        onClicked: root.login("kick")
                    }
                }
            }
        }
    }

    // Delete confirmation dialog
    Dialog {
        id: deleteConfirmDialog
        modal: true
        focus: true
        Overlay.modal: DimBackground {}
        title: "Remove Account"
        standardButtons: Dialog.Yes | Dialog.No
        anchors.centerIn: parent
        width: Math.max(1, root.width - 48)

        property int accountIndex: -1
        property string accountName: ""

        contentItem: Item {
            implicitHeight: deleteMessage.implicitHeight
            Text {
                id: deleteMessage
                font: deleteConfirmDialog.font
                color: deleteConfirmDialog.palette.windowText
                text: "Are you sure you want to remove the account '" + deleteConfirmDialog.accountName + "'?"
                wrapMode: Text.Wrap
                width: Math.max(1, root.width - 48 - deleteConfirmDialog.leftPadding - deleteConfirmDialog.rightPadding)
            }
        }

        onAccepted: {
            if (accountIndex >= 0) {
                accountModel.remove(accountIndex)
            }
        }
    }

    // OAuth completion handler
    Connections {
        target: bridge

        function onOauthFinished() {
            oauthWaitingDialog.close()
        }

        function onOauthFailed(error) {
            oauthWaitingDialog.error = error
            oauthWaitingDialog.open()
        }
    }

    // OAuth waiting dialog
    Dialog {
        id: oauthWaitingDialog
        modal: true
        focus: true
        Overlay.modal: DimBackground {}

        property string error: ""

        title: error ? "Login Failed" : "Waiting for Login"
        anchors.centerIn: parent
        width: Math.max(1, root.width - 48)
        standardButtons: error ? Dialog.Close : Dialog.Cancel
        onRejected: bridge.cancelOAuth()

        contentItem: ColumnLayout {
            spacing: 16
            width: oauthWaitingDialog.availableWidth

            BusyIndicator {
                visible: !oauthWaitingDialog.error
                Layout.alignment: Qt.AlignHCenter
            }

            Label {
                text: oauthWaitingDialog.error
                      || "Complete the login in your browser, then return to this app."
                wrapMode: Text.Wrap
                Layout.fillWidth: true
                horizontalAlignment: Text.AlignHCenter
            }
        }
    }
}
