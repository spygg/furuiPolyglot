import QtQuick 2.15
import QtQuick.Layouts 1.15

// 播客页：作为「观看」tab 下的一个子页（电视 / 直播 / 广播 / 播客 / 视频 / 纪录片）。
// 节目来自 France Inter 的法语短专栏，RSS 在 ContentClient 里聚合；
// 音频由窗口级 MediaPlayer 播放，和广播一样支持后台与锁屏控制。
Item {
    id: page

    signal playRequested(var episode)

    readonly property bool isPlaying: win.playing && win.mediaKind === "podcast"
    readonly property bool loading: Content.podcastLoading

    function fmtDate(value) {
        if (!value)
            return ""
        const d = new Date(value)
        if (isNaN(d.getTime()))
            return ""
        const now = new Date()
        return Qt.formatDate(d, d.getFullYear() === now.getFullYear() ? "M月d日" : "yyyy年M月d日")
    }

    function fmtDuration(ep) {
        if (ep.durationText && ep.durationText.length > 0)
            return ep.durationText
        const total = ep.duration || 0
        if (total <= 0)
            return ""
        const m = Math.floor(total / 60)
        const s = total % 60
        return m + ":" + (s < 10 ? "0" + s : s)
    }

    Flickable {
        anchors.fill: parent
        contentHeight: column.implicitHeight + Theme.spaceLg
        clip: true

        Column {
            id: column
            anchors.left: parent.left
            anchors.right: parent.right
            spacing: Theme.spaceMd

            // ---------------- 标题 + 刷新 ----------------
            RowLayout {
                width: parent.width - Theme.spaceMd * 2
                x: Theme.spaceMd
                spacing: Theme.spaceSm

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: Theme.px(2)

                    Text {
                        text: "播客 · Podcast"
                        color: Theme.text
                        font.pixelSize: Theme.fontXl
                        font.bold: true
                    }
                    Text {
                        text: "法语短专栏 · 每期 2–6 分钟 · 支持后台收听"
                        color: Theme.faintText
                        font.pixelSize: Theme.fontXs
                    }
                }

                Rectangle {
                    Layout.preferredWidth: Theme.px(34)
                    Layout.preferredHeight: Theme.px(34)
                    radius: Theme.px(17)
                    color: Theme.cardAlt
                    border.width: 1
                    border.color: Theme.line

                    Icon {
                        id: refreshIcon
                        anchors.centerIn: parent
                        name: "refresh"
                        color: Theme.subText
                        size: Theme.px(16)

                        RotationAnimation on rotation {
                            from: 0; to: 360
                            duration: 900
                            loops: Animation.Infinite
                            running: page.loading
                        }
                    }
                    MouseArea {
                        anchors.fill: parent
                        cursorShape: Qt.PointingHandCursor
                        onClicked: Content.refreshPodcasts()
                    }
                }
            }

            // ---------------- 说明 ----------------
            Rectangle {
                width: parent.width - Theme.spaceMd * 2
                x: Theme.spaceMd
                height: intro.implicitHeight + Theme.spaceSm * 2
                radius: Theme.radiusMd
                color: Theme.card
                border.width: 1
                border.color: Theme.line

                Column {
                    id: intro
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    anchors.leftMargin: Theme.spaceSm
                    anchors.rightMargin: Theme.spaceSm
                    spacing: Theme.px(3)

                    Text {
                        width: parent.width
                        text: "France Inter 日常专栏"
                        color: Theme.accent
                        font.pixelSize: Theme.fontSm
                        font.bold: true
                    }
                    Text {
                        width: parent.width
                        text: "新闻、生活与幽默，语速接近真实电台，适合泛听和跟读。"
                              + "点一下单集即可播放，锁屏后也会继续。"
                        color: Theme.faintText
                        font.pixelSize: Theme.fontXs
                        wrapMode: Text.WordWrap
                    }
                }
            }

            // ---------------- 单集列表 ----------------
            Repeater {
                model: Content.podcastEpisodes

                delegate: Rectangle {
                    id: episodeCard
                    readonly property var ep: model
                    readonly property bool active: win.mediaKind === "podcast"
                                                     && win.mediaId === (model.id || "")

                    width: column.width - Theme.spaceMd * 2
                    x: Theme.spaceMd
                    height: cardColumn.implicitHeight + Theme.spaceMd * 2
                    radius: Theme.radiusMd
                    color: episodeCard.active ? Theme.accentSoft : Theme.card
                    border.width: 1
                    border.color: episodeCard.active ? Theme.accent : Theme.line

                    RowLayout {
                        anchors.fill: parent
                        anchors.margins: Theme.spaceMd
                        spacing: Theme.spaceSm

                        Rectangle {
                            Layout.preferredWidth: Theme.px(40)
                            Layout.preferredHeight: Theme.px(40)
                            Layout.alignment: Qt.AlignTop
                            radius: Theme.px(20)
                            color: episodeCard.active ? Theme.accent : Theme.cardAlt

                            Icon {
                                anchors.centerIn: parent
                                name: episodeCard.active && page.isPlaying ? "pause" : "headphones"
                                color: episodeCard.active ? "white" : Theme.subText
                                size: Theme.px(18)
                            }
                        }

                        ColumnLayout {
                            id: cardColumn
                            Layout.fillWidth: true
                            spacing: Theme.px(3)

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: Theme.spaceSm

                                Text {
                                    text: episodeCard.ep.show || "Podcast"
                                    color: episodeCard.active ? Theme.accent : Theme.subText
                                    font.pixelSize: Theme.fontXs
                                    font.bold: true
                                    elide: Text.ElideRight
                                    Layout.fillWidth: true
                                }
                                Text {
                                    text: page.fmtDate(episodeCard.ep.time)
                                    color: Theme.faintText
                                    font.pixelSize: Theme.fontXs
                                }
                                Text {
                                    visible: page.fmtDuration(episodeCard.ep).length > 0
                                    text: page.fmtDuration(episodeCard.ep)
                                    color: Theme.faintText
                                    font.pixelSize: Theme.fontXs
                                }
                            }

                            Text {
                                Layout.fillWidth: true
                                text: episodeCard.ep.title || ""
                                color: episodeCard.active ? Theme.accent : Theme.text
                                font.pixelSize: Theme.fontMd
                                font.bold: true
                                wrapMode: Text.WordWrap
                                maximumLineCount: 2
                                elide: Text.ElideRight
                            }

                            Text {
                                Layout.fillWidth: true
                                visible: (episodeCard.ep.desc || "").length > 0
                                text: episodeCard.ep.desc || ""
                                color: Theme.faintText
                                font.pixelSize: Theme.fontXs
                                wrapMode: Text.WordWrap
                                maximumLineCount: 2
                                elide: Text.ElideRight
                            }
                        }

                        Rectangle {
                            Layout.preferredWidth: Theme.px(34)
                            Layout.preferredHeight: Theme.px(34)
                            Layout.alignment: Qt.AlignVCenter
                            radius: Theme.px(17)
                            color: episodeCard.active ? Theme.accent : Theme.accentSoft

                            Icon {
                                anchors.centerIn: parent
                                name: episodeCard.active && page.isPlaying ? "pause" : "play"
                                color: episodeCard.active ? "white" : Theme.accent
                                size: Theme.px(14)
                            }
                        }
                    }

                    MouseArea {
                        anchors.fill: parent
                        cursorShape: Qt.PointingHandCursor
                        onClicked: {
                            if (episodeCard.active && win.playing)
                                win.togglePlayback()
                            else
                                page.playRequested(episodeCard.ep)
                        }
                    }
                }
            }

            // ---------------- 空状态 ----------------
            Column {
                width: parent.width - Theme.spaceMd * 2
                x: Theme.spaceMd
                spacing: Theme.px(4)
                visible: Content.podcastEpisodes.count === 0

                Text {
                    text: page.loading ? "正在加载播客…" : "暂时没有拉到节目"
                    color: Theme.subText
                    font.pixelSize: Theme.fontSm
                    font.bold: true
                }
                Text {
                    width: parent.width
                    text: page.loading
                          ? "第一次加载会依次请求几个 RSS，通常几秒内完成。"
                          : "检查网络后点右上角刷新；国内网络下 Radio France 的节目源可用。"
                    color: Theme.faintText
                    font.pixelSize: Theme.fontXs
                    wrapMode: Text.WordWrap
                }
            }
        }
    }
}
