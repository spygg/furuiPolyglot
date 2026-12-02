#pragma once

#include "variantlistmodel.h"

#include <QObject>
#include <QString>
#include <QVariantList>
#include <QVariantMap>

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

private:
    QVariantList readBundled(const QString &section) const;
    void applySources(const QVariantMap &config);
    void refreshRss(const QVariantMap &config);
    void finishRssMerge(QVariantList fresh);
    static QVariantList parseRss(const QByteArray &data, const QString &source, int limit);
    static QString stripHtml(QString text);
    void setError(const QString &message);

    VariantListModel *m_articles = nullptr;
    VariantListModel *m_readings = nullptr;
    VariantListModel *m_videos = nullptr;
    VariantListModel *m_tvChannels = nullptr;
    VariantListModel *m_radioChannels = nullptr;
    VariantListModel *m_searchResults = nullptr;
    bool m_loading = false;
    QString m_lastError;
    QVariantList m_allArticles;
};
