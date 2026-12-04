import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import QtQuick.Dialogs

// 每日阅读：法语实时新闻（franceinfo 头条，逐段翻译）+ 名著（内置公版 + 在线书库 + 本地导入），带阅读进度。
Item {
    id: page

    signal readingRequested(var item)

    property string levelFilter: "全部"
    readonly property var progressMap: Settings.readingProgressAll
    // 法语侧不再放静态分级范文，改成 franceinfo 实时新闻 + 名著；其它语种仍是
    // A1–B2 分级短文。筛选页签跟着内容走，免得点开 A1 是空的。
    readonly property bool gradedShortTexts: Content.language !== "fr"
    readonly property var levels: gradedShortTexts
        ? ["全部", "A1", "A2", "B1", "B2", "名著"]
        : ["全部", "新闻", "名著"]
    // 在线书库索引只做了 fr / en 两种语言
    readonly property bool bookLibraryAvailable: Content.language === "fr"
                                                 || Content.language === "en"
    // 搜索状态必须放在页面级：ListView.header 是 Component，它里面的 id
    // 在文件作用域里看不到（会被当成未定义变量）。
    property string bookQuery: ""
    property bool bookSearched: false
    readonly property bool bookSearchEmpty: bookSearched && Content.bookResults.count === 0

    function runBookSearch() {
        const q = page.bookQuery.trim()
        if (q.length < 2) {
            Content.searchBooks("")
            page.bookSearched = false
            return
        }
        Content.searchBooks(q)
        page.bookSearched = true
    }

    function matches(item) {
        if (page.levelFilter === "全部")
            return true
        if (page.levelFilter === "名著")
            return item.category === "名著"
        if (page.levelFilter === "新闻")
            return item.category === "新闻"
        return item.level === page.levelFilter
    }

    // 导入完成后直接打开新书；失败给出原因，不静默。
    function importFromPath(path) {
        const item = Content.importBook(path)
        if (!item || !item.id) {
            AppTranslate.notify(Content.lastError || "导入失败，换个文件再试", "error")
            return
        }
        AppTranslate.notify("已导入：" + item.title, "info")
        page.readingRequested(item)
    }

    // Android 走系统文件选择器（SAF 的 content:// 由 Java 侧复制成普通文件），
    // 桌面端用 Qt 自带的文件对话框。
    function beginImport() {
        if (Qt.platform.os === "android")
            Platform.pickBookFile()
        else
            importDialog.open()
    }

    Connections {
        target: Platform
        function onBookFilePicked(path) { page.importFromPath(path) }
    }

    // 在线书下载完成：直接打开；失败把原因说出来，不静默。
    Connections {
        target: Content
        function onBookReady(id) {
            if (!id) {
                AppTranslate.notify(Content.lastError || "下载失败，检查网络后重试", "error")
                return
            }
            AppTranslate.notify("已加入书库", "info")
            const item = Content.readingById(id)
            if (item && item.id)
                page.readingRequested(item)
        }
    }

    FileDialog {
        id: importDialog
        title: "选择要导入的文本（.txt / .md）"
        nameFilters: ["文本文件 (*.txt *.md)", "所有文件 (*)"]
        onAccepted: page.importFromPath(selectedFile.toString())
    }

    function pct(id) {
        return Math.max(0, Math.min(100, Number(progressMap[id] || 0)))
    }

    function lastReading() {
        const id = Settings.lastReadingId
        if (!id)
            return null
        for (let i = 0; i < Content.readings.count; ++i) {
            const item = Content.readings.get(i)
            if (item.id === id)
                return item
        }
        return null
    }

    // ListView 虚拟化：文章卡（封面渐变 + 进度条 + 多个文本）较重，
    // 视口外的卡片不再一次性全部创建。
    ListView {
        id: list
        anchors.fill: parent
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        spacing: 0
        model: Content.readings
        cacheBuffer: Theme.px(600)

        header: Column {
            id: body
            width: list.width
            spacing: Theme.spaceMd

            // 标题区
            Column {
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.leftMargin: Theme.spaceMd
                anchors.rightMargin: Theme.spaceMd
                topPadding: Theme.spaceMd
                spacing: Theme.px(4)

                Text {
                    text: "每日阅读"
                    color: Theme.text
                    font.pixelSize: Theme.fontXl
                    font.bold: true
                }
                Text {
                    text: page.gradedShortTexts
                          ? "分级双语短文 · 点词查义 · 进度自动保存"
                          : "法语实时新闻 + 名著 · 点词查义 · 逐段翻译"
                    color: Theme.faintText
                    font.pixelSize: Theme.fontXs
                }
            }

            // 继续阅读
            Rectangle {
                id: hero
                visible: page.lastReading() !== null
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.margins: Theme.spaceMd
                height: Theme.px(132)
                radius: Theme.radiusXl
                color: "#132A4A"
                clip: true

                gradient: Gradient {
                    orientation: Gradient.Horizontal
                    GradientStop { position: 0.0; color: "#0F2444" }
                    GradientStop { position: 1.0; color: "#204A86" }
                }

                // 装饰圆
                Rectangle {
                    width: Theme.px(190); height: width; radius: width / 2
                    x: hero.width - width * 0.55
                    y: -height * 0.32
                    color: "#14FFFFFF"
                }
                Rectangle {
                    width: Theme.px(120); height: width; radius: width / 2
                    x: hero.width - width * 0.1
                    y: hero.height - height * 0.5
                    color: "#0DFFFFFF"
                }

                Column {
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.margins: Theme.spaceLg
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: Theme.px(7)

                    Text {
                        text: "CONTINUER · 继续阅读"
                        color: "#D9C083"
                        font.pixelSize: Theme.fontXs
                        font.bold: true
                        font.letterSpacing: Theme.px(1)
                    }
                    Text {
                        width: parent.width
                        text: page.lastReading() ? page.lastReading().title : ""
                        color: "white"
                        font.pixelSize: Theme.px(20)
                        font.bold: true
                        elide: Text.ElideRight
                    }
                    Row {
                        spacing: Theme.spaceSm
                        Rectangle {
                            width: Theme.px(120)
                            height: Theme.px(4)
                            radius: Theme.px(2)
                            color: "#33FFFFFF"
                            Rectangle {
                                width: parent.width * page.pct(page.lastReading() ? page.lastReading().id : "") / 100
                                height: parent.height
                                radius: parent.radius
                                color: "#D9C083"
                            }
                        }
                        Text {
                            text: page.pct(page.lastReading() ? page.lastReading().id : "") + "%"
                            color: "#B9C6DA"
                            font.pixelSize: Theme.fontXs
                        }
                    }
                }

                MouseArea {
                    anchors.fill: parent
                    cursorShape: Qt.PointingHandCursor
                    onClicked: {
                        const item = page.lastReading()
                        if (item)
                            page.readingRequested(item)
                    }
                }
            }

            // 等级筛选
            Row {
                anchors.left: parent.left
                anchors.leftMargin: Theme.spaceMd
                spacing: Theme.spaceSm

                Repeater {
                    model: page.levels
                    delegate: Rectangle {
                        width: chipText.implicitWidth + Theme.px(26)
                        height: Theme.px(32)
                        radius: Theme.px(16)
                        color: page.levelFilter === modelData ? Theme.text : Theme.card
                        border.width: 1
                        border.color: page.levelFilter === modelData ? Theme.text : Theme.line

                        Text {
                            id: chipText
                            anchors.centerIn: parent
                            text: modelData
                            color: page.levelFilter === modelData ? Theme.bg : Theme.subText
                            font.pixelSize: Theme.fontSm
                            font.bold: page.levelFilter === modelData
                        }
                        MouseArea {
                            anchors.fill: parent
                            cursorShape: Qt.PointingHandCursor
                            onClicked: page.levelFilter = modelData
                        }
                    }
                }
            }

            // 在线书库搜索 + 本地导入放在同一行：左搜索、右导入。
            // 书库不可用时（非法语）搜索框自动让位，导入按钮铺满整行。
            Row {
                id: booksBar
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.margins: Theme.spaceMd
                // 高度比胶囊多出一点：这一行整体上抬，和下方的结果/新闻拉开距离
                // （header 结束后紧跟 ListView 第一条，中间没有额外间距）
                height: Theme.px(48) + Theme.spaceMd
                spacing: Theme.spaceSm

                // 在线书库：随包 Gutenberg 目录（约 2.9 万条，离线即时搜索），
                // 点「下载」后从镜像取正文，走和本地导入同一条解析管线。
                Item {
                    id: searchSlot
                    visible: page.bookLibraryAvailable
                    width: booksBar.width - importBtn.width - booksBar.spacing
                    height: Theme.px(48)

                    Rectangle {
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.rightMargin: Theme.px(56)
                        height: parent.height
                        radius: height / 2
                        color: Theme.cardAlt
                        border.width: 1
                        border.color: bookQuery.activeFocus ? Theme.accent : "transparent"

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
                            id: bookQuery
                            anchors.left: parent.left
                            anchors.leftMargin: Theme.px(36)
                            anchors.right: parent.right
                            anchors.rightMargin: Theme.px(8)
                            anchors.verticalCenter: parent.verticalCenter
                            placeholderText: "在线书库 · 书名或作者"
                            placeholderTextColor: Theme.faintText
                            color: Theme.text
                            font.pixelSize: Theme.fontSm
                            selectByMouse: true
                            background: Item {}
                            text: page.bookQuery
                            onTextChanged: {
                                if (page.bookQuery !== text)
                                    page.bookQuery = text
                                if (text.trim().length >= 2)
                                    bookTimer.restart()
                                else
                                    bookTimer.stop()
                            }
                            onAccepted: page.runBookSearch()
                        }
                    }

                    Text {
                        anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        text: page.bookSearched ? "清空" : "搜索"
                        color: Theme.link
                        font.pixelSize: Theme.fontSm
                        MouseArea {
                            anchors.fill: parent
                            anchors.margins: -Theme.px(8)
                            cursorShape: Qt.PointingHandCursor
                            onClicked: {
                                if (page.bookSearched) {
                                    bookQuery.text = ""
                                    Content.searchBooks("")
                                    page.bookSearched = false
                                } else {
                                    page.runBookSearch()
                                }
                            }
                        }
                    }
                }

                // 导入本地名著：txt/md 按空行切段、识别 CHAPITRE 章节，
                // 读的时候逐段补译文、可朗读，和内置短文完全同一套阅读器。
                Rectangle {
                    id: importBtn
                    width: page.bookLibraryAvailable ? importLabel.implicitWidth + Theme.px(28)
                                                     : booksBar.width
                    height: Theme.px(48)
                    radius: height / 2
                    color: importHover.containsMouse ? Theme.cardAlt : Theme.card
                    border.width: 1
                    border.color: Theme.line

                    Row {
                        id: importLabel
                        anchors.centerIn: parent
                        spacing: Theme.px(5)
                        Text {
                            anchors.verticalCenter: parent.verticalCenter
                            text: "＋"
                            color: Theme.accent
                            font.pixelSize: Theme.px(16)
                            font.bold: true
                        }
                        Text {
                            anchors.verticalCenter: parent.verticalCenter
                            text: "导入"
                            color: Theme.text
                            font.pixelSize: Theme.fontSm
                            font.bold: true
                        }
                    }

                    MouseArea {
                        id: importHover
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: page.beginImport()
                    }
                }
            }

            // 在线书库的结果区（搜索框已上移到与「导入」同一行）
            Column {
                id: library
                visible: page.bookLibraryAvailable
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.margins: Theme.spaceMd
                spacing: Theme.spaceSm

                Timer {
                    id: bookTimer
                    interval: 350
                    onTriggered: page.runBookSearch()
                }

                Text {
                    width: parent.width
                    visible: page.bookSearchEmpty
                    text: Content.downloadingBook
                          ? "正在下载《" + Content.downloadingTitle + "》…"
                          : "没找到，换个关键词试试（作者姓更好命中）"
                    color: Theme.faintText
                    font.pixelSize: Theme.fontXs
                }

                Text {
                    width: parent.width
                    visible: page.bookSearched && Content.bookResults.count > 0
                    text: Content.bookResults.count > 10
                          ? "共 " + Content.bookResults.count + " 本，显示最匹配的 10 本 · 加关键词缩小范围"
                          : "找到 " + Content.bookResults.count + " 本 · 来自 Project Gutenberg（公版免费）"
                    color: Theme.faintText
                    font.pixelSize: Theme.fontXs
                }

                Repeater {
                    model: Content.bookResults
                    delegate: Rectangle {
                        // 只铺最匹配的 10 行：结果都塞进 ListView.header 会把它撑得很重，
                        // 也把下面的书单推到很远
                        visible: index < 10
                        width: library.width
                        height: Theme.px(56)
                        radius: Theme.radiusMd
                        color: bookHover.containsMouse ? Theme.hover : Theme.card
                        border.width: 1
                        border.color: Theme.line

                        Column {
                            anchors.left: parent.left
                            anchors.leftMargin: Theme.px(12)
                            anchors.right: action.left
                            anchors.rightMargin: Theme.spaceSm
                            anchors.verticalCenter: parent.verticalCenter
                            spacing: Theme.px(3)

                            Text {
                                width: parent.width
                                text: model.title || ""
                                color: Theme.text
                                font.pixelSize: Theme.fontSm
                                font.bold: true
                                elide: Text.ElideRight
                            }
                            Text {
                                width: parent.width
                                text: (model.author || "佚名") + " · " + (model.source || "")
                                color: Theme.faintText
                                font.pixelSize: Theme.px(10)
                                elide: Text.ElideRight
                            }
                        }

                        // 整行也能点（手机上比小按钮好按）；声明顺序在按钮之前，
                        // 这样按钮的 MouseArea 压在它上面，点按钮不会被行抢走。
                        MouseArea {
                            id: bookHover
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: {
                                if (!model.downloaded && !Content.downloadingBook)
                                    Content.downloadBook(model.gid, model.title, model.author)
                            }
                        }

                        Rectangle {
                            id: action
                            anchors.right: parent.right
                            anchors.rightMargin: Theme.px(10)
                            anchors.verticalCenter: parent.verticalCenter
                            width: Theme.px(62)
                            height: Theme.px(30)
                            radius: Theme.px(15)
                            readonly property bool busy: Content.downloadingBook
                                                            && Content.downloadingTitle === (model.title || "")
                            color: model.downloaded ? Theme.cardAlt
                                                    : (busy ? Theme.cardAlt : Theme.accent)
                            border.width: model.downloaded || busy ? 1 : 0
                            border.color: Theme.line

                            Text {
                                anchors.centerIn: parent
                                text: model.downloaded ? "已加入" : (action.busy ? "下载中" : "下载")
                                color: model.downloaded || action.busy ? Theme.subText : "white"
                                font.pixelSize: Theme.px(11)
                                font.bold: !model.downloaded && !action.busy
                            }

                            MouseArea {
                                anchors.fill: parent
                                enabled: !model.downloaded && !action.busy
                                cursorShape: Qt.PointingHandCursor
                                onClicked: Content.downloadBook(model.gid, model.title, model.author)
                            }
                        }
                    }
                }
            }
        }

        // 文章卡片
        delegate: Item {
                width: ListView.view ? ListView.view.width : 0
                // 筛选掉的关卡高度归零；间距并入自身高度，避免 ListView 的
                // spacing 给不可见 delegate 也留出空隙。
                height: card.visible ? card.height + Theme.spaceMd : 0

                Rectangle {
                    id: card
                    visible: page.matches(model)
                    anchors.top: parent.top
                    x: Theme.spaceMd
                    width: parent.width - Theme.spaceMd * 2
                    height: Theme.px(124)
                    radius: Theme.radiusLg
                    color: hover.containsMouse ? Theme.hover : Theme.card
                    border.width: 1
                    border.color: hover.containsMouse ? Theme.levelColor(model.level) : Theme.line

                    Behavior on color { ColorAnimation { duration: 120 } }

                    RowLayout {
                        anchors.fill: parent
                        anchors.margins: Theme.spaceSm + Theme.px(2)
                        spacing: Theme.spaceMd

                        // 封面
                        Rectangle {
                            Layout.preferredWidth: Theme.px(92)
                            Layout.fillHeight: true
                            radius: Theme.radiusMd
                            clip: true
                            color: Qt.alpha(Theme.levelColor(model.level), 0.16)

                            gradient: Gradient {
                                orientation: Gradient.Vertical
                                GradientStop { position: 0.0; color: Qt.alpha(Theme.levelColor(model.level), 0.30) }
                                GradientStop { position: 1.0; color: Qt.alpha(Theme.levelColor(model.level), 0.06) }
                            }

                            Text {
                                anchors.centerIn: parent
                                text: (model.title || "?")[0]
                                color: Theme.levelColor(model.level)
                                font.pixelSize: Theme.px(34)
                                font.bold: true
                                opacity: 0.85
                            }

                            Rectangle {
                                anchors.left: parent.left
                                anchors.top: parent.top
                                anchors.margins: Theme.px(6)
                                width: Theme.px(30)
                                height: Theme.px(17)
                                radius: Theme.px(4)
                                color: Theme.levelColor(model.level)
                                Text {
                                    anchors.centerIn: parent
                                    // 新闻没有 CEFR 等级，标记直接显示来源类别
                                    text: model.level || model.category || ""
                                    color: "white"
                                    font.pixelSize: Theme.px(10)
                                    font.bold: true
                                }
                            }
                        }

                        ColumnLayout {
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            spacing: Theme.px(5)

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
                                text: (model.subtitle || "") + "  ·  " + (model.category || "")
                                color: Theme.faintText
                                font.pixelSize: Theme.fontXs
                                elide: Text.ElideRight
                            }

                            Item { Layout.fillHeight: true }

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: Theme.spaceSm

                                Text {
                                    text: (model.minutes || 3) + " min"
                                    color: Theme.faintText
                                    font.pixelSize: Theme.px(10)
                                }
                                Text {
                                    // 新闻的段数要打开后抓全文才知道，这里改显示发布时间
                                    text: model.category === "新闻"
                                          ? (model.time || "").replace("T", " ").substring(5)
                                          : (model.paragraphs ? model.paragraphs.length : 0) + " 段"
                                    color: Theme.faintText
                                    font.pixelSize: Theme.px(10)
                                }
                                Item { Layout.fillWidth: true }
                                Text {
                                    text: page.pct(model.id) > 0
                                          ? (page.pct(model.id) >= 100 ? "已读完" : page.pct(model.id) + "%")
                                          : "未开始"
                                    color: page.pct(model.id) >= 100
                                           ? Theme.levelColor("A1")
                                           : (page.pct(model.id) > 0 ? Theme.accent : Theme.faintText)
                                    font.pixelSize: Theme.px(10)
                                    font.bold: page.pct(model.id) > 0
                                }
                            }

                            // 细进度条
                            Rectangle {
                                Layout.fillWidth: true
                                height: Theme.px(3)
                                radius: Theme.px(2)
                                color: Theme.cardAlt
                                Rectangle {
                                    width: parent.width * page.pct(model.id) / 100
                                    height: parent.height
                                    radius: parent.radius
                                    color: Theme.levelColor(model.level)
                                }
                            }
                        }
                    }

                    MouseArea {
                        id: hover
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: page.readingRequested(model)
                    }
                }
            }

            footer: Item { width: list.width; height: Theme.spaceSm }
        }
    }
