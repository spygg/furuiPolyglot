#pragma once

#include "variantlistmodel.h"

#include <QHash>
#include <QJsonObject>
#include <QList>
#include <QObject>
#include <QPair>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>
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
    Q_PROPERTY(VariantListModel *searchResults READ searchResults CONSTANT)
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
    VariantListModel *searchResults() const { return m_searchResults; }
    bool loading() const { return m_loading; }
    QString lastError() const { return m_lastError; }

    Q_INVOKABLE void load();
    Q_INVOKABLE void search(const QString &keyword);
    Q_INVOKABLE QVariantMap articleById(const QString &id) const;
    Q_INVOKABLE QVariantMap readingById(const QString &id) const;
    Q_INVOKABLE QVariantMap channelById(const QString &id, const QString &kind) const;

signals:
    void loadingChanged();
    void lastErrorChanged();
    void loaded();
    void languageChanged();
    void categoriesChanged();
    void categoryChanged();
    void articleDetailReady(const QString &id, const QVariantMap &article);

private:
    QVariantList readBundled(const QString &section) const;
    QVariantMap i18nSection(const QString &code) const;
    QVariantList bundledReadings() const;
    QVariantList bundledArticles() const;
    void refreshRssForLanguage();
    void applySources(const QVariantMap &config);
    void refreshRss(const QVariantMap &config);
    void finishRssMerge(QVariantList fresh);
    static QVariantList parseRss(const QByteArray &data, const QString &source, int limit);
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
    VariantListModel *m_searchResults = nullptr;
    bool m_loading = false;
    // load() 之前 setLanguage() 只记录语言，不触发整轮刷新；避免启动时
    // 先按默认法语加载一遍、再立刻切到用户语言重来。
    bool m_loaded = false;
    QString m_lastError;
    QVariantList m_allArticles;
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
};
