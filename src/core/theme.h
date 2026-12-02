#pragma once

#include <QColor>
#include <QFont>
#include <QObject>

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

    // Scale helper: every QML dimension goes through Theme.px().
    Q_INVOKABLE int px(qreal value) const;
    Q_INVOKABLE qreal font(qreal value) const;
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

public: // token properties
    Q_PROPERTY(QColor bg READ bg NOTIFY paletteChanged)
    Q_PROPERTY(QColor surface READ surface NOTIFY paletteChanged)
    Q_PROPERTY(QColor card READ card NOTIFY paletteChanged)
    Q_PROPERTY(QColor cardAlt READ cardAlt NOTIFY paletteChanged)
    Q_PROPERTY(QColor text READ text NOTIFY paletteChanged)
    Q_PROPERTY(QColor subText READ subText NOTIFY paletteChanged)
    Q_PROPERTY(QColor faintText READ faintText NOTIFY paletteChanged)
    Q_PROPERTY(QColor line READ line NOTIFY paletteChanged)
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

    int radiusSm() const { return px(6); }
    int radiusMd() const { return px(10); }
    int radiusLg() const { return px(16); }
    int radiusXl() const { return px(22); }
    int spaceXs() const { return px(4); }
    int spaceSm() const { return px(8); }
    int spaceMd() const { return px(16); }
    int spaceLg() const { return px(24); }
    int titleBarHeight() const { return px(56); }
    int navBarHeight() const { return px(62); }
    int fontXs() const { return qRound(11 * m_uiScale); }
    int fontSm() const { return qRound(13 * m_uiScale); }
    int fontMd() const { return qRound(15 * m_uiScale); }
    int fontLg() const { return qRound(18 * m_uiScale); }
    int fontXl() const { return qRound(24 * m_uiScale); }

private:
    QColor m_bg, m_surface, m_card, m_cardAlt, m_text, m_subText, m_faintText;
    QColor m_line, m_accent, m_accentSoft, m_accentText, m_gold, m_goldSoft, m_link;
    QColor m_live, m_shadow, m_overlay, m_hover;
};
