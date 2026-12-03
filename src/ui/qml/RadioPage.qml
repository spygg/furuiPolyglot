import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15

// 广播页：作为「观看」tab 下的一个子页（电视 / 直播 / 广播 / 视频 / 纪录片）。
// 保持主题一致性：顶部是当前电台的 hero 卡（旋转唱盘 + 均衡器），下面是电台列表。
// 真正的播放由 window 级 MediaPlayer 负责，这里只发信号。
Item {
    id: page

    signal playRequested(var channel)

    readonly property var current: {
        for (let i = 0; i < Content.radioChannels.count; ++i) {
            const c = Content.radioChannels.get(i)
            if (c.id === win.mediaId)
                return c
        }
        return Content.radioChannels.count > 0 ? Content.radioChannels.get(0) : null
    }
    readonly property bool isPlaying: win.playing && win.mediaKind === "radio"
    readonly property bool isThis: page.current !== null && win.mediaId === page.current.id

    // CGTN Radio Français 官方每天 07:00–13:00（北京时间）休台，此时 HLS 源
    // 本身是数字静音，并非播放器故障。这里按分钟刷新，在 hero 卡上给出提示。
    property int clockTick: 0
    readonly property bool cgtnOffAir: {
        page.clockTick
        if (!page.current || page.current.id !== "radio-fr")
            return false
        const h = (new Date().getUTCHours() + 8) % 24
        return h >= 7 && h < 13
    }
    Timer {
        interval: 60000
        repeat: true
        running: true
        triggeredOnStart: true
        onTriggered: page.clockTick++
    }
    // 手机竖屏（约 360dp）时 hero 卡横向很挤：唱盘与播放键缩小、标题降一号字，
    // 否则 "CGTN Radio Français" 会被省略成 "CGTN …"。
    readonly property bool narrow: width < Theme.px(420)

    Flickable {
        anchors.fill: parent
        contentHeight: column.implicitHeight + Theme.spaceLg
        clip: true

        Column {
            id: column
            anchors.left: parent.left
            anchors.right: parent.right
            spacing: Theme.spaceMd

            // ---------------- 标题 ----------------
            Column {
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.leftMargin: Theme.spaceMd
                anchors.rightMargin: Theme.spaceMd
                spacing: Theme.px(2)

                Text {
                    text: "广播 · Radio"
                    color: Theme.text
                    font.pixelSize: Theme.fontXl
                    font.bold: true
                }
                Text {
                    text: "CGTN 电台直播 · 支持后台收听"
                    color: Theme.faintText
                    font.pixelSize: Theme.fontXs
                }
            }

            // ---------------- 当前电台 hero ----------------
            Rectangle {
                id: hero
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.leftMargin: Theme.spaceMd
                anchors.rightMargin: Theme.spaceMd
                height: Theme.px(176)
                radius: Theme.radiusXl
                clip: true
                color: "#12172A"

                gradient: Gradient {
                    orientation: Gradient.Horizontal
                    GradientStop { position: 0.0; color: "#1D4EA8" }
                    GradientStop { position: 0.55; color: "#16264A" }
                    GradientStop { position: 1.0; color: "#0E1526" }
                }

                Text {
                    anchors.right: parent.right
                    anchors.rightMargin: Theme.spaceMd
                    anchors.verticalCenter: parent.verticalCenter
                    text: "ON AIR"
                    color: "#12FFFFFF"
                    font.pixelSize: Theme.px(64)
                    font.bold: true
                }

                RowLayout {
                    anchors.fill: parent
                    anchors.margins: Theme.spaceMd
                    spacing: Theme.spaceMd

                    // 唱盘
                    Item {
                        Layout.preferredWidth: page.narrow ? Theme.px(88) : Theme.px(116)
                        Layout.preferredHeight: Layout.preferredWidth
                        Layout.alignment: Qt.AlignVCenter

                        RotationAnimation on rotation {
                            from: 0; to: 360
                            duration: 7000
                            loops: Animation.Infinite
                            running: page.isPlaying && page.isThis
                        }

                        Rectangle {
                            anchors.fill: parent
                            radius: width / 2
                            color: "#0A0C12"
                            border.width: Theme.px(3)
                            border.color: "#2C4F9E"
                        }
                        Rectangle {
                            anchors.centerIn: parent
                            width: parent.width * 0.62
                            height: width
                            radius: width / 2
                            color: "#131722"
                        }
                        Rectangle {
                            anchors.centerIn: parent
                            width: parent.width * 0.38
                            height: width
                            radius: width / 2
                            gradient: Gradient {
                                GradientStop { position: 0.0; color: "#E8C583" }
                                GradientStop { position: 1.0; color: "#B0812F" }
                            }
                            Icon {
                                anchors.centerIn: parent
                                name: "radio"
                                color: "#241A08"
                                size: Theme.px(22)
                            }
                        }
                    }

                    // 信息 + 均衡器
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: Theme.px(5)

                        Rectangle {
                            Layout.preferredWidth: page.cgtnOffAir ? Theme.px(64) : Theme.px(54)
                            Layout.preferredHeight: Theme.px(18)
                            radius: Theme.px(4)
                            color: page.cgtnOffAir ? "#6B7280" : "#D9291C"
                            Row {
                                anchors.centerIn: parent
                                spacing: Theme.px(4)
                                Rectangle {
                                    anchors.verticalCenter: parent.verticalCenter
                                    width: Theme.px(5); height: width; radius: width / 2
                                    color: "white"
                                    SequentialAnimation on opacity {
                                        loops: Animation.Infinite
                                        running: page.isPlaying
                                        NumberAnimation { from: 1; to: 0.3; duration: 700 }
                                        NumberAnimation { from: 0.3; to: 1; duration: 700 }
                                    }
                                }
                                Text {
                                    anchors.verticalCenter: parent.verticalCenter
                                    text: page.cgtnOffAir ? "OFF AIR" : "LIVE"
                                    color: "white"
                                    font.pixelSize: Theme.px(10)
                                    font.bold: true
                                }
                            }
                        }

                        Text {
                            Layout.fillWidth: true
                            text: page.current ? (page.current.name || "Radio") : "Radio"
                            color: "white"
                            font.pixelSize: page.narrow ? Theme.fontLg : Theme.fontXl
                            font.bold: true
                            wrapMode: Text.WordWrap
                            maximumLineCount: 2
                            elide: Text.ElideRight
                        }
                        Text {
                            Layout.fillWidth: true
                            // 休台时直接替换副标题，避免 hero 卡多一行文字被裁切。
                            text: page.cgtnOffAir
                                  ? "休台时段 · 北京时间 13:00 恢复直播"
                                  : (page.current ? (page.current.desc || "") : "")
                            color: page.cgtnOffAir ? "#E8C583" : "#BFC9DC"
                            font.pixelSize: Theme.fontXs
                            wrapMode: Text.WordWrap
                            maximumLineCount: 2
                            elide: Text.ElideRight
                        }

                        Row {
                            Layout.preferredHeight: Theme.px(18)
                            spacing: Theme.px(3)
                            Repeater {
                                model: 14
                                Rectangle {
                                    width: Theme.px(3)
                                    radius: Theme.px(2)
                                    color: "#E8C583"
                                    anchors.bottom: parent.bottom
                                    height: Theme.px(5)
                                    opacity: page.isPlaying ? 0.9 : 0.28
                                    SequentialAnimation on height {
                                        running: page.isPlaying
                                        loops: Animation.Infinite
                                        NumberAnimation {
                                            from: Theme.px(4); to: Theme.px(7 + (index % 4) * 4)
                                            duration: 320 + (index % 5) * 90
                                            easing.type: Easing.InOutQuad
                                        }
                                        NumberAnimation {
                                            from: Theme.px(7 + (index % 4) * 4); to: Theme.px(4)
                                            duration: 320 + (index % 5) * 90
                                            easing.type: Easing.InOutQuad
                                        }
                                    }
                                }
                            }
                        }
                    }

                    // 播放按钮
                    Rectangle {
                        Layout.preferredWidth: page.narrow ? Theme.px(46) : Theme.px(52)
                        Layout.preferredHeight: Layout.preferredWidth
                        Layout.alignment: Qt.AlignVCenter
                        radius: width / 2
                        color: page.isPlaying && page.isThis ? "#2EFFFFFF" : "#E8C583"
                        border.width: page.isPlaying && page.isThis ? 1 : 0
                        border.color: "#55FFFFFF"

                        Icon {
                            anchors.centerIn: parent
                            name: page.isPlaying && page.isThis ? "pause" : "play"
                            color: page.isPlaying && page.isThis ? "white" : "#241A08"
                            size: Theme.px(20)
                        }
                        MouseArea {
                            anchors.fill: parent
                            onClicked: {
                                if (page.isPlaying && page.isThis)
                                    win.togglePlayback()
                                else if (page.current)
                                    page.playRequested(page.current)
                            }
                        }
                    }
                }
            }

            // ---------------- 电台列表 ----------------
            Text {
                anchors.left: parent.left
                anchors.leftMargin: Theme.spaceMd
                text: "全部电台"
                color: Theme.text
                font.pixelSize: Theme.fontMd
                font.bold: true
            }

            Column {
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.leftMargin: Theme.spaceMd
                anchors.rightMargin: Theme.spaceMd
                spacing: Theme.px(8)

                Repeater {
                    model: Content.radioChannels
                    delegate: Rectangle {
                        id: stationCard
                        property var entry: model
                        readonly property bool active: win.mediaId === stationCard.entry.id

                        anchors.left: parent.left
                        anchors.right: parent.right
                        height: Theme.px(64)
                        radius: Theme.radiusMd
                        color: stationCard.active ? Theme.accentSoft : Theme.card
                        border.width: 1
                        border.color: stationCard.active ? Theme.accent : Theme.line

                        Rectangle {
                            anchors.left: parent.left
                            anchors.top: parent.top
                            anchors.bottom: parent.bottom
                            width: stationCard.active ? Theme.px(3) : 0
                            radius: Theme.px(2)
                            color: Theme.accent
                        }

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: Theme.spaceSm
                            anchors.rightMargin: Theme.spaceSm
                            spacing: Theme.spaceSm

                            Rectangle {
                                Layout.preferredWidth: Theme.px(40)
                                Layout.preferredHeight: Theme.px(40)
                                radius: Theme.px(20)
                                color: stationCard.active ? Theme.accent : Theme.cardAlt

                                Row {
                                    anchors.centerIn: parent
                                    spacing: Theme.px(3)
                                    Repeater {
                                        model: 3
                                        Rectangle {
                                            width: Theme.px(3)
                                            radius: Theme.px(2)
                                            color: stationCard.active ? "white" : Theme.subText
                                            anchors.verticalCenter: parent.verticalCenter
                                            height: stationCard.active && win.playing
                                                    ? Theme.px(12 - index * 2)
                                                    : Theme.px(5 + index * 2)
                                            Behavior on height { NumberAnimation { duration: 240 } }
                                        }
                                    }
                                }
                            }

                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 0
                                Text {
                                    Layout.fillWidth: true
                                    text: stationCard.entry.name || ""
                                    color: stationCard.active ? Theme.accent : Theme.text
                                    font.pixelSize: Theme.fontMd
                                    font.bold: true
                                    elide: Text.ElideRight
                                }
                                Text {
                                    Layout.fillWidth: true
                                    text: stationCard.entry.desc || ""
                                    color: Theme.faintText
                                    font.pixelSize: Theme.fontXs
                                    elide: Text.ElideRight
                                }
                            }

                            Text {
                                visible: stationCard.active && win.playing
                                text: stationCard.entry.id === "radio-fr" && page.cgtnOffAir
                                      ? "休台" : "直播中"
                                color: stationCard.entry.id === "radio-fr" && page.cgtnOffAir
                                       ? Theme.faintText : Theme.accent
                                font.pixelSize: Theme.fontXs
                                font.bold: true
                            }

                            Rectangle {
                                Layout.preferredWidth: Theme.px(34)
                                Layout.preferredHeight: Theme.px(34)
                                radius: Theme.px(17)
                                color: stationCard.active ? Theme.accent : Theme.accentSoft
                                Icon {
                                    anchors.centerIn: parent
                                    name: stationCard.active && win.playing ? "pause" : "play"
                                    color: stationCard.active ? "white" : Theme.accent
                                    size: Theme.px(14)
                                }
                            }
                        }

                        MouseArea {
                            anchors.fill: parent
                            onClicked: {
                                if (stationCard.active && win.playing)
                                    win.togglePlayback()
                                else
                                    page.playRequested(stationCard.entry)
                            }
                        }
                    }
                }
            }
        }
    }
}
