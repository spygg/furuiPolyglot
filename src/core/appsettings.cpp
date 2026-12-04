#include "appsettings.h"

#include "version.h"

#include <QFile>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QUrl>

static QStringList parseFeedListStatic(const QString &raw);

AppSettings::AppSettings(QObject *parent)
    : QObject(parent),
      // 必须在构造时就用 IniFormat：原来的写法是在成员构造后再调
      // setDefaultFormat()，对已经创建的 QSettings 无效，Windows 上实际
      // 一直写注册表，ini 文件根本不存在。
      m_settings(QSettings::IniFormat, QSettings::UserScope,
                 QStringLiteral(FURUI_FRENCH_ORG), QStringLiteral(FURUI_FRENCH_NAME))
{
    // 首次切换到 ini 时，把旧版本留在注册表/plist 里的设置搬过来，避免
    // 主题、生词本、阅读进度在升级后重置。
    if (!QFile::exists(m_settings.fileName())) {
        QSettings legacy(QSettings::NativeFormat, QSettings::UserScope,
                         QStringLiteral(FURUI_FRENCH_ORG),
                         QStringLiteral(FURUI_FRENCH_NAME));
        const QStringList keys = legacy.allKeys();
        if (!keys.isEmpty()) {
            for (const QString &key : keys)
                m_settings.setValue(key, legacy.value(key));
            m_settings.sync();
            qInfo() << "[settings] 已迁移" << keys.size() << "项到" << m_settings.fileName();
        }
    }

    m_themeMode = m_settings.value(QStringLiteral("ui/themeMode"), 0).toInt();
    m_fontScale = m_settings.value(QStringLiteral("ui/fontScale"), 1.0).toDouble();
    // MyMemory works reliably from CN networks; the free Google gtx endpoint
    // redirects to an abuse/captcha page there.
    // 默认走 B站 Index-Translate（免 key、国内直连）。旧版本存下来的 0/1/2
    // 会原样读回，仍可用；新装用户直接得到可用的源。
    m_translationProvider = m_settings.value(QStringLiteral("translate/provider"), 4).toInt();
    m_autoTranslate = m_settings.value(QStringLiteral("translate/autoSentences"), false).toBool();
    m_backgroundPlay = m_settings.value(QStringLiteral("player/backgroundPlay"), true).toBool();
    m_logToFile = m_settings.value(QStringLiteral("debug/logToFile"), true).toBool();
    m_showPhonetic = m_settings.value(QStringLiteral("learn/showPhonetic"), true).toBool();
    m_volume = m_settings.value(QStringLiteral("player/volume"), 0.8).toDouble();
    m_lastTab = m_settings.value(QStringLiteral("ui/lastTab"), QStringLiteral("home")).toString();
    m_autoCheckUpdate = m_settings.value(QStringLiteral("update/autoCheck"), true).toBool();
    m_lastCheckAt = m_settings.value(QStringLiteral("update/lastCheckAt")).toString();

    const QString savedLanguage = m_settings.value(QStringLiteral("learn/language"),
                                                   QStringLiteral("fr")).toString();
    if (supportedLanguages().contains(savedLanguage))
        m_language = savedLanguage;

    loadVocabulary();

    m_youdaoKey = m_settings.value(QStringLiteral("translate/youdaoKey")).toString();
    m_youdaoSecret = m_settings.value(QStringLiteral("translate/youdaoSecret")).toString();

    const QByteArray progressJson = m_settings.value(QStringLiteral("read/progress")).toByteArray();
    const QJsonDocument progressDoc = QJsonDocument::fromJson(progressJson);
    if (progressDoc.isObject())
        m_readingProgress = progressDoc.object().toVariantMap();
    m_lastReadingId = m_settings.value(QStringLiteral("read/lastId")).toString();

    // RSS 源存成一行一个（QStringList 在 ini 里会写成 @Variant 一坨，肉眼难改）。
    const QString feedsRaw = m_settings.value(QStringLiteral("read/rssFeeds")).toString();
    if (feedsRaw.trimmed().isEmpty())
        m_rssFeeds = defaultRssFeeds();
    else
        m_rssFeeds = parseFeedListStatic(feedsRaw);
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

void AppSettings::setLogToFile(bool on)
{
    if (m_logToFile == on)
        return;
    m_logToFile = on;
    m_settings.setValue(QStringLiteral("debug/logToFile"), on);
    emit logToFileChanged();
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

QStringList AppSettings::supportedLanguages()
{
    // 与 CGTN 官网一致的五个语种，顺序按使用频率排。
    return { QStringLiteral("fr"), QStringLiteral("en"), QStringLiteral("es"),
             QStringLiteral("ar"), QStringLiteral("ru") };
}

QString AppSettings::languageDisplayName(const QString &code)
{
    if (code == QStringLiteral("en"))
        return QStringLiteral("英语");
    if (code == QStringLiteral("es"))
        return QStringLiteral("西班牙语");
    if (code == QStringLiteral("ar"))
        return QStringLiteral("阿拉伯语");
    if (code == QStringLiteral("ru"))
        return QStringLiteral("俄语");
    return QStringLiteral("法语");
}

QString AppSettings::languageSuffixFor(const QString &code)
{
    if (code == QStringLiteral("en"))
        return QStringLiteral("ENGLISH");
    if (code == QStringLiteral("es"))
        return QStringLiteral("ESPAÑOL");
    if (code == QStringLiteral("ar"))
        return QStringLiteral("عربي");
    if (code == QStringLiteral("ru"))
        return QStringLiteral("РУССКИЙ");
    return QStringLiteral("FRANÇAIS");
}

QString AppSettings::languageBrandFor(const QString &code)
{
    return QStringLiteral("CGTN ") + languageSuffixFor(code);
}

QString AppSettings::navHome() const
{
    if (m_language == QStringLiteral("en")) return QStringLiteral("Home");
    if (m_language == QStringLiteral("es")) return QStringLiteral("Inicio");
    if (m_language == QStringLiteral("ar")) return QStringLiteral("الرئيسية");
    if (m_language == QStringLiteral("ru")) return QStringLiteral("Главная");
    return QStringLiteral("Accueil");
}

QString AppSettings::navRead() const
{
    if (m_language == QStringLiteral("en")) return QStringLiteral("Read");
    if (m_language == QStringLiteral("es")) return QStringLiteral("Lectura");
    if (m_language == QStringLiteral("ar")) return QStringLiteral("قراءة");
    if (m_language == QStringLiteral("ru")) return QStringLiteral("Чтение");
    return QStringLiteral("Lecture");
}

QString AppSettings::navWatch() const
{
    if (m_language == QStringLiteral("en")) return QStringLiteral("Watch");
    if (m_language == QStringLiteral("es")) return QStringLiteral("Ver");
    if (m_language == QStringLiteral("ar")) return QStringLiteral("مشاهدة");
    if (m_language == QStringLiteral("ru")) return QStringLiteral("Смотреть");
    return QStringLiteral("Regarder");
}

QString AppSettings::navVocab() const
{
    if (m_language == QStringLiteral("en")) return QStringLiteral("Words");
    if (m_language == QStringLiteral("es")) return QStringLiteral("Palabras");
    if (m_language == QStringLiteral("ar")) return QStringLiteral("كلمات");
    if (m_language == QStringLiteral("ru")) return QStringLiteral("Слова");
    return QStringLiteral("Mots");
}

QString AppSettings::vocabularyKey(const QString &code) const
{
    if (code.isEmpty() || code == QStringLiteral("fr"))
        return QStringLiteral("learn/vocabulary");
    return QStringLiteral("learn/vocabulary/%1").arg(code);
}

void AppSettings::loadVocabulary()
{
    m_vocabulary.clear();
    const QByteArray vocabJson = m_settings.value(vocabularyKey(m_language)).toByteArray();
    if (vocabJson.isEmpty())
        return;
    const QJsonDocument doc = QJsonDocument::fromJson(vocabJson);
    if (doc.isArray())
        m_vocabulary = doc.array().toVariantList();
    else
        // 数据损坏时宁可从空开始，但要在日志里留痕，否则用户只会看到"生词本空了"。
        qWarning() << "[settings] 生词本数据无法解析，已忽略，语种" << m_language
                   << "字节数" << vocabJson.size();
}

void AppSettings::setLearningLanguage(const QString &code)
{
    if (!supportedLanguages().contains(code) || m_language == code)
        return;
    m_language = code;
    m_settings.setValue(QStringLiteral("learn/language"), code);
    // 生词本是按语种分开的，换语言必须换一整套词表，否则英语界面里会冒出法语词。
    loadVocabulary();
    emit learningLanguageChanged();
    emit vocabularyChanged();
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
    m_settings.setValue(vocabularyKey(m_language),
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

static QStringList parseFeedListStatic(const QString &raw)
{
    QStringList out;
    const QStringList lines = raw.split(QRegularExpression(QStringLiteral("[\\r\\n]+")),
                                        Qt::SkipEmptyParts);
    for (QString line : lines) {
        line = line.trimmed();
        if (line.isEmpty() || !line.startsWith(QStringLiteral("http")))
            continue;
        if (!out.contains(line))
            out.append(line);
    }
    return out;
}

QStringList AppSettings::defaultRssFeeds()
{
    // 三条 france24 法语源：全站 / 文化（题材更轻）/ 法国国内。
    return { QStringLiteral("https://www.france24.com/fr/rss"),
             QStringLiteral("https://www.france24.com/fr/culture/rss"),
             QStringLiteral("https://www.france24.com/fr/france/rss") };
}

QString AppSettings::rssFeedLabel(const QString &url)
{
    const QUrl u(url);
    const QString host = u.host().remove(QStringLiteral("www."));
    if (host.isEmpty())
        return url;

    QString label;
    if (host.endsWith(QStringLiteral("france24.com")))
        label = QStringLiteral("France 24");
    else if (host.endsWith(QStringLiteral("franceinfo.fr")))
        label = QStringLiteral("franceinfo");
    else if (host.contains(QStringLiteral("un.org")))
        label = QStringLiteral("ONU Info");
    else
        label = host;

    // france24 的栏目用路径区分：/fr/culture/rss → 「France 24 · 文化」
    static const QHash<QString, QString> named = {
        { QStringLiteral("culture"), QStringLiteral("文化") },
        { QStringLiteral("france"), QStringLiteral("法国") },
        { QStringLiteral("economie"), QStringLiteral("经济") },
        { QStringLiteral("sport"), QStringLiteral("体育") },
        { QStringLiteral("sciences"), QStringLiteral("科技") },
        { QStringLiteral("monde"), QStringLiteral("国际") },
    };
    const QStringList parts = u.path().split(QLatin1Char('/'), Qt::SkipEmptyParts);
    if (parts.size() >= 2 && parts.first() == QStringLiteral("fr")) {
        const QString seg = parts.at(1);
        if (seg != QStringLiteral("rss")) {
            label += QStringLiteral(" · ")
                   + named.value(seg, seg);
        }
    }
    return label;
}

void AppSettings::setRssFeeds(const QStringList &feeds)
{
    QStringList clean;
    for (const QString &raw : feeds) {
        const QString url = raw.trimmed();
        if (!url.startsWith(QStringLiteral("http")) || clean.contains(url))
            continue;
        clean.append(url);
    }
    if (clean == m_rssFeeds)
        return;
    m_rssFeeds = clean;
    m_settings.setValue(QStringLiteral("read/rssFeeds"), clean.join(QLatin1Char('\n')));
    emit rssFeedsChanged();
}

void AppSettings::addRssFeed(const QString &url)
{
    QString clean = url.trimmed();
    if (clean.isEmpty())
        return;
    if (!clean.startsWith(QStringLiteral("http")))
        clean.prepend(QStringLiteral("https://"));
    QStringList feeds = m_rssFeeds;
    if (feeds.contains(clean))
        return;
    feeds.append(clean);
    setRssFeeds(feeds);
}

void AppSettings::removeRssFeed(const QString &url)
{
    QStringList feeds = m_rssFeeds;
    if (!feeds.removeOne(url))
        return;
    setRssFeeds(feeds);
}

void AppSettings::resetRssFeeds()
{
    setRssFeeds(defaultRssFeeds());
}
