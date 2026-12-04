#include "contentclient.h"

#include "appsettings.h"

#include "httpclient.h"

#include <QFile>
#include <QDir>
#include <QHash>
#include <QCryptographicHash>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonValue>
#include <QRegularExpression>
#include <QSet>
#include <QDateTime>
#include <QStandardPaths>
#include <QStringDecoder>
#include <QUrl>
#include <QXmlStreamReader>
#include <algorithm>
#include <memory>

ContentClient::ContentClient(QObject *parent)
    : QObject(parent)
{
    m_articles = new VariantListModel(this);
    m_readings = new VariantListModel(this);
    m_videos = new VariantListModel(this);
    m_tvChannels = new VariantListModel(this);
    m_radioChannels = new VariantListModel(this);
    m_podcastEpisodes = new VariantListModel(this);
    m_searchResults = new VariantListModel(this);
    m_bookResults = new VariantListModel(this);
}

void ContentClient::load()
{
    m_loaded = true;
    m_loading = true;
    emit loadingChanged();
    setError(QString());

    m_allArticles = bundledArticles();
    m_articles->setItems(m_allArticles);
    // 阅读池：分级短文 → 名著（内置公版 + 本地导入）→ 在线新闻
    m_bookReadings = bookReadings() + importedReadings();
    m_bundledReadings = bundledReadings() + m_bookReadings;
    m_readings->setItems(m_bundledReadings);
    m_videos->setItems(readBundled(QStringLiteral("videos")));
    m_tvChannels->setItems(readBundled(QStringLiteral("tvChannels")));
    m_radioChannels->setItems(readBundled(QStringLiteral("radioChannels")));

    m_cgtnActive = false;
    m_categories.clear();
    m_categoryLinks.clear();
    m_categoryArticles.clear();
    m_homeArticles.clear();
    m_category.clear();
    emit categoriesChanged();
    emit categoryChanged();

    if (m_language == QStringLiteral("fr")) {
        QFile file(QStringLiteral(":/data/sources.json"));
        if (file.open(QIODevice::ReadOnly)) {
            const QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
            if (doc.isObject())
                applySources(doc.object().toVariantMap());
        }
        refreshReadingRss();
        refreshPodcasts();
    } else {
        refreshRssForLanguage();
        refreshPodcasts();   // 非法语会直接清空
    }
    refreshCgtn();

    m_loading = false;
    emit loadingChanged();
    emit loaded();
}

QVariantMap ContentClient::i18nSection(const QString &code) const
{
    const auto cached = m_i18nCache.constFind(code);
    if (cached != m_i18nCache.constEnd())
        return cached.value();

    // 每个语种一份内容包：短文、离线新闻、RSS 源都在里面，
    // 分开存便于单独维护，不必把五套内容塞进同一个越来越大的文件。
    QFile file(QStringLiteral(":/data/content_%1.json").arg(code));
    if (!file.open(QIODevice::ReadOnly)) {
        qWarning() << "[content] 缺少语种内容包" << code;
        return {};
    }
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
    const QVariantMap section = doc.object().toVariantMap();
    m_i18nCache.insert(code, section);
    return section;
}

QVariantList ContentClient::bundledReadings() const
{
    // 法语沿用最初的 content.json；其它语种放在 i18n.json 里按语种分开，
    // 免得把五套短文塞进同一个越来越大的文件。
    if (m_language == QStringLiteral("fr"))
        return readBundled(QStringLiteral("readings"));
    return i18nSection(m_language).value(QStringLiteral("readings")).toList();
}

QVariantList ContentClient::bundledArticles() const
{
    if (m_language == QStringLiteral("fr"))
        return readBundled(QStringLiteral("articles"));
    // 其它语种的离线新闻稿，保证没网时首页不是空白
    return i18nSection(m_language).value(QStringLiteral("articles")).toList();
}

void ContentClient::refreshRssForLanguage()
{
    if (m_language == QStringLiteral("fr"))
        return;
    const QVariantList feeds = i18nSection(m_language).value(QStringLiteral("rss")).toList();
    if (feeds.isEmpty())
        return;
    QVariantMap rss;
    rss.insert(QStringLiteral("enabled"), true);
    rss.insert(QStringLiteral("feeds"), feeds);
    QVariantMap config;
    config.insert(QStringLiteral("rss"), rss);
    refreshRss(config);
}

void ContentClient::setLanguage(const QString &code)
{
    if (m_language == code)
        return;
    m_language = code;

    // 首次 load() 之前只记录语言，由 load() 一次性加载正确语种的数据。
    if (!m_loaded)
        return;

    // 回到该语种的内置集合，避免上一语种的新闻残留在列表里
    m_allArticles = bundledArticles();
    m_articles->setItems(m_allArticles);
    m_bookReadings = bookReadings() + importedReadings();
    m_bundledReadings = bundledReadings() + m_bookReadings;
    m_readings->setItems(m_bundledReadings);
    m_unReadings.clear();
    m_unReadingQueue.clear();
    m_unReadingFetching = false;
    ++m_readingGeneration;
    m_cgtnActive = false;
    m_categories.clear();
    m_categoryLinks.clear();
    m_categoryArticles.clear();
    m_homeArticles.clear();
    m_category.clear();
    emit categoriesChanged();
    emit categoryChanged();

    emit languageChanged();
    emit loaded();

    refreshRssForLanguage();
    if (m_language == QStringLiteral("fr"))
        refreshReadingRss();
    refreshPodcasts();
    refreshCgtn();
}

// ---------------------------------------------------------------------------
// 每日阅读的在线补充：法语新闻 RSS（franceinfo 头条）。
// 这类源只有「标题 + 一两句导语」，正文本身就在 RSS 里，所以 inline=true 的
// 源不再抓详情页，直接把导语按句切段成阅读卡；中文对照交给 ReaderPage 逐段
// 调 B站翻译，不在这里同步阻塞。
// ---------------------------------------------------------------------------

void ContentClient::refreshReadingRss()
{
    QFile file(QStringLiteral(":/data/sources.json"));
    if (!file.open(QIODevice::ReadOnly))
        return;
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
    if (!doc.isObject())
        return;

    const QVariantMap readings = doc.object().toVariantMap()
                                     .value(QStringLiteral("readings")).toMap();
    if (!readings.value(QStringLiteral("enabled"), false).toBool())
        return;
    QVariantList feeds = readings.value(QStringLiteral("feeds")).toList();

    // 设置页里自定义的 RSS 源排在内置源后面（同一 URL 不重复拉）。
    for (const QString &userUrl : m_userFeeds) {
        bool exists = false;
        for (const QVariant &f : feeds) {
            if (f.toMap().value(QStringLiteral("url")).toString() == userUrl) {
                exists = true;
                break;
            }
        }
        if (exists)
            continue;
        QVariantMap extra;
        extra.insert(QStringLiteral("url"), userUrl);
        extra.insert(QStringLiteral("source"), AppSettings::rssFeedLabel(userUrl));
        extra.insert(QStringLiteral("limit"), 6);
        extra.insert(QStringLiteral("inline"), true);
        feeds.append(extra);
    }

    if (feeds.isEmpty())
        return;
    const int generation = ++m_readingGeneration;
    m_unReadings.clear();   // 本轮从头累积，各源依次追加

    for (const QVariant &feedVar : feeds) {
        const QVariantMap feed = feedVar.toMap();
        const QString url = feed.value(QStringLiteral("url")).toString();
        const QString source = feed.value(QStringLiteral("source"), QStringLiteral("franceinfo")).toString();
        const int limit = feed.value(QStringLiteral("limit"), 8).toInt();
        const bool inlineBody = feed.value(QStringLiteral("inline"), false).toBool();
        if (url.isEmpty())
            continue;

    // 静默抓取：本地书和在线书先显示，新闻到达后再刷新列表。
    HttpClient::instance()->get(url, [this, source, limit, generation, inlineBody](const HttpClient::Reply &reply) {
        if (generation != m_readingGeneration || !reply.ok())
            return;

        const QVariantList candidates = parseRss(reply.body, source, limit);

        if (inlineBody) {
            // 导语即正文：每句一段，朗读/翻译都以句为单位，短句读起来也清爽。
            QVariantList fresh;
            for (const QVariant &candidate : candidates) {
                const QVariantMap item = candidate.toMap();
                QStringList lines = item.value(QStringLiteral("sentences")).toStringList();
                if (lines.isEmpty())
                    lines << item.value(QStringLiteral("summary")).toString();

                QVariantList paragraphs;
                for (const QString &line : lines) {
                    const QString text = line.trimmed();
                    if (text.size() < 12)
                        continue;   // 半截句/纯符号不要
                    QVariantMap para;
                    para.insert(QStringLiteral("fr"), text);
                    para.insert(QStringLiteral("zh"), QString());
                    paragraphs.append(para);
                }
                if (paragraphs.isEmpty())
                    continue;

                QVariantMap reading;
                reading.insert(QStringLiteral("id"),
                               QStringLiteral("fi-") + item.value(QStringLiteral("id")).toString());
                reading.insert(QStringLiteral("title"), item.value(QStringLiteral("title")).toString());
                reading.insert(QStringLiteral("subtitle"), source);
                reading.insert(QStringLiteral("summary"), item.value(QStringLiteral("summary")).toString());
                reading.insert(QStringLiteral("level"), QString());   // 新闻不标 CEFR 等级
                reading.insert(QStringLiteral("category"), QStringLiteral("新闻"));
                reading.insert(QStringLiteral("minutes"), 1);
                reading.insert(QStringLiteral("source"), source);
                reading.insert(QStringLiteral("time"), item.value(QStringLiteral("time")).toString());
                reading.insert(QStringLiteral("link"), item.value(QStringLiteral("link")).toString());
                reading.insert(QStringLiteral("paragraphs"), paragraphs);
                reading.insert(QStringLiteral("vocab"), QVariantList());
                reading.insert(QStringLiteral("remote"), true);
                fresh.append(reading);
            }
            if (!fresh.isEmpty()) {
                qInfo() << "[readings]" << source << "实时新闻" << fresh.size() << "条";
                QSet<QString> seen;
                for (const QVariant &v : m_unReadings)
                    seen.insert(v.toMap().value(QStringLiteral("id")).toString());
                for (const QVariant &v : fresh) {
                    const QString id = v.toMap().value(QStringLiteral("id")).toString();
                    if (id.isEmpty() || seen.contains(id))
                        continue;
                    seen.insert(id);
                    m_unReadings.append(v);
                }
                finishReadingMerge(m_unReadings, generation);
            }
            return;
        }

        // 只有摘要、正文要另抓的源（历史遗留）：详情页必须串行抓，HttpClient
        // 是单网络线程，8 个并发 TLS 会互相挤爆，全部超时（真机实测）。
        m_unReadingQueue = candidates;
        m_unReadingFetching = false;
        fetchNextUnArticle(generation);
    }, 20000);
    }
}

void ContentClient::fetchNextUnArticle(int generation)
{
    if (generation != m_readingGeneration || m_unReadingFetching || m_unReadingQueue.isEmpty())
        return;

    const QVariantMap item = m_unReadingQueue.takeFirst().toMap();
    QString link = item.value(QStringLiteral("link")).toString();
    if (link.isEmpty()) {
        fetchNextUnArticle(generation);
        return;
    }
    // RSS 的 link 是 /feed/view/fr/story/... 跳转地址，多一次 302 且在真机
    // 上经常超时；正文页实际就是 /fr/story/...，直接改写省掉这一跳。
    link.replace(QStringLiteral("/feed/view/"), QStringLiteral("/"));

    m_unReadingFetching = true;
    HttpClient::instance()->get(link, [this, item, generation](const HttpClient::Reply &reply) {
        m_unReadingFetching = false;
        if (generation != m_readingGeneration) {
            fetchNextUnArticle(generation);
            return;
        }

        QVariantMap reading = item;
        QVariantList paragraphs = reply.ok() ? parseArticleBody(reply.body) : QVariantList();
        if (paragraphs.isEmpty()) {
            // 详情页抓取失败时退回 RSS 摘要，至少保留一条可点开的短文。
            const QString summary = item.value(QStringLiteral("summary")).toString();
            if (!summary.isEmpty()) {
                QVariantMap para;
                para.insert(QStringLiteral("fr"), summary);
                para.insert(QStringLiteral("zh"), QString());
                paragraphs.append(para);
            }
        }
        if (!paragraphs.isEmpty()) {
            reading.insert(QStringLiteral("id"), QStringLiteral("un-") + item.value(QStringLiteral("id")).toString());
            reading.insert(QStringLiteral("title"), item.value(QStringLiteral("title")).toString());
            reading.insert(QStringLiteral("subtitle"), QStringLiteral("ONU Info · 真实新闻"));
            reading.insert(QStringLiteral("level"), QStringLiteral("B2"));
            reading.insert(QStringLiteral("category"), QStringLiteral("国际"));
            reading.insert(QStringLiteral("source"), item.value(QStringLiteral("source")).toString());
            reading.insert(QStringLiteral("paragraphs"), paragraphs);
            reading.insert(QStringLiteral("vocab"), QVariantList());
            reading.insert(QStringLiteral("remote"), true);
            m_unReadings.append(reading);
            finishReadingMerge(m_unReadings, generation);
        }
        fetchNextUnArticle(generation);
    }, 15000);
}

void ContentClient::finishReadingMerge(QVariantList fresh, int generation)
{
    if (generation != m_readingGeneration)
        return;

    // 实时新闻排在最前面（每天都不一样，进页面就该看到），书和导入的内容在后。
    const bool newsFirst = !fresh.isEmpty()
            && fresh.first().toMap().value(QStringLiteral("category")).toString()
               == QStringLiteral("新闻");

    QVariantList merged;
    QSet<QString> seen;
    auto append = [&merged, &seen](const QVariantList &list) {
        for (const QVariant &item : list) {
            const QString id = item.toMap().value(QStringLiteral("id")).toString();
            if (id.isEmpty() || seen.contains(id))
                continue;
            seen.insert(id);
            merged.append(item);
        }
    };

    if (newsFirst) {
        append(fresh);
        append(m_bundledReadings);
    } else {
        append(m_bundledReadings);
        append(fresh);
    }
    m_readings->setItems(merged);
    emit loaded();
}

QVariantList ContentClient::readBundled(const QString &section) const
{
    if (!m_frBundleLoaded) {
        QFile file(QStringLiteral(":/data/content.json"));
        if (file.open(QIODevice::ReadOnly)) {
            const QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
            if (doc.isObject())
                m_frBundle = doc.object().toVariantMap();
        }
        m_frBundleLoaded = true;
    }
    return m_frBundle.value(section).toList();
}

void ContentClient::applySources(const QVariantMap &config)
{
    // Optional remote news feeds.  Bundled articles remain as an offline
    // fallback so the reading/translation UI always has content.
    const QVariantMap news = config.value(QStringLiteral("news")).toMap();
    const QString url = news.value(QStringLiteral("url")).toString();
    const bool enabled = news.value(QStringLiteral("enabled"), false).toBool();

    if (enabled && !url.isEmpty()) {
        m_loading = true;
        emit loadingChanged();
        HttpClient::instance()->get(url, [this, news](const HttpClient::Reply &reply) {
            m_loading = false;
            emit loadingChanged();
            if (!reply.ok()) {
                setError(reply.error);
                return;
            }

            const QString rootKey = news.value(QStringLiteral("root"), QStringLiteral("articles")).toString();
            QVariantList items;
            if (reply.json.contains(rootKey)) {
                items = reply.json.value(rootKey).toArray().toVariantList();
            } else if (reply.json.contains(QStringLiteral("data"))) {
                const QVariantMap data = reply.json.value(QStringLiteral("data")).toObject().toVariantMap();
                items = data.value(rootKey, data.value(QStringLiteral("items"))).toList();
            }

            const QVariantMap map = news.value(QStringLiteral("fields")).toMap();
            QVariantList normalized;
            for (const QVariant &item : items) {
                const QVariantMap raw = item.toMap();
                QVariantMap article;
                for (auto it = map.constBegin(); it != map.constEnd(); ++it)
                    article.insert(it.key(), raw.value(it.value().toString()));
                if (article.value(QStringLiteral("title")).toString().isEmpty())
                    continue;
                if (!article.contains(QStringLiteral("id")))
                    article.insert(QStringLiteral("id"), article.value(QStringLiteral("title")).toString());
                article.insert(QStringLiteral("remote"), true);
                normalized.append(article);
            }

            if (!normalized.isEmpty()) {
                m_allArticles = normalized + m_allArticles;
                m_articles->setItems(m_allArticles);
                emit loaded();
            }
        }, 15000);
    }

    refreshRss(config);
}

QString ContentClient::stripHtml(QString text)
{
    // CGTN 正文是完整的 HTML 片段：先保留段落/换行，再把标签去掉，
    // 否则一整篇新闻会被拼成一行，文章页的逐句卡片也就无从切分。
    // <video>/<script> 这类标签的“正文”是 m3u8 地址或脚本，不是文章内容；
    // 先整段删掉，否则去标签后会留下一大串 URL 占满第一张句子卡片。
    static const QRegularExpression mediaRe(
        QStringLiteral("<(script|style|video|audio|iframe|noscript)\\b[^>]*>"
                       ".*?</\\1\\s*>"),
        QRegularExpression::CaseInsensitiveOption
            | QRegularExpression::DotMatchesEverythingOption);
    text.remove(mediaRe);

    static const QRegularExpression brRe(QStringLiteral("<br\\s*/?>"),
                                         QRegularExpression::CaseInsensitiveOption);
    text.replace(brRe, QStringLiteral("\n"));
    static const QRegularExpression blockEndRe(
        QStringLiteral("</(?:p|div|li|h[1-6]|blockquote)\\s*>"),
        QRegularExpression::CaseInsensitiveOption);
    text.replace(blockEndRe, QStringLiteral("\n\n"));
    static const QRegularExpression tagRe(QStringLiteral("<[^>]*>"));
    text.remove(tagRe);

    // 实体解码：法语/西语的重音字母、俄语与阿拉伯语的数字实体都在这里处理。
    static const QHash<QString, QString> entities = {
        { QStringLiteral("amp"), QStringLiteral("&") },
        { QStringLiteral("lt"), QStringLiteral("<") },
        { QStringLiteral("gt"), QStringLiteral(">") },
        { QStringLiteral("quot"), QStringLiteral("\"") },
        { QStringLiteral("apos"), QStringLiteral("'") },
        { QStringLiteral("nbsp"), QStringLiteral(" ") },
        { QStringLiteral("eacute"), QStringLiteral("é") },
        { QStringLiteral("egrave"), QStringLiteral("è") },
        { QStringLiteral("ecirc"), QStringLiteral("ê") },
        { QStringLiteral("euml"), QStringLiteral("ë") },
        { QStringLiteral("agrave"), QStringLiteral("à") },
        { QStringLiteral("acirc"), QStringLiteral("â") },
        { QStringLiteral("auml"), QStringLiteral("ä") },
        { QStringLiteral("ccedil"), QStringLiteral("ç") },
        { QStringLiteral("icirc"), QStringLiteral("î") },
        { QStringLiteral("iuml"), QStringLiteral("ï") },
        { QStringLiteral("ocirc"), QStringLiteral("ô") },
        { QStringLiteral("ouml"), QStringLiteral("ö") },
        { QStringLiteral("ugrave"), QStringLiteral("ù") },
        { QStringLiteral("ucirc"), QStringLiteral("û") },
        { QStringLiteral("uuml"), QStringLiteral("ü") },
        { QStringLiteral("yuml"), QStringLiteral("ÿ") },
        { QStringLiteral("oelig"), QStringLiteral("œ") },
        { QStringLiteral("aelig"), QStringLiteral("æ") },
        { QStringLiteral("ntilde"), QStringLiteral("ñ") },
        { QStringLiteral("aacute"), QStringLiteral("á") },
        { QStringLiteral("iacute"), QStringLiteral("í") },
        { QStringLiteral("oacute"), QStringLiteral("ó") },
        { QStringLiteral("uacute"), QStringLiteral("ú") },
        { QStringLiteral("ldquo"), QStringLiteral("“") },
        { QStringLiteral("rdquo"), QStringLiteral("”") },
        { QStringLiteral("lsquo"), QStringLiteral("‘") },
        { QStringLiteral("rsquo"), QStringLiteral("’") },
        { QStringLiteral("laquo"), QStringLiteral("«") },
        { QStringLiteral("raquo"), QStringLiteral("»") },
        { QStringLiteral("ndash"), QStringLiteral("–") },
        { QStringLiteral("mdash"), QStringLiteral("—") },
        { QStringLiteral("hellip"), QStringLiteral("…") },
        { QStringLiteral("middot"), QStringLiteral("·") },
        { QStringLiteral("deg"), QStringLiteral("°") },
        { QStringLiteral("copy"), QStringLiteral("©") },
        { QStringLiteral("reg"), QStringLiteral("®") },
        { QStringLiteral("trade"), QStringLiteral("™") },
        { QStringLiteral("euro"), QStringLiteral("€") },
        { QStringLiteral("pound"), QStringLiteral("£") },
        { QStringLiteral("yen"), QStringLiteral("¥") },
        { QStringLiteral("times"), QStringLiteral("×") },
        { QStringLiteral("divide"), QStringLiteral("÷") },
    };

    static const QRegularExpression entityRe(
        QStringLiteral("&(#x[0-9a-fA-F]+|#[0-9]+|[a-zA-Z][a-zA-Z0-9]+);"));
    QString decoded;
    decoded.reserve(text.size());
    int last = 0;
    auto it = entityRe.globalMatch(text);
    while (it.hasNext()) {
        const QRegularExpressionMatch match = it.next();
        decoded += text.mid(last, match.capturedStart() - last);
        const QString key = match.captured(1);
        if (key.startsWith(QLatin1Char('#'))) {
            bool ok = false;
            const uint code = key.startsWith(QStringLiteral("#x"), Qt::CaseInsensitive)
                ? key.mid(2).toUInt(&ok, 16)
                : key.mid(1).toUInt(&ok, 10);
            if (ok && code > 0 && code <= 0x10FFFF) {
                const char32_t code32 = char32_t(code);
                decoded += QString::fromUcs4(&code32, 1);
            } else
                decoded += match.captured(0);
        } else {
            decoded += entities.value(key.toLower(), match.captured(0));
        }
        last = match.capturedEnd();
    }
    decoded += text.mid(last);

    // 兜底：媒体标签没有闭合时仍可能把裸地址留下来，整行只有 URL 的直接丢掉。
    static const QRegularExpression bareUrlLineRe(
        QStringLiteral("(?m)^[ \\t]*https?://\\S+[ \\t]*$"));
    decoded.remove(bareUrlLineRe);

    // 行内空格与空段落清理：保持段落之间的单个空行，方便逐句展示。
    static const QRegularExpression trailingRe(QStringLiteral("[ \\t]+\\n"));
    decoded.replace(trailingRe, QStringLiteral("\n"));
    static const QRegularExpression leadingRe(QStringLiteral("\\n[ \\t]+"));
    decoded.replace(leadingRe, QStringLiteral("\n"));
    static const QRegularExpression blankRe(QStringLiteral("\\n{3,}"));
    decoded.replace(blankRe, QStringLiteral("\n\n"));
    return decoded.trimmed();
}

QStringList ContentClient::splitSentences(const QString &text)
{
    QString normalized = text;
    static const QRegularExpression spaceRe(QStringLiteral("\\s+"));
    normalized.replace(spaceRe, QStringLiteral(" "));
    static const QRegularExpression splitRe(
        QStringLiteral("(?<=[.!?…。！？])\\s+"));
    const QStringList raw = normalized.split(splitRe, Qt::SkipEmptyParts);

    // 避免把 "M. Xi" / "etc. Puis" 拆成两张卡片：前一段以常见缩写或
    // 单个大写字母结尾时，把下一段并回去。
    static const QSet<QString> abbreviations = {
        QStringLiteral("m"), QStringLiteral("mme"), QStringLiteral("mmes"),
        QStringLiteral("mlle"), QStringLiteral("mm"), QStringLiteral("dr"),
        QStringLiteral("pr"), QStringLiteral("st"), QStringLiteral("ste"),
        QStringLiteral("no"), QStringLiteral("nos"), QStringLiteral("etc"),
        QStringLiteral("cf"), QStringLiteral("p"), QStringLiteral("pp"),
        QStringLiteral("ex"), QStringLiteral("art"), QStringLiteral("al"),
        QStringLiteral("fig"), QStringLiteral("vol"), QStringLiteral("av"),
        QStringLiteral("bd"), QStringLiteral("env"), QStringLiteral("réf")
    };
    static const QRegularExpression trailingPunctRe(QStringLiteral("[.!?…。！？]+$"));

    QStringList parts;
    for (const QString &piece : raw) {
        const QString fragment = piece.trimmed();
        if (fragment.isEmpty())
            continue;
        if (!parts.isEmpty()) {
            QString probe = parts.last();
            probe.remove(trailingPunctRe);
            const int space = probe.lastIndexOf(QLatin1Char(' '));
            const QString lastWord = space >= 0 ? probe.mid(space + 1) : probe;
            const bool abbreviation = abbreviations.contains(lastWord.toLower())
                || (lastWord.size() == 1 && lastWord.at(0).isUpper());
            if (abbreviation) {
                parts.last() += QLatin1Char(' ') + fragment;
                continue;
            }
        }
        parts.append(fragment);
    }
    return parts;
}

QVariantList ContentClient::parseRss(const QByteArray &data, const QString &source, int limit)
{
    QVariantList articles;
    QXmlStreamReader xml(data);
    QString title, link, description, category, pubDate, image, guid;

    auto flush = [&]() {
        if (title.isEmpty())
            return;
        const QString summary = stripHtml(description);
        if (summary.isEmpty())
            return;

        QVariantMap article;
        article.insert(QStringLiteral("id"), guid.isEmpty() ? link : guid);
        article.insert(QStringLiteral("title"), stripHtml(title));
        article.insert(QStringLiteral("summary"), summary.left(280));
        article.insert(QStringLiteral("category"), category.isEmpty() ? QStringLiteral("国际") : category);
        // Normalize RFC 2822 dates to ISO so QML can parse and format them.
        // Qt's RFC2822 parser rejects named zones like "GMT", so map them.
        QString normalizedDate = pubDate.trimmed();
        normalizedDate.replace(QStringLiteral(" GMT"), QStringLiteral(" +0000"));
        const QDateTime parsedDate = QDateTime::fromString(normalizedDate, Qt::RFC2822Date);
        article.insert(QStringLiteral("time"),
                       parsedDate.isValid() ? parsedDate.toString(Qt::ISODate).left(16)
                                            : pubDate.left(16));
        article.insert(QStringLiteral("source"), source);
        article.insert(QStringLiteral("image"), image);
        article.insert(QStringLiteral("link"), link);

        // A first pass of sentence splitting gives the reader sentence-level
        // translation targets even for live RSS content.
        static const QRegularExpression splitRe(QStringLiteral("(?<=[.!?…])\\s+"));
        article.insert(QStringLiteral("sentences"), summary.split(splitRe, Qt::SkipEmptyParts).mid(0, 12));
        article.insert(QStringLiteral("translations"), QStringList());
        articles.append(article);
    };

    while (!xml.atEnd() && articles.size() < limit) {
        xml.readNext();
        if (xml.isStartElement()) {
            const QString name = xml.name().toString();
            if (name == QStringLiteral("item")) {
                title.clear(); link.clear(); description.clear();
                category.clear(); pubDate.clear(); image.clear(); guid.clear();
            } else if (name == QStringLiteral("title")) {
                title = xml.readElementText(QXmlStreamReader::IncludeChildElements);
                continue;
            } else if (name == QStringLiteral("link")) {
                link = xml.readElementText(QXmlStreamReader::IncludeChildElements);
                continue;
            } else if (name == QStringLiteral("description")) {
                description = xml.readElementText(QXmlStreamReader::IncludeChildElements);
                continue;
            } else if (name == QStringLiteral("category")) {
                category = xml.readElementText(QXmlStreamReader::IncludeChildElements);
                continue;
            } else if (name == QStringLiteral("pubDate")) {
                pubDate = xml.readElementText(QXmlStreamReader::IncludeChildElements);
                continue;
            } else if (name == QStringLiteral("guid")) {
                guid = xml.readElementText(QXmlStreamReader::IncludeChildElements);
                continue;
            } else if (name == QStringLiteral("thumbnail")) {
                image = xml.attributes().value(QStringLiteral("url")).toString();
            } else if (name == QStringLiteral("content") && !image.size()) {
                // media:content carries the headline image in several feeds
                // (France24 uses it instead of media:thumbnail).
                const QString url = xml.attributes().value(QStringLiteral("url")).toString();
                const QString medium = xml.attributes().value(QStringLiteral("medium")).toString();
                if (url.endsWith(QStringLiteral(".jpg"), Qt::CaseInsensitive)
                        || url.endsWith(QStringLiteral(".jpeg"), Qt::CaseInsensitive)
                        || url.endsWith(QStringLiteral(".png"), Qt::CaseInsensitive)
                        || url.endsWith(QStringLiteral(".webp"), Qt::CaseInsensitive)
                        || medium == QStringLiteral("image"))
                    image = url;
            } else if (name == QStringLiteral("enclosure") && !image.size()) {
                const QString url = xml.attributes().value(QStringLiteral("url")).toString();
                if (xml.attributes().value(QStringLiteral("type")).toString().startsWith(QStringLiteral("image")))
                    image = url;
            }
        } else if (xml.isEndElement() && xml.name() == QStringLiteral("item")) {
            flush();
        }
    }
    return articles;
}

// ---------------------------------------------------------------------------
// 播客：sources.json 里配置若干法语 RSS，按顺序抓取后聚合成一个列表。
// Radio France 的 enclosure 指向 proxycast.radiofrance.fr，这个域名在部分
// 网络（含国内）连不通；但同一路径在 radiofrance-podcast.net 上会 302 到
// 可用的 CDN，所以统一改写 host，播放时仍由播放器跟随 302。
// ---------------------------------------------------------------------------

void ContentClient::refreshPodcasts()
{
    if (m_language != QStringLiteral("fr")) {
        ++m_podcastGeneration;
        m_podcastQueue.clear();
        m_podcastCollect.clear();
        if (m_podcastLoading) {
            m_podcastLoading = false;
            emit podcastLoadingChanged();
        }
        if (m_podcastEpisodes->count() > 0)
            m_podcastEpisodes->setItems({});
        return;
    }

    // 已经有一轮在跑时直接复用，避免反复点刷新把请求叠起来。
    if (m_podcastLoading)
        return;

    QFile file(QStringLiteral(":/data/sources.json"));
    if (!file.open(QIODevice::ReadOnly))
        return;
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
    if (!doc.isObject())
        return;

    const QVariantMap podcasts = doc.object().toVariantMap()
                                   .value(QStringLiteral("podcasts")).toMap();
    if (!podcasts.value(QStringLiteral("enabled"), false).toBool()) {
        if (m_podcastEpisodes->count() > 0)
            m_podcastEpisodes->setItems({});
        return;
    }

    m_podcastQueue = podcasts.value(QStringLiteral("feeds")).toList();
    m_podcastCollect.clear();
    const int generation = ++m_podcastGeneration;
    if (m_podcastQueue.isEmpty())
        return;

    m_podcastLoading = true;
    emit podcastLoadingChanged();
    fetchNextPodcastFeed(generation);
}

void ContentClient::fetchNextPodcastFeed(int generation)
{
    if (generation != m_podcastGeneration)
        return;

    if (m_podcastQueue.isEmpty()) {
        if (!m_podcastCollect.isEmpty()) {
            std::sort(m_podcastCollect.begin(), m_podcastCollect.end(),
                      [](const QVariant &a, const QVariant &b) {
                          return a.toMap().value(QStringLiteral("time")).toString()
                                 > b.toMap().value(QStringLiteral("time")).toString();
                      });

            QVariantList merged;
            QSet<QString> seen;
            for (const QVariant &v : m_podcastCollect) {
                const QString id = v.toMap().value(QStringLiteral("id")).toString();
                if (id.isEmpty() || seen.contains(id))
                    continue;
                seen.insert(id);
                merged.append(v);
            }
            if (!merged.isEmpty()) {
                qInfo() << "[podcast] 聚合" << merged.size() << "期";
                m_podcastEpisodes->setItems(merged);
            }
        }
        m_podcastLoading = false;
        emit podcastLoadingChanged();
        return;
    }

    const QVariantMap feed = m_podcastQueue.takeFirst().toMap();
    const QString url = feed.value(QStringLiteral("url")).toString();
    const QString show = feed.value(QStringLiteral("source"), QStringLiteral("Podcast")).toString();
    const int limit = feed.value(QStringLiteral("limit"), 8).toInt();
    if (url.isEmpty()) {
        fetchNextPodcastFeed(generation);
        return;
    }

    HttpClient::instance()->get(url, [this, show, limit, generation](const HttpClient::Reply &reply) {
        if (generation != m_podcastGeneration)
            return;
        if (reply.ok()) {
            m_podcastCollect += parsePodcastRss(reply.body, show, limit);
        } else {
            qWarning() << "[podcast]" << show << "拉取失败 status=" << reply.status
                       << "err=" << reply.error;
        }
        // 串行抓取：HttpClient 只有一个网络线程，并发 TLS 会互相拖垮。
        fetchNextPodcastFeed(generation);
    }, 20000);
}

QVariantList ContentClient::parsePodcastRss(const QByteArray &data, const QString &show, int limit)
{
    QVariantList episodes;
    QXmlStreamReader xml(data);
    QString title, desc, pubDate, guid, audio, durationText, link, image;

    auto flush = [&]() {
        if (title.isEmpty() || audio.isEmpty() || episodes.size() >= limit)
            return;

        QUrl audioUrl(audio);
        const QString host = audioUrl.host();
        if (host.contains(QStringLiteral("proxycast"))
                || host.endsWith(QStringLiteral("radiofrance.fr"))) {
            audioUrl.setScheme(QStringLiteral("https"));
            audioUrl.setHost(QStringLiteral("radiofrance-podcast.net"));
        }

        QString normalizedDate = pubDate.trimmed();
        normalizedDate.replace(QStringLiteral(" GMT"), QStringLiteral(" +0000"));
        const QDateTime parsedDate = QDateTime::fromString(normalizedDate, Qt::RFC2822Date);

        QVariantMap episode;
        episode.insert(QStringLiteral("id"),
                       guid.isEmpty() ? audioUrl.toString() : guid);
        episode.insert(QStringLiteral("title"), stripHtml(title));
        episode.insert(QStringLiteral("show"), show);
        // France Inter 的 description 开头是「durée : 00:03:19 - 」，卡片上
        // 已经单独显示时长，去掉这段避免重复占一行。
        QString cleanDesc = stripHtml(desc).trimmed();
        static const QRegularExpression durationPrefix(
            QStringLiteral("^durée\\s*:\\s*\\d{1,2}(?::\\d{2}){1,2}\\s*[-–—]\\s*"),
            QRegularExpression::CaseInsensitiveOption);
        cleanDesc.remove(durationPrefix);
        episode.insert(QStringLiteral("desc"), cleanDesc.left(280));
        episode.insert(QStringLiteral("time"),
                       parsedDate.isValid() ? parsedDate.toString(Qt::ISODate).left(16)
                                            : pubDate.left(16));
        episode.insert(QStringLiteral("duration"), parseDurationSeconds(durationText));
        episode.insert(QStringLiteral("durationText"), durationText);
        episode.insert(QStringLiteral("url"), audioUrl.toString());
        episode.insert(QStringLiteral("urls"), QVariantList{audioUrl.toString()});
        episode.insert(QStringLiteral("link"), link);
        episode.insert(QStringLiteral("image"), image);
        episodes.append(episode);
    };

    while (!xml.atEnd() && episodes.size() < limit) {
        xml.readNext();
        if (xml.isStartElement()) {
            const QString name = xml.name().toString();
            if (name == QStringLiteral("item")) {
                title.clear(); desc.clear(); pubDate.clear(); guid.clear();
                audio.clear(); durationText.clear(); link.clear(); image.clear();
            } else if (name == QStringLiteral("title")) {
                title = xml.readElementText(QXmlStreamReader::IncludeChildElements);
                continue;
            } else if (name == QStringLiteral("link")) {
                link = xml.readElementText(QXmlStreamReader::IncludeChildElements);
                continue;
            } else if (name == QStringLiteral("description")) {
                desc = xml.readElementText(QXmlStreamReader::IncludeChildElements);
                continue;
            } else if (name == QStringLiteral("pubDate")) {
                pubDate = xml.readElementText(QXmlStreamReader::IncludeChildElements);
                continue;
            } else if (name == QStringLiteral("guid")) {
                guid = xml.readElementText(QXmlStreamReader::IncludeChildElements);
                continue;
            } else if (name == QStringLiteral("duration")) {
                durationText = xml.readElementText(QXmlStreamReader::IncludeChildElements);
                continue;
            } else if (name == QStringLiteral("enclosure")) {
                const QString type = xml.attributes().value(QStringLiteral("type")).toString();
                if (type.isEmpty() || type.startsWith(QStringLiteral("audio")))
                    audio = xml.attributes().value(QStringLiteral("url")).toString();
            } else if (name == QStringLiteral("image") && image.isEmpty()) {
                image = xml.attributes().value(QStringLiteral("href")).toString();
            } else if (name == QStringLiteral("thumbnail") && image.isEmpty()) {
                image = xml.attributes().value(QStringLiteral("url")).toString();
            }
        } else if (xml.isEndElement() && xml.name() == QStringLiteral("item")) {
            flush();
        }
    }
    return episodes;
}

int ContentClient::parseDurationSeconds(const QString &text)
{
    const QStringList parts = text.trimmed().split(QLatin1Char(':'));
    int seconds = 0;
    for (const QString &part : parts) {
        bool ok = false;
        const int value = part.toInt(&ok);
        if (!ok)
            return 0;
        seconds = seconds * 60 + value;
    }
    return seconds;
}

QVariantList ContentClient::parseArticleBody(const QByteArray &html)
{
    // 详情页把正文放在一串 <p> 里。抽取每个段落、去标签/实体，丢掉图注
    // （以 © 开头或纯图片说明）、导航/订阅/登录之类的站点样板与过短片段。
    QVariantList paragraphs;
    static const QRegularExpression pRe(
        QStringLiteral("<p\\b[^>]*>(.*?)</p\\s*>"),
        QRegularExpression::CaseInsensitiveOption
            | QRegularExpression::DotMatchesEverythingOption);
    const QString text = QString::fromUtf8(html);
    auto it = pRe.globalMatch(text);
    while (it.hasNext()) {
        const QString raw = it.next().captured(1);
        const QString clean = stripHtml(raw);
        if (clean.size() < 40)
            continue;
        // 图注行：© 开头，或图片版权/说明文字，均不是课文中要读的句子。
        if (clean.startsWith(QLatin1Char('\xa9')) || clean.startsWith(QStringLiteral("©")))
            continue;
        static const QRegularExpression captionRe(
            QStringLiteral("^(photo|image|illustration|crédit|credit|©)\\b"),
            QRegularExpression::CaseInsensitiveOption);
        if (captionRe.match(clean).hasMatch())
            continue;
        // 站点样板：franceinfo 的导航块、通知提示、登录/订阅文案、署名行。
        // 页面里法语撇号有 ' 和 ’ 两种写法，正则里都认。
        static const QRegularExpression boilerplateRe(
            QStringLiteral("^(contenu principal|activez les notifications|"
                           "vous pouvez changer d['’]avis|pour sauvegarder cet article|"
                           "recevez l['’]essentiel|article rédigé par|publié le |"
                           "temps de lecture|partager|ce sujet vous intéresse|"
                           "sur le même sujet|à lire aussi|lire la suite|suivez-nous|"
                           "newsletter|abonnez-vous|s['’]abonner|inscrivez-vous)"),
            QRegularExpression::CaseInsensitiveOption);
        if (boilerplateRe.match(clean).hasMatch())
            continue;

        QVariantMap para;
        para.insert(QStringLiteral("fr"), clean);
        para.insert(QStringLiteral("zh"), QString());
        paragraphs.append(para);
    }
    return paragraphs;
}

void ContentClient::setUserFeeds(const QStringList &urls)
{
    if (m_userFeeds == urls)
        return;
    m_userFeeds = urls;
    // 已经启动且是法语：立刻重拉，设置里加一条马上就能在阅读页看到。
    if (m_loaded && m_language == QStringLiteral("fr"))
        refreshReadingRss();
}

void ContentClient::fetchReadingBody(const QString &readingId)
{
    if (readingId.isEmpty() || m_bodyFetches.contains(readingId))
        return;

    for (const QVariant &value : m_unReadings) {
        const QVariantMap item = value.toMap();
        if (item.value(QStringLiteral("id")).toString() != readingId)
            continue;
        if (item.value(QStringLiteral("bodyFetched")).toBool())
            return;   // 全文已抓过，别再抓
        const QString link = item.value(QStringLiteral("link")).toString();
        if (link.isEmpty())
            return;

        m_bodyFetches.insert(readingId);
        HttpClient::instance()->get(link, [this, readingId](const HttpClient::Reply &reply) {
            m_bodyFetches.remove(readingId);
            if (!reply.ok())
                return;   // 抓不到就继续用导语，不打扰用户
            const QVariantList paragraphs = parseArticleBody(reply.body);
            if (paragraphs.size() < 2)
                return;   // 抽不出像样正文，保留 RSS 导语

            for (int i = 0; i < m_unReadings.size(); ++i) {
                QVariantMap row = m_unReadings.at(i).toMap();
                if (row.value(QStringLiteral("id")).toString() != readingId)
                    continue;
                row.insert(QStringLiteral("paragraphs"), paragraphs);
                row.insert(QStringLiteral("bodyFetched"), true);
                row.insert(QStringLiteral("minutes"), qMax(1, paragraphs.size() / 4));
                m_unReadings[i] = row;
                break;
            }
            // 列表里的「N 段」跟着变
            finishReadingMerge(m_unReadings, m_readingGeneration);
            emit readingBodyReady(readingId, paragraphs);
        }, 20000);
        return;
    }
}

void ContentClient::refreshRss(const QVariantMap &config)
{
    const QVariantMap rss = config.value(QStringLiteral("rss")).toMap();
    if (!rss.value(QStringLiteral("enabled"), false).toBool())
        return;
    const QVariantList feeds = rss.value(QStringLiteral("feeds")).toList();
    if (feeds.isEmpty())
        return;

    // Fetch every configured feed concurrently and merge the results once
    // all replies have arrived (or failed silently). shared_ptr 让「全部 feed
    // 的 URL 都为空」这种边界情况也不会漏掉 collector。
    auto remaining = std::make_shared<int>(feeds.size());
    auto collector = std::make_shared<QVariantList>();
    for (const QVariant &feedVar : feeds) {
        const QVariantMap feed = feedVar.toMap();
        const QString url = feed.value(QStringLiteral("url")).toString();
        if (url.isEmpty()) {
            if (--(*remaining) == 0)
                finishRssMerge(*collector);
            continue;
        }
        const QString source = feed.value(QStringLiteral("source"), QStringLiteral("RSS")).toString();
        const int limit = feed.value(QStringLiteral("limit"), 10).toInt();

        // RSS is fetched silently in the background: no loading overlay and
        // no error popup, since bundled articles are always available offline.
        HttpClient::instance()->get(url, [this, source, limit, remaining, collector](const HttpClient::Reply &reply) {
            if (reply.ok())
                (*collector) += parseRss(reply.body, source, limit);
            if (--(*remaining) == 0)
                finishRssMerge(*collector);
        }, 8000);
    }
}

void ContentClient::finishRssMerge(QVariantList fresh)
{
    // 官方 CGTN 新闻已经就位时，RSS 只作为离线兜底，不能把短摘要插到最前面。
    if (fresh.isEmpty() || m_cgtnActive)
        return;
    QVariantList merged;
    QSet<QString> seen;
    for (const QVariant &f : fresh) {
        const QString id = f.toMap().value(QStringLiteral("id")).toString();
        if (!id.isEmpty() && seen.contains(id))
            continue;
        seen.insert(id);
        merged.append(f);
    }
    for (const QVariant &item : m_allArticles) {
        const QString existingId = item.toMap().value(QStringLiteral("id")).toString();
        if (!seen.contains(existingId)) {
            seen.insert(existingId);
            merged.append(item);
        }
    }
    m_allArticles = merged;
    m_articles->setItems(merged);
    emit loaded();
}

void ContentClient::setError(const QString &message)
{
    if (m_lastError == message)
        return;
    m_lastError = message;
    emit lastErrorChanged();
}

void ContentClient::search(const QString &keyword)
{
    const QString kw = keyword.trimmed().toLower();
    if (kw.isEmpty()) {
        m_searchResults->clear();
        return;
    }
    // 搜索覆盖首页和已经取回的全部分类，而不是只看当前选中的栏目。
    QVariantList matches;
    QSet<QString> seen;
    auto consider = [&](const QVariantList &list) {
        for (const QVariant &item : list) {
            const QVariantMap article = item.toMap();
            const QString id = article.value(QStringLiteral("id")).toString();
            if (!id.isEmpty()) {
                if (seen.contains(id))
                    continue;
                seen.insert(id);
            }
            const QString haystack = (article.value(QStringLiteral("title")).toString()
                                      + QStringLiteral(" ")
                                      + article.value(QStringLiteral("summary")).toString()
                                      + QStringLiteral(" ")
                                      + article.value(QStringLiteral("category")).toString()).toLower();
            if (haystack.contains(kw))
                matches.append(article);
        }
    };
    consider(m_allArticles);
    consider(m_homeArticles);
    for (const QVariantList &list : m_categoryArticles)
        consider(list);
    m_searchResults->setItems(matches);
}

QVariantMap ContentClient::articleById(const QString &id) const
{
    for (const QVariant &item : m_allArticles) {
        const QVariantMap article = item.toMap();
        if (article.value(QStringLiteral("id")).toString() == id)
            return article;
    }
    return {};
}

QVariantMap ContentClient::readingById(const QString &id) const
{
    for (int i = 0; i < m_readings->count(); ++i) {
        const QVariantMap item = m_readings->get(i);
        if (item.value(QStringLiteral("id")).toString() == id)
            return item;
    }
    return {};
}

QVariantMap ContentClient::channelById(const QString &id, const QString &kind) const
{
    VariantListModel *model = m_tvChannels;
    if (kind == QStringLiteral("radio"))
        model = m_radioChannels;
    else if (kind == QStringLiteral("video"))
        model = m_videos;
    for (int i = 0; i < model->count(); ++i) {
        const QVariantMap channel = model->get(i);
        if (channel.value(QStringLiteral("id")).toString() == id)
            return channel;
    }
    return {};
}

// ---------------------------------------------------------------------------
// 名著：内置公版书 + 本地导入
// ---------------------------------------------------------------------------

QString ContentClient::booksDir()
{
    // 导入的书存应用私有目录（卸载即清），不进 qrc、不污染安装包
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)
            + QStringLiteral("/books");
    QDir().mkpath(dir);
    return dir;
}

QVariantMap ContentClient::flattenBook(const QVariantMap &book)
{
    // 章节标题作为 h=true 的段落插在正文前，阅读器按标题样式渲染；
    // 这样一本书就是一条普通 reading 条目，进度/朗读/翻译全部复用。
    QVariantList paragraphs;
    int words = 0;
    const QVariantList sections = book.value(QStringLiteral("sections")).toList();
    for (const QVariant &s : sections) {
        const QVariantMap section = s.toMap();
        const QString heading = section.value(QStringLiteral("title")).toString().trimmed();
        if (!heading.isEmpty()) {
            QVariantMap h;
            h.insert(QStringLiteral("fr"), heading);
            h.insert(QStringLiteral("h"), true);
            paragraphs.append(h);
        }
        for (const QVariant &p : section.value(QStringLiteral("paragraphs")).toList()) {
            // 段落既可以是纯字符串，也可以是已持久化译文的 {"fr": ..., "zh": ...} 对象
            QString text;
            QString zh;
            const QVariantMap pmap = p.toMap();
            if (!pmap.isEmpty()) {
                text = pmap.value(QStringLiteral("fr")).toString().trimmed();
                zh = pmap.value(QStringLiteral("zh")).toString();
            } else {
                text = p.toString().trimmed();
            }
            if (text.isEmpty())
                continue;
            QVariantMap para;
            para.insert(QStringLiteral("fr"), text);
            // 已保存过的本地译文：带出来，阅读器据此跳过在线重翻
            if (!zh.isEmpty())
                para.insert(QStringLiteral("zh"), zh);
            paragraphs.append(para);
            words += text.count(QLatin1Char(' ')) + 1;
        }
    }
    if (paragraphs.isEmpty())
        return {};

    QVariantMap item;
    item.insert(QStringLiteral("id"), book.value(QStringLiteral("id")));
    item.insert(QStringLiteral("title"), book.value(QStringLiteral("title")));
    item.insert(QStringLiteral("subtitle"), book.value(QStringLiteral("subtitle")));
    item.insert(QStringLiteral("summary"), book.value(QStringLiteral("summary")));
    item.insert(QStringLiteral("author"), book.value(QStringLiteral("author")));
    item.insert(QStringLiteral("level"), book.value(QStringLiteral("level"),
                                                    QStringLiteral("B2")));
    item.insert(QStringLiteral("category"), book.value(QStringLiteral("category"),
                                                       QStringLiteral("名著")));
    item.insert(QStringLiteral("source"), book.value(QStringLiteral("source"),
                                                     QStringLiteral("名著")));
    item.insert(QStringLiteral("minutes"), qMax(1, words / 140));
    item.insert(QStringLiteral("paragraphs"), paragraphs);
    item.insert(QStringLiteral("vocab"), QVariantList());
    // 名著没有随包中文：打开后按段请求翻译（阅读器只翻可见段落，翻完缓存回填）
    item.insert(QStringLiteral("remote"), true);
    item.insert(QStringLiteral("book"), true);
    item.insert(QStringLiteral("imported"), book.value(QStringLiteral("imported"), false));
    return item;
}

QVariantList ContentClient::bookReadings() const
{
    QVariantList result;
    // 公版名著库按语种分包：books_fr.json / books_en.json（由 build-windows/books 生成）
    static const QHash<QString, QString> kLibs {
        { QStringLiteral("fr"), QStringLiteral(":/data/books_fr.json") },
        { QStringLiteral("en"), QStringLiteral(":/data/books_en.json") },
    };
    const QString qrc = kLibs.value(m_language);
    if (qrc.isEmpty())
        return result;
    QFile file(qrc);
    if (!file.open(QIODevice::ReadOnly))
        return result;
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
    const QVariantList books = doc.object().toVariantMap()
                                       .value(QStringLiteral("books")).toList();
    for (const QVariant &b : books) {
        const QVariantMap item = flattenBook(b.toMap());
        if (!item.isEmpty())
            result.append(item);
    }
    qInfo() << "[books]" << m_language << "内置名著" << result.size() << "本";
    return result;
}

QVariantList ContentClient::importedReadings() const
{
    QVariantList result;
    QDir dir(booksDir());
    const QStringList files = dir.entryList({ QStringLiteral("*.json") }, QDir::Files);
    for (const QString &name : files) {
        QFile file(dir.filePath(name));
        if (!file.open(QIODevice::ReadOnly))
            continue;
        const QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
        const QVariantMap book = doc.object().toVariantMap();
        QVariantMap normalized = book;
        normalized.insert(QStringLiteral("imported"), true);
        const QVariantMap item = flattenBook(normalized);
        if (!item.isEmpty())
            result.append(item);
    }
    return result;
}

QVariantMap ContentClient::importBook(const QString &filePath)
{
    QString path = filePath;
    // Android SAF 给的是 content:// 时 QFile 打不开，这里只接受已落盘的文件
    if (path.startsWith(QStringLiteral("file://")))
        path = QUrl(path).toLocalFile();

    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        setError(QStringLiteral("打不开这个文件，换个位置再试"));
        return {};
    }
    const QByteArray raw = file.readAll();
    file.close();
    if (raw.isEmpty()) {
        setError(QStringLiteral("文件是空的"));
        return {};
    }

    // 编码：优先 UTF-8（吃 BOM），非法 UTF-8 按 Windows-1252 解（法语 txt 常见）
    QString text = QString::fromUtf8(raw);
    if (text.contains(QChar::ReplacementCharacter)) {
        QStringDecoder decoder("Windows-1252");
        text = decoder(raw);
    }
    if (text.startsWith(QChar(0xFEFF)))
        text.remove(0, 1);

    return storeBook(text, QFileInfo(path).completeBaseName().trimmed(), QString(),
                     QString(), QStringLiteral("本地导入"),
                     QStringLiteral("导入的文本，按段落对照、可朗读与翻译。"), true);
}

QVariantMap ContentClient::storeBook(const QString &rawText, const QString &fallbackTitle,
                                    const QString &explicitId, const QString &author,
                                    const QString &source, const QString &summary,
                                    bool guessTitle)
{
    QString text = rawText;
    text.replace(QStringLiteral("\r\n"), QStringLiteral("\n"));
    text.replace(QLatin1Char('\r'), QLatin1Char('\n'));
    // Gutenberg 用 _斜体_ 标注；正文里没有真正的下划线，直接去掉标记
    text.remove(QLatin1Char('_'));

    // Gutenberg 头尾样板：有 *** START/END OF 就只取中间正文
    const int startMark = text.indexOf(QRegularExpression(
            QStringLiteral("\\*\\*\\*\\s*START OF")));
    if (startMark >= 0) {
        const int lineEnd = text.indexOf(QLatin1Char('\n'), startMark);
        if (lineEnd > 0)
            text = text.mid(lineEnd + 1);
    }
    const int endMark = text.indexOf(QRegularExpression(
            QStringLiteral("\\*\\*\\*\\s*END OF")));
    if (endMark > 0)
        text = text.left(endMark);

    // 按空行切段；同一段内的软换行并成空格（电子书常见硬换行）
    static const QRegularExpression headingRe(QStringLiteral(
            "^(CHAPITRE|Chapitre|PARTIE|Partie|LIVRE|Livre|ACTE|Acte|PROLOGUE|"
            "ÉPILOGUE|EPILOGUE|PRÉFACE|PREFACE|DÉDICACE|DEDICACE|"
            "CHAPTER|Chapter|PART|Part|BOOK|Book|ADVENTURE|Adventure|"
            "STAVE|Stave|EPILOGUE|Epilogue|PROLOGUE|Prologue|SONG|Song)\\b"));

    QVariantList sections;
    QStringList current;
    QString currentTitle;
    auto flushSection = [&]() {
        if (current.isEmpty())
            return;
        QVariantMap section;
        section.insert(QStringLiteral("title"), currentTitle);
        QVariantList paras;
        for (const QString &p : current)
            paras.append(p);
        section.insert(QStringLiteral("paragraphs"), paras);
        sections.append(section);
        current.clear();
    };

    const QStringList lines = text.split(QLatin1Char('\n'));
    QString buffer;
    // 出版方/来源样板、"目录"这类块首，一律不当正文
    static const QRegularExpression junkRe(
            QStringLiteral("^(produced by|ebooks? libres|ce texte est|this ebook|"
                           "updated editions|table des mati|table of contents|"
                           "contents$|sommaire|index$|end of (the )?(project )?gutenberg|"
                           "\\*\\*\\*|fin\\.?$|the end\\.?$)"),
            QRegularExpression::CaseInsensitiveOption);
    // 目录行：一段里出现两次以上「CHAPITRE/CHAPTER」基本就是目录
    static const QRegularExpression tocRe(
            QStringLiteral("\\b(CHAPITRE|CHAPTER|PARTIE|PART|LIVRE|BOOK)\\b"),
            QRegularExpression::CaseInsensitiveOption);
    auto flushParagraph = [&]() {
        const QString p = buffer.simplified().trimmed();
        buffer.clear();
        if (p.isEmpty())
            return;
        if (QRegularExpression(QStringLiteral("^\\d{1,4}$")).match(p).hasMatch())
            return; // 页码
        if (junkRe.match(p).hasMatch())
            return;
        if (p.length() > 40 && tocRe.match(p).hasMatch()) {
            auto it = tocRe.globalMatch(p);
            int hits = 0;
            while (it.hasNext()) {
                it.next();
                if (++hits >= 2)
                    return;   // 目录
            }
        }
        // 章节标题：命中关键字且整行不长（正文句不会这么短又这么开头）
        if (p.length() <= 80 && headingRe.match(p).hasMatch()) {
            flushSection();
            currentTitle = p;
            return;
        }
        current.append(p);
    };
    for (const QString &line : lines) {
        if (line.trimmed().isEmpty())
            flushParagraph();
        else
            buffer += (buffer.isEmpty() ? QString() : QStringLiteral(" ")) + line.trimmed();
    }
    flushParagraph();
    flushSection();
    if (sections.isEmpty()) {
        setError(QStringLiteral("没有找到可阅读的正文"));
        return {};
    }

    QString title = fallbackTitle.trimmed();
    // 首段若像书名（短、无句末标点、只有几词），就用它当书名并从正文里摘掉，
    // 比拿文件名「test_book」当书名像样；真正的正文句子（带 . ! ?）不会误判。
    if (guessTitle) {
        QVariantMap first = sections.first().toMap();
        QVariantList paras = first.value(QStringLiteral("paragraphs")).toList();
        if (first.value(QStringLiteral("title")).toString().isEmpty() && !paras.isEmpty()) {
            const QString head = paras.first().toString().trimmed();
            const bool looksLikeTitle = head.length() <= 60 && head.count(QLatin1Char(' ')) <= 10
                    && !head.contains(QLatin1Char('.')) && !head.contains(QLatin1Char('!'))
                    && !head.contains(QLatin1Char('?'));
            if (looksLikeTitle) {
                title = head;
                paras.removeFirst();
                first.insert(QStringLiteral("paragraphs"), paras);
                sections[0] = first;
            }
        }
    }
    if (title.isEmpty())
        title = QStringLiteral("导入的书");

    const QString id = explicitId.isEmpty()
            ? QStringLiteral("book-import-")
              + QString::fromLatin1(QCryptographicHash::hash(
                        (title + QString::number(text.size())).toUtf8(),
                        QCryptographicHash::Sha1).toHex().left(10))
            : explicitId;

    int paraCount = 0;
    for (const QVariant &s : sections)
        paraCount += s.toMap().value(QStringLiteral("paragraphs")).toList().size();

    QVariantMap book;
    book.insert(QStringLiteral("id"), id);
    book.insert(QStringLiteral("title"), title);
    book.insert(QStringLiteral("subtitle"),
                QStringLiteral("%1 · %2 段").arg(source).arg(paraCount));
    book.insert(QStringLiteral("author"), author);
    book.insert(QStringLiteral("category"), QStringLiteral("名著"));
    book.insert(QStringLiteral("level"), QStringLiteral("B2"));
    book.insert(QStringLiteral("source"), source);
    book.insert(QStringLiteral("summary"), summary);
    book.insert(QStringLiteral("sections"), sections);
    book.insert(QStringLiteral("imported"), true);

    QFile out(QDir(booksDir()).filePath(id + QStringLiteral(".json")));
    if (!out.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        setError(QStringLiteral("保存失败，检查存储空间"));
        return {};
    }
    out.write(QJsonDocument::fromVariant(book).toJson(QJsonDocument::Indented));
    out.close();

    // 立即进列表：books 排在短文之后、在线新闻之前
    const QVariantMap item = flattenBook(book);
    if (item.isEmpty()) {
        setError(QStringLiteral("没有找到可阅读的正文"));
        return {};
    }
    m_bookReadings.prepend(item);
    m_bundledReadings.prepend(item);
    finishReadingMerge(m_unReadings, m_readingGeneration);
    return item;
}

bool ContentClient::saveTranslation(const QString &id, const QString &source,
                                   const QString &translation)
{
    if (id.isEmpty() || source.trimmed().isEmpty() || translation.isEmpty())
        return false;

    const QString needle = source.trimmed();

    // 把 source 匹配的段落 zh 设为 translation（含重复段落全部写回）；返回是否发生变更。
    auto patchParagraphs = [&](QVariantList &paras) -> bool {
        bool changed = false;
        for (int j = 0; j < paras.size(); ++j) {
            QVariantMap pm = paras.at(j).toMap();
            if (pm.value(QStringLiteral("fr")).toString().trimmed() != needle)
                continue;
            if (pm.value(QStringLiteral("zh")).toString() == translation)
                continue;                     // 已存过同样译文
            pm.insert(QStringLiteral("zh"), translation);
            paras[j] = pm;
            changed = true;
        }
        return changed;
    };

    bool persisted = false;

    // ---- 1) 落盘：写回 booksDir()/<id>.json ----
    const QString filePath = QDir(booksDir()).filePath(id + QStringLiteral(".json"));
    QFile file(filePath);
    if (file.open(QIODevice::ReadOnly)) {
        QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
        file.close();
        if (doc.isObject()) {
            QJsonObject root = doc.object();
            QJsonArray sections = root.value(QStringLiteral("sections")).toArray();
            bool found = false;
            bool modified = false;
            for (int s = 0; s < sections.size(); ++s) {
                QJsonObject section = sections.at(s).toObject();
                QJsonArray paras = section.value(QStringLiteral("paragraphs")).toArray();
                bool sectionModified = false;
                for (int p = 0; p < paras.size(); ++p) {
                    const QJsonValue pv = paras.at(p);
                    QString text;
                    QJsonObject pobj;
                    if (pv.isString()) {
                        text = pv.toString();
                    } else if (pv.isObject()) {
                        pobj = pv.toObject();
                        text = pobj.value(QStringLiteral("fr")).toString();
                    } else {
                        continue;
                    }
                    if (text.trimmed() != needle)
                        continue;
                    found = true;
                    if (pobj.value(QStringLiteral("zh")).toString() == translation)
                        continue;             // 已存过同样译文
                    if (pv.isString()) {
                        QJsonObject np;
                        np.insert(QStringLiteral("fr"), text);
                        np.insert(QStringLiteral("zh"), translation);
                        paras.replace(p, np);
                    } else {
                        pobj.insert(QStringLiteral("zh"), translation);
                        paras.replace(p, pobj);
                    }
                    sectionModified = true;
                    modified = true;
                }
                if (sectionModified) {
                    section.insert(QStringLiteral("paragraphs"), paras);
                    sections.replace(s, section);
                }
            }
            if (found) {
                persisted = true;
                if (modified && file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
                    root.insert(QStringLiteral("sections"), sections);
                    file.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
                    file.close();
                }
            }
        }
    }

    // 只有落盘成功才同步内存，避免内置只读书“内存有译文、重启丢失”。
    if (!persisted)
        return false;

    // ---- 2) 同步内存：m_bookReadings / m_bundledReadings ----
    auto patchList = [&](QVariantList &list) {
        for (int i = 0; i < list.size(); ++i) {
            QVariantMap item = list.at(i).toMap();
            if (item.value(QStringLiteral("id")).toString() != id)
                continue;
            QVariantList paras = item.value(QStringLiteral("paragraphs")).toList();
            if (patchParagraphs(paras)) {
                item.insert(QStringLiteral("paragraphs"), paras);
                list[i] = item;
            }
            break;
        }
    };
    patchList(m_bookReadings);
    patchList(m_bundledReadings);

    // ---- 3) 同步当前正在显示的 m_readings ----
    const int row = m_readings->indexOf(QStringLiteral("id"), id);
    if (row >= 0) {
        QVariantMap item = m_readings->get(row);
        QVariantList paras = item.value(QStringLiteral("paragraphs")).toList();
        if (patchParagraphs(paras)) {
            QVariantMap patch;
            patch.insert(QStringLiteral("paragraphs"), paras);
            m_readings->updateItem(row, patch);
        }
    }

    return true;
}

bool ContentClient::hasBook(const QString &id) const
{
    for (const QVariant &v : m_bundledReadings) {
        if (v.toMap().value(QStringLiteral("id")).toString() == id)
            return true;
    }
    return false;
}

// ---------------------------------------------------------------- 在线书库

void ContentClient::ensureCatalog() const
{
    if (m_catalogLoaded)
        return;
    m_catalogLoaded = true;
    QFile file(QStringLiteral(":/data/catalog.z"));
    if (!file.open(QIODevice::ReadOnly))
        return;
    const QByteArray raw = qUncompress(file.readAll());
    if (raw.isEmpty())
        return;
    // 2.9 万行只需要一次性拆分，不做正则
    const QList<QByteArray> lines = raw.split('\n');
    m_catalog.reserve(lines.size());
    for (const QByteArray &line : lines) {
        const QList<QByteArray> cols = line.split('\t');
        if (cols.size() < 4)
            continue;
        CatalogEntry e;
        e.lang = QString::fromUtf8(cols[0]);
        e.gid = QString::fromUtf8(cols[1]);
        e.title = QString::fromUtf8(cols[2]);
        e.author = QString::fromUtf8(cols[3]);
        e.haystack = (e.title + QLatin1Char(' ') + e.author).toCaseFolded();
        m_catalog.append(e);
    }
}

void ContentClient::searchBooks(const QString &keyword)
{
    ensureCatalog();
    const QString query = keyword.trimmed();
    QVariantList out;
    if (!query.isEmpty() && !m_catalog.isEmpty()) {
        const QString needle = query.toCaseFolded();
        // 多个关键词都要命中（"verne tour" 这类）
        const QStringList tokens = needle.split(QLatin1Char(' '), Qt::SkipEmptyParts);
        QList<QPair<int, const CatalogEntry *>> hits;
        for (const CatalogEntry &e : m_catalog) {
            if (e.lang != m_language)
                continue;   // 目录里只有 fr / en
            int score = 0;
            for (const QString &t : tokens) {
                if (e.title.toCaseFolded().startsWith(t))
                    score += 6;
                else if (e.haystack.contains(t))
                    score += 2;
                else {
                    score = 0;
                    break;
                }
            }
            if (score > 0)
                hits.append({ score, &e });
        }
        std::stable_sort(hits.begin(), hits.end(),
                         [](const QPair<int, const CatalogEntry *> &a,
                            const QPair<int, const CatalogEntry *> &b) {
                             return a.first > b.first;
                         });
        const int limit = qMin(hits.size(), 60);
        for (int i = 0; i < limit; ++i) {
            const CatalogEntry *e = hits.at(i).second;
            const QString id = QStringLiteral("book-import-pg") + e->gid;
            QVariantMap item;
            item.insert(QStringLiteral("id"), id);
            item.insert(QStringLiteral("gid"), e->gid);
            item.insert(QStringLiteral("title"), e->title);
            item.insert(QStringLiteral("author"), e->author);
            item.insert(QStringLiteral("source"), QStringLiteral("Project Gutenberg #%1").arg(e->gid));
            item.insert(QStringLiteral("downloaded"), hasBook(id));
            out.append(item);
        }
    }
    m_bookResults->setItems(out);
}

void ContentClient::downloadBook(const QString &gid, const QString &title,
                                 const QString &author)
{
    if (m_downloadingId == QStringLiteral("book-import-pg") + gid)
        return; // 同一本正在下
    const QString id = QStringLiteral("book-import-pg") + gid;
    if (hasBook(id)) {
        emit bookReady(id);
        return;
    }
    m_downloadingId = id;
    m_downloadingTitle = title;
    emit downloadingBookChanged();

    // Gutenberg 镜像：主站 www.gutenberg.org 在部分网络不可达，pglaf 镜像稳定
    const QString url = QStringLiteral("https://gutenberg.pglaf.org/cache/epub/%1/pg%1.txt")
                                .arg(gid);
    HttpClient::instance()->get(url, [this, id, title, author, gid](const HttpClient::Reply &r) {
        m_downloadingId.clear();
        m_downloadingTitle.clear();
        emit downloadingBookChanged();
        if (!r.ok() || r.body.size() < 200) {
            setError(QStringLiteral("下载失败，检查网络后重试"));
            emit bookReady(QString());
            return;
        }
        QString text = QString::fromUtf8(r.body);
        if (text.contains(QChar::ReplacementCharacter)) {
            QStringDecoder decoder("Windows-1252");
            text = decoder(r.body);
        }
        const QVariantMap item = storeBook(
                text, title, id, author,
                QStringLiteral("Gutenberg #%1").arg(gid),
                QStringLiteral("从在线书库下载的公版名著，按段落对照、可朗读与翻译。"),
                false);
        if (item.isEmpty()) {
            emit bookReady(QString());
            return;
        }
        // 结果列表里的「已下载」状态要跟着变
        const int row = m_bookResults->indexOf(QStringLiteral("id"), id);
        if (row >= 0) {
            QVariantMap patch;
            patch.insert(QStringLiteral("downloaded"), true);
            m_bookResults->updateItem(row, patch);
        }
        emit bookReady(id);
    }, 30000);
}

bool ContentClient::removeImportedBook(const QString &id)
{
    if (!id.startsWith(QStringLiteral("book-import-")))
        return false;
    QFile::remove(QDir(booksDir()).filePath(id + QStringLiteral(".json")));
    m_bookReadings = importedReadings() + bookReadings();
    m_bundledReadings.clear();
    m_bundledReadings = bundledReadings() + m_bookReadings;
    finishReadingMerge(m_unReadings, m_readingGeneration);
    return true;
}


// ---------------------------------------------------------------------------
// CGTN 官方站点接口
//
// app-api.cgtn.com 需要 App 签名，未公开；但官网（Nuxt 站点）自己用的
// 38apicdn cardgroups 接口可以直接 POST {id: 站点/文章 URL} 拿到首页栏目、
// 分类列表和文章全文。比 RSS 的 280 字摘要长得多，也正好和官方 App 的
// Accueil / Chine / Monde / Économie 栏目一致。
// ---------------------------------------------------------------------------

QString ContentClient::cgtnLocaleBase(const QString &language)
{
    if (language == QStringLiteral("fr"))
        return QStringLiteral("https://francais.cgtn.com");
    if (language == QStringLiteral("es"))
        return QStringLiteral("https://espanol.cgtn.com");
    if (language == QStringLiteral("ar"))
        return QStringLiteral("https://arabic.cgtn.com");
    if (language == QStringLiteral("ru"))
        return QStringLiteral("https://russian.cgtn.com");
    // 英文站是另一套老架构，没有 cardgroups 布局，继续走 RSS。
    return {};
}

QString ContentClient::cgtnTime(const QString &raw)
{
    const QString value = raw.trimmed();
    bool ok = false;
    const qint64 ms = value.toLongLong(&ok);
    if (ok && ms > 0)
        return QDateTime::fromMSecsSinceEpoch(ms).toString(Qt::ISODate);
    return value;
}

QStringList ContentClient::categoryNames() const
{
    QStringList names;
    names.reserve(m_categories.size());
    for (const QVariant &entry : m_categories)
        names.append(entry.toMap().value(QStringLiteral("name")).toString());
    return names;
}

void ContentClient::fetchCgtnCards(const QString &id,
                                   const std::function<void(const QJsonObject &)> &done)
{
    QJsonObject payload;
    payload.insert(QStringLiteral("id"), id);
    const QByteArray body = QJsonDocument(payload).toJson(QJsonDocument::Compact);
    const QList<QPair<QByteArray, QByteArray>> headers{
        { QByteArrayLiteral("Content-Type"), QByteArrayLiteral("application/json") }
    };
    HttpClient::instance()->request(
        QStringLiteral("POST"),
        QStringLiteral("https://38apicdn.cgtn.com/pcmobileinf/rest/layout/cardgroups"),
        body, headers,
        [done](const HttpClient::Reply &reply) {
            if (reply.ok() && reply.json.contains(QStringLiteral("result"))) {
                done(reply.json.value(QStringLiteral("result")).toObject());
            } else if (reply.ok()) {
                // 接口对不存在的栏目返回 {succeed,errorCode:404}，没有 result。
                // 用一个标记和网络失败区分开，避免把临时断网当成空栏目删掉。
                QJsonObject missing;
                missing.insert(QStringLiteral("__missing"), true);
                done(missing);
            } else {
                done(QJsonObject());
            }
        },
        12000);
}

QVariantList ContentClient::parseCgtnCards(const QJsonObject &result, int limit,
                                           const QString &fallbackCategory)
{
    QVariantList articles;
    QSet<QString> seen;
    const QJsonArray modules = result.value(QStringLiteral("modules")).toArray();
    for (const QJsonValue &moduleValue : modules) {
        const QJsonObject module = moduleValue.toObject();
        const QString templateId = module.value(QStringLiteral("templateId")).toString();
        if (templateId == QStringLiteral("cgtnTop") || templateId == QStringLiteral("cgtnBottom"))
            continue;
        const QJsonArray groups = module.value(QStringLiteral("cardgroups")).toArray();
        for (const QJsonValue &groupValue : groups) {
            const QJsonObject group =
                groupValue.toObject().value(QStringLiteral("cardgroup")).toObject();
            const QJsonArray cards = group.value(QStringLiteral("cards")).toArray();
            for (const QJsonValue &cardValue : cards) {
                if (articles.size() >= limit)
                    return articles;
                const QJsonObject card =
                    cardValue.toObject().value(QStringLiteral("card")).toObject();
                const QString link = card.value(QStringLiteral("link")).toString().trimmed();
                const QString title = stripHtml(card.value(QStringLiteral("title")).toString());
                const QString date = card.value(QStringLiteral("date")).toString().trimmed();
                if (link.isEmpty() || title.isEmpty() || date.isEmpty())
                    continue;
                // 视频卡片没有可精读的正文，留给「观看」页。
                if (card.value(QStringLiteral("isPlay")).toString() == QStringLiteral("1"))
                    continue;
                const QUrl url(link);
                if (!url.isValid() || url.host().isEmpty())
                    continue;
                const QString path = url.path();
                if (path == QStringLiteral("/live") || path == QStringLiteral("/channel")
                    || url.host().startsWith(QStringLiteral("radio.")))
                    continue;
                if (seen.contains(link))
                    continue;
                seen.insert(link);

                const QString body =
                    stripHtml(card.value(QStringLiteral("content")).toString());
                const QString brief =
                    stripHtml(card.value(QStringLiteral("brief")).toString());
                const QString plain = body.isEmpty() ? brief : body;
                QString category =
                    stripHtml(card.value(QStringLiteral("articleType")).toString());
                if (category.isEmpty())
                    category = fallbackCategory;
                const QJsonObject photo = card.value(QStringLiteral("photo")).toObject();
                QString image = photo.value(QStringLiteral("thurm")).toString();
                if (image.isEmpty())
                    image = card.value(QStringLiteral("headImg")).toString();
                if (image.isEmpty())
                    image = photo.value(QStringLiteral("large")).toString();

                QString source = card.value(QStringLiteral("source")).toString();
                if (source.isEmpty())
                    source = QStringLiteral("CGTN");

                QVariantMap article;
                article.insert(QStringLiteral("id"), link);
                article.insert(QStringLiteral("title"), title);
                article.insert(QStringLiteral("summary"), plain.left(600));
                article.insert(QStringLiteral("content"), body);
                article.insert(QStringLiteral("category"), category);
                article.insert(QStringLiteral("time"), cgtnTime(date));
                article.insert(QStringLiteral("source"), source);
                article.insert(QStringLiteral("image"), image);
                article.insert(QStringLiteral("link"), link);
                article.insert(QStringLiteral("remote"), true);
                article.insert(QStringLiteral("sentences"), splitSentences(plain));
                article.insert(QStringLiteral("translations"), QStringList());
                articles.append(article);
            }
        }
    }
    return articles;
}

void ContentClient::refreshCgtn()
{
    // 即使该语种没有 CGTN 站点（英语），也要递增代号并清空队列，
    // 让上一语种尚未返回的请求作废，不能把旧语言的文章插进新列表。
    const int generation = ++m_cgtnGeneration;
    m_prefetchQueue.clear();
    m_prefetching = false;
    const QString base = cgtnLocaleBase(m_language);
    if (base.isEmpty())
        return;
    fetchCgtnCards(base, [this, base, generation](const QJsonObject &result) {
        if (generation != m_cgtnGeneration || result.isEmpty())
            return;

        const QUrl baseUrl(base);
        QVariantList categories;
        const QJsonArray modules = result.value(QStringLiteral("modules")).toArray();

        // 官方导航在 cgtnTop 的第一组里。逐张过滤（俄语组里混着 /live），
        // 而不是要求整组都合法，否则会漏掉整个导航。
        for (const QJsonValue &moduleValue : modules) {
            const QJsonObject module = moduleValue.toObject();
            if (module.value(QStringLiteral("templateId")).toString() != QStringLiteral("cgtnTop"))
                continue;
            const QJsonArray groups = module.value(QStringLiteral("cardgroups")).toArray();
            for (const QJsonValue &groupValue : groups) {
                const QJsonArray cards = groupValue.toObject()
                                             .value(QStringLiteral("cardgroup")).toObject()
                                             .value(QStringLiteral("cards")).toArray();
                if (cards.size() < 3)
                    continue;
                QVariantList groupCategories;
                QSet<QString> groupNames;
                for (const QJsonValue &cardValue : cards) {
                    const QJsonObject card =
                        cardValue.toObject().value(QStringLiteral("card")).toObject();
                    const QString name =
                        stripHtml(card.value(QStringLiteral("title")).toString());
                    const QString link =
                        card.value(QStringLiteral("link")).toString().trimmed();
                    const QUrl url(link);
                    if (name.isEmpty() || !url.isValid() || url.host() != baseUrl.host()
                        || url.path() == QStringLiteral("/live")
                        || url.path() == QStringLiteral("/channel")
                        || !card.value(QStringLiteral("date")).toString().isEmpty())
                        continue;
                    if (groupNames.contains(name))
                        continue;
                    groupNames.insert(name);
                    QVariantMap entry;
                    entry.insert(QStringLiteral("name"), name);
                    entry.insert(QStringLiteral("link"), link);
                    groupCategories.append(entry);
                }
                if (groupCategories.size() >= 2) {
                    categories = groupCategories;
                    break;
                }
            }
            if (!categories.isEmpty())
                break;
        }

        // 兜底：有些语种的导航不在 cgtnTop，找第一组全站内、无日期的链接。
        if (categories.isEmpty()) {
            for (const QJsonValue &moduleValue : modules) {
                const QJsonArray groups =
                    moduleValue.toObject().value(QStringLiteral("cardgroups")).toArray();
                for (const QJsonValue &groupValue : groups) {
                    const QJsonArray cards = groupValue.toObject()
                                                 .value(QStringLiteral("cardgroup")).toObject()
                                                 .value(QStringLiteral("cards")).toArray();
                    if (cards.size() < 3)
                        continue;
                    QVariantList groupCategories;
                    QSet<QString> groupNames;
                    bool valid = true;
                    for (const QJsonValue &cardValue : cards) {
                        const QJsonObject card =
                            cardValue.toObject().value(QStringLiteral("card")).toObject();
                        const QString name =
                            stripHtml(card.value(QStringLiteral("title")).toString());
                        const QString link =
                            card.value(QStringLiteral("link")).toString().trimmed();
                        const QUrl url(link);
                        if (name.isEmpty() || !url.isValid() || url.host() != baseUrl.host()
                            || url.path() == QStringLiteral("/live")
                            || url.path() == QStringLiteral("/channel")
                            || !card.value(QStringLiteral("date")).toString().isEmpty()) {
                            valid = false;
                            break;
                        }
                        if (groupNames.contains(name))
                            continue;
                        groupNames.insert(name);
                        QVariantMap entry;
                        entry.insert(QStringLiteral("name"), name);
                        entry.insert(QStringLiteral("link"), link);
                        groupCategories.append(entry);
                    }
                    if (valid && !groupCategories.isEmpty()) {
                        categories = groupCategories;
                        break;
                    }
                }
                if (!categories.isEmpty())
                    break;
            }
        }

        m_categories = categories;
        m_categoryLinks.clear();
        for (const QVariant &entry : categories) {
            const QVariantMap map = entry.toMap();
            m_categoryLinks.insert(map.value(QStringLiteral("name")).toString(),
                                   map.value(QStringLiteral("link")).toString());
        }
        if (!categories.isEmpty())
            m_category = categories.first().toMap().value(QStringLiteral("name")).toString();
        emit categoriesChanged();
        emit categoryChanged();

        const QVariantList home = parseCgtnCards(result, 80);
        m_homeArticles = home;
        m_categoryArticles.clear();
        if (!home.isEmpty()) {
            m_cgtnActive = true;
            m_allArticles = home;
            m_articles->setItems(home);
            emit loaded();
        }

        // 分类内容按顺序后台预取：一次只发一个请求，避免十几个并发 TLS
        // 连接把用户真正点开的文章详情挤掉。点标签时若还没轮到，选中状态先切换，
        // 数据回来后再刷新列表。
        for (int i = 1; i < categories.size(); ++i) {
            const QVariantMap entry = categories.at(i).toMap();
            prefetchCgtnCategory(entry.value(QStringLiteral("name")).toString(),
                                 entry.value(QStringLiteral("link")).toString());
        }
    });
}

void ContentClient::prefetchCgtnCategory(const QString &name, const QString &link, bool prioritize)
{
    if (name.isEmpty() || link.isEmpty() || !m_categoryLinks.contains(name))
        return;
    for (int i = 0; i < m_prefetchQueue.size(); ++i) {
        if (m_prefetchQueue.at(i).first != name)
            continue;
        if (prioritize && i > 0)
            m_prefetchQueue.move(i, 0);
        prefetchNextCategory();
        return;
    }
    if (prioritize)
        m_prefetchQueue.prepend({ name, link });
    else
        m_prefetchQueue.append({ name, link });
    prefetchNextCategory();
}

void ContentClient::prefetchNextCategory()
{
    if (m_prefetching)
        return;
    while (!m_prefetchQueue.isEmpty()) {
        const QPair<QString, QString> entry = m_prefetchQueue.takeFirst();
        const QString name = entry.first;
        if (!m_categoryLinks.contains(name))
            continue;
        m_prefetching = true;
        const int generation = m_cgtnGeneration;
        fetchCgtnCards(entry.second, [this, name, generation](const QJsonObject &result) {
            if (generation != m_cgtnGeneration)
                return;
            m_prefetching = false;
            if (result.isEmpty()) {
                // 网络问题：保留标签，下次进入或点按时再试。
                prefetchNextCategory();
                return;
            }
            const QVariantList items = parseCgtnCards(result, 40, name);
            if (result.contains(QStringLiteral("__missing")) || items.isEmpty())
                removeCgtnCategory(name);
            else {
                m_categoryArticles.insert(name, items);
                if (m_category == name) {
                    m_allArticles = items;
                    m_articles->setItems(items);
                    emit loaded();
                }
            }
            prefetchNextCategory();
        });
        return;
    }
}

void ContentClient::removeCgtnCategory(const QString &name)
{
    // Tourisme / Programmes 这类页面可能没有新闻卡片，直接隐藏标签，
    // 免得用户点进去只看到一片空白。
    for (int i = 0; i < m_categories.size(); ++i) {
        if (m_categories.at(i).toMap().value(QStringLiteral("name")).toString() == name) {
            m_categories.removeAt(i);
            break;
        }
    }
    m_categoryLinks.remove(name);
    m_categoryArticles.remove(name);
    if (m_category == name) {
        m_category = m_categories.isEmpty()
            ? QString()
            : m_categories.first().toMap().value(QStringLiteral("name")).toString();
        emit categoryChanged();
        if (!m_homeArticles.isEmpty()) {
            m_allArticles = m_homeArticles;
            m_articles->setItems(m_homeArticles);
            emit loaded();
        }
    }
    emit categoriesChanged();
}

void ContentClient::selectCategory(const QString &name)
{
    if (!m_cgtnActive || name.isEmpty() || name == m_category)
        return;
    if (!m_categoryLinks.contains(name))
        return;

    const bool isHome = !m_categories.isEmpty()
        && m_categories.first().toMap().value(QStringLiteral("name")).toString() == name;
    if (!isHome && !m_categoryArticles.contains(name)) {
        // 预取还没回来：先切高亮，并把该栏目排到队首，数据到达后刷新列表。
        m_category = name;
        emit categoryChanged();
        prefetchCgtnCategory(name, m_categoryLinks.value(name), true);
        return;
    }

    const QVariantList items = isHome ? m_homeArticles : m_categoryArticles.value(name);
    if (items.isEmpty())
        return;
    m_category = name;
    m_allArticles = items;
    m_articles->setItems(items);
    emit categoryChanged();
    emit loaded();
}

void ContentClient::loadArticleDetail(const QVariantMap &article)
{
    const QString id = article.value(QStringLiteral("id")).toString();
    if (id.isEmpty())
        return;
    const int generation = m_cgtnGeneration;
    fetchCgtnCards(id, [this, id, article, generation](const QJsonObject &result) {
        if (generation != m_cgtnGeneration || result.isEmpty())
            return;

        QJsonObject found;
        bool hasBody = false;
        const QJsonArray modules = result.value(QStringLiteral("modules")).toArray();
        for (const QJsonValue &moduleValue : modules) {
            const QJsonObject module = moduleValue.toObject();
            if (!module.value(QStringLiteral("templateId")).toString()
                     .startsWith(QStringLiteral("detail")))
                continue;
            const QJsonArray groups = module.value(QStringLiteral("cardgroups")).toArray();
            for (const QJsonValue &groupValue : groups) {
                const QJsonArray cards = groupValue.toObject()
                                             .value(QStringLiteral("cardgroup")).toObject()
                                             .value(QStringLiteral("cards")).toArray();
                for (const QJsonValue &cardValue : cards) {
                    const QJsonObject card =
                        cardValue.toObject().value(QStringLiteral("card")).toObject();
                    if (!card.value(QStringLiteral("content")).toString().isEmpty()) {
                        found = card;
                        hasBody = true;
                        break;
                    }
                }
                if (hasBody)
                    break;
            }
            if (hasBody)
                break;
        }
        if (!hasBody)
            return;

        const QString body = stripHtml(found.value(QStringLiteral("content")).toString());
        if (body.isEmpty())
            return;

        QVariantMap merged = article;
        merged.insert(QStringLiteral("content"), body);
        merged.insert(QStringLiteral("summary"), body.left(600));
        merged.insert(QStringLiteral("sentences"), splitSentences(body));
        merged.insert(QStringLiteral("translations"), QStringList());

        const QString title = stripHtml(found.value(QStringLiteral("title")).toString());
        if (!title.isEmpty())
            merged.insert(QStringLiteral("title"), title);
        const QString category =
            stripHtml(found.value(QStringLiteral("articleType")).toString());
        if (!category.isEmpty())
            merged.insert(QStringLiteral("category"), category);
        const QJsonObject photo = found.value(QStringLiteral("photo")).toObject();
        QString image = photo.value(QStringLiteral("thurm")).toString();
        if (image.isEmpty())
            image = found.value(QStringLiteral("headImg")).toString();
        if (!image.isEmpty())
            merged.insert(QStringLiteral("image"), image);
        const QString date = found.value(QStringLiteral("date")).toString();
        if (!date.isEmpty())
            merged.insert(QStringLiteral("time"), cgtnTime(date));

        emit articleDetailReady(id, merged);
    });
}
