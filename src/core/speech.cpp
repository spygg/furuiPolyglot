#include "speech.h"

#include "version.h"

#include <QDebug>
#include <QLocale>
#include <QSettings>

namespace {
QLocale::Language wantedLanguage(const QString &code)
{
    if (code == QStringLiteral("en"))
        return QLocale::English;
    if (code == QStringLiteral("es"))
        return QLocale::Spanish;
    if (code == QStringLiteral("ar"))
        return QLocale::Arabic;
    if (code == QStringLiteral("ru"))
        return QLocale::Russian;
    return QLocale::French;
}
} // namespace

Speech::Speech(QObject *parent)
    : QObject(parent)
{
#ifdef FURUI_HAVE_TTS
    ensureEngine();
#endif
}

Speech::~Speech() = default;

bool Speech::available() const
{
#ifdef FURUI_HAVE_TTS
    return !QTextToSpeech::availableEngines().isEmpty();
#else
    return false;
#endif
}

QString Speech::engineName() const
{
#ifdef FURUI_HAVE_TTS
    if (m_engine)
        return m_engine->engine();
#endif
    return {};
}

void Speech::setRate(qreal rate)
{
    if (qFuzzyCompare(m_rate + 2.0, rate + 2.0))
        return;
    m_rate = qBound(-1.0, rate, 1.0);
#ifdef FURUI_HAVE_TTS
    if (m_engine)
        m_engine->setRate(m_rate);
#endif
    emit rateChanged();
}

void Speech::setVoice(const QString &name)
{
    if (m_voice == name)
        return;
    m_voice = name;
#ifdef FURUI_HAVE_TTS
    if (m_engine) {
        const QList<QVoice> list = m_engine->availableVoices();
        for (const QVoice &voice : list) {
            if (voice.name() == name) {
                m_engine->setLocale(voice.locale());
                m_engine->setVoice(voice);
                break;
            }
        }
        m_hasVoice = m_engine->locale().language() == wantedLanguage(m_language);
    }
    // 发音人按语种分别记住：法语选过的声音不该被英语覆盖。
    // 必须与 AppSettings 同用 IniFormat：默认 QSettings() 在 Windows 上落注册表、
    // macOS 落 plist，与 ini 主存储分裂，升级/清理后发音人选择会凭空丢。
    QSettings iniSettings(QSettings::IniFormat, QSettings::UserScope,
                          QStringLiteral(FURUI_FRENCH_ORG), QStringLiteral(FURUI_FRENCH_NAME));
    iniSettings.setValue(QStringLiteral("speech/voice/%1").arg(m_language), m_voice);
#endif
    emit voiceChanged();
}

void Speech::setLanguage(const QString &code)
{
    if (m_language == code)
        return;
    m_language = code;
#ifdef FURUI_HAVE_TTS
    ensureEngine();
    if (m_engine)
        pickVoice();
#endif
    emit voiceChanged();
}

#ifdef FURUI_HAVE_TTS
void Speech::pickVoice()
{
    if (!m_engine)
        return;
    const QLocale::Language want = wantedLanguage(m_language);
    QSettings iniSettings(QSettings::IniFormat, QSettings::UserScope,
                          QStringLiteral(FURUI_FRENCH_ORG), QStringLiteral(FURUI_FRENCH_NAME));
    const QString saved = iniSettings.value(
        QStringLiteral("speech/voice/%1").arg(m_language)).toString();
    const QList<QVoice> list = m_engine->availableVoices();

    bool chosen = false;
    if (!saved.isEmpty()) {
        for (const QVoice &voice : list) {
            if (voice.name() == saved && voice.locale().language() == want) {
                m_engine->setLocale(voice.locale());
                m_engine->setVoice(voice);
                m_voice = voice.name();
                chosen = true;
                break;
            }
        }
    }
    if (!chosen) {
        for (const QVoice &voice : list) {
            if (voice.locale().language() == want) {
                m_engine->setLocale(voice.locale());
                m_engine->setVoice(voice);
                m_voice = voice.name();
                chosen = true;
                break;
            }
        }
    }
    if (!chosen)
        m_voice = m_engine->voice().name();

    m_hasVoice = m_engine->locale().language() == want;
    if (!m_hasVoice) {
        qInfo() << "[speech] 未找到" << m_language << "发音人，当前使用"
                << m_engine->locale() << "；请在系统设置里安装对应语音包";
    }
    reloadVoices();
    emit voiceChanged();
}

void Speech::ensureEngine()
{
    if (m_engine)
        return;
    const QStringList engines = QTextToSpeech::availableEngines();
    if (engines.isEmpty()) {
        qWarning() << "[speech] 系统没有可用的语音引擎";
        return;
    }
    m_engine = new QTextToSpeech(this);
    m_engine->setRate(m_rate);

    connect(m_engine, &QTextToSpeech::stateChanged, this,
            [this](QTextToSpeech::State state) {
                const bool speaking = state == QTextToSpeech::Speaking;
                if (speaking == m_speaking)
                    return;
                m_speaking = speaking;
                emit speakingChanged();
            });

    pickVoice();
}

void Speech::reloadVoices()
{
    m_voices.clear();
    if (!m_engine)
        return;
    // 只暴露「正在学的这门语言」的发音人，避免列表里塞一堆用不上的语种
    const QLocale::Language want = wantedLanguage(m_language);
    const QList<QVoice> list = m_engine->availableVoices();
    for (const QVoice &voice : list) {
        if (voice.locale().language() == want)
            m_voices.append(voice.name());
    }
}
#endif

void Speech::warmUp()
{
#ifdef FURUI_HAVE_TTS
    ensureEngine();
    if (!m_engine)
        return;
    // 一次极短的合成可以把 SAPI / Android TTS 的内核加载进内存，
    // 用户真正点「朗读」时就不用再等冷启动。
    if (m_engine->state() == QTextToSpeech::Ready
            && m_engine->locale().language() == wantedLanguage(m_language)) {
        m_engine->say(QStringLiteral("a"));
        m_engine->stop();
    }
#endif
}

void Speech::speak(const QString &text)
{
    const QString trimmed = text.trimmed();
    if (trimmed.isEmpty())
        return;
#ifdef FURUI_HAVE_TTS
    ensureEngine();
    if (!m_engine)
        return;
    if (m_engine->state() != QTextToSpeech::Ready)
        m_engine->stop();
    m_engine->say(trimmed);
#else
    qInfo() << "[speech] 本次构建未启用语音合成：" << trimmed.left(40);
#endif
}

void Speech::enqueue(const QString &text)
{
    const QString trimmed = text.trimmed();
    if (trimmed.isEmpty())
        return;
#ifdef FURUI_HAVE_TTS
    ensureEngine();
    if (!m_engine)
        return;
    // Qt 6.4+ 的 enqueue：引擎正在合成时把文本追加到队列，不熄掉当前句。
    m_engine->enqueue(trimmed);
#else
    qInfo() << "[speech] 本次构建未启用语音合成：" << trimmed.left(40);
#endif
}

void Speech::stop()
{
#ifdef FURUI_HAVE_TTS
    if (m_engine)
        m_engine->stop();
#endif
}
