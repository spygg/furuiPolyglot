import QtQuick 2.15
import QtQuick.Layouts 1.15

Item {
    id: page
    signal backRequested()

    Rectangle {
        id: toolbar
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.right: parent.right
        height: Theme.titleBarHeight
        color: Theme.surface
        border.width: 1
        border.color: Theme.line

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: Theme.spaceSm
            anchors.rightMargin: Theme.spaceMd
            Glyph {
                name: "back"
                color: Theme.text
                font.pixelSize: Theme.px(26)
                MouseArea { anchors.fill: parent; onClicked: page.backRequested() }
            }
            Text {
                Layout.fillWidth: true
                text: "我的学习"
                color: Theme.text
                font.pixelSize: Theme.fontLg
                font.bold: true
            }
        }
    }

    Flickable {
        anchors.top: toolbar.bottom
        anchors.bottom: parent.bottom
        anchors.left: parent.left
        anchors.right: parent.right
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
                text: "我的生词本"
                color: Theme.text
                font.pixelSize: Theme.fontXl
                font.bold: true
            }

            Rectangle {
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.margins: Theme.spaceMd
                height: Theme.px(88)
                radius: Theme.radiusMd
                color: Theme.accentSoft

                RowLayout {
                    anchors.fill: parent
                    anchors.margins: Theme.spaceMd
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: Theme.px(2)
                        Text {
                            text: String(AppTranslate.vocabulary.count)
                            color: Theme.accent
                            font.pixelSize: Theme.px(30)
                            font.bold: true
                        }
                        Text {
                            text: "个已收藏单词"
                            color: Theme.subText
                            font.pixelSize: Theme.fontXs
                        }
                    }
                    Text {
                        text: "阅读文章时点按单词 → 加入生词本"
                        color: Theme.subText
                        font.pixelSize: Theme.fontSm
                        wrapMode: Text.WordWrap
                        Layout.maximumWidth: Theme.px(320)
                    }
                }
            }

            Text {
                anchors.left: parent.left
                anchors.leftMargin: Theme.spaceMd
                text: "学习建议"
                color: Theme.text
                font.pixelSize: Theme.fontLg
                font.bold: true
            }

            Rectangle {
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.margins: Theme.spaceMd
                height: Theme.px(110)
                radius: Theme.radiusMd
                color: Theme.card
                border.width: 1
                border.color: Theme.line

                Text {
                    anchors.fill: parent
                    anchors.margins: Theme.spaceMd
                    text: "1. 在新闻中点词查词、逐句翻译\n2. 收听 CGTN Radio Français 练听力\n3. 把生词保存到本地，随时复习"
                    color: Theme.subText
                    font.pixelSize: Theme.fontSm
                    lineHeight: 1.7
                    wrapMode: Text.WordWrap
                }
            }

            Text {
                anchors.left: parent.left
                anchors.leftMargin: Theme.spaceMd
                text: "已收藏"
                color: Theme.text
                font.pixelSize: Theme.fontLg
                font.bold: true
            }

            Repeater {
                model: AppTranslate.vocabulary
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
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: Theme.px(2)
                            RowLayout {
                                Layout.fillWidth: true
                                Text {
                                    text: model.word || ""
                                    color: Theme.text
                                    font.pixelSize: Theme.fontMd
                                    font.bold: true
                                }
                                Text {
                                    text: Settings.showPhonetic ? ("[" + (model.phonetic || "") + "]") : ""
                                    color: Theme.accent
                                    font.pixelSize: Theme.fontXs
                                    visible: text.length > 2
                                }
                            }
                            Text {
                                Layout.fillWidth: true
                                text: model.meaning || ""
                                color: Theme.subText
                                font.pixelSize: Theme.fontXs
                                wrapMode: Text.WordWrap
                                maximumLineCount: 2
                                elide: Text.ElideRight
                            }
                        }
                        Glyph {
                            name: "trash"
                            color: Theme.faintText
                            font.pixelSize: Theme.px(15)
                            MouseArea {
                                anchors.fill: parent
                                onClicked: AppTranslate.removeWord(model.word || "")
                            }
                        }
                    }
                }
            }

            Text {
                anchors.left: parent.left
                anchors.leftMargin: Theme.spaceMd
                visible: AppTranslate.vocabulary.count === 0
                text: "还没有生词，去首页读一篇法语新闻吧"
                color: Theme.faintText
                font.pixelSize: Theme.fontSm
            }
        }
    }
}
