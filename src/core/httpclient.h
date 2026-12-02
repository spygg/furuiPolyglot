#pragma once

#include <QByteArray>
#include <QJsonObject>
#include <QObject>
#include <QString>
#include <QThread>
#include <QVariantMap>
#include <functional>
#include <memory>

class HttpJob;

// Small async HTTP facade used by every backend object.  Callbacks always
// run on the GUI thread.
//
// All exchanges (DNS, socket, TLS) live on a dedicated network thread, never
// on the GUI thread: on Android (Qt 6.11 / Android 14 实测), aborting or
// destroying a QSslSocket in any state permanently breaks the owning thread's
// event dispatcher — timer events keep firing but posted events are silently
// dropped — so sockets are never aborted nor destroyed, only orphaned at
// terminal paths.  Timeouts are enforced by single-shot timers on the network
// thread (the timer path is immune to that breakage), and job lifetime is
// managed by self-ownership released via a queued event.
//
// Connections are opened directly on a resolved IPv4 address (TLS peer-name
// verification is kept via setPeerVerifyName) so requests do not stall for
// tens of seconds on networks where IPv6 is announced by DNS but silently
// dropped, a case QNetworkAccessManager handles poorly (it walks addresses
// sequentially and waits out the TCP SYN timeout on each).
class HttpClient : public QObject
{
    Q_OBJECT

public:
    struct Reply {
        int status = 0;
        QByteArray body;
        QString error;
        QJsonObject json;
        // Response headers with lower-cased names (e.g. "content-range").
        QVariantMap headers;

        bool ok() const { return error.isEmpty() && status >= 200 && status < 300; }
    };

    using Callback = std::function<void(const Reply &)>;

    static HttpClient *instance();

    void request(const QString &method,
                 const QString &url,
                 const QByteArray &body,
                 const QList<QPair<QByteArray, QByteArray>> &headers,
                 Callback callback,
                 int timeoutMs = 15000);

    void get(const QString &url, Callback callback, int timeoutMs = 15000);
    void get(const QString &url,
             const QList<QPair<QByteArray, QByteArray>> &headers,
             Callback callback,
             int timeoutMs = 15000);
    void getJson(const QString &url, Callback callback, int timeoutMs = 15000);

    static QString urlEncode(const QString &text);

signals:
    void errorOccurred(const QString &message);

private:
    explicit HttpClient(QObject *parent = nullptr);
    ~HttpClient() override;
    friend class HttpJob;
    void start(const QString &method, const QString &url, const QByteArray &body,
               const QList<QPair<QByteArray, QByteArray>> &headers,
               Callback callback, int timeoutMs, int redirects);

    void beginJob(Callback callback, const QString &method, const QString &url,
                  const QByteArray &body,
                  const QList<QPair<QByteArray, QByteArray>> &headers,
                  int timeoutMs, int redirects);
    QThread *m_netThread = nullptr;
    QObject *m_netWorker = nullptr;
};
