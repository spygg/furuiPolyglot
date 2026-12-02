import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15

Item {
    id: page
    signal backRequested()

    Rectangle {
        anchors.fill: parent
        color: Theme.bg
    }

    Rectangle {
        id: toolbar
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.right: parent.right
        height: Theme.titleBarHeight
        color: Theme.surface
        border.width: 1
        border.color: Theme.line

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: Theme.spaceSm
            anchors.rightMargin: Theme.spaceMd
            Glyph {
                name: "back"
                color: Theme.text
                font.pixelSize: Theme.px(26)
                MouseArea { anchors.fill: parent; onClicked: page.backRequested() }
            }
            Text {
                Layout.fillWidth: true
                text: "设置"
                color: Theme.text
                font.pixelSize: Theme.fontLg
                font.bold: true
            }
        }
    }

    Flickable {
        anchors.top: toolbar.bottom
        anchors.bottom: parent.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        contentHeight: settingsColumn.implicitHeight + Theme.spaceLg
        clip: true

        Column {
            id: settingsColumn
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.margins: Theme.spaceMd
            spacing: Theme.spaceMd

            // Appearance -------------------------------------------------
            Text {
                text: "外观"
                color: Theme.accent
                font.pixelSize: Theme.fontSm
                font.bold: true
            }

            Rectangle {
                width: parent.width
                height: Theme.px(58)
                radius: Theme.radiusMd
                color: Theme.card
                border.width: 1
                border.color: Theme.line

                RowLayout {
                    anchors.fill: parent
                    anchors.margins: Theme.spaceMd
                    Text {
                        Layout.fillWidth: true
                        text: "主题模式"
                        color: Theme.text
                        font.pixelSize: Theme.fontMd
                    }
                    Repeater {
                        model: ["跟随系统", "浅色", "深色"]
                        delegate: Rectangle {
                            Layout.preferredWidth: Theme.px(78)
                            Layout.preferredHeight: Theme.px(30)
                            radius: Theme.radiusSm
                            color: Settings.themeMode === index ? Theme.accent : Theme.cardAlt
                            Text {
                                anchors.centerIn: parent
                                text: modelData
                                color: Settings.themeMode === index ? "white" : Theme.subText
                                font.pixelSize: Theme.fontXs
                            }
                            MouseArea {
                                anchors.fill: parent
                                onClicked: Settings.themeMode = index
                            }
                        }
                    }
                }
            }

            Rectangle {
                width: parent.width
                height: Theme.px(72)
                radius: Theme.radiusMd
                color: Theme.card
                border.width: 1
                border.color: Theme.line

                RowLayout {
                    anchors.fill: parent
                    anchors.margins: Theme.spaceMd
                    Text {
                        text: "字体大小"
                        color: Theme.text
                        font.pixelSize: Theme.fontMd
                    }
                    Item { Layout.fillWidth: true }
                    Rectangle {
                        width: Theme.px(30); height: Theme.px(30); radius: Theme.radiusSm
                        color: Theme.cardAlt
                        Text { anchors.centerIn: parent; text: "-"; color: Theme.text; font.pixelSize: Theme.fontMd }
                        MouseArea { anchors.fill: parent; onClicked: Settings.fontScale = Math.max(0.8, Settings.fontScale - 0.1) }
                    }
                    Text {
                        text: Math.round(Settings.fontScale * 100) + "%"
                        color: Theme.accent
                        font.pixelSize: Theme.fontSm
                        Layout.preferredWidth: Theme.px(48)
                        horizontalAlignment: Text.AlignHCenter
                    }
                    Rectangle {
                        width: Theme.px(30); height: Theme.px(30); radius: Theme.radiusSm
                        color: Theme.cardAlt
                        Text { anchors.centerIn: parent; text: "+"; color: Theme.text; font.pixelSize: Theme.fontMd }
                        MouseArea { anchors.fill: parent; onClicked: Settings.fontScale = Math.min(1.8, Settings.fontScale + 0.1) }
                    }
                }
            }

            // Translation ------------------------------------------------
            Text {
                text: "翻译与学习"
                color: Theme.accent
                font.pixelSize: Theme.fontSm
                font.bold: true
            }

            Rectangle {
                width: parent.width
                height: Theme.px(58)
                radius: Theme.radiusMd
                color: Theme.card
                border.width: 1
                border.color: Theme.line

                RowLayout {
                    anchors.fill: parent
                    anchors.margins: Theme.spaceMd
                    Text {
                        Layout.fillWidth: true
                        text: "在线翻译源"
                        color: Theme.text
                        font.pixelSize: Theme.fontMd
                    }
                    Repeater {
                        model: ["Google", "MyMemory", "Libre"]
                        delegate: Rectangle {
                            Layout.preferredWidth: Theme.px(70)
                            Layout.preferredHeight: Theme.px(30)
                            radius: Theme.radiusSm
                            color: Settings.translationProvider === index ? Theme.accent : Theme.cardAlt
                            Text {
                                anchors.centerIn: parent
                                text: modelData
                                color: Settings.translationProvider === index ? "white" : Theme.subText
                                font.pixelSize: Theme.fontXs
                            }
                            MouseArea {
                                anchors.fill: parent
                                onClicked: Settings.translationProvider = index
                            }
                        }
                    }
                }
            }

            ToggleRow {
                width: parent.width
                label: "进入文章时自动逐句翻译"
                checked: Settings.autoTranslateSentences
                onToggled: Settings.autoTranslateSentences = checked
            }
            ToggleRow {
                width: parent.width
                label: "单词弹窗显示音标"
                checked: Settings.showPhonetic
                onToggled: Settings.showPhonetic = checked
            }

            // Playback ---------------------------------------------------
            Text {
                text: "播放"
                color: Theme.accent
                font.pixelSize: Theme.fontSm
                font.bold: true
            }

            ToggleRow {
                width: parent.width
                label: "关闭窗口时后台播放"
                checked: Settings.backgroundPlay
                onToggled: Settings.backgroundPlay = checked
            }

            Rectangle {
                width: parent.width
                height: Theme.px(72)
                radius: Theme.radiusMd
                color: Theme.card
                border.width: 1
                border.color: Theme.line

                RowLayout {
                    anchors.fill: parent
                    anchors.margins: Theme.spaceMd
                    Text {
                        text: "音量"
                        color: Theme.text
                        font.pixelSize: Theme.fontMd
                    }
                    Slider {
                        Layout.fillWidth: true
                        from: 0
                        to: 1
                        stepSize: 0.01
                        value: Settings.volume
                        onValueChanged: Settings.volume = value
                        background: Rectangle {
                            anchors.verticalCenter: parent.verticalCenter
                            width: parent.width
                            height: Theme.px(4)
                            radius: Theme.px(2)
                            color: Theme.line
                        }
                        handle: Rectangle {
                            x: parent.leftPadding + parent.visualPosition * (parent.availableWidth - width)
                            y: parent.topPadding + parent.availableHeight / 2 - height / 2
                            width: Theme.px(18); height: Theme.px(18)
                            radius: Theme.px(9)
                            color: Theme.accent
                        }
                    }
                    Text {
                        text: Math.round(Settings.volume * 100) + "%"
                        color: Theme.faintText
                        font.pixelSize: Theme.fontXs
                    }
                }
            }

            Text {
                width: parent.width
                text: "FuruiFrench v" + AppVersion + "  ·  参考 CGTN 界面设计"
                color: Theme.faintText
                font.pixelSize: Theme.fontXs
                horizontalAlignment: Text.AlignHCenter
                topPadding: Theme.spaceMd
            }
        }
    }
}
