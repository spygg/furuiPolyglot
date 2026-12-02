import QtQuick 2.15

Item {
    id: root
    width: Theme.px(120)
    height: Theme.px(90)

    Rectangle {
        anchors.fill: parent
        radius: Theme.radiusMd
        color: Theme.surface
        border.width: 1
        border.color: Theme.line

        Column {
            anchors.centerIn: parent
            spacing: Theme.spaceSm

            Rectangle {
                width: Theme.px(28)
                height: Theme.px(28)
                radius: Theme.px(14)
                color: "transparent"
                border.width: Theme.px(3)
                border.color: Qt.alpha(Theme.accent, 0.35)

                property real angle: 0
                rotation: angle
                RotationAnimation on angle {
                    from: 0
                    to: 360
                    duration: 900
                    loops: Animation.Infinite
                    // 加载浮层隐藏后不要继续空转（首页默认就是隐藏状态）。
                    running: root.visible
                }

                Rectangle {
                    anchors.top: parent.top
                    anchors.horizontalCenter: parent.horizontalCenter
                    width: Theme.px(4)
                    height: Theme.px(4)
                    radius: Theme.px(2)
                    color: Theme.accent
                }
            }

            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                text: "加载中…"
                color: Theme.subText
                font.pixelSize: Theme.fontSm
            }
        }
    }
}
