import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15

// CGTN-style home: image hero carousel with dots, text category tabs and a
// flat article list (thumbnail left, relative time + bold title right).
Item {
    id: page

    signal articleRequested(var article)

    property string activeCategory: "全部"
    // 官方 CGTN 接口给出栏目（Accueil / Chine / Monde / Économie ...）时优先用它们；
    // 离线或英文 RSS 模式下退回按文章分类自动生成。
    readonly property bool remoteCategories: Content.categoryNames.length > 0
    readonly property string currentCategory: remoteCategories ? Content.category : activeCategory
    property var categories: {
        if (remoteCategories)
            return Content.categoryNames
        const list = ["全部"]
        for (let i = 0; i < Content.articles.count; ++i) {
            const cat = Content.articles.get(i).category || ""
            if (cat && list.indexOf(cat) < 0)
                list.push(cat)
        }
        return list
    }

    function articleAt(index) {
        if (Content.articles.count <= 0)
            return null
        return Content.articles.get(Math.max(0, Math.min(index, Content.articles.count - 1)))
    }

    // "Il y a 21 m" style relative time for fresh items, French date otherwise.
    function fmtTime(raw) {
        if (!raw || raw.length === 0)
            return ""
        let d = new Date(String(raw))
        if (isNaN(d.getTime()))
            d = new Date(String(raw).replace(" ", "T"))
        if (isNaN(d.getTime()))
            return raw
        const diff = (Date.now() - d.getTime()) / 60000
        if (diff < 1)
            return "À l'instant"
        if (diff < 60)
            return "Il y a " + Math.floor(diff) + " min"
        if (diff < 1440)
            return "Il y a " + Math.floor(diff / 60) + " h"
        if (diff < 2880)
            return "Hier " + Qt.formatDateTime(d, "HH:mm")
        return Qt.formatDate(d, "d MMM") + " · " + Qt.formatDateTime(d, "HH:mm")
    }

    // Carousel picks the freshest articles that actually have an image.
    function heroList() {
        const total = Content.articles.count
        const withImage = []
        const fallback = []
        for (let i = 0; i < total && withImage.length < 5; ++i) {
            const a = Content.articles.get(i)
            if (a.image && a.image.length > 0)
                withImage.push(a)
            else if (fallback.length < 5)
                fallback.push(a)
        }
        return withImage.length > 0 ? withImage : fallback
    }

    Flickable {
        id: flick
        anchors.fill: parent
        contentHeight: column.implicitHeight + Theme.spaceLg
        clip: true
        flickableDirection: Flickable.VerticalFlick
        boundsBehavior: Flickable.StopAtBounds

        Column {
            id: column
            y: Theme.spaceMd
            anchors.left: parent.left
            anchors.right: parent.right
            spacing: Theme.spaceMd

            // ------------------------------------------------------
            // Hero carousel (featured articles, image-backed)
            // ------------------------------------------------------
            Item {
                id: hero
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.margins: Theme.spaceMd
                height: heroCard.height

                property int index: 0

                Rectangle {
                    id: heroCard
                    anchors.left: parent.left
                    anchors.right: parent.right
                    height: heroImage.imageStatus === Image.Ready ? Theme.px(254)
                                                                  : column2.implicitHeight + Theme.px(60)
                    radius: Theme.radiusLg
                    color: Theme.card
                    border.width: 1
                    border.color: Theme.line
                    clip: true

                    function heroArticle() {
                        const list = page.heroList()
                        if (list.length === 0)
                            return null
                        return list[Math.max(0, Math.min(hero.index, list.length - 1))]
                    }

                    RoundedImage {
                        id: heroImage
                        anchors.top: parent.top
                        anchors.left: parent.left
                        anchors.right: parent.right
                        height: imageStatus === Image.Ready ? Theme.px(230) : 0
                        source: {
                            const a = heroCard.heroArticle()
                            return a ? (a.image || "") : ""
                        }
                        visible: imageStatus === Image.Ready
                    }

                    // Gradient over the image bottom so the labels stay readable.
                    Rectangle {
                        anchors.bottom: heroImage.bottom
                        anchors.left: heroImage.left
                        anchors.right: heroImage.right
                        height: Theme.px(90)
                        visible: heroImage.visible
                        gradient: Gradient {
                            orientation: Gradient.Vertical
                            GradientStop { position: 0.0; color: "#00000000" }
                            GradientStop { position: 1.0; color: "#8C000000" }
                        }
                    }

                    Column {
                        id: column2
                        anchors.top: heroImage.visible ? heroImage.bottom : parent.top
                        anchors.topMargin: heroImage.visible ? -Theme.px(64) : 0
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.leftMargin: Theme.spaceMd
                        anchors.rightMargin: Theme.spaceMd

                        Row {
                            spacing: Theme.px(8)
                            Text {
                                text: heroCard.heroArticle() ? (heroCard.heroArticle().category || "Actualité") : ""
                                color: heroImage.visible ? "#6FA8FF" : Theme.link
                                font.pixelSize: Theme.fontSm
                                font.bold: true
                            }
                            Text {
                                text: heroCard.heroArticle() ? page.fmtTime(heroCard.heroArticle().time) : ""
                                color: heroImage.visible ? "#E6E6E6" : Theme.faintText
                                font.pixelSize: Theme.fontSm
                            }
                        }

                        Text {
                            anchors.left: parent.left
                            anchors.right: parent.right
                            text: heroCard.heroArticle() ? (heroCard.heroArticle().title || "") : Settings.languageName + "新闻，边读边学"
                            color: heroImage.visible ? "white" : Theme.text
                            font.pixelSize: Theme.px(22)
                            font.bold: true
                            wrapMode: Text.WordWrap
                            maximumLineCount: 3
                            elide: Text.ElideRight
                        }
                    }

                    MouseArea {
                        anchors.fill: parent
                        onClicked: {
                            const a = heroCard.heroArticle()
                            if (a)
                                page.articleRequested(a)
                        }
                    }
                }

                // Carousel dots
                Row {
                    anchors.horizontalCenter: parent.horizontalCenter
                    anchors.bottom: parent.bottom
                    anchors.bottomMargin: Theme.px(2)
                    spacing: Theme.px(6)
                    visible: page.heroList().length > 1

                    Repeater {
                        model: Math.min(5, page.heroList().length)
                        Rectangle {
                            width: hero.index === index ? Theme.px(18) : Theme.px(6)
                            height: Theme.px(6)
                            radius: Theme.px(3)
                            color: hero.index === index ? Theme.link : "#B3B9C4"
                            Behavior on width { NumberAnimation { duration: 150 } }
                            MouseArea {
                                anchors.fill: parent
                                anchors.margins: -Theme.px(6)
                                onClicked: hero.index = index
                            }
                        }
                    }
                }

                Timer {
                    id: heroTimer
                    interval: 6000
                    repeat: true
                    running: page.heroList().length > 1 && !flick.moving
                    onTriggered: {
                        const n = Math.min(5, page.heroList().length)
                        hero.index = (hero.index + 1) % n
                    }
                }
            }

            // ------------------------------------------------------
            // Category tabs (CGTN: bold black text, no pills)
            // ------------------------------------------------------
            Flickable {
                anchors.left: parent.left
                anchors.right: parent.right
                height: Theme.px(36)
                contentWidth: tabsRow.implicitWidth
                flickableDirection: Flickable.HorizontalFlick
                clip: true

                Row {
                    id: tabsRow
                    spacing: Theme.spaceLg
                    anchors.left: parent.left
                    anchors.margins: Theme.spaceMd

                    Repeater {
                        model: page.categories
                        delegate: Item {
                            height: Theme.px(36)
                            width: tabText.implicitWidth
                            Text {
                                id: tabText
                                anchors.verticalCenter: parent.verticalCenter
                                text: modelData
                                color: modelData === page.currentCategory ? Theme.text : Theme.faintText
                                font.pixelSize: modelData === page.currentCategory ? Theme.fontLg : Theme.fontMd
                                font.bold: modelData === page.currentCategory
                            }
                            MouseArea {
                                anchors.fill: parent
                                anchors.margins: -Theme.px(4)
                                onClicked: {
                                    if (page.remoteCategories)
                                        Content.selectCategory(modelData)
                                    else
                                        page.activeCategory = modelData
                                }
                            }
                        }
                    }
                }
            }

            // ------------------------------------------------------
            // Article list (CGTN flat rows)
            // ------------------------------------------------------
            Column {
                anchors.left: parent.left
                anchors.right: parent.right
                spacing: 0

                Repeater {
                    id: articleList
                    model: page.remoteCategories ? Content.articles
                         : (page.activeCategory === "全部" ? Content.articles : filteredModel)

                    delegate: Item {
                        anchors.left: parent.left
                        anchors.right: parent.right
                        height: Theme.px(96)

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: Theme.spaceMd
                            anchors.rightMargin: Theme.spaceMd
                            spacing: Theme.spaceMd

                            RoundedImage {
                                Layout.preferredWidth: Theme.px(132)
                                Layout.preferredHeight: Theme.px(80)
                                source: model.image || ""
                            }

                            ColumnLayout {
                                Layout.fillWidth: true
                                Layout.fillHeight: true
                                spacing: Theme.px(6)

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
                                RowLayout {
                                    Layout.fillWidth: true
                                    Text {
                                        text: page.fmtTime(model.time)
                                        color: Theme.faintText
                                        font.pixelSize: Theme.fontXs
                                    }
                                    Text {
                                        text: model.source || ""
                                        color: Theme.faintText
                                        font.pixelSize: Theme.fontXs
                                        elide: Text.ElideRight
                                        Layout.fillWidth: true
                                        horizontalAlignment: Text.AlignRight
                                    }
                                }
                            }
                        }

                        Rectangle {
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.bottom: parent.bottom
                            anchors.leftMargin: Theme.spaceMd
                            anchors.rightMargin: Theme.spaceMd
                            height: 1
                            color: Theme.line
                        }

                        MouseArea {
                            anchors.fill: parent
                            onClicked: page.articleRequested(model)
                        }
                    }
                }
            }
        }
    }

    // Category filtering without mutating the shared Content model.
    ListModel {
        id: filteredModel
    }

    function rebuildFiltered() {
        filteredModel.clear()
        for (let i = 0; i < Content.articles.count; ++i) {
            const article = Content.articles.get(i)
            if (page.activeCategory === "全部" || article.category === page.activeCategory)
                filteredModel.append(article)
        }
    }

    Connections {
        target: Content
        function onLoaded() { page.rebuildFiltered() }
    }
    onActiveCategoryChanged: page.rebuildFiltered()
    Component.onCompleted: page.rebuildFiltered()
}
