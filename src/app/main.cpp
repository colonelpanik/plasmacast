#include "HttpUtils.h"
#include "TileCache.h"
#include "TileImageProvider.h"

#include <KAboutData>
#include <KDBusService>
#include <KIconTheme>
#include <KLocalizedString>

#include <QBuffer>
#include <QCommandLineOption>
#include <QCommandLineParser>
#include <QDir>
#include <QGuiApplication>
#include <QIcon>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPointer>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QtWebEngineCore/QWebEngineUrlRequestJob>
#include <QtWebEngineCore/QWebEngineUrlScheme>
#include <QtWebEngineCore/QWebEngineUrlSchemeHandler>
#include <QtWebEngineQuick/QQuickWebEngineProfile>
#include <QtWebEngineQuick/QtWebEngineQuick>

class TileCacheSchemeHandler : public QWebEngineUrlSchemeHandler {
    Q_OBJECT

public:
    explicit TileCacheSchemeHandler(QObject *parent = nullptr)
        : QWebEngineUrlSchemeHandler(parent)
        , m_nam(new QNetworkAccessManager(this))
    {
    }

    void requestStarted(QWebEngineUrlRequestJob *job) override
    {
        if (!job) {
            return;
        }
        const QString encoded = job->requestUrl().path().mid(1); // strip leading '/'
        const QString targetUrl = QString::fromUtf8(
            QByteArray::fromBase64(encoded.toLatin1(), QByteArray::Base64UrlEncoding));
        if (targetUrl.isEmpty()
            || (!targetUrl.startsWith(QStringLiteral("https://"))
                && !targetUrl.startsWith(QStringLiteral("http://")))) {
            job->fail(QWebEngineUrlRequestJob::UrlInvalid);
            return;
        }

        // 1. Check shared RAM + TTL persistent disk cache first (0ms hit!)
        QByteArray mime;
        const QByteArray cached = PlasmaCast::TileCache::get(targetUrl, &mime);
        if (!cached.isEmpty()) {
            auto *buf = new QBuffer(job);
            buf->setData(cached);
            buf->open(QIODevice::ReadOnly);
            job->reply(mime.isEmpty() ? QByteArrayLiteral("image/png") : mime, buf);
            return;
        }

        // 2. Cache miss -> fetch over network, validate image magic bytes, store with per-layer TTL
        QNetworkReply *reply = m_nam->get(PlasmaCast::HttpUtils::makeRequest(QUrl(targetUrl)));
        QPointer<QWebEngineUrlRequestJob> safeJob(job);

        connect(job, &QObject::destroyed, reply, [reply]() {
            if (reply->isRunning()) {
                reply->abort();
            }
        });

        connect(reply, &QNetworkReply::finished, this, [reply, safeJob, targetUrl]() {
            reply->deleteLater();
            if (!safeJob) {
                return;
            }
            if (reply->error() != QNetworkReply::NoError) {
                safeJob->fail(QWebEngineUrlRequestJob::RequestFailed);
                return;
            }
            const QByteArray raw = reply->readAll();
            QByteArray mimeType;
            if (!PlasmaCast::TileCache::looksLikeValidImage(raw, &mimeType)) {
                safeJob->fail(QWebEngineUrlRequestJob::RequestFailed);
                return;
            }
            PlasmaCast::TileCache::put(targetUrl, raw);
            auto *buf = new QBuffer(safeJob.data());
            buf->setData(raw);
            buf->open(QIODevice::ReadOnly);
            safeJob->reply(mimeType, buf);
        });
    }

private:
    QNetworkAccessManager *m_nam = nullptr;
};

class AppNavigationBridge : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString initialPage READ initialPage CONSTANT)
    Q_PROPERTY(QString initialLayer READ initialLayer CONSTANT)
    Q_PROPERTY(bool initialAutoplay READ initialAutoplay CONSTANT)

public:
    explicit AppNavigationBridge(const QString &initialPage,
                                 const QString &initialLayer,
                                 bool initialAutoplay = false,
                                 QObject *parent = nullptr)
        : QObject(parent)
        , m_initialPage(initialPage)
        , m_initialLayer(initialLayer)
        , m_initialAutoplay(initialAutoplay)
    {
    }

    QString initialPage() const { return m_initialPage; }
    QString initialLayer() const { return m_initialLayer; }
    bool initialAutoplay() const { return m_initialAutoplay; }

    void requestNavigate(const QString &page, const QString &layer = QString(), bool autoplay = false)
    {
        Q_EMIT navigateRequested(page, layer, autoplay);
    }

Q_SIGNALS:
    void navigateRequested(const QString &page, const QString &layer, bool autoplay);

private:
    QString m_initialPage;
    QString m_initialLayer;
    bool m_initialAutoplay = false;
};

int main(int argc, char *argv[])
{
    // Register persistent TTL-cached tile scheme BEFORE initializing QtWebEngine
    QWebEngineUrlScheme tileScheme(QByteArrayLiteral("plasmacast-tile"));
    tileScheme.setSyntax(QWebEngineUrlScheme::Syntax::Host);
    tileScheme.setFlags(QWebEngineUrlScheme::SecureScheme
                        | QWebEngineUrlScheme::LocalAccessAllowed
                        | QWebEngineUrlScheme::CorsEnabled
                        | QWebEngineUrlScheme::FetchApiAllowed);
    QWebEngineUrlScheme::registerScheme(tileScheme);

    QtWebEngineQuick::initialize();
    KIconTheme::initTheme();

    QGuiApplication app(argc, argv);
    KLocalizedString::setApplicationDomain("plasmacast");

    PlasmaCast::TileCache::scheduleStartupPrune();
    auto *tileSchemeHandler = new TileCacheSchemeHandler(&app);
    QQuickWebEngineProfile::defaultProfile()->installUrlSchemeHandler(
        QByteArrayLiteral("plasmacast-tile"), tileSchemeHandler);

    if (qEnvironmentVariableIsEmpty("QT_QUICK_CONTROLS_STYLE")) {
        QQuickStyle::setStyle(QStringLiteral("org.kde.desktop"));
    }

    KAboutData aboutData(
        QStringLiteral("plasmacast"),
        i18n("PlasmaCast"),
        QStringLiteral("1.0.0"),
        i18n("KDE 6 Plasma weather forecast and animated moving radar suite"),
        KAboutLicense::GPL_V3,
        i18n("© 2026 PlasmaCast Contributors"));
    aboutData.setOrganizationDomain("colonelpanik.org");
    aboutData.setDesktopFileName(QStringLiteral("org.colonelpanik.plasmacast"));
    KAboutData::setApplicationData(aboutData);
    QGuiApplication::setWindowIcon(QIcon::fromTheme(QStringLiteral("weather-few-clouds")));

    QCommandLineParser parser;
    aboutData.setupCommandLine(&parser);
    QCommandLineOption pageOpt(QStringList{QStringLiteral("p"), QStringLiteral("page")},
                               i18n("Initial page to open (dashboard, maps, cities, settings)"),
                               QStringLiteral("page"),
                               QStringLiteral("dashboard"));
    QCommandLineOption layerOpt(QStringList{QStringLiteral("l"), QStringLiteral("layer")},
                                i18n("Initial map layer (radar, satellite, lightning, wind, pressure, temp, aqi, dust)"),
                                QStringLiteral("layer"),
                                QString());
    QCommandLineOption autoplayOpt(QStringList{QStringLiteral("autoplay")},
                                   i18n("Automatically start map timeline playback"));
    parser.addOption(pageOpt);
    parser.addOption(layerOpt);
    parser.addOption(autoplayOpt);
    parser.process(app);
    aboutData.processCommandLine(&parser);

    const QString initialPage = parser.value(pageOpt).trimmed().toLower();
    const QString initialLayer = parser.value(layerOpt).trimmed().toLower();
    const bool initialAutoplay = parser.isSet(autoplayOpt);
    AppNavigationBridge navBridge(initialPage, initialLayer, initialAutoplay);

    KDBusService service(KDBusService::Unique);

    QQmlApplicationEngine engine;
#ifdef PLASMACAST_INSTALL_QMLDIR
    engine.addImportPath(QStringLiteral(PLASMACAST_INSTALL_QMLDIR));
#endif
    // When launched directly from a build directory (e.g. build/bin/plasmacast),
    // prefer the freshly built sibling ../qml directory over an older installed module.
    const QString buildQmlDir = QDir::cleanPath(
        QCoreApplication::applicationDirPath() + QStringLiteral("/../qml"));
    if (QDir(buildQmlDir).exists()) {
        engine.addImportPath(buildQmlDir);
    }
    engine.addImageProvider(QStringLiteral("plasmacasttiles"), new PlasmaCast::TileImageProvider());
    engine.rootContext()->setContextProperty(QStringLiteral("appNavBridge"), &navBridge);

    QObject::connect(&service,
                     &KDBusService::activateRequested,
                     &app,
                     [&navBridge, &engine](const QStringList &arguments, const QString &) {
                         QCommandLineParser subParser;
                         QCommandLineOption pOpt(
                             QStringList{QStringLiteral("p"), QStringLiteral("page")},
                             QStringLiteral("page"),
                             QStringLiteral("page"),
                             QStringLiteral("dashboard"));
                         QCommandLineOption lOpt(
                             QStringList{QStringLiteral("l"), QStringLiteral("layer")},
                             QStringLiteral("layer"),
                             QStringLiteral("layer"),
                             QString());
                         QCommandLineOption aOpt(
                             QStringList{QStringLiteral("autoplay")},
                             QStringLiteral("autoplay"));
                         subParser.addOption(pOpt);
                         subParser.addOption(lOpt);
                         subParser.addOption(aOpt);
                         subParser.parse(arguments);
                         const QString target = subParser.value(pOpt).trimmed().toLower();
                         const QString targetLayer = subParser.value(lOpt).trimmed().toLower();
                         const bool autoplay = subParser.isSet(aOpt);
                         if (!target.isEmpty() || !targetLayer.isEmpty() || autoplay) {
                             navBridge.requestNavigate(target, targetLayer, autoplay);
                         }
                         const auto roots = engine.rootObjects();
                         if (!roots.isEmpty()) {
                             if (auto *win = qobject_cast<QQuickWindow *>(roots.first())) {
                                 win->raise();
                                 win->requestActivate();
                             }
                         }
                     });

    engine.loadFromModule(QStringLiteral("org.colonelpanik.plasmacast.app"), QStringLiteral("Main"));
    if (engine.rootObjects().isEmpty()) {
        return -1;
    }

    return app.exec();
}

#include "main.moc"
