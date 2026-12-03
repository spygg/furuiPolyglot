#include "translator.h"

#include "appsettings.h"
#include "httpclient.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QStringList>
#include <QDateTime>
#include <QCryptographicHash>
#include <QScopedValueRollback>
#include <QUuid>
#include <algorithm>

namespace {
// Leitner 盒子对应的复习间隔（天）。box 0 = 新词/刚忘，box 6 = 长期记忆。
const int kBoxDays[] = { 0, 1, 2, 4, 7, 15, 30, 60 };

QString cleanYoudaoText(QString text)
{
    static const QRegularExpression tagRe(QStringLiteral("<[^>]*>"));
    text.remove(tagRe);
    text.replace(QStringLiteral("&nbsp;"), QStringLiteral(" "));
    return text.trimmed();
}

// B站 Index-Translate 是 2B 的 chat 模型，偶尔会在译文外面套代码块、
// 加「译文：」前缀或补一句客套话。这里剥掉外壳，只留纯译文。
QString cleanBilibiliText(QString text)
{
    text = text.trimmed();
    if (text.startsWith(QLatin1String("```"))) {
        const int nl = text.indexOf(QLatin1Char('\n'));
        if (nl >= 0)
            text = text.mid(nl + 1);
        const int fence = text.lastIndexOf(QLatin1String("```"));
        if (fence >= 0)
            text = text.left(fence);
    }
    static const QStringList prefixes = {
        QStringLiteral("译文："), QStringLiteral("译文:"),
        QStringLiteral("翻译："), QStringLiteral("翻译:"),
        QStringLiteral("Translation:"), QStringLiteral("译文是：")
    };
    for (const QString &p : prefixes) {
        if (text.startsWith(p)) {
            text = text.mid(p.size());
            break;
        }
    }
    return text.trimmed();
}
} // namespace

Translator::Translator(AppSettings *settings, QObject *parent)
    : QObject(parent), m_settings(settings)
{
    m_language = m_settings->learningLanguage();
    m_vocabulary = new VariantListModel(this);
    loadDictionary();
    // 必须先把已存的生词灌进模型，再连信号。
    // 原来这里直接调 syncVocabulary()，而它的方向是「模型 → 设置」，此时模型还是空的，
    // 于是每次启动都会把磁盘上的生词清空回写——生词本等于从来没有真正持久化过
    // （本次真机验收就是这么发现的：加词后重启，词全没了）。
    m_vocabulary->setItems(m_settings->vocabulary());
    connect(m_settings, &AppSettings::vocabularyChanged, this, [this] {
        if (!m_reloading)
            syncVocabulary();
    });
    // 换学习语言：词典、缓存、生词表一起换
    connect(m_settings, &AppSettings::learningLanguageChanged, this, [this] {
        setLanguage(m_settings->learningLanguage());
    });
}

void Translator::setLanguage(const QString &code)
{
    if (code == m_language)
        return;
    m_language = code;
    m_dictionary.clear();
    loadDictionary();
    // 缓存里是上一个语种的释义，必须清掉
    m_wordCache.clear();
    m_sentenceCache.clear();

    m_reloading = true;
    m_vocabulary->setItems(m_settings->vocabulary());
    m_reloading = false;

    bumpRevision();
    emit languageChanged();
}

void Translator::loadDictionary()
{
    m_dictionary.clear();
    const QString path = QStringLiteral(":/data/%1zh.json").arg(m_language);
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        // 没有本地词库就只走在线查询，不能让整个查词功能哑掉
        qInfo() << "[translate] 未找到本地词库" << path << "，改为全部在线查询";
        return;
    }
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
    qInfo() << "[translate] 本地词库" << path << "条数" << m_dictionary.size();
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

    // 本地词典只有常用词；剩下的先问有道在线词典（法语/英语的词典质量可用，
    // 西语/阿拉伯语/俄语那边覆盖很差，直接走机器翻译更稳）。
    if (m_language == QStringLiteral("fr") || m_language == QStringLiteral("en"))
        lookupYoudaoDict(cleaned, requestId);
    else
        onlineTranslate(cleaned, cleaned, requestId, true, cleaned);
}

void Translator::lookupYoudaoDict(const QString &word, int requestId)
{
    const QString url = QStringLiteral("https://dict.youdao.com/jsonapi?q=%1&le=%2")
                            .arg(HttpClient::urlEncode(word), m_language);
    HttpClient::instance()->get(url, [this, word, requestId](const HttpClient::Reply &reply) {
        QString meaning;
        QString phonetic;
        if (reply.ok()) {
            // 先用 ec（真正的词典释义）。之前只读 web_trans（网络释义），
            // 于是 "les" 被解释成「生活事件量表」这种缩写条目、"portes" 变成「波茨」这种专名，
            // 而它们的词频远低于常用词 —— 网络释义谁都能提交，质量不可控。
            const QVariantMap ec = reply.json.value(QStringLiteral("ec")).toObject().toVariantMap();
            for (const QVariant &wordVar : ec.value(QStringLiteral("word")).toList()) {
                const QVariantMap wordObj = wordVar.toMap();
                if (phonetic.isEmpty())
                    phonetic = wordObj.value(QStringLiteral("usphone")).toString();
                if (phonetic.isEmpty())
                    phonetic = wordObj.value(QStringLiteral("ukphone")).toString();
                for (const QVariant &trsVar : wordObj.value(QStringLiteral("trs")).toList()) {
                    for (const QVariant &trVar : trsVar.toMap().value(QStringLiteral("tr")).toList()) {
                        const QString value = cleanYoudaoText(
                            trVar.toMap().value(QStringLiteral("l")).toMap()
                                .value(QStringLiteral("i")).toString());
                        if (!value.isEmpty())
                            meaning += (meaning.isEmpty() ? QString() : QStringLiteral("；")) + value;
                    }
                }
                if (!meaning.isEmpty())
                    break;
            }

            // 词典里没有再退回网络释义，聊胜于无
            if (meaning.isEmpty() && reply.json.contains(QStringLiteral("web_trans"))) {
                const QVariantMap section = reply.json.value(QStringLiteral("web_trans"))
                                                .toObject().toVariantMap();
                for (const QVariant &groupVar : section.value(QStringLiteral("web-translation")).toList()) {
                    for (const QVariant &t : groupVar.toMap().value(QStringLiteral("trans")).toList()) {
                        const QString value = cleanYoudaoText(
                            t.toMap().value(QStringLiteral("value")).toString());
                        if (!value.isEmpty()) {
                            meaning = value;
                            break;
                        }
                    }
                    if (!meaning.isEmpty())
                        break;
                }
            }
        }

        if (!meaning.isEmpty()) {
            QVariantMap result;
            result.insert(QStringLiteral("word"), word);
            result.insert(QStringLiteral("phonetic"), phonetic);
            result.insert(QStringLiteral("meaning"), meaning);
            result.insert(QStringLiteral("example"), QString());
            result.insert(QStringLiteral("source"), QStringLiteral("youdao"));
            result.insert(QStringLiteral("ok"), true);
            if (m_wordCache.size() > 2000)
                m_wordCache.clear();
            m_wordCache.insert(word, result);
            emit wordReady(requestId, word, result);
            return;
        }
        onlineTranslate(word, word, requestId, true, word);
    }, 4000);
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
    if (m_inFlight >= kMaxInFlight) {
        PendingTranslation pending;
        pending.text = text;
        pending.key = key;
        pending.requestId = requestId;
        pending.isWord = isWord;
        pending.originalWord = originalWord;
        // 查词优先于整篇翻译：用户点一个词时不该排在几十句后面。
        if (isWord)
            m_wordQueue.append(pending);
        else
            m_sentenceQueue.append(pending);
        emit busyChanged();
        return;
    }
    startOnline(text, key, requestId, isWord, originalWord);
}

void Translator::startOnline(const QString &text, const QString &key, int requestId,
                             bool isWord, const QString &originalWord)
{
    int provider = m_settings ? m_settings->translationProvider() : Bilibili;
    // Google 在国内 302 到验证码页、Libre 公共实例 403，都不可用；
    // 旧设置值静默导向实测可用的 B站，省掉每句白等一轮超时。
    if (provider == Google || provider == LibreTranslate)
        provider = Bilibili;
    if (provider == Youdao && !hasYoudaoCredentials())
        provider = Bilibili;
    issueOnlineRequest(provider, text, key, requestId, isWord, originalWord, true);
}

void Translator::pumpQueue()
{
    while (m_inFlight < kMaxInFlight) {
        PendingTranslation pending;
        if (!m_wordQueue.isEmpty()) {
            pending = m_wordQueue.takeFirst();
        } else if (!m_sentenceQueue.isEmpty()) {
            pending = m_sentenceQueue.takeFirst();
        } else {
            return;
        }
        startOnline(pending.text, pending.key, pending.requestId, pending.isWord,
                    pending.originalWord);
    }
}

bool Translator::hasYoudaoCredentials() const
{
    return m_settings && !m_settings->youdaoAppKey().isEmpty()
            && !m_settings->youdaoAppSecret().isEmpty();
}

void Translator::issueOnlineRequest(int provider, const QString &text, const QString &key,
                                    int requestId, bool isWord, const QString &originalWord,
                                    bool allowFallback)
{
    ++m_inFlight;
    emit busyChanged();

    const QString encoded = HttpClient::urlEncode(text);

    // 失败只降级一次：B站与 MyMemory 互补（一个限流时另一个通常可用），
    // 有道走的是用户自己的密钥，不拉进自动降级链以免消耗其付费额度。
    auto fallback = [this, text, key, requestId, isWord, originalWord, provider]() -> bool {
        int next = (provider == Bilibili) ? MyMemory : Bilibili;
        if (next < 0)
            return false;
        if (m_inFlight > 0)
            --m_inFlight;
        emit busyChanged();
        issueOnlineRequest(next, text, key, requestId, isWord, originalWord, false);
        return true;
    };

    auto callback = [this, key, requestId, isWord, originalWord, provider, allowFallback,
                     fallback](const HttpClient::Reply &reply) {
        QString translation;
        QString source;
        bool ok = false;

        if (reply.ok()) {
            if (provider == Youdao) {
                const QString errorCode = reply.json.value(QStringLiteral("errorCode")).toString();
                const QJsonArray lines = reply.json.value(QStringLiteral("translation")).toArray();
                if (errorCode == QStringLiteral("0")) {
                    QStringList parts;
                    for (const QJsonValue &line : lines) {
                        if (!line.toString().isEmpty())
                            parts.append(line.toString());
                    }
                    translation = parts.join(QString());
                    ok = !translation.isEmpty();
                    source = QStringLiteral("youdao");
                }
            } else if (provider == MyMemory) {
                const QJsonObject data = reply.json.value(QStringLiteral("responseData")).toObject();
                translation = data.value(QStringLiteral("translatedText")).toString();
                // 匿名 IP 的日配额用尽时，MyMemory 仍返回 HTTP 200 + 一条英文警告当作
                // translatedText。若当成译文，界面会显示一大段 "MYMEMORY WARNING..."，
                // 用户看到的就是「翻译没效果/一堆乱码英文」。必须判为失败走降级。
                const bool quotaOut = reply.json.value(QStringLiteral("quotaFinished")).toBool()
                        || translation.startsWith(QStringLiteral("MYMEMORY WARNING"),
                                                  Qt::CaseInsensitive);
                ok = !translation.isEmpty() && !quotaOut
                        && !translation.startsWith(QStringLiteral("QUERY LENGTH"))
                        && !translation.startsWith(QStringLiteral("INVALID"));
                source = QStringLiteral("mymemory");
            } else if (provider == Bilibili) {
                // OpenAI 兼容响应：choices[0].message.content。模型偶尔会带
                // 客套话/代码块，cleanBilibiliText 统一剥掉。
                const QJsonArray choices = reply.json.value(QStringLiteral("choices")).toArray();
                if (!choices.isEmpty()) {
                    translation = cleanBilibiliText(
                        choices.first().toObject().value(QStringLiteral("message")).toObject()
                            .value(QStringLiteral("content")).toString());
                    ok = !translation.isEmpty();
                }
                source = QStringLiteral("bilibili");
            } else if (provider == LibreTranslate) {
                translation = reply.json.value(QStringLiteral("translatedText")).toString();
                ok = !translation.isEmpty();
                source = QStringLiteral("libre");
            } else if (reply.json.isEmpty() && !reply.body.trimmed().startsWith('{')) {
                // Google returns a top-level JSON array.
                const QJsonDocument doc = QJsonDocument::fromJson(reply.body);
                if (doc.isArray() && doc.array().size() > 0) {
                    const QJsonArray groups = doc.array().first().toArray();
                    QStringList parts;
                    for (const QJsonValue &group : groups) {
                        const QString part = group.toArray().first().toString();
                        if (!part.isEmpty())
                            parts.append(part);
                    }
                    translation = parts.join(QString());
                    ok = !translation.isEmpty();
                    source = QStringLiteral("google");
                }
            }
        }

        if (!ok && allowFallback && fallback())
            return;

        finishTranslation(key, requestId, isWord, originalWord, translation, ok, source);
    };

    switch (provider) {
    case Youdao: {
        if (!hasYoudaoCredentials()) {
            if (!fallback())
                finishTranslation(key, requestId, isWord, originalWord, QString(), false);
            return;
        }
        const QString appKey = m_settings->youdaoAppKey();
        const QString appSecret = m_settings->youdaoAppSecret();
        const QString salt = QUuid::createUuid().toString(QUuid::WithoutBraces);
        const QString curtime = QString::number(QDateTime::currentSecsSinceEpoch());
        // 有道 v3 签名：sha256(appKey + input + salt + curtime + appSecret)，
        // input 超过 20 字符时取「前 10 + 长度 + 后 10」。
        const QString input = text.length() <= 20
                ? text
                : text.left(10) + QString::number(text.length()) + text.right(10);
        const QString sign = QString::fromLatin1(
            QCryptographicHash::hash((appKey + input + salt + curtime + appSecret).toUtf8(),
                                     QCryptographicHash::Sha256).toHex());
        const QString body = QStringLiteral("q=%1&from=%6&to=zh-CHS&appKey=%2&salt=%3&sign=%4&signType=v3&curtime=%5")
                                 .arg(encoded, HttpClient::urlEncode(appKey),
                                      salt, sign, curtime, m_language);
        HttpClient::instance()->request(
            QStringLiteral("POST"), QStringLiteral("https://openapi.youdao.com/api"),
            body.toUtf8(),
            {{QByteArray("Content-Type"), QByteArray("application/x-www-form-urlencoded")}},
            callback, 8000);
        break;
    }
    case Bilibili: {
        // B站 Index-Translate：免 key、OpenAI 兼容、国内直连。
        // 模型名必须精确匹配 /v1/models 返回的 id（Index-Translate-2B）。
        // system 消息约束「只输出译文」，避免 2B 模型回一段对话式客套话。
        QJsonObject sysMsg;
        sysMsg.insert(QStringLiteral("role"), QStringLiteral("system"));
        sysMsg.insert(QStringLiteral("content"),
                      QStringLiteral("你是专业翻译引擎。把用户输入完整翻译成简体中文，"
                                     "只输出译文本身，不要解释、注释、拼音或原文。"
                                     "保留原有段落与标点语气。"));
        QJsonObject userMsg;
        userMsg.insert(QStringLiteral("role"), QStringLiteral("user"));
        userMsg.insert(QStringLiteral("content"), text);
        QJsonArray messages;
        messages.append(sysMsg);
        messages.append(userMsg);
        QJsonObject payload;
        payload.insert(QStringLiteral("model"), QStringLiteral("Index-Translate-2B"));
        payload.insert(QStringLiteral("messages"), messages);
        payload.insert(QStringLiteral("stream"), false);
        payload.insert(QStringLiteral("temperature"), 0.1);
        const QByteArray body = QJsonDocument(payload).toJson(QJsonDocument::Compact);
        HttpClient::instance()->request(
            QStringLiteral("POST"),
            QStringLiteral("https://index-translate.bilibili.com/v1/chat/completions"),
            body,
            {{QByteArray("Content-Type"), QByteArray("application/json")}},
            callback, 20000);
        break;
    }
    case MyMemory:
        // 免 key、国内可直连；单次最多 500 字节，句子足够用。
        // de= 传应用标识邮箱：MyMemory 对匿名 IP 每日配额很低（往往几小时就耗尽，
        // 之后返回 WARNING 文本），带邮箱的请求走独立配额、额度高得多。
        HttpClient::instance()->get(
            QStringLiteral("https://api.mymemory.translated.net/get?q=%1&langpair=%2%7Czh-CN&de=%3")
                .arg(encoded, m_language,
                     QStringLiteral("furui@polyglot.app")),
            callback, 8000);
        break;
    case LibreTranslate: {
        QJsonObject payload;
        payload.insert(QStringLiteral("q"), text);
        payload.insert(QStringLiteral("source"), m_language);
        payload.insert(QStringLiteral("target"), QStringLiteral("zh-CN"));
        payload.insert(QStringLiteral("format"), QStringLiteral("text"));
        const QByteArray body = QJsonDocument(payload).toJson(QJsonDocument::Compact);
        HttpClient::instance()->request(
            QStringLiteral("POST"), QStringLiteral("https://libretranslate.com/translate"),
            body, {{QByteArray("Content-Type"), QByteArray("application/json")}}, callback, 8000);
        break;
    }
    case Google:
    default:
        HttpClient::instance()->get(
            QStringLiteral("https://translate.googleapis.com/translate_a/single?client=gtx&sl=%2&tl=zh-CN&dt=t&q=%1")
                .arg(encoded, m_language),
            callback, 6000);
        break;
    }
}

void Translator::finishTranslation(const QString &key, int requestId, bool isWord,
                                   const QString &originalWord, const QString &translation, bool ok,
                                   const QString &sourceLabel)
{
    if (ok) {
        if (isWord) {
            QVariantMap result;
            result.insert(QStringLiteral("word"), key);
            result.insert(QStringLiteral("phonetic"), QString());
            result.insert(QStringLiteral("meaning"), translation);
            result.insert(QStringLiteral("example"), QString());
            result.insert(QStringLiteral("source"),
                          sourceLabel.isEmpty() ? QStringLiteral("online") : sourceLabel);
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
    pumpQueue();
}

QVariantList Translator::searchDictionary(const QString &query, int limit) const
{
    const QString q = normalizedWord(query);
    QVariantList results;
    if (q.length() < 2 || limit <= 0)
        return results;

    QList<QPair<QString, DictEntry>> hits;
    for (auto it = m_dictionary.constBegin(); it != m_dictionary.constEnd(); ++it) {
        if (it.key().startsWith(q) || it.key().contains(q))
            hits.append(qMakePair(it.key(), it.value()));
    }
    std::sort(hits.begin(), hits.end(),
              [&q](const QPair<QString, DictEntry> &a, const QPair<QString, DictEntry> &b) {
        const bool aStarts = a.first.startsWith(q);
        const bool bStarts = b.first.startsWith(q);
        if (aStarts != bStarts)
            return aStarts;
        if (a.first.size() != b.first.size())
            return a.first.size() < b.first.size();
        return a.first < b.first;
    });

    for (const auto &hit : hits) {
        if (results.size() >= limit)
            break;
        if (hit.second.meaning.isEmpty())
            continue;
        QVariantMap item;
        item.insert(QStringLiteral("word"), hit.first);
        item.insert(QStringLiteral("phonetic"), hit.second.phonetic);
        item.insert(QStringLiteral("meaning"), hit.second.meaning);
        item.insert(QStringLiteral("example"), hit.second.example);
        item.insert(QStringLiteral("source"), QStringLiteral("local"));
        item.insert(QStringLiteral("ok"), true);
        results.append(item);
    }
    return results;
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
    // 生词本初始状态：box 0（新词）、今天就要复习、统计清零
    item.insert(QStringLiteral("box"), 0);
    item.insert(QStringLiteral("due"), QDateTime::currentDateTime().toString(Qt::ISODate));
    item.insert(QStringLiteral("reps"), 0);
    item.insert(QStringLiteral("lapses"), 0);
    m_vocabulary->prependItem(item);
    syncVocabulary();
    bumpRevision();
    emit notification(QStringLiteral("已加入生词本：%1").arg(word), QStringLiteral("success"));
}

void Translator::removeWord(const QString &word)
{
    const int row = m_vocabulary->indexOf(QStringLiteral("word"), normalizedWord(word));
    if (row < 0)
        return;
    m_vocabulary->removeAt(row);
    syncVocabulary();
    bumpRevision();
}

void Translator::clearVocabulary()
{
    m_vocabulary->clear();
    syncVocabulary();
    bumpRevision();
}

void Translator::syncVocabulary()
{
    if (!m_settings || m_syncing)
        return;
    // 写回设置会再发 vocabularyChanged，这里必须防重入，否则 save→signal→save 无限递归。
    QScopedValueRollback<bool> guard(m_syncing, true);
    QVariantList words;
    for (int i = 0; i < m_vocabulary->count(); ++i)
        words.append(m_vocabulary->get(i));
    m_settings->saveVocabulary(words);
}

void Translator::bumpRevision()
{
    ++m_revision;
    emit statsChanged();
}

void Translator::rateWord(const QString &word, int rating)
{
    const int row = m_vocabulary->indexOf(QStringLiteral("word"), normalizedWord(word));
    if (row < 0)
        return;
    const QVariantMap item = m_vocabulary->get(row);
    int box = item.value(QStringLiteral("box"), 0).toInt();
    int lapses = item.value(QStringLiteral("lapses"), 0).toInt();
    const int reps = item.value(QStringLiteral("reps"), 0).toInt() + 1;
    const QDateTime now = QDateTime::currentDateTime();

    QDateTime due;
    if (rating <= 0) {
        // 忘了：打回新词，本轮稍后再出现（10 分钟）
        box = 0;
        ++lapses;
        due = now.addSecs(600);
    } else if (rating == 1) {
        // 模糊：不进新盒，明天再复习
        box = qMax(1, box);
        due = now.addDays(1);
    } else if (rating == 2) {
        box = qMin(6, box + 1);
        due = now.addDays(kBoxDays[box]);
    } else {
        box = qMin(6, box + 2);
        due = now.addDays(kBoxDays[box]);
    }

    QVariantMap patch;
    patch.insert(QStringLiteral("box"), box);
    patch.insert(QStringLiteral("due"), due.toString(Qt::ISODate));
    patch.insert(QStringLiteral("reps"), reps);
    patch.insert(QStringLiteral("lapses"), lapses);
    patch.insert(QStringLiteral("lastReview"), now.toString(Qt::ISODate));
    m_vocabulary->updateItem(row, patch);
    syncVocabulary();
    bumpRevision();
}

int Translator::dueCount() const
{
    const QDateTime now = QDateTime::currentDateTime();
    int count = 0;
    for (int i = 0; i < m_vocabulary->count(); ++i) {
        const QVariantMap item = m_vocabulary->get(i);
        if (item.value(QStringLiteral("box"), 0).toInt() >= 6)
            continue;
        const QString dueText = item.value(QStringLiteral("due")).toString();
        if (dueText.isEmpty())
            ++count;
        else {
            const QDateTime due = QDateTime::fromString(dueText, Qt::ISODate);
            if (!due.isValid() || due <= now)
                ++count;
        }
    }
    return count;
}

int Translator::masteredCount() const
{
    int count = 0;
    for (int i = 0; i < m_vocabulary->count(); ++i) {
        if (m_vocabulary->valueAt(i, QStringLiteral("box")).toInt() >= 5)
            ++count;
    }
    return count;
}

QVariantList Translator::reviewQueue() const
{
    struct Entry {
        QVariantMap map;
        QDateTime due;
        bool fresh;
    };
    QVector<Entry> entries;
    const QDateTime now = QDateTime::currentDateTime();
    for (int i = 0; i < m_vocabulary->count(); ++i) {
        const QVariantMap item = m_vocabulary->get(i);
        Entry entry;
        entry.map = item;
        const QString dueText = item.value(QStringLiteral("due")).toString();
        entry.due = dueText.isEmpty() ? now.addYears(-1)
                                      : QDateTime::fromString(dueText, Qt::ISODate);
        if (!entry.due.isValid())
            entry.due = now.addYears(-1);
        // 新词（没背过）排在到期词之后，但优先于还没到期的词
        entry.fresh = item.value(QStringLiteral("reps"), 0).toInt() == 0;
        entries.append(entry);
    }

    std::sort(entries.begin(), entries.end(), [now](const Entry &a, const Entry &b) {
        const bool aDue = a.due <= now;
        const bool bDue = b.due <= now;
        if (aDue != bDue)
            return aDue;
        if (a.fresh != b.fresh)
            return a.fresh;
        return a.due < b.due;
    });

    QVariantList queue;
    for (const Entry &entry : entries)
        queue.append(entry.map);
    return queue;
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
