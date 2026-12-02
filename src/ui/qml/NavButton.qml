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
        width: Math.min(parent.width - Theme.px(10), Theme.px(62))
        height: parent.height - Theme.px(8)
        radius: Theme.radiusMd
        color: root.active ? Theme.goldSoft : "transparent"
        Behavior on color { ColorAnimation { duration: 140 } }
    }

    Column {
        anchors.centerIn: parent
        spacing: Theme.px(3)

        Icon {
            anchors.horizontalCenter: parent.horizontalCenter
            name: root.glyph
            color: root.active ? Theme.gold : Theme.subText
            implicitWidth: Theme.px(root.active ? 23 : 21)
            implicitHeight: implicitWidth
            weight: root.active ? 2.0 : 1.8

            Behavior on implicitWidth { NumberAnimation { duration: 120 } }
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
        hoverEnabled: true
        onClicked: root.clicked()
    }
}
