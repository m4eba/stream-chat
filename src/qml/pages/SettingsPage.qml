import QtQuick
import QtQuick.Controls
// import QtQuick.Controls.Material  -- disabled for Basic style
import QtQuick.Layouts
import StreamChat

Page {
    id: root

    signal closeRequested()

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
                text: "Settings"
                font.pixelSize: 20
                font.bold: true
                color: "#efeff1"
                Layout.fillWidth: true
            }
        }
    }

    ScrollView {
        anchors.fill: parent
        contentWidth: availableWidth

        ColumnLayout {
            width: parent.width
            spacing: 0

            // Appearance section
            SettingsSection {
                title: "Appearance"

                SettingsItem {
                    text: "Font Size"
                    secondaryText: fontSizeCombo.displayText

                    ComboBox {
                        id: fontSizeCombo
                        implicitHeight: 44
                        readonly property var sizes: [12, 14, 16, 18]
                        model: ["Small", "Medium", "Large", "Extra Large"]
                        currentIndex: Math.max(0, sizes.indexOf(Bridge.chatFontSize))
                        onActivated: Bridge.setSetting("chatFontSize", sizes[currentIndex])
                    }
                }

                SettingsItem {
                    text: "Emote Size"
                    secondaryText: emoteSizeCombo.displayText

                    ComboBox {
                        id: emoteSizeCombo
                        implicitHeight: 44
                        model: ["Small", "Medium", "Large"]
                        currentIndex: Bridge.getSetting("emoteSize")
                        onActivated: Bridge.setSetting("emoteSize", currentIndex)
                    }
                }

                SettingsItem {
                    text: "Show Badges"

                    Switch {
                        checked: Bridge.showBadges
                        onToggled: Bridge.setSetting("showBadges", checked)
                    }
                }

                SettingsItem {
                    text: "Show Deleted Messages"

                    Switch {
                        checked: Bridge.showDeletedMessages
                        onToggled: Bridge.setSetting("showDeletedMessages", checked)
                    }
                }
            }

            // Accounts section
            SettingsSection {
                title: "Accounts"

                SettingsItem {
                    text: "Manage Accounts"
                    secondaryText: accountModel.count + " linked"
                    showArrow: true
                    onClicked: accountsPage.open()
                }
            }

            // Sync section
            SettingsSection {
                title: "Sync"

                SettingsItem {
                    text: "Import from Desktop"
                    secondaryText: "Scan QR code"
                    showArrow: true
                    onClicked: syncPage.open()
                }
            }

            // About section
            SettingsSection {
                title: "About"

                SettingsItem {
                    text: "Version"
                    secondaryText: "1.0.0"
                }
            }

            Item { height: 20 }
        }
    }

    // Sub-pages
    Drawer {
        id: accountsPage
        Overlay.modal: DimBackground {}
        width: parent.width
        height: parent.height
        edge: Qt.RightEdge

        AccountsPage {
            anchors.fill: parent
            onCloseRequested: accountsPage.close()
        }
    }

    Drawer {
        id: syncPage
        Overlay.modal: DimBackground {}
        width: parent.width
        height: parent.height
        edge: Qt.RightEdge

        SyncPage {
            anchors.fill: parent
            onCloseRequested: syncPage.close()
        }
    }

    // Settings section component
    component SettingsSection: ColumnLayout {
        property string title: ""
        default property alias content: contentColumn.children

        Layout.fillWidth: true
        spacing: 0

        Rectangle {
            Layout.fillWidth: true
            height: 40
            color: "transparent"

            Label {
                anchors.left: parent.left
                anchors.leftMargin: 16
                anchors.verticalCenter: parent.verticalCenter
                text: title
                font.pixelSize: 13
                font.bold: true
                color: "#9147ff"
            }
        }

        ColumnLayout {
            id: contentColumn
            Layout.fillWidth: true
            spacing: 0
        }

        Rectangle {
            Layout.fillWidth: true
            height: 8
            color: "transparent"
        }
    }

    // Settings item component
    component SettingsItem: Rectangle {
        property string text: ""
        property string secondaryText: ""
        property bool showArrow: false
        default property alias control: controlContainer.children

        signal clicked()

        Layout.fillWidth: true
        height: 56
        color: mouseArea.pressed ? "#27272a" : "transparent"

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 16
            anchors.rightMargin: 16
            spacing: 16

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 2

                Label {
                    Layout.fillWidth: true
                    text: parent.parent.parent.text
                    font.pixelSize: 15
                    color: "#efeff1"
                }

                Label {
                    Layout.fillWidth: true
                    visible: secondaryText !== ""
                    text: secondaryText
                    font.pixelSize: 13
                    color: "#71717a"
                }
            }

            RowLayout {
                id: controlContainer
                Layout.fillWidth: false
            }

            Label {
                visible: showArrow
                text: "\u203A"
                font.pixelSize: 20
                color: "#71717a"
            }
        }

        MouseArea {
            id: mouseArea
            anchors.fill: parent
            enabled: showArrow
            onClicked: parent.clicked()
        }
    }
}
