#include "contentclient.h"

#include "httpclient.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSet>
#include <QDateTime>
#include <QXmlStreamReader>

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
    m_loading = true;
    emit loadingChanged();
    setError(QString());

    m_allArticles = readBundled(QStringLiteral("articles"));
    m_articles->setItems(m_allArticles);
    m_readings->setItems(readBundled(QStringLiteral("readings")));
    m_videos->setItems(readBundled(QStringLiteral("videos")));
    m_tvChannels->setItems(readBundled(QStringLiteral("tvChannels")));
    m_radioChannels->setItems(readBundled(QStringLiteral("radioChannels")));

    QFile file(QStringLiteral(":/data/sources.json"));
    if (file.open(QIODevice::ReadOnly)) {
        const QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
        if (doc.isObject())
            applySources(doc.object().toVariantMap());
    }

    m_loading = false;
    emit loadingChanged();
    emit loaded();
}

QVariantList ContentClient::readBundled(const QString &section) const
{
    QFile file(QStringLiteral(":/data/content.json"));
    if (!file.open(QIODevice::ReadOnly))
        return {};
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
    return doc.object().value(section).toArray().toVariantList();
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
    static const QRegularExpression tagRe(QStringLiteral("<[^>]*>"));
    text.remove(tagRe);
    text.replace(QStringLiteral("&nbsp;"), QStringLiteral(" "));
    text.replace(QStringLiteral("&amp;"), QStringLiteral("&"));
    text.replace(QStringLiteral("&quot;"), QStringLiteral("\""));
    text.replace(QStringLiteral("&#39;"), QStringLiteral("'"));
    text.replace(QStringLiteral("&eacute;"), QStringLiteral("é"));
    text.replace(QStringLiteral("&egrave;"), QStringLiteral("è"));
    return text.trimmed();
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
    // all replies have arrived (or failed silently).
    auto *remaining = new int(feeds.size());
    QVariantList collected;
    auto *collector = new QVariantList();
    for (const QVariant &feedVar : feeds) {
        const QVariantMap feed = feedVar.toMap();
        const QString url = feed.value(QStringLiteral("url")).toString();
        if (url.isEmpty()) {
            if (--(*remaining) == 0)
                delete remaining;
            continue;
        }
        const QString source = feed.value(QStringLiteral("source"), QStringLiteral("RSS")).toString();
        const int limit = feed.value(QStringLiteral("limit"), 10).toInt();

        // RSS is fetched silently in the background: no loading overlay and
        // no error popup, since bundled articles are always available offline.
        HttpClient::instance()->get(url, [this, source, limit, remaining, collector](const HttpClient::Reply &reply) {
            if (reply.ok())
                (*collector) += parseRss(reply.body, source, limit);
            if (--(*remaining) == 0) {
                finishRssMerge(*collector);
                delete remaining;
                delete collector;
            }
        }, 8000);
    }
}

void ContentClient::finishRssMerge(QVariantList fresh)
{
    if (fresh.isEmpty())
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
    QVariantList matches;
    for (const QVariant &item : m_allArticles) {
        const QVariantMap article = item.toMap();
        const QString haystack = (article.value(QStringLiteral("title")).toString()
                                  + QStringLiteral(" ")
                                  + article.value(QStringLiteral("summary")).toString()
                                  + QStringLiteral(" ")
                                  + article.value(QStringLiteral("category")).toString()).toLower();
        if (haystack.contains(kw))
            matches.append(article);
    }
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
