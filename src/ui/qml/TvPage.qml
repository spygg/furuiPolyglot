import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15

Item {
    id: page
    signal playRequested(var channel)

    Flickable {
        anchors.fill: parent
        contentHeight: contentColumn.implicitHeight + Theme.spaceLg
        clip: true

        Column {
            id: contentColumn
            anchors.left: parent.left
            anchors.right: parent.right
            spacing: Theme.spaceMd

            Text {
                anchors.left: parent.left
                anchors.leftMargin: Theme.spaceMd
                text: "电视直播"
                color: Theme.text
                font.pixelSize: Theme.fontXl
                font.bold: true
            }
            Text {
                anchors.left: parent.left
                anchors.leftMargin: Theme.spaceMd
                anchors.topMargin: -Theme.spaceSm
                text: "切换页面或隐藏窗口后仍可继续收听"
                color: Theme.faintText
                font.pixelSize: Theme.fontXs
            }

            Grid {
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.margins: Theme.spaceMd
                columns: width > Theme.px(700) ? 3 : 2
                spacing: Theme.spaceMd

                Repeater {
                    model: Content.tvChannels
                    delegate: Rectangle {
                        width: (parent.width - parent.spacing * (parent.columns - 1)) / parent.columns
                        height: Theme.px(196)
                        radius: Theme.radiusMd
                        color: Theme.card
                        border.width: 1
                        border.color: Theme.line

                        Column {
                            anchors.fill: parent
                            anchors.margins: Theme.spaceSm
                            spacing: Theme.spaceSm

                            Rectangle {
                                id: thumb
                                width: parent.width
                                height: Theme.px(112)
                                radius: Theme.radiusSm
                                color: model.id === win.mediaId && win.mediaKind === "tv" ? "#4A1512" : Theme.cardAlt
                                clip: true

                                gradient: Gradient {
                                    orientation: Gradient.Vertical
                                    GradientStop { position: 0.0; color: Qt.alpha(Theme.accent, 0.35) }
                                    GradientStop { position: 1.0; color: Theme.cardAlt }
                                }

                                // 没有海报图时不要用大号字母占位（看起来像图片加载失败），
                                // 换成低透明度的电视图标，读起来是"有意的封面"。
                                Icon {
                                    anchors.centerIn: parent
                                    name: "tv"
                                    color: Theme.accent
                                    size: Theme.px(34)
                                    opacity: 0.45
                                }

                                Rectangle {
                                    anchors.left: parent.left
                                    anchors.top: parent.top
                                    anchors.margins: Theme.spaceSm
                                    width: Theme.px(34)
                                    height: Theme.px(16)
                                    radius: Theme.px(4)
                                    color: Theme.live
                                    Text {
                                        anchors.centerIn: parent
                                        text: "LIVE"
                                        color: "white"
                                        font.pixelSize: Theme.fontXs
                                        font.bold: true
                                    }
                                }

                                // 播放按钮放在封面右下角：卡片底部要留给标题/副标题，
                                // 放在卡片角上会盖住副标题（手机上尤其明显）。
                                Rectangle {
                                    anchors.right: parent.right
                                    anchors.bottom: parent.bottom
                                    anchors.margins: Theme.spaceSm
                                    width: Theme.px(34)
                                    height: Theme.px(34)
                                    radius: Theme.px(17)
                                    color: Theme.accent
                                    z: 2
                                    Icon {
                                        anchors.centerIn: parent
                                        name: (model.id === win.mediaId && win.playing) ? "pause" : "play"
                                        color: "white"
                                        size: Theme.px(14)
                                    }
                                    MouseArea {
                                        anchors.fill: parent
                                        onClicked: {
                                            if (model.id === win.mediaId && win.playing)
                                                win.togglePlayback()
                                            else
                                                page.playRequested(model)
                                        }
                                    }
                                }
                            }

                            Text {
                                width: parent.width
                                text: model.name || ""
                                color: Theme.text
                                font.pixelSize: Theme.fontMd
                                font.bold: true
                                elide: Text.ElideRight
                            }
                            Text {
                                width: parent.width
                                text: model.desc || ""
                                color: Theme.faintText
                                font.pixelSize: Theme.fontXs
                                elide: Text.ElideRight
                            }
                        }

                        MouseArea {
                            anchors.fill: parent
                            onClicked: page.playRequested(model)
                        }
                    }
                }
            }
        }
    }
}
