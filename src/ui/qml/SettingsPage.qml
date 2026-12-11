import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15

Item {
    id: page
    signal backRequested()
    // 切换学习语言后给用户一个明确反馈（内容异步重载，不提示会以为没生效）
    signal languageSwitched(string name)

    // 更新说明默认折 7 行，长说明点「展开全部」再看
    property bool changelogExpanded: false
    // 安装/复制目录这类结果提示，显示在更新卡片底部，不用弹窗打断
    property string updateNotice: ""
    // 请求打开意见反馈页（由 Main.qml 的 popup 承载）
    signal feedbackRequested()
    // 调试日志预览：展开时才刷新，避免每来一条日志就重排整个设置页。
    property bool logExpanded: false
    property string logText: ""
    function refreshLog() {
        logText = (typeof Log !== "undefined") ? Log.recentText(200) : ""
    }
    onLogExpandedChanged: {
        if (logExpanded)
            refreshLog()
    }
    // 发音引擎：auto / local / edge（与 Speech.ttsEngine 同源，本地缓存驱动 UI 高亮）
    property string ttsEngine: Settings.value("tts/engine", "auto")

    function formatTime(iso) {
        if (!iso)
            return ""
        var d = new Date(iso)
        return isNaN(d.getTime()) ? iso : Qt.formatDateTime(d, "yyyy-MM-dd hh:mm")
    }

    // 添加 RSS 源：只做最基本的形状检查，能不能连上交给阅读页去试
    function addRss() {
        var url = rssInput.text.trim()
        if (url.length === 0)
            return
        if (url.indexOf("http") !== 0)
            url = "https://" + url
        if (url.indexOf(".") < 0) {
            page.updateNotice = "这个地址不像 RSS 源"
            return
        }
        Settings.addRssFeed(url)
        rssInput.text = ""
        page.updateNotice = "已添加：" + Settings.rssFeedLabelFor(url)
    }

    Connections {
        target: Updater

        function onNotice(text) {
            page.updateNotice = text
        }
        function onDownloadFailed(error) {
            page.updateNotice = error
        }
        function onCheckFinished(hasUpdate, message) {
            // 有更新时下面会展开说明，这里不用再重复一句
            page.updateNotice = ""
            if (hasUpdate)
                page.changelogExpanded = false
        }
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
        border.width: 1
        border.color: Theme.line

        RowLayout {
            anchors.fill: parent
            // 全面屏下窗口从屏幕顶端开始画，标题栏要让出状态栏高度，
            // 否则「设置」两个字会被状态栏的时间/电量盖住。
            anchors.topMargin: win.headerInset
            anchors.leftMargin: Theme.spaceSm
            anchors.rightMargin: Theme.spaceMd
            Icon {
                name: "back"
                color: Theme.text
                size: Theme.px(26)
                MouseArea { anchors.fill: parent; onClicked: page.backRequested() }
            }
            Text {
                Layout.fillWidth: true
                text: "设置"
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
        contentHeight: settingsColumn.implicitHeight + Theme.spaceLg
        clip: true

        Column {
            id: settingsColumn
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.margins: Theme.spaceMd
            spacing: Theme.spaceMd

            // 学习语言 ---------------------------------------------------
            Text {
                text: "学习语言"
                color: Theme.accent
                font.pixelSize: Theme.fontSm
                font.bold: true
            }

            Rectangle {
                width: parent.width
                height: languageColumn.implicitHeight + Theme.spaceLg
                radius: Theme.radiusMd
                color: Theme.card
                border.width: 1
                border.color: Theme.line

                Column {
                    id: languageColumn
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    anchors.margins: Theme.spaceMd
                    spacing: Theme.px(8)

                    Text {
                        text: "词库、朗读发音和 CGTN 新闻都会跟着切换"
                        color: Theme.subText
                        font.pixelSize: Theme.fontXs
                        width: parent.width
                        wrapMode: Text.WordWrap
                    }

                    Flow {
                        width: parent.width
                        spacing: Theme.px(6)

                        Repeater {
                            // 与 CGTN 官网一致的五个语种
                            model: [
                                { "code": "fr", "label": "法语" },
                                { "code": "en", "label": "英语" },
                                { "code": "es", "label": "西班牙语" },
                                { "code": "ar", "label": "阿拉伯语" },
                                { "code": "ru", "label": "俄语" }
                            ]
                            delegate: Rectangle {
                                width: langText.implicitWidth + Theme.px(20)
                                height: Theme.px(32)
                                radius: Theme.radiusSm
                                color: Settings.learningLanguage === modelData.code
                                       ? Theme.accent : Theme.cardAlt

                                Text {
                                    id: langText
                                    anchors.centerIn: parent
                                    text: modelData.label
                                    color: Settings.learningLanguage === modelData.code
                                           ? "white" : Theme.subText
                                    font.pixelSize: Theme.fontXs
                                }
                                MouseArea {
                                    anchors.fill: parent
                                    onClicked: {
                                        if (Settings.learningLanguage === modelData.code)
                                            return
                                        Settings.learningLanguage = modelData.code
                                        page.languageSwitched(modelData.label)
                                    }
                                }
                            }
                        }
                    }
                }
            }

            // Appearance -------------------------------------------------
            Text {
                text: "外观"
                color: Theme.accent
                font.pixelSize: Theme.fontSm
                font.bold: true
            }

            Rectangle {
                width: parent.width
                // 标签与选项分成两行：360dp 的手机上原来一行放不下，标签会被选项挤成
                // "主题模"（文字被裁掉一截）。
                height: Theme.px(88)
                radius: Theme.radiusMd
                color: Theme.card
                border.width: 1
                border.color: Theme.line

                Column {
                    anchors.fill: parent
                    anchors.margins: Theme.spaceMd
                    spacing: Theme.px(8)

                    Text {
                        text: "主题模式"
                        color: Theme.text
                        font.pixelSize: Theme.fontMd
                    }
                    Row {
                        spacing: Theme.px(6)
                        Repeater {
                            model: ["跟随系统", "浅色", "深色"]
                            delegate: Rectangle {
                                width: Theme.px(78)
                                height: Theme.px(30)
                                radius: Theme.radiusSm
                                color: Settings.themeMode === index ? Theme.accent : Theme.cardAlt
                                Text {
                                    anchors.centerIn: parent
                                    text: modelData
                                    color: Settings.themeMode === index ? "white" : Theme.subText
                                    font.pixelSize: Theme.fontXs
                                }
                                MouseArea {
                                    anchors.fill: parent
                                    onClicked: Settings.themeMode = index
                                }
                            }
                        }
                    }
                }
            }

            Rectangle {
                width: parent.width
                height: Theme.px(72)
                radius: Theme.radiusMd
                color: Theme.card
                border.width: 1
                border.color: Theme.line

                RowLayout {
                    anchors.fill: parent
                    anchors.margins: Theme.spaceMd
                    Text {
                        text: "字体大小"
                        color: Theme.text
                        font.pixelSize: Theme.fontMd
                    }
                    Item { Layout.fillWidth: true }
                    Rectangle {
                        width: Theme.px(30); height: Theme.px(30); radius: Theme.radiusSm
                        color: Theme.cardAlt
                        Text { anchors.centerIn: parent; text: "-"; color: Theme.text; font.pixelSize: Theme.fontMd }
                        MouseArea { anchors.fill: parent; onClicked: Settings.fontScale = Math.max(0.8, Settings.fontScale - 0.1) }
                    }
                    Text {
                        text: Math.round(Settings.fontScale * 100) + "%"
                        color: Theme.accent
                        font.pixelSize: Theme.fontSm
                        Layout.preferredWidth: Theme.px(48)
                        horizontalAlignment: Text.AlignHCenter
                    }
                    Rectangle {
                        width: Theme.px(30); height: Theme.px(30); radius: Theme.radiusSm
                        color: Theme.cardAlt
                        Text { anchors.centerIn: parent; text: "+"; color: Theme.text; font.pixelSize: Theme.fontMd }
                        MouseArea { anchors.fill: parent; onClicked: Settings.fontScale = Math.min(1.8, Settings.fontScale + 0.1) }
                    }
                }
            }

            // Translation ------------------------------------------------
            Text {
                text: "翻译与学习"
                color: Theme.accent
                font.pixelSize: Theme.fontSm
                font.bold: true
            }

            Rectangle {
                width: parent.width
                height: Theme.px(88)
                radius: Theme.radiusMd
                color: Theme.card
                border.width: 1
                border.color: Theme.line

                Column {
                    anchors.fill: parent
                    anchors.margins: Theme.spaceMd
                    spacing: Theme.px(8)

                    Text {
                        text: "在线翻译源"
                        color: Theme.text
                        font.pixelSize: Theme.fontMd
                    }

                    Row {
                        spacing: Theme.px(6)
                        Repeater {
                            // 只列国内实测可用的源：B站免密钥直连、有道走用户自己的密钥、
                            // MyMemory 免密钥兜底。Google/Libre 国内被拦截，已从 UI 移除
                            // （旧设置值仍由 Translator 自动导向 B站，不会失效）。
                            model: [{ "label": "B站翻译", "v": 4 },
                                    { "label": "有道", "v": 3 },
                                    { "label": "MyMemory", "v": 1 }]
                            delegate: Rectangle {
                                width: Theme.px(66)
                                height: Theme.px(30)
                                radius: Theme.radiusSm
                                color: Settings.translationProvider === modelData.v ? Theme.accent : Theme.cardAlt
                                Text {
                                    anchors.centerIn: parent
                                    text: modelData.label
                                    color: Settings.translationProvider === modelData.v ? "white" : Theme.subText
                                    font.pixelSize: Theme.fontXs
                                }
                                MouseArea {
                                    anchors.fill: parent
                                    onClicked: Settings.translationProvider = modelData.v
                                }
                            }
                        }
                    }
                }
            }

            // 有道智云密钥（可选）。只有在线翻译选「有道」时才显示：
            // 填了走官方 v3 接口，整句翻译质量与速度最好；留空则自动降级。
            Rectangle {
                width: parent.width
                height: youdaoColumn.implicitHeight + Theme.spaceMd * 2
                visible: Settings.translationProvider === 3
                radius: Theme.radiusMd
                color: Theme.card
                border.width: 1
                border.color: Theme.line

                Column {
                    id: youdaoColumn
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    anchors.margins: Theme.spaceMd
                    anchors.leftMargin: Theme.spaceMd
                    anchors.rightMargin: Theme.spaceMd
                    spacing: Theme.px(8)

                    RowLayout {
                        width: parent.width
                        Text {
                            Layout.fillWidth: true
                            text: "有道智云密钥"
                            color: Theme.text
                            font.pixelSize: Theme.fontMd
                        }
                        Rectangle {
                            Layout.preferredWidth: Theme.px(84)
                            Layout.preferredHeight: Theme.px(22)
                            radius: Theme.px(11)
                            readonly property bool ready: Settings.youdaoAppKey.length > 0
                                                         && Settings.youdaoAppSecret.length > 0
                            color: ready ? Theme.accentSoft : Theme.cardAlt
                            Text {
                                anchors.centerIn: parent
                                text: parent.ready ? "已配置" : "未配置"
                                color: parent.ready ? Theme.accent : Theme.faintText
                                font.pixelSize: Theme.fontXs
                            }
                        }
                    }

                    Text {
                        width: parent.width
                        text: "在 openapi.youdao.com 申请「文本翻译」应用，粘贴 appKey / appSecret。留空则自动降级为有道词典 + MyMemory。"
                        color: Theme.faintText
                        font.pixelSize: Theme.fontXs
                        wrapMode: Text.WordWrap
                    }

                    Rectangle {
                        width: parent.width
                        height: Theme.px(38)
                        radius: Theme.radiusSm
                        color: Theme.cardAlt
                        border.width: 1
                        border.color: keyInput.activeFocus ? Theme.accent : Theme.line
                        TextInput {
                            id: keyInput
                            anchors.fill: parent
                            anchors.leftMargin: Theme.spaceSm
                            anchors.rightMargin: Theme.spaceSm
                            verticalAlignment: TextInput.AlignVCenter
                            color: Theme.text
                            font.pixelSize: Theme.fontSm
                            selectByMouse: true
                            clip: true
                            text: Settings.youdaoAppKey
                            onEditingFinished: Settings.youdaoAppKey = text.trim()
                            Text {
                                anchors.verticalCenter: parent.verticalCenter
                                visible: keyInput.text.length === 0
                                text: "appKey"
                                color: Theme.faintText
                                font.pixelSize: Theme.fontSm
                            }
                        }
                    }

                    Rectangle {
                        width: parent.width
                        height: Theme.px(38)
                        radius: Theme.radiusSm
                        color: Theme.cardAlt
                        border.width: 1
                        border.color: secretInput.activeFocus ? Theme.accent : Theme.line
                        TextInput {
                            id: secretInput
                            anchors.fill: parent
                            anchors.leftMargin: Theme.spaceSm
                            anchors.rightMargin: Theme.spaceSm
                            verticalAlignment: TextInput.AlignVCenter
                            color: Theme.text
                            font.pixelSize: Theme.fontSm
                            selectByMouse: true
                            clip: true
                            echoMode: TextInput.Password
                            text: Settings.youdaoAppSecret
                            onEditingFinished: Settings.youdaoAppSecret = text.trim()
                            Text {
                                anchors.verticalCenter: parent.verticalCenter
                                visible: secretInput.text.length === 0
                                text: "appSecret"
                                color: Theme.faintText
                                font.pixelSize: Theme.fontSm
                            }
                        }
                    }
                }
            }

            // 阅读 RSS 源 ------------------------------------------------
            Text {
                text: "阅读 RSS 源"
                color: Theme.accent
                font.pixelSize: Theme.fontSm
                font.bold: true
            }

            Rectangle {
                width: parent.width
                height: rssColumn.implicitHeight + Theme.spaceMd * 2
                radius: Theme.radiusMd
                color: Theme.card
                border.width: 1
                border.color: Theme.line

                Column {
                    id: rssColumn
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    anchors.leftMargin: Theme.spaceMd
                    anchors.rightMargin: Theme.spaceMd
                    spacing: Theme.px(8)

                    RowLayout {
                        width: parent.width
                        Text {
                            Layout.fillWidth: true
                            text: "自定义订阅源"
                            color: Theme.text
                            font.pixelSize: Theme.fontMd
                        }
                        Text {
                            text: "恢复默认"
                            color: Theme.accent
                            font.pixelSize: Theme.fontXs
                            MouseArea {
                                anchors.fill: parent
                                anchors.margins: -Theme.px(6)
                                cursorShape: Qt.PointingHandCursor
                                onClicked: Settings.resetRssFeeds()
                            }
                        }
                    }

                    Text {
                        width: parent.width
                        text: "加进来的源会出现在「阅读」页：先用标题和导语即时成文，"
                              + "打开后再抓正文全文，逐段翻译、朗读。"
                        color: Theme.faintText
                        font.pixelSize: Theme.fontXs
                        wrapMode: Text.WordWrap
                    }

                    Text {
                        visible: Settings.rssFeeds.length === 0
                        text: "还没有订阅源，添加一个试试（例如 https://www.france24.com/fr/culture/rss）"
                        color: Theme.faintText
                        font.pixelSize: Theme.fontXs
                        wrapMode: Text.WordWrap
                        width: parent.width
                    }

                    Repeater {
                        model: Settings.rssFeeds
                        delegate: RowLayout {
                            width: parent.width
                            spacing: Theme.spaceSm

                            Column {
                                Layout.fillWidth: true
                                spacing: Theme.px(2)
                                Text {
                                    text: Settings.rssFeedLabelFor(modelData)
                                    color: Theme.text
                                    font.pixelSize: Theme.fontSm
                                    elide: Text.ElideRight
                                    width: parent.width
                                }
                                Text {
                                    text: modelData
                                    color: Theme.faintText
                                    font.pixelSize: Theme.fontXs
                                    elide: Text.ElideMiddle
                                    width: parent.width
                                }
                            }

                            Rectangle {
                                Layout.preferredWidth: Theme.px(52)
                                Layout.preferredHeight: Theme.px(28)
                                radius: Theme.radiusSm
                                color: Theme.cardAlt
                                border.width: 1
                                border.color: Theme.line
                                Text {
                                    anchors.centerIn: parent
                                    text: "删除"
                                    color: Theme.subText
                                    font.pixelSize: Theme.fontXs
                                }
                                MouseArea {
                                    anchors.fill: parent
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: Settings.removeRssFeed(modelData)
                                }
                            }
                        }
                    }

                    RowLayout {
                        width: parent.width
                        spacing: Theme.spaceSm

                        Rectangle {
                            Layout.fillWidth: true
                            Layout.preferredHeight: Theme.px(38)
                            radius: Theme.radiusSm
                            color: Theme.cardAlt
                            border.width: 1
                            border.color: rssInput.activeFocus ? Theme.accent : Theme.line
                            TextInput {
                                id: rssInput
                                anchors.fill: parent
                                anchors.leftMargin: Theme.spaceSm
                                anchors.rightMargin: Theme.spaceSm
                                verticalAlignment: TextInput.AlignVCenter
                                color: Theme.text
                                font.pixelSize: Theme.fontSm
                                selectByMouse: true
                                clip: true
                                inputMethodHints: Qt.ImhUrlCharactersOnly | Qt.ImhNoAutoUppercase
                                onAccepted: page.addRss()
                                Text {
                                    anchors.verticalCenter: parent.verticalCenter
                                    visible: rssInput.text.length === 0
                                    text: "粘贴 RSS 地址，回车添加"
                                    color: Theme.faintText
                                    font.pixelSize: Theme.fontSm
                                }
                            }
                        }

                        Rectangle {
                            Layout.preferredWidth: Theme.px(64)
                            Layout.preferredHeight: Theme.px(38)
                            radius: Theme.radiusSm
                            color: Theme.accent
                            Text {
                                anchors.centerIn: parent
                                text: "添加"
                                color: "white"
                                font.pixelSize: Theme.fontSm
                                font.bold: true
                            }
                            MouseArea {
                                anchors.fill: parent
                                cursorShape: Qt.PointingHandCursor
                                onClicked: page.addRss()
                            }
                        }
                    }
                }
            }

            ToggleRow {
                width: parent.width
                label: "进入文章时自动逐句翻译"
                checked: Settings.autoTranslateSentences
                onToggled: Settings.autoTranslateSentences = checked
            }
            ToggleRow {
                width: parent.width
                label: "单词弹窗显示音标"
                checked: Settings.showPhonetic
                onToggled: Settings.showPhonetic = checked
            }

            // 发音人：系统 TTS，离线、毫秒级响应。没有法语发音人时给出提示。
            Rectangle {
                width: parent.width
                height: voiceColumn.implicitHeight + Theme.spaceMd * 2
                radius: Theme.radiusMd
                color: Theme.card
                border.width: 1
                border.color: Theme.line

                Column {
                    id: voiceColumn
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    anchors.leftMargin: Theme.spaceMd
                    anchors.rightMargin: Theme.spaceMd
                    spacing: Theme.px(8)

                    RowLayout {
                        width: parent.width
                        Text {
                            Layout.fillWidth: true
                            text: "发音人"
                            color: Theme.text
                            font.pixelSize: Theme.fontMd
                        }
                        Text {
                            text: {
                                if (page.ttsEngine === "edge")
                                    return "Edge 神经语音 · 在线"
                                if (page.ttsEngine === "local")
                                    return Speech.hasVoice ? "系统语音 · 离线" : "无" + Settings.languageName + "语音包"
                                return Speech.hasVoice ? "系统优先 · 缺语音包走在线" : "本机缺语音包 · 走 Edge 在线"
                            }
                            color: Speech.hasVoice || page.ttsEngine === "edge" ? Theme.faintText : Theme.live
                            font.pixelSize: Theme.fontXs
                        }
                    }

                    // 发音引擎：自动（默认）/ 本机 / Edge 在线
                    Row {
                        width: parent.width
                        spacing: Theme.px(6)

                        Repeater {
                            model: [
                                { key: "auto", label: "自动" },
                                { key: "local", label: "仅本机" },
                                { key: "edge", label: "Edge 在线" }
                            ]
                            delegate: Rectangle {
                                width: engLabel.implicitWidth + Theme.px(20)
                                height: Theme.px(28)
                                radius: Theme.radiusSm
                                color: page.ttsEngine === modelData.key ? Theme.accent : Theme.cardAlt
                                Text {
                                    id: engLabel
                                    anchors.centerIn: parent
                                    text: modelData.label
                                    color: page.ttsEngine === modelData.key ? "white" : Theme.subText
                                    font.pixelSize: Theme.fontXs
                                }
                                MouseArea {
                                    anchors.fill: parent
                                    onClicked: {
                                        page.ttsEngine = modelData.key
                                        Settings.setValue("tts/engine", modelData.key)
                                        Speech.ttsEngine = modelData.key
                                    }
                                }
                            }
                        }
                    }

                    Row {
                        width: parent.width
                        spacing: Theme.px(6)
                        visible: Speech.voices.length > 0

                        Repeater {
                            model: Speech.voices
                            delegate: Rectangle {
                                width: Math.min(Theme.px(190), voiceLabel.implicitWidth + Theme.px(20))
                                height: Theme.px(28)
                                radius: Theme.radiusSm
                                clip: true
                                color: Speech.voice === modelData ? Theme.accent : Theme.cardAlt
                                Text {
                                    id: voiceLabel
                                    anchors.centerIn: parent
                                    width: parent.width - Theme.px(12)
                                    text: modelData
                                    color: Speech.voice === modelData ? "white" : Theme.subText
                                    font.pixelSize: Theme.fontXs
                                    elide: Text.ElideMiddle
                                    horizontalAlignment: Text.AlignHCenter
                                }
                                MouseArea {
                                    anchors.fill: parent
                                    onClicked: Speech.voice = modelData
                                }
                            }
                        }
                    }

                    Text {
                        width: parent.width
                        visible: !Speech.hasVoice && page.ttsEngine !== "edge"
                        text: Qt.platform.os === "windows"
                              ? "未检测到" + Settings.languageName + "语音：设置 → 时间和语言 → 语音 → 添加语音；或选择 Edge 在线语音（需网络）。"
                              : "未检测到" + Settings.languageName + "语音：请在系统「文字转语音」设置里安装"
                                + Settings.languageName + "语音数据，或选择 Edge 在线语音（需网络）。"
                        color: Theme.live
                        font.pixelSize: Theme.fontXs
                        wrapMode: Text.WordWrap
                    }

                    Text {
                        width: parent.width
                        visible: page.ttsEngine === "edge"
                        text: "使用微软 Edge 神经语音（Denise、Elvira 等，音质远好于本机语音），朗读时需要联网。"
                        color: Theme.faintText
                        font.pixelSize: Theme.fontXs
                        wrapMode: Text.WordWrap
                    }
                }
            }

            // Playback ---------------------------------------------------
            Text {
                text: "播放"
                color: Theme.accent
                font.pixelSize: Theme.fontSm
                font.bold: true
            }

            ToggleRow {
                width: parent.width
                label: "关闭窗口时后台播放"
                checked: Settings.backgroundPlay
                onToggled: Settings.backgroundPlay = checked
            }

            Rectangle {
                width: parent.width
                height: Theme.px(72)
                radius: Theme.radiusMd
                color: Theme.card
                border.width: 1
                border.color: Theme.line

                RowLayout {
                    anchors.fill: parent
                    anchors.margins: Theme.spaceMd
                    Text {
                        text: "音量"
                        color: Theme.text
                        font.pixelSize: Theme.fontMd
                    }
                    Slider {
                        Layout.fillWidth: true
                        from: 0
                        to: 1
                        stepSize: 0.01
                        value: Settings.volume
                        // onMoved 只在用户拖动时触发；onValueChanged 在初始绑定
                        // 求值时也会触发一次回写，且拖动会打断 value 的绑定。
                        onMoved: Settings.volume = value
                        background: Rectangle {
                            anchors.verticalCenter: parent.verticalCenter
                            width: parent.width
                            height: Theme.px(4)
                            radius: Theme.px(2)
                            color: Theme.line
                        }
                        handle: Rectangle {
                            x: parent.leftPadding + parent.visualPosition * (parent.availableWidth - width)
                            y: parent.topPadding + parent.availableHeight / 2 - height / 2
                            width: Theme.px(18); height: Theme.px(18)
                            radius: Theme.px(9)
                            color: Theme.accent
                        }
                    }
                    Text {
                        text: Math.round(Settings.volume * 100) + "%"
                        color: Theme.faintText
                        font.pixelSize: Theme.fontXs
                    }
                }
            }

            // Debug -------------------------------------------------------
            Text {
                text: "调试"
                color: Theme.accent
                font.pixelSize: Theme.fontSm
                font.bold: true
            }

            ToggleRow {
                width: parent.width
                label: "写入日志文件"
                checked: Settings.logToFile
                onToggled: Settings.logToFile = checked
            }

            Text {
                width: parent.width
                text: Settings.logToFile
                      ? "完整调试日志（含播放/网络/音频焦点）写入："
                        + (typeof Log !== "undefined" && Log.filePath ? Log.filePath() : "应用数据目录/furui.log")
                        + "。单文件上限 8 MB，超限只保留最近一段。"
                      : "已关闭详细调试日志；播放错误、异常等警告仍会记录，方便反馈问题时排查。"
                color: Theme.faintText
                font.pixelSize: Theme.fontXs
                lineHeight: 1.4
                wrapMode: Text.WrapAnywhere
            }

            // 最近日志预览：不用连电脑也能在手机上看到刚才发生了什么。
            Rectangle {
                width: parent.width
                height: Theme.px(46)
                radius: Theme.radiusMd
                color: Theme.card
                border.width: 1
                border.color: Theme.line

                Row {
                    anchors.fill: parent
                    anchors.leftMargin: Theme.spaceMd
                    anchors.rightMargin: Theme.spaceMd
                    spacing: Theme.px(10)

                    Text {
                        anchors.verticalCenter: parent.verticalCenter
                        width: parent.width - clearLog.width - Theme.px(70)
                        text: page.logExpanded ? "最近日志（点右侧收起）" : "查看最近日志"
                        color: Theme.text
                        font.pixelSize: Theme.fontSm
                        elide: Text.ElideRight
                    }

                    Text {
                        id: clearLog
                        anchors.verticalCenter: parent.verticalCenter
                        visible: page.logExpanded
                        text: "清空"
                        color: Theme.accent
                        font.pixelSize: Theme.fontXs
                        MouseArea {
                            anchors.fill: parent
                            anchors.margins: -Theme.px(8)
                            onClicked: {
                                if (typeof Log !== "undefined")
                                    Log.clear()
                                page.logExpanded = false
                            }
                        }
                    }

                    Text {
                        anchors.verticalCenter: parent.verticalCenter
                        width: Theme.px(48)
                        horizontalAlignment: Text.AlignRight
                        text: page.logExpanded ? "收起" : "展开"
                        color: Theme.accent
                        font.pixelSize: Theme.fontXs
                        MouseArea {
                            anchors.fill: parent
                            anchors.margins: -Theme.px(8)
                            onClicked: page.logExpanded = !page.logExpanded
                        }
                    }
                }

                MouseArea {
                    anchors.fill: parent
                    // 只有左半边（标题区域）响应整行点击，右侧「清空/展开」用各自热区
                    width: parent.width - Theme.px(150)
                    onClicked: page.logExpanded = !page.logExpanded
                }
            }

            Rectangle {
                width: parent.width
                height: page.logExpanded ? Theme.px(210) : 0
                visible: page.logExpanded
                radius: Theme.radiusMd
                color: Theme.cardAlt
                border.width: 1
                border.color: Theme.line
                clip: true

                Flickable {
                    anchors.fill: parent
                    anchors.margins: Theme.px(10)
                    clip: true
                    contentWidth: width
                    contentHeight: logEdit.contentHeight
                    boundsBehavior: Flickable.StopAtBounds

                    TextEdit {
                        id: logEdit
                        width: parent.width
                        readOnly: true
                        selectByMouse: true
                        text: page.logText
                        color: Theme.subText
                        font.pixelSize: Theme.fontXs
                        font.family: "monospace"
                        wrapMode: TextEdit.WrapAnywhere
                    }

                    ScrollBar.vertical: ScrollBar { }
                }
            }

            Connections {
                target: typeof Log !== "undefined" ? Log : null
                function onLogAppended() {
                    if (page.logExpanded)
                        page.refreshLog()
                }
            }

            // Update -------------------------------------------------------
            Text {
                text: "更新"
                color: Theme.accent
                font.pixelSize: Theme.fontSm
                font.bold: true
            }

            Rectangle {
                id: updateCard
                width: parent.width
                radius: Theme.radiusMd
                color: Theme.card
                border.width: 1
                border.color: Theme.line
                height: updateColumn.height + Theme.px(28)

                // 「已是最新」和「拉不到清单」必须分得开，否则断网时也会写「已是最新版本」
                readonly property string stage: Updater.stage
                readonly property string statusText: {
                    if (Updater.checking)
                        return "正在检查更新…"
                    if (stage === "probing")
                        return "正在选择下载线路…"
                    if (stage === "downloading")
                        return Updater.progress >= 0
                               ? "正在下载更新 %1%".arg(Updater.progress)
                               : "正在下载更新…"
                    // 第二段：下载已落盘，正在和 GitHub 官方 digest 比对
                    if (stage === "verifying")
                        return Updater.verifyProgress >= 0
                               ? "正在校验更新包 %1%".arg(Updater.verifyProgress)
                               : "正在校验更新包…"
                    if (stage === "ready")
                        return "校验通过，正在调用系统安装…"
                    if (stage === "failed" && Updater.lastResult.length > 0)
                        return Updater.lastResult
                    if (Updater.downloadedPath.length > 0)
                        return "更新包已下载，点「安装更新」继续"
                    if (Updater.hasUpdate)
                        return "发现新版本 v" + Updater.remoteVersion
                    return Updater.lastResult.length > 0 ? Updater.lastResult : "尚未检查"
                }

                // 字节数转人类可读（下载段右侧显示「31.7 MB / 31.7 MB」）
                function fmtSize(n) {
                    if (!n || n <= 0) return "—"
                    if (n >= 1048576) return (n / 1048576).toFixed(1) + " MB"
                    if (n >= 1024) return (n / 1024).toFixed(0) + " KB"
                    return n + " B"
                }

                Column {
                    id: updateColumn
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.margins: Theme.px(14)
                    spacing: Theme.px(12)

                    Item {
                        width: parent.width
                        height: Math.max(updLabels.height, checkBtn.height)

                        Column {
                            id: updLabels
                            anchors.left: parent.left
                            anchors.verticalCenter: parent.verticalCenter
                            width: parent.width - Theme.px(104)
                            spacing: Theme.px(3)

                            Text {
                                text: "福瑞外语 v" + AppVersion
                                color: Theme.text
                                font.pixelSize: Theme.fontSm
                                font.bold: true
                            }
                            Text {
                                width: parent.width
                                text: updateCard.statusText
                                color: Updater.hasUpdate ? Theme.accent
                                                         : (Updater.checking || Updater.downloading
                                                            ? Theme.text : Theme.faintText)
                                font.pixelSize: Theme.fontXs
                                wrapMode: Text.Wrap
                            }
                        }

                        Rectangle {
                            id: checkBtn
                            width: Theme.px(88)
                            height: Theme.px(32)
                            radius: height / 2
                            anchors.right: parent.right
                            anchors.verticalCenter: parent.verticalCenter
                            enabled: !Updater.checking && !Updater.downloading
                            opacity: enabled ? 1 : 0.45
                            color: Theme.cardAlt
                            border.width: 1
                            border.color: Theme.line

                            Text {
                                anchors.centerIn: parent
                                text: Updater.checking ? "检查中…" : "检查更新"
                                color: Theme.text
                                font.pixelSize: Theme.fontXs
                            }

                            MouseArea {
                                anchors.fill: parent
                                enabled: parent.enabled
                                onClicked: Updater.checkForUpdates()
                            }
                        }
                    }

                    Item {
                        width: parent.width
                        height: Math.max(autoUpdLabels.height, autoUpdSwitch.height)

                        Column {
                            id: autoUpdLabels
                            anchors.left: parent.left
                            anchors.verticalCenter: parent.verticalCenter
                            width: parent.width - Theme.px(70)
                            spacing: Theme.px(3)

                            Text {
                                text: "启动时自动检查"
                                color: Theme.text
                                font.pixelSize: Theme.fontSm
                            }
                            Text {
                                width: parent.width
                                text: "只读取 GitHub 上的版本清单，不上报任何信息；有更新也不弹窗打扰"
                                color: Theme.faintText
                                font.pixelSize: Theme.fontXs
                                wrapMode: Text.Wrap
                            }
                        }

                        Rectangle {
                            id: autoUpdSwitch
                            anchors.right: parent.right
                            anchors.verticalCenter: parent.verticalCenter
                            width: Theme.px(44)
                            height: Theme.px(24)
                            radius: Theme.px(12)
                            color: Settings.autoCheckUpdate ? Theme.accent : Theme.cardAlt

                            Rectangle {
                                width: Theme.px(20)
                                height: Theme.px(20)
                                radius: Theme.px(10)
                                color: "white"
                                x: Settings.autoCheckUpdate
                                   ? parent.width - width - Theme.px(2) : Theme.px(2)
                                anchors.verticalCenter: parent.verticalCenter
                                Behavior on x { NumberAnimation { duration: 140 } }
                            }

                            MouseArea {
                                anchors.fill: parent
                                onClicked: Settings.autoCheckUpdate = !Settings.autoCheckUpdate
                            }
                        }
                    }

                    Text {
                        width: parent.width
                        visible: Settings.lastCheckAt.length > 0
                        text: "上次检查：" + page.formatTime(Settings.lastCheckAt)
                              + " · " + Updater.platformName
                        color: Theme.faintText
                        font.pixelSize: Theme.fontXs
                        wrapMode: Text.Wrap
                    }

                    // 有新版本 / 已下载时才展开下面这块
                    Column {
                        width: parent.width
                        spacing: Theme.px(10)
                        visible: Updater.hasUpdate || Updater.downloadedPath.length > 0

                        Rectangle {
                            width: parent.width
                            height: 1
                            color: Theme.line
                        }

                        Text {
                            text: "更新说明"
                            color: Theme.text
                            font.pixelSize: Theme.fontSm
                        }

                        Text {
                            id: changelogText
                            width: parent.width
                            text: Updater.changelog.length > 0 ? Updater.changelog
                                                               : "该版本未提供说明"
                            color: Theme.subText
                            font.pixelSize: Theme.fontXs
                            lineHeight: 1.5
                            wrapMode: Text.Wrap
                            elide: Text.ElideRight
                            maximumLineCount: page.changelogExpanded ? 1000 : 7
                        }

                        Text {
                            // maximumLineCount 会把 lineCount 限制在 7，判断截断要用 truncated
                            visible: changelogText.truncated || page.changelogExpanded
                            text: page.changelogExpanded ? "收起" : "展开全部"
                            color: Theme.accent
                            font.pixelSize: Theme.fontXs

                            MouseArea {
                                anchors.fill: parent
                                anchors.margins: -Theme.px(6)
                                onClicked: page.changelogExpanded = !page.changelogExpanded
                            }
                        }

                        // 单根进度条，与福瑞音乐 reference/furuimusic 一致：
                        // visible=downloading||verifying||downloadedPath；value=progress；总大小未知时 indeterminate
                        ProgressBar {
                            width: parent.width
                            visible: Updater.downloading || Updater.verifying
                                     || Updater.downloadedPath.length > 0
                            from: 0
                            to: 100
                            value: Updater.progress >= 0 ? Updater.progress : 0
                            indeterminate: Updater.downloading && Updater.progress < 0
                        }

                        Row {
                            spacing: Theme.px(8)

                            Rectangle {
                                id: actionBtn
                                width: Theme.px(96)
                                height: Theme.px(34)
                                radius: height / 2
                                // 校验中不给点：正在比对哈希，这时重新下载会把文件删掉，
                                // 校验线程读到一半就没数据了
                                color: Updater.verifying ? Theme.faintText : Theme.accent

                                Text {
                                    anchors.centerIn: parent
                                    text: Updater.verifying ? "校验中…"
                                          : Updater.downloadedPath.length > 0 ? "安装更新"
                                          : (Updater.downloading || Updater.stage === "probing")
                                            ? "重新下载"
                                            : "下载更新"
                                    color: "white"
                                    font.pixelSize: Theme.fontSm
                                }

                                MouseArea {
                                    anchors.fill: parent
                                    // 下载中点主按钮＝重新下载（作废旧请求从头来）：
                                    // 线路卡死或断网时用户必须能自救
                                    enabled: !Updater.verifying
                                             && (Updater.hasUpdate
                                                 || Updater.downloadedPath.length > 0
                                                 || Updater.downloading)
                                    onClicked: {
                                        if (Updater.downloadedPath.length > 0)
                                            Updater.installUpdate()
                                        else
                                            Updater.downloadUpdate()
                                    }
                                }
                            }

                            Rectangle {
                                width: Theme.px(64)
                                height: Theme.px(34)
                                radius: height / 2
                                visible: Updater.downloading || Updater.verifying
                                color: Theme.cardAlt
                                border.width: 1
                                border.color: Theme.line

                                Text {
                                    anchors.centerIn: parent
                                    text: "取消"
                                    color: Theme.subText
                                    font.pixelSize: Theme.fontXs
                                }

                                MouseArea {
                                    anchors.fill: parent
                                    onClicked: Updater.cancelDownload()
                                }
                            }

                            // 车机禁止应用内安装时的退路：把包复制到公共「下载」目录，
                            // 再用系统文件管理器手动装（桌面版复制到系统下载目录）
                            Rectangle {
                                width: Theme.px(112)
                                height: Theme.px(34)
                                radius: height / 2
                                visible: !Updater.downloading && !Updater.verifying
                                         && Updater.downloadedPath.length > 0
                                color: Theme.cardAlt
                                border.width: 1
                                border.color: Theme.line

                                Text {
                                    anchors.centerIn: parent
                                    text: "复制到下载目录"
                                    color: Theme.subText
                                    font.pixelSize: Theme.fontXs
                                }

                                MouseArea {
                                    anchors.fill: parent
                                    onClicked: Updater.copyToDownloads()
                                }
                            }

                            // 桌面端才有「打开所在目录」的意义（Android 私有目录进不去，
                            // 上一步的复制已经解决了这个问题）
                            Rectangle {
                                width: Theme.px(96)
                                height: Theme.px(34)
                                radius: height / 2
                                visible: Qt.platform.os !== "android"
                                         && !Updater.downloading && !Updater.verifying
                                         && Updater.downloadedPath.length > 0
                                color: Theme.cardAlt
                                border.width: 1
                                border.color: Theme.line

                                Text {
                                    anchors.centerIn: parent
                                    text: "打开所在目录"
                                    color: Theme.subText
                                    font.pixelSize: Theme.fontXs
                                }

                                MouseArea {
                                    anchors.fill: parent
                                    onClicked: Updater.openDownloadFolder()
                                }
                            }
                        }

                        // 复制结果：把实际文件名（系统可能加 (1)(2) 后缀）告诉用户，
                        // 否则他去文件管理器里找不到同名文件
                        Text {
                            width: parent.width
                            visible: Updater.copiedName.length > 0
                            text: "已在「下载」目录：" + Updater.copiedName
                            color: Theme.accent
                            font.pixelSize: Theme.fontXs
                            wrapMode: Text.WrapAnywhere
                        }
                    }

                    Text {
                        width: parent.width
                        visible: page.updateNotice.length > 0
                        text: page.updateNotice
                        color: Theme.subText
                        font.pixelSize: Theme.fontXs
                        wrapMode: Text.WrapAnywhere
                    }
                }
            }

            // Support me --------------------------------------------------
            Text {
                text: "支持一下"
                color: Theme.accent
                font.pixelSize: Theme.fontSm
                font.bold: true
            }

            Rectangle {
                id: supportCard
                width: parent.width
                radius: Theme.radiusMd
                color: Theme.card
                border.width: 1
                border.color: Theme.line
                height: supportCol.height + Theme.px(28)

                // wechat / alipay：原始收款码是带文案的竖版海报，两张叠放
                // 会把设置页撑得过长，用切换按钮一次只显示一张。
                property string channel: "wechat"

                Column {
                    id: supportCol
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.margins: Theme.px(14)
                    spacing: Theme.px(12)

                    Text {
                        width: parent.width
                        text: "福瑞外语一直免费更新。如果它帮到了你，欢迎请我喝杯咖啡——你的支持，是我继续维护下去的动力。"
                        color: Theme.subText
                        font.pixelSize: Theme.fontXs
                        lineHeight: 1.6
                        wrapMode: Text.Wrap
                    }

                    Row {
                        anchors.horizontalCenter: parent.horizontalCenter
                        spacing: Theme.px(10)

                        Rectangle {
                            width: Theme.px(104)
                            height: Theme.px(34)
                            radius: height / 2
                            color: supportCard.channel === "wechat"
                                   ? Theme.accent : Theme.cardAlt
                            border.width: 1
                            border.color: supportCard.channel === "wechat"
                                          ? Theme.accent : Theme.line
                            Text {
                                anchors.centerIn: parent
                                text: "微信支付"
                                color: supportCard.channel === "wechat"
                                       ? "white" : Theme.subText
                                font.pixelSize: Theme.fontXs
                            }
                            MouseArea {
                                anchors.fill: parent
                                onClicked: supportCard.channel = "wechat"
                            }
                        }

                        Rectangle {
                            width: Theme.px(104)
                            height: Theme.px(34)
                            radius: height / 2
                            color: supportCard.channel === "alipay"
                                   ? Theme.accent : Theme.cardAlt
                            border.width: 1
                            border.color: supportCard.channel === "alipay"
                                          ? Theme.accent : Theme.line
                            Text {
                                anchors.centerIn: parent
                                text: "支付宝"
                                color: supportCard.channel === "alipay"
                                       ? "white" : Theme.subText
                                font.pixelSize: Theme.fontXs
                            }
                            MouseArea {
                                anchors.fill: parent
                                onClicked: supportCard.channel = "alipay"
                            }
                        }
                    }

                    // 按原图比例显示，PreserveAspectFit 保证二维码不拉伸、logo 不被裁。
                    Image {
                        id: supportPoster
                        anchors.horizontalCenter: parent.horizontalCenter
                        width: Math.min(parent.width, Theme.px(260))
                        height: width * (supportCard.channel === "wechat" ? 1.360 : 1.500)
                        fillMode: Image.PreserveAspectFit
                        smooth: true
                        source: supportCard.channel === "wechat"
                                ? "qrc:/support/wechatpay.jpg" : "qrc:/support/aipay.jpg"
                    }

                    Text {
                        width: parent.width
                        text: "截图后打开对应 App 扫一扫即可"
                        color: Theme.faintText
                        font.pixelSize: Theme.fontXs
                        horizontalAlignment: Text.AlignHCenter
                    }
                }
            }

            // 意见反馈入口
            Rectangle {
                width: parent.width
                height: Theme.px(52)
                radius: Theme.radiusMd
                color: Theme.card
                border.width: 1
                border.color: Theme.line

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: Theme.spaceMd
                    anchors.rightMargin: Theme.spaceMd
                    spacing: Theme.spaceSm

                    Column {
                        Layout.fillWidth: true
                        spacing: Theme.px(2)
                        Text {
                            text: "意见反馈"
                            color: Theme.text
                            font.pixelSize: Theme.fontSm
                            font.bold: true
                        }
                        Text {
                            text: "写想法 / 附照片 / 带日志，发邮件给我"
                            color: Theme.faintText
                            font.pixelSize: Theme.fontXs
                        }
                    }
                    Text {
                        text: "›"
                        color: Theme.faintText
                        font.pixelSize: Theme.fontLg
                    }
                }
                MouseArea { anchors.fill: parent; onClicked: page.feedbackRequested() }
            }

            Text {
                width: parent.width
                text: "福瑞外语 v" + AppVersion + "  ·  参考 CGTN 界面设计"
                color: Theme.faintText
                font.pixelSize: Theme.fontXs
                horizontalAlignment: Text.AlignHCenter
                topPadding: Theme.spaceMd
            }
        }
    }
}
