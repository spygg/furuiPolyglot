#include "speech.h"

#include <QDebug>
#include <QLocale>
#include <QSettings>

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
        m_hasFrench = m_engine->locale().language() == QLocale::French;
    }
    QSettings().setValue(QStringLiteral("speech/voice"), m_voice);
#endif
    emit voiceChanged();
}

#ifdef FURUI_HAVE_TTS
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

    reloadVoices();

    // 优先用用户上次选的发音人；否则挑一个法语发音人；再退到系统默认。
    const QString saved = QSettings().value(QStringLiteral("speech/voice")).toString();
    const QList<QVoice> list = m_engine->availableVoices();
    bool chosen = false;
    if (!saved.isEmpty()) {
        for (const QVoice &voice : list) {
            if (voice.name() == saved) {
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
            if (voice.locale().language() == QLocale::French) {
                m_engine->setLocale(voice.locale());
                m_engine->setVoice(voice);
                m_voice = voice.name();
                chosen = true;
                break;
            }
        }
    }
    m_hasFrench = m_engine->locale().language() == QLocale::French;
    if (!m_hasFrench) {
        qInfo() << "[speech] 未找到法语发音人，当前使用" << m_engine->locale()
                << "；请在系统设置里安装法语语音包";
    }
    emit voiceChanged();
}

void Speech::reloadVoices()
{
    m_voices.clear();
    if (!m_engine)
        return;
    const QList<QVoice> list = m_engine->availableVoices();
    for (const QVoice &voice : list) {
        // 只把法语和默认语音暴露给界面，避免一长串用不上的语种
        if (voice.locale().language() == QLocale::French)
            m_voices.append(voice.name());
    }
    if (m_voices.isEmpty()) {
        for (const QVoice &voice : list)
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
            && m_engine->locale().language() == QLocale::French) {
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

void Speech::stop()
{
#ifdef FURUI_HAVE_TTS
    if (m_engine)
        m_engine->stop();
#endif
}
