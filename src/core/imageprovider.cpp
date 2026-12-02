#include "imageprovider.h"

#include "httpclient.h"

#include <QImage>
#include <QQuickTextureFactory>
#include <QTimer>

namespace {

class NetImageResponse : public QQuickImageResponse
{
public:
    NetImageResponse(const QString &url, const QSize &requestedSize)
        : m_url(url), m_requestedSize(requestedSize)
    {
    }

    QQuickTextureFactory *textureFactory() const override
    {
        return QQuickTextureFactory::textureFactoryForImage(m_image);
    }

    void start()
    {
        HttpClient::instance()->get(m_url, [this](const HttpClient::Reply &reply) {
            if (reply.ok())
                m_image.loadFromData(reply.body);
            if (!m_image.isNull() && m_requestedSize.width() > 0
                    && m_requestedSize.height() > 0)
                m_image = m_image.scaled(m_requestedSize, Qt::KeepAspectRatio,
                                         Qt::SmoothTransformation);
            emit finished();
        }, 20000);
    }

private:
    QString m_url;
    QSize m_requestedSize;
    QImage m_image;
};

} // namespace

QQuickImageResponse *NetImageProvider::requestImageResponse(const QString &id,
                                                            const QSize &requestedSize)
{
    auto *response = new NetImageResponse(QUrl::fromPercentEncoding(id.toUtf8()),
                                          requestedSize);
    QTimer::singleShot(0, response, &NetImageResponse::start);
    return response;
}
