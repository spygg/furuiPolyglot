import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15

// 全屏搜索页：报头的搜索胶囊、手机端搜索图标都打开这里。
Item {
    id: page

    property string query: ""
    property var wordHits: []
    signal backRequested()

    readonly property var hotWords: ["climat", "économie", "culture", "train", "français", "éducation"]

    // 每敲一个字符就全量扫描新闻 + 词典会明显卡顿；200ms 防抖。
    Timer {
        id: searchTimer
        interval: 200
        onTriggered: page.runSearch()
    }

    function runSearch() {
        const q = page.query.trim()
        Content.search(q)
        page.wordHits = AppTranslate.searchDictionary(q, 5)
    }

    function focusField() {
        field.forceActiveFocus()
        field.cursorPosition = field.text.length
    }

    function openArticleAt(index) {
        if (Content.articles.count > 0)
            win.openArticle(Content.articles.get(index))
    }

    Rectangle {
        anchors.fill: parent
        color: Theme.bg
    }

    Rectangle {
        id: toolbar
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.right: parent.right
        height: Theme.titleBarHeight + win.headerInset
        color: Theme.surface

        Rectangle {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            height: 1
            color: Theme.line
        }

        RowLayout {
            anchors.top: parent.top
            anchors.topMargin: win.headerInset
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.leftMargin: Theme.spaceSm
            anchors.rightMargin: Theme.spaceMd
            height: Theme.titleBarHeight
            spacing: Theme.spaceSm

            Icon {
                Layout.preferredWidth: Theme.px(22)
                Layout.preferredHeight: Theme.px(22)
                name: "back"
                color: Theme.text
                MouseArea { anchors.fill: parent; onClicked: page.backRequested() }
            }

            Rectangle {
                Layout.fillWidth: true
                height: Theme.px(38)
                radius: Theme.px(19)
                color: Theme.cardAlt
                border.width: 1
                border.color: field.activeFocus ? Theme.accent : "transparent"

                Icon {
                    anchors.left: parent.left
                    anchors.leftMargin: Theme.px(12)
                    anchors.verticalCenter: parent.verticalCenter
                    name: "search"
                    color: Theme.faintText
                    implicitWidth: Theme.px(15)
                    implicitHeight: implicitWidth
                    weight: 2.0
                }

                TextField {
                    id: field
                    anchors.left: parent.left
                    anchors.leftMargin: Theme.px(36)
                    anchors.right: parent.right
                    anchors.rightMargin: Theme.px(10)
                    anchors.verticalCenter: parent.verticalCenter
                    text: page.query
                    placeholderText: "搜索" + Settings.languageName + "新闻 / 单词"
                    placeholderTextColor: Theme.faintText
                    color: Theme.text
                    font.pixelSize: Theme.fontMd
                    selectByMouse: true
                    background: Item {}
                    onTextChanged: {
                        page.query = text
                        win.searchText = text
                        if (text.trim().length === 0) {
                            searchTimer.stop()
                            page.runSearch()
                        } else {
                            searchTimer.restart()
                        }
                    }
                }
            }

            Text {
                text: "取消"
                color: Theme.link
                font.pixelSize: Theme.fontSm
                visible: page.query.length > 0
                MouseArea {
                    anchors.fill: parent
                    anchors.margins: -Theme.px(6)
                    // "取消"应该退出搜索页，而不是只清空输入框——原来只清空，
                    // 用户点完还以为没反应（键盘收起、页面还在）。
                    onClicked: {
                        field.text = ""
                        page.query = ""
                        page.backRequested()
                    }
                }
            }
        }
    }

    Flickable {
        anchors.top: toolbar.bottom
        anchors.bottom: parent.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        contentHeight: column.implicitHeight + Theme.spaceLg
        clip: true
        boundsBehavior: Flickable.StopAtBounds

        Column {
            id: column
            y: Theme.spaceMd
            anchors.left: parent.left
            anchors.right: parent.right
            spacing: Theme.spaceMd

            // 热门搜索
            Flow {
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.leftMargin: Theme.spaceMd
                anchors.rightMargin: Theme.spaceMd
                spacing: Theme.spaceSm
                visible: page.query.length === 0

                Repeater {
                    model: page.hotWords
                    delegate: Rectangle {
                        width: hotText.implicitWidth + Theme.px(26)
                        height: Theme.px(32)
                        radius: Theme.px(16)
                        color: hotMa.containsMouse ? Theme.cardAlt : Theme.hover
                        border.width: 1
                        border.color: Theme.line
                        Text {
                            id: hotText
                            anchors.centerIn: parent
                            text: modelData
                            color: Theme.subText
                            font.pixelSize: Theme.fontSm
                        }
                        MouseArea {
                            id: hotMa
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: { field.text = modelData; page.query = modelData }
                        }
                    }
                }
            }

            // 词典结果：搜索框承诺「新闻 / 单词」，这里补上本地词库联想。
            Column {
                visible: page.query.length > 0 && page.wordHits.length > 0
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.leftMargin: Theme.spaceMd
                anchors.rightMargin: Theme.spaceMd
                spacing: Theme.spaceSm

                Text {
                    text: "词典 · Dictionnaire"
                    color: Theme.link
                    font.pixelSize: Theme.fontSm
                    font.bold: true
                }

                Repeater {
                    model: page.wordHits
                    delegate: Rectangle {
                        width: parent.width
                        height: Theme.px(62)
                        radius: Theme.radiusMd
                        color: Theme.card
                        border.width: 1
                        border.color: Theme.line

                        RowLayout {
                            anchors.fill: parent
                            anchors.margins: Theme.px(10)
                            spacing: Theme.spaceSm

                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: Theme.px(2)
                                RowLayout {
                                    spacing: Theme.spaceSm
                                    Text {
                                        text: modelData.word
                                        color: Theme.text
                                        font.pixelSize: Theme.fontMd
                                        font.bold: true
                                    }
                                    Text {
                                        text: modelData.phonetic ? "[" + modelData.phonetic + "]" : ""
                                        color: Theme.accent
                                        font.pixelSize: Theme.fontXs
                                        visible: text.length > 0
                                    }
                                }
                                Text {
                                    Layout.fillWidth: true
                                    text: modelData.meaning || ""
                                    color: Theme.subText
                                    font.pixelSize: Theme.fontXs
                                    elide: Text.ElideRight
                                }
                            }

                            Icon {
                                name: "speaker"
                                color: speakerMa.containsMouse ? Theme.accent : Theme.faintText
                                implicitWidth: Theme.px(16)
                                implicitHeight: implicitWidth
                                MouseArea {
                                    id: speakerMa
                                    anchors.fill: parent
                                    anchors.margins: -Theme.px(6)
                                    hoverEnabled: true
                                    onClicked: Speech.speak(modelData.word)
                                }
                            }
                            Icon {
                                name: "plus"
                                color: addMa.containsMouse ? Theme.accent : Theme.faintText
                                implicitWidth: Theme.px(16)
                                implicitHeight: implicitWidth
                                MouseArea {
                                    id: addMa
                                    anchors.fill: parent
                                    anchors.margins: -Theme.px(6)
                                    hoverEnabled: true
                                    onClicked: AppTranslate.addWord(modelData)
                                }
                            }
                        }
                    }
                }
            }

            // 搜索结果
            Repeater {
                model: page.query.length > 0 ? Content.searchResults : 0
                delegate: Rectangle {
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.leftMargin: Theme.spaceMd
                    anchors.rightMargin: Theme.spaceMd
                    height: Theme.px(88)
                    radius: Theme.radiusMd
                    color: rowMa.containsMouse ? Theme.hover : "transparent"

                    RowLayout {
                        anchors.fill: parent
                        anchors.margins: Theme.spaceSm
                        spacing: Theme.spaceMd

                        RoundedImage {
                            Layout.preferredWidth: Theme.px(104)
                            Layout.preferredHeight: Theme.px(64)
                            source: model.image || ""
                        }

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: Theme.px(4)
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
                                text: (model.category || "") + "  ·  " + (model.source || "")
                                color: Theme.faintText
                                font.pixelSize: Theme.fontXs
                            }
                        }

                        Icon {
                            Layout.preferredWidth: Theme.px(14)
                            Layout.preferredHeight: Theme.px(14)
                            name: "right"
                            color: Theme.faintText
                        }
                    }

                    MouseArea {
                        id: rowMa
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: {
                            win.openArticle(model)
                            page.backRequested()
                        }
                    }
                }
            }

            // 空状态 / 热门文章
            Text {
                anchors.left: parent.left
                anchors.leftMargin: Theme.spaceMd
                visible: page.query.length > 0 && Content.searchResults.count === 0
                         && page.wordHits.length === 0
                text: "没有找到「" + page.query + "」相关内容"
                color: Theme.faintText
                font.pixelSize: Theme.fontSm
            }

            Rectangle {
                visible: page.query.length === 0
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
                        text: "Les plus lus · 热门阅读"
                        color: Theme.link
                        font.pixelSize: Theme.fontLg
                        font.bold: true
                    }

                    Repeater {
                        model: Math.min(6, Content.articles.count)
                        delegate: Item {
                            anchors.left: parent.left
                            anchors.right: parent.right
                            height: Theme.px(42)

                            Text {
                                anchors.left: parent.left
                                anchors.verticalCenter: parent.verticalCenter
                                width: Theme.px(24)
                                text: (index + 1) < 10 ? "0" + (index + 1) : "" + (index + 1)
                                color: index < 3 ? Theme.gold : Theme.faintText
                                font.pixelSize: Theme.fontSm
                                font.bold: index < 3
                            }
                            Text {
                                anchors.left: parent.left
                                anchors.leftMargin: Theme.px(26)
                                anchors.right: parent.right
                                anchors.verticalCenter: parent.verticalCenter
                                text: Content.articles.count > index ? Content.articles.get(index).title : ""
                                color: Theme.text
                                font.pixelSize: Theme.fontMd
                                font.bold: index === 0
                                elide: Text.ElideRight
                            }
                            MouseArea {
                                anchors.fill: parent
                                onClicked: {
                                    page.openArticleAt(index)
                                    page.backRequested()
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}
