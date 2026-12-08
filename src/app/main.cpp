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

public:
    explicit AppNavigationBridge(const QString &initialPage, QObject *parent = nullptr)
        : QObject(parent)
        , m_initialPage(initialPage)
    {
    }

    QString initialPage() const { return m_initialPage; }

    void requestNavigate(const QString &page)
    {
        Q_EMIT navigateRequested(page);
    }

Q_SIGNALS:
    void navigateRequested(const QString &page);

private:
    QString m_initialPage;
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
    parser.addOption(pageOpt);
    parser.process(app);
    aboutData.processCommandLine(&parser);

    const QString initialPage = parser.value(pageOpt).trimmed().toLower();
    AppNavigationBridge navBridge(initialPage);

    KDBusService service(KDBusService::Unique);

    QQmlApplicationEngine engine;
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
                         subParser.addOption(pOpt);
                         subParser.parse(arguments);
                         const QString target = subParser.value(pOpt).trimmed().toLower();
                         if (!target.isEmpty()) {
                             navBridge.requestNavigate(target);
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
