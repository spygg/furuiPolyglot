import QtQuick 2.15

Rectangle {
    id: row

    property string label: ""
    property bool checked: false
    signal toggled(bool checked)

    height: Theme.px(58)
    color: Theme.card
    radius: Theme.radiusMd
    border.width: 1
    border.color: Theme.line

    Text {
        anchors.left: parent.left
        anchors.leftMargin: Theme.spaceMd
        anchors.verticalCenter: parent.verticalCenter
        text: row.label
        color: Theme.text
        font.pixelSize: Theme.fontMd
    }

    Rectangle {
        anchors.right: parent.right
        anchors.rightMargin: Theme.spaceMd
        anchors.verticalCenter: parent.verticalCenter
        width: Theme.px(44)
        height: Theme.px(24)
        radius: Theme.px(12)
        color: row.checked ? Theme.accent : Theme.cardAlt

        Rectangle {
            width: Theme.px(20)
            height: Theme.px(20)
            radius: Theme.px(10)
            color: "white"
            x: row.checked ? parent.width - width - Theme.px(2) : Theme.px(2)
            anchors.verticalCenter: parent.verticalCenter
            Behavior on x { NumberAnimation { duration: 140 } }
        }
    }

    MouseArea {
        anchors.fill: parent
        onClicked: {
            row.checked = !row.checked
            row.toggled(row.checked)
        }
    }
}
