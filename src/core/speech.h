#pragma once

#include <QObject>
#include <QString>
#include <QStringList>

#ifdef FURUI_HAVE_TTS
#include <QTextToSpeech>
#endif

// Text-to-speech for word / sentence pronunciation.
//
// Uses the platform engine (Windows SAPI, Android system TTS, macOS
// AVSpeechSynthesizer) through Qt TextToSpeech, so playback starts in a few
// milliseconds and works offline — no round-trip to an online TTS service.
class Speech : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool available READ available CONSTANT)
    Q_PROPERTY(bool speaking READ speaking NOTIFY speakingChanged)
    Q_PROPERTY(qreal rate READ rate WRITE setRate NOTIFY rateChanged)
    // 当前引擎到底有没有法语发音人 —— 没有的话法语单词会被中文语音念出来，
    // 界面上要提示用户装语音包，别让人以为「发音功能坏了」。
    Q_PROPERTY(bool hasFrenchVoice READ hasFrenchVoice NOTIFY voiceChanged)
    Q_PROPERTY(QString voice READ voice WRITE setVoice NOTIFY voiceChanged)
    Q_PROPERTY(QStringList voices READ voices NOTIFY voiceChanged)
    Q_PROPERTY(QString engineName READ engineName NOTIFY voiceChanged)

public:
    explicit Speech(QObject *parent = nullptr);
    ~Speech() override;

    bool available() const;
    bool speaking() const { return m_speaking; }
    qreal rate() const { return m_rate; }
    void setRate(qreal rate);

    bool hasFrenchVoice() const { return m_hasFrench; }
    QString voice() const { return m_voice; }
    void setVoice(const QString &name);
    QStringList voices() const { return m_voices; }
    QString engineName() const;

    Q_INVOKABLE void speak(const QString &text);
    Q_INVOKABLE void stop();
    // 让引擎提前完成一次初始化（首次 say() 之前调用可省掉 200~400ms 冷启动）
    Q_INVOKABLE void warmUp();

signals:
    void speakingChanged();
    void rateChanged();
    void voiceChanged();

private:
#ifdef FURUI_HAVE_TTS
    void ensureEngine();
    void reloadVoices();
    QTextToSpeech *m_engine = nullptr;
#endif
    bool m_speaking = false;
    bool m_hasFrench = false;
    qreal m_rate = 0.0;
    QString m_voice;
    QStringList m_voices;
};
