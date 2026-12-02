import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15

// CGTN radio player page: dark stage, rotating vinyl disc, "On Air" watermark,
// gold station title and a blue circular play/pause button.
Rectangle {
    id: page

    signal playRequested(var channel)
    signal backRequested()

    color: "#101114"

    property var currentStation: {
        for (let i = 0; i < Content.radioChannels.count; ++i) {
            const c = Content.radioChannels.get(i)
            if (c.id === win.mediaId)
                return c
        }
        return Content.radioChannels.count > 0 ? Content.radioChannels.get(0) : null
    }
    readonly property bool isPlaying: win.playing && win.mediaKind === "radio"

    Item {
        id: toolbar
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.right: parent.right
        height: Theme.titleBarHeight

        Glyph {
            anchors.left: parent.left
            anchors.leftMargin: Theme.spaceMd
            anchors.verticalCenter: parent.verticalCenter
            name: "back"
            color: "#F2F3F5"
            font.pixelSize: Theme.px(26)
            MouseArea { anchors.fill: parent; onClicked: page.backRequested() }
        }
        Text {
            anchors.centerIn: parent
            text: "Radio"
            color: "white"
            font.pixelSize: Theme.fontLg
            font.bold: true
        }
    }

    Flickable {
        anchors.top: toolbar.bottom
        anchors.bottom: parent.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        contentHeight: stageColumn.implicitHeight + Theme.spaceLg
        clip: true

        Column {
            id: stageColumn
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.topMargin: Theme.spaceMd
            spacing: Theme.spaceMd

            // "On Air" watermark behind the disc
            Item {
                anchors.left: parent.left
                anchors.right: parent.right
                height: Theme.px(340)

                Text {
                    anchors.centerIn: parent
                    text: "On Air"
                    color: "#2A2D33"
                    font.pixelSize: Theme.px(96)
                    font.bold: true
                }

                // Vinyl disc
                Item {
                    id: disc
                    anchors.centerIn: parent
                    width: Theme.px(280)
                    height: width

                    RotationAnimation on rotation {
                        from: 0
                        to: 360
                        duration: 6000
                        loops: Animation.Infinite
                        running: page.isPlaying
                    }

                    Rectangle {
                        anchors.fill: parent
                        radius: width / 2
                        border.width: Theme.px(10)
                        border.color: "#1E4FD8"
                        gradient: Gradient {
                            orientation: Gradient.Horizontal
                            GradientStop { position: 0.0; color: "#191B1F" }
                            GradientStop { position: 0.5; color: "#26282D" }
                            GradientStop { position: 1.0; color: "#131417" }
                        }
                    }
                    Rectangle {
                        anchors.centerIn: parent
                        width: parent.width * 0.62
                        height: width
                        radius: width / 2
                        color: "#0D0E10"
                    }
                    Rectangle {
                        anchors.centerIn: parent
                        width: parent.width * 0.4
                        height: width
                        radius: width / 2
                        gradient: Gradient {
                            GradientStop { position: 0.0; color: "#2E62F0" }
                            GradientStop { position: 1.0; color: "#1E3FA8" }
                        }

                        Text {
                            anchors.centerIn: parent
                            width: parent.width * 0.86
                            text: "CGTN\nRADIO\nFrançais"
                            color: "#F5DFA0"
                            font.pixelSize: Theme.px(16)
                            font.bold: true
                            horizontalAlignment: Text.AlignHCenter
                            wrapMode: Text.WordWrap
                        }
                    }
                }
            }

            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                text: page.currentStation ? (page.currentStation.name || "CGTN Radio") : "CGTN Radio"
                color: "#D9C083"
                font.pixelSize: Theme.fontXl
                font.bold: true
            }

            Text {
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.leftMargin: Theme.spaceLg
                anchors.rightMargin: Theme.spaceLg
                text: page.currentStation ? (page.currentStation.desc || "") : ""
                color: "#B9BDC6"
                font.pixelSize: Theme.fontSm
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.WordWrap
            }

            // Play / pause button (CGTN blue circle)
            Rectangle {
                anchors.horizontalCenter: parent.horizontalCenter
                width: Theme.px(64)
                height: Theme.px(64)
                radius: Theme.px(32)
                color: page.isPlaying ? "#23262B" : "#2C5CE6"
                border.width: 1
                border.color: page.isPlaying ? "#3A3E45" : "#5A7FF0"

                Glyph {
                    anchors.centerIn: parent
                    name: page.isPlaying ? "pause" : "play"
                    color: page.isPlaying ? "#D9C083" : "white"
                    font.pixelSize: Theme.px(22)
                }
                MouseArea {
                    anchors.fill: parent
                    anchors.margins: -Theme.px(10)
                    onClicked: {
                        if (page.isPlaying)
                            win.togglePlayback()
                        else if (page.currentStation)
                            page.playRequested(page.currentStation)
                    }
                }
            }

            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                text: page.isPlaying ? "正在直播 · 关闭窗口后可在托盘继续收听"
                                     : "点击播放 · 支持后台收听"
                color: "#6E747E"
                font.pixelSize: Theme.fontXs
            }

            // Station switcher (dark cards)
            Column {
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.leftMargin: Theme.spaceMd
                anchors.rightMargin: Theme.spaceMd
                spacing: Theme.px(8)

                Text {
                    text: "所有电台"
                    color: "#8A8F98"
                    font.pixelSize: Theme.fontSm
                    font.bold: true
                }

                Repeater {
                    model: Content.radioChannels
                    delegate: Rectangle {
                        anchors.left: parent.left
                        anchors.right: parent.right
                        height: Theme.px(60)
                        radius: Theme.radiusMd
                        color: win.mediaId === model.id ? "#1A2E5C" : "#1B1D21"
                        border.width: 1
                        border.color: win.mediaId === model.id ? "#2C5CE6" : "#26282D"

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: Theme.spaceSm
                            anchors.rightMargin: Theme.spaceSm
                            spacing: Theme.spaceSm

                            Rectangle {
                                Layout.preferredWidth: Theme.px(40)
                                Layout.preferredHeight: Theme.px(40)
                                radius: Theme.px(20)
                                color: win.mediaId === model.id ? "#2C5CE6" : "#26282D"
                                Glyph {
                                    anchors.centerIn: parent
                                    name: win.mediaId === model.id && win.playing ? "pause" : "volume"
                                    color: win.mediaId === model.id ? "white" : "#9BA0AA"
                                    font.pixelSize: Theme.px(16)
                                }
                            }

                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 0
                                Text {
                                    Layout.fillWidth: true
                                    text: model.name || ""
                                    color: win.mediaId === model.id ? "white" : "#C9CDD4"
                                    font.pixelSize: Theme.fontSm
                                    font.bold: win.mediaId === model.id
                                    elide: Text.ElideRight
                                }
                                Text {
                                    Layout.fillWidth: true
                                    text: model.desc || ""
                                    color: "#6E747E"
                                    font.pixelSize: Theme.fontXs
                                    elide: Text.ElideRight
                                }
                            }
                        }

                        MouseArea {
                            anchors.fill: parent
                            onClicked: {
                                if (win.mediaId === model.id && win.playing)
                                    win.togglePlayback()
                                else
                                    page.playRequested(model)
                            }
                        }
                    }
                }
            }
        }
    }
}
