import QtQuick 2.15
import QtQuick.Layouts 1.15

Item {
    id: page
    signal playRequested(var video)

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
                text: "纪录片 · Documentary"
                color: Theme.text
                font.pixelSize: Theme.fontLg
                font.bold: true
            }

            Repeater {
                model: Content.videos
                delegate: Rectangle {
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.leftMargin: Theme.spaceMd
                    anchors.rightMargin: Theme.spaceMd
                    height: Theme.px(112)
                    radius: Theme.radiusMd
                    color: Theme.card
                    border.width: 1
                    border.color: Theme.line

                    RowLayout {
                        anchors.fill: parent
                        anchors.margins: Theme.spaceSm

                        Rectangle {
                            Layout.preferredWidth: Theme.px(128)
                            Layout.preferredHeight: Theme.px(88)
                            radius: Theme.radiusSm
                            gradient: Gradient {
                                orientation: Gradient.Horizontal
                                GradientStop { position: 0.0; color: Theme.accentSoft }
                                GradientStop { position: 1.0; color: Theme.cardAlt }
                            }
                            Text {
                                anchors.centerIn: parent
                                text: "DOC"
                                color: Theme.accent
                                font.pixelSize: Theme.fontLg
                                font.bold: true
                            }
                        }

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: Theme.px(2)
                            Text {
                                Layout.fillWidth: true
                                text: model.title || ""
                                color: Theme.text
                                font.pixelSize: Theme.fontMd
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

                        Glyph {
                            name: "play"
                            color: Theme.accent
                            MouseArea { anchors.fill: parent; onClicked: page.playRequested(model) }
                        }
                    }
                }
            }
        }
    }
}
