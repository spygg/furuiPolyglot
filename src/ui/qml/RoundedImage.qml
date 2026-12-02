import QtQuick 2.15
import QtQuick.Window 2.15

// Rounded image with a gradient placeholder while loading or when offline.
Rectangle {
    id: root

    property string source: ""
    property int cornerRadius: Theme.radiusMd
    property bool fill: true
    readonly property alias imageStatus: image.status
    // Remote pictures are routed through the "net" image provider so they use
    // the app's HttpClient (IPv4-first) instead of the engine's QNetworkAccessManager.
    readonly property string resolvedSource: root.source.startsWith("http")
        ? "image://net/" + encodeURIComponent(root.source)
        : root.source

    color: Theme.cardAlt
    radius: root.cornerRadius
    clip: true

    Rectangle {
        anchors.fill: parent
        gradient: Gradient {
            orientation: Gradient.Horizontal
            GradientStop { position: 0.0; color: Theme.accentSoft }
            GradientStop { position: 1.0; color: Theme.cardAlt }
        }
        visible: image.status !== Image.Ready

        Icon {
            anchors.centerIn: parent
            name: image.status === Image.Error ? "close" : "video"
            color: Theme.faintText
            opacity: 0.45
            implicitWidth: Theme.px(18)
            implicitHeight: implicitWidth
        }
    }

    Image {
        id: image
        anchors.fill: parent
        source: root.resolvedSource
        asynchronous: true
        cache: true
        fillMode: root.fill ? Image.PreserveAspectCrop : Image.PreserveAspectFit
        smooth: true
        // 把实际显示尺寸告诉 image provider，让它按需解码；否则每张新闻图
        // 都会按原图分辨率解码，首页几十张图会产生很大的内存峰值。
        sourceSize.width: root.width > 0
                          ? Math.round(root.width * Screen.devicePixelRatio) : 0
        sourceSize.height: root.height > 0
                           ? Math.round(root.height * Screen.devicePixelRatio) : 0
    }

    Rectangle {
        anchors.fill: parent
        radius: root.cornerRadius
        color: "transparent"
        border.width: 1
        border.color: Theme.line
    }
}
