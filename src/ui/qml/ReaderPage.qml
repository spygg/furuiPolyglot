import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15

// 双语阅读器：段落对照、点词查义、朗读、字号调节、进度记忆。
Item {
    id: page

    property var reading: ({})
    property string plainText: ""
    property bool showZh: true
    property real bodyScale: 1.0
    property int nextIndex: -1
    property int levelIndex: 0
    property int wordSeq: 2000
    property bool restoring: false
    property real pendingPct: 0
    // 让「已读完」等状态随阅读进度刷新
    readonly property var progressMap: Settings.readingProgressAll

    signal backRequested()
    signal nextRequested()

    function isWordChar(ch) {
        const code = ch.charCodeAt(0)
        return (code >= 48 && code <= 57)
            || (code >= 65 && code <= 90)
            || (code >= 97 && code <= 122)
            || (code >= 192 && code <= 255)
            || code === 338 || code === 339
            || ch === "'" || ch === "\u2019" || ch === "-"
    }

    function wordAt(text, pos) {
        if (pos < 0 || pos > text.length)
            return ""
        let start = pos
        let end = pos
        if (pos < text.length && isWordChar(text.charAt(pos))) {
            while (start > 0 && isWordChar(text.charAt(start - 1)))
                --start
            while (end < text.length && isWordChar(text.charAt(end)))
                ++end
        } else {
            while (start > 0 && isWordChar(text.charAt(start - 1)))
                --start
            if (start === pos) {
                while (end < text.length && !isWordChar(text.charAt(end)))
                    ++end
                start = end
                while (end < text.length && isWordChar(text.charAt(end)))
                    ++end
            }
        }
        return text.slice(start, end).replace(/^['\u2019-]+|['\u2019-]+$/g, "")
    }

    function loadReading(item) {
        if (!item || !item.id)
            return
        page.reading = item
        page.showZh = true
        paragraphModel.clear()
        const paragraphs = item.paragraphs || []
        let plain = ""
        for (let i = 0; i < paragraphs.length; ++i) {
            paragraphModel.append({
                "fr": paragraphs[i].fr || "",
                "zh": paragraphs[i].zh || ""
            })
            plain += (plain.length > 0 ? "\n" : "") + (paragraphs[i].fr || "")
        }
        page.plainText = plain
        Settings.lastReadingId = item.id
        // 找到下一篇
        page.nextIndex = -1
        for (let i = 0; i < Content.readings.count; ++i) {
            if (Content.readings.get(i).id === item.id && i + 1 < Content.readings.count) {
                page.nextIndex = i + 1
                break
            }
        }
        // 进度恢复到上次位置（等一帧布局完成后再定位）
        page.pendingPct = Settings.readingProgress(item.id)
        page.restoring = true
        restoreTimer.restart()
    }

    function applyRestore() {
        const max = Math.max(0, scroll.contentHeight - scroll.height)
        scroll.contentY = Math.max(0, Math.min(max, page.pendingPct / 100 * max))
    }

    function saveProgress(force) {
        if (page.restoring || !page.reading.id)
            return
        const max = Math.max(1, scroll.contentHeight - scroll.height)
        let pct = Math.round(Math.max(0, Math.min(1, scroll.contentY / max)) * 100)
        if (scroll.contentY + scroll.height > scroll.contentHeight - Theme.px(120))
            pct = 100
        const old = Settings.readingProgress(page.reading.id)
        if (force || Math.abs(pct - old) >= 2 || (pct === 100 && old !== 100))
            Settings.setReadingProgress(page.reading.id, pct)
    }

    ListModel { id: paragraphModel }

    Rectangle {
        anchors.fill: parent
        color: Theme.bg
    }

    // ---------------------------------------------------------------- toolbar
    Rectangle {
        id: toolbar
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.right: parent.right
        height: Theme.titleBarHeight + win.topInset
        color: Theme.surface
        z: 3

        Rectangle {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            height: 1
            color: Theme.line
        }

        RowLayout {
            anchors.top: parent.top
            anchors.topMargin: win.topInset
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
                MouseArea {
                    anchors.fill: parent
                    onClicked: { page.saveProgress(true); page.backRequested() }
                }
            }

            Text {
                Layout.fillWidth: true
                text: page.reading.title || "阅读"
                color: Theme.text
                font.pixelSize: Theme.fontMd
                font.bold: true
                elide: Text.ElideRight
            }

            // 朗读全文
            Rectangle {
                Layout.preferredWidth: Theme.px(34)
                Layout.preferredHeight: Theme.px(30)
                radius: Theme.radiusSm
                color: Speech.speaking ? Theme.accentSoft : "transparent"
                Icon {
                    anchors.centerIn: parent
                    name: "speaker"
                    color: Speech.speaking ? Theme.accent : Theme.subText
                    implicitWidth: Theme.px(17)
                    implicitHeight: implicitWidth
                }
                MouseArea {
                    anchors.fill: parent
                    onClicked: {
                        if (Speech.speaking)
                            Speech.stop()
                        else
                            Speech.speak(page.reading.plainText || "")
                    }
                }
            }

            // 双语 / 原文
            Rectangle {
                Layout.preferredWidth: Theme.px(52)
                Layout.preferredHeight: Theme.px(30)
                radius: Theme.radiusSm
                color: page.showZh ? Theme.goldSoft : Theme.cardAlt
                Text {
                    anchors.centerIn: parent
                    text: page.showZh ? "双语" : "原文"
                    color: page.showZh ? Theme.gold : Theme.subText
                    font.pixelSize: Theme.fontXs
                    font.bold: page.showZh
                }
                MouseArea {
                    anchors.fill: parent
                    onClicked: page.showZh = !page.showZh
                }
            }

            // 字号
            Row {
                spacing: Theme.px(2)
                Rectangle {
                    width: Theme.px(28); height: Theme.px(30); radius: Theme.radiusSm
                    color: minusMa.containsMouse ? Theme.cardAlt : "transparent"
                    Text { anchors.centerIn: parent; text: "A-"; color: Theme.subText; font.pixelSize: Theme.fontXs }
                    MouseArea {
                        id: minusMa
                        anchors.fill: parent
                        hoverEnabled: true
                        onClicked: page.bodyScale = Math.max(0.85, page.bodyScale - 0.1)
                    }
                }
                Rectangle {
                    width: Theme.px(28); height: Theme.px(30); radius: Theme.radiusSm
                    color: plusMa.containsMouse ? Theme.cardAlt : "transparent"
                    Text { anchors.centerIn: parent; text: "A+"; color: Theme.subText; font.pixelSize: Theme.fontXs }
                    MouseArea {
                        id: plusMa
                        anchors.fill: parent
                        hoverEnabled: true
                        onClicked: page.bodyScale = Math.min(1.5, page.bodyScale + 0.1)
                    }
                }
            }
        }
    }

    // ---------------------------------------------------------------- article
    Flickable {
        id: scroll
        anchors.top: toolbar.bottom
        anchors.bottom: bottomBar.top
        anchors.left: parent.left
        anchors.right: parent.right
        contentHeight: bodyColumn.implicitHeight + Theme.spaceLg * 2
        clip: true
        flickableDirection: Flickable.VerticalFlick
        boundsBehavior: Flickable.StopAtBounds

        onMovementEnded: saveTimer.restart()
        onContentYChanged: if (!page.restoring) saveTimer.restart()

        Timer {
            id: saveTimer
            interval: 900
            onTriggered: page.saveProgress(false)
        }

        Timer {
            id: restoreTimer
            interval: 260
            onTriggered: {
                page.applyRestore()
                releaseRestoreTimer.restart()
            }
        }

        Timer {
            id: releaseRestoreTimer
            interval: 180
            onTriggered: page.restoring = false
        }

        Column {
            id: bodyColumn
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.margins: Theme.spaceLg
            spacing: Theme.spaceMd

            // 标题区
            Column {
                width: parent.width
                spacing: Theme.px(8)

                Row {
                    spacing: Theme.spaceSm
                    Rectangle {
                        width: Theme.px(42)
                        height: Theme.px(21)
                        radius: Theme.px(5)
                        color: Theme.levelColor(page.reading.level)
                        Text {
                            anchors.centerIn: parent
                            text: page.reading.level || ""
                            color: "white"
                            font.pixelSize: Theme.px(11)
                            font.bold: true
                        }
                    }
                    Text {
                        anchors.verticalCenter: parent.verticalCenter
                        text: (page.reading.category || "") + "  ·  " + (page.reading.minutes || 3) + " min"
                        color: Theme.faintText
                        font.pixelSize: Theme.fontXs
                    }
                }

                Text {
                    width: parent.width
                    text: page.reading.title || ""
                    color: Theme.text
                    font.pixelSize: Theme.px(27)
                    font.bold: true
                    wrapMode: Text.WordWrap
                    lineHeight: 1.15
                }

                Text {
                    width: parent.width
                    text: page.reading.subtitle || ""
                    color: Theme.subText
                    font.pixelSize: Theme.fontMd
                    wrapMode: Text.WordWrap
                }

                Text {
                    width: parent.width
                    text: "点按单词查释义，左侧喇叭可朗读整段"
                    color: Theme.faintText
                    font.pixelSize: Theme.fontXs
                    font.italic: true
                }

                Rectangle {
                    width: parent.width
                    height: 1
                    color: Theme.line
                }
            }

            // 段落
            Repeater {
                model: paragraphModel
                delegate: Rectangle {
                    id: card
                    width: bodyColumn.width
                    height: cardColumn.implicitHeight + Theme.spaceLg
                    radius: Theme.radiusLg
                    color: Theme.card
                    border.width: 1
                    border.color: Theme.line

                    Column {
                        id: cardColumn
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.margins: Theme.spaceMd
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: Theme.px(10)

                        TextEdit {
                            id: frText
                            // 右侧给「朗读本段」按钮留位，避免长句被按钮压住
                            width: parent.width - Theme.px(34)
                            text: model.fr
                            readOnly: true
                            wrapMode: TextEdit.Wrap
                            color: Theme.text
                            font.pixelSize: Theme.font(17) * page.bodyScale
                            selectByMouse: false
                            selectionColor: Theme.accentSoft
                            selectedTextColor: Theme.text
                            height: contentHeight

                            MouseArea {
                                anchors.fill: parent
                                cursorShape: Qt.IBeamCursor
                                onClicked: {
                                    const pos = frText.positionAt(mouse.x, mouse.y)
                                    const word = page.wordAt(frText.text, pos)
                                    if (word.length === 0)
                                        return
                                    const p = frText.mapToItem(page, mouse.x, mouse.y)
                                    page.wordSeq = page.wordSeq + 1
                                    wordPopup.show(word, p.x, p.y + frText.font.pixelSize + Theme.px(6),
                                                   page.wordSeq)
                                }
                            }
                        }

                        Rectangle {
                            width: parent.width
                            height: 1
                            color: Theme.line
                            visible: page.showZh && (model.zh || "").length > 0
                        }

                        Text {
                            width: parent.width
                            visible: page.showZh && text.length > 0
                            text: model.zh || ""
                            color: Theme.subText
                            font.pixelSize: Theme.font(14) * page.bodyScale
                            lineHeight: 1.4
                            wrapMode: Text.WordWrap
                        }
                    }

                    // 朗读本段
                    Rectangle {
                        anchors.right: parent.right
                        anchors.top: parent.top
                        anchors.margins: Theme.px(10)
                        width: Theme.px(28)
                        height: Theme.px(28)
                        radius: Theme.px(14)
                        color: paraMa.containsMouse ? Theme.accentSoft : "transparent"
                        Icon {
                            anchors.centerIn: parent
                            name: "speaker"
                            color: paraMa.containsMouse ? Theme.accent : Theme.faintText
                            implicitWidth: Theme.px(14)
                            implicitHeight: implicitWidth
                        }
                        MouseArea {
                            id: paraMa
                            anchors.fill: parent
                            hoverEnabled: true
                            onClicked: Speech.speak(model.fr)
                        }
                    }
                }
            }

            // 生词提示
            Rectangle {
                width: parent.width
                height: vocabColumn.implicitHeight + Theme.spaceLg
                radius: Theme.radiusLg
                color: Theme.accentSoft
                visible: (page.reading.vocab || []).length > 0

                Column {
                    id: vocabColumn
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.margins: Theme.spaceMd
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: Theme.px(8)

                    Text {
                        text: "本课重点词汇"
                        color: Theme.accent
                        font.pixelSize: Theme.fontSm
                        font.bold: true
                    }

                    Flow {
                        width: parent.width
                        spacing: Theme.px(8)

                        Repeater {
                            model: page.reading.vocab || []
                            delegate: Rectangle {
                                width: wordText.implicitWidth + Theme.px(20)
                                height: Theme.px(38)
                                radius: Theme.px(19)
                                color: Theme.card

                                Row {
                                    anchors.centerIn: parent
                                    spacing: Theme.px(6)
                                    Text {
                                        id: wordText
                                        anchors.verticalCenter: parent.verticalCenter
                                        text: modelData.w || ""
                                        color: Theme.text
                                        font.pixelSize: Theme.fontSm
                                        font.bold: true
                                    }
                                    Text {
                                        anchors.verticalCenter: parent.verticalCenter
                                        text: modelData.m || ""
                                        color: Theme.faintText
                                        font.pixelSize: Theme.fontXs
                                    }
                                }

                                MouseArea {
                                    anchors.fill: parent
                                    onClicked: {
                                        const p = wordText.mapToItem(page, 0, wordText.height)
                                        wordPopup.show(modelData.w, p.x, p.y, page.wordSeq + 1)
                                        page.wordSeq = page.wordSeq + 1
                                    }
                                }
                            }
                        }
                    }
                }
            }

            // 下一篇
            Rectangle {
                width: parent.width
                height: Theme.px(52)
                radius: Theme.radiusMd
                color: nextMa.containsMouse ? Theme.cardAlt : Theme.card
                border.width: 1
                border.color: Theme.line
                visible: page.nextIndex >= 0

                Row {
                    anchors.centerIn: parent
                    spacing: Theme.px(8)
                    Text {
                        anchors.verticalCenter: parent.verticalCenter
                        text: "下一篇：" + (page.nextIndex >= 0
                                          ? Content.readings.get(page.nextIndex).title : "")
                        color: Theme.text
                        font.pixelSize: Theme.fontSm
                        elide: Text.ElideRight
                        width: Math.min(implicitWidth, bodyColumn.width - Theme.px(120))
                    }
                    Icon {
                        anchors.verticalCenter: parent.verticalCenter
                        name: "right"
                        color: Theme.faintText
                        implicitWidth: Theme.px(13)
                        implicitHeight: implicitWidth
                    }
                }
                MouseArea {
                    id: nextMa
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: {
                        page.saveProgress(true)
                        page.nextRequested()
                    }
                }
            }
        }
    }

    // ---------------------------------------------------------------- bottom
    Rectangle {
        id: bottomBar
        anchors.bottom: parent.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        height: Theme.px(56) + win.bottomInset
        color: Theme.surface
        border.width: 1
        border.color: Theme.line

        RowLayout {
            anchors.top: parent.top
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.leftMargin: Theme.spaceMd
            anchors.rightMargin: Theme.spaceMd
            height: Theme.px(56)
            spacing: Theme.spaceSm

            Text {
                text: "阅读进度"
                color: Theme.faintText
                font.pixelSize: Theme.fontXs
            }

            Rectangle {
                Layout.fillWidth: true
                height: Theme.px(4)
                radius: Theme.px(2)
                color: Theme.cardAlt

                Rectangle {
                    width: parent.width * Math.min(1, Math.max(0,
                        scroll.contentY / Math.max(1, scroll.contentHeight - scroll.height)))
                    height: parent.height
                    radius: parent.radius
                    color: Theme.gold
                }
            }

            Text {
                text: Math.round(Math.min(1, Math.max(0,
                      scroll.contentY / Math.max(1, scroll.contentHeight - scroll.height))) * 100) + "%"
                color: Theme.subText
                font.pixelSize: Theme.fontXs
            }

            Rectangle {
                Layout.preferredWidth: Theme.px(88)
                Layout.preferredHeight: Theme.px(32)
                radius: Theme.px(16)
                color: {
                    page.progressMap
                    return Settings.readingProgress(page.reading.id) >= 100 ? Theme.cardAlt : Theme.accent
                }
                Text {
                    anchors.centerIn: parent
                    text: {
                        page.progressMap
                        return Settings.readingProgress(page.reading.id) >= 100 ? "已读完" : "标记读完"
                    }
                    color: {
                        page.progressMap
                        return Settings.readingProgress(page.reading.id) >= 100 ? Theme.subText : "white"
                    }
                    font.pixelSize: Theme.fontXs
                }
                MouseArea {
                    anchors.fill: parent
                    onClicked: {
                        Settings.setReadingProgress(page.reading.id, 100)
                        page.backRequested()
                    }
                }
            }
        }
    }

    WordPopup {
        id: wordPopup
        parent: page
        width: Theme.px(320)
    }
}
