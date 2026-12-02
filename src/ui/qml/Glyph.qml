import QtQuick 2.15

// Lightweight icon drawn with a Unicode glyph.  Keeps the project free of
// image assets while staying crisp at every uiScale.
Text {
    id: glyph

    property string name: "home"

    readonly property var glyphs: ({
        "home":     "\u2302",
        "tv":       "\u25A3",
        "radio":    "\u25C9",
        "video":    "\u25B7",
        "learn":    "\u2726",
        "search":   "\u2315",
        "back":     "\u2039",
        "play":     "\u25B6",
        "pause":    "\u2759\u2759",
        "stop":     "\u25A0",
        "translate":"\u8BD1",
        "plus":     "+",
        "close":    "\u00D7",
        "star":     "\u2605",
        "trash":    "\u2716",
        "settings": "\u2699",
        "volume":   "\u266A",
        "check":    "\u2713",
        "more":     "\u22EF",
        "filter":   "\u2630",
        "refresh":  "\u21BB",
        "fullscreen": "\u26F6",
        "restore":  "\u2922",
        "bookmark": "\u2913"
    })

    // Android Noto lacks U+2302 (house) / U+2315 (search) / U+272A / U+2759
    // (pause bars); swap for symbols this platform's fonts actually cover.
    readonly property var androidOverrides: ({
        "home": "\u2605",
        "search": "\uD83D\uDD0D",
        "pause": "\u2016"
    })

    text: Qt.platform.os === "android" && androidOverrides[name]
          ? androidOverrides[name]
          : (glyphs[name] || name)
    horizontalAlignment: Text.AlignHCenter
    verticalAlignment: Text.AlignVCenter
    // Segoe UI Symbol only exists on Windows; elsewhere let the system font
    // stack resolve the symbols (Android Noto covers them).
    font.family: Qt.platform.os === "windows" ? "Segoe UI Symbol" : ""
    font.pixelSize: Theme.px(20)
    color: Theme.text
}
