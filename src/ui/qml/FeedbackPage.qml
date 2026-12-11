import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15

Item {
    id: page
    signal backRequested()

    property bool sending: false
    property bool includeLog: true
    property string notice: ""

    Connections {
        target: Feedback
        function onSendFinished(ok, message) {
            page.sending = false
            page.notice = message
        }
        function onPhotosChanged() {
            page.notice = ""
        }
    }

    Rectangle { anchors.fill: parent; color: Theme.bg }

    Rectangle {
        id: toolbar
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.right: parent.right
        height: Theme.titleBarHeight + win.headerInset
        color: Theme.surface
        border.width: 1
        border.color: Theme.line

        RowLayout {
            anchors.fill: parent
            anchors.topMargin: win.headerInset
            anchors.leftMargin: Theme.spaceSm
            anchors.rightMargin: Theme.spaceMd
            Icon {
                name: "back"
                color: Theme.text
                size: Theme.px(26)
                MouseArea { anchors.fill: parent; onClicked: page.backRequested() }
            }
            Text {
                Layout.fillWidth: true
                text: "意见反馈"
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
        contentHeight: col.implicitHeight + Theme.spaceLg
        clip: true

        Column {
            id: col
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.margins: Theme.spaceMd
            anchors.top: parent.top
            spacing: Theme.spaceMd

            Text {
                width: parent.width
                text: "遇到问题或有建议？写下来告诉我，会附带应用版本与最近日志，方便定位。"
                color: Theme.subText
                font.pixelSize: Theme.fontSm
                wrapMode: Text.Wrap
                lineHeight: 1.5
            }

            Rectangle {
                width: parent.width
                height: Theme.px(180)
                radius: Theme.radiusMd
                color: Theme.surface
                border.width: 1
                border.color: Theme.line

                TextEdit {
                    id: bodyInput
                    anchors.fill: parent
                    anchors.margins: Theme.px(12)
                    wrapMode: TextEdit.Wrap
                    font.pixelSize: Theme.fontMd
                    color: Theme.text
                    selectionColor: Theme.accentSoft
                    text: ""
                    Text {
                        anchors.centerIn: parent
                        visible: bodyInput.text.length === 0
                        text: "在这里写下你的想法…"
                        color: Theme.faintText
                        font.pixelSize: Theme.fontMd
                    }
                }
            }

            // 照片区
            Rectangle {
                width: parent.width
                radius: Theme.radiusMd
                color: Theme.card
                border.width: 1
                border.color: Theme.line
                height: photoCol.height + Theme.spaceMd * 2

                Column {
                    id: photoCol
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.margins: Theme.spaceMd
                    spacing: Theme.spaceSm

                    RowLayout {
                        width: parent.width
                        spacing: Theme.spaceSm
                        Text {
                            Layout.fillWidth: true
                            text: "照片（可选，最多 " + Feedback.maxPhotos + " 张）"
                            color: Theme.text
                            font.pixelSize: Theme.fontSm
                            elide: Text.ElideRight
                        }
                        Text {
                            id: countText
                            text: Feedback.photos.length + " / " + Feedback.maxPhotos
                            color: Theme.faintText
                            font.pixelSize: Theme.fontXs
                        }
                        Rectangle {
                            id: addBtn
                            width: Theme.px(72)
                            height: Theme.px(30)
                            radius: height / 2
                            color: Theme.accentSoft
                            Text {
                                anchors.centerIn: parent
                                text: "＋ 添加"
                                color: Theme.accent
                                font.pixelSize: Theme.fontXs
                            }
                            MouseArea {
                                anchors.fill: parent
                                onClicked: Feedback.pickPhotos()
                            }
                        }
                    }

                    Flow {
                        width: parent.width
                        spacing: Theme.spaceSm
                        visible: Feedback.photos.length > 0
                        Repeater {
                            model: Feedback.photos
                            delegate: Rectangle {
                                width: Theme.px(72)
                                height: Theme.px(72)
                                radius: Theme.radiusSm
                                color: Theme.cardAlt
                                clip: true
                                Image {
                                    anchors.fill: parent
                                    source: "file://" + modelData
                                    fillMode: Image.PreserveAspectCrop
                                    asynchronous: true
                                }
                                Rectangle {
                                    anchors.top: parent.top
                                    anchors.right: parent.right
                                    width: Theme.px(20)
                                    height: Theme.px(20)
                                    color: Theme.overlay
                                    radius: width / 2
                                    Text {
                                        anchors.centerIn: parent
                                        text: "×"
                                        color: "white"
                                        font.pixelSize: Theme.fontXs
                                    }
                                    MouseArea {
                                        anchors.fill: parent
                                        onClicked: Feedback.removePhoto(index)
                                    }
                                }
                            }
                        }
                    }

                    Text {
                        width: parent.width
                        visible: Feedback.photos.length === 0
                        text: "没有附带照片"
                        color: Theme.faintText
                        font.pixelSize: Theme.fontXs
                    }
                }
            }

            ToggleRow {
                width: parent.width
                label: "附带最近日志（帮助定位问题）"
                checked: page.includeLog
                onToggled: function(on) { page.includeLog = on }
            }

            Rectangle {
                width: parent.width
                height: Theme.px(46)
                radius: height / 2
                color: page.sending ? Theme.faintText : Theme.accent
                opacity: bodyInput.text.trim().length > 0 && !page.sending ? 1 : 0.45

                Text {
                    anchors.centerIn: parent
                    text: page.sending ? "正在打开邮件…" : "通过邮件发送"
                    color: "white"
                    font.pixelSize: Theme.fontMd
                    font.bold: true
                }
                MouseArea {
                    anchors.fill: parent
                    enabled: bodyInput.text.trim().length > 0 && !page.sending
                    onClicked: {
                        page.sending = true
                        Feedback.send(bodyInput.text, page.includeLog)
                    }
                }
            }

            Text {
                width: parent.width
                visible: page.notice.length > 0
                text: page.notice
                color: Theme.subText
                font.pixelSize: Theme.fontXs
                wrapMode: Text.Wrap
                horizontalAlignment: Text.AlignHCenter
            }

            Text {
                width: parent.width
                text: "反馈将发送到 justrock@outlook.com"
                color: Theme.faintText
                font.pixelSize: Theme.fontXs
                horizontalAlignment: Text.AlignHCenter
                topPadding: Theme.spaceSm
            }
        }
    }
}
