#pragma once

#include <QObject>
#include <QString>
#include <QList>

class QWebSocket;
class QMediaPlayer;
class QAudioOutput;
class QTimer;

// Edge 在线神经语音（微软 Edge 朗读接口，免费、免 key）。
// 本机没有当前语种语音包（fr/es/ar/ru…）时的在线回退，质量远高于 SAPI。
// 合成走 wss WebSocket（含 Sec-MS-GEC v2 DRM token，见 edgetoken.cpp），
// 产物为 mp3，写临时文件后用 QMediaPlayer + QUrl::fromLocalFile 播放
// （Android 上 QMediaPlayer::setSourceDevice(QBuffer) 常不出声）。支持播报队列：
// speak() 清空队列立即播，enqueue() 追加不打断（长文分块入队用）。
class EdgeTts : public QObject
{
    Q_OBJECT
public:
    static EdgeTts *instance();

    void speak(const QString &text, const QString &langCode);
    void enqueue(const QString &text, const QString &langCode);
    void stop();
    bool speaking() const { return m_speaking; }

    // 学习语言代码（fr/en/es/ar/ru）→ Edge 神经语音名
    static QString voiceFor(const QString &langCode);

signals:
    void speakingChanged();
    // 本次合成/播放失败（网络断、DRM 拒绝、超时）。text 为失败的条目，
    // auto 模式下 Speech 用它回退本机 TTS。
    void failed(const QString &text, const QString &reason);

private:
    explicit EdgeTts(QObject *parent = nullptr);
    void startNext();
    void synthesize(const QString &text, const QString &langCode);
    void startPlayback();
    void clearTmp();
    void finishItem(bool success, const QString &reason = QString());
    void setSpeaking(bool on);

    QWebSocket *m_ws = nullptr;
    QMediaPlayer *m_player = nullptr;
    QAudioOutput *m_audioOut = nullptr;
    QTimer *m_timeout = nullptr;

    struct Item { QString text; QString lang; };
    QList<Item> m_queue;
    Item m_current;
    QByteArray m_audio;
    QString m_tmpMp3;
    bool m_speaking = false;   // 合成或播放任一进行中
    bool m_busy = false;       // WebSocket 合成进行中
    bool m_playing = false;    // mp3 播放进行中
};
