#pragma once

#include <QQuickAsyncImageProvider>

// Image provider that fetches remote pictures through HttpClient, so QML
// images benefit from the IPv4-first connection logic instead of stalling on
// QNetworkAccessManager's sequential address handling.  Ids are percent
// encoded absolute http(s) URLs.
class NetImageProvider : public QQuickAsyncImageProvider
{
public:
    QQuickImageResponse *requestImageResponse(const QString &id,
                                              const QSize &requestedSize) override;
};
