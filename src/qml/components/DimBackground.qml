import QtQuick

// Darkens the app behind a drawer or dialog. The dark Material theme would brighten it.
Rectangle {
    color: "#99000000"

    Behavior on opacity { NumberAnimation { duration: 150 } }
}
