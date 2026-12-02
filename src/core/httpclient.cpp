#include "httpclient.h"

#include <QAbstractSocket>
#include <QHostAddress>
#include <QHostInfo>
#include <QJsonDocument>
#include <QSslSocket>
#include <QTcpSocket>
#include <QTimer>
#include <QUrl>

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

int statusOf(const QByteArray &headerBlock)
{
    const int space = headerBlock.indexOf(' ');
    if (!headerBlock.startsWith("HTTP/") || space < 0)
        return 0;
    return headerBlock.mid(space + 1, 3).toInt();
}

} // namespace

// One in-flight HTTP exchange: DNS -> socket -> request -> response.  Lives
// until the callback fires (or a redirect re-issues the request).  Jobs are
// self-contained and parentless: they run on whichever thread issued the
// request (GUI thread or QQuickPixmapReader for image fetches), whose event
// loop drives the socket signals for the whole exchange.
class HttpJob : public QObject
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
        m_timer = new QTimer(this);
        m_timer->setSingleShot(true);
        if (timeoutMs > 0) {
            m_timer->setInterval(timeoutMs);
            connect(m_timer, &QTimer::timeout, this, [this] {
                fail(QStringLiteral("请求超时"));
            });
            m_timer->start();
        }

        QHostInfo::lookupHost(m_url.host(), this, [this](const QHostInfo &info) {
            if (m_done)
                return;
            if (info.error() != QHostInfo::NoError || info.addresses().isEmpty()) {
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
            openSocket(address);
        });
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

    void parseResponse()
    {
        m_done = true;
        m_timer->stop();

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
                    deleteLater();
                    return;
                }
            }
        }

        HttpClient::Reply reply;
        reply.status = code;
        reply.body = payload;
        const QJsonDocument doc = QJsonDocument::fromJson(reply.body);
        if (doc.isObject())
            reply.json = doc.object();
        if (m_callback)
            m_callback(reply);
        deleteLater();
    }

    void fail(const QString &message)
    {
        if (m_done)
            return;
        m_done = true;
        m_timer->stop();
        if (m_socket)
            m_socket->abort();
        HttpClient::Reply reply;
        reply.error = message;
        emit m_client->errorOccurred(message);
        if (m_callback)
            m_callback(reply);
        deleteLater();
    }

    HttpClient *m_client;
    QByteArray m_method;
    QUrl m_url;
    QByteArray m_body;
    QList<QPair<QByteArray, QByteArray>> m_headers;
    HttpClient::Callback m_callback;
    int m_timeoutMs = 0;
    int m_redirects = 0;
    QTimer *m_timer = nullptr;
    QAbstractSocket *m_socket = nullptr;
    QByteArray m_buffer;
    bool m_done = false;
};

HttpClient::HttpClient(QObject *parent)
    : QObject(parent)
{
}

HttpClient *HttpClient::instance()
{
    static HttpClient self;
    return &self;
}

QString HttpClient::urlEncode(const QString &text)
{
    return QString::fromLatin1(QUrl::toPercentEncoding(text));
}

void HttpClient::request(const QString &method, const QString &url,
                         const QByteArray &body,
                         const QList<QPair<QByteArray, QByteArray>> &headers,
                         Callback callback, int timeoutMs)
{
    start(method, url, body, headers, std::move(callback), timeoutMs, 0);
}

void HttpClient::start(const QString &method, const QString &url,
                       const QByteArray &body,
                       const QList<QPair<QByteArray, QByteArray>> &headers,
                       Callback callback, int timeoutMs, int redirects)
{
    new HttpJob(this, method, url, body, headers, std::move(callback), timeoutMs,
                redirects);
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
