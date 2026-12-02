import QtQuick 2.15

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
    }

    Image {
        id: image
        anchors.fill: parent
        source: root.resolvedSource
        asynchronous: true
        cache: true
        fillMode: root.fill ? Image.PreserveAspectCrop : Image.PreserveAspectFit
        smooth: true
    }

    Rectangle {
        anchors.fill: parent
        radius: root.cornerRadius
        color: "transparent"
        border.width: 1
        border.color: Theme.line
    }
}
