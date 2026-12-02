#pragma once

#include <QColor>
#include <QFont>
#include <QJSValue>
#include <QObject>

class QQmlEngine;

// Design tokens shared by every QML page.
// All QML colours, sizes and fonts come from this object so the whole
// application can be restyled from one place (and resized with uiScale).
class Theme : public QObject
{
    Q_OBJECT

public:
    enum Mode { System, Light, Dark };
    Q_ENUM(Mode)

    explicit Theme(QObject *parent = nullptr);

    void setMode(int mode);
    int mode() const { return m_mode; }
    bool isDark() const { return m_dark; }
    void setUiScale(qreal scale);
    qreal uiScale() const { return m_uiScale; }
    // QML 引擎创建后注入，px/font 的 JS 函数需要由它创建。
    void setEngine(QQmlEngine *engine);

    // Scale helper: every QML dimension goes through Theme.px().
    //
    // px/font 暴露为 QJSValue 函数属性（而不是 Q_INVOKABLE），这样 QML 绑定
    // 读取 Theme.px 时会建立属性依赖；setUiScale() 发出 scaleChanged 后，
    // 所有 Theme.px(...) / Theme.font(...) 绑定都会重新求值。若用
    // Q_INVOKABLE，方法内部读的 m_uiScale 不是属性，绑定不会更新，字号缩放
    // 只会改文字、不改尺寸，布局会错位。
    QJSValue pxFn() const { return m_pxFn; }
    QJSValue fontFn() const { return m_fontFn; }
    Q_INVOKABLE int scaledPx(qreal value) const;
    Q_INVOKABLE qreal scaledFont(qreal value) const;
    // CEFR level badge colour (A1/A2/B1/B2 …), theme aware.
    Q_INVOKABLE QColor levelColor(const QString &level) const;

signals:
    void paletteChanged();
    void scaleChanged();

private:
    void rebuildPalette();
    void applySystemPalette();

    int m_mode = System;
    bool m_dark = false;
    qreal m_uiScale = 1.0;
    QJSValue m_pxFn;
    QJSValue m_fontFn;

public: // token properties
    Q_PROPERTY(QJSValue px READ pxFn NOTIFY scaleChanged)
    Q_PROPERTY(QJSValue font READ fontFn NOTIFY scaleChanged)
    Q_PROPERTY(QColor bg READ bg NOTIFY paletteChanged)
    Q_PROPERTY(QColor surface READ surface NOTIFY paletteChanged)
    Q_PROPERTY(QColor card READ card NOTIFY paletteChanged)
    Q_PROPERTY(QColor cardAlt READ cardAlt NOTIFY paletteChanged)
    Q_PROPERTY(QColor text READ text NOTIFY paletteChanged)
    Q_PROPERTY(QColor subText READ subText NOTIFY paletteChanged)
    Q_PROPERTY(QColor faintText READ faintText NOTIFY paletteChanged)
    Q_PROPERTY(QColor line READ line NOTIFY paletteChanged)
    // 无边框窗口的 1px 描边：比 line 深一档，浅色主题下窗口才不会和桌面融在一起
    Q_PROPERTY(QColor frameLine READ frameLine NOTIFY paletteChanged)
    Q_PROPERTY(QColor accent READ accent NOTIFY paletteChanged)
    Q_PROPERTY(QColor accentSoft READ accentSoft NOTIFY paletteChanged)
    Q_PROPERTY(QColor accentText READ accentText NOTIFY paletteChanged)
    Q_PROPERTY(QColor gold READ gold NOTIFY paletteChanged)
    Q_PROPERTY(QColor goldSoft READ goldSoft NOTIFY paletteChanged)
    Q_PROPERTY(QColor link READ link NOTIFY paletteChanged)
    Q_PROPERTY(QColor live READ live NOTIFY paletteChanged)
    Q_PROPERTY(QColor shadow READ shadow NOTIFY paletteChanged)
    Q_PROPERTY(QColor overlay READ overlay NOTIFY paletteChanged)
    Q_PROPERTY(QColor hover READ hover NOTIFY paletteChanged)

    Q_PROPERTY(int radiusSm READ radiusSm NOTIFY scaleChanged)
    Q_PROPERTY(int radiusMd READ radiusMd NOTIFY scaleChanged)
    Q_PROPERTY(int radiusLg READ radiusLg NOTIFY scaleChanged)
    Q_PROPERTY(int radiusXl READ radiusXl NOTIFY scaleChanged)
    Q_PROPERTY(int spaceXs READ spaceXs NOTIFY scaleChanged)
    Q_PROPERTY(int spaceSm READ spaceSm NOTIFY scaleChanged)
    Q_PROPERTY(int spaceMd READ spaceMd NOTIFY scaleChanged)
    Q_PROPERTY(int spaceLg READ spaceLg NOTIFY scaleChanged)
    Q_PROPERTY(int titleBarHeight READ titleBarHeight NOTIFY scaleChanged)
    Q_PROPERTY(int navBarHeight READ navBarHeight NOTIFY scaleChanged)
    Q_PROPERTY(int fontXs READ fontXs NOTIFY scaleChanged)
    Q_PROPERTY(int fontSm READ fontSm NOTIFY scaleChanged)
    Q_PROPERTY(int fontMd READ fontMd NOTIFY scaleChanged)
    Q_PROPERTY(int fontLg READ fontLg NOTIFY scaleChanged)
    Q_PROPERTY(int fontXl READ fontXl NOTIFY scaleChanged)

    QColor bg() const { return m_bg; }
    QColor surface() const { return m_surface; }
    QColor card() const { return m_card; }
    QColor cardAlt() const { return m_cardAlt; }
    QColor text() const { return m_text; }
    QColor subText() const { return m_subText; }
    QColor faintText() const { return m_faintText; }
    QColor line() const { return m_line; }
    QColor frameLine() const { return m_frameLine; }
    QColor accent() const { return m_accent; }
    QColor accentSoft() const { return m_accentSoft; }
    QColor accentText() const { return m_accentText; }
    QColor gold() const { return m_gold; }
    QColor goldSoft() const { return m_goldSoft; }
    QColor link() const { return m_link; }
    QColor live() const { return m_live; }
    QColor shadow() const { return m_shadow; }
    QColor overlay() const { return m_overlay; }
    QColor hover() const { return m_hover; }

    int radiusSm() const { return scaledPx(6); }
    int radiusMd() const { return scaledPx(10); }
    int radiusLg() const { return scaledPx(16); }
    int radiusXl() const { return scaledPx(22); }
    int spaceXs() const { return scaledPx(4); }
    int spaceSm() const { return scaledPx(8); }
    int spaceMd() const { return scaledPx(16); }
    int spaceLg() const { return scaledPx(24); }
    int titleBarHeight() const { return scaledPx(56); }
    int navBarHeight() const { return scaledPx(62); }
    int fontXs() const { return qRound(11 * m_uiScale); }
    int fontSm() const { return qRound(13 * m_uiScale); }
    int fontMd() const { return qRound(15 * m_uiScale); }
    int fontLg() const { return qRound(18 * m_uiScale); }
    int fontXl() const { return qRound(24 * m_uiScale); }

private:
    QColor m_bg, m_surface, m_card, m_cardAlt, m_text, m_subText, m_faintText;
    QColor m_line, m_frameLine, m_accent, m_accentSoft, m_accentText, m_gold, m_goldSoft, m_link;
    QColor m_live, m_shadow, m_overlay, m_hover;
};
