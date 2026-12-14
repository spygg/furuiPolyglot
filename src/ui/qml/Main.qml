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

    // Android 边到边安全区（dp，由 Java 侧回传）：
    //  · top/bottom —— 纯状态栏高度 / 导航条（三键或手势）高度；
    //  · left/right —— 横屏挖孔左右安全区，竖屏与非挖孔屏恒为 0。
    readonly property int leftInset: Platform.leftInset
    readonly property int topInset: Platform.topInset
    readonly property int rightInset: Platform.rightInset
    readonly property int bottomInset: Platform.bottomInset

    // Qt 6.11 的 Android 平台插件会把渲染面整体下移一段（状态栏高度，某些
    // 启动路径下还会叠加挖孔/导航条），但 win.height 仍是整窗高度。
    // 真实下移量只能问 Qt 自己：contentItem.y 就是渲染面在窗口内的 y 偏移。
    readonly property int androidShift: Qt.platform.os === "android"
        ? Math.round(win.contentItem.y)
        : 0
    // 横屏挖孔机上 ROM 还会把 Qt 内容层整体右移一个挖孔宽度。
    // 全屏要把内容层"拉回"屏幕原点，必须同时知道 x/y 两个方向的下移量。
    readonly property int androidShiftLeft: Qt.platform.os === "android"
        ? Math.round(win.contentItem.x)
        : 0

    // 渲染面在「屏幕」坐标系里的上下边（dp）。contentItem.y 只是窗口内偏移，
    // 挖孔非全面屏机型窗口本身就被系统 fit 到了状态栏下面，必须再加上窗口在
    // 屏幕上的位置。窗口位置取两个来源的较大值：
    //   · Platform.surfaceTop —— Java 用 getLocationOnScreen 实测（准，但 JNI 失败时为 0）；
    //   · Screen.height - win.height - bottomInset —— 按「窗口底边贴住导航条」推算。
    readonly property int rootTop: Qt.platform.os === "android"
        ? Math.max(Platform.surfaceTop + Math.round(win.contentItem.y),
                   Screen.height - win.height - win.bottomInset)
        : 0
    readonly property int rootBottom: Qt.platform.os === "android"
        ? win.rootTop + Math.round(win.contentItem.height) : 0

    // 真正需要 QML 让位的量 = 系统栏区域与渲染面的重叠部分。
    //   · 边到边（内容画到状态栏下）：padTop = 状态栏高度，padBottom = 导航条高度；
    //   · 被系统 fit（非全面屏）：渲染面已经在状态栏下方 / 导航条上方，两者都是 0。
    // 早期直接拿 topInset / bottomInset 当让位量，在 fit 机型上等于让了两遍，
    // 表现为顶部多一条状态栏高的空白、底栏按钮整体被抬高。
    readonly property int padTop: Qt.platform.os === "android"
        ? Math.max(0, win.topInset - win.rootTop) : 0
    readonly property int padBottom: Qt.platform.os === "android"
        ? Math.max(0, win.rootBottom - (Screen.height - win.bottomInset)) : 0

    // 窗口（而非渲染面）顶边在屏幕上的 y。
    //   · 边到边：窗口顶在屏幕 0，rootTop == androidShift，这里得 0；
    //   · 被系统 fit（非全面屏）：窗口顶被压到状态栏下面，rootTop 就是那个位移，
    //     androidShift 为 0，这里等于窗口顶的位置。
    readonly property int surfaceTopOffset: Qt.platform.os === "android"
        ? Math.max(0, win.rootTop - win.androidShift) : 0

    // 报头专用：报头本身用 topMargin: -androidShift 抵到了窗口顶，所以它顶边在
    // 屏幕上的位置就是 surfaceTopOffset，只需再让出「状态栏底到窗口顶」的差额。
    // 早期写成 padTop + androidShift：padTop 在一加这类 contentItem.y 远大于
    // topInset 的机型上恒为 0，而 shift(96) 被整段算进让位量，报头字标被推到
    // 屏幕 107dp 处（状态栏才 40dp），头顶一大块空白。打 8dp 折仍保留。
    readonly property int headerInset: Math.max(0,
        win.topInset - win.surfaceTopOffset - Theme.px(8))

    width: 1180
    height: 780
    minimumWidth: isAndroid ? 0 : 900
    minimumHeight: isAndroid ? 0 : 620
    title: "福瑞外语 · 多语种学习"
    color: Theme.bg
    flags: frameless ? (Qt.Window | Qt.FramelessWindowHint) : Qt.Window

    // 只读一次 Settings.lastTab（在文件末尾的 Component.onCompleted 里恢复）：
    // 如果写成绑定，下面 onCurrentTabChanged 回写 Settings.lastTab 会立刻触发
    // 绑定重算，形成 "Binding loop" 告警。
    property string currentTab: "home"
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

    // 播放看门狗（排障用）：直播流停住时 QMediaPlayer 往往不报 error，
    // 只是 position 不再前进 / 视频不再出帧。每 5 秒采样一次，连续两次
    // 没进度就写一条警告日志，方便用户把 furui.log 发回来定位。
    property int mediaStallTicks: 0
    property int videoFramesSinceCheck: 0
    property bool videoFrameSeen: false
    property int videoStallTicks: 0
    property bool mediaStallLogged: false
    property bool videoStallLogged: false
    // 本轮卡顿开始的时刻（0 表示当前没卡）。用来算“停顿了几秒”，
    // 几秒的短卡也记下来，才能判断是不是缓冲不足。
    property double mediaStallStartMs: 0
    // 缓冲（buffering/stalled）开始时刻：<5 秒的短卡看门狗抓不到，
    // 但媒体状态会切到 buffering，单独记一条持续时长。
    property double mediaBufferingStartMs: 0
    // 直播被切断后自动重连的次数（连续失败上限见 liveRetryDelays，正常缓冲即清零）。
    property int liveReconnects: 0
    // 直播断流后的退避间隔：1.2s → 3s → 8s → 20s。
    // 固定两次太短：家里 WiFi 抖一下、进隧道十几秒就会把额度用光，
    // 网恢复了也不会自己接上，用户回来又得手动点。
    readonly property var liveRetryDelays: [1200, 3000, 8000, 20000]

    function mediaStateName(s) {
        if (s === MediaPlayer.PlayingState) return "playing"
        if (s === MediaPlayer.PausedState) return "paused"
        if (s === MediaPlayer.StoppedState) return "stopped"
        return "unknown(" + s + ")"
    }

    function mediaStatusName(s) {
        if (s === MediaPlayer.NoMedia) return "noMedia"
        if (s === MediaPlayer.LoadingMedia) return "loading"
        if (s === MediaPlayer.LoadedMedia) return "loaded"
        if (s === MediaPlayer.StalledMedia) return "stalled"
        if (s === MediaPlayer.BufferingMedia) return "buffering"
        if (s === MediaPlayer.BufferedMedia) return "buffered"
        if (s === MediaPlayer.EndOfMedia) return "endOfMedia"
        if (s === MediaPlayer.InvalidMedia) return "invalid"
        return "status(" + s + ")"
    }

    function mediaBufferText() {
        return player.bufferProgress !== undefined ? player.bufferProgress.toFixed(2) : "?"
    }

    // 通知栏 / 锁屏 / 托盘上的类型文案。播客是点播音频，不能沿用「直播」。
    function mediaKindLabel(kind) {
        if (kind === "radio") return "广播直播"
        if (kind === "podcast") return "播客"
        return "电视直播"
    }

    function logMedia(tag) {
        console.log("[media] " + tag
                    + " state=" + win.mediaStateName(player.playbackState)
                    + " status=" + win.mediaStatusName(player.mediaStatus)
                    + " pos=" + player.position
                    + " buf=" + win.mediaBufferText()
                    + " kind=" + win.mediaKind
                    + " url=" + win.mediaUrl)
    }

    onCurrentTabChanged: {
        Settings.lastTab = currentTab
        win.videoFullscreen = false
    }

    // 视频全屏要连系统栏一起隐藏，并让 Qt 表面回到屏幕原点。
    // 只靠 QML anchors 铺满 parent 不够：横屏挖孔机上 parent 本身被 ROM fit
    // 到 (挖孔宽, 状态栏高)，视频会少一圈、居中后左右多出黑边。
    onVideoFullscreenChanged: {
        if (isAndroid && Platform)
            Platform.setVideoFullscreen(win.videoFullscreen)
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
            // 真正退出应用：把前台服务一并收掉，避免通知栏留下一条
            // 「正在播放」但其实没有进程的僵尸卡片。
            if (win.mediaUrl !== "")
                win.stopPlayback()
            Settings.sync()
        }
    }

    Component.onDestruction: {
        if (win.mediaUrl !== "")
            Platform.stopBackgroundPlayback()
    }

    readonly property var popups: [readerPopup, articlePopup, searchPopup, settingsPopup, feedbackPopup]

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
        // urls[] 是已经排好序的可用线路（HTTPS 优先）。以前这里从 channel.url
        // 起播，若 url 还是旧的 http 地址，手机会先卡在不可达的主源上等超时，
        // 看起来就像「点了没反应 / 很慢」。统一从 urls[0] 起播。
        const mirrors = channel.urls && channel.urls.length > 0
                       ? channel.urls
                       : (channel.url ? [channel.url] : [])
        const url = mirrors.length > 0 ? mirrors[0] : ""
        if (!url) {
            toast.show("暂无播放地址", "error")
            return
        }
        win.mediaMirrors = mirrors
        win.mediaMirrorIndex = 0
        startPlayback(url, channel, kind)
    }

    // 直播断流的统一重连接口：按退避表排下一次，额度用尽才提示一次。
    function scheduleLiveReconnect(reason) {
        if (win.mediaUrl === "")
            return
        if (win.liveReconnects < win.liveRetryDelays.length) {
            liveReconnect.interval = win.liveRetryDelays[win.liveReconnects]
            ++win.liveReconnects
            console.warn("[media] " + reason + "，第 " + win.liveReconnects
                         + " 次自动重连（" + liveReconnect.interval + "ms 后）")
            liveReconnect.restart()
        } else if (win.liveReconnects === win.liveRetryDelays.length) {
            ++win.liveReconnects
            toast.show("直播已断开，请重新选择频道", "error")
        }
    }

    // 真正的「重新起播」。QMediaPlayer::setSource 判等：URL 没变就直接返回，
    // demuxer 不会重建；所以必须先置空再赋回。直播流在后台被系统停掉后
    // mediaStatus 停在 endOfMedia，此时直接 play() 会让 FFmpeg 后端对不可
    // seek 的 HLS 做重定位，报 "Demuxing failed -5 I/O error"（error=1）。
    function reloadStream(url) {
        if (!url)
            return
        player.source = ""
        player.source = url
        player.play()
    }

    // 蓝牙事件到达时系统媒体路由可能还没完全切过去，多试几拍，等默认设备
    // 真正变成蓝牙（或断开后变回外放）再应用，避免抢在路由切换前重建。
    Timer {
        id: audioRouteTimer
        interval: 300
        repeat: true
        property int ticks: 0
        onTriggered: {
            ticks++
            win.applyAudioRoute()
            if (ticks >= 4) {
                stop()
                ticks = 0
            }
        }
    }

    // Qt 自己的 AudioDeviceCallback 会在任何路由变化（蓝牙 / 有线 / USB）后更新
    // 设备列表，这里同步跟一次，不依赖我们自己的 Java 回调。
    Connections {
        target: mediaDevices
        function onAudioOutputsChanged() {
            audioRouteTimer.ticks = 0
            audioRouteTimer.restart()
        }
    }

    // 把 AudioOutput 显式切到系统当前默认设备。Qt 不会自动跟随默认设备变化：
    // 不重新设置时，新的音频 sink 仍建在旧设备上（实测 ColorOS 蓝牙接入后声音
    // 还在外放）。设置 device 会让 FFmpeg 后端释放旧 sink 并按新设备重建，
    // 播放继续，不必再重开播放流。
    function applyAudioRoute() {
        const dev = mediaDevices.defaultAudioOutput
        if (!dev)
            return
        if (audioRouteTimer.ticks === 1) {
            let list = []
            for (let i = 0; i < mediaDevices.audioOutputs.length; ++i) {
                const d = mediaDevices.audioOutputs[i]
                list.push(d.description + (d.isDefault ? "*" : ""))
            }
            console.log("[audio] 输出设备列表: " + list.join(" | "))
        }
        const current = audioOutput.device
        if (current.id === dev.id)
            return
        console.log("[audio] 输出设备 " + current.description + " -> " + dev.description)
        audioOutput.device = dev
    }

    function startPlayback(url, channel, kind) {
        win.mediaUrl = url
        win.mediaTitle = channel.name || channel.title || ""
        win.mediaKind = kind
        win.mediaId = channel.id || ""
        win.videoMode = kind !== "radio" && kind !== "podcast"
        win.videoFullscreen = false
        win.liveReconnects = 0
        win.mediaStallTicks = 0
        win.mediaStallStartMs = 0
        win.mediaBufferingStartMs = 0
        win.videoStallTicks = 0
        win.videoFrameSeen = false
        win.videoFramesSinceCheck = 0
        win.videoStallLogged = false
        console.log("[media] start kind=" + kind + " mirrors=" + win.mediaMirrors.length
                    + " url=" + url)
        player.source = url
        player.play()
        // 起播当下应用还在前台，是启动前台服务最稳妥的时机（Android 14 对
        // 后台启动 FGS 有严格限制）。服务负责熄屏后保活、锁屏媒体卡片。
        Platform.startBackgroundPlayback(win.mediaTitle, win.mediaKindLabel(kind))
        Tray.setNowPlaying(win.mediaTitle, win.mediaKindLabel(kind))
        toast.show((kind === "radio" || kind === "podcast" ? "正在收听：" : "正在播放：")
                   + win.mediaTitle, "success")
    }

    // 直播源失效时自动换下一条镜像线路；都失败才提示。
    function tryNextMirror() {
        if (win.mediaMirrorIndex + 1 >= win.mediaMirrors.length)
            return false
        ++win.mediaMirrorIndex
        const url = win.mediaMirrors[win.mediaMirrorIndex]
        win.mediaUrl = url
        win.mediaStallTicks = 0
        win.mediaStallStartMs = 0
        win.mediaBufferingStartMs = 0
        win.videoStallTicks = 0
        win.videoFrameSeen = false
        win.videoStallLogged = false
        console.warn("[media] 切换到镜像线路 #" + win.mediaMirrorIndex + ": " + url)
        player.source = url
        player.play()
        return true
    }

    function togglePlayback() {
        if (player.playbackState === MediaPlayer.PlayingState) {
            console.log("[media] user pause")
            player.pause()
        } else if (win.mediaUrl !== "") {
            console.log("[media] user play")
            const s = player.mediaStatus
            // 直播被后台停掉 / 源被切断后，mediaStatus 会停在 endOfMedia（或
            // invalid / noMedia），这时 play() 会撞上 "Demuxing failed"；
            // 只有重设 source 才是真正重新起播。
            if (s === MediaPlayer.EndOfMedia || s === MediaPlayer.InvalidMedia
                    || s === MediaPlayer.NoMedia) {
                console.warn("[media] status=" + win.mediaStatusName(s) + "，重设 source 起播")
                win.liveReconnects = 0
                win.reloadStream(win.mediaUrl)
            } else {
                player.play()
            }
        }
    }

    function stopPlayback() {
        console.log("[media] stop")
        player.stop()
        win.liveReconnects = 0
        liveReconnect.stop()
        win.mediaUrl = ""
        win.mediaTitle = ""
        win.mediaKind = ""
        win.mediaId = ""
        win.mediaBufferingStartMs = 0
        win.videoMode = false
        win.videoFullscreen = false
        Platform.stopBackgroundPlayback()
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
    // 系统当前默认输出设备（蓝牙耳机 / 外放）。Qt 的 AudioOutput 只在创建时
    // 取一次默认设备，之后系统路由变化不会自动跟随，必须显式重新设置。
    MediaDevices { id: mediaDevices }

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
            win.logMedia("stateChanged")
            win.mediaStallTicks = 0
            win.mediaStallStartMs = 0
            win.mediaBufferingStartMs = 0
            win.mediaStallLogged = false
            win.videoStallTicks = 0
            win.videoStallLogged = false
            win.videoFrameSeen = false
            if (playbackState === MediaPlayer.PlayingState) {
                if (win.mediaTitle)
                    Tray.setNowPlaying(win.mediaTitle, win.mediaKindLabel(win.mediaKind))
                Platform.startBackgroundPlayback(win.mediaTitle,
                                                 win.mediaKindLabel(win.mediaKind))
                Platform.acquireAudioFocus()
            } else {
                // 暂停时保留前台服务（锁屏卡片可以点播放续播），只是释放
                // WakeLock；完全停止由 stopPlayback() 关闭服务。
                Platform.updateBackgroundPlayback(false, player.position)
                Platform.releaseAudioFocus()
                if (playbackState === MediaPlayer.PausedState)
                    win.resumeAfterFocus = false
            }
        }
        onMediaStatusChanged: {
            win.logMedia("statusChanged")

            // 短缓冲（<5 秒）看门狗抓不到，单独记 buffering / stalled 的
            // 起止和持续时间，用来确认“偶有卡顿”是不是网络缓冲。
            const nowMs = Date.now()
            if (mediaStatus === MediaPlayer.BufferingMedia
                    || mediaStatus === MediaPlayer.StalledMedia) {
                if (win.mediaBufferingStartMs === 0) {
                    win.mediaBufferingStartMs = nowMs
                    console.warn("[media] 开始缓冲：pos=" + player.position
                                 + " status=" + win.mediaStatusName(mediaStatus)
                                 + " buf=" + win.mediaBufferText()
                                 + " kind=" + win.mediaKind
                                 + " url=" + win.mediaUrl)
                }
            } else if (win.mediaBufferingStartMs > 0) {
                const seconds = (nowMs - win.mediaBufferingStartMs) / 1000
                if (seconds >= 0.8) {
                    console.info("[media] 缓冲结束：持续 " + seconds.toFixed(1) + " 秒"
                                 + " pos=" + player.position
                                 + " status=" + win.mediaStatusName(mediaStatus)
                                 + " buf=" + win.mediaBufferText()
                                 + " kind=" + win.mediaKind
                                 + " url=" + win.mediaUrl)
                }
                win.mediaBufferingStartMs = 0
            }

            if (mediaStatus === MediaPlayer.EndOfMedia && win.mediaKind === "video")
                toast.show("视频已播放结束", "info")

            // 直播（电视/广播）被系统或网络切断时，FFmpeg 后端报的是 endOfMedia
            // 而不是 error；不自动接上，用户过一阵回来点播放就会撞 "Demuxing failed"。
            if (mediaStatus === MediaPlayer.EndOfMedia
                    && (win.mediaKind === "tv" || win.mediaKind === "radio")
                    && win.mediaUrl !== "")
                win.scheduleLiveReconnect("直播结束")
            if (mediaStatus === MediaPlayer.BufferingMedia
                    || mediaStatus === MediaPlayer.BufferedMedia)
                win.liveReconnects = 0

            if (mediaStatus === MediaPlayer.InvalidMedia && win.mediaUrl) {
                if (!win.tryNextMirror())
                    toast.show("无法播放该直播源，请稍后重试", "error")
            }
        }
        onErrorOccurred: function(error, errorString) {
            if (error === MediaPlayer.NoError)
                return
            console.warn("[media] error=" + error + " text=" + errorString
                         + " url=" + win.mediaUrl + " mirror=" + win.mediaMirrorIndex)
            if (win.tryNextMirror())
                return
            // 单线路直播遇到一次解码/IO 抖动就弹失败太生硬：先按退避表自己重连，
            // 仍不行再提示，且不把 "Demuxing failed" 这类底层英文直接甩给用户。
            const live = win.mediaKind === "tv" || win.mediaKind === "radio"
            if (live && win.liveReconnects < win.liveRetryDelays.length && win.mediaUrl !== "") {
                win.scheduleLiveReconnect("播放错误")
                return
            }
            let msg = errorString || ""
            if (msg.indexOf("Demuxing") >= 0 || msg.indexOf("I/O") >= 0)
                msg = "直播流已中断，请重新选择频道"
            else if (msg.length === 0)
                msg = "播放失败，请重试"
            toast.show("播放错误：" + msg, "error")
        }
    }

    // 直播断开后的自动接续：等 1.2 秒让后端彻底释放旧 demuxer，再重设 source。
    Timer {
        id: liveReconnect
        interval: 1200
        repeat: false
        onTriggered: {
            if (win.mediaUrl === "" || player.playbackState === MediaPlayer.PlayingState)
                return
            console.warn("[media] 自动重连直播：" + win.mediaUrl)
            win.reloadStream(win.mediaUrl)
        }
    }

    // 5 秒一次：position 不前进或视频连续两轮没有新帧 → 写警告。
    // 只看“播放中”的直播；点播暂停/片尾不算卡住。
    Timer {
        id: mediaWatchdog
        interval: 5000
        repeat: true
        running: win.playing && win.mediaUrl !== ""
        property real lastPosition: -1

        onRunningChanged: {
            if (running) {
                lastPosition = player.position
                win.mediaStallTicks = 0
                win.mediaStallStartMs = 0
                win.mediaBufferingStartMs = 0
                win.videoStallTicks = 0
                win.mediaStallLogged = false
                win.videoStallLogged = false
                win.videoFramesSinceCheck = 0
                win.videoFrameSeen = false
            }
        }
        onTriggered: {
            const pos = player.position
            const advanced = pos > lastPosition + 150
            lastPosition = pos

            // 视频帧是独立信号：音频照常走、position 也在涨，但
            // VideoOutput 连续没有新帧时，看到的画面就是黑屏/定格。
            let frames = 0
            if (win.videoMode) {
                frames = win.videoFramesSinceCheck
                win.videoFramesSinceCheck = 0
                if (win.videoFrameSeen && frames === 0)
                    ++win.videoStallTicks
                else
                    win.videoStallTicks = 0
            }

            const nowMs = Date.now()
            if (advanced) {
                if (win.mediaStallStartMs > 0) {
                    const seconds = (nowMs - win.mediaStallStartMs) / 1000
                    console.info("[media] 卡顿结束：持续 " + seconds.toFixed(1) + " 秒"
                                 + " pos=" + pos
                                 + " buf=" + win.mediaBufferText()
                                 + " status=" + win.mediaStatusName(player.mediaStatus)
                                 + " active=" + win.active
                                 + " url=" + win.mediaUrl)
                    win.mediaStallStartMs = 0
                } else if (win.mediaStallLogged) {
                    console.info("[media] 已恢复：pos=" + pos)
                }
                win.mediaStallTicks = 0
                win.mediaStallLogged = false
            } else {
                if (win.mediaStallStartMs === 0) {
                    win.mediaStallStartMs = nowMs
                    console.warn("[media] 开始卡顿：pos=" + pos
                                 + " status=" + win.mediaStatusName(player.mediaStatus)
                                 + " buf=" + win.mediaBufferText()
                                 + " kind=" + win.mediaKind
                                 + " active=" + win.active
                                 + " url=" + win.mediaUrl)
                }
                ++win.mediaStallTicks
            }

            if (win.videoMode && win.videoStallTicks >= 2 && !win.videoStallLogged) {
                win.videoStallLogged = true
                console.warn("[media] 视频连续无帧：pos=" + pos
                             + " status=" + win.mediaStatusName(player.mediaStatus)
                             + " active=" + win.active
                             + " url=" + win.mediaUrl)
            } else if (frames > 0) {
                win.videoStallLogged = false
            }

            // 两轮（约 10 秒）没有任何进度才算异常，避免缓冲抖动误报。
            if (win.mediaStallTicks < 2 || win.mediaStallLogged)
                return
            win.mediaStallLogged = true
            console.warn("[media] 播放疑似卡住：pos=" + pos
                         + " status=" + win.mediaStatusName(player.mediaStatus)
                         + " kind=" + win.mediaKind
                         + " frames=" + frames
                         + " videoStallTicks=" + win.videoStallTicks
                         + " active=" + win.active
                         + " url=" + win.mediaUrl)
        }
    }

    Connections {
        target: Platform
        // 蓝牙音频设备接入/断开：Qt 的 AudioOutput 不会跟随默认设备变化，
        // 已建立的 sink 仍绑在旧设备上，必须重设 device 让后端重建 sink。
        function onBtAudioChanged() {
            const on = Platform.btAudioOn
            console.log("[audio] 蓝牙音频设备" + (on ? "接入" : "断开"))
            // 先让系统把媒体路由切到新设备，再重设 AudioOutput 并重建流
            audioRouteTimer.ticks = 0
            audioRouteTimer.restart()
            if (win.playing && win.mediaUrl !== "") {
                win.liveReconnects = 0
                toast.show(on ? "已切换到蓝牙耳机播放" : "蓝牙已断开，已切回手机外放",
                           on ? "success" : "info")
            }
        }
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
        // 锁屏/通知栏/蓝牙耳机：1=播放 2=暂停 3=停止
        function onMediaCommand(command) {
            if (command === 1) {
                if (win.mediaUrl !== "" && !win.playing)
                    player.play()
            } else if (command === 2) {
                if (win.playing)
                    player.pause()
            } else if (command === 3) {
                win.stopPlayback()
            }
        }
    }

    // ------------------------------------------------------------------
    // 报头（CGTN 风格：白底、金色字标；桌面端兼作无边框窗口的拖动区）
    // ------------------------------------------------------------------
    Rectangle {
        id: header
        anchors.top: parent.top
        anchors.topMargin: -win.androidShift
        anchors.left: parent.left
        anchors.right: parent.right
        height: Theme.titleBarHeight + win.headerInset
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
            anchors.topMargin: win.headerInset
            anchors.left: parent.left
            anchors.right: parent.right
            // 横屏挖孔在左侧时，从安全区外沿开始排，避免字标/按钮被摄像头裁掉。
            anchors.leftMargin: Theme.spaceMd + win.leftInset
            anchors.rightMargin: (win.frameless ? Theme.px(6) : Theme.spaceMd) + win.rightInset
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
                    text: Settings.languageSuffix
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
                        text: "搜索" + Settings.languageName + "新闻 / 单词"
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
        // 只铺满 parent 不够：Qt 内容层本身被 ROM 下移/右移，parent.top/left
        // 并不是屏幕原点。全屏时用负 margin 把内容层拉回屏幕 (0,0)。
        anchors.topMargin: win.videoFullscreen && isAndroid ? -win.androidShift : 0
        anchors.bottom: win.videoFullscreen ? parent.bottom
                                            : (miniPlayer.visible ? miniPlayer.top : navBar.top)
        // 横屏挖孔避让：视频全屏时铺满整窗（黑底盖住挖孔），否则让出左右安全区。
        anchors.left: parent.left
        anchors.leftMargin: win.videoFullscreen
            ? (isAndroid ? -win.androidShiftLeft : 0)
            : win.leftInset
        anchors.right: parent.right
        anchors.rightMargin: win.videoFullscreen ? 0 : win.rightInset

        // 观看页子标签（CGTN Regarder 布局）：电视 / 直播 / 广播 / 视频 / 纪录片
        Row {
            id: watchTabs
            anchors.top: parent.top
            anchors.left: parent.left
            anchors.right: parent.right
            height: Theme.px(46)
            spacing: Theme.spaceMd
            anchors.leftMargin: Theme.spaceMd
            visible: win.currentTab === "watch"

            Repeater {
                model: ["电视", "直播", "广播", "播客", "视频", "纪录片"]
                delegate: Item {
                    width: watchTabText.implicitWidth + Theme.px(8)
                    height: watchTabs.height
                    Text {
                        id: watchTabText
                        anchors.verticalCenter: parent.verticalCenter
                        text: modelData
                        color: win.watchTab === index ? Theme.text : Theme.faintText
                        // 字号统一，选中态只用颜色 + 加粗区分（之前选中放大导致各 tab 不一致）
                        font.pixelSize: Theme.fontMd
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

            // 排障：统计视频帧。解码器 input/output 帧率都正常但 renderFps=0
            // 时（ColorOS 媒体监控能看到），这里会表现为连续没有新帧，
            // 5 秒看门狗会把它写进日志。
            Connections {
                target: videoOutput.videoSink
                function onVideoFrameChanged(frame) {
                    win.videoFramesSinceCheck++
                    win.videoFrameSeen = true
                }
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
                // 全屏铺到屏幕原点后，控件自己回避开孔区域。
                anchors.leftMargin: win.videoFullscreen ? win.leftInset : 0
                anchors.rightMargin: win.videoFullscreen ? win.rightInset : 0
                anchors.topMargin: win.videoFullscreen ? win.topInset : 0
                anchors.bottomMargin: win.videoFullscreen ? win.bottomInset : 0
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

            // 全屏时系统栏被隐藏，右上角常显系统时钟；不受控件自动隐藏影响。
            Timer {
                id: stageClockTimer
                interval: 1000
                repeat: true
                running: win.videoFullscreen
                onTriggered: stageClock.text = Qt.formatTime(new Date(), "hh:mm")
                onRunningChanged: if (running) stageClock.text = Qt.formatTime(new Date(), "hh:mm")
            }

            Text {
                id: stageClock
                anchors.right: parent.right
                anchors.rightMargin: (win.videoFullscreen ? win.rightInset : 0) + Theme.spaceMd
                anchors.top: parent.top
                anchors.topMargin: (win.videoFullscreen ? win.topInset : 0) + Theme.px(8)
                visible: win.videoFullscreen
                text: Qt.formatTime(new Date(), "hh:mm")
                color: "white"
                font.pixelSize: Theme.fontLg
                font.bold: true
                style: Text.Outline
                styleColor: "#99000000"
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

                HomePage {
                    onArticleRequested: function(article) { win.openArticle(article) }
                }

                ReadingPage {
                    onReadingRequested: function(item) { win.openReading(item) }
                }

                WatchPage {
                    onPlayRequested: function(channel) { win.playChannel(channel, channel.kind || "tv") }
                    onRadioRequested: function(channel) { win.playChannel(channel, "radio") }
                    onPodcastRequested: function(episode) { win.playChannel(episode, "podcast") }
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
                } else if (win.mediaKind === "podcast") {
                    // 回到播客列表，方便接着选下一期；不进入视频全屏。
                    win.currentTab = "watch"
                    win.watchTab = 3
                    win.videoFullscreen = false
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
                    text: win.mediaKind === "radio" ? "广播直播 · 后台播放"
                          : win.mediaKind === "podcast" ? "播客 · 后台播放"
                          : "直播 · 后台播放"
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
        // 用窗口高度定位，不用 anchors.bottom: parent.bottom —— 后者会跟着
        // contentItem 的高度变化（软键盘开关后 758→806），底栏被顶到系统导航条底下。
        y: win.height - navBar.height - win.androidShift
        anchors.left: parent.left
        anchors.right: parent.right
        height: Theme.navBarHeight + win.padBottom
        visible: !win.videoFullscreen
        color: Theme.surface
        border.width: 1
        border.color: Theme.line
        z: 9

        RowLayout {
            anchors.top: parent.top
            anchors.left: parent.left
            anchors.right: parent.right
            // 横屏挖孔避让：导航按钮不落到摄像头安全区里。
            anchors.leftMargin: win.leftInset
            anchors.rightMargin: win.rightInset
            height: Theme.navBarHeight
            spacing: 0
            NavButton {
                Layout.fillWidth: true; Layout.fillHeight: true
                glyph: "home"; label: Settings.navHome
                active: win.currentTab === "home"
                onClicked: win.currentTab = "home"
            }
            NavButton {
                Layout.fillWidth: true; Layout.fillHeight: true
                glyph: "read"; label: Settings.navRead
                active: win.currentTab === "read"
                onClicked: win.currentTab = "read"
            }
            NavButton {
                Layout.fillWidth: true; Layout.fillHeight: true
                glyph: "tv"; label: Settings.navWatch
                active: win.currentTab === "watch"
                onClicked: win.currentTab = "watch"
            }
            NavButton {
                Layout.fillWidth: true; Layout.fillHeight: true
                glyph: "vocab"; label: Settings.navVocab
                active: win.currentTab === "vocab"
                onClicked: win.currentTab = "vocab"
            }
        }
    }

    // 全屏广播播放器（点迷你播放条打开）
    RadioNowPlaying {
        id: radioFull
        // 同上：按窗口高度摆放，避免软键盘开关后 contentItem 变高导致整体下移。
        y: 0
        width: parent.width
        height: win.height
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
    //
    // 这里刻意不用 Popup：Qt 6.9+ 的 Popup 会把自身钳制到窗口的"安全区"里，
    // Android 上表现为整页向下偏移一个状态栏高度，且高度仍是整窗高度，
    // 结果底部按钮被系统导航条压住（Popup 的 y 绑定会被位置器覆盖）。
    // 直接用铺满窗口的 Item，几何完全由我们控制，insets 只在页面内部计算一次。
    // ------------------------------------------------------------------
    Rectangle {
        id: articlePopup
        // 不要用 anchors.fill: parent —— 软键盘开关后 Qt 会把 contentItem 的高度
        // 从"窗口高 - 底部安全区"改成"窗口高"（真机实测 758→806），贴满它的全屏层
        // 会整体下移一个安全区。这里固定按窗口高度摆放。
        // 横屏挖孔避让：覆盖层从安全区外沿起排，不让页面内容钻进摄像头区域。
        x: win.leftInset
        y: -win.androidShift
        width: parent.width - win.leftInset - win.rightInset
        height: win.height
        visible: false
        z: 200
        color: Theme.bg

        readonly property bool opened: visible
        function open() { visible = true }
        function close() { visible = false }

        MouseArea { anchors.fill: parent; onClicked: {} }

        ArticlePage {
            id: articlePage
            anchors.fill: parent
            onBackRequested: articlePopup.close()
        }

        function showArticle(article) {
            articlePage.articleData = article
            articlePage.reset()
            articlePopup.open()
            // 官方新闻点开后拉全文；内置离线短文没有 remote 标记，直接用本地内容。
            if (article && article.remote)
                Content.loadArticleDetail(article)
        }
    }

    Rectangle {
        id: readerPopup
        // 不要用 anchors.fill: parent —— 软键盘开关后 Qt 会把 contentItem 的高度
        // 从"窗口高 - 底部安全区"改成"窗口高"（真机实测 758→806），贴满它的全屏层
        // 会整体下移一个安全区。这里固定按窗口高度摆放。
        // 横屏挖孔避让：覆盖层从安全区外沿起排，不让页面内容钻进摄像头区域。
        x: win.leftInset
        y: -win.androidShift
        width: parent.width - win.leftInset - win.rightInset
        height: win.height
        visible: false
        z: 200
        color: Theme.bg

        readonly property bool opened: visible
        function open() { visible = true }
        // 目录抽屉也开着时，返回键先关目录，再按一次才退出阅读页
        function close() {
            if (readerPage.tocOpen)
                readerPage.tocOpen = false
            else
                visible = false
        }

        MouseArea { anchors.fill: parent; onClicked: {} }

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

    Rectangle {
        id: searchPopup
        // 不要用 anchors.fill: parent —— 软键盘开关后 Qt 会把 contentItem 的高度
        // 从"窗口高 - 底部安全区"改成"窗口高"（真机实测 758→806），贴满它的全屏层
        // 会整体下移一个安全区。这里固定按窗口高度摆放。
        // 横屏挖孔避让：覆盖层从安全区外沿起排，不让页面内容钻进摄像头区域。
        x: win.leftInset
        y: -win.androidShift
        width: parent.width - win.leftInset - win.rightInset
        height: win.height
        visible: false
        z: 200
        color: Theme.bg

        readonly property bool opened: visible
        function open() { visible = true }
        function close() { visible = false }

        MouseArea { anchors.fill: parent; onClicked: {} }

        SearchPage {
            id: searchPage
            anchors.fill: parent
            onBackRequested: searchPopup.close()
        }
    }

    Rectangle {
        id: settingsPopup
        // 不要用 anchors.fill: parent —— 软键盘开关后 Qt 会把 contentItem 的高度
        // 从"窗口高 - 底部安全区"改成"窗口高"（真机实测 758→806），贴满它的全屏层
        // 会整体下移一个安全区。这里固定按窗口高度摆放。
        // 横屏挖孔避让：覆盖层从安全区外沿起排，不让页面内容钻进摄像头区域。
        x: win.leftInset
        y: -win.androidShift
        width: parent.width - win.leftInset - win.rightInset
        height: win.height
        visible: false
        z: 200
        color: Theme.bg

        readonly property bool opened: visible
        function open() { visible = true }
        function close() { visible = false }

        MouseArea { anchors.fill: parent; onClicked: {} }

        SettingsPage {
            anchors.fill: parent
            onBackRequested: settingsPopup.close()
            onFeedbackRequested: {
                settingsPopup.close()
                feedbackPopup.open()
            }
            onLanguageSwitched: function(name) {
                toast.show("已切换到" + name + "，内容正在重新加载", "success")
            }
        }
    }

    Rectangle {
        id: feedbackPopup
        // 与 settingsPopup 一致：按窗口高度摆放，软键盘开关/安全区变化时不被顶走。
        x: 0
        y: 0
        width: win.width
        height: win.height
        visible: false
        z: 210
        color: Theme.bg

        readonly property bool opened: visible
        function open() { visible = true }
        function close() { visible = false }

        MouseArea { anchors.fill: parent; onClicked: {} }

        FeedbackPage {
            anchors.fill: parent
            onBackRequested: feedbackPopup.close()
        }
    }

    Toast {
        id: toast
        parent: win.contentItem
    }

    // 无边框窗口（Windows / Linux 桌面）的 1px 描边：浅色主题下原系统边框
    // 太浅，窗口与桌面背景几乎融为一体。最大化时窗口贴屏幕边缘，不再描边。
    // 纯 Rectangle 不接收鼠标事件，不影响窗口按钮与缩放热区。
    Rectangle {
        anchors.fill: parent
        z: 10000
        visible: win.frameless && win.visibility !== Window.Maximized
        color: "transparent"
        border.width: 1
        border.color: Theme.frameLine
    }

    Connections {
        target: AppTranslate
        function onNotification(message, kind) { toast.show(message, kind) }
    }

    onActiveChanged: {
        console.log("[app] active=" + active + " visibility=" + visibility
                    + " playing=" + win.playing + " url=" + win.mediaUrl)
        // 前台常亮：窗口（Activity）到前台就保持屏幕常亮，切后台交给系统正常休眠。
        // 用 FLAG_KEEP_SCREEN_ON 而不是 WakeLock——不需要权限，窗口不可见即自动失效。
        if (win.isAndroid)
            Platform.setKeepScreenOn(active)
        if (!active && Settings.backgroundPlay && win.mediaUrl && Tray.available)
            Tray.notify("后台播放中", win.mediaTitle)
    }

    Component.onCompleted: {
        // 恢复上次停留的 tab。--tab 参数由 C++ 在 load 之后覆写，仍然优先。
        const saved = Settings.lastTab || "home"
        win.currentTab = ["home", "read", "watch", "vocab"].indexOf(saved) >= 0 ? saved : "home"
        if (Tray.available)
            Tray.attach(win)
        // 参考福瑞音乐：窗口 attach 后实测 Qt 表面相对屏幕的偏移，
        // 输入法的「显示/隐藏」与旋转都要重测，否则被 ROM 下移时底栏会溢出被裁。
        Platform.refreshInsets()
        // 前台常亮：冷启动时 onActiveChanged 可能早于组件完成，这里补一次。
        if (win.isAndroid)
            Platform.setKeepScreenOn(win.active)
    }

    // 横竖屏 / 分屏 / 软键盘导致的尺寸变化后重测表面偏移。
    // 福瑞音乐在几何变化后 350/1000/2500ms 各重查一次（系统栏动画有过渡期），
    // 这里用较短的两档覆盖大多数机型。
    onHeightChanged: { if (win.isAndroid) delayedInsets.restart() }
    onWidthChanged: { if (win.isAndroid) delayedInsets.restart() }
    Timer {
        id: delayedInsets
        repeat: false
        interval: 300
        onTriggered: Platform.refreshInsets()
    }

    // ---- Android 启动窗口几何自愈（防竞态复发）----
    // Qt 6.11 启动初期会把 cutoutMode 重置→窗口短暂 fit 到状态栏下→守卫线程
    // 自愈回全屏。androidShift 依赖 contentItem.y / topInset，这些值分属不同
    // 时刻；头 20 秒每秒重测一次 insets（applyInsets 只在变化时 emit，开销
    // 可忽略），insets 变化时打一条几何日志便于 logcat 取证。
    function logGeom(tag) {
        if (!win.isAndroid)
            return
        console.log("[geom] " + tag
                    + " win=" + win.width + "x" + win.height
                    + " insets=" + win.topInset + "/" + win.bottomInset
                    + " ciY=" + win.contentItem.y
                    + " rootTop=" + win.rootTop + " rootBot=" + win.rootBottom
                    + " screen=" + Screen.width + "x" + Screen.height
                    + " pad=" + win.padTop + "/" + win.padBottom
                    + " headerInset=" + win.headerInset
                    + " navBar=" + navBar.y + "+" + navBar.height)
    }
    Timer {
        id: geomHeal
        interval: 1000
        repeat: true
        running: win.isAndroid
        property int tick: 0
        onTriggered: {
            tick++
            if (tick <= 20)
                Platform.refreshInsets()
            else
                geomHeal.stop()
            // 刚起来和窗口 settle 之后各打一条几何日志：contentItem.y / 表面偏移
            // 要等窗口就绪才有值，只靠 insetsChanged 那一枪经常打在 settle 之前。
            if (tick === 1 || tick === 4)
                win.logGeom("tick" + tick)
        }
    }
    Connections {
        target: Platform
        function onInsetsChanged() { win.logGeom("insetsChanged") }
    }
}
