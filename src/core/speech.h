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
    // 当前引擎到底有没有「正在学的这门语言」的发音人 —— 没有的话单词会被
    // 中文语音念出来，界面上要提示用户装语音包，别让人以为「发音功能坏了」。
    Q_PROPERTY(bool hasVoice READ hasVoice NOTIFY voiceChanged)
    // 学习语言（fr/en/es/ar/ru），决定挑选哪个发音人
    Q_PROPERTY(QString language READ language WRITE setLanguage NOTIFY voiceChanged)
    Q_PROPERTY(QString voice READ voice WRITE setVoice NOTIFY voiceChanged)
    Q_PROPERTY(QStringList voices READ voices NOTIFY voiceChanged)
    Q_PROPERTY(QString engineName READ engineName NOTIFY voiceChanged)
    // 发音引擎：auto=本机优先、缺语音包时走 Edge 在线；local=仅本机；edge=仅在线
    Q_PROPERTY(QString ttsEngine READ ttsEngine WRITE setTtsEngine NOTIFY voiceChanged)

public:
    explicit Speech(QObject *parent = nullptr);
    ~Speech() override;

    bool available() const;
    bool speaking() const { return m_speaking || edgeSpeaking(); }
    bool edgeSpeaking() const;
    qreal rate() const { return m_rate; }
    void setRate(qreal rate);

    bool hasVoice() const;
    QString language() const { return m_language; }
    void setLanguage(const QString &code);
    QString voice() const { return m_voice; }
    void setVoice(const QString &name);
    QStringList voices() const { return m_voices; }
    QString engineName() const;
    QString ttsEngine() const;
    void setTtsEngine(const QString &mode);
    // Edge 在线语音是否可用（编译期有 WebSockets 模块即视为可用）
    Q_INVOKABLE static bool edgeAvailable();

    Q_INVOKABLE void speak(const QString &text);
    // 追加到朗读队列（不打断当前内容）：长文按句分块入队，
    // 绕开 Android TTS 单次合成约 4000 字符的上限。
    Q_INVOKABLE void enqueue(const QString &text);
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
    void pickVoice();
    void reloadVoices();
    QTextToSpeech *m_engine = nullptr;
#endif
    // 用本机引擎播报（speak 的本地分支，供在线失败回退复用）
    void speakLocal(const QString &text);
    bool m_speaking = false;
    bool m_hasVoice = false;
    QString m_language = QStringLiteral("fr");
    qreal m_rate = 0.0;
    QString m_voice;
    QStringList m_voices;
};
