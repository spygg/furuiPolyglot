#include "theme.h"

#include <QApplication>
#include <QPalette>
#include <QStyleHints>

Theme::Theme(QObject *parent)
    : QObject(parent)
{
#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
    connect(qApp->styleHints(), &QStyleHints::colorSchemeChanged, this, [this] {
        if (m_mode == System)
            rebuildPalette();
    });
#endif
    rebuildPalette();
}

void Theme::setMode(int mode)
{
    mode = qBound(0, mode, 2);
    if (m_mode == mode)
        return;
    m_mode = mode;
    rebuildPalette();
}

void Theme::setUiScale(qreal scale)
{
    scale = qBound(0.8, scale, 1.8);
    if (qFuzzyCompare(m_uiScale, scale))
        return;
    m_uiScale = scale;
    emit scaleChanged();
}

int Theme::px(qreal value) const
{
    return qRound(value * m_uiScale);
}

qreal Theme::font(qreal value) const
{
    return value * m_uiScale;
}

QColor Theme::levelColor(const QString &level) const
{
    // CEFR 等级色：A 段偏冷绿/青，B 段偏蓝/紫，深浅主题各取一档保证对比度。
    const QString key = level.trimmed().toUpper();
    if (key.startsWith(QLatin1Char('A'))) {
        return key == QStringLiteral("A2")
                ? QColor(m_dark ? "#3FBFA8" : "#0E9384")
                : QColor(m_dark ? "#5FCF87" : "#1E8E5A");
    }
    if (key.startsWith(QLatin1Char('B'))) {
        return key == QStringLiteral("B2")
                ? QColor(m_dark ? "#A78BFA" : "#6D4AC7")
                : QColor(m_dark ? "#6C9BFF" : "#1B4FD8");
    }
    if (key.startsWith(QLatin1Char('C')))
        return QColor(m_dark ? "#F0A5A5" : "#B3261E");
    return m_accent;
}

void Theme::rebuildPalette()
{
    if (m_mode == System) {
#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
        m_dark = qApp->styleHints()->colorScheme() == Qt::ColorScheme::Dark;
#else
        m_dark = false;
#endif
    } else {
        m_dark = m_mode == Dark;
    }

    if (m_dark) {
        m_bg = QColor("#121316");
        m_surface = QColor("#1B1D21");
        m_card = QColor("#23262B");
        m_cardAlt = QColor("#2B2F35");
        m_text = QColor("#F2F3F5");
        m_subText = QColor("#AEB3BC");
        m_faintText = QColor("#757B85");
        m_line = QColor("#333840");
        m_overlay = QColor("#B3000000");
        m_shadow = QColor("#66000000");
        m_hover = QColor("#2E333A");
    } else {
        m_bg = QColor("#F5F6FA");       // CGTN cl_fff5f6fa
        m_surface = QColor("#FFFFFF");
        m_card = QColor("#FFFFFF");
        m_cardAlt = QColor("#EEF0F4");  // CGTN cl_ffeef0f4
        m_text = QColor("#101013");     // CGTN black_common
        m_subText = QColor("#5A6270");
        m_faintText = QColor("#919499"); // CGTN cl_ff919499
        m_line = QColor("#E4E7EB");
        m_overlay = QColor("#99000000");
        m_shadow = QColor("#1A000000");
        m_hover = QColor("#F3F5F9");
    }

    // CGTN brand blue #004CD3, gold #BEAD62 as the primary brand highlight.
    m_accent = QColor(m_dark ? "#6C9BFF" : "#004CD3");
    m_accentSoft = m_accent;
    m_accentSoft.setAlpha(m_dark ? 46 : 28);
    m_accentText = QColor("#FFFFFF");
    // CGTN wordmark / active-tab gold (cl_ffbead62 approximated from the app).
    m_gold = QColor(m_dark ? "#D2BC77" : "#B39B5D");
    m_goldSoft = m_gold;
    m_goldSoft.setAlpha(m_dark ? 40 : 30);
    // CGTN uses a saturated blue for category labels and links.
    m_link = QColor(m_dark ? "#6C9BFF" : "#1049D6");
    m_live = QColor("#D92121");        // CGTN common_red

    applySystemPalette();
    emit paletteChanged();
}

void Theme::applySystemPalette()
{
    if (m_mode != System)
        return;
    // Native controls follow the same accent so popups do not look foreign.
    QPalette p = qApp->palette();
    p.setColor(QPalette::Window, m_bg);
    p.setColor(QPalette::WindowText, m_text);
    p.setColor(QPalette::Base, m_surface);
    p.setColor(QPalette::Text, m_text);
    p.setColor(QPalette::Highlight, m_accent);
    p.setColor(QPalette::HighlightedText, m_accentText);
    qApp->setPalette(p);
}
