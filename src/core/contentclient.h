#pragma once

#include "variantlistmodel.h"

#include <QHash>
#include <QJsonObject>
#include <QList>
#include <QObject>
#include <QPair>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>
#include <QVector>
#include <functional>

// Owns all content shown by the app: articles, videos and live streams.
// Bundled JSON guarantees the app is usable offline; a configured remote
// endpoint can replace/extend it at runtime.
class ContentClient : public QObject
{
    Q_OBJECT

public:
    explicit ContentClient(QObject *parent = nullptr);

    Q_PROPERTY(VariantListModel *articles READ articles CONSTANT)
    Q_PROPERTY(VariantListModel *readings READ readings CONSTANT)
    Q_PROPERTY(VariantListModel *videos READ videos CONSTANT)
    Q_PROPERTY(VariantListModel *tvChannels READ tvChannels CONSTANT)
    Q_PROPERTY(VariantListModel *radioChannels READ radioChannels CONSTANT)
    // 法语播客（目前接 Radio France 的短专栏）。其它语种为空。
    Q_PROPERTY(VariantListModel *podcastEpisodes READ podcastEpisodes CONSTANT)
    Q_PROPERTY(bool podcastLoading READ podcastLoading NOTIFY podcastLoadingChanged)
    Q_PROPERTY(VariantListModel *searchResults READ searchResults CONSTANT)
    Q_PROPERTY(VariantListModel *bookResults READ bookResults CONSTANT)
    Q_PROPERTY(bool downloadingBook READ downloadingBook NOTIFY downloadingBookChanged)
    Q_PROPERTY(QString downloadingTitle READ downloadingTitle NOTIFY downloadingBookChanged)
    Q_PROPERTY(bool loading READ loading NOTIFY loadingChanged)
    Q_PROPERTY(QString lastError READ lastError NOTIFY lastErrorChanged)

    // 学习语言：切换后重新加载该语种的内置短文与 CGTN 新闻源
    Q_PROPERTY(QString language READ language NOTIFY languageChanged)
    QString language() const { return m_language; }
    void setLanguage(const QString &code);

    // 官方 CGTN 新闻栏目（Accueil / Chine / Monde / Économie ...）。
    // 没有网络或该语种没有 CGTN 站点时为空，QML 会自动退回内置短文分类。
    Q_PROPERTY(QVariantList categories READ categories NOTIFY categoriesChanged)
    Q_PROPERTY(QStringList categoryNames READ categoryNames NOTIFY categoriesChanged)
    Q_PROPERTY(QString category READ category NOTIFY categoryChanged)
    QVariantList categories() const { return m_categories; }
    QStringList categoryNames() const;
    QString category() const { return m_category; }
    Q_INVOKABLE void selectCategory(const QString &name);
    // 打开文章后用官方接口补齐全文（首页接口只带摘要）。
    Q_INVOKABLE void loadArticleDetail(const QVariantMap &article);

    VariantListModel *articles() const { return m_articles; }
    VariantListModel *readings() const { return m_readings; }
    VariantListModel *videos() const { return m_videos; }
    VariantListModel *tvChannels() const { return m_tvChannels; }
    VariantListModel *radioChannels() const { return m_radioChannels; }
    VariantListModel *podcastEpisodes() const { return m_podcastEpisodes; }
    bool podcastLoading() const { return m_podcastLoading; }
    VariantListModel *searchResults() const { return m_searchResults; }
    bool loading() const { return m_loading; }
    QString lastError() const { return m_lastError; }

    Q_INVOKABLE void load();
    Q_INVOKABLE void search(const QString &keyword);
    // 重新拉取播客 RSS（设置页/播客页的刷新按钮会调用）。
    Q_INVOKABLE void refreshPodcasts();
    Q_INVOKABLE QVariantMap articleById(const QString &id) const;
    Q_INVOKABLE QVariantMap readingById(const QString &id) const;
    Q_INVOKABLE QVariantMap channelById(const QString &id, const QString &kind) const;

    // 导入本地文本（.txt/.md，UTF-8 或 Windows-1252）：按空行切段、识别
    // 「CHAPITRE …」为章节标题，存到应用数据目录并立即加进阅读列表。
    // 返回新条目（含 id），失败返回空 map；errorOut 带失败原因供 UI 提示。
    Q_INVOKABLE QVariantMap importBook(const QString &filePath);
    // 删除已导入的书（内置公版书不可删）。
    Q_INVOKABLE bool removeImportedBook(const QString &id);

    // 持久化单段翻译：把 zh 写回 booksDir()/<id>.json 的对应段落（并同步内存列表），
    // 下次打开/重启后 flattenBook 会带出本地译文，不再在线重翻。
    // 仅对存储在本地的书（下载/导入，id 形如 book-import-*）生效；
    // 内置只读书返回 false。source 为段落原文（trim 后匹配），translation 为非空译文。
    Q_INVOKABLE bool saveTranslation(const QString &id, const QString &source,
                                     const QString &translation);

    // 在线书库：随包索引（catalog.z，Gutenberg 目录快照）本地即时搜索，
    // 命中后从 Gutenberg 镜像下载正文，走和本地导入同一条解析管线。
    Q_INVOKABLE void searchBooks(const QString &keyword);
    Q_INVOKABLE void downloadBook(const QString &gid, const QString &title,
                                  const QString &author);
    Q_INVOKABLE bool hasBook(const QString &id) const;
    // 新闻类阅读只有 RSS 里的导语。打开后再按需抓一次详情页拿全文，
    // 抓不到就继续用导语（不阻塞、不报错）。完成后发 readingBodyReady。
    Q_INVOKABLE void fetchReadingBody(const QString &readingId);
    // 设置页里自定义的 RSS 源（一行一个 URL）。改动后立即重拉阅读页新闻。
    void setUserFeeds(const QStringList &urls);
    VariantListModel *bookResults() const { return m_bookResults; }
    bool downloadingBook() const { return !m_downloadingId.isEmpty(); }
    QString downloadingTitle() const { return m_downloadingTitle; }

signals:
    void loadingChanged();
    void lastErrorChanged();
    void loaded();
    void languageChanged();
    void categoriesChanged();
    void categoryChanged();
    void articleDetailReady(const QString &id, const QVariantMap &article);
    void downloadingBookChanged();
    void podcastLoadingChanged();
    // 在线书下载完成，参数是新条目 id；失败时为空串（原因见 lastError）
    void bookReady(const QString &id);
    // 新闻详情页正文抽取完成（段落已替换成全文）
    void readingBodyReady(const QString &readingId, const QVariantList &paragraphs);

private:
    QVariantList readBundled(const QString &section) const;
    QVariantMap i18nSection(const QString &code) const;
    QVariantList bundledReadings() const;
    QVariantList bundledArticles() const;
    // 内置公版名著 + 用户导入的书（都拍平成 reading 条目，排在短文之后）
    QVariantList bookReadings() const;
    QVariantList importedReadings() const;
    static QString booksDir();
    static QVariantMap flattenBook(const QVariantMap &book);
    // 纯文本 → 书籍 JSON：按空行切段、识别章节标题，落盘并加进阅读列表。
    // id 为空时按标题 + 字节数派生；返回拍平后的 reading 条目。
    QVariantMap storeBook(const QString &text, const QString &fallbackTitle,
                          const QString &id, const QString &author,
                          const QString &source, const QString &summary,
                          bool guessTitle);
    void refreshRssForLanguage();
    void refreshReadingRss();
    void fetchNextUnArticle(int generation);
    void applySources(const QVariantMap &config);
    void refreshRss(const QVariantMap &config);
    void finishRssMerge(QVariantList fresh);
    void finishReadingMerge(QVariantList fresh, int generation);
    static QVariantList parseRss(const QByteArray &data, const QString &source, int limit);
    static QVariantList parsePodcastRss(const QByteArray &data, const QString &show, int limit);
    void fetchNextPodcastFeed(int generation);
    static int parseDurationSeconds(const QString &text);
    static QVariantList parseArticleBody(const QByteArray &html);
    static QString stripHtml(QString text);
    static QStringList splitSentences(const QString &text);
    void setError(const QString &message);

    // CGTN 官方站点接口
    void refreshCgtn();
    void fetchCgtnCards(const QString &id, const std::function<void(const QJsonObject &)> &done);
    void prefetchCgtnCategory(const QString &name, const QString &link, bool prioritize = false);
    void prefetchNextCategory();
    void removeCgtnCategory(const QString &name);
    static QVariantList parseCgtnCards(const QJsonObject &result, int limit,
                                       const QString &fallbackCategory = QString());
    static QString cgtnLocaleBase(const QString &language);
    static QString cgtnTime(const QString &raw);

    VariantListModel *m_articles = nullptr;
    VariantListModel *m_readings = nullptr;
    VariantListModel *m_videos = nullptr;
    VariantListModel *m_tvChannels = nullptr;
    VariantListModel *m_radioChannels = nullptr;
    VariantListModel *m_podcastEpisodes = nullptr;
    VariantListModel *m_searchResults = nullptr;
    VariantListModel *m_bookResults = nullptr;
    bool m_loading = false;
    // load() 之前 setLanguage() 只记录语言，不触发整轮刷新；避免启动时
    // 先按默认法语加载一遍、再立刻切到用户语言重来。
    bool m_loaded = false;
    QString m_lastError;
    QVariantList m_allArticles;
    QVariantList m_bundledReadings;
    QVariantList m_bookReadings;      // 内置名著 + 导入的书
    QVariantList m_unReadings;
    QVariantList m_unReadingQueue;
    bool m_unReadingFetching = false;
    QSet<QString> m_bodyFetches;      // 正在抓全文的新闻 id，防重复请求
    QStringList m_userFeeds;          // 用户自定义 RSS 源
    int m_readingGeneration = 0;
    // 播客：内置配置来自 sources.json 的 podcasts.feeds，按顺序抓取后聚合。
    QVariantList m_podcastQueue;
    QVariantList m_podcastCollect;
    int m_podcastGeneration = 0;
    bool m_podcastLoading = false;
    QString m_language = QStringLiteral("fr");
    // 内置内容包只解析一次：启动时 articles/readings/videos/tv/radio 会分别
    // 取同一个 content.json，之前每条路径都重新读盘 + JSON 解析。
    mutable QVariantMap m_frBundle;
    mutable bool m_frBundleLoaded = false;
    mutable QHash<QString, QVariantMap> m_i18nCache;

    QVariantList m_categories;
    QHash<QString, QString> m_categoryLinks;
    QHash<QString, QVariantList> m_categoryArticles;
    QVariantList m_homeArticles;
    QString m_category;
    bool m_cgtnActive = false;
    int m_cgtnGeneration = 0;
    QList<QPair<QString, QString>> m_prefetchQueue;
    bool m_prefetching = false;

    // 在线书库：catalog.z 解压一次后常驻（~2.9 万行，约 8 MB 内存），
    // 每条是 "lang\tid\ttitle\tauthor" 的拆分结果（小写 + 去重音用于匹配）。
    struct CatalogEntry {
        QString lang, gid, title, author, haystack;
    };
    void ensureCatalog() const;
    mutable QVector<CatalogEntry> m_catalog;
    mutable bool m_catalogLoaded = false;
    QString m_downloadingId;
    QString m_downloadingTitle;
};
