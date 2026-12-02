import QtQuick 2.15
import QtQuick.Layouts 1.15

// 「观看」tab 的容器：子页顺序必须与 Main.qml 里的
// ["电视", "直播", "广播", "视频", "纪录片"] 一一对应。
Item {
    id: page

    signal playRequested(var channel)
    signal radioRequested(var channel)

    StackLayout {
        anchors.fill: parent
        currentIndex: win.watchTab

        TvPage {
            onPlayRequested: function(channel) { page.playRequested(channel) }
        }
        LivePage {
            onPlayRequested: function(channel) { page.playRequested(channel) }
        }
        RadioPage {
            onPlayRequested: function(channel) { page.radioRequested(channel) }
        }
        VideoPage {
            onPlayRequested: function(video) { page.playRequested(video) }
        }
        DocumentaryPage {
            onPlayRequested: function(video) { page.playRequested(video) }
        }
    }
}
