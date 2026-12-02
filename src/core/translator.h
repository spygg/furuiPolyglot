#pragma once

#include "variantlistmodel.h"

#include <QHash>
#include <QObject>
#include <QString>
#include <QVariantMap>

class AppSettings;

// Translation backend for the reading experience.
//
// Words are looked up first in a bundled French/Chinese dictionary (instant,
// offline, includes phonetics and examples).  Unknown words and whole
// sentences go through a pluggable online provider with an in-memory cache.
class Translator : public QObject
{
    Q_OBJECT

public:
    enum Provider { Google = 0, MyMemory = 1, LibreTranslate = 2, Youdao = 3 };
    Q_ENUM(Provider)

    explicit Translator(AppSettings *settings, QObject *parent = nullptr);

    Q_PROPERTY(VariantListModel *vocabulary READ vocabulary CONSTANT)
    VariantListModel *vocabulary() const { return m_vocabulary; }

    // 生词本统计数据（复习队列/掌握度）变化时递增，QML 用它触发重算。
    Q_PROPERTY(int revision READ revision NOTIFY statsChanged)
    int revision() const { return m_revision; }

    // requestId is echoed back so a stale reply can be ignored by QML.
    Q_INVOKABLE void lookupWord(const QString &word, int requestId = 0);
    Q_INVOKABLE void translateSentence(const QString &text, int requestId = 0);

    Q_INVOKABLE bool hasWord(const QString &word) const;
    Q_INVOKABLE void addWord(const QVariantMap &entry);
    Q_INVOKABLE void removeWord(const QString &word);
    Q_INVOKABLE void clearVocabulary();

    // 间隔重复（Leitner 盒子）：rating 0=忘了 1=模糊 2=记得 3=很简单
    Q_INVOKABLE void rateWord(const QString &word, int rating);
    Q_INVOKABLE QVariantList reviewQueue() const;
    Q_INVOKABLE int dueCount() const;
    Q_INVOKABLE int masteredCount() const;
    Q_INVOKABLE bool hasYoudaoCredentials() const;

    // Split a paragraph into sentences for the per-sentence translation view.
    Q_INVOKABLE QStringList splitSentences(const QString &paragraph) const;

signals:
    void wordReady(int requestId, const QString &word, const QVariantMap &result);
    void sentenceReady(int requestId, const QString &source, const QString &translation, bool ok);
    void busyChanged();
    void notification(const QString &message, const QString &kind);
    void statsChanged();

private:
    struct DictEntry {
        QString phonetic;
        QString meaning;
        QString example;
    };

    void loadDictionary();
    void syncVocabulary();
    QString normalizedWord(QString word) const;
    QVariantMap localEntry(const QString &word) const;
    void lookupYoudaoDict(const QString &word, int requestId);

    void onlineTranslate(const QString &text, const QString &key, int requestId,
                         bool isWord, const QString &originalWord);
    void issueOnlineRequest(int provider, const QString &text, const QString &key,
                            int requestId, bool isWord, const QString &originalWord,
                            bool allowFallback);
    void finishTranslation(const QString &key, int requestId, bool isWord,
                           const QString &originalWord, const QString &translation, bool ok,
                           const QString &sourceLabel = QString());
    void bumpRevision();

    AppSettings *m_settings = nullptr;
    VariantListModel *m_vocabulary = nullptr;
    QHash<QString, DictEntry> m_dictionary;
    QHash<QString, QVariantMap> m_wordCache;
    QHash<QString, QString> m_sentenceCache;
    int m_inFlight = 0;
    int m_revision = 0;
    bool m_syncing = false;
};
