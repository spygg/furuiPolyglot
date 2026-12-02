import QtQuick 2.15

// 无边框窗口的最小化 / 最大化 / 关闭按钮
Item {
    id: root

    property string kind: "close"   // min | max | restore | close
    property bool danger: false
    signal clicked()

    width: Theme.px(44)
    height: Theme.px(30)

    Rectangle {
        anchors.fill: parent
        anchors.margins: Theme.px(1)
        radius: Theme.radiusSm
        color: area.containsMouse
               ? (root.danger ? "#D9291C" : Theme.cardAlt)
               : "transparent"
        Behavior on color { ColorAnimation { duration: 100 } }
    }

    // 最小化
    Rectangle {
        visible: root.kind === "min"
        anchors.centerIn: parent
        width: Theme.px(10)
        height: Theme.px(1)
        color: area.containsMouse && root.danger ? "white" : Theme.text
    }

    // 最大化
    Rectangle {
        visible: root.kind === "max"
        anchors.centerIn: parent
        width: Theme.px(9)
        height: Theme.px(9)
        color: "transparent"
        border.width: Theme.px(1)
        border.color: area.containsMouse && root.danger ? "white" : Theme.text
    }

    // 还原
    Item {
        visible: root.kind === "restore"
        anchors.centerIn: parent
        width: Theme.px(10)
        height: Theme.px(10)
        Rectangle {
            x: 0; y: Theme.px(2)
            width: Theme.px(8); height: Theme.px(7)
            color: "transparent"
            border.width: Theme.px(1)
            border.color: area.containsMouse && root.danger ? "white" : Theme.text
        }
        Rectangle {
            x: Theme.px(2); y: 0
            width: Theme.px(8); height: Theme.px(7)
            color: Theme.surface
            border.width: Theme.px(1)
            border.color: area.containsMouse && root.danger ? "white" : Theme.text
        }
    }

    Icon {
        visible: root.kind === "close"
        anchors.centerIn: parent
        name: "close"
        color: area.containsMouse && root.danger ? "white" : Theme.text
        implicitWidth: Theme.px(11)
        implicitHeight: implicitWidth
        weight: 2.2
    }

    MouseArea {
        id: area
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.ArrowCursor
        onClicked: root.clicked()
    }
}
