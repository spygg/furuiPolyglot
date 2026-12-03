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
    // B站 Index-Translate：免 key、OpenAI 兼容、国内直连，实测译文质量最好，
    // 作为默认源；Google/Libre 在国内被拦截，保留枚举仅为兼容旧设置值。
    enum Provider { Google = 0, MyMemory = 1, LibreTranslate = 2, Youdao = 3, Bilibili = 4 };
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

    // 让 QML 也能弹顶部提示条（signal 只能由 C++ emit，QML 侧只能调方法）
    Q_INVOKABLE void notify(const QString &message, const QString &kind = QStringLiteral("info"))
    {
        emit notification(message, kind);
    }

    // 学习语言（fr/en/es/ar/ru）：换语言要换本地词库、清缓存、换生词表，
    // 否则英语界面里会查出法语释义。
    Q_PROPERTY(QString language READ language NOTIFY languageChanged)
    QString language() const { return m_language; }
    void setLanguage(const QString &code);

    // Split a paragraph into sentences for the per-sentence translation view.
    Q_INVOKABLE QStringList splitSentences(const QString &paragraph) const;

    // 搜索页的词典联想：从当前语种内置词库做前缀/包含匹配（离线、同步）。
    Q_INVOKABLE QVariantList searchDictionary(const QString &query, int limit = 6) const;

signals:
    void wordReady(int requestId, const QString &word, const QVariantMap &result);
    void sentenceReady(int requestId, const QString &source, const QString &translation, bool ok);
    void busyChanged();
    void notification(const QString &message, const QString &kind);
    void statsChanged();
    void languageChanged();

private:
    struct DictEntry {
        QString phonetic;
        QString meaning;
        QString example;
    };

    // 在线翻译并发上限。整篇「全文翻译」会一次排入几十句，不限流会被
    // MyMemory 之类的免费接口限流，结果是一半句子直接失败。
    static constexpr int kMaxInFlight = 3;
    struct PendingTranslation {
        QString text;
        QString key;
        int requestId = 0;
        bool isWord = false;
        QString originalWord;
    };

    void loadDictionary();
    void syncVocabulary();
    QString normalizedWord(QString word) const;
    QVariantMap localEntry(const QString &word) const;
    void lookupYoudaoDict(const QString &word, int requestId);

    void onlineTranslate(const QString &text, const QString &key, int requestId,
                         bool isWord, const QString &originalWord);
    void startOnline(const QString &text, const QString &key, int requestId,
                     bool isWord, const QString &originalWord);
    void pumpQueue();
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
    QList<PendingTranslation> m_wordQueue;
    QList<PendingTranslation> m_sentenceQueue;
    int m_inFlight = 0;
    int m_revision = 0;
    bool m_syncing = false;
    // 换语言时正在「设置 → 模型」方向重载，别让信号把它反向写回去
    bool m_reloading = false;
    QString m_language = QStringLiteral("fr");
};
