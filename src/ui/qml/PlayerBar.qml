import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15

// Overlay control bar for the video stage (furuibili CompPlayerBar pattern:
// top/bottom gradients, self-drawn seek bar, auto-hiding handled by the stage).
Rectangle {
    id: bar

    property bool playing: false
    property bool isLive: false
    property string title: ""
    property real posMs: 0
    property real durMs: 0
    property real volume: 0.8

    signal togglePlay()
    signal seekTo(real ms)
    signal stopClicked()
    signal fullscreenClicked()

    color: "transparent"

    // Top gradient: back/close + title
    Rectangle {
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.right: parent.right
        height: Theme.px(56)
        gradient: Gradient {
            GradientStop { position: 0.0; color: "#CC000000" }
            GradientStop { position: 1.0; color: "#00000000" }
        }

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: Theme.spaceSm
            // 全屏时右上角常显系统时钟，标题为其留出空间避免重叠。
            anchors.rightMargin: win.videoFullscreen ? Theme.px(96) : Theme.spaceMd
            spacing: Theme.spaceSm

            Icon {
                name: "close"
                color: "white"
                size: Theme.px(18)
                MouseArea { anchors.fill: parent; onClicked: bar.stopClicked() }
            }

            Rectangle {
                visible: bar.isLive
                Layout.preferredWidth: liveLabel.implicitWidth + Theme.px(16)
                Layout.preferredHeight: Theme.px(22)
                radius: Theme.px(4)
                color: Theme.live
                Row {
                    anchors.centerIn: parent
                    spacing: Theme.px(4)
                    Rectangle {
                        width: Theme.px(6); height: Theme.px(6); radius: Theme.px(3)
                        anchors.verticalCenter: parent.verticalCenter
                        color: "white"
                    }
                    Text {
                        id: liveLabel
                        anchors.verticalCenter: parent.verticalCenter
                        text: "LIVE"
                        color: "white"
                        font.pixelSize: Theme.fontXs
                        font.bold: true
                    }
                }
            }

            Text {
                Layout.fillWidth: true
                text: bar.title
                color: "white"
                font.pixelSize: Theme.fontSm
                font.bold: true
                elide: Text.ElideRight
            }
        }
    }

    // Bottom gradient: seek bar + transport controls
    Rectangle {
        anchors.bottom: parent.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        height: Theme.px(74)
        gradient: Gradient {
            GradientStop { position: 0.0; color: "#00000000" }
            GradientStop { position: 1.0; color: "#CC000000" }
        }

        ColumnLayout {
            anchors.fill: parent
            anchors.leftMargin: Theme.spaceMd
            anchors.rightMargin: Theme.spaceMd
            anchors.bottomMargin: Theme.px(6)
            spacing: 0

            // Seek bar (hidden for live streams). The bound `ratio` follows
            // playback; dragging writes dragRatio so the binding survives.
            Item {
                id: seekBar
                Layout.fillWidth: true
                Layout.preferredHeight: Theme.px(22)
                visible: !bar.isLive && bar.durMs > 0

                property real ratio: bar.durMs > 0 ? bar.posMs / bar.durMs : 0
                property real dragRatio: 0
                property bool dragging: false

                Rectangle {
                    anchors.verticalCenter: parent.verticalCenter
                    anchors.left: parent.left
                    anchors.right: parent.right
                    height: Theme.px(3)
                    radius: Theme.px(2)
                    color: "#4DFFFFFF"
                }
                Rectangle {
                    anchors.verticalCenter: parent.verticalCenter
                    anchors.left: parent.left
                    width: parent.width * (parent.dragging ? parent.dragRatio : parent.ratio)
                    height: Theme.px(3)
                    radius: Theme.px(2)
                    color: Theme.gold
                }
                Rectangle {
                    anchors.verticalCenter: parent.verticalCenter
                    x: Math.max(0, Math.min(parent.width - width,
                                            parent.width * (parent.dragging ? parent.dragRatio : parent.ratio) - width / 2))
                    width: Theme.px(11)
                    height: Theme.px(11)
                    radius: Theme.px(6)
                    color: "white"
                    visible: seekBar.dragging
                }
                MouseArea {
                    anchors.fill: parent
                    anchors.margins: -Theme.px(6)
                    onMouseXChanged: {
                        const r = Math.max(0, Math.min(1, mouseX / seekBar.width))
                        seekBar.dragRatio = r
                    }
                    onPressed: {
                        seekBar.dragging = true
                        const r = Math.max(0, Math.min(1, mouseX / seekBar.width))
                        seekBar.dragRatio = r
                    }
                    onReleased: {
                        seekBar.dragging = false
                        bar.seekTo(seekBar.dragRatio * bar.durMs)
                    }
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: Theme.spaceSm

                Icon {
                    name: bar.playing ? "pause" : "play"
                    color: "white"
                    size: Theme.px(20)
                    MouseArea { anchors.fill: parent; onClicked: bar.togglePlay() }
                }

                Text {
                    visible: !bar.isLive && bar.durMs > 0
                    text: bar.fmt(seekBar.dragging ? seekBar.dragRatio * bar.durMs : bar.posMs)
                          + " / " + bar.fmt(bar.durMs)
                    color: "#E6E6E6"
                    font.pixelSize: Theme.fontXs
                }
                Text {
                    visible: bar.isLive
                    text: "Direct · " + bar.title
                    color: "#E6E6E6"
                    font.pixelSize: Theme.fontXs
                    elide: Text.ElideRight
                    Layout.fillWidth: bar.isLive
                }

                Item { Layout.fillWidth: !bar.isLive }

                Icon {
                    name: "volume"
                    color: "white"
                    size: Theme.px(16)
                }
                Slider {
                    id: volumeSlider
                    Layout.preferredWidth: Theme.px(90)
                    from: 0; to: 1
                    value: bar.volume
                    onMoved: bar.volume = value
                    background: Rectangle {
                        anchors.verticalCenter: parent.verticalCenter
                        width: parent.width
                        height: Theme.px(3)
                        radius: Theme.px(2)
                        color: "#4DFFFFFF"
                        Rectangle {
                            width: parent.width * volumeSlider.visualPosition
                            height: parent.height
                            radius: parent.radius
                            color: "white"
                        }
                    }
                    handle: Rectangle {
                        x: volumeSlider.leftPadding + volumeSlider.visualPosition * volumeSlider.availableWidth - width / 2
                        anchors.verticalCenter: parent.verticalCenter
                        width: Theme.px(10); height: Theme.px(10); radius: Theme.px(5)
                        color: "white"
                    }
                }

                Icon {
                    name: win.videoFullscreen ? "restore" : "fullscreen"
                    color: "white"
                    size: Theme.px(16)
                    MouseArea { anchors.fill: parent; onClicked: bar.fullscreenClicked() }
                }
            }
        }
    }

    function fmt(ms) {
        const total = Math.max(0, Math.floor(ms / 1000))
        const m = Math.floor(total / 60)
        const s = total % 60
        return (m < 10 ? "0" + m : m) + ":" + (s < 10 ? "0" + s : s)
    }
}
