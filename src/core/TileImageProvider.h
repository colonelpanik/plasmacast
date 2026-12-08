#pragma once

#include <QCache>
#include <QImage>
#include <QMutex>
#include <QObject>
#include <QQuickAsyncImageProvider>
#include <QString>

class QNetworkAccessManager;
class QNetworkDiskCache;

namespace PlasmaCast {

class TileEventNotifier : public QObject {
    Q_OBJECT

public:
    explicit TileEventNotifier(QObject *parent = nullptr)
        : QObject(parent)
    {
    }

Q_SIGNALS:
    void hostRateLimited(const QString &host, int retryAfterSeconds);
};

class TileImageProvider : public QQuickAsyncImageProvider {
public:
    TileImageProvider();
    ~TileImageProvider() override;

    QQuickImageResponse *requestImageResponse(const QString &id,
                                              const QSize &requestedSize) override;

    static void clearMemoryCache();
    static TileEventNotifier *notifier();

private:
    QNetworkAccessManager *m_nam = nullptr;
    QNetworkDiskCache *m_diskCache = nullptr;
};

} // namespace PlasmaCast
