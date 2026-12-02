import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15

Item {
    id: articlePage

    property var articleData: ({})
    property int wordSeq: 5000
    signal backRequested()

    ListModel {
        id: sentenceModel
    }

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

    // 点词查义：弹窗挂在文章页里，坐标是页面内坐标。
    function showWord(word, x, y) {
        if (!word || word.length === 0)
            return
        articlePage.wordSeq = articlePage.wordSeq + 1
        wordPopup.show(word, x, y, articlePage.wordSeq)
    }

    function reset() {        sentenceModel.clear()
        const lines = articleData.sentences || articleData.paragraphs || []
        const bundled = articleData.translations || []
        for (let i = 0; i < lines.length; ++i) {
            const translation = bundled[i] || ""
            sentenceModel.append({
                "text": lines[i],
                "translation": translation,
                "translated": translation !== ""
            })
        }
        if (Settings.autoTranslateSentences)
            translateAll()
    }

    function translateSentence(index, force) {
        if (index < 0 || index >= sentenceModel.count)
            return
        const item = sentenceModel.get(index)
        if (item.text && (force || !item.translated))
            AppTranslate.translateSentence(item.text, index + 1)
    }

    function translateAll() {
        for (let i = 0; i < sentenceModel.count; ++i)
            translateSentence(i, false)
    }

    // ------------------------------------------------------------------
    // 朗读（对齐官方 CGTN App 的文章收听：整篇播报 + 逐句点播）。
    // 官方 App 的 newsAudio 走 app-api.cgtn.com（需 App 签名，未公开），
    // 这里用系统 TTS 引擎离线合成：全文按句聚合成分块，首块 speak()、
    // 其余 enqueue() 追加进队列，绕开 Android 单次合成的字符上限。
    // ------------------------------------------------------------------
    readonly property bool hasContent: sentenceModel.count > 0

    function speakGuard() {
        if (!Speech.available) {
            AppTranslate.notify("本机没有可用的语音引擎，暂时无法朗读", "error")
            return false
        }
        if (!Speech.hasVoice) {
            AppTranslate.notify("本机没有" + Settings.languageName + "语音包，请在系统设置里安装", "error")
            return false
        }
        return true
    }

    function speakChunks(chunks) {
        for (let k = 0; k < chunks.length; ++k) {
            if (k === 0)
                Speech.speak(chunks[0])
            else
                Speech.enqueue(chunks[k])
        }
    }

    function speakSentence(index) {
        if (index < 0 || index >= sentenceModel.count)
            return
        if (!articlePage.speakGuard())
            return
        Speech.speak(sentenceModel.get(index).text)
    }

    function speakArticle() {
        if (Speech.speaking) {
            Speech.stop()
            return
        }
        if (!articlePage.speakGuard() || !articlePage.hasContent)
            return
        const lines = []
        const title = (articlePage.articleData.title || "").trim()
        if (title.length > 0)
            lines.push(title)
        for (let i = 0; i < sentenceModel.count; ++i)
            lines.push(sentenceModel.get(i).text)
        // 按句聚合，每块 ≤1500 字符，块间不拆句
        const chunks = []
        let cur = ""
        for (let i = 0; i < lines.length; ++i) {
            const line = lines[i].trim()
            if (line.length === 0)
                continue
            if (cur.length > 0 && cur.length + line.length + 1 > 1500) {
                chunks.push(cur)
                cur = line
            } else {
                cur = cur.length > 0 ? cur + " " + line : line
            }
        }
        if (cur.length > 0)
            chunks.push(cur)
        page.speakChunks(chunks)
    }

    // 首页接口只返回摘要；打开文章后后台补齐官方全文，逐句卡片随之刷新。
    Connections {
        target: Content
        function onArticleDetailReady(id, article) {
            if (!articlePage.articleData || articlePage.articleData.id !== id)
                return
            articlePage.articleData = article
            articlePage.reset()
        }
    }

    Connections {
        target: AppTranslate
        function onSentenceReady(requestId, source, translation, ok) {
            const index = requestId - 1
            if (index < 0 || index >= sentenceModel.count)
                return
            if (sentenceModel.get(index).text !== source)
                return
            sentenceModel.set(index, {
                "text": source,
                "translation": ok ? translation : "翻译失败，请检查网络",
                "translated": true
            })
        }
    }

    // Toolbar -----------------------------------------------------------
    Rectangle {
        id: toolbar
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.right: parent.right
        // Android 全面屏：状态栏高度由 Java 侧回传，工具栏自己让出这一条，
        // 否则「文章精读」和大标题会被状态栏盖住。
        height: Theme.titleBarHeight + win.topInset
        color: Theme.surface
        border.width: 1
        border.color: Theme.line
        z: 2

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
                name: "back"
                color: Theme.text
                size: Theme.px(26)
                MouseArea { anchors.fill: parent; onClicked: articlePage.backRequested() }
            }

            Text {
                Layout.fillWidth: true
                text: "文章精读"
                color: Theme.text
                font.pixelSize: Theme.fontLg
                font.bold: true
            }

            // 朗读全文：对齐官方 CGTN App 的文章收听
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
                    onClicked: articlePage.speakArticle()
                }
            }

            Rectangle {
                Layout.preferredWidth: Theme.px(96)
                Layout.preferredHeight: Theme.px(32)
                radius: Theme.radiusSm
                color: Theme.goldSoft
                Text {
                    anchors.centerIn: parent
                    text: "全文翻译"
                    color: Theme.gold
                    font.pixelSize: Theme.fontSm
                }
                MouseArea { anchors.fill: parent; onClicked: articlePage.translateAll() }
            }
        }
    }

    // Article body ------------------------------------------------------
    Flickable {
        anchors.top: toolbar.bottom
        anchors.bottom: parent.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        // 底部留出系统手势条/导航栏，长文最后一段不会被压住。
        contentHeight: bodyColumn.implicitHeight + Theme.spaceLg + win.bottomInset
        clip: true
        flickableDirection: Flickable.VerticalFlick
        boundsBehavior: Flickable.StopAtBounds

        Column {
            id: bodyColumn
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.margins: Theme.spaceLg
            spacing: Theme.spaceMd

            Text {
                anchors.left: parent.left
                anchors.right: parent.right
                text: (articleData.time || "").replace("T", " ") + "  ·  " + (articleData.source || "CGTN Français")
                color: Theme.faintText
                font.pixelSize: Theme.fontSm
            }

            Text {
                anchors.left: parent.left
                anchors.right: parent.right
                text: articleData.title || ""
                color: Theme.text
                font.pixelSize: Theme.px(26)
                font.bold: true
                wrapMode: Text.WordWrap
            }

            RowLayout {
                spacing: Theme.spaceSm
                Rectangle {
                    Layout.preferredWidth: (articleData.category || "").length * Theme.fontXs + Theme.px(18)
                    Layout.preferredHeight: Theme.px(20)
                    radius: Theme.px(10)
                    color: Theme.accentSoft
                    Text {
                        anchors.centerIn: parent
                        text: articleData.category || ""
                        color: Theme.accent
                        font.pixelSize: Theme.fontXs
                    }
                }
                Text {
                    text: "Lecture " + Math.max(1, (articleData.sentences || []).length / 6 | 0) + " min"
                    color: Theme.faintText
                    font.pixelSize: Theme.fontXs
                }
            }

            Text {
                anchors.left: parent.left
                anchors.right: parent.right
                text: "点按任意单词查看释义，点击「译」逐句对照翻译"
                color: Theme.subText
                font.pixelSize: Theme.fontXs
                font.italic: true
            }

            Rectangle {
                anchors.left: parent.left
                anchors.right: parent.right
                height: 1
                color: Theme.line
            }

            Repeater {
                model: sentenceModel
                delegate: Item {
                    anchors.left: parent.left
                    anchors.right: parent.right
                    height: sentenceColumn.implicitHeight + Theme.spaceMd

                    Rectangle {
                        anchors.fill: parent
                        anchors.bottomMargin: Theme.px(4)
                        radius: Theme.radiusMd
                        color: Theme.card
                        border.width: 1
                        border.color: Theme.line
                    }

                    Column {
                        id: sentenceColumn
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.margins: Theme.spaceSm
                        spacing: Theme.spaceSm

                        RowLayout {
                            width: parent.width
                            spacing: Theme.spaceSm

                            TextEdit {
                                id: sentenceText
                                Layout.fillWidth: true
                                text: model.text
                                readOnly: true
                                selectByMouse: true
                                selectByKeyboard: true
                                wrapMode: TextEdit.Wrap
                                color: Theme.text
                                font.pixelSize: Theme.font(16)
                                selectionColor: Theme.accentSoft
                                selectedTextColor: Theme.text

                                MouseArea {
                                    anchors.fill: parent
                                    onClicked: {
                                        const pos = sentenceText.positionAt(mouse.x, mouse.y)
                                        const word = articlePage.wordAt(sentenceText.text, pos)
                                        if (word.length > 0) {
                                            const p = sentenceText.mapToItem(articlePage, mouse.x, mouse.y)
                                            win.openWord(word, p.x, p.y + sentenceText.font.pixelSize + Theme.px(8))
                                        }
                                    }
                                }
                            }

                            // 朗读本句
                            Rectangle {
                                Layout.preferredWidth: Theme.px(30)
                                Layout.preferredHeight: Theme.px(30)
                                radius: Theme.radiusSm
                                color: sentenceSpeakMa.containsMouse ? Theme.accentSoft : "transparent"
                                Icon {
                                    anchors.centerIn: parent
                                    name: "speaker"
                                    color: sentenceSpeakMa.containsMouse ? Theme.accent : Theme.subText
                                    implicitWidth: Theme.px(14)
                                    implicitHeight: implicitWidth
                                }
                                MouseArea {
                                    id: sentenceSpeakMa
                                    anchors.fill: parent
                                    hoverEnabled: true
                                    onClicked: page.speakSentence(index)
                                }
                            }

                            Rectangle {
                                Layout.preferredWidth: Theme.px(30)
                                Layout.preferredHeight: Theme.px(30)
                                radius: Theme.radiusSm
                                color: model.translated ? Theme.cardAlt : Theme.accentSoft
                                Text {
                                    anchors.centerIn: parent
                                    text: "译"
                                    color: model.translated ? Theme.subText : Theme.accent
                                    font.pixelSize: Theme.fontSm
                                }
                                MouseArea {
                                    anchors.fill: parent
                                    onClicked: articlePage.translateSentence(index, true)
                                }
                            }
                        }

                        Text {
                            width: parent.width
                            text: model.translation || ""
                            color: Theme.accent
                            font.pixelSize: Theme.font(14)
                            wrapMode: Text.WordWrap
                            visible: text.length > 0
                        }
                    }
                }
            }
        }
    }

    WordPopup {
        id: wordPopup
        parent: articlePage
        width: Theme.px(320)
    }
}
