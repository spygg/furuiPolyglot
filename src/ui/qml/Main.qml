import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import QtMultimedia

ApplicationWindow {
    id: win
    visible: true
    readonly property bool isAndroid: Qt.platform.os === "android"
    // Phone portrait (~360dp) cannot fit the full desktop masthead: drop the
    // inline search field and the TV glyph (bottom nav covers both).
    readonly property bool compactHeader: width < Theme.px(600)
    width: 1180
    height: 780
    minimumWidth: isAndroid ? 0 : 860
    minimumHeight: isAndroid ? 0 : 600
    title: "FuruiFrench · 法语学习"
    color: Theme.bg

    property string currentTab: Settings.lastTab || "home"
    property string searchText: ""
    property string mediaUrl: ""
    property string mediaTitle: ""
    property string mediaKind: ""
    property string mediaId: ""
    property bool videoMode: false
    property bool videoFullscreen: false
    property bool playing: player.playbackState === MediaPlayer.PlayingState
    property int wordRequestSeq: 1000

    // The 16:9 stage is shown docked at the top of the watch tab (CGTN TV
    // layout); fullscreen expands it over the whole content area.
    readonly property bool stageVisible: videoMode && currentTab === "watch"
    property int watchTab: 0

    onCurrentTabChanged: {
        Settings.lastTab = currentTab
        win.videoFullscreen = false
    }

    // Background playback: hiding the window keeps the QML engine and the
    // MediaPlayer alive, so live TV/radio keep playing. On Android the app
    // moves to the background (moveTaskToBack) instead of hiding to tray.
    // Android back key maps to the window close event: leave the radio
    // player / video fullscreen first, then close popups, then background
    // playback, and only a plain non-playing app may exit.
    onClosing: function(close) {
        if (radioFull.visible) {
            close.accepted = false
            radioFull.visible = false
            return
        }
        if (win.videoFullscreen) {
            close.accepted = false
            win.videoFullscreen = false
            return
        }
        if (wordPopup.visible) {
            close.accepted = false
            wordPopup.close()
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

    readonly property var popups: [articlePopup, radioPopup, learnPopup, settingsPopup]

    function tabIndex(name) {
        if (name === "watch") return 1
        if (name === "explore") return 2
        return 0
    }

    function applySearch(text) {
        searchField.text = text
        win.searchText = text
        Content.search(text)
        win.currentTab = "explore"
    }

    function playChannel(channel, kind) {
        const url = channel.url || ""
        if (!url) {
            toast.show("暂无播放地址", "error")
            return
        }
        win.mediaUrl = url
        win.mediaTitle = channel.name || channel.title || ""
        win.mediaKind = kind
        win.mediaId = channel.id || ""
        win.videoMode = kind !== "radio"
        win.videoFullscreen = false
        player.source = url
        player.play()
        Tray.setNowPlaying(win.mediaTitle, kind === "radio" ? "广播直播" : "电视直播")
        toast.show("正在播放：" + win.mediaTitle, "success")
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

    function openWord(word, x, y) {
        wordPopup.show(word, x, y, ++win.wordRequestSeq)
    }

    function openPopup(name) {
        if (name === "radio") radioPopup.open()
        else if (name === "learn") learnPopup.open()
        else if (name === "settings") settingsPopup.open()
    }

    function translateCurrentArticle() {
        if (articlePopup.opened)
            articlePage.translateAll()
    }

    // ------------------------------------------------------------------
    // Playback engine (lives at window level so page changes never stop it)
    // ------------------------------------------------------------------
    MediaPlayer {
        id: player
        audioOutput: AudioOutput {
            id: audioOutput
            volume: Settings.volume
        }
        videoOutput: videoOutput

        onPlaybackStateChanged: {
            if (playbackState === MediaPlayer.PlayingState && win.mediaTitle)
                Tray.setNowPlaying(win.mediaTitle, win.mediaKind === "radio" ? "广播直播" : "电视直播")
        }
        onMediaStatusChanged: {
            if (mediaStatus === MediaPlayer.EndOfMedia && win.mediaKind === "video")
                toast.show("视频已播放结束", "info")
            if (mediaStatus === MediaPlayer.InvalidMedia && win.mediaUrl)
                toast.show("无法播放该直播源，请稍后重试", "error")
        }
        onErrorOccurred: function(error, errorString) {
            if (errorString && error !== MediaPlayer.NoError)
                toast.show("播放错误：" + errorString, "error")
        }
    }

    // ------------------------------------------------------------------
    // Header (CGTN-inspired masthead: white bar, gold wordmark)
    // ------------------------------------------------------------------
    Rectangle {
        id: header
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.right: parent.right
        height: Theme.titleBarHeight + Theme.px(8)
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

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: Theme.spaceMd
            anchors.rightMargin: Theme.spaceMd
            spacing: Theme.spaceMd

            Row {
                id: brandRow
                Layout.preferredWidth: compactHeader ? brandRow.implicitWidth : Theme.px(180)
                spacing: Theme.px(6)
                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    text: "CGTN"
                    color: Theme.gold
                    font.pixelSize: Theme.px(28)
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
                }
            }

            Rectangle {
                visible: !compactHeader
                Layout.fillWidth: true
                Layout.preferredWidth: Theme.px(280)
                Layout.maximumWidth: Theme.px(460)
                height: Theme.px(36)
                radius: Theme.px(18)
                color: Theme.cardAlt

                Glyph {
                    id: searchGlyph
                    anchors.left: parent.left
                    anchors.leftMargin: Theme.px(10)
                    anchors.verticalCenter: parent.verticalCenter
                    name: "search"
                    color: Theme.faintText
                    font.pixelSize: Theme.px(16)
                }
                TextField {
                    id: searchField
                    anchors.left: searchGlyph.right
                    anchors.leftMargin: Theme.px(6)
                    anchors.right: clearSearch.left
                    anchors.verticalCenter: parent.verticalCenter
                    placeholderText: "搜索法语新闻 / 单词"
                    placeholderTextColor: Theme.faintText
                    color: Theme.text
                    font.pixelSize: Theme.fontSm
                    background: Item {}
                    onTextChanged: {
                        win.searchText = text
                        if (text.trim().length > 0) {
                            Content.search(text.trim())
                            win.currentTab = "explore"
                        }
                    }
                }
                Glyph {
                    id: clearSearch
                    anchors.right: parent.right
                    anchors.rightMargin: Theme.px(10)
                    anchors.verticalCenter: parent.verticalCenter
                    name: "close"
                    color: Theme.faintText
                    font.pixelSize: Theme.px(14)
                    visible: searchField.text.length > 0
                    MouseArea {
                        anchors.fill: parent
                        onClicked: {
                            searchField.text = ""
                            win.searchText = ""
                        }
                    }
                }
            }

            Item { Layout.fillWidth: true }

            // Compact header: search jumps to the explore tab, which owns the
            // full search field.
            Glyph {
                visible: compactHeader
                Layout.preferredWidth: Theme.px(30)
                name: "search"
                color: Theme.text
                MouseArea { anchors.fill: parent; onClicked: win.currentTab = "explore" }
            }

            // TV icon opens the watch tab (CGTN top-right TV glyph).
            Glyph {
                visible: !compactHeader
                Layout.preferredWidth: Theme.px(30)
                name: "tv"
                color: Theme.text
                MouseArea { anchors.fill: parent; onClicked: win.currentTab = "watch" }
            }
            Glyph {
                Layout.preferredWidth: Theme.px(30)
                name: "radio"
                color: Theme.text
                MouseArea { anchors.fill: parent; onClicked: radioPopup.open() }
            }
            Glyph {
                Layout.preferredWidth: Theme.px(30)
                name: "learn"
                color: Theme.text
                MouseArea { anchors.fill: parent; onClicked: learnPopup.open() }
            }
            Glyph {
                Layout.preferredWidth: Theme.px(30)
                name: "settings"
                color: Theme.text
                MouseArea { anchors.fill: parent; onClicked: settingsPopup.open() }
            }
        }
    }

    // ------------------------------------------------------------------
    // Main content
    // ------------------------------------------------------------------
    Item {
        id: content
        anchors.top: win.videoFullscreen ? parent.top : header.bottom
        anchors.bottom: win.videoFullscreen ? parent.bottom
                                            : (miniPlayer.visible ? miniPlayer.top : navBar.top)
        anchors.left: parent.left
        anchors.right: parent.right

        // Watch sub-tabs stay above the video stage (CGTN Regarder layout).
        Row {
            id: watchTabs
            anchors.top: parent.top
            anchors.left: parent.left
            anchors.right: parent.right
            height: Theme.px(48)
            spacing: Theme.spaceLg
            anchors.leftMargin: Theme.spaceMd
            visible: win.currentTab === "watch"

            Repeater {
                model: ["电视", "直播", "视频", "纪录片"]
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

        // Top-docked video stage (CGTN TV page: player above, list below).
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

            // Click pokes the controls; the bar hides itself after 3.5s.
            property bool controlsVisible: true

            // Tap behaviour: entering fullscreen is a single tap on the video
            // (what phone users expect); inside fullscreen a tap toggles the
            // controls and a double tap leaves fullscreen.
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

                WatchPage {
                    onPlayRequested: win.playChannel(channel, channel.kind || "tv")
                    onRadioRequested: radioPopup.open()
                }

                ExplorePage {}
            }
        }

        CompLoading {
            anchors.centerIn: parent
            visible: Content.loading
            z: 4
        }
    }

    // ------------------------------------------------------------------
    // Mini player
    // ------------------------------------------------------------------
    Rectangle {
        id: miniPlayer
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: navBar.top
        height: win.mediaUrl && !win.videoFullscreen ? Theme.px(52) : 0
        visible: height > 0
        color: Theme.surface
        border.width: 1
        border.color: Theme.line
        z: 8

        // Tap the bar to open the big player: full-screen page for radio,
        // full-screen video for TV.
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
                Glyph {
                    anchors.centerIn: parent
                    name: win.playing ? "pause" : "play"
                    color: "white"
                    font.pixelSize: Theme.px(14)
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

            Glyph {
                name: "close"
                color: Theme.subText
                MouseArea { anchors.fill: parent; onClicked: win.stopPlayback() }
            }
        }
    }

    // ------------------------------------------------------------------
    // Bottom navigation (Home / Watch / Explore, as in CGTN)
    // ------------------------------------------------------------------
    Rectangle {
        id: navBar
        anchors.bottom: parent.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        height: Theme.navBarHeight
        visible: !win.videoFullscreen
        color: Theme.surface
        border.width: 1
        border.color: Theme.line
        z: 9

        RowLayout {
            anchors.fill: parent
            spacing: 0
            NavButton {
                Layout.fillWidth: true; Layout.fillHeight: true
                glyph: "home"; label: "首页"
                active: win.currentTab === "home"
                onClicked: win.currentTab = "home"
            }
            NavButton {
                Layout.fillWidth: true; Layout.fillHeight: true
                glyph: "tv"; label: "观看"
                active: win.currentTab === "watch"
                onClicked: win.currentTab = "watch"
            }
            NavButton {
                Layout.fillWidth: true; Layout.fillHeight: true
                glyph: "search"; label: "探索"
                active: win.currentTab === "explore"
                onClicked: win.currentTab = "explore"
            }
        }
    }
    // Full-screen radio player (opened by tapping the mini player).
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
    // Overlays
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
        id: radioPopup
        width: win.width
        height: win.height
        modal: true
        padding: 0
        closePolicy: Popup.NoAutoClose
        background: Rectangle { color: Theme.bg }

        RadioPage {
            anchors.fill: parent
            onBackRequested: radioPopup.close()
            onPlayRequested: win.playChannel(channel, "radio")
        }
    }

    Popup {
        id: learnPopup
        width: win.width
        height: win.height
        modal: true
        padding: 0
        closePolicy: Popup.NoAutoClose
        background: Rectangle { color: Theme.bg }

        LearnPage {
            anchors.fill: parent
            onBackRequested: learnPopup.close()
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

    WordPopup {
        id: wordPopup
        parent: articlePage
        width: Theme.px(320)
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
