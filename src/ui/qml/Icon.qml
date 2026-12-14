import QtQuick 2.15

// 统一的线性图标（24×24 网格，Canvas 绘制）。
// 用矢量描边而不是 Unicode 字形：不同平台的字形宽高、基线都不一样，
// 之前用 ◉/▣ 这类符号在安卓上会糊成一团，位置也对不齐。
Item {
    id: root

    property string name: "home"
    property color color: Theme.text
    property real weight: 1.8       // 线宽（视口单位）
    property bool filled: false

    // 方便 old-style 调用点：size 直接给出图标边长
    property real size: Theme.px(22)

    implicitWidth: size === 0 ? Theme.px(22) : size
    implicitHeight: implicitWidth

    onNameChanged: canvas.requestPaint()
    onColorChanged: canvas.requestPaint()
    onFilledChanged: canvas.requestPaint()
    onSizeChanged: canvas.requestPaint()
    onWidthChanged: canvas.requestPaint()
    onHeightChanged: canvas.requestPaint()

    Canvas {
        id: canvas
        anchors.fill: parent
        antialiasing: true

        onPaint: {
            var ctx = getContext("2d")
            ctx.setTransform(1, 0, 0, 1, 0, 0)
            ctx.clearRect(0, 0, width, height)
            var s = Math.min(width, height) / 24
            ctx.scale(s, s)
            ctx.strokeStyle = root.color
            ctx.fillStyle = root.color
            ctx.lineWidth = root.weight
            ctx.lineCap = "round"
            ctx.lineJoin = "round"

            // Qt 的 Canvas 没有 roundRect，自己画一个
            function rr(x, y, w, h, r) {
                ctx.beginPath()
                ctx.moveTo(x + r, y)
                ctx.lineTo(x + w - r, y)
                ctx.quadraticCurveTo(x + w, y, x + w, y + r)
                ctx.lineTo(x + w, y + h - r)
                ctx.quadraticCurveTo(x + w, y + h, x + w - r, y + h)
                ctx.lineTo(x + r, y + h)
                ctx.quadraticCurveTo(x, y + h, x, y + h - r)
                ctx.lineTo(x, y + r)
                ctx.quadraticCurveTo(x, y, x + r, y)
                ctx.closePath()
            }

            switch (root.name) {
            case "home":
                ctx.beginPath()
                ctx.moveTo(3.5, 10.8)
                ctx.lineTo(12, 3.8)
                ctx.lineTo(20.5, 10.8)
                ctx.moveTo(5.5, 9.6)
                ctx.lineTo(5.5, 20)
                ctx.lineTo(18.5, 20)
                ctx.lineTo(18.5, 9.6)
                ctx.moveTo(9.8, 20)
                ctx.lineTo(9.8, 14.6)
                ctx.lineTo(14.2, 14.6)
                ctx.lineTo(14.2, 20)
                ctx.stroke()
                break

            case "tv":
                rr(3, 7.8, 18, 11.8, 2.2)
                ctx.stroke()
                ctx.beginPath()
                ctx.moveTo(8.4, 4.4)
                ctx.lineTo(11.2, 7.8)
                ctx.moveTo(15.6, 4.4)
                ctx.lineTo(12.8, 7.8)
                ctx.stroke()
                break

            case "radio":
                rr(2.6, 8.6, 18.8, 11.6, 2.2)
                ctx.moveTo(7.2, 8.6)
                ctx.lineTo(9.6, 3.9)
                ctx.stroke()
                ctx.beginPath()
                ctx.arc(16.4, 14.2, 2.5, 0, Math.PI * 2)
                ctx.stroke()
                ctx.beginPath()
                ctx.moveTo(5.8, 12.4); ctx.lineTo(10.2, 12.4)
                ctx.moveTo(5.8, 15.2); ctx.lineTo(10.2, 15.2)
                ctx.moveTo(5.8, 18.0); ctx.lineTo(10.2, 18.0)
                ctx.stroke()
                break

            case "read":
                rr(4.4, 3.4, 15.2, 17.2, 2.2)
                ctx.moveTo(8.2, 3.4)
                ctx.lineTo(8.2, 20.6)
                ctx.stroke()
                ctx.beginPath()
                ctx.moveTo(11, 7.6); ctx.lineTo(16.8, 7.6)
                ctx.moveTo(11, 11); ctx.lineTo(16.8, 11)
                ctx.stroke()
                break

            case "vocab":
                ctx.beginPath()
                ctx.moveTo(6.5, 3.6)
                ctx.lineTo(17.5, 3.6)
                ctx.lineTo(17.5, 20.4)
                ctx.lineTo(12, 16.2)
                ctx.lineTo(6.5, 20.4)
                ctx.closePath()
                if (root.filled) ctx.fill(); else ctx.stroke()
                break

            case "toc":
                // 目录：左侧圆点 + 右侧条目线
                ctx.beginPath()
                ctx.moveTo(9.4, 6.4); ctx.lineTo(20, 6.4)
                ctx.moveTo(9.4, 12); ctx.lineTo(20, 12)
                ctx.moveTo(9.4, 17.6); ctx.lineTo(20, 17.6)
                ctx.stroke()
                ctx.beginPath()
                ctx.arc(5.2, 6.4, 1.3, 0, Math.PI * 2)
                ctx.fill()
                ctx.beginPath()
                ctx.arc(5.2, 12, 1.3, 0, Math.PI * 2)
                ctx.fill()
                ctx.beginPath()
                ctx.arc(5.2, 17.6, 1.3, 0, Math.PI * 2)
                ctx.fill()
                break

            case "search":
                ctx.beginPath()
                ctx.arc(10.6, 10.6, 6.1, 0, Math.PI * 2)
                ctx.moveTo(15.1, 15.1)
                ctx.lineTo(20.2, 20.2)
                ctx.stroke()
                break

            case "settings":
                // 滑杆/调音台图标。此前的齿轮在 22px 下仍像「太阳/亮度」，
                // 首页右上角容易被误认成主题开关；三条带旋钮的线更明确。
                ctx.beginPath()
                ctx.moveTo(4, 7)
                ctx.lineTo(20, 7)
                ctx.moveTo(4, 12)
                ctx.lineTo(20, 12)
                ctx.moveTo(4, 17)
                ctx.lineTo(20, 17)
                ctx.stroke()
                ctx.beginPath()
                ctx.arc(9, 7, 2.3, 0, Math.PI * 2)
                ctx.fill()
                ctx.beginPath()
                ctx.arc(15.5, 12, 2.3, 0, Math.PI * 2)
                ctx.fill()
                ctx.beginPath()
                ctx.arc(8, 17, 2.3, 0, Math.PI * 2)
                ctx.fill()
                break

            case "play":
                ctx.beginPath()
                ctx.moveTo(8, 4.8)
                ctx.lineTo(19, 12)
                ctx.lineTo(8, 19.2)
                ctx.closePath()
                ctx.fill()
                break

            case "pause":
                rr(7.2, 4.8, 3.4, 14.4, 1.2)
                ctx.fill()
                rr(13.4, 4.8, 3.4, 14.4, 1.2)
                ctx.fill()
                break

            case "close":
                ctx.beginPath()
                ctx.moveTo(6, 6); ctx.lineTo(18, 18)
                ctx.moveTo(18, 6); ctx.lineTo(6, 18)
                ctx.stroke()
                break

            case "back":
                ctx.beginPath()
                ctx.moveTo(14.5, 4.5)
                ctx.lineTo(7, 12)
                ctx.lineTo(14.5, 19.5)
                ctx.stroke()
                break

            case "right":
                ctx.beginPath()
                ctx.moveTo(9.5, 4.5)
                ctx.lineTo(17, 12)
                ctx.lineTo(9.5, 19.5)
                ctx.stroke()
                break

            case "trash":
                ctx.beginPath()
                ctx.moveTo(4.6, 6.6); ctx.lineTo(19.4, 6.6)
                ctx.moveTo(9.4, 6.6); ctx.lineTo(9.9, 3.8); ctx.lineTo(14.1, 3.8); ctx.lineTo(14.6, 6.6)
                ctx.moveTo(6.6, 6.6); ctx.lineTo(7.6, 20.2); ctx.lineTo(16.4, 20.2); ctx.lineTo(17.4, 6.6)
                ctx.stroke()
                break

            case "plus":
                ctx.beginPath()
                ctx.moveTo(12, 5.5); ctx.lineTo(12, 18.5)
                ctx.moveTo(5.5, 12); ctx.lineTo(18.5, 12)
                ctx.stroke()
                break

            case "minus":
                ctx.beginPath()
                ctx.moveTo(5.5, 12); ctx.lineTo(18.5, 12)
                ctx.stroke()
                break

            case "stop":
                rr(6.4, 6.4, 11.2, 11.2, 2)
                ctx.fill()
                break

            case "more":
                ctx.beginPath()
                ctx.arc(6, 12, 1.5, 0, Math.PI * 2)
                ctx.moveTo(13.5, 12)
                ctx.arc(12, 12, 1.5, 0, Math.PI * 2)
                ctx.moveTo(19.5, 12)
                ctx.arc(18, 12, 1.5, 0, Math.PI * 2)
                ctx.fill()
                break

            case "refresh":
                ctx.beginPath()
                ctx.arc(12, 12, 7, -Math.PI * 0.35, Math.PI * 1.35)
                ctx.stroke()
                ctx.beginPath()
                ctx.moveTo(17.6, 3.4)
                ctx.lineTo(18.1, 8.2)
                ctx.lineTo(13.4, 7.2)
                ctx.stroke()
                break

            case "filter":
                ctx.beginPath()
                ctx.moveTo(3.6, 6.4); ctx.lineTo(20.4, 6.4)
                ctx.moveTo(6.6, 12); ctx.lineTo(17.4, 12)
                ctx.moveTo(9.6, 17.6); ctx.lineTo(14.4, 17.6)
                ctx.stroke()
                break

            case "translate":
                ctx.beginPath()
                ctx.moveTo(3.6, 6); ctx.lineTo(12.4, 6)
                ctx.moveTo(8, 4); ctx.lineTo(8, 6)
                ctx.moveTo(10.8, 6)
                ctx.bezierCurveTo(10.8, 11, 7.4, 14.2, 3.8, 15.6)
                ctx.moveTo(5.4, 9.4)
                ctx.bezierCurveTo(6.6, 12.8, 9.4, 15, 12.6, 16)
                ctx.moveTo(13.4, 20.2); ctx.lineTo(17, 12.2); ctx.lineTo(20.6, 20.2)
                ctx.moveTo(14.8, 17.4); ctx.lineTo(19.2, 17.4)
                ctx.stroke()
                break

            case "video":
                rr(2.8, 6.2, 12.4, 11.6, 2)
                ctx.stroke()
                ctx.beginPath()
                ctx.moveTo(15.2, 10.4)
                ctx.lineTo(20.6, 7.2)
                ctx.lineTo(20.6, 16.8)
                ctx.lineTo(15.2, 13.6)
                ctx.closePath()
                ctx.stroke()
                break

            case "volume":
            case "speaker":
                ctx.beginPath()
                ctx.moveTo(4.6, 9.4)
                ctx.lineTo(8.6, 9.4)
                ctx.lineTo(13, 5.4)
                ctx.lineTo(13, 18.6)
                ctx.lineTo(8.6, 14.6)
                ctx.lineTo(4.6, 14.6)
                ctx.closePath()
                ctx.stroke()
                ctx.beginPath()
                ctx.arc(14.6, 12, 3.4, -0.9, 0.9)
                ctx.stroke()
                ctx.beginPath()
                ctx.arc(14.6, 12, 6.2, -0.85, 0.85)
                ctx.stroke()
                break

            case "fullscreen":
                ctx.beginPath()
                ctx.moveTo(4.5, 9.5); ctx.lineTo(4.5, 4.5); ctx.lineTo(9.5, 4.5)
                ctx.moveTo(14.5, 4.5); ctx.lineTo(19.5, 4.5); ctx.lineTo(19.5, 9.5)
                ctx.moveTo(19.5, 14.5); ctx.lineTo(19.5, 19.5); ctx.lineTo(14.5, 19.5)
                ctx.moveTo(9.5, 19.5); ctx.lineTo(4.5, 19.5); ctx.lineTo(4.5, 14.5)
                ctx.stroke()
                break

            case "check":
                ctx.beginPath()
                ctx.moveTo(5, 12.6)
                ctx.lineTo(10, 17.4)
                ctx.lineTo(19, 6.6)
                ctx.stroke()
                break

            case "headphones":
                ctx.beginPath()
                ctx.arc(12, 12.5, 7.4, Math.PI, Math.PI * 2)
                ctx.stroke()
                rr(4.2, 12.4, 3.4, 6.4, 1.4)
                ctx.stroke()
                rr(16.4, 12.4, 3.4, 6.4, 1.4)
                ctx.stroke()
                break

            case "star":
                ctx.beginPath()
                for (var k = 0; k < 10; ++k) {
                    var ang = -Math.PI / 2 + k * Math.PI / 5
                    var rad = (k % 2 === 0) ? 8.4 : 3.8
                    var px = 12 + Math.cos(ang) * rad
                    var py = 12 + Math.sin(ang) * rad
                    if (k === 0) ctx.moveTo(px, py); else ctx.lineTo(px, py)
                }
                ctx.closePath()
                if (root.filled) ctx.fill(); else ctx.stroke()
                break

            default:
                ctx.beginPath()
                ctx.arc(12, 12, 7.5, 0, Math.PI * 2)
                ctx.stroke()
                break
            }
        }
    }
}
