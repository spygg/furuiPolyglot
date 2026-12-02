#include "contentclient.h"

#include "httpclient.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonValue>
#include <QRegularExpression>
#include <QSet>
#include <QDateTime>
#include <QUrl>
#include <QXmlStreamReader>
#include <memory>

ContentClient::ContentClient(QObject *parent)
    : QObject(parent)
{
    m_articles = new VariantListModel(this);
    m_readings = new VariantListModel(this);
    m_videos = new VariantListModel(this);
    m_tvChannels = new VariantListModel(this);
    m_radioChannels = new VariantListModel(this);
    m_searchResults = new VariantListModel(this);
}

void ContentClient::load()
{
    m_loaded = true;
    m_loading = true;
    emit loadingChanged();
    setError(QString());

    m_allArticles = bundledArticles();
    m_articles->setItems(m_allArticles);
    m_readings->setItems(bundledReadings());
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
    } else {
        refreshRssForLanguage();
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
    m_readings->setItems(bundledReadings());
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
    refreshCgtn();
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
