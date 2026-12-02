import QtQuick 2.15
import QtQuick.Layouts 1.15
import QtQuick.Controls 2.15

// Popup shown when the reader taps a word.  Local dictionary hits are
// instant; unknown words are translated online by the C++ backend.
Rectangle {
    id: popup

    property string word: ""
    property string phonetic: ""
    property string meaning: ""
    property string example: ""
    property string source: ""
    property bool ok: true
    property int currentRequest: -1
    property bool loading: false
    property real anchorX: 0
    property real anchorY: 0

    // 释义异步返回后弹窗会变高；如果只按初始高度定位，长释义会超出窗口底部。
    onImplicitHeightChanged: if (visible) reposition()

    width: Theme.px(320)
    implicitHeight: layout.implicitHeight + Theme.px(24)
    radius: Theme.radiusLg
    color: Theme.surface
    border.width: 1
    border.color: Theme.line
    visible: false
    z: 9000

    signal closed()

    ColumnLayout {
        id: layout
        anchors.fill: parent
        anchors.margins: Theme.px(12)
        spacing: Theme.px(8)

        RowLayout {
            Layout.fillWidth: true
            Text {
                Layout.fillWidth: true
                text: popup.word
                color: Theme.text
                font.pixelSize: Theme.fontLg
                font.bold: true
                wrapMode: Text.WrapAnywhere
            }
            Rectangle {
                width: Theme.px(28)
                height: Theme.px(28)
                radius: Theme.px(14)
                color: speakMa.containsMouse ? Theme.accentSoft : "transparent"
                Icon {
                    anchors.centerIn: parent
                    name: "speaker"
                    color: speakMa.containsMouse ? Theme.accent : Theme.subText
                    implicitWidth: Theme.px(15)
                    implicitHeight: implicitWidth
                }
                MouseArea {
                    id: speakMa
                    anchors.fill: parent
                    hoverEnabled: true
                    onClicked: Speech.speak(popup.word)
                }
            }
            Icon {
                name: "close"
                color: Theme.subText
                implicitWidth: Theme.px(14)
                implicitHeight: implicitWidth
                MouseArea { anchors.fill: parent; onClicked: popup.close() }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            visible: popup.phonetic.length > 0 && Settings.showPhonetic
            Text {
                text: "[" + popup.phonetic + "]"
                color: Theme.accent
                font.pixelSize: Theme.fontSm
            }
            Text {
                Layout.fillWidth: true
                text: popup.source === "local" ? "本地词典"
                      : popup.source === "youdao" ? "有道词典"
                      : popup.source === "mymemory" ? "MyMemory"
                      : popup.source === "online" ? "在线翻译" : ""
                color: Theme.faintText
                font.pixelSize: Theme.fontXs
                horizontalAlignment: Text.AlignRight
            }
        }

        Rectangle {
            Layout.fillWidth: true
            height: 1
            color: Theme.line
        }

        Text {
            Layout.fillWidth: true
            text: popup.loading ? "查询中…" : (popup.meaning || "暂无释义")
            color: popup.ok ? Theme.text : Theme.accent
            font.pixelSize: Theme.fontMd
            wrapMode: Text.Wrap
        }

        Text {
            Layout.fillWidth: true
            text: popup.example
            color: Theme.subText
            font.pixelSize: Theme.fontSm
            wrapMode: Text.Wrap
            visible: text.length > 0
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.px(8)

            Rectangle {
                Layout.fillWidth: true
                height: Theme.px(34)
                radius: Theme.radiusSm
                color: Theme.accentSoft
                Text {
                    anchors.centerIn: parent
                    text: "加入生词本"
                    color: Theme.accent
                    font.pixelSize: Theme.fontSm
                }
                MouseArea {
                    anchors.fill: parent
                    onClicked: {
                        const entry = {
                            word: popup.word,
                            phonetic: popup.phonetic,
                            meaning: popup.meaning,
                            example: popup.example
                        }
                        AppTranslate.addWord(entry)
                    }
                }
            }

            Rectangle {
                width: Theme.px(64)
                height: Theme.px(34)
                radius: Theme.radiusSm
                color: Theme.cardAlt
                Text {
                    anchors.centerIn: parent
                    text: "关闭"
                    color: Theme.subText
                    font.pixelSize: Theme.fontSm
                }
                MouseArea { anchors.fill: parent; onClicked: popup.close() }
            }
        }
    }

    Connections {
        target: AppTranslate
        function onWordReady(requestId, word, result) {
            if (requestId !== popup.currentRequest || !popup.visible)
                return
            popup.loading = false
            popup.word = result.word || word
            popup.phonetic = result.phonetic || ""
            popup.meaning = result.meaning || ""
            popup.example = result.example || ""
            popup.source = result.source || ""
            popup.ok = result.ok !== false
        }
    }

    function show(word, x, y, requestId) {
        popup.currentRequest = requestId
        popup.word = word
        popup.phonetic = ""
        popup.meaning = ""
        popup.example = ""
        popup.source = ""
        popup.ok = true
        popup.loading = true

        popup.anchorX = x
        popup.anchorY = y
        popup.visible = true
        popup.reposition()

        AppTranslate.lookupWord(word, requestId)
    }

    // Clamp inside the window so the popup never disappears off-screen.
    function reposition() {
        const margin = Theme.px(8)
        popup.x = Math.max(margin,
                           Math.min(popup.anchorX, popup.parent.width - popup.width - margin))
        popup.y = Math.max(margin,
                           Math.min(popup.anchorY,
                                    popup.parent.height - popup.implicitHeight - margin))
    }

    function close() {
        popup.visible = false
        popup.closed()
    }
}
