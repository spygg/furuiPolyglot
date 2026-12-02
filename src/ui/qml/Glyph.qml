import QtQuick 2.15

// 兼容层：老页面还在用 `Glyph { name: "back"; font.pixelSize: ... }`。
// 这里保留 Text 基类（这样 font.pixelSize / color 依然可写），但把文字隐藏，
// 改由 Icon 按 font.pixelSize 的尺寸绘制矢量图标 —— 一次性把所有旧页面
// 从「依赖系统字形的 Unicode 符号」升级成统一的线性图标。
Text {
    id: glyph

    property string name: "home"

    readonly property var nameMap: ({
        "home": "home",
        "tv": "tv",
        "radio": "radio",
        "video": "video",
        "learn": "star",
        "search": "search",
        "back": "back",
        "play": "play",
        "pause": "pause",
        "stop": "stop",
        "translate": "translate",
        "plus": "plus",
        "minus": "minus",
        "close": "close",
        "star": "star",
        "trash": "trash",
        "settings": "settings",
        "volume": "volume",
        "check": "check",
        "more": "more",
        "filter": "filter",
        "refresh": "refresh",
        "fullscreen": "fullscreen",
        "restore": "fullscreen",
        "bookmark": "vocab",
        "read": "read",
        "vocab": "vocab",
        "speaker": "speaker",
        "headphones": "headphones",
        "right": "right"
    })

    text: ""
    color: Theme.text

    Icon {
        id: icon
        anchors.centerIn: parent
        width: glyph.font.pixelSize
        height: width
        name: glyph.nameMap[glyph.name] || "home"
        color: glyph.color
        // 字号越大线越粗，视觉重量才一致
        weight: Math.max(1.5, glyph.font.pixelSize / 13)
    }
}
