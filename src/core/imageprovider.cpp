#include "imageprovider.h"

#include "httpclient.h"

#include <QBuffer>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QImageReader>
#include <QQuickTextureFactory>
#include <QSaveFile>
#include <QStandardPaths>
#include <QTimer>
#include <QUrl>

namespace {

QString cacheDirectory()
{
    static QString dir;
    if (dir.isEmpty()) {
        dir = QStandardPaths::writableLocation(QStandardPaths::CacheLocation)
                + QStringLiteral("/images");
        QDir().mkpath(dir);
    }
    return dir;
}

QString cacheFileFor(const QString &url)
{
    const QByteArray hash = QCryptographicHash::hash(url.toUtf8(), QCryptographicHash::Sha1)
                                .toHex();
    return cacheDirectory() + QLatin1Char('/') + QString::fromLatin1(hash)
            + QStringLiteral(".img");
}

// 磁盘缓存上限 80MB，超过后按访问时间从旧到新删到 60MB。网络图片每次都
// 重新下载既费流量，首屏也会被几十张原图拖慢。
void pruneCache()
{
    static int writes = 0;
    if (++writes % 40 != 0)
        return;

    QDir dir(cacheDirectory());
    const QFileInfoList files = dir.entryInfoList(QDir::Files, QDir::Time); // 新 → 旧
    qint64 total = 0;
    for (const QFileInfo &info : files)
        total += info.size();

    constexpr qint64 kMaxBytes = 80LL * 1024 * 1024;
    constexpr qint64 kKeepBytes = 60LL * 1024 * 1024;
    if (total <= kMaxBytes)
        return;
    for (int i = files.size() - 1; i >= 0 && total > kKeepBytes; --i) {
        total -= files.at(i).size();
        QFile::remove(files.at(i).absoluteFilePath());
    }
}

void saveToCache(const QString &url, const QByteArray &data)
{
    if (data.isEmpty() || data.size() > 12 * 1024 * 1024)
        return;
    QSaveFile file(cacheFileFor(url));
    if (!file.open(QIODevice::WriteOnly))
        return;
    if (file.write(data) != data.size() || !file.commit())
        return;
    pruneCache();
}

QImage decodeImage(const QByteArray &data, const QSize &requestedSize)
{
    QBuffer buffer;
    buffer.setData(data);
    if (!buffer.open(QIODevice::ReadOnly))
        return {};

    QImageReader reader(&buffer);
    reader.setAutoTransform(true);
    const QSize original = reader.size();
    const bool wantsThumb = requestedSize.width() > 0 && requestedSize.height() > 0;
    if (wantsThumb && original.isValid() && !original.isEmpty()) {
        const QSize target = original.scaled(requestedSize, Qt::KeepAspectRatio);
        // 只缩小不放大；放大交给 QML 渲染，避免把小图解码成大图。
        if (target.width() < original.width() || target.height() < original.height())
            reader.setScaledSize(target);
    }

    QImage image = reader.read();
    if (image.isNull() && wantsThumb)
        image = QImage::fromData(data);
    if (!image.isNull() && wantsThumb) {
        if (image.width() > requestedSize.width() || image.height() > requestedSize.height())
            image = image.scaled(requestedSize, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    }
    return image;
}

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
        const QString cached = cacheFileFor(m_url);
        QFile file(cached);
        if (file.open(QIODevice::ReadOnly)) {
            const QByteArray data = file.readAll();
            file.close();
            m_image = decodeImage(data, m_requestedSize);
            if (!m_image.isNull()) {
                emit finished();
                return;
            }
            // 缓存文件损坏/格式变化：删掉后重新走网络。
            QFile::remove(cached);
        }

        HttpClient::instance()->get(m_url, [this](const HttpClient::Reply &reply) {
            if (reply.ok()) {
                saveToCache(m_url, reply.body);
                m_image = decodeImage(reply.body, m_requestedSize);
            }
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
