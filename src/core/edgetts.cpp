#include "edgetts.h"

#include "edgetoken.h"

#include <QAudioOutput>
#include <QDir>
#include <QFile>
#include <QStandardPaths>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDebug>
#include <QLocale>
#include <QMediaPlayer>
#include <QNetworkRequest>
#include <QTimer>
#include <QUrl>
#include <QWebSocket>

#include <ctime>

namespace {

constexpr const char *kWsUrl =
    "wss://speech.platform.bing.com/consumer/speech/synthesize/readaloud/edge/v1";

// 学习语言 → Edge 神经语音（女声，覆盖 24k mp3 输出）
QString voiceNameFor(const QString &lang)
{
    if (lang == QLatin1String("fr")) return QStringLiteral("fr-FR-DeniseNeural");
    if (lang == QLatin1String("es")) return QStringLiteral("es-ES-ElviraNeural");
    if (lang == QLatin1String("ar")) return QStringLiteral("ar-SA-ZariyahNeural");
    if (lang == QLatin1String("ru")) return QStringLiteral("ru-RU-SvetlanaNeural");
    return QStringLiteral("en-US-AvaNeural");
}

// 每种语言的 xml:lang 标签
QString xmlLangFor(const QString &lang)
{
    if (lang == QLatin1String("fr")) return QStringLiteral("fr-FR");
    if (lang == QLatin1String("es")) return QStringLiteral("es-ES");
    if (lang == QLatin1String("ar")) return QStringLiteral("ar-SA");
    if (lang == QLatin1String("ru")) return QStringLiteral("ru-RU");
    return QStringLiteral("en-US");
}

QString xmlEscape(QString s)
{
    s.replace(QLatin1Char('&'), QStringLiteral("&amp;"));
    s.replace(QLatin1Char('<'), QStringLiteral("&lt;"));
    s.replace(QLatin1Char('>'), QStringLiteral("&gt;"));
    s.replace(QLatin1Char('"'), QStringLiteral("&quot;"));
    s.replace(QLatin1Char('\''), QStringLiteral("&apos;"));
    return s;
}

QString currentGmtStamp()
{
    return QLocale::c().toString(QDateTime::currentDateTimeUtc(),
                                 QStringLiteral("ddd, dd MMM yyyy HH:mm:ss 'GMT'"));
}

} // namespace

EdgeTts *EdgeTts::instance()
{
    static EdgeTts s_instance;
    return &s_instance;
}

EdgeTts::EdgeTts(QObject *parent)
    : QObject(parent)
    , m_ws(new QWebSocket(QStringLiteral("FuruiFrench/1.0"), QWebSocketProtocol::Version13, this))
    , m_player(new QMediaPlayer(this))
    , m_audioOut(new QAudioOutput(this))

    , m_timeout(new QTimer(this))
{
    m_player->setAudioOutput(m_audioOut);
    m_audioOut->setVolume(1.0);
    m_timeout->setSingleShot(true);
    m_timeout->setInterval(15000);

    connect(m_ws, &QWebSocket::connected, this, [this] {
        // 连接建立后先发配置，再发 SSML（顺序与 edge-tts 协议一致）
        m_ws->sendTextMessage(QStringLiteral(
            "X-Timestamp:%1\r\nContent-Type:application/json; charset=utf-8\r\nPath:speech.config\r\n\r\n"
            "{\"context\":{\"synthesis\":{\"audio\":{\"metadataoptions\":"
            "{\"sentenceBoundaryEnabled\":\"false\",\"wordBoundaryEnabled\":\"false\"},"
            "\"outputFormat\":\"audio-24khz-48kbitrate-mono-mp3\"}}}}").arg(currentGmtStamp()));

        const QString ssml = QStringLiteral(
            "X-RequestId:%1\r\nContent-Type:application/ssml+xml\r\nPath:ssml\r\n\r\n"
            "<speak version=\"1.0\" xmlns=\"http://www.w3.org/2001/10/synthesis\" xml:lang=\"%2\">"
            "<voice name=\"%3\"><prosody rate=\"+0%\">%4</prosody></voice></speak>")
            .arg(QString::fromLatin1(QCryptographicHash::hash(
                                       (m_current.text + QString::number(QDateTime::currentMSecsSinceEpoch()))
                                           .toUtf8(), QCryptographicHash::Md5).toHex().toUpper()),
                 xmlLangFor(m_current.lang), voiceNameFor(m_current.lang), xmlEscape(m_current.text));
        m_ws->sendTextMessage(ssml);
        m_timeout->start();
    });
    connect(m_ws, &QWebSocket::binaryMessageReceived, this, [this](const QByteArray &frame) {
        // 二进制帧：2 字节大端头长 + 头部文本（含 Path:audio），其后是 mp3 分片
        if (frame.size() < 2)
            return;
        const int headerLen = (quint8(frame.at(0)) << 8) | quint8(frame.at(1));
        if (headerLen < 0 || headerLen > frame.size())
            return;
        if (frame.mid(2, headerLen).contains("Path:audio"))
            m_audio.append(frame.mid(2 + headerLen));
    });
    connect(m_ws, &QWebSocket::textMessageReceived, this, [this](const QString &msg) {
        if (msg.contains(QLatin1String("Path:turn.end"))) {
            m_ws->close();
            m_timeout->stop();
            if (m_audio.isEmpty()) {
                finishItem(false, QStringLiteral("Edge 语音服务返回空音频"));
                return;
            }
            startPlayback();
        }
    });
    connect(m_ws, &QWebSocket::errorOccurred, this, [this](QAbstractSocket::SocketError) {
        if (m_busy)
            finishItem(false, QStringLiteral("Edge 语音连接失败：%1").arg(m_ws->errorString()));
    });
    connect(m_timeout, &QTimer::timeout, this, [this] {
        if (m_busy)
            finishItem(false, QStringLiteral("Edge 语音服务超时"));
    });

    connect(m_player, &QMediaPlayer::mediaStatusChanged, this, [this](QMediaPlayer::MediaStatus status) {
        if (status == QMediaPlayer::EndOfMedia) {
            m_playing = false;
            clearTmp();
            if (!m_queue.isEmpty())
                startNext();
            else
                setSpeaking(false);
        }
    });
    connect(m_player, &QMediaPlayer::errorOccurred, this, [this](QMediaPlayer::Error, const QString &msg) {
        if (m_playing)
            finishItem(false, QStringLiteral("音频播放失败：%1").arg(msg));
    });
}

void EdgeTts::speak(const QString &text, const QString &langCode)
{
    m_queue.clear();
    // 打断当前合成/播放，立即开始新条目
    m_ws->abort();
    m_player->stop();
    clearTmp();
    m_busy = false;
    m_playing = false;
    m_timeout->stop();
    m_queue.append({ text, langCode });
    startNext();
}

void EdgeTts::enqueue(const QString &text, const QString &langCode)
{
    m_queue.append({ text, langCode });
    if (!m_speaking)
        startNext();
}

void EdgeTts::stop()
{
    m_queue.clear();
    m_ws->abort();
    m_player->stop();
    clearTmp();
    m_busy = false;
    m_playing = false;
    m_timeout->stop();
    setSpeaking(false);
}

QString EdgeTts::voiceFor(const QString &langCode)
{
    return voiceNameFor(langCode);
}

void EdgeTts::startNext()
{
    if (m_queue.isEmpty()) {
        setSpeaking(false);
        return;
    }
    m_current = m_queue.takeFirst();
    setSpeaking(true);
    synthesize(m_current.text, m_current.lang);
}

void EdgeTts::synthesize(const QString &text, const QString &langCode)
{
    Q_UNUSED(text);
    Q_UNUSED(langCode);
    m_busy = true;
    m_audio.clear();

    // Sec-MS-GEC v2 DRM token：对齐 5 分钟的时间戳 + TrustedClientToken 杂凑
    const std::string gec = EdgeToken::generateSecMsGecV2(
        std::uint64_t(std::time(nullptr)));
    const QString edgeVer = QString::fromLatin1(EdgeToken::kChromiumFullVersion);
    QUrl url(QString::fromLatin1(kWsUrl)
             + QStringLiteral("?TrustedClientToken=%1&Sec-MS-GEC=%2&Sec-MS-GEC-Version=2-%3")
                   .arg(QString::fromLatin1(EdgeToken::kTrustedClientToken),
                        QString::fromStdString(gec), edgeVer));

    QNetworkRequest req(url);
    req.setRawHeader("Origin", "chrome-extension://jdiccldimpdaibmpdkjnbmckianbfold");
    req.setRawHeader("Pragma", "no-cache");
    req.setRawHeader("Cache-Control", "no-cache");
    req.setRawHeader("User-Agent",
                     QStringLiteral("Mozilla/5.0 (Windows NT 10.0; Win64; x64) "
                                    "AppleWebKit/537.36 (KHTML, like Gecko) Chrome/%1.0.0.0 "
                                    "Safari/537.36 Edg/%1.0.0.0")
                         .arg(edgeVer.split(u'.').first()).toUtf8());
    m_ws->open(req);
}

void EdgeTts::startPlayback()
{
    m_busy = false;
    m_playing = true;
    qInfo().noquote() << QStringLiteral("[speech] Edge 在线语音合成成功（%1 字节，%2）")
                             .arg(m_audio.size()).arg(voiceNameFor(m_current.lang));
    // Android 上 QMediaPlayer::setSourceDevice(QBuffer) 常不出声：
    // 把 mp3 写到临时文件，用本地文件 URL 播放（各平台行为一致）。
    clearTmp();
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::TempLocation);
    if (!dir.isEmpty())
        QDir().mkpath(dir);
    m_tmpMp3 = QDir(dir.isEmpty() ? QStringLiteral(".") : dir)
                   .filePath(QStringLiteral("furui_edge_tts.mp3"));
    {
        QFile f(m_tmpMp3);
        if (f.open(QIODevice::WriteOnly)) {
            f.write(m_audio);
            f.close();
        } else {
            qWarning() << "[speech] 无法写入临时语音文件：" << m_tmpMp3;
        }
    }
    m_player->setSource(QUrl::fromLocalFile(m_tmpMp3));
    m_player->play();
}

void EdgeTts::clearTmp()
{
    if (m_tmpMp3.isEmpty())
        return;
    m_player->setSource(QUrl());
    QFile::remove(m_tmpMp3);
    m_tmpMp3.clear();
}

void EdgeTts::finishItem(bool success, const QString &reason)
{
    m_busy = false;
    m_timeout->stop();
    m_ws->abort();
    m_audio.clear();
    m_queue.clear();   // 失败即终止队列，避免连续报错刷屏
    if (!success) {
        setSpeaking(false);
        emit failed(m_current.text, reason);
        return;
    }
    if (!m_queue.isEmpty())
        startNext();
    else
        setSpeaking(false);
}

void EdgeTts::setSpeaking(bool on)
{
    if (m_speaking == on)
        return;
    m_speaking = on;
    emit speakingChanged();
}
