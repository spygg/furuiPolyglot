import QtQuick 2.15
import QtQuick.Layouts 1.15

Item {
    id: page
    signal playRequested(var channel)

    Flickable {
        anchors.fill: parent
        contentHeight: column.implicitHeight + Theme.spaceLg
        clip: true

        Column {
            id: column
            anchors.left: parent.left
            anchors.right: parent.right
            spacing: Theme.spaceMd

            Text {
                anchors.left: parent.left
                anchors.leftMargin: Theme.spaceMd
                text: "直播 · En direct"
                color: Theme.text
                font.pixelSize: Theme.fontLg
                font.bold: true
            }

            Repeater {
                model: Content.tvChannels
                delegate: Rectangle {
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.leftMargin: Theme.spaceMd
                    anchors.rightMargin: Theme.spaceMd
                    height: Theme.px(86)
                    radius: Theme.radiusMd
                    color: Theme.card
                    border.width: 1
                    border.color: Theme.line

                    RowLayout {
                        anchors.fill: parent
                        anchors.margins: Theme.spaceSm

                        Rectangle {
                            Layout.preferredWidth: Theme.px(58)
                            Layout.preferredHeight: Theme.px(58)
                            radius: Theme.radiusSm
                            color: Theme.accentSoft
                            Text {
                                anchors.centerIn: parent
                                text: (model.name || "").slice(0, 2)
                                color: Theme.accent
                                font.pixelSize: Theme.fontLg
                                font.bold: true
                            }
                        }

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: Theme.px(2)
                            RowLayout {
                                Layout.fillWidth: true
                                Text {
                                    text: model.name || ""
                                    color: Theme.text
                                    font.pixelSize: Theme.fontMd
                                    font.bold: true
                                }
                                Rectangle {
                                    Layout.preferredWidth: Theme.px(34)
                                    Layout.preferredHeight: Theme.px(16)
                                    radius: Theme.px(3)
                                    color: Theme.live
                                    Text {
                                        anchors.centerIn: parent
                                        text: "LIVE"
                                        color: "white"
                                        font.pixelSize: Theme.fontXs
                                        font.bold: true
                                    }
                                }
                            }
                            Text {
                                Layout.fillWidth: true
                                text: model.desc || ""
                                color: Theme.faintText
                                font.pixelSize: Theme.fontXs
                                elide: Text.ElideRight
                            }
                        }

                        Rectangle {
                            Layout.preferredWidth: Theme.px(34)
                            Layout.preferredHeight: Theme.px(34)
                            radius: Theme.px(17)
                            color: Theme.accent
                            Glyph {
                                anchors.centerIn: parent
                                name: "play"
                                color: "white"
                                font.pixelSize: Theme.px(14)
                            }
                            MouseArea { anchors.fill: parent; onClicked: page.playRequested(model) }
                        }
                    }
                }
            }
        }
    }
}
