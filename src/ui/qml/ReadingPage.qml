import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15

// 每日法语阅读：分级双语文章库（A1–B2），带阅读进度。
Item {
    id: page

    signal readingRequested(var item)

    property string levelFilter: "全部"
    readonly property var progressMap: Settings.readingProgressAll
    readonly property var levels: ["全部", "A1", "A2", "B1", "B2"]

    function pct(id) {
        return Math.max(0, Math.min(100, Number(progressMap[id] || 0)))
    }

    function lastReading() {
        const id = Settings.lastReadingId
        if (!id)
            return null
        for (let i = 0; i < Content.readings.count; ++i) {
            const item = Content.readings.get(i)
            if (item.id === id)
                return item
        }
        return null
    }

    // ListView 虚拟化：文章卡（封面渐变 + 进度条 + 多个文本）较重，
    // 视口外的卡片不再一次性全部创建。
    ListView {
        id: list
        anchors.fill: parent
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        spacing: 0
        model: Content.readings
        cacheBuffer: Theme.px(600)

        header: Column {
            id: body
            width: list.width
            spacing: Theme.spaceMd

            // 标题区
            Column {
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.leftMargin: Theme.spaceMd
                anchors.rightMargin: Theme.spaceMd
                topPadding: Theme.spaceMd
                spacing: Theme.px(4)

                Text {
                    text: "每日阅读"
                    color: Theme.text
                    font.pixelSize: Theme.fontXl
                    font.bold: true
                }
                Text {
                    text: "分级双语短文 · 点词查义 · 进度自动保存"
                    color: Theme.faintText
                    font.pixelSize: Theme.fontXs
                }
            }

            // 继续阅读
            Rectangle {
                id: hero
                visible: page.lastReading() !== null
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.margins: Theme.spaceMd
                height: Theme.px(132)
                radius: Theme.radiusXl
                color: "#132A4A"
                clip: true

                gradient: Gradient {
                    orientation: Gradient.Horizontal
                    GradientStop { position: 0.0; color: "#0F2444" }
                    GradientStop { position: 1.0; color: "#204A86" }
                }

                // 装饰圆
                Rectangle {
                    width: Theme.px(190); height: width; radius: width / 2
                    x: hero.width - width * 0.55
                    y: -height * 0.32
                    color: "#14FFFFFF"
                }
                Rectangle {
                    width: Theme.px(120); height: width; radius: width / 2
                    x: hero.width - width * 0.1
                    y: hero.height - height * 0.5
                    color: "#0DFFFFFF"
                }

                Column {
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.margins: Theme.spaceLg
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: Theme.px(7)

                    Text {
                        text: "CONTINUER · 继续阅读"
                        color: "#D9C083"
                        font.pixelSize: Theme.fontXs
                        font.bold: true
                        font.letterSpacing: Theme.px(1)
                    }
                    Text {
                        width: parent.width
                        text: page.lastReading() ? page.lastReading().title : ""
                        color: "white"
                        font.pixelSize: Theme.px(20)
                        font.bold: true
                        elide: Text.ElideRight
                    }
                    Row {
                        spacing: Theme.spaceSm
                        Rectangle {
                            width: Theme.px(120)
                            height: Theme.px(4)
                            radius: Theme.px(2)
                            color: "#33FFFFFF"
                            Rectangle {
                                width: parent.width * page.pct(page.lastReading() ? page.lastReading().id : "") / 100
                                height: parent.height
                                radius: parent.radius
                                color: "#D9C083"
                            }
                        }
                        Text {
                            text: page.pct(page.lastReading() ? page.lastReading().id : "") + "%"
                            color: "#B9C6DA"
                            font.pixelSize: Theme.fontXs
                        }
                    }
                }

                MouseArea {
                    anchors.fill: parent
                    cursorShape: Qt.PointingHandCursor
                    onClicked: {
                        const item = page.lastReading()
                        if (item)
                            page.readingRequested(item)
                    }
                }
            }

            // 等级筛选
            Row {
                anchors.left: parent.left
                anchors.leftMargin: Theme.spaceMd
                spacing: Theme.spaceSm

                Repeater {
                    model: page.levels
                    delegate: Rectangle {
                        width: chipText.implicitWidth + Theme.px(26)
                        height: Theme.px(32)
                        radius: Theme.px(16)
                        color: page.levelFilter === modelData ? Theme.text : Theme.card
                        border.width: 1
                        border.color: page.levelFilter === modelData ? Theme.text : Theme.line

                        Text {
                            id: chipText
                            anchors.centerIn: parent
                            text: modelData
                            color: page.levelFilter === modelData ? Theme.bg : Theme.subText
                            font.pixelSize: Theme.fontSm
                            font.bold: page.levelFilter === modelData
                        }
                        MouseArea {
                            anchors.fill: parent
                            cursorShape: Qt.PointingHandCursor
                            onClicked: page.levelFilter = modelData
                        }
                    }
                }
            }
        }

        // 文章卡片
        delegate: Item {
                width: ListView.view ? ListView.view.width : 0
                // 筛选掉的关卡高度归零；间距并入自身高度，避免 ListView 的
                // spacing 给不可见 delegate 也留出空隙。
                height: card.visible ? card.height + Theme.spaceMd : 0

                Rectangle {
                    id: card
                    visible: page.levelFilter === "全部" || model.level === page.levelFilter
                    anchors.top: parent.top
                    x: Theme.spaceMd
                    width: parent.width - Theme.spaceMd * 2
                    height: Theme.px(124)
                    radius: Theme.radiusLg
                    color: hover.containsMouse ? Theme.hover : Theme.card
                    border.width: 1
                    border.color: hover.containsMouse ? Theme.levelColor(model.level) : Theme.line

                    Behavior on color { ColorAnimation { duration: 120 } }

                    RowLayout {
                        anchors.fill: parent
                        anchors.margins: Theme.spaceSm + Theme.px(2)
                        spacing: Theme.spaceMd

                        // 封面
                        Rectangle {
                            Layout.preferredWidth: Theme.px(92)
                            Layout.fillHeight: true
                            radius: Theme.radiusMd
                            clip: true
                            color: Qt.alpha(Theme.levelColor(model.level), 0.16)

                            gradient: Gradient {
                                orientation: Gradient.Vertical
                                GradientStop { position: 0.0; color: Qt.alpha(Theme.levelColor(model.level), 0.30) }
                                GradientStop { position: 1.0; color: Qt.alpha(Theme.levelColor(model.level), 0.06) }
                            }

                            Text {
                                anchors.centerIn: parent
                                text: (model.title || "?")[0]
                                color: Theme.levelColor(model.level)
                                font.pixelSize: Theme.px(34)
                                font.bold: true
                                opacity: 0.85
                            }

                            Rectangle {
                                anchors.left: parent.left
                                anchors.top: parent.top
                                anchors.margins: Theme.px(6)
                                width: Theme.px(30)
                                height: Theme.px(17)
                                radius: Theme.px(4)
                                color: Theme.levelColor(model.level)
                                Text {
                                    anchors.centerIn: parent
                                    text: model.level || ""
                                    color: "white"
                                    font.pixelSize: Theme.px(10)
                                    font.bold: true
                                }
                            }
                        }

                        ColumnLayout {
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            spacing: Theme.px(5)

                            Text {
                                Layout.fillWidth: true
                                text: model.title || ""
                                color: Theme.text
                                font.pixelSize: Theme.fontMd
                                font.bold: true
                                wrapMode: Text.WordWrap
                                maximumLineCount: 2
                                elide: Text.ElideRight
                            }
                            Text {
                                Layout.fillWidth: true
                                text: (model.subtitle || "") + "  ·  " + (model.category || "")
                                color: Theme.faintText
                                font.pixelSize: Theme.fontXs
                                elide: Text.ElideRight
                            }

                            Item { Layout.fillHeight: true }

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: Theme.spaceSm

                                Text {
                                    text: (model.minutes || 3) + " min"
                                    color: Theme.faintText
                                    font.pixelSize: Theme.px(10)
                                }
                                Text {
                                    text: (model.paragraphs ? model.paragraphs.length : 0) + " 段"
                                    color: Theme.faintText
                                    font.pixelSize: Theme.px(10)
                                }
                                Item { Layout.fillWidth: true }
                                Text {
                                    text: page.pct(model.id) > 0
                                          ? (page.pct(model.id) >= 100 ? "已读完" : page.pct(model.id) + "%")
                                          : "未开始"
                                    color: page.pct(model.id) >= 100
                                           ? Theme.levelColor("A1")
                                           : (page.pct(model.id) > 0 ? Theme.accent : Theme.faintText)
                                    font.pixelSize: Theme.px(10)
                                    font.bold: page.pct(model.id) > 0
                                }
                            }

                            // 细进度条
                            Rectangle {
                                Layout.fillWidth: true
                                height: Theme.px(3)
                                radius: Theme.px(2)
                                color: Theme.cardAlt
                                Rectangle {
                                    width: parent.width * page.pct(model.id) / 100
                                    height: parent.height
                                    radius: parent.radius
                                    color: Theme.levelColor(model.level)
                                }
                            }
                        }
                    }

                    MouseArea {
                        id: hover
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: page.readingRequested(model)
                    }
                }
            }

            footer: Item { width: list.width; height: Theme.spaceSm }
        }
    }
