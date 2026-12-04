#pragma once

#include <QObject>
#include <QSettings>
#include <QStringList>
#include <QVariant>

// Thin, strongly typed wrapper around QSettings.  Every setter emits a
// NOTIFY signal so QML bindings update immediately.
class AppSettings : public QObject
{
    Q_OBJECT

public:
    explicit AppSettings(QObject *parent = nullptr);

    Q_INVOKABLE QVariant value(const QString &key, const QVariant &fallback = QVariant()) const;
    Q_INVOKABLE void setValue(const QString &key, const QVariant &value);
    Q_INVOKABLE void remove(const QString &key);
    Q_INVOKABLE void sync();

    int themeMode() const { return m_themeMode; }
    void setThemeMode(int mode);

    qreal fontScale() const { return m_fontScale; }
    void setFontScale(qreal scale);

    int translationProvider() const { return m_translationProvider; }
    void setTranslationProvider(int provider);

    bool autoTranslateSentences() const { return m_autoTranslate; }
    void setAutoTranslateSentences(bool on);

    bool backgroundPlay() const { return m_backgroundPlay; }
    void setBackgroundPlay(bool on);

    // 调试日志：开启后 qDebug/qInfo 也写入 furui.log；关闭时仅保留
    // 警告/错误/异常（见 Logger）。默认开启，方便在真机上复现播放/网络问题。
    bool logToFile() const { return m_logToFile; }
    void setLogToFile(bool on);

    bool showPhonetic() const { return m_showPhonetic; }
    void setShowPhonetic(bool on);

    qreal volume() const { return m_volume; }
    void setVolume(qreal volume);

    QString lastTab() const { return m_lastTab; }
    void setLastTab(const QString &tab);

    // 学习语言：fr / en / es / ar / ru。影响词库、朗读发音、CGTN 新闻源与内置短文，
    // 生词本也按语种分开存（英语生词不该出现在法语词表里）。
    QString learningLanguage() const { return m_language; }
    void setLearningLanguage(const QString &code);
    Q_PROPERTY(QString learningLanguage READ learningLanguage WRITE setLearningLanguage NOTIFY learningLanguageChanged)
    // 报头品牌文字，如 CGTN FRANÇAIS / CGTN ENGLISH
    Q_PROPERTY(QString languageBrand READ languageBrand NOTIFY learningLanguageChanged)
    // 报头里 "CGTN" 后面那段字标
    Q_PROPERTY(QString languageSuffix READ languageSuffix NOTIFY learningLanguageChanged)
    // 当前语言的中文名，用于设置页与提示
    Q_PROPERTY(QString languageName READ languageName NOTIFY learningLanguageChanged)
    // 底部导航标签跟随学习语言，而不是固定中文。
    Q_PROPERTY(QString navHome READ navHome NOTIFY learningLanguageChanged)
    Q_PROPERTY(QString navRead READ navRead NOTIFY learningLanguageChanged)
    Q_PROPERTY(QString navWatch READ navWatch NOTIFY learningLanguageChanged)
    Q_PROPERTY(QString navVocab READ navVocab NOTIFY learningLanguageChanged)
    QString navHome() const;
    QString navRead() const;
    QString navWatch() const;
    QString navVocab() const;
    static QStringList supportedLanguages();
    static QString languageDisplayName(const QString &code);
    static QString languageSuffixFor(const QString &code);
    static QString languageBrandFor(const QString &code);
    QString languageBrand() const { return languageBrandFor(m_language); }
    QString languageSuffix() const { return languageSuffixFor(m_language); }
    QString languageName() const { return languageDisplayName(m_language); }
    // 在线翻译 / 词典需要 ISO 639-1 代码
    Q_PROPERTY(QString languageCode READ learningLanguage NOTIFY learningLanguageChanged)

    bool autoCheckUpdate() const { return m_autoCheckUpdate; }
    void setAutoCheckUpdate(bool on);

    QString lastCheckAt() const { return m_lastCheckAt; }
    void setLastCheckAt(const QString &iso);

    QVariantList vocabulary() const;
    void setVocabulary(const QVariantList &words);
    Q_INVOKABLE void saveVocabulary(const QVariantList &words);

    QString youdaoAppKey() const { return m_youdaoKey; }
    void setYoudaoAppKey(const QString &key);
    QString youdaoAppSecret() const { return m_youdaoSecret; }
    void setYoudaoAppSecret(const QString &secret);

    // 阅读进度：book id -> 0..100。存成一个 JSON map，避免每本书一个 key。
    Q_INVOKABLE int readingProgress(const QString &id) const;
    Q_INVOKABLE void setReadingProgress(const QString &id, int percent);
    Q_PROPERTY(QVariantMap readingProgressAll READ readingProgressAll NOTIFY readingProgressChanged)

    QString lastReadingId() const { return m_lastReadingId; }
    void setLastReadingId(const QString &id);

    // 自定义 RSS 源：设置里可增删，全部喂给阅读页当实时新闻（标题 + 导语，
    // 打开后再抓全文）。默认给三条 france24 法语源，删空了也不影响内置源。
    QStringList rssFeeds() const { return m_rssFeeds; }
    void setRssFeeds(const QStringList &feeds);
    Q_INVOKABLE void addRssFeed(const QString &url);
    Q_INVOKABLE void removeRssFeed(const QString &url);
    Q_INVOKABLE void resetRssFeeds();
    static QStringList defaultRssFeeds();
    // 从 URL 猜一个像样的来源名（France 24 · 文化、franceinfo …），列表里好认。
    static QString rssFeedLabel(const QString &url);
    // QML 侧的包装：静态方法不能直接 Q_INVOKABLE，实例方法转一下。
    Q_INVOKABLE QString rssFeedLabelFor(const QString &url) const { return rssFeedLabel(url); }

signals:
    void themeModeChanged();
    void fontScaleChanged();
    void translationProviderChanged();
    void autoTranslateSentencesChanged();
    void backgroundPlayChanged();
    void logToFileChanged();
    void showPhoneticChanged();
    void volumeChanged();
    void lastTabChanged();
    void learningLanguageChanged();
    void vocabularyChanged();
    void autoCheckUpdateChanged();
    void lastCheckAtChanged();
    void youdaoCredentialsChanged();
    void readingProgressChanged();
    void lastReadingIdChanged();
    void rssFeedsChanged();

private:
    QSettings m_settings;
    int m_themeMode = 0;
    qreal m_fontScale = 1.0;
    int m_translationProvider = 0;
    bool m_autoTranslate = false;
    bool m_backgroundPlay = true;
    bool m_logToFile = true;
    bool m_showPhonetic = true;
    qreal m_volume = 0.8;
    QString m_lastTab = QStringLiteral("home");
    QVariantList m_vocabulary;
    bool m_autoCheckUpdate = true;
    QString m_lastCheckAt;
    QString m_youdaoKey;
    QString m_youdaoSecret;
    QVariantMap m_readingProgress;
    QString m_lastReadingId;
    QStringList m_rssFeeds;
    QString m_language = QStringLiteral("fr");

    // 生词按语种分键存放：法语沿用旧的 learn/vocabulary（老用户数据不丢），
    // 其他语种用 learn/vocabulary/<code>。
    QString vocabularyKey(const QString &code) const;
    void loadVocabulary();

    QVariantMap readingProgressAll() const { return m_readingProgress; }

public:
    Q_PROPERTY(int themeMode READ themeMode WRITE setThemeMode NOTIFY themeModeChanged)
    Q_PROPERTY(qreal fontScale READ fontScale WRITE setFontScale NOTIFY fontScaleChanged)
    Q_PROPERTY(int translationProvider READ translationProvider WRITE setTranslationProvider NOTIFY translationProviderChanged)
    Q_PROPERTY(bool autoTranslateSentences READ autoTranslateSentences WRITE setAutoTranslateSentences NOTIFY autoTranslateSentencesChanged)
    Q_PROPERTY(bool backgroundPlay READ backgroundPlay WRITE setBackgroundPlay NOTIFY backgroundPlayChanged)
    Q_PROPERTY(bool logToFile READ logToFile WRITE setLogToFile NOTIFY logToFileChanged)
    Q_PROPERTY(bool showPhonetic READ showPhonetic WRITE setShowPhonetic NOTIFY showPhoneticChanged)
    Q_PROPERTY(qreal volume READ volume WRITE setVolume NOTIFY volumeChanged)
    Q_PROPERTY(QString lastTab READ lastTab WRITE setLastTab NOTIFY lastTabChanged)
    Q_PROPERTY(QVariantList vocabulary READ vocabulary WRITE setVocabulary NOTIFY vocabularyChanged)
    Q_PROPERTY(bool autoCheckUpdate READ autoCheckUpdate WRITE setAutoCheckUpdate NOTIFY autoCheckUpdateChanged)
    Q_PROPERTY(QString lastCheckAt READ lastCheckAt WRITE setLastCheckAt NOTIFY lastCheckAtChanged)
    Q_PROPERTY(QString youdaoAppKey READ youdaoAppKey WRITE setYoudaoAppKey NOTIFY youdaoCredentialsChanged)
    Q_PROPERTY(QString youdaoAppSecret READ youdaoAppSecret WRITE setYoudaoAppSecret NOTIFY youdaoCredentialsChanged)
    Q_PROPERTY(QString lastReadingId READ lastReadingId WRITE setLastReadingId NOTIFY lastReadingIdChanged)
    Q_PROPERTY(QStringList rssFeeds READ rssFeeds NOTIFY rssFeedsChanged)
};
