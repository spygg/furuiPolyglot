import QtQuick 2.15

// In-app notification capsule.  Call show(message, kind).
Rectangle {
    id: toast

    property string message: ""
    property string kind: "info"

    width: Math.min(text.implicitWidth + Theme.px(40), parent.width - Theme.px(48))
    height: Theme.px(44)
    radius: Theme.px(22)
    color: kind === "error" ? "#C8342B" : (kind === "success" ? "#2E8B57" : "#2B3038")
    opacity: 0
    visible: opacity > 0
    z: 9999

    anchors.horizontalCenter: parent.horizontalCenter
    anchors.bottom: parent.bottom
    anchors.bottomMargin: Theme.px(90)

    Text {
        id: text
        anchors.centerIn: parent
        text: toast.message
        color: "white"
        font.pixelSize: Theme.fontSm
        wrapMode: Text.NoWrap
        elide: Text.ElideRight
    }

    Timer {
        id: hideTimer
        interval: 2400
        onTriggered: toast.opacity = 0
    }

    function show(message, kind) {
        toast.message = message || ""
        toast.kind = kind || "info"
        toast.opacity = 1
        hideTimer.restart()
    }

    Behavior on opacity { NumberAnimation { duration: 180 } }
}
