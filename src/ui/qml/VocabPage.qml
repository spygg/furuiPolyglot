import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15

// 生词本：列表 / 闪卡复习（间隔重复）/ 选择测验
Item {
    id: page

    // list | review | quiz
    property string mode: "list"
    property var words: []
    property string query: ""

    // 复习会话
    property var queue: []
    property int rIndex: 0
    property int reviewed: 0
    property int correct: 0
    property bool revealed: false
    property bool reviewDone: false

    // 测验会话
    property var quiz: []
    property int qIndex: 0
    property int qPicked: -1
    property int qScore: 0
    property bool qDone: false

    readonly property int total: AppTranslate.vocabulary.count
    readonly property int due: {
        AppTranslate.revision
        return AppTranslate.dueCount()
    }
    readonly property int mastered: {
        AppTranslate.revision
        return AppTranslate.masteredCount()
    }

    function refreshWords() {
        const list = []
        const q = page.query.trim().toLowerCase()
        const count = AppTranslate.vocabulary.count
        for (let i = 0; i < count; ++i) {
            const w = AppTranslate.vocabulary.get(i)
            const hay = ((w.word || "") + " " + (w.meaning || "")).toLowerCase()
            if (q.length > 0 && hay.indexOf(q) < 0)
                continue
            list.push(w)
        }
        // 到期的排前面
        const now = Date.now()
        list.sort(function(a, b) {
            const da = a.due ? Date.parse(a.due) : 0
            const db = b.due ? Date.parse(b.due) : 0
            const oa = (!a.due || da <= now) ? 0 : 1
            const ob = (!b.due || db <= now) ? 0 : 1
            if (oa !== ob) return oa - ob
            return da - db
        })
        page.words = list
    }

    function dueLabel(item) {
        if (!item.due)
            return "待复习"
        const t = Date.parse(item.due)
        if (isNaN(t))
            return "待复习"
        const diff = t - Date.now()
        if (diff <= 0)
            return "今天复习"
        const days = Math.ceil(diff / 86400000)
        if (days <= 1)
            return "明天复习"
        return days + " 天后复习"
    }

    function boxOf(item) {
        return Math.max(0, Math.min(6, Number(item.box || 0)))
    }

    function enterReview() {
        page.queue = []
        page.rIndex = 0
        page.reviewed = 0
        page.correct = 0
        page.revealed = false
        page.reviewDone = false
        page.mode = "review"
    }

    function startReview() {
        const q = AppTranslate.reviewQueue()
        page.queue = q.slice(0, 30)
        page.rIndex = 0
        page.revealed = false
        page.reviewed = 0
        page.correct = 0
        page.reviewDone = page.queue.length === 0
        page.mode = "review"
    }

    function rate(rating) {
        if (page.rIndex >= page.queue.length)
            return
        const item = page.queue[page.rIndex]
        AppTranslate.rateWord(item.word, rating)
        ++page.reviewed
        if (rating >= 2)
            ++page.correct
        if (page.rIndex + 1 >= page.queue.length) {
            page.reviewDone = true
        } else {
            ++page.rIndex
            page.revealed = false
        }
        refreshWords()
    }

    function startQuiz() {
        const all = []
        for (let i = 0; i < AppTranslate.vocabulary.count; ++i) {
            const w = AppTranslate.vocabulary.get(i)
            if (w.word && w.meaning)
                all.push(w)
        }
        if (all.length < 4) {
            page.quiz = []
            page.qIndex = 0
            page.qScore = 0
            page.mode = "quiz"
            return
        }
        // 洗牌
        for (let i = all.length - 1; i > 0; --i) {
            const j = Math.floor(Math.random() * (i + 1))
            const t = all[i]; all[i] = all[j]; all[j] = t
        }
        const picked = all.slice(0, Math.min(8, all.length))
        const questions = []
        for (let i = 0; i < picked.length; ++i) {
            const w = picked[i]
            const options = [w.meaning]
            let guard = 0
            while (options.length < 4 && guard++ < 200) {
                const other = all[Math.floor(Math.random() * all.length)]
                if (other.meaning && options.indexOf(other.meaning) < 0)
                    options.push(other.meaning)
            }
            for (let k = options.length - 1; k > 0; --k) {
                const j = Math.floor(Math.random() * (k + 1))
                const t = options[k]; options[k] = options[j]; options[j] = t
            }
            questions.push({
                "word": w.word,
                "phonetic": w.phonetic || "",
                "options": options,
                "answer": options.indexOf(w.meaning)
            })
        }
        page.quiz = questions
        page.qIndex = 0
        page.qPicked = -1
        page.qScore = 0
        page.qDone = false
        page.mode = "quiz"
    }

    function pickOption(index) {
        if (page.qPicked >= 0)
            return
        page.qPicked = index
        if (index === page.quiz[page.qIndex].answer)
            ++page.qScore
    }

    function nextQuestion() {
        if (page.qIndex + 1 >= page.quiz.length) {
            page.qDone = true
            return
        }
        ++page.qIndex
        page.qPicked = -1
    }

    Connections {
        target: AppTranslate
        function onStatsChanged() { page.refreshWords() }
    }
    Component.onCompleted: refreshWords()
    onQueryChanged: refreshWords()

    Rectangle {
        anchors.fill: parent
        color: Theme.bg
    }

    // ------------------------------------------------------------------ 头部
    Column {
        id: header
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.topMargin: Theme.spaceMd
        anchors.leftMargin: Theme.spaceMd
        anchors.rightMargin: Theme.spaceMd
        spacing: Theme.spaceMd

        RowLayout {
            width: parent.width
            spacing: Theme.spaceSm

            Column {
                Layout.fillWidth: true
                spacing: Theme.px(2)
                Text {
                    text: "生词本"
                    color: Theme.text
                    font.pixelSize: Theme.fontXl
                    font.bold: true
                }
                Text {
                    text: "点词收藏 · 闪卡背诵 · 间隔重复"
                    color: Theme.faintText
                    font.pixelSize: Theme.fontXs
                }
            }

            // 三统计
            Row {
                spacing: Theme.spaceLg
                StatBlock { value: page.total; label: "总词数" }
                StatBlock { value: page.due; label: "今日待复习"; highlight: page.due > 0 }
                StatBlock { value: page.mastered; label: "已掌握" }
            }
        }

        // 模式切换
        Rectangle {
            width: page.width - 2 * Theme.spaceMd
            height: Theme.px(42)
            radius: Theme.px(21)
            color: Theme.cardAlt

            Row {
                anchors.fill: parent
                anchors.margins: Theme.px(4)
                spacing: Theme.px(4)

                Repeater {
                    model: [
                        { "key": "list", "label": "单词列表" },
                        { "key": "review", "label": "闪卡复习" },
                        { "key": "quiz", "label": "选择测验" }
                    ]
                    delegate: Rectangle {
                        width: (parent.width - parent.spacing * 2) / 3
                        height: parent.height
                        radius: Theme.px(18)
                        color: page.mode === modelData.key ? Theme.surface : "transparent"
                        border.width: page.mode === modelData.key ? 1 : 0
                        border.color: Theme.line

                        Text {
                            anchors.centerIn: parent
                            text: modelData.label
                            color: page.mode === modelData.key ? Theme.text : Theme.subText
                            font.pixelSize: Theme.fontSm
                            font.bold: page.mode === modelData.key
                        }
                        MouseArea {
                            anchors.fill: parent
                            onClicked: {
                                if (modelData.key === "review") {
                                    page.enterReview()
                                } else if (modelData.key === "quiz") {
                                    page.startQuiz()
                                } else {
                                    page.mode = "list"
                                }
                            }
                        }
                    }
                }
            }
        }
    }

    // ------------------------------------------------------------------ 列表
    Flickable {
        anchors.top: header.bottom
        anchors.topMargin: Theme.spaceMd
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        visible: page.mode === "list"
        contentHeight: listColumn.implicitHeight + Theme.spaceLg
        clip: true

        Column {
            id: listColumn
            anchors.left: parent.left
            anchors.right: parent.right
            spacing: Theme.spaceSm

            // 搜索
            Rectangle {
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.leftMargin: Theme.spaceMd
                anchors.rightMargin: Theme.spaceMd
                height: Theme.px(38)
                radius: Theme.px(19)
                color: Theme.cardAlt

                Icon {
                    anchors.left: parent.left
                    anchors.leftMargin: Theme.px(12)
                    anchors.verticalCenter: parent.verticalCenter
                    name: "search"
                    color: Theme.faintText
                    implicitWidth: Theme.px(14)
                    implicitHeight: implicitWidth
                }
                TextField {
                    anchors.left: parent.left
                    anchors.leftMargin: Theme.px(34)
                    anchors.right: parent.right
                    anchors.rightMargin: Theme.px(10)
                    anchors.verticalCenter: parent.verticalCenter
                    placeholderText: "搜索单词或释义"
                    placeholderTextColor: Theme.faintText
                    color: Theme.text
                    font.pixelSize: Theme.fontSm
                    background: Item {}
                    onTextChanged: page.query = text
                }
            }

            Text {
                anchors.left: parent.left
                anchors.leftMargin: Theme.spaceMd
                visible: page.total > 0 && page.words.length > 0
                text: "共 " + page.words.length + " 个词"
                color: Theme.faintText
                font.pixelSize: Theme.fontXs
            }

            Repeater {
                model: page.words
                delegate: Rectangle {
                    id: wordCard
                    property var entry: modelData
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.leftMargin: Theme.spaceMd
                    anchors.rightMargin: Theme.spaceMd
                    height: Theme.px(84)
                    radius: Theme.radiusMd
                    color: wordMa.containsMouse ? Theme.hover : Theme.card
                    border.width: 1
                    border.color: Theme.line

                    RowLayout {
                        anchors.fill: parent
                        anchors.margins: Theme.spaceSm + Theme.px(2)
                        spacing: Theme.spaceSm

                        // 发音
                        Rectangle {
                            Layout.preferredWidth: Theme.px(38)
                            Layout.preferredHeight: Theme.px(38)
                            radius: Theme.px(19)
                            color: Theme.accentSoft
                            Icon {
                                anchors.centerIn: parent
                                name: "speaker"
                                color: Theme.accent
                                implicitWidth: Theme.px(16)
                                implicitHeight: implicitWidth
                            }
                            MouseArea {
                                anchors.fill: parent
                                onClicked: Speech.speak(wordCard.entry.word)
                            }
                        }

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: Theme.px(2)

                            Row {
                                spacing: Theme.px(6)
                                Text {
                                    text: wordCard.entry.word || ""
                                    color: Theme.text
                                    font.pixelSize: Theme.fontMd
                                    font.bold: true
                                }
                                Text {
                                    anchors.verticalCenter: parent.verticalCenter
                                    visible: Settings.showPhonetic && (wordCard.entry.phonetic || "").length > 0
                                    text: "[" + (wordCard.entry.phonetic || "") + "]"
                                    color: Theme.accent
                                    font.pixelSize: Theme.px(11)
                                }
                            }

                            Text {
                                Layout.fillWidth: true
                                width: parent.width
                                text: wordCard.entry.meaning || ""
                                color: Theme.subText
                                font.pixelSize: Theme.fontSm
                                wrapMode: Text.WordWrap
                                maximumLineCount: 2
                                elide: Text.ElideRight
                            }

                            Row {
                                spacing: Theme.px(5)
                                Repeater {
                                    model: 6
                                    delegate: Rectangle {
                                        width: Theme.px(5)
                                        height: Theme.px(5)
                                        radius: Theme.px(3)
                                        color: index < page.boxOf(wordCard.entry)
                                               ? Theme.gold : Theme.line
                                    }
                                }
                                Text {
                                    anchors.verticalCenter: parent.verticalCenter
                                    text: "  " + page.dueLabel(wordCard.entry)
                                    color: Theme.faintText
                                    font.pixelSize: Theme.px(10)
                                }
                            }
                        }

                        Icon {
                            Layout.preferredWidth: Theme.px(16)
                            Layout.preferredHeight: Theme.px(16)
                            name: "trash"
                            color: Theme.faintText
                            MouseArea {
                                anchors.fill: parent
                                anchors.margins: -Theme.px(8)
                                onClicked: AppTranslate.removeWord(wordCard.entry.word)
                            }
                        }
                    }

                    MouseArea {
                        id: wordMa
                        anchors.fill: parent
                        hoverEnabled: true
                        // 点卡片空白处也发音，方便跟读
                        onClicked: Speech.speak(wordCard.entry.word)
                    }
                }
            }

            // 空状态
            Column {
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.topMargin: Theme.px(40)
                visible: page.total === 0
                spacing: Theme.spaceSm
                topPadding: Theme.px(48)

                Icon {
                    anchors.horizontalCenter: parent.horizontalCenter
                    name: "vocab"
                    color: Theme.line
                    implicitWidth: Theme.px(54)
                    implicitHeight: Theme.px(54)
                    weight: 1.2
                }
                Text {
                    anchors.horizontalCenter: parent.horizontalCenter
                    text: "生词本还是空的"
                    color: Theme.text
                    font.pixelSize: Theme.fontMd
                    font.bold: true
                }
                Text {
                    anchors.horizontalCenter: parent.horizontalCenter
                    text: "阅读文章时点按任意单词，选择「加入生词本」"
                    color: Theme.faintText
                    font.pixelSize: Theme.fontSm
                }
                Rectangle {
                    anchors.horizontalCenter: parent.horizontalCenter
                    width: Theme.px(128)
                    height: Theme.px(36)
                    radius: Theme.px(18)
                    color: Theme.accent
                    Text {
                        anchors.centerIn: parent
                        text: "去阅读"
                        color: "white"
                        font.pixelSize: Theme.fontSm
                    }
                    MouseArea {
                        anchors.fill: parent
                        onClicked: win.currentTab = "read"
                    }
                }
            }
        }
    }

    // ------------------------------------------------------------------ 复习
    Item {
        anchors.top: header.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        visible: page.mode === "review"

        // 开始页
        Column {
            anchors.centerIn: parent
            width: Math.min(parent.width - 2 * Theme.spaceLg, Theme.px(460))
            spacing: Theme.spaceMd
            visible: page.queue.length === 0

            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                text: page.due > 0 ? "今天有 " + page.due + " 个词等着你" : "今天没有待复习的词"
                color: Theme.text
                font.pixelSize: Theme.fontLg
                font.bold: true
            }
            Text {
                width: parent.width
                text: "按「忘了 / 模糊 / 记得 / 很简单」评价，系统会按 1、2、4、7、15、30 天的间隔安排下次复习。"
                color: Theme.faintText
                font.pixelSize: Theme.fontSm
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.WordWrap
            }
            Rectangle {
                anchors.horizontalCenter: parent.horizontalCenter
                width: Theme.px(160)
                height: Theme.px(42)
                radius: Theme.px(21)
                color: page.total > 0 ? Theme.accent : Theme.cardAlt
                Text {
                    anchors.centerIn: parent
                    text: page.total > 0 ? "开始复习" : "先去收藏单词"
                    color: page.total > 0 ? "white" : Theme.subText
                    font.pixelSize: Theme.fontSm
                }
                MouseArea {
                    anchors.fill: parent
                    onClicked: {
                        if (page.total > 0)
                            page.startReview()
                        else
                            win.currentTab = "read"
                    }
                }
            }
        }

        // 复习中 / 完成
        Column {
            anchors.top: parent.top
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.margins: Theme.spaceMd
            spacing: Theme.spaceMd
            visible: page.queue.length > 0

            // 进度
            RowLayout {
                width: parent.width
                spacing: Theme.spaceSm
                Text {
                    text: page.reviewDone ? "本轮完成" : (page.rIndex + 1) + " / " + page.queue.length
                    color: Theme.faintText
                    font.pixelSize: Theme.fontXs
                }
                Rectangle {
                    Layout.fillWidth: true
                    height: Theme.px(4)
                    radius: Theme.px(2)
                    color: Theme.cardAlt
                    Rectangle {
                        width: parent.width * (page.reviewDone ? 1 : (page.reviewed / Math.max(1, page.queue.length)))
                        height: parent.height
                        radius: parent.radius
                        color: Theme.gold
                        Behavior on width { NumberAnimation { duration: 160 } }
                    }
                }
            }

            // 卡片
            Rectangle {
                width: parent.width
                height: Math.max(Theme.px(280), cardContent.implicitHeight + 2 * Theme.spaceLg)
                radius: Theme.radiusXl
                color: Theme.card
                border.width: 1
                border.color: Theme.line
                visible: !page.reviewDone

                Column {
                    id: cardContent
                    anchors.centerIn: parent
                    width: parent.width - 2 * Theme.spaceLg
                    spacing: Theme.spaceMd

                    Text {
                        anchors.horizontalCenter: parent.horizontalCenter
                        text: page.queue.length > page.rIndex ? page.queue[page.rIndex].word : ""
                        color: Theme.text
                        font.pixelSize: Theme.px(34)
                        font.bold: true
                    }
                    Row {
                        anchors.horizontalCenter: parent.horizontalCenter
                        spacing: Theme.spaceSm
                        Text {
                            // 本地词典大多没有音标字段，若只判断开关，空音标会渲染成一对空方括号
                            // "[]"，在真机上看着像乱码方块。必须同时判断内容非空。
                            readonly property string ipa: page.queue.length > page.rIndex
                                    ? (page.queue[page.rIndex].phonetic || "") : ""
                            text: "[" + ipa + "]"
                            color: Theme.accent
                            font.pixelSize: Theme.fontSm
                            visible: Settings.showPhonetic && ipa.length > 0
                        }
                        Rectangle {
                            width: Theme.px(30); height: Theme.px(30); radius: Theme.px(15)
                            color: Theme.accentSoft
                            Icon {
                                anchors.centerIn: parent
                                name: "speaker"
                                color: Theme.accent
                                implicitWidth: Theme.px(14); implicitHeight: implicitWidth
                            }
                            MouseArea {
                                anchors.fill: parent
                                onClicked: {
                                    if (page.queue.length > page.rIndex)
                                        Speech.speak(page.queue[page.rIndex].word)
                                }
                            }
                        }
                    }

                    Rectangle {
                        width: parent.width
                        height: 1
                        color: Theme.line
                        visible: page.revealed
                    }

                    Text {
                        width: parent.width
                        visible: page.revealed
                        text: page.queue.length > page.rIndex ? (page.queue[page.rIndex].meaning || "") : ""
                        color: Theme.text
                        font.pixelSize: Theme.fontMd
                        horizontalAlignment: Text.AlignHCenter
                        wrapMode: Text.WordWrap
                    }
                    Text {
                        width: parent.width
                        visible: page.revealed && text.length > 0
                        text: page.queue.length > page.rIndex ? (page.queue[page.rIndex].example || "") : ""
                        color: Theme.faintText
                        font.pixelSize: Theme.fontSm
                        horizontalAlignment: Text.AlignHCenter
                        wrapMode: Text.WordWrap
                    }

                    Rectangle {
                        anchors.horizontalCenter: parent.horizontalCenter
                        width: Theme.px(180)
                        height: Theme.px(40)
                        radius: Theme.px(20)
                        visible: !page.revealed
                        color: Theme.accent
                        Text {
                            anchors.centerIn: parent
                            text: "显示释义"
                            color: "white"
                            font.pixelSize: Theme.fontSm
                        }
                        MouseArea {
                            anchors.fill: parent
                            onClicked: page.revealed = true
                        }
                    }
                }
            }

            // 评价按钮
            Row {
                anchors.horizontalCenter: parent.horizontalCenter
                spacing: Theme.spaceSm
                visible: page.revealed && !page.reviewDone

                RatingButton { label: "忘了"; tint: "#D9534F"; onClicked: page.rate(0) }
                RatingButton { label: "模糊"; tint: "#D08A2C"; onClicked: page.rate(1) }
                RatingButton { label: "记得"; tint: "#2C7BE5"; onClicked: page.rate(2) }
                RatingButton { label: "很简单"; tint: "#2E9E6B"; onClicked: page.rate(3) }
            }

            // 完成
            Column {
                width: parent.width
                spacing: Theme.spaceMd
                visible: page.reviewDone

                Text {
                    anchors.horizontalCenter: parent.horizontalCenter
                    text: "本轮复习完成"
                    color: Theme.text
                    font.pixelSize: Theme.fontXl
                    font.bold: true
                }
                Text {
                    anchors.horizontalCenter: parent.horizontalCenter
                    text: "复习 " + page.reviewed + " 个 · 记住 " + page.correct + " 个"
                    color: Theme.faintText
                    font.pixelSize: Theme.fontSm
                }
                Row {
                    anchors.horizontalCenter: parent.horizontalCenter
                    spacing: Theme.spaceSm
                    Rectangle {
                        width: Theme.px(124); height: Theme.px(40); radius: Theme.px(20)
                        color: Theme.accent
                        Text { anchors.centerIn: parent; text: "再复习一轮"; color: "white"; font.pixelSize: Theme.fontSm }
                        MouseArea { anchors.fill: parent; onClicked: page.startReview() }
                    }
                    Rectangle {
                        width: Theme.px(96); height: Theme.px(40); radius: Theme.px(20)
                        color: Theme.cardAlt
                        Text { anchors.centerIn: parent; text: "回到列表"; color: Theme.subText; font.pixelSize: Theme.fontSm }
                        MouseArea { anchors.fill: parent; onClicked: page.mode = "list" }
                    }
                }
            }
        }
    }

    // ------------------------------------------------------------------ 测验
    Item {
        anchors.top: header.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        visible: page.mode === "quiz"

        // 词太少
        Column {
            anchors.centerIn: parent
            spacing: Theme.spaceSm
            visible: page.quiz.length === 0

            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                text: "至少需要 4 个生词才能开始测验"
                color: Theme.text
                font.pixelSize: Theme.fontMd
                font.bold: true
            }
            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                text: "当前只有 " + page.total + " 个，先去阅读里收藏几个吧"
                color: Theme.faintText
                font.pixelSize: Theme.fontSm
            }
        }

        Column {
            anchors.top: parent.top
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.margins: Theme.spaceMd
            spacing: Theme.spaceMd
            visible: page.quiz.length > 0 && !page.qDone

            RowLayout {
                width: parent.width
                Text {
                    text: "第 " + (page.qIndex + 1) + " / " + page.quiz.length + " 题"
                    color: Theme.faintText
                    font.pixelSize: Theme.fontXs
                }
                Item { Layout.fillWidth: true }
                Text {
                    text: "得分 " + page.qScore
                    color: Theme.accent
                    font.pixelSize: Theme.fontSm
                    font.bold: true
                }
            }

            Rectangle {
                width: parent.width
                // 360x806 这类小屏上，题目卡 + 四个选项 + 操作按钮原本会顶到底部导航栏
                // 底下（实测按钮压进导航条 12dp，点"下一题"会误触切换 tab），故收窄。
                height: Theme.px(104)
                radius: Theme.radiusLg
                color: Theme.card
                border.width: 1
                border.color: Theme.line

                Column {
                    anchors.centerIn: parent
                    spacing: Theme.px(4)
                    Text {
                        anchors.horizontalCenter: parent.horizontalCenter
                        text: page.quiz.length > page.qIndex ? page.quiz[page.qIndex].word : ""
                        color: Theme.text
                        font.pixelSize: Theme.px(28)
                        font.bold: true
                    }
                    Text {
                        anchors.horizontalCenter: parent.horizontalCenter
                        text: "选择正确的中文释义"
                        color: Theme.faintText
                        font.pixelSize: Theme.fontXs
                    }
                }
            }

            Repeater {
                model: page.quiz.length > page.qIndex ? page.quiz[page.qIndex].options : []
                delegate: Rectangle {
                    width: page.width - 2 * Theme.spaceMd
                    height: Theme.px(48)
                    radius: Theme.radiusMd
                    border.width: 1
                    border.color: {
                        if (page.qPicked < 0)
                            return optionMa.containsMouse ? Theme.accent : Theme.line
                        const answer = page.quiz[page.qIndex].answer
                        if (index === answer) return "#2E9E6B"
                        if (index === page.qPicked) return "#D9534F"
                        return Theme.line
                    }
                    color: {
                        if (page.qPicked < 0)
                            return Theme.card
                        const answer = page.quiz[page.qIndex].answer
                        if (index === answer) return Qt.alpha("#2E9E6B", 0.10)
                        if (index === page.qPicked) return Qt.alpha("#D9534F", 0.10)
                        return Theme.card
                    }

                    Text {
                        anchors.verticalCenter: parent.verticalCenter
                        anchors.left: parent.left
                        anchors.leftMargin: Theme.spaceMd
                        anchors.right: parent.right
                        anchors.rightMargin: Theme.spaceMd
                        text: modelData
                        color: Theme.text
                        font.pixelSize: Theme.fontSm
                        wrapMode: Text.WordWrap
                        maximumLineCount: 2
                        elide: Text.ElideRight
                    }

                    MouseArea {
                        id: optionMa
                        anchors.fill: parent
                        hoverEnabled: page.qPicked < 0
                        onClicked: page.pickOption(index)
                    }
                }
            }

            Row {
                anchors.horizontalCenter: parent.horizontalCenter
                spacing: Theme.spaceSm
                visible: page.qPicked >= 0

                Rectangle {
                    width: Theme.px(120)
                    height: Theme.px(38)
                    radius: Theme.px(19)
                    color: Theme.accent
                    Text {
                        anchors.centerIn: parent
                        text: page.qIndex + 1 >= page.quiz.length ? "查看结果" : "下一题"
                        color: "white"
                        font.pixelSize: Theme.fontSm
                    }
                    MouseArea {
                        anchors.fill: parent
                        onClicked: page.nextQuestion()
                    }
                }
            }

            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                visible: page.qIndex + 1 >= page.quiz.length && page.qPicked >= 0
                text: "本轮得分 " + page.qScore + " / " + page.quiz.length
                color: Theme.text
                font.pixelSize: Theme.fontMd
                font.bold: true
            }
        }

        // 测验结果
        Column {
            anchors.centerIn: parent
            spacing: Theme.spaceSm
            visible: page.qDone

            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                text: page.qScore + " / " + page.quiz.length
                color: Theme.accent
                font.pixelSize: Theme.px(42)
                font.bold: true
            }
            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                text: page.qScore === page.quiz.length ? "全对！这些词已经记住了"
                      : (page.qScore * 2 >= page.quiz.length ? "不错，再复习一轮会更牢"
                                                             : "生词还需要多见面，去闪卡复习吧")
                color: Theme.subText
                font.pixelSize: Theme.fontSm
            }
            Row {
                anchors.horizontalCenter: parent.horizontalCenter
                spacing: Theme.spaceSm
                Rectangle {
                    width: Theme.px(112); height: Theme.px(40); radius: Theme.px(20)
                    color: Theme.accent
                    Text { anchors.centerIn: parent; text: "再测一次"; color: "white"; font.pixelSize: Theme.fontSm }
                    MouseArea { anchors.fill: parent; onClicked: page.startQuiz() }
                }
                Rectangle {
                    width: Theme.px(96); height: Theme.px(40); radius: Theme.px(20)
                    color: Theme.cardAlt
                    Text { anchors.centerIn: parent; text: "回到列表"; color: Theme.subText; font.pixelSize: Theme.fontSm }
                    MouseArea { anchors.fill: parent; onClicked: page.mode = "list" }
                }
            }
        }
    }

    // ------------------------------------------------------------------ 局部组件
    component StatBlock: Column {
        property int value: 0
        property string label: ""
        property bool highlight: false
        spacing: 0
        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            text: value
            color: highlight ? Theme.accent : Theme.text
            font.pixelSize: Theme.px(20)
            font.bold: true
        }
        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            text: label
            color: Theme.faintText
            font.pixelSize: Theme.px(10)
        }
    }

    component RatingButton: Rectangle {
        id: rating
        property string label: ""
        property color tint: Theme.accent
        signal clicked()
        width: Theme.px(78)
        height: Theme.px(44)
        radius: Theme.px(22)
        color: Qt.alpha(tint, 0.12)
        border.width: 1
        border.color: Qt.alpha(tint, 0.5)
        Text {
            anchors.centerIn: parent
            text: rating.label
            color: rating.tint
            font.pixelSize: Theme.fontSm
            font.bold: true
        }
        MouseArea {
            anchors.fill: parent
            onClicked: rating.clicked()
        }
    }
}
