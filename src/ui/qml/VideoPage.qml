import QtQuick 2.15
import QtQuick.Layouts 1.15

Item {
    id: page
    signal playRequested(var video)

    Flickable {
        anchors.fill: parent
        contentHeight: grid.implicitHeight + Theme.spaceLg
        clip: true

        Column {
            anchors.left: parent.left
            anchors.right: parent.right
            spacing: Theme.spaceMd

            Text {
                anchors.left: parent.left
                anchors.leftMargin: Theme.spaceMd
                text: "视频 · 看世界"
                color: Theme.text
                font.pixelSize: Theme.fontXl
                font.bold: true
            }

            Grid {
                id: grid
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.margins: Theme.spaceMd
                columns: width > Theme.px(760) ? 3 : 2
                spacing: Theme.spaceMd

                Repeater {
                    model: Content.videos
                    delegate: Rectangle {
                        width: (parent.width - parent.spacing * (parent.columns - 1)) / parent.columns
                        height: Theme.px(214)
                        radius: Theme.radiusMd
                        color: Theme.card
                        border.width: 1
                        border.color: Theme.line
                        clip: true

                        Rectangle {
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.top: parent.top
                            height: Theme.px(126)
                            gradient: Gradient {
                                orientation: Gradient.Horizontal
                                GradientStop { position: 0.0; color: Qt.alpha(Theme.accent, 0.30) }
                                GradientStop { position: 1.0; color: Theme.cardAlt }
                            }
                            RoundedImage {
                                anchors.fill: parent
                                anchors.margins: Theme.px(1)
                                source: model.image || ""
                            }
                            Rectangle {
                                anchors.centerIn: parent
                                width: Theme.px(42)
                                height: Theme.px(42)
                                radius: Theme.px(21)
                                color: "#99D9291C"
                                Glyph {
                                    anchors.centerIn: parent
                                    name: "play"
                                    color: "white"
                                    font.pixelSize: Theme.px(16)
                                }
                            }
                            Rectangle {
                                anchors.right: parent.right
                                anchors.bottom: parent.bottom
                                anchors.margins: Theme.spaceSm
                                radius: Theme.px(3)
                                color: "#AA000000"
                                Text {
                                    text: model.duration || ""
                                    color: "white"
                                    font.pixelSize: Theme.fontXs
                                }
                            }
                        }

                        ColumnLayout {
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.top: parent.top
                            anchors.topMargin: Theme.px(132)
                            anchors.leftMargin: Theme.spaceSm
                            anchors.rightMargin: Theme.spaceSm
                            spacing: Theme.px(2)
                            Text {
                                Layout.fillWidth: true
                                text: model.title || ""
                                color: Theme.text
                                font.pixelSize: Theme.fontSm
                                font.bold: true
                                wrapMode: Text.WordWrap
                                maximumLineCount: 2
                                elide: Text.ElideRight
                            }
                            Text {
                                Layout.fillWidth: true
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
