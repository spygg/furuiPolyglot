import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import QtQuick.Window 2.15
import QtMultimedia

ApplicationWindow {
    id: win
    visible: true
    readonly property bool isAndroid: Qt.platform.os === "android"
    readonly property bool isMac: Qt.platform.os === "osx"
    // Windows / Linux 桌面用自绘标题栏：去掉系统边框后窗口更干净，
    // 也避免深色主题下顶栏出现一条系统色。macOS 保留原生红绿灯与圆角。
    readonly property bool frameless: !isAndroid && !isMac
    // 手机竖屏（约 360dp）放不下完整报头：隐藏搜索胶囊与 TV 图标。
    readonly property bool compactHeader: width < Theme.px(680)

    // Android 全面屏：状态栏 / 手势条高度由 Java 侧回传，QML 自己留白，
    // 内容因此可以画到状态栏下面（不再整体下移一条黑边）。
    readonly property int topInset: Platform.topInset
    readonly property int bottomInset: Platform.bottomInset

    width: 1180
    height: 780
    minimumWidth: isAndroid ? 0 : 900
    minimumHeight: isAndroid ? 0 : 620
    title: "福瑞法语 · 法语学习"
    color: Theme.bg
    flags: frameless ? (Qt.Window | Qt.FramelessWindowHint) : Qt.Window

    property string currentTab: {
        const saved = Settings.lastTab || "home"
        return ["home", "read", "watch", "vocab"].indexOf(saved) >= 0 ? saved : "home"
    }
    property string searchText: ""
    property string mediaUrl: ""
    property string mediaTitle: ""
    property string mediaKind: ""
    property string mediaId: ""
    property var mediaMirrors: []
    property int mediaMirrorIndex: 0
    property bool videoMode: false
    property bool videoFullscreen: false
    property bool playing: player.playbackState === MediaPlayer.PlayingState
    property int wordRequestSeq: 1000

    // 16:9 舞台停靠在「观看」页顶部（CGTN 电视页布局），全屏时盖住整个内容区。
    readonly property bool stageVisible: videoMode && currentTab === "watch"
    property int watchTab: 0
    // 被其它应用抢焦点时我们暂停；短暂丢失（来电/导航）恢复后自动续播。
    property bool resumeAfterFocus: false

    onCurrentTabChanged: {
        Settings.lastTab = currentTab
        win.videoFullscreen = false
    }

    // 后台播放：隐藏窗口后 QML 引擎与 MediaPlayer 仍然存活，直播不断。
    // Android 上 back 键映射到 close 事件：先退全屏/弹窗，再决定是否退到后台。
    onClosing: function(close) {
        if (win.videoFullscreen) {
            close.accepted = false
            win.videoFullscreen = false
            return
        }
        if (radioFull.visible) {
            close.accepted = false
            radioFull.visible = false
            return
        }
        for (let i = 0; i < popups.length; ++i) {
            if (popups[i].opened) {
                close.accepted = false
                popups[i].close()
                return
            }
        }
        if (Settings.backgroundPlay && win.mediaUrl !== "" && (isAndroid || Tray.available)) {
            close.accepted = false
            if (isAndroid) {
                Tray.moveToBackground()
                toast.show("已切到后台，播放继续", "info")
            } else {
                Tray.hideWindow()
                toast.show("已最小化到托盘，播放继续", "info")
            }
        } else {
            Settings.sync()
        }
    }

    readonly property var popups: [readerPopup, articlePopup, searchPopup, settingsPopup]

    function tabIndex(name) {
        if (name === "read") return 1
        if (name === "watch") return 2
        if (name === "vocab") return 3
        return 0
    }

    function toggleMaximized() {
        if (visibility === Window.Maximized)
            showNormal()
        else
            showMaximized()
    }

    function openSearch(query) {
        searchPage.query = query || ""
        searchPopup.open()
        searchPage.focusField()
    }

    function playChannel(channel, kind) {
        const url = channel.url || ""
        if (!url) {
            toast.show("暂无播放地址", "error")
            return
        }
        win.mediaMirrors = channel.urls && channel.urls.length > 0 ? channel.urls : [url]
        win.mediaMirrorIndex = 0
        startPlayback(url, channel, kind)
    }

    function startPlayback(url, channel, kind) {
        win.mediaUrl = url
        win.mediaTitle = channel.name || channel.title || ""
        win.mediaKind = kind
        win.mediaId = channel.id || ""
        win.videoMode = kind !== "radio"
        win.videoFullscreen = false
        player.source = url
        player.play()
        Tray.setNowPlaying(win.mediaTitle, kind === "radio" ? "广播直播" : "电视直播")
        toast.show((kind === "radio" ? "正在收听：" : "正在播放：") + win.mediaTitle, "success")
    }

    // 直播源失效时自动换下一条镜像线路；都失败才提示。
    function tryNextMirror() {
        if (win.mediaMirrorIndex + 1 >= win.mediaMirrors.length)
            return false
        ++win.mediaMirrorIndex
        const url = win.mediaMirrors[win.mediaMirrorIndex]
        win.mediaUrl = url
        player.source = url
        player.play()
        return true
    }

    function togglePlayback() {
        if (player.playbackState === MediaPlayer.PlayingState)
            player.pause()
        else if (win.mediaUrl !== "")
            player.play()
    }

    function stopPlayback() {
        player.stop()
        win.mediaUrl = ""
        win.mediaTitle = ""
        win.mediaKind = ""
        win.mediaId = ""
        win.videoMode = false
        win.videoFullscreen = false
        Tray.setNowPlaying("", "")
    }

    function openArticle(article) {
        articlePopup.showArticle(article)
    }

    function openReading(item) {
        readerPopup.showReading(item)
    }

    function openWord(word, x, y) {
        articlePage.showWord(word, x, y)
    }

    function openPopup(name) {
        if (name === "settings") settingsPopup.open()
        else if (name === "search") openSearch("")
        else if (name === "vocab") win.currentTab = "vocab"
    }

    function translateCurrentArticle() {
        if (articlePopup.opened)
            articlePage.translateAll()
    }

    // ------------------------------------------------------------------
    // Playback engine（挂在窗口层，切页面/开弹窗都不会中断）
    // ------------------------------------------------------------------
    MediaPlayer {
        id: player
        audioOutput: AudioOutput {
            id: audioOutput
            // 导航播报等 CAN_DUCK 场景由系统要求压低，不要暂停
            volume: Settings.volume * (Platform.ducked ? 0.32 : 1.0)
        }
        // 广播是纯音频：不绑定 VideoOutput，避免 0×0 的视频槽影响部分后端的音频输出。
        videoOutput: win.videoMode ? videoOutput : null

        onPlaybackStateChanged: {
            if (playbackState === MediaPlayer.PlayingState) {
                if (win.mediaTitle)
                    Tray.setNowPlaying(win.mediaTitle, win.mediaKind === "radio" ? "广播直播" : "电视直播")
                Platform.acquireAudioFocus()
            } else {
                Platform.releaseAudioFocus()
                if (playbackState === MediaPlayer.PausedState)
                    win.resumeAfterFocus = false
            }
        }
        onMediaStatusChanged: {
            if (mediaStatus === MediaPlayer.EndOfMedia && win.mediaKind === "video")
                toast.show("视频已播放结束", "info")
            if (mediaStatus === MediaPlayer.InvalidMedia && win.mediaUrl) {
                if (!win.tryNextMirror())
                    toast.show("无法播放该直播源，请稍后重试", "error")
            }
        }
        onErrorOccurred: function(error, errorString) {
            if (error === MediaPlayer.NoError)
                return
            if (win.tryNextMirror())
                return
            if (errorString && errorString.length > 0)
                toast.show("播放错误：" + errorString, "error")
        }
    }

    Connections {
        target: Platform
        // 其它应用开始放音 / 拔掉耳机：暂停（短暂丢失时记住状态，焦点回来续播）
        function onInterruption(transient) {
            if (win.playing) {
                win.resumeAfterFocus = transient
                player.pause()
            } else {
                win.resumeAfterFocus = false
            }
        }
        function onResumeRequested() {
            if (win.resumeAfterFocus && win.mediaUrl !== "")
                player.play()
            win.resumeAfterFocus = false
        }
    }

    // ------------------------------------------------------------------
    // 报头（CGTN 风格：白底、金色字标；桌面端兼作无边框窗口的拖动区）
    // ------------------------------------------------------------------
    Rectangle {
        id: header
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.right: parent.right
        height: Theme.titleBarHeight + win.topInset
        visible: !win.videoFullscreen
        color: Theme.surface
        z: 10

        Rectangle {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            height: 1
            color: Theme.line
        }

        // 拖动 / 双击最大化（放在最底层，按钮区域优先接收点击）
        MouseArea {
            anchors.fill: parent
            enabled: win.frameless
            onPressed: win.startSystemMove()
            onDoubleClicked: win.toggleMaximized()
        }

        RowLayout {
            anchors.top: parent.top
            anchors.topMargin: win.topInset
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.leftMargin: Theme.spaceMd
            anchors.rightMargin: win.frameless ? Theme.px(6) : Theme.spaceMd
            height: Theme.titleBarHeight
            spacing: Theme.spaceMd

            Row {
                id: brandRow
                Layout.preferredWidth: win.compactHeader ? brandRow.implicitWidth : Theme.px(190)
                spacing: Theme.px(7)
                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    text: "CGTN"
                    color: Theme.gold
                    font.pixelSize: Theme.px(27)
                    font.bold: true
                    font.letterSpacing: Theme.px(2)
                }
                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    anchors.verticalCenterOffset: Theme.px(2)
                    text: "FRANÇAIS"
                    color: Theme.subText
                    font.pixelSize: Theme.fontXs
                    font.bold: true
                    font.letterSpacing: Theme.px(1)
                }
            }

            // 搜索胶囊：点开全屏搜索页（手机/桌面一致，省掉一块会抢焦点的输入框）
            Rectangle {
                visible: !win.compactHeader
                Layout.fillWidth: true
                Layout.preferredWidth: Theme.px(300)
                Layout.maximumWidth: Theme.px(470)
                Layout.minimumWidth: Theme.px(200)
                height: Theme.px(36)
                radius: Theme.px(18)
                color: searchMa.containsMouse ? Theme.hover : Theme.cardAlt
                border.width: 1
                border.color: searchMa.containsMouse ? Theme.line : "transparent"

                Row {
                    anchors.left: parent.left
                    anchors.leftMargin: Theme.px(13)
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: Theme.px(8)
                    Icon {
                        anchors.verticalCenter: parent.verticalCenter
                        name: "search"
                        color: Theme.faintText
                        implicitWidth: Theme.px(15)
                        implicitHeight: implicitWidth
                        weight: 2.0
                    }
                    Text {
                        anchors.verticalCenter: parent.verticalCenter
                        text: "搜索法语新闻 / 单词"
                        color: Theme.faintText
                        font.pixelSize: Theme.fontSm
                    }
                }

                MouseArea {
                    id: searchMa
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: win.openSearch("")
                }
            }

            Item { Layout.fillWidth: true }

            // 紧凑报头：搜索退化为图标
            Icon {
                visible: win.compactHeader
                Layout.preferredWidth: Theme.px(24)
                Layout.preferredHeight: Theme.px(24)
                name: "search"
                color: Theme.text
                MouseArea { anchors.fill: parent; onClicked: win.openSearch("") }
            }

            Icon {
                visible: !win.compactHeader
                Layout.preferredWidth: Theme.px(22)
                Layout.preferredHeight: Theme.px(22)
                name: "tv"
                color: win.currentTab === "watch" ? Theme.gold : Theme.text
                MouseArea { anchors.fill: parent; onClicked: win.currentTab = "watch" }
            }

            Icon {
                Layout.preferredWidth: Theme.px(22)
                Layout.preferredHeight: Theme.px(22)
                name: "settings"
                color: Theme.text
                MouseArea { anchors.fill: parent; onClicked: settingsPopup.open() }
            }

            // 无边框窗口的自绘按钮（Windows / Linux）
            Row {
                visible: win.frameless
                spacing: 0
                WindowButton { kind: "min"; onClicked: win.showMinimized() }
                WindowButton {
                    kind: win.visibility === Window.Maximized ? "restore" : "max"
                    onClicked: win.toggleMaximized()
                }
                WindowButton { kind: "close"; danger: true; onClicked: win.close() }
            }
        }
    }

    // ------------------------------------------------------------------
    // 主内容
    // ------------------------------------------------------------------
    Item {
        id: content
        anchors.top: win.videoFullscreen ? parent.top : header.bottom
        anchors.bottom: win.videoFullscreen ? parent.bottom
                                            : (miniPlayer.visible ? miniPlayer.top : navBar.top)
        anchors.left: parent.left
        anchors.right: parent.right

        // 观看页子标签（CGTN Regarder 布局）：电视 / 直播 / 广播 / 视频 / 纪录片
        Row {
            id: watchTabs
            anchors.top: parent.top
            anchors.left: parent.left
            anchors.right: parent.right
            height: Theme.px(46)
            spacing: Theme.spaceLg
            anchors.leftMargin: Theme.spaceMd
            visible: win.currentTab === "watch"

            Repeater {
                model: ["电视", "直播", "广播", "视频", "纪录片"]
                delegate: Item {
                    width: watchTabText.implicitWidth + Theme.px(8)
                    height: watchTabs.height
                    Text {
                        id: watchTabText
                        anchors.verticalCenter: parent.verticalCenter
                        text: modelData
                        color: win.watchTab === index ? Theme.text : Theme.faintText
                        font.pixelSize: win.watchTab === index ? Theme.fontLg : Theme.fontMd
                        font.bold: win.watchTab === index
                    }
                    Rectangle {
                        anchors.bottom: parent.bottom
                        anchors.horizontalCenter: parent.horizontalCenter
                        width: watchTabText.implicitWidth
                        height: Theme.px(3)
                        radius: Theme.px(2)
                        color: Theme.gold
                        visible: win.watchTab === index
                    }
                    MouseArea {
                        anchors.fill: parent
                        onClicked: win.watchTab = index
                    }
                }
            }
        }

        // 顶部停靠的 16:9 视频舞台
        Rectangle {
            id: stage
            anchors.top: win.videoFullscreen ? parent.top
                                             : (watchTabs.visible ? watchTabs.bottom : parent.top)
            anchors.left: parent.left
            anchors.right: parent.right
            height: win.stageVisible
                ? (win.videoFullscreen ? parent.height : Math.min(width * 9 / 16, parent.height * 0.62))
                : 0
            visible: win.stageVisible
            color: "black"
            z: 2

            VideoOutput {
                id: videoOutput
                anchors.fill: parent
                fillMode: VideoOutput.PreserveAspectFit
            }

            property bool controlsVisible: true

            MouseArea {
                anchors.fill: parent
                onClicked: {
                    if (!win.videoFullscreen && win.playing) {
                        win.videoFullscreen = true
                        stage.controlsVisible = true
                    } else {
                        stage.controlsVisible = !stage.controlsVisible
                    }
                    stage.poke()
                }
                onDoubleClicked: {
                    if (win.videoFullscreen)
                        win.videoFullscreen = false
                }
            }

            PlayerBar {
                id: playerBar
                anchors.fill: parent
                playing: win.playing
                isLive: win.mediaKind === "tv" || win.mediaKind === "radio"
                title: win.mediaTitle
                posMs: player.position
                durMs: player.duration
                volume: Settings.volume
                onTogglePlay: win.togglePlayback()
                onSeekTo: function(ms) { player.seek(ms) }
                onStopClicked: {
                    if (win.videoFullscreen)
                        win.videoFullscreen = false
                    win.stopPlayback()
                }
                onFullscreenClicked: win.videoFullscreen = !win.videoFullscreen
                opacity: stage.controlsVisible ? 1 : 0
                Behavior on opacity { NumberAnimation { duration: 180 } }
            }

            Text {
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.margins: Theme.spaceMd
                anchors.topMargin: Theme.px(64)
                visible: !stage.controlsVisible
                text: win.mediaTitle
                color: "white"
                font.pixelSize: Theme.fontSm
                style: Text.Outline
                styleColor: "#99000000"
            }

            Timer {
                id: hideControlsTimer
                interval: 3500
                onTriggered: stage.controlsVisible = false
            }

            function poke() {
                stage.controlsVisible = true
                hideControlsTimer.restart()
            }

            onVisibleChanged: {
                if (visible)
                    stage.poke()
                else
                    controlsVisible = true
            }
        }

        Item {
            id: pageArea
            anchors.top: stage.visible ? stage.bottom
                                       : (watchTabs.visible ? watchTabs.bottom : parent.top)
            anchors.bottom: parent.bottom
            anchors.left: parent.left
            anchors.right: parent.right

            StackLayout {
                id: pages
                anchors.fill: parent
                currentIndex: win.tabIndex(win.currentTab)

                HomePage { onArticleRequested: win.openArticle(article) }

                ReadingPage { onReadingRequested: win.openReading(item) }

                WatchPage {
                    onPlayRequested: win.playChannel(channel, channel.kind || "tv")
                    onRadioRequested: win.playChannel(channel, "radio")
                }
                VocabPage {}
            }
        }

        CompLoading {
            anchors.centerIn: parent
            visible: Content.loading
            z: 4
        }
    }

    // 无边框窗口的八向缩放热区（最大化时禁用）
    Repeater {
        model: win.frameless && win.visibility !== Window.Maximized ? 8 : 0
        delegate: MouseArea {
            property var edges: [Qt.LeftEdge, Qt.RightEdge, Qt.TopEdge, Qt.BottomEdge,
                                 Qt.LeftEdge | Qt.TopEdge, Qt.RightEdge | Qt.TopEdge,
                                 Qt.LeftEdge | Qt.BottomEdge, Qt.RightEdge | Qt.BottomEdge][index]
            readonly property int grip: Theme.px(5)
            width: (edges & Qt.LeftEdge || edges & Qt.RightEdge) ? grip : parent.width
            height: (edges & Qt.TopEdge || edges & Qt.BottomEdge) ? grip : parent.height - 2 * grip
            x: (edges & Qt.RightEdge) ? parent.width - grip : 0
            y: (edges & Qt.BottomEdge) ? parent.height - grip
               : (edges & Qt.TopEdge) ? 0 : grip
            z: 60
            cursorShape: (edges === (Qt.LeftEdge | Qt.TopEdge) || edges === (Qt.RightEdge | Qt.BottomEdge))
                         ? Qt.SizeFDiagCursor
                         : (edges === (Qt.RightEdge | Qt.TopEdge) || edges === (Qt.LeftEdge | Qt.BottomEdge))
                           ? Qt.SizeBDiagCursor
                           : (edges & Qt.LeftEdge || edges & Qt.RightEdge) ? Qt.SizeHorCursor : Qt.SizeVerCursor
            onPressed: win.startSystemResize(edges)
        }
    }

    // ------------------------------------------------------------------
    // 迷你播放条
    // ------------------------------------------------------------------
    Rectangle {
        id: miniPlayer
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: navBar.top
        height: win.mediaUrl && !win.videoFullscreen ? Theme.px(54) : 0
        visible: height > 0
        color: Theme.surface
        border.width: 1
        border.color: Theme.line
        z: 8

        MouseArea {
            anchors.fill: parent
            onClicked: {
                if (win.mediaKind === "radio") {
                    radioFull.visible = true
                } else {
                    win.currentTab = "watch"
                    win.videoFullscreen = true
                    stage.controlsVisible = true
                }
            }
        }

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: Theme.spaceMd
            anchors.rightMargin: Theme.spaceMd
            spacing: Theme.spaceSm

            Rectangle {
                Layout.preferredWidth: Theme.px(32)
                Layout.preferredHeight: Theme.px(32)
                radius: Theme.px(16)
                color: Theme.accent
                Icon {
                    anchors.centerIn: parent
                    name: win.playing ? "pause" : "play"
                    color: "white"
                    implicitWidth: Theme.px(13)
                    implicitHeight: implicitWidth
                }
                MouseArea { anchors.fill: parent; onClicked: win.togglePlayback() }
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 0
                Text {
                    Layout.fillWidth: true
                    text: win.mediaTitle
                    color: Theme.text
                    font.pixelSize: Theme.fontSm
                    font.bold: true
                    elide: Text.ElideRight
                }
                Text {
                    text: win.mediaKind === "radio" ? "广播直播 · 后台播放" : "直播 · 后台播放"
                    color: Theme.faintText
                    font.pixelSize: Theme.fontXs
                }
            }

            Icon {
                Layout.preferredWidth: Theme.px(18)
                Layout.preferredHeight: Theme.px(18)
                name: "close"
                color: Theme.subText
                MouseArea { anchors.fill: parent; onClicked: win.stopPlayback() }
            }
        }
    }

    // ------------------------------------------------------------------
    // 底部导航：首页 / 阅读 / 观看 / 生词
    // ------------------------------------------------------------------
    Rectangle {
        id: navBar
        anchors.bottom: parent.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        height: Theme.navBarHeight + win.bottomInset
        visible: !win.videoFullscreen
        color: Theme.surface
        border.width: 1
        border.color: Theme.line
        z: 9

        RowLayout {
            anchors.top: parent.top
            anchors.left: parent.left
            anchors.right: parent.right
            height: Theme.navBarHeight
            spacing: 0
            NavButton {
                Layout.fillWidth: true; Layout.fillHeight: true
                glyph: "home"; label: "首页"
                active: win.currentTab === "home"
                onClicked: win.currentTab = "home"
            }
            NavButton {
                Layout.fillWidth: true; Layout.fillHeight: true
                glyph: "read"; label: "阅读"
                active: win.currentTab === "read"
                onClicked: win.currentTab = "read"
            }
            NavButton {
                Layout.fillWidth: true; Layout.fillHeight: true
                glyph: "tv"; label: "观看"
                active: win.currentTab === "watch"
                onClicked: win.currentTab = "watch"
            }
            NavButton {
                Layout.fillWidth: true; Layout.fillHeight: true
                glyph: "vocab"; label: "生词"
                active: win.currentTab === "vocab"
                onClicked: win.currentTab = "vocab"
            }
        }
    }

    // 全屏广播播放器（点迷你播放条打开）
    RadioNowPlaying {
        id: radioFull
        anchors.fill: parent
        z: 12
        visible: false
        title: win.mediaTitle
        playing: win.playing
        volume: Settings.volume
        onPlayPauseRequested: win.togglePlayback()
        onStopRequested: {
            win.stopPlayback()
            radioFull.visible = false
        }
        onCloseRequested: radioFull.visible = false
        onVolumeRequested: function(v) { Settings.volume = v }
    }

    // ------------------------------------------------------------------
    // 覆盖层
    // ------------------------------------------------------------------
    Popup {
        id: articlePopup
        width: win.width
        height: win.height
        modal: true
        padding: 0
        closePolicy: Popup.NoAutoClose
        background: Rectangle { color: Theme.bg }

        ArticlePage {
            id: articlePage
            anchors.fill: parent
            onBackRequested: articlePopup.close()
        }

        function showArticle(article) {
            articlePage.articleData = article
            articlePage.reset()
            articlePopup.open()
        }
    }

    Popup {
        id: readerPopup
        width: win.width
        height: win.height
        modal: true
        padding: 0
        closePolicy: Popup.NoAutoClose
        background: Rectangle { color: Theme.bg }

        ReaderPage {
            id: readerPage
            anchors.fill: parent
            onBackRequested: readerPopup.close()
            onNextRequested: readerPopup.showReading(Content.readings.get(readerPage.nextIndex))
        }

        function showReading(item) {
            if (!item)
                return
            readerPage.loadReading(item)
            readerPopup.open()
        }
    }

    Popup {
        id: searchPopup
        width: win.width
        height: win.height
        modal: true
        padding: 0
        closePolicy: Popup.NoAutoClose
        background: Rectangle { color: Theme.bg }

        SearchPage {
            id: searchPage
            anchors.fill: parent
            onBackRequested: searchPopup.close()
        }
    }

    Popup {
        id: settingsPopup
        width: win.width
        height: win.height
        modal: true
        padding: 0
        closePolicy: Popup.NoAutoClose
        background: Rectangle { color: Theme.bg }

        SettingsPage {
            anchors.fill: parent
            onBackRequested: settingsPopup.close()
        }
    }

    Toast {
        id: toast
        parent: win.contentItem
    }

    Connections {
        target: AppTranslate
        function onNotification(message, kind) { toast.show(message, kind) }
    }

    onActiveChanged: {
        if (!active && Settings.backgroundPlay && win.mediaUrl && Tray.available)
            Tray.notify("后台播放中", win.mediaTitle)
    }

    Component.onCompleted: {
        if (Tray.available)
            Tray.attach(win)
    }
}
