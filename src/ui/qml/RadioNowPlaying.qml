import QtQuick 2.15
import QtQuick.Controls 2.15

// Full-screen radio player (CGTN audio-player style): opened by tapping the
// mini player while a radio channel is live. Audio keeps running in the
// window-level MediaPlayer; this page only drives play/pause/stop/volume.
Rectangle {
    id: root

    property string title: ""
    property bool playing: false
    property real volume: 0.8

    signal playPauseRequested()
    signal stopRequested()
    signal closeRequested()
    signal volumeRequested(real value)

    color: "#0C1220"

    Rectangle {
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.right: parent.right
        height: parent.height * 0.55
        gradient: Gradient {
            GradientStop { position: 0; color: "#1D2A4A" }
            GradientStop { position: 1; color: "#00000000" }
        }
    }

    // ------------------------------------------------------------------
    // Top bar: back, kind label, LIVE badge
    // ------------------------------------------------------------------
    Item {
        id: topBar
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.right: parent.right
        height: Theme.px(64)

        Glyph {
            id: backGlyph
            anchors.left: parent.left
            anchors.leftMargin: Theme.spaceMd
            anchors.verticalCenter: parent.verticalCenter
            name: "back"
            color: "white"
            font.pixelSize: Theme.px(26)
            MouseArea { anchors.fill: parent; onClicked: root.closeRequested() }
        }
        Text {
            anchors.left: backGlyph.right
            anchors.leftMargin: Theme.spaceMd
            anchors.verticalCenter: parent.verticalCenter
            text: "广播直播"
            color: "white"
            font.pixelSize: Theme.fontLg
            font.bold: true
        }
        Rectangle {
            anchors.right: parent.right
            anchors.rightMargin: Theme.spaceMd
            anchors.verticalCenter: parent.verticalCenter
            width: Theme.px(56)
            height: Theme.px(24)
            radius: Theme.px(4)
            color: "#D9291C"
            Text {
                anchors.centerIn: parent
                text: "LIVE"
                color: "white"
                font.pixelSize: Theme.fontXs
                font.bold: true
                font.letterSpacing: Theme.px(1)
            }
        }
    }

    // ------------------------------------------------------------------
    // Station art: pulsing bars while playing
    // ------------------------------------------------------------------
    Column {
        anchors.centerIn: parent
        spacing: Theme.px(22)

        Row {
            anchors.horizontalCenter: parent.horizontalCenter
            spacing: Theme.px(7)

            Repeater {
                model: 5
                Rectangle {
                    width: Theme.px(7)
                    height: Theme.px(52)
                    radius: Theme.px(3)
                    color: Theme.gold
                    opacity: root.playing ? 0.9 : 0.25
                    SequentialAnimation on opacity {
                        running: root.playing
                        loops: Animation.Infinite
                        NumberAnimation { from: 0.25; to: 1; duration: 560 + index * 90 }
                        NumberAnimation { from: 1; to: 0.25; duration: 560 + index * 90 }
                    }
                }
            }
        }

        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            width: root.width - Theme.px(64)
            text: root.title
            color: "white"
            font.pixelSize: Theme.fontXl
            font.bold: true
            wrapMode: Text.Wrap
            horizontalAlignment: Text.AlignHCenter
        }
        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            text: root.playing ? "直播中 · 后台播放" : "已暂停"
            color: "#88FFFFFF"
            font.pixelSize: Theme.fontSm
        }
    }

    // ------------------------------------------------------------------
    // Bottom controls + volume
    // ------------------------------------------------------------------
    Column {
        anchors.bottom: parent.bottom
        anchors.bottomMargin: Theme.px(48)
        anchors.horizontalCenter: parent.horizontalCenter
        spacing: Theme.px(26)

        Row {
            anchors.horizontalCenter: parent.horizontalCenter
            spacing: Theme.px(28)

            Rectangle {
                width: Theme.px(78)
                height: Theme.px(78)
                radius: Theme.px(39)
                color: Theme.accent
                Glyph {
                    anchors.centerIn: parent
                    name: root.playing ? "pause" : "play"
                    color: "white"
                    font.pixelSize: Theme.px(30)
                }
                MouseArea { anchors.fill: parent; onClicked: root.playPauseRequested() }
            }

            Rectangle {
                width: Theme.px(58)
                height: Theme.px(58)
                radius: Theme.px(29)
                anchors.verticalCenter: parent.verticalCenter
                color: "#33FFFFFF"
                Glyph {
                    anchors.centerIn: parent
                    name: "stop"
                    color: "white"
                    font.pixelSize: Theme.px(20)
                }
                MouseArea { anchors.fill: parent; onClicked: root.stopRequested() }
            }
        }

        Row {
            anchors.horizontalCenter: parent.horizontalCenter
            spacing: Theme.px(12)

            Glyph {
                anchors.verticalCenter: parent.verticalCenter
                name: "volume"
                color: "#AAFFFFFF"
                font.pixelSize: Theme.px(18)
            }
            Slider {
                id: volumeSlider
                anchors.verticalCenter: parent.verticalCenter
                width: Theme.px(220)
                from: 0
                to: 1
                stepSize: 0.01
                value: root.volume
                onMoved: root.volumeRequested(value)
            }
            Text {
                anchors.verticalCenter: parent.verticalCenter
                width: Theme.px(44)
                text: Math.round(root.volume * 100) + "%"
                color: "#88FFFFFF"
                font.pixelSize: Theme.fontXs
                horizontalAlignment: Text.AlignRight
            }
        }
    }
}
