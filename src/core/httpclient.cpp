#include "httpclient.h"

#include <QAbstractSocket>
#include <QHostAddress>
#include <QHostInfo>
#include <QJsonDocument>
#include <QSslSocket>
#include <QTcpSocket>
#include <QThread>
#include <QTimer>
#include <QUrl>

// UN 等站点的 CDN 无视 Accept-Encoding: identity 强制返回 gzip，裸字节
// 交给 QXmlStreamReader 只会得到空文档。用 zlib 自动识别 gzip/zlib 两种
// 封装解压；两端工具链都自带 zlib（MinGW libz.a / Android NDK libz.so）。
#include <zlib.h>

namespace {

const char *kUserAgent = "Mozilla/5.0 (Windows NT 10.0; Win64; x64) "
                         "AppleWebKit/537.36 (KHTML, like Gecko) "
                         "Chrome/122.0 Safari/537.36 FuruiFrench/1.0";

QByteArray decodeChunked(const QByteArray &body)
{
    QByteArray out;
    int pos = 0;
    while (pos < body.size()) {
        const int lineEnd = body.indexOf("\r\n", pos);
        if (lineEnd < 0)
            return body;
        const QByteArray sizeLine = body.mid(pos, lineEnd - pos);
        const int semi = sizeLine.indexOf(';');
        bool ok = false;
        const int chunkSize = int((semi >= 0 ? sizeLine.left(semi) : sizeLine)
                                      .trimmed().toLongLong(&ok, 16));
        if (!ok || chunkSize < 0)
            return body;
        pos = lineEnd + 2;
        const int take = qMin(chunkSize, body.size() - pos);
        out += body.mid(pos, take);
        pos += take + 2; // trailing CRLF
        if (chunkSize == 0)
            break;
    }
    return out;
}

QByteArray headerValue(const QByteArray &headerBlock, const char *name)
{
    const QList<QByteArray> lines = headerBlock.split('\n');
    for (const QByteArray &line : lines) {
        const int colon = line.indexOf(':');
        if (colon <= 0)
            continue;
        if (line.left(colon).trimmed().compare(name, Qt::CaseInsensitive) == 0)
            return line.mid(colon + 1).trimmed();
    }
    return {};
}

// gzip（RFC 1952）/ zlib（RFC 1950）统一解压。inflateInit2 的 windowBits
// 取 15+32 让 zlib 自动探测封装，两种都能解；既兼容 UN 的强制 gzip，也
// 兼容少见的 zlib 编码。返回空表示数据无效或不是压缩流，调用方保留原样。
QByteArray inflateBody(const QByteArray &data)
{
    if (data.size() < 2)
        return {};
    z_stream stream{};
    if (inflateInit2(&stream, 15 + 32) != Z_OK)
        return {};
    stream.next_in = reinterpret_cast<Bytef *>(const_cast<char *>(data.constData()));
    stream.avail_in = static_cast<uInt>(data.size());

    QByteArray out;
    char buffer[16384];
    int status = Z_OK;
    while (status == Z_OK) {
        stream.next_out = reinterpret_cast<Bytef *>(buffer);
        stream.avail_out = static_cast<uInt>(sizeof(buffer));
        status = inflate(&stream, Z_NO_FLUSH);
        const int produced = int(sizeof(buffer)) - int(stream.avail_out);
        if (produced > 0)
            out.append(buffer, produced);
        if (status == Z_BUF_ERROR && produced == 0)
            break; // 没有进展，避免死循环
    }
    const bool ok = (status == Z_STREAM_END);
    inflateEnd(&stream);
    return ok ? out : QByteArray();
}

int statusOf(const QByteArray &headerBlock)
{
    const int space = headerBlock.indexOf(' ');
    if (!headerBlock.startsWith("HTTP/") || space < 0)
        return 0;
    return headerBlock.mid(space + 1, 3).toInt();
}

} // namespace

// One in-flight HTTP exchange: DNS -> socket -> request -> response.  The job
// is created on and lives its whole life (socket, timeout, destruction) on
// HttpClient's network thread.
//
// Android (Qt 6.11 / Android 14 实测)：abort 或析构任何状态的 socket 都会
// 永久破坏所在线程事件分发器的唤醒机制——定时器照常触发，posted 事件从此
// 全部静默丢失（卡死的 TLS 握手 socket 表现最明显）。因此本类立下两条
// 铁律：socket 永不 abort、永不销毁——终态一律断开信号、脱离对象树后
// 孤儿化（每个 socket 数 KB，换分发器存活）；超时走 QTimer singleShot
// （定时器路径对此免疫），不走 posted 投递。
//
// 生命周期：作业自持有 shared_ptr（m_self），终态时把自持所有权队列化回
// 本线程释放；释放事件析构发生在事件处理帧之外，绝不在 socket 信号或
// 定时器回调的调用栈内销毁自身。
class HttpJob : public QObject, public std::enable_shared_from_this<HttpJob>
{
public:
    HttpJob(HttpClient *client, const QString &method, const QString &urlStr,
            const QByteArray &body,
            const QList<QPair<QByteArray, QByteArray>> &headers,
            HttpClient::Callback callback, int timeoutMs, int redirects)
        : QObject(nullptr), m_client(client), m_method(method.toUpper().toUtf8()),
          m_url(urlStr), m_body(body), m_headers(headers),
          m_callback(std::move(callback)), m_timeoutMs(timeoutMs),
          m_redirects(redirects)
    {
        if (m_timeoutMs > 0)
            QTimer::singleShot(m_timeoutMs, this, [this] { timeout(); });
        QHostInfo::lookupHost(m_url.host(), this, [this](const QHostInfo &info) {
            if (m_done)
                return;
            if (info.error() != QHostInfo::NoError || info.addresses().isEmpty()) {
                qWarning().noquote() << QStringLiteral("[http] DNS 失败 %1: %2")
                                            .arg(m_url.host(), info.errorString());
                fail(QStringLiteral("DNS 解析失败: %1").arg(m_url.host()));
                return;
            }
            QString address;
            for (const QHostAddress &a : info.addresses()) {
                if (a.protocol() == QAbstractSocket::IPv4Protocol) {
                    address = a.toString();
                    break;
                }
            }
            if (address.isEmpty())
                address = info.addresses().first().toString();
            qDebug().noquote() << QStringLiteral("[http] %1 -> %2 (%3 条记录)")
                                      .arg(m_url.host(), address)
                                      .arg(info.addresses().size());
            openSocket(address);
        });
    }

    void timeout()
    {
        fail(QStringLiteral("请求超时"));
    }

    // beginJob 在网络线程创建完 shared_ptr 后调用，交接自持所有权
    void arm()
    {
        m_self = shared_from_this();
    }

private:
    void openSocket(const QString &address)
    {
        const bool secure = m_url.scheme() == QStringLiteral("https");
        if (secure) {
            auto *ssl = new QSslSocket(this);
            m_socket = ssl;
            ssl->setPeerVerifyName(m_url.host());
            connect(ssl, &QSslSocket::encrypted, this, [this] { sendRequest(); });
        } else {
            m_socket = new QTcpSocket(this);
            connect(m_socket, &QAbstractSocket::connected, this, [this] { sendRequest(); });
        }
        connect(m_socket, &QAbstractSocket::readyRead, this, [this] {
            if (!m_done)
                m_buffer += m_socket->readAll();
        });
        connect(m_socket, &QAbstractSocket::disconnected, this, [this] {
            if (!m_done)
                parseResponse();
        });
        connect(m_socket, &QAbstractSocket::errorOccurred, this, [this](QAbstractSocket::SocketError) {
            // A close after a complete response also surfaces as an error on
            // some platforms; ignore once the exchange already delivered.
            if (!m_done && m_socket->state() != QAbstractSocket::ConnectedState
                    && m_buffer.isEmpty())
                fail(m_socket->errorString());
        });

        m_socket->connectToHost(address,
                                m_url.port(secure ? 443 : 80));
        qDebug().noquote() << QStringLiteral("[http] 连接 %1:%2 (%3)")
                                 .arg(address, QString::number(m_url.port(secure ? 443 : 80)),
                                      secure ? QStringLiteral("tls") : QStringLiteral("tcp"));
        if (secure)
            connect(m_socket, &QAbstractSocket::connected, this, [this] {
                qobject_cast<QSslSocket *>(m_socket)->startClientEncryption();
            });
    }

    void sendRequest()
    {
        // FullyEncoded keeps the percent-encoding of path/query intact;
        // the default PrettyDecoded mode would expand escapes into raw
        // bytes and corrupt the request line for non-ASCII text.
        QString target = m_url.path(QUrl::FullyEncoded);
        if (target.isEmpty())
            target = QStringLiteral("/");
        if (m_url.hasQuery())
            target += QStringLiteral("?") + m_url.query(QUrl::FullyEncoded);

        QByteArray req;
        req += m_method + ' ' + target.toUtf8() + " HTTP/1.1\r\n";
        req += QByteArrayLiteral("Host: ") + m_url.host().toUtf8() + hostSuffix() + "\r\n";
        req += QByteArrayLiteral("User-Agent: ") + QByteArrayLiteral(kUserAgent) + "\r\n";
        req += QByteArrayLiteral("Accept: */*\r\n");
        req += QByteArrayLiteral("Accept-Encoding: identity\r\n");
        req += QByteArrayLiteral("Connection: close\r\n");
        for (const auto &header : m_headers)
            req += header.first + ": " + header.second + "\r\n";
        if (!m_body.isEmpty())
            req += QByteArrayLiteral("Content-Length: ")
                   + QByteArray::number(m_body.size()) + "\r\n";
        req += "\r\n";
        req += m_body;
        m_socket->write(req);
    }

    QByteArray hostSuffix() const
    {
        const int port = m_url.port(-1);
        if (port <= 0)
            return {};
        return ":" + QByteArray::number(port);
    }

    void detachSocket()
    {
        if (!m_socket)
            return;
        QObject::disconnect(m_socket, nullptr, this, nullptr);
        m_socket->setParent(nullptr);
#ifdef Q_OS_ANDROID
        // Android 上 abort/析构 socket 会破坏事件分发器（见类注释），
        // 只能脱离对象树后孤儿化，换来分发器存活。
#else
        // 桌面端没有这个问题：每个请求都新建 socket（Connection: close），
        // 不释放的话浏览新闻图片会持续泄漏句柄和内存。
        m_socket->deleteLater();
#endif
        m_socket = nullptr;
    }

    void release()
    {
        // 自持所有权队列化回本线程：事件处理帧之外析构（functor 随事件
        // 对象在 event() 返回后销毁），绝不在 socket 信号或定时器回调栈内
        // delete this。投递若因分发器异常丢失，仅泄漏一个孤儿作业，无害
        QMetaObject::invokeMethod(this, [keep = std::move(m_self)] {},
                                  Qt::QueuedConnection);
    }

    // 回调契约：上层对象都在 GUI 线程，封送回 GUI 线程执行
    void deliverCallback(const HttpClient::Reply &reply)
    {
        HttpClient *client = m_client;
        auto cb = std::move(m_callback);
        QMetaObject::invokeMethod(client,
                                  [cb = std::move(cb), r = reply]() mutable { cb(r); },
                                  Qt::QueuedConnection);
    }

    void parseResponse()
    {
        QByteArray head;
        QByteArray payload;
        int status = 0;
        int headerEnd = m_buffer.indexOf("\r\n\r\n");
        // Skip 1xx interim responses if a server sends any.
        while (headerEnd >= 0) {
            head = m_buffer.left(headerEnd);
            payload = m_buffer.mid(headerEnd + 4);
            status = statusOf(head);
            if (status / 100 == 1) {
                headerEnd = payload.indexOf("\r\n\r\n");
                m_buffer = payload;
            } else {
                break;
            }
        }
        if (status == 0) {
            fail(m_buffer.isEmpty() ? QStringLiteral("连接中断")
                                    : QStringLiteral("无效的 HTTP 响应"));
            return;
        }

        if (headerValue(head, "Transfer-Encoding").toLower().contains("chunked"))
            payload = decodeChunked(payload);

        // 有的 CDN（news.un.org）无视 identity 请求头强制 gzip。按响应头
        // 或魔数判断后解压；解压失败就保留原始字节，交给上层自行报错。
        const bool gzipped = headerValue(head, "Content-Encoding").toLower().contains("gzip")
            || (payload.size() >= 2
                && static_cast<unsigned char>(payload[0]) == 0x1f
                && static_cast<unsigned char>(payload[1]) == 0x8b);
        if (gzipped) {
            const QByteArray inflated = inflateBody(payload);
            if (!inflated.isEmpty())
                payload = inflated;
            else
                qWarning().noquote() << QStringLiteral("[http] gzip 解压失败 %1").arg(m_url.toString());
        }

        const int code = status;
        const bool redirect = (code == 301 || code == 302 || code == 303
                               || code == 307 || code == 308);
        if (redirect && m_redirects < 5) {
            const QByteArray location = headerValue(head, "Location");
            if (!location.isEmpty()) {
                const QUrl target = m_url.resolved(QUrl(QString::fromUtf8(location)));
                const bool safe = target.scheme() == QStringLiteral("https")
                                  || m_url.scheme() == QStringLiteral("http");
                if (target.isValid() && !target.host().isEmpty() && safe) {
                    m_client->start(m_method, target.toString(), m_body, m_headers,
                                    m_callback, m_timeoutMs, m_redirects + 1);
                    finish();
                    return;
                }
            }
        }

        HttpClient::Reply reply;
        reply.status = code;
        reply.body = payload;
        const QList<QByteArray> headerLines = head.split('\n');
        for (int i = 1; i < headerLines.size(); ++i) {
            const int colon = headerLines.at(i).indexOf(':');
            if (colon <= 0)
                continue;
            reply.headers.insert(
                QString::fromLatin1(headerLines.at(i).left(colon).trimmed()).toLower(),
                QString::fromLatin1(headerLines.at(i).mid(colon + 1).trimmed()));
        }
        const QJsonDocument doc = QJsonDocument::fromJson(reply.body);
        if (doc.isObject())
            reply.json = doc.object();
        conclude(reply);
    }

    // 终态收尾：置位完成标记、孤儿化 socket、释放自持所有权。m_done 必须在
    // 这里置位（而非函数入口），否则 fail() 的防重入检查会静默吞掉回调
    void finish()
    {
        m_done = true;
        detachSocket();
        release();
    }

    void conclude(const HttpClient::Reply &reply)
    {
        m_done = true;
        detachSocket();
        if (m_callback)
            deliverCallback(reply);
        release();
    }

    void fail(const QString &message)
    {
        if (m_done)
            return;
        qWarning().noquote() << QStringLiteral("[http] 失败 %1: %2").arg(m_url.toString(), message);
        HttpClient::Reply reply;
        reply.error = message;
        emit m_client->errorOccurred(message);
        conclude(reply);
    }

    HttpClient *m_client;
    QByteArray m_method;
    QUrl m_url;
    QByteArray m_body;
    QList<QPair<QByteArray, QByteArray>> m_headers;
    HttpClient::Callback m_callback;
    int m_timeoutMs = 0;
    int m_redirects = 0;
    QAbstractSocket *m_socket = nullptr;
    QByteArray m_buffer;
    bool m_done = false;
    std::shared_ptr<HttpJob> m_self;
};

HttpClient::HttpClient(QObject *parent)
    : QObject(parent)
{
    // 常驻网络线程承载全部 HTTP 交换（socket 铁律见 HttpJob 类注释：任何
    // 线程碰 socket 的 abort/析构都会永久破坏事件分发器）。单例故意泄漏：
    // 网络线程、worker 与进程同生命周期，避免退出时与静态析构竞争
    m_netThread = new QThread;
    // worker 不能设父对象：父对象亲和 GUI 线程时跨线程父子非法
    m_netWorker = new QObject;
    m_netWorker->moveToThread(m_netThread);
    m_netThread->start();
}

HttpClient *HttpClient::instance()
{
    static HttpClient *self = new HttpClient;
    return self;
}

HttpClient::~HttpClient() = default;

QString HttpClient::urlEncode(const QString &text)
{
    return QString::fromLatin1(QUrl::toPercentEncoding(text));
}

void HttpClient::start(const QString &method, const QString &url,
                       const QByteArray &body,
                       const QList<QPair<QByteArray, QByteArray>> &headers,
                       Callback callback, int timeoutMs, int redirects)
{
    // 作业必须诞生在网络线程（见 HttpJob 类注释），创建排队到该线程执行；
    // 捕获按值拷贝，调用方作用域结束时实参仍有效
    QMetaObject::invokeMethod(m_netWorker,
                              [this, method, url, body, headers,
                               callback = std::move(callback), timeoutMs, redirects]() mutable {
                                  beginJob(std::move(callback), method, url, body,
                                           headers, timeoutMs, redirects);
                              },
                              Qt::QueuedConnection);
}

void HttpClient::beginJob(Callback callback, const QString &method, const QString &url,
                          const QByteArray &body,
                          const QList<QPair<QByteArray, QByteArray>> &headers,
                          int timeoutMs, int redirects)
{
    auto job = std::make_shared<HttpJob>(this, method, url, body, headers,
                                         std::move(callback), timeoutMs, redirects);
    job->arm();
}

void HttpClient::request(const QString &method, const QString &url,
                         const QByteArray &body,
                         const QList<QPair<QByteArray, QByteArray>> &headers,
                         Callback callback, int timeoutMs)
{
    start(method, url, body, headers, std::move(callback), timeoutMs, 0);
}

void HttpClient::get(const QString &url, Callback callback, int timeoutMs)
{
    request(QStringLiteral("GET"), url, {}, {}, std::move(callback), timeoutMs);
}

void HttpClient::get(const QString &url,
                     const QList<QPair<QByteArray, QByteArray>> &headers,
                     Callback callback, int timeoutMs)
{
    request(QStringLiteral("GET"), url, {}, headers, std::move(callback), timeoutMs);
}

void HttpClient::getJson(const QString &url, Callback callback, int timeoutMs)
{
    get(url, std::move(callback), timeoutMs);
}
