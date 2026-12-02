import QtQuick 2.15
import QtQuick.Layouts 1.15

Item {
    id: page

    signal playRequested(var channel)
    signal radioRequested()

    StackLayout {
        anchors.fill: parent
        currentIndex: win.watchTab

        TvPage { onPlayRequested: page.playRequested(channel) }
        LivePage { onPlayRequested: page.playRequested(channel) }
        VideoPage { onPlayRequested: page.playRequested(video) }
        DocumentaryPage { onPlayRequested: page.playRequested(video) }
    }
}
