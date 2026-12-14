import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15

// 双语阅读器：段落对照、点词查义、朗读、字号调节、进度记忆。
Item {
    id: page

    property var reading: ({})
    // 还没拿到条目（或传来的条目是 null）时统一折成空对象：header/footer 里
    // 直接写 page.reading.xxx 会抛 TypeError: Cannot read property ... of null
    readonly property var book: page.reading || ({})
    property string plainText: ""
    property bool showZh: true
    property real bodyScale: 1.0
    property int nextIndex: -1
    property int levelIndex: 0
    property int wordSeq: 2000
    // 段落翻译用独立 requestId 段，避免和 ArticlePage 的逐句翻译串台
    property int paraSeqBase: 500000
    property bool restoring: false
    property real pendingPct: 0
    // 阅读位置锚点：段落下标 + 段内偏移。译文显示/逐段补译会改变段落像素高度，
    // 用「滚动百分比」定位会在再次进入时漂移；段落下标是稳定的进度基准。
    property int restoreIndex: -1
    property real restoreOffset: 0
    // 正在按锚点归位：这期间的 contentY 变化是我们自己造成的，不能当成用户滚动
    property bool aligning: false
    // ListView.indexAt/itemAtIndex 只能在组件完成后调用
    property bool ready: false
    Component.onCompleted: page.ready = true
    // 已发起过翻译请求的段落下标（ListView 回收重建时避免重复排队）
    property var translateQueued: []
    // 目录抽屉是否打开（名著/导入书的章节标题即 h=true 段落）
    property bool tocOpen: false
    // 让「已读完」等状态随阅读进度刷新
    readonly property var progressMap: Settings.readingProgressAll

    // 当前进度按段落计算：段落数不随译文显示/加载变化，进度不会因版面变高而回退。
    function pctAtIndex(idx) {
        if (paragraphModel.count === 0)
            return 0
        const total = Math.max(1, paragraphModel.count - 1)
        let p = idx / total * 100
        if (scroll.contentY + scroll.height > scroll.contentHeight - Theme.px(120))
            p = 100
        return Math.max(0, Math.min(100, p))
    }
    readonly property real currentPct: pctAtIndex(currentIndex())

    // 目录：tocModel 的每一项是章节标题段落下标 + 标题。
    // 当前章节 = 最后一个不晚于给定段落下标的目录项（-1 表示还没进正文）。
    function chapterAt(pos) {
        let cur = -1
        for (let i = 0; i < tocModel.count; ++i) {
            if (tocModel.get(i).para <= pos)
                cur = i
        }
        return cur
    }

    function openToc() {
        wordPopup.visible = false
        page.tocOpen = true
        const cur = page.chapterAt(page.restoreIndex >= 0 ? page.restoreIndex : page.currentIndex())
        // 打开时把当前章节滚到目录中间，长篇书不至于每次从第一章找起
        if (cur >= 0)
            Qt.callLater(function() { tocList.positionViewAtIndex(cur, ListView.Center) })
    }

    // 跳到某一章：把锚点设到章节开头并记进度，再交给恢复机制等布局稳定后精确归位。
    function jumpToChapter(index) {
        if (index < 0 || index >= paragraphModel.count)
            return
        page.tocOpen = false
        page.restoreIndex = index
        page.restoreOffset = 0
        // 开场恢复期内 saveProgress 会早退；跳转位置是明确的，先强制记一次
        page.restoring = false
        page.saveProgress(true)
        page.restoring = true
        scroll.positionViewAtIndex(index, ListView.Beginning)
        restoreTimer.restart()
    }

    signal backRequested()
    signal nextRequested()

    // 朗读入口：没有语音引擎/语音包时给个提示，否则按钮点了毫无反应，用户以为坏了。
    function speak(text) {
        const t = (text || "").trim()
        if (t.length === 0)
            return
        if (!Speech.available) {
            AppTranslate.notify("本机没有可用的语音引擎，暂时无法朗读", "error")
            return
        }
        if (!Speech.hasVoice) {
            AppTranslate.notify("本机没有" + Settings.languageName + "语音包，请在系统设置里安装", "error")
            return
        }
        Speech.speak(t)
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

    // 在线文章（UN 新闻）没有随包附带的中文，打开时逐段请求 B站翻译。
    // requestId = paraSeqBase + 段落序号；译文回来后按序号回填。
    function translateParagraph(index) {
        const item = paragraphModel.get(index)
        if (!item || !(item.fr || "").trim() || (item.zh || "").length > 0)
            return
        AppTranslate.translateSentence(item.fr, page.paraSeqBase + index)
    }

    function translateAllParagraphs() {
        if (!page.reading || !page.book.remote)
            return
        // 名著动辄上千段：一开书就全量请求会把翻译队列排满、白烧配额。
        // 长文本只在段落滚入视口时按需翻译（见 maybeTranslate）。
        if (paragraphModel.count > 40)
            return
        for (let i = 0; i < paragraphModel.count; ++i)
            page.translateParagraph(i)
    }

    // 段落滚入视口时按需翻译：书籍（remote 且没有随包中文）使用。
    // 已请求过的段记在 translateQueued 里，避免 ListView 回收重建时重复排队。
    function maybeTranslate(index) {
        if (!page.reading || !page.book.remote)
            return
        const item = paragraphModel.get(index)
        if (!item || item.h === true)
            return
        if (!(item.fr || "").trim() || (item.zh || "").length > 0)
            return
        if (page.translateQueued.indexOf(index) >= 0)
            return
        page.translateQueued.push(index)
        AppTranslate.translateSentence(item.fr, page.paraSeqBase + index)
    }

    Connections {
        target: AppTranslate
        function onSentenceReady(requestId, source, translation, ok) {
            if (requestId < page.paraSeqBase)
                return
            const index = requestId - page.paraSeqBase
            if (index < 0 || index >= paragraphModel.count)
                return
            if (paragraphModel.get(index).fr !== source)
                return
            paragraphModel.set(index, {
                "fr": source,
                "zh": ok ? translation : ""
            })
            // 翻译成功后把译文持久化到本地书 JSON（仅书籍），下次打开优先用本地译文、不再在线重翻
            if (ok && translation.length > 0
                    && page.book.book === true && (page.book.id || "").length > 0)
                Content.saveTranslation(page.book.id, source, translation)
        }
    }

    Connections {
        target: Content
        // 新闻全文抓回来了：只有当前正在读的就是这条才替换，避免串台。
        function onReadingBodyReady(readingId, paragraphs) {
            if (!page.book.id || page.book.id !== readingId)
                return
            page.applyBody(paragraphs)
        }
    }

    function loadReading(item) {
        if (!item || !item.id)
            return
        page.reading = item
        page.tocOpen = false
        // 记住双语/原文，不再每次进入都强制按"有译文"的版面恢复
        page.showZh = String(Settings.value("read/showZh", true)) !== "false"
        page.translateQueued = []
        paragraphModel.clear()
        tocModel.clear()
        const paragraphs = item.paragraphs || []
        let plain = ""
        for (let i = 0; i < paragraphs.length; ++i) {
            // 法语包沿用 fr 键；其它语种统一用 t（原文），这里两种都认
            const original = paragraphs[i].fr || paragraphs[i].t || ""
            paragraphModel.append({
                "fr": original,
                "zh": paragraphs[i].zh || "",
                // 名著里的章节标题：不当卡片、不翻译，只做加粗分隔
                "h": paragraphs[i].h === true
            })
            // 目录只收章节标题，段落下标与 paragraphModel 一一对应
            if (paragraphs[i].h === true)
                tocModel.append({ "para": i, "title": original })
            plain += (plain.length > 0 ? "\n" : "") + original
        }
        page.plainText = plain
        // UN 在线文章逐段补中文；本地短文已有对照，不触发翻译。
        page.translateAllParagraphs()
        Settings.lastReadingId = item.id
        // 新闻类条目 RSS 里只有导语：打开后再后台抓一次全文，抓到就替换段落
        // （读着的这一段位置保持不变），抓不到就继续用导语。
        if (item.remote === true && item.category === "新闻")
            Content.fetchReadingBody(item.id)
        // 找到下一篇
        page.nextIndex = -1
        for (let i = 0; i < Content.readings.count; ++i) {
            if (Content.readings.get(i).id === item.id && i + 1 < Content.readings.count) {
                page.nextIndex = i + 1
                break
            }
        }
        // 进度恢复到上次位置（等一帧布局完成后再定位）。
        // 百分比只用于旧数据兜底；优先按段落锚点恢复，避开译文带来的高度漂移。
        page.pendingPct = Settings.readingProgress(item.id)
        const anchor = String(Settings.value(page.anchorKey(), "") || "")
        const parts = anchor.split(":")
        page.restoreIndex = parts.length === 2 ? parseInt(parts[0], 10) : -1
        page.restoreOffset = parts.length === 2 ? (parseFloat(parts[1]) || 0) : 0
        if (!(page.restoreIndex >= 0 && page.restoreIndex < paragraphModel.count))
            page.restoreIndex = -1
        page.restoring = true
        restoreTimer.restart()
    }

    // 全文到达：换掉导语段落，但保留已经翻好的译名（按原文回填）和当前滚动位置。
    function applyBody(paragraphs) {
        if (!paragraphs || paragraphs.length < 2)
            return
        const oldZh = ({})
        for (let i = 0; i < paragraphModel.count; ++i) {
            const row = paragraphModel.get(i)
            if (row.zh)
                oldZh[row.fr] = row.zh
        }
        const keepY = scroll.contentY
        // 换模型会短暂把 contentY 钳到 0：这期间不能把中间状态记成阅读锚点
        page.aligning = true
        paragraphModel.clear()
        tocModel.clear()
        let plain = ""
        for (let i = 0; i < paragraphs.length; ++i) {
            const original = paragraphs[i].fr || paragraphs[i].t || ""
            if (!original)
                continue
            paragraphModel.append({
                "fr": original,
                "zh": oldZh[original] || paragraphs[i].zh || "",
                "h": false
            })
            plain += (plain.length > 0 ? "\n" : "") + original
        }
        page.plainText = plain
        page.translateQueued = []
        page.translateAllParagraphs()
        scroll.contentY = keepY
        page.aligning = false
        // 等 ListView 按新模型重建可视段落后再记锚点
        Qt.callLater(page.captureAnchor)
    }

    function anchorKey() {
        return "read/paraAnchor/" + (page.book.id || "")
    }

    // 当前视口里的第一条可见段落。indexAt 只有点落在段落实体内才返回下标，
    // 顶部页眉、段落间距都会落空；从视口上沿往下逐点探测，取第一个命中的段落。
    // x 用内容坐标 0（段落左边缘）：ListView 设了 leftMargin 时 contentX 是负的，
    // 拿 contentX 当 x 会落在段落外面，永远探测不到。
    function currentIndex() {
        if (!page.ready || paragraphModel.count === 0)
            return 0
        // 书首：视口里先是标题页眉，第一段就是 0，别再往下探测
        if (scroll.contentY <= 0)
            return 0
        const limit = Math.max(1, scroll.height / 2)
        for (let dy = 1; dy <= limit; dy += 16) {
            const idx = scroll.indexAt(0, scroll.contentY + dy)
            if (idx >= 0)
                return idx
        }
        const mid = scroll.indexAt(0, scroll.contentY + scroll.height / 2)
        return mid >= 0 ? mid : 0
    }

    // 段内偏移：法语正文始终排在卡片顶部，所以这个偏移不受译文增减影响。
    function currentOffset() {
        if (!page.ready)
            return 0
        const item = scroll.itemAtIndex(currentIndex())
        if (!item)
            return 0
        return Math.max(0, scroll.contentY - item.mapToItem(scroll.contentItem, 0, 0).y)
    }

    // 记下当前阅读锚点：段落下标 + 段内像素偏移。
    function captureAnchor() {
        if (!page.ready || paragraphModel.count === 0)
            return
        page.restoreIndex = page.currentIndex()
        page.restoreOffset = page.currentOffset()
    }

    // 译文补齐、字号/双语切换都会改变段落高度。上面的段落一变高，正在读的
    // 文字就被顶走；按锚点把该段落重新对回原来的位置，进度才不会跟着漂。
    function realignToAnchor() {
        if (!page.ready || page.restoreIndex < 0 || page.restoreIndex >= paragraphModel.count)
            return
        if (page.restoreIndex === 0 && page.restoreOffset <= 0) {
            // 书首：回到最顶，保留标题页眉，而不是把第一段顶到视口上沿
            if (scroll.contentY !== 0) {
                page.aligning = true
                scroll.contentY = 0
                page.aligning = false
            }
            return
        }
        const item = scroll.itemAtIndex(page.restoreIndex)
        const target = item
                ? item.mapToItem(scroll.contentItem, 0, 0).y + page.restoreOffset
                : -1
        if (target >= 0 && Math.abs(scroll.contentY - target) < 1)
            return
        page.aligning = true
        scroll.positionViewAtIndex(page.restoreIndex, ListView.Beginning)
        scroll.contentY = Math.max(0, scroll.contentY + page.restoreOffset)
        page.aligning = false
    }

    function applyRestore() {
        if (page.restoreIndex >= 0 && page.restoreIndex < paragraphModel.count) {
            page.realignToAnchor()
        } else {
            // 旧数据没有锚点：退回原来的百分比定位
            const max = Math.max(0, scroll.contentHeight - scroll.height)
            page.aligning = true
            scroll.contentY = Math.max(0, Math.min(max, page.pendingPct / 100 * max))
            page.aligning = false
            // 等 ListView 按新位置重建可视段落后再记锚点
            Qt.callLater(page.captureAnchor)
        }
    }

    function saveProgress(force) {
        if (page.restoring || !page.book.id)
            return
        // 以锚点为准：译文重排把视口顶走时，不能把漂移后的位置存成进度
        const idx = page.restoreIndex >= 0 ? page.restoreIndex : page.currentIndex()
        const off = page.restoreIndex >= 0 ? page.restoreOffset : page.currentOffset()
        const pct = Math.round(page.pctAtIndex(idx))
        const old = Settings.readingProgress(page.book.id)
        if (force || Math.abs(pct - old) >= 2 || (pct === 100 && old !== 100))
            Settings.setReadingProgress(page.book.id, pct)
        // 像素百分比会随译文显示漂移，另存段落锚点供下次精确恢复
        Settings.setValue(page.anchorKey(), idx + ":" + Math.round(off))
    }

    ListModel { id: paragraphModel }
    // 目录项：para = 章节标题段落下标，title = 章节标题
    ListModel { id: tocModel }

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
        height: Theme.titleBarHeight + win.headerInset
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
                MouseArea {
                    anchors.fill: parent
                    onClicked: { page.saveProgress(true); page.backRequested() }
                }
            }

            Text {
                Layout.fillWidth: true
                text: page.book.title || "阅读"
                color: Theme.text
                font.pixelSize: Theme.fontMd
                font.bold: true
                elide: Text.ElideRight
            }

            // 目录（带章节标题的书才有）：点开左侧目录抽屉，点章节跳转
            Rectangle {
                Layout.preferredWidth: Theme.px(34)
                Layout.preferredHeight: Theme.px(30)
                radius: Theme.radiusSm
                visible: tocModel.count > 0
                color: tocMa.containsMouse ? Theme.cardAlt : "transparent"
                Icon {
                    anchors.centerIn: parent
                    name: "toc"
                    color: Theme.subText
                    implicitWidth: Theme.px(17)
                    implicitHeight: implicitWidth
                }
                MouseArea {
                    id: tocMa
                    anchors.fill: parent
                    hoverEnabled: true
                    onClicked: page.openToc()
                }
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
                            page.speak(page.plainText || "")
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
                    onClicked: {
                        // 切换双语会改变段落高度：记下当前锚点，布局稳定后原地归位
                        page.captureAnchor()
                        page.showZh = !page.showZh
                        Settings.setValue("read/showZh", page.showZh)
                        page.restoring = true
                        restoreTimer.restart()
                    }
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
    // 虚拟化：名著段落数可达上千，原来用 Flickable + Repeater，每段一个 TextEdit，
    // 真机开一本 700 段的书要好几秒才布局完。改用 ListView 只实例化视口附近的段落。
    ListView {
        id: scroll
        anchors.top: toolbar.bottom
        anchors.bottom: bottomBar.top
        anchors.left: parent.left
        anchors.right: parent.right
        clip: true
        model: paragraphModel
        // 目录抽屉打开时挡住底层滚动/点击
        enabled: !page.tocOpen
        spacing: Theme.spaceMd
        topMargin: Theme.spaceLg
        bottomMargin: Theme.spaceLg
        leftMargin: Theme.spaceLg
        rightMargin: Theme.spaceLg
        // 上下各预留一屏，快速滑动时不至于白屏
        cacheBuffer: Theme.px(1600)
        boundsBehavior: Flickable.StopAtBounds
        flickableDirection: Flickable.VerticalFlick

        readonly property int bodyWidth: Math.max(0, width - leftMargin - rightMargin)

        onMovementEnded: {
            page.captureAnchor()
            saveTimer.restart()
        }
        // contentY 只会因用户滚动或我们自己归位而变化（译文重排不动 contentY）
        onContentYChanged: {
            // 恢复期间不能把中间布局状态记成锚点，否则会覆盖上次保存的进度
            if (!page.aligning && !page.restoring) {
                page.captureAnchor()
                saveTimer.restart()
            }
        }
        // 译文到达会改变段落高度：按锚点重新对齐，避免正在读的段落被顶走
        onContentHeightChanged: {
            if (page.book.book === true && !scroll.moving && !scroll.flicking)
                reflowTimer.restart()
        }
        // 用户一旦开始滑动（拖动/滚轮/惯性）就交还控制权，不再自动定位/阻止保存
        onMovementStarted: {
            page.restoring = false
            page.aligning = false
            settleTimer.stop()
            reflowTimer.stop()
        }

        Timer {
            id: saveTimer
            interval: 900
            onTriggered: page.saveProgress(false)
        }

        // 高度变化去抖：一屏里往往同时补好几段译文，合并成一次归位
        Timer {
            id: reflowTimer
            interval: 100
            onTriggered: page.applyRestore()
        }

        Timer {
            id: restoreTimer
            interval: 220
            onTriggered: {
                page.applyRestore()
                // 逐段补译是网络请求，等布局稳定后再结束恢复状态
                settleTimer.restart()
            }
        }

        Timer {
            id: settleTimer
            interval: 1200
            onTriggered: page.restoring = false
        }

        // 标题区
        header: Column {
            width: scroll.bodyWidth
            spacing: Theme.spaceMd

            Column {
                width: parent.width
                spacing: Theme.px(8)

                Row {
                    spacing: Theme.spaceSm
                    Rectangle {
                        width: Theme.px(42)
                        height: Theme.px(21)
                        radius: Theme.px(5)
                        color: Theme.levelColor(page.book.level)
                        Text {
                            anchors.centerIn: parent
                            // 新闻没有 CEFR 等级，用类别占位，免得出现空白色块
                            text: page.book.level || page.book.category || ""
                            color: "white"
                            font.pixelSize: Theme.px(11)
                            font.bold: true
                        }
                    }
                    Text {
                        anchors.verticalCenter: parent.verticalCenter
                        // 新闻的正文是打开后异步补的，分钟数按当前段数估，别再显示导语的 1 min
                        text: (page.book.category || "") + "  ·  "
                              + (page.book.category === "新闻"
                                 ? Math.max(1, Math.round(paragraphModel.count / 4))
                                 : (page.book.minutes || 3)) + " min"
                        color: Theme.faintText
                        font.pixelSize: Theme.fontXs
                    }
                }

                Text {
                    width: parent.width
                    text: page.book.title || ""
                    color: Theme.text
                    font.pixelSize: Theme.px(27)
                    font.bold: true
                    wrapMode: Text.WordWrap
                    lineHeight: 1.15
                }

                Text {
                    width: parent.width
                    visible: (page.book.subtitle || "").length > 0
                    text: page.book.subtitle || ""
                    color: Theme.subText
                    font.pixelSize: Theme.fontMd
                    wrapMode: Text.WordWrap
                }

                Text {
                    width: parent.width
                    text: (page.book.book ? "逐段对照 · 点词查义 · 滑动时自动补译文" : "点按单词查释义，左侧喇叭可朗读整段")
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
        }

        delegate: Item {
            id: paraItem
            width: scroll.bodyWidth
            height: model.h === true ? headingText.implicitHeight + Theme.spaceMd
                                     : card.height

            // 章节标题：只加粗放大，不套卡片，读起来像书里的分隔
            Text {
                id: headingText
                visible: model.h === true
                width: parent.width
                topPadding: Theme.spaceSm
                text: model.fr || ""
                color: Theme.text
                font.pixelSize: Theme.px(21)
                font.bold: true
                wrapMode: Text.WordWrap
            }

            Rectangle {
                id: card
                visible: model.h !== true
                width: parent.width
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
                            // 显式声明形参：Qt 6 已弃用往信号处理器里隐式注入 mouse 参数。
                            onClicked: function(mouse) {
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

                    // 译文未就绪时显示「翻译中」，避免以为坏了
                    Text {
                        width: parent.width
                        visible: page.showZh && (model.zh || "").length === 0 && page.book.remote === true
                        text: "译文加载中…"
                        color: Theme.faintText
                        font.pixelSize: Theme.font(12) * page.bodyScale
                        font.italic: true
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
                        onClicked: page.speak(model.fr)
                    }
                }
            }

            // 段落进入视口即按需补译文（ListView 只为视口附近建 delegate）
            Component.onCompleted: page.maybeTranslate(index)
            onVisibleChanged: if (visible) page.maybeTranslate(index)
        }

        // 生词提示 + 下一篇
        footer: Column {
            width: scroll.bodyWidth
            spacing: Theme.spaceMd

            // 生词提示
            Rectangle {
                width: parent.width
                height: vocabColumn.implicitHeight + Theme.spaceLg
                radius: Theme.radiusLg
                color: Theme.accentSoft
                visible: (page.book.vocab || []).length > 0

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

                    // 每行一个词：【播放键】上行「单词 + 音标」，下行「释义」。
                    // 原来是 Flow 里的小药丸，单词、音标、释义全挤在窄胶囊里，
                    // 长释义会把胶囊撑得很宽、相邻词又贴在一起，手机上几乎没法逐个看。
                    Column {
                        width: parent.width
                        spacing: Theme.px(6)

                        Repeater {
                            model: page.book.vocab || []

                            delegate: Rectangle {
                                id: vocabRow
                                width: parent.width
                                height: Theme.px(58)
                                radius: Theme.radiusSm
                                color: rowHover.containsMouse ? Theme.cardAlt : Theme.card
                                border.width: 1
                                border.color: Theme.line

                                // 行点击（查词）放在底层，播放键在上层，互不抢事件
                                MouseArea {
                                    id: rowHover
                                    anchors.fill: parent
                                    hoverEnabled: true
                                    onClicked: {
                                        const p = vocabRow.mapToItem(page, Theme.px(30), vocabRow.height)
                                        wordPopup.show(modelData.w, p.x, p.y, page.wordSeq + 1)
                                        page.wordSeq = page.wordSeq + 1
                                    }
                                }

                                RowLayout {
                                    anchors.fill: parent
                                    anchors.leftMargin: Theme.px(9)
                                    anchors.rightMargin: Theme.spaceMd
                                    spacing: Theme.spaceSm

                                    // 播放键：点击朗读该词。按下/悬停时整颗变实心，
                                    // 触摸屏上没有悬停反馈，按下变色是最直接的「已点中」提示。
                                    Rectangle {
                                        id: playBtn
                                        Layout.preferredWidth: Theme.px(34)
                                        Layout.preferredHeight: Theme.px(34)
                                        Layout.alignment: Qt.AlignVCenter
                                        radius: width / 2
                                        color: playMa.pressed || playMa.containsMouse ? Theme.accent : Theme.accentSoft

                                        Icon {
                                            anchors.centerIn: parent
                                            name: "speaker"
                                            color: playMa.pressed || playMa.containsMouse ? Theme.bg : Theme.accent
                                            implicitWidth: Theme.px(16)
                                            implicitHeight: implicitWidth
                                        }

                                        MouseArea {
                                            id: playMa
                                            anchors.fill: parent
                                            hoverEnabled: true
                                            onClicked: page.speak(modelData.w)
                                        }
                                    }

                                    ColumnLayout {
                                        Layout.fillWidth: true
                                        Layout.alignment: Qt.AlignVCenter
                                        spacing: Theme.px(2)

                                        RowLayout {
                                            Layout.fillWidth: true
                                            spacing: Theme.px(7)

                                            Text {
                                                text: modelData.w || ""
                                                color: Theme.text
                                                font.pixelSize: Theme.fontSm
                                                font.bold: true
                                                elide: Text.ElideRight
                                                // 长词（petit-déjeuner / эксперимент）截断，别把音标挤没
                                                Layout.maximumWidth: Theme.px(158)
                                                Layout.preferredWidth: Math.min(implicitWidth, Theme.px(158))
                                            }

                                            Text {
                                                readonly property string ipa: modelData.p || ""
                                                Layout.fillWidth: true
                                                visible: Settings.showPhonetic && ipa.length > 0
                                                text: ipa.length > 0 ? "[" + ipa + "]" : ""
                                                color: Theme.faintText
                                                font.pixelSize: Theme.fontXs
                                                elide: Text.ElideRight
                                            }
                                        }

                                        Text {
                                            Layout.fillWidth: true
                                            text: modelData.m || ""
                                            color: Theme.subText
                                            font.pixelSize: Theme.fontXs
                                            elide: Text.ElideRight
                                        }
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
                        width: Math.min(implicitWidth, scroll.bodyWidth - Theme.px(120))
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
        height: Theme.px(56) + win.padBottom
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
                    width: parent.width * Math.min(1, Math.max(0, page.currentPct / 100))
                    height: parent.height
                    radius: parent.radius
                    color: Theme.gold
                }
            }

            Text {
                text: Math.round(page.currentPct) + "%"
                color: Theme.subText
                font.pixelSize: Theme.fontXs
            }

            Rectangle {
                Layout.preferredWidth: Theme.px(88)
                Layout.preferredHeight: Theme.px(32)
                radius: Theme.px(16)
                color: {
                    page.progressMap
                    return Settings.readingProgress(page.book.id) >= 100 ? Theme.cardAlt : Theme.accent
                }
                Text {
                    anchors.centerIn: parent
                    text: {
                        page.progressMap
                        return Settings.readingProgress(page.book.id) >= 100 ? "已读完" : "标记读完"
                    }
                    color: {
                        page.progressMap
                        return Settings.readingProgress(page.book.id) >= 100 ? Theme.subText : "white"
                    }
                    font.pixelSize: Theme.fontXs
                }
                MouseArea {
                    anchors.fill: parent
                    onClicked: {
                        Settings.setReadingProgress(page.book.id, 100)
                        // 清空锚点，下次按 100% 从末尾进入（否则锚点会抢先生效）
                        Settings.setValue(page.anchorKey(), "")
                        page.backRequested()
                    }
                }
            }
        }
    }

    // ---------------------------------------------------------------- TOC
    // 目录抽屉：不叠在工具栏下面，直接从窗口顶边铺到底边；内部再用
    // win.headerInset / win.padBottom 让出状态栏与导航条（与工具栏同规则）。
    Rectangle {
        id: tocOverlay
        anchors.fill: parent
        visible: page.tocOpen
        color: Theme.overlay
        z: 40

        // 点遮罩关闭（面板自身的 MouseArea 会把点击吃掉）
        MouseArea {
            anchors.fill: parent
            onClicked: page.tocOpen = false
        }

        Rectangle {
            id: tocPanel
            anchors.top: parent.top
            anchors.bottom: parent.bottom
            anchors.left: parent.left
            width: Math.min(parent.width * 0.84, Theme.px(340))
            color: Theme.surface
            border.width: 1
            border.color: Theme.line

            MouseArea { anchors.fill: parent; onClicked: {} }

            RowLayout {
                id: tocHeader
                anchors.top: parent.top
                anchors.topMargin: win.headerInset + Theme.spaceSm
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.leftMargin: Theme.spaceMd
                anchors.rightMargin: Theme.spaceSm
                height: Theme.px(48)
                spacing: Theme.spaceSm

                Text {
                    Layout.fillWidth: true
                    text: "目录"
                    color: Theme.text
                    font.pixelSize: Theme.fontLg
                    font.bold: true
                }

                Rectangle {
                    Layout.preferredWidth: Theme.px(34)
                    Layout.preferredHeight: Theme.px(34)
                    radius: Theme.radiusSm
                    color: tocCloseMa.containsMouse ? Theme.cardAlt : "transparent"
                    Icon {
                        anchors.centerIn: parent
                        name: "close"
                        color: Theme.subText
                        implicitWidth: Theme.px(15)
                        implicitHeight: implicitWidth
                    }
                    MouseArea {
                        id: tocCloseMa
                        anchors.fill: parent
                        hoverEnabled: true
                        onClicked: page.tocOpen = false
                    }
                }
            }

            Rectangle {
                id: tocDivider
                anchors.top: tocHeader.bottom
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.leftMargin: Theme.spaceMd
                anchors.rightMargin: Theme.spaceMd
                height: 1
                color: Theme.line
            }

            ListView {
                id: tocList
                anchors.top: tocDivider.bottom
                anchors.topMargin: Theme.spaceSm
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                anchors.bottomMargin: win.padBottom + Theme.spaceSm
                clip: true
                model: tocModel
                spacing: Theme.px(2)
                boundsBehavior: Flickable.StopAtBounds

                delegate: Rectangle {
                    id: tocRow
                    width: tocList.width
                    height: Theme.px(44)
                    // 当前章节整行高亮，悬停再给一层反馈
                    readonly property bool current: page.chapterAt(page.restoreIndex) === index
                    color: current ? Theme.goldSoft
                                   : (tocRowMa.containsMouse ? Theme.cardAlt : "transparent")

                    // 当前章节左侧竖条
                    Rectangle {
                        anchors.left: parent.left
                        anchors.verticalCenter: parent.verticalCenter
                        width: Theme.px(3)
                        height: Theme.px(20)
                        radius: Theme.px(2)
                        visible: tocRow.current
                        color: Theme.gold
                    }

                    Text {
                        anchors.left: parent.left
                        anchors.leftMargin: Theme.spaceMd
                        anchors.right: parent.right
                        anchors.rightMargin: Theme.spaceMd
                        anchors.verticalCenter: parent.verticalCenter
                        text: model.title || ""
                        color: tocRow.current ? Theme.gold : Theme.text
                        font.pixelSize: Theme.fontSm
                        font.bold: tocRow.current
                        elide: Text.ElideRight
                    }

                    MouseArea {
                        id: tocRowMa
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: page.jumpToChapter(model.para)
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
