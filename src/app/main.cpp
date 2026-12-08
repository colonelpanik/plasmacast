#include "TileImageProvider.h"

#include <KAboutData>
#include <KDBusService>
#include <KIconTheme>
#include <KLocalizedString>

#include <QCommandLineOption>
#include <QCommandLineParser>
#include <QGuiApplication>
#include <QIcon>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QtWebEngineQuick/QtWebEngineQuick>

class AppNavigationBridge : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString initialPage READ initialPage CONSTANT)
    Q_PROPERTY(QString initialLayer READ initialLayer CONSTANT)

public:
    explicit AppNavigationBridge(const QString &initialPage,
                                 const QString &initialLayer,
                                 QObject *parent = nullptr)
        : QObject(parent)
        , m_initialPage(initialPage)
        , m_initialLayer(initialLayer)
    {
    }

    QString initialPage() const { return m_initialPage; }
    QString initialLayer() const { return m_initialLayer; }

    void requestNavigate(const QString &page, const QString &layer = QString())
    {
        Q_EMIT navigateRequested(page, layer);
    }

Q_SIGNALS:
    void navigateRequested(const QString &page, const QString &layer);

private:
    QString m_initialPage;
    QString m_initialLayer;
};

int main(int argc, char *argv[])
{
    QtWebEngineQuick::initialize();
    KIconTheme::initTheme();

    QGuiApplication app(argc, argv);
    KLocalizedString::setApplicationDomain("plasmacast");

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
    parser.addOption(pageOpt);
    parser.addOption(layerOpt);
    parser.process(app);
    aboutData.processCommandLine(&parser);

    const QString initialPage = parser.value(pageOpt).trimmed().toLower();
    const QString initialLayer = parser.value(layerOpt).trimmed().toLower();
    AppNavigationBridge navBridge(initialPage, initialLayer);

    KDBusService service(KDBusService::Unique);

    QQmlApplicationEngine engine;
#ifdef PLASMACAST_INSTALL_QMLDIR
    engine.addImportPath(QStringLiteral(PLASMACAST_INSTALL_QMLDIR));
#endif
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
                         subParser.addOption(pOpt);
                         subParser.addOption(lOpt);
                         subParser.parse(arguments);
                         const QString target = subParser.value(pOpt).trimmed().toLower();
                         const QString targetLayer = subParser.value(lOpt).trimmed().toLower();
                         if (!target.isEmpty() || !targetLayer.isEmpty()) {
                             navBridge.requestNavigate(target, targetLayer);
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
