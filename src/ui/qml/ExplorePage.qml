import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15

// CGTN Explorer: prominent search field + "Les plus lus" ranked list.
Item {
    id: page

    readonly property var hotWords: ["climat", "économie", "culture", "train", "français", "éducation"]

    Timer {
        id: searchTimer
        interval: 200
        onTriggered: Content.search(field.text.trim())
    }

    function openArticleAt(index) {
        if (Content.articles.count > 0)
            win.openArticle(Content.articles.get(index))
    }

    Flickable {
        anchors.fill: parent
        contentHeight: column.implicitHeight + Theme.spaceLg
        clip: true

        Column {
            id: column
            y: Theme.spaceMd
            anchors.left: parent.left
            anchors.right: parent.right
            spacing: Theme.spaceMd

            // Search field (CGTN explorer style)
            Rectangle {
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.margins: Theme.spaceMd
                height: Theme.px(46)
                radius: Theme.px(23)
                color: Theme.cardAlt

                TextField {
                    id: field
                    anchors.fill: parent
                    anchors.leftMargin: Theme.spaceLg
                    anchors.rightMargin: Theme.px(56)
                    placeholderText: "Rechercher"
                    placeholderTextColor: Theme.faintText
                    color: Theme.text
                    font.pixelSize: Theme.fontMd
                    background: Item {}
                    onTextChanged: {
                        win.searchText = text
                        if (text.trim().length === 0) {
                            searchTimer.stop()
                            Content.search("")
                        } else {
                            searchTimer.restart()
                        }
                    }
                }
                Icon {
                    anchors.right: parent.right
                    anchors.rightMargin: Theme.spaceLg
                    anchors.verticalCenter: parent.verticalCenter
                    name: "search"
                    color: Theme.text
                    size: Theme.px(20)
                }
            }

            // Hot words
            Flow {
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.leftMargin: Theme.spaceMd
                anchors.rightMargin: Theme.spaceMd
                spacing: Theme.spaceSm
                visible: win.searchText.length === 0 && Content.searchResults.count === 0

                Repeater {
                    model: page.hotWords
                    delegate: Rectangle {
                        width: hotText.implicitWidth + Theme.px(28)
                        height: Theme.px(34)
                        radius: Theme.px(17)
                        color: Theme.cardAlt
                        Text {
                            id: hotText
                            anchors.centerIn: parent
                            text: modelData
                            color: Theme.subText
                            font.pixelSize: Theme.fontSm
                        }
                        MouseArea { anchors.fill: parent; onClicked: win.applySearch(modelData) }
                    }
                }
            }

            // Search results (when searching)
            Repeater {
                model: Content.searchResults
                delegate: Item {
                    anchors.left: parent.left
                    anchors.right: parent.right
                    height: Theme.px(76)

                    ColumnLayout {
                        anchors.fill: parent
                        anchors.leftMargin: Theme.spaceMd
                        anchors.rightMargin: Theme.spaceMd
                        spacing: Theme.px(4)
                        Text {
                            Layout.fillWidth: true
                            text: model.title || ""
                            color: Theme.text
                            font.pixelSize: Theme.fontMd
                            font.bold: true
                            elide: Text.ElideRight
                        }
                        Text {
                            Layout.fillWidth: true
                            text: (model.category || "") + "  ·  " + (model.time || "")
                            color: Theme.faintText
                            font.pixelSize: Theme.fontXs
                        }
                    }
                    Rectangle {
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.bottom: parent.bottom
                        anchors.leftMargin: Theme.spaceMd
                        anchors.rightMargin: Theme.spaceMd
                        height: 1
                        color: Theme.line
                    }
                    MouseArea { anchors.fill: parent; onClicked: win.openArticle(model) }
                }
            }

            // "Les plus lus" ranked card (default state)
            Rectangle {
                visible: win.searchText.length === 0 && Content.searchResults.count === 0
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.margins: Theme.spaceMd
                height: plusLus.implicitHeight + 2 * Theme.spaceMd
                radius: Theme.radiusLg
                color: Theme.card
                border.width: 1
                border.color: Theme.line

                Column {
                    id: plusLus
                    anchors.fill: parent
                    anchors.margins: Theme.spaceMd
                    spacing: Theme.spaceSm

                    Text {
                        text: "Les plus lus"
                        color: Theme.link
                        font.pixelSize: Theme.fontLg
                        font.bold: true
                    }

                    Repeater {
                        model: Math.min(5, Content.articles.count)
                        delegate: Item {
                            anchors.left: parent.left
                            anchors.right: parent.right
                            height: Theme.px(40)

                            Row {
                                anchors.fill: parent
                                spacing: Theme.spaceSm

                                Text {
                                    width: Theme.px(22)
                                    text: "\uD83D\uDD25"
                                    font.pixelSize: Theme.px(16)
                                    anchors.verticalCenter: parent.verticalCenter
                                }
                                Text {
                                    width: parent.width - Theme.px(22) - Theme.spaceSm
                                    text: Content.articles.count > index ? Content.articles.get(index).title : ""
                                    color: Theme.text
                                    font.pixelSize: Theme.fontMd
                                    font.bold: index === 0
                                    elide: Text.ElideRight
                                    anchors.verticalCenter: parent.verticalCenter
                                }
                            }
                            MouseArea {
                                anchors.fill: parent
                                onClicked: page.openArticleAt(index)
                            }
                        }
                    }
                }
            }

            Text {
                anchors.left: parent.left
                anchors.leftMargin: Theme.spaceMd
                text: "没有找到相关内容"
                color: Theme.faintText
                font.pixelSize: Theme.fontSm
                visible: win.searchText.length > 0 && Content.searchResults.count === 0
            }
        }
    }
}
