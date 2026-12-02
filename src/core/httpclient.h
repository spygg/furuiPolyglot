#pragma once

#include <QByteArray>
#include <QJsonObject>
#include <QObject>
#include <QString>
#include <functional>

// Small async HTTP facade used by every backend object.  Callbacks always
// run on the GUI thread.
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
    friend class HttpJob;
    void start(const QString &method, const QString &url, const QByteArray &body,
               const QList<QPair<QByteArray, QByteArray>> &headers,
               Callback callback, int timeoutMs, int redirects);
};
