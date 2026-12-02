#include "appsettings.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

AppSettings::AppSettings(QObject *parent)
    : QObject(parent)
{
    m_settings.setDefaultFormat(QSettings::IniFormat);

    m_themeMode = m_settings.value(QStringLiteral("ui/themeMode"), 0).toInt();
    m_fontScale = m_settings.value(QStringLiteral("ui/fontScale"), 1.0).toDouble();
    // MyMemory works reliably from CN networks; the free Google gtx endpoint
    // redirects to an abuse/captcha page there.
    m_translationProvider = m_settings.value(QStringLiteral("translate/provider"), 1).toInt();
    m_autoTranslate = m_settings.value(QStringLiteral("translate/autoSentences"), false).toBool();
    m_backgroundPlay = m_settings.value(QStringLiteral("player/backgroundPlay"), true).toBool();
    m_showPhonetic = m_settings.value(QStringLiteral("learn/showPhonetic"), true).toBool();
    m_volume = m_settings.value(QStringLiteral("player/volume"), 0.8).toDouble();
    m_lastTab = m_settings.value(QStringLiteral("ui/lastTab"), QStringLiteral("home")).toString();
    m_autoCheckUpdate = m_settings.value(QStringLiteral("update/autoCheck"), true).toBool();
    m_lastCheckAt = m_settings.value(QStringLiteral("update/lastCheckAt")).toString();

    const QByteArray vocabJson = m_settings.value(QStringLiteral("learn/vocabulary")).toByteArray();
    const QJsonDocument doc = QJsonDocument::fromJson(vocabJson);
    if (doc.isArray())
        m_vocabulary = doc.array().toVariantList();

    m_youdaoKey = m_settings.value(QStringLiteral("translate/youdaoKey")).toString();
    m_youdaoSecret = m_settings.value(QStringLiteral("translate/youdaoSecret")).toString();

    const QByteArray progressJson = m_settings.value(QStringLiteral("read/progress")).toByteArray();
    const QJsonDocument progressDoc = QJsonDocument::fromJson(progressJson);
    if (progressDoc.isObject())
        m_readingProgress = progressDoc.object().toVariantMap();
    m_lastReadingId = m_settings.value(QStringLiteral("read/lastId")).toString();
}

QVariant AppSettings::value(const QString &key, const QVariant &fallback) const
{
    return m_settings.value(key, fallback);
}

void AppSettings::setValue(const QString &key, const QVariant &value)
{
    m_settings.setValue(key, value);
}

void AppSettings::remove(const QString &key)
{
    m_settings.remove(key);
}

void AppSettings::sync()
{
    m_settings.sync();
}

void AppSettings::setThemeMode(int mode)
{
    if (m_themeMode == mode)
        return;
    m_themeMode = mode;
    m_settings.setValue(QStringLiteral("ui/themeMode"), mode);
    emit themeModeChanged();
}

void AppSettings::setFontScale(qreal scale)
{
    scale = qBound(0.8, scale, 1.8);
    if (qFuzzyCompare(m_fontScale, scale))
        return;
    m_fontScale = scale;
    m_settings.setValue(QStringLiteral("ui/fontScale"), scale);
    emit fontScaleChanged();
}

void AppSettings::setTranslationProvider(int provider)
{
    if (m_translationProvider == provider)
        return;
    m_translationProvider = provider;
    m_settings.setValue(QStringLiteral("translate/provider"), provider);
    emit translationProviderChanged();
}

void AppSettings::setAutoTranslateSentences(bool on)
{
    if (m_autoTranslate == on)
        return;
    m_autoTranslate = on;
    m_settings.setValue(QStringLiteral("translate/autoSentences"), on);
    emit autoTranslateSentencesChanged();
}

void AppSettings::setBackgroundPlay(bool on)
{
    if (m_backgroundPlay == on)
        return;
    m_backgroundPlay = on;
    m_settings.setValue(QStringLiteral("player/backgroundPlay"), on);
    emit backgroundPlayChanged();
}

void AppSettings::setShowPhonetic(bool on)
{
    if (m_showPhonetic == on)
        return;
    m_showPhonetic = on;
    m_settings.setValue(QStringLiteral("learn/showPhonetic"), on);
    emit showPhoneticChanged();
}

void AppSettings::setVolume(qreal volume)
{
    volume = qBound(0.0, volume, 1.0);
    if (qFuzzyCompare(m_volume, volume))
        return;
    m_volume = volume;
    m_settings.setValue(QStringLiteral("player/volume"), volume);
    emit volumeChanged();
}

void AppSettings::setLastTab(const QString &tab)
{
    if (m_lastTab == tab)
        return;
    m_lastTab = tab;
    m_settings.setValue(QStringLiteral("ui/lastTab"), tab);
    emit lastTabChanged();
}

void AppSettings::setAutoCheckUpdate(bool on)
{
    if (m_autoCheckUpdate == on)
        return;
    m_autoCheckUpdate = on;
    m_settings.setValue(QStringLiteral("update/autoCheck"), on);
    emit autoCheckUpdateChanged();
}

void AppSettings::setLastCheckAt(const QString &iso)
{
    if (m_lastCheckAt == iso)
        return;
    m_lastCheckAt = iso;
    m_settings.setValue(QStringLiteral("update/lastCheckAt"), iso);
    emit lastCheckAtChanged();
}

QVariantList AppSettings::vocabulary() const
{
    return m_vocabulary;
}

void AppSettings::setVocabulary(const QVariantList &words)
{
    if (m_vocabulary == words)
        return;
    m_vocabulary = words;
    saveVocabulary(words);
}

void AppSettings::saveVocabulary(const QVariantList &words)
{
    m_vocabulary = words;
    m_settings.setValue(QStringLiteral("learn/vocabulary"),
                        QJsonDocument(QJsonArray::fromVariantList(words)).toJson(QJsonDocument::Compact));
    emit vocabularyChanged();
}

void AppSettings::setYoudaoAppKey(const QString &key)
{
    if (m_youdaoKey == key)
        return;
    m_youdaoKey = key.trimmed();
    m_settings.setValue(QStringLiteral("translate/youdaoKey"), m_youdaoKey);
    emit youdaoCredentialsChanged();
}

void AppSettings::setYoudaoAppSecret(const QString &secret)
{
    if (m_youdaoSecret == secret)
        return;
    m_youdaoSecret = secret.trimmed();
    m_settings.setValue(QStringLiteral("translate/youdaoSecret"), m_youdaoSecret);
    emit youdaoCredentialsChanged();
}

int AppSettings::readingProgress(const QString &id) const
{
    return qBound(0, m_readingProgress.value(id, 0).toInt(), 100);
}

void AppSettings::setReadingProgress(const QString &id, int percent)
{
    if (id.isEmpty())
        return;
    const int value = qBound(0, percent, 100);
    if (m_readingProgress.value(id, -1).toInt() == value)
        return;
    m_readingProgress.insert(id, value);
    m_settings.setValue(QStringLiteral("read/progress"),
                        QJsonDocument(QJsonObject::fromVariantMap(m_readingProgress))
                            .toJson(QJsonDocument::Compact));
    emit readingProgressChanged();
}

void AppSettings::setLastReadingId(const QString &id)
{
    if (m_lastReadingId == id)
        return;
    m_lastReadingId = id;
    m_settings.setValue(QStringLiteral("read/lastId"), id);
    emit lastReadingIdChanged();
}
