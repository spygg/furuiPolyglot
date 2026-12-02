import QtQuick 2.15

Item {
    id: root

    property string glyph: "home"
    property string label: ""
    property bool active: false
    signal clicked()

    width: 1
    height: 1

    Rectangle {
        id: activePill
        anchors.centerIn: parent
        width: Math.min(parent.width - Theme.px(6), Theme.px(56))
        height: parent.height - Theme.px(8)
        radius: Theme.radiusMd
        color: root.active ? Theme.goldSoft : "transparent"
        visible: root.active
    }

    Column {
        anchors.centerIn: parent
        spacing: Theme.px(2)

        Glyph {
            anchors.horizontalCenter: parent.horizontalCenter
            name: root.glyph
            color: root.active ? Theme.gold : Theme.subText
            font.pixelSize: Theme.px(root.active ? 21 : 19)
        }
        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            text: root.label
            font.pixelSize: Theme.fontXs
            font.bold: root.active
            color: root.active ? Theme.gold : Theme.subText
        }
    }

    MouseArea {
        anchors.fill: parent
        onClicked: root.clicked()
    }
}
