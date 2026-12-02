#include "translator.h"

#include "appsettings.h"
#include "httpclient.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QDateTime>

Translator::Translator(AppSettings *settings, QObject *parent)
    : QObject(parent), m_settings(settings)
{
    m_vocabulary = new VariantListModel(this);
    loadDictionary();
    syncVocabulary();
    connect(m_settings, &AppSettings::vocabularyChanged, this, &Translator::syncVocabulary);
}

void Translator::loadDictionary()
{
    QFile file(QStringLiteral(":/data/frzh.json"));
    if (!file.open(QIODevice::ReadOnly))
        return;
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
    const QJsonObject root = doc.object();
    for (auto it = root.constBegin(); it != root.constEnd(); ++it) {
        const QJsonObject obj = it.value().toObject();
        DictEntry entry;
        entry.phonetic = obj.value(QStringLiteral("p")).toString();
        entry.meaning = obj.value(QStringLiteral("m")).toString();
        entry.example = obj.value(QStringLiteral("e")).toString();
        m_dictionary.insert(it.key(), entry);
    }
}

QString Translator::normalizedWord(QString word) const
{
    word = word.trimmed().toLower();
    static const QRegularExpression trimRe(QStringLiteral("^[^\\p{L}\\p{N}]+|[^\\p{L}\\p{N}]+$"));
    word.remove(trimRe);
    return word;
}

QVariantMap Translator::localEntry(const QString &word) const
{
    const QString key = normalizedWord(word);
    auto it = m_dictionary.constFind(key);
    if (it == m_dictionary.constEnd() && key.length() > 3) {
        // Crude French stemming for plural/feminine forms.
        for (const QString &suffix : { QStringLiteral("es"), QStringLiteral("s"), QStringLiteral("e") }) {
            if (key.endsWith(suffix)) {
                it = m_dictionary.constFind(key.chopped(suffix.size()));
                if (it != m_dictionary.constEnd())
                    break;
            }
        }
    }
    if (it == m_dictionary.constEnd())
        return {};

    QVariantMap result;
    result.insert(QStringLiteral("word"), key);
    result.insert(QStringLiteral("phonetic"), it->phonetic);
    result.insert(QStringLiteral("meaning"), it->meaning);
    result.insert(QStringLiteral("example"), it->example);
    result.insert(QStringLiteral("source"), QStringLiteral("local"));
    result.insert(QStringLiteral("ok"), true);
    return result;
}

void Translator::lookupWord(const QString &word, int requestId)
{
    const QString cleaned = normalizedWord(word);
    if (cleaned.isEmpty()) {
        QVariantMap empty;
        empty.insert(QStringLiteral("ok"), false);
        emit wordReady(requestId, word, empty);
        return;
    }

    const auto cached = m_wordCache.constFind(cleaned);
    if (cached != m_wordCache.constEnd()) {
        QVariantMap result = cached.value();
        result.insert(QStringLiteral("word"), cleaned);
        emit wordReady(requestId, word, result);
        return;
    }

    const QVariantMap local = localEntry(cleaned);
    if (!local.isEmpty()) {
        m_wordCache.insert(cleaned, local);
        emit wordReady(requestId, word, local);
        return;
    }

    onlineTranslate(word, cleaned, requestId, true, word);
}

void Translator::translateSentence(const QString &text, int requestId)
{
    const QString trimmed = text.trimmed();
    if (trimmed.isEmpty()) {
        emit sentenceReady(requestId, text, QString(), false);
        return;
    }

    const auto cached = m_sentenceCache.constFind(trimmed);
    if (cached != m_sentenceCache.constEnd()) {
        emit sentenceReady(requestId, text, cached.value(), true);
        return;
    }

    onlineTranslate(trimmed, trimmed, requestId, false, text);
}

void Translator::onlineTranslate(const QString &text, const QString &key, int requestId,
                                 bool isWord, const QString &originalWord)
{
    const int provider = m_settings ? m_settings->translationProvider() : MyMemory;
    issueOnlineRequest(provider, text, key, requestId, isWord, originalWord,
                       provider == Google);
}

void Translator::issueOnlineRequest(int provider, const QString &text, const QString &key,
                                    int requestId, bool isWord, const QString &originalWord,
                                    bool allowFallback)
{
    ++m_inFlight;
    emit busyChanged();

    const QString encoded = HttpClient::urlEncode(text);

    auto callback = [this, key, requestId, isWord, originalWord, provider, text,
                     allowFallback](const HttpClient::Reply &reply) {
        QString translation;
        bool ok = false;

        if (reply.ok()) {
            if (reply.json.isEmpty() && !reply.body.trimmed().startsWith('{')) {
                // Google returns a top-level JSON array.
                const QJsonDocument doc = QJsonDocument::fromJson(reply.body);
                if (doc.isArray()) {
                    const QJsonArray groups = doc.array().first().toArray();
                    QStringList parts;
                    for (const QJsonValue &group : groups) {
                        const QString part = group.toArray().first().toString();
                        if (!part.isEmpty())
                            parts.append(part);
                    }
                    translation = parts.join(QString());
                    ok = !translation.isEmpty();
                }
            } else if (reply.json.contains(QStringLiteral("responseData"))) {
                translation = reply.json.value(QStringLiteral("responseData")).toObject()
                                  .value(QStringLiteral("translatedText")).toString();
                ok = !translation.isEmpty();
            } else if (reply.json.contains(QStringLiteral("translatedText"))) {
                translation = reply.json.value(QStringLiteral("translatedText")).toString();
                ok = !translation.isEmpty();
            }
        }

        if (!ok && allowFallback && provider == Google) {
            // The free Google endpoint often redirects to a captcha page;
            // retry once with MyMemory before giving up.
            if (m_inFlight > 0)
                --m_inFlight;
            emit busyChanged();
            issueOnlineRequest(MyMemory, text, key, requestId, isWord, originalWord, false);
            return;
        }

        finishTranslation(key, requestId, isWord, originalWord, translation, ok);
    };

    switch (provider) {
    case MyMemory:
        HttpClient::instance()->get(
            QStringLiteral("https://api.mymemory.translated.net/get?q=%1&langpair=fr%7Czh-CN").arg(encoded),
            callback, 12000);
        break;
    case LibreTranslate: {
        QJsonObject payload;
        payload.insert(QStringLiteral("q"), text);
        payload.insert(QStringLiteral("source"), QStringLiteral("fr"));
        payload.insert(QStringLiteral("target"), QStringLiteral("zh-CN"));
        payload.insert(QStringLiteral("format"), QStringLiteral("text"));
        const QByteArray body = QJsonDocument(payload).toJson(QJsonDocument::Compact);
        HttpClient::instance()->request(
            QStringLiteral("POST"), QStringLiteral("https://libretranslate.com/translate"),
            body, {{QByteArray("Content-Type"), QByteArray("application/json")}}, callback, 12000);
        break;
    }
    case Google:
    default:
        HttpClient::instance()->get(
            QStringLiteral("https://translate.googleapis.com/translate_a/single?client=gtx&sl=fr&tl=zh-CN&dt=t&q=%1").arg(encoded),
            callback, 12000);
        break;
    }
}

void Translator::finishTranslation(const QString &key, int requestId, bool isWord,
                                   const QString &originalWord, const QString &translation, bool ok)
{
    if (ok) {
        if (isWord) {
            QVariantMap result;
            result.insert(QStringLiteral("word"), key);
            result.insert(QStringLiteral("phonetic"), QString());
            result.insert(QStringLiteral("meaning"), translation);
            result.insert(QStringLiteral("example"), QString());
            result.insert(QStringLiteral("source"), QStringLiteral("online"));
            result.insert(QStringLiteral("ok"), true);
            if (m_wordCache.size() > 2000)
                m_wordCache.clear();
            m_wordCache.insert(key, result);
            emit wordReady(requestId, originalWord, result);
        } else {
            if (m_sentenceCache.size() > 1000)
                m_sentenceCache.clear();
            m_sentenceCache.insert(key, translation);
            emit sentenceReady(requestId, originalWord, translation, true);
        }
    } else if (isWord) {
        QVariantMap result;
        result.insert(QStringLiteral("word"), key);
        result.insert(QStringLiteral("meaning"), QStringLiteral("翻译失败，请检查网络或切换翻译源"));
        result.insert(QStringLiteral("source"), QStringLiteral("error"));
        result.insert(QStringLiteral("ok"), false);
        emit wordReady(requestId, originalWord, result);
    } else {
        emit sentenceReady(requestId, originalWord, QString(), false);
    }

    if (m_inFlight > 0)
        --m_inFlight;
    emit busyChanged();
}

bool Translator::hasWord(const QString &word) const
{
    const QString key = normalizedWord(word);
    for (int i = 0; i < m_vocabulary->count(); ++i) {
        if (m_vocabulary->valueAt(i, QStringLiteral("word")).toString() == key)
            return true;
    }
    return false;
}

void Translator::addWord(const QVariantMap &entry)
{
    const QString word = normalizedWord(entry.value(QStringLiteral("word")).toString());
    if (word.isEmpty())
        return;
    for (int i = 0; i < m_vocabulary->count(); ++i) {
        if (m_vocabulary->valueAt(i, QStringLiteral("word")).toString() == word) {
            emit notification(QStringLiteral("已在生词本中"), QStringLiteral("info"));
            return;
        }
    }
    QVariantMap item = entry;
    item.insert(QStringLiteral("word"), word);
    item.insert(QStringLiteral("addedAt"), QDateTime::currentDateTime().toString(Qt::ISODate));
    m_vocabulary->prependItem(item);
    syncVocabulary();
    emit notification(QStringLiteral("已加入生词本：%1").arg(word), QStringLiteral("success"));
}

void Translator::removeWord(const QString &word)
{
    const int row = m_vocabulary->indexOf(QStringLiteral("word"), normalizedWord(word));
    if (row < 0)
        return;
    m_vocabulary->removeAt(row);
    syncVocabulary();
}

void Translator::clearVocabulary()
{
    m_vocabulary->clear();
    syncVocabulary();
}

void Translator::syncVocabulary()
{
    if (!m_settings)
        return;
    QVariantList words;
    for (int i = 0; i < m_vocabulary->count(); ++i)
        words.append(m_vocabulary->get(i));
    m_settings->saveVocabulary(words);
}

QStringList Translator::splitSentences(const QString &paragraph) const
{
    QString text = paragraph.trimmed();
    if (text.isEmpty())
        return {};

    static const QRegularExpression separator(QStringLiteral("(?<=[.!?…。！？；;])\\s+"));
    QStringList parts = text.split(separator, Qt::KeepEmptyParts);

    // Re-join common French abbreviations accidentally split at the period.
    static const QStringList abbreviations{
        QStringLiteral("M."), QStringLiteral("Mme"), QStringLiteral("Dr"),
        QStringLiteral("etc."), QStringLiteral("env."), QStringLiteral("n°")
    };
    for (int i = 0; i < parts.size() - 1;) {
        const QString head = parts.at(i).trimmed();
        bool merge = head.length() <= 2 && head.endsWith('.');
        for (const QString &abbr : abbreviations) {
            if (head.endsWith(abbr, Qt::CaseInsensitive))
                merge = true;
        }
        if (merge) {
            parts[i] = head + QStringLiteral(" ") + parts.at(i + 1);
            parts.removeAt(i + 1);
        } else {
            ++i;
        }
    }

    QStringList result;
    for (const QString &part : parts) {
        const QString trimmed = part.trimmed();
        if (!trimmed.isEmpty())
            result.append(trimmed);
    }
    return result;
}
