#include "TileImageProvider.h"

#include <QQmlEngine>
#include <QQmlEngineExtensionPlugin>

extern void qml_register_types_org_colonelpanik_plasmacast_core();
Q_GHS_KEEP_REFERENCE(qml_register_types_org_colonelpanik_plasmacast_core)

class PlasmaCastCorePlugin : public QQmlEngineExtensionPlugin {
    Q_OBJECT
    Q_PLUGIN_METADATA(IID QQmlEngineExtensionInterface_iid)

public:
    PlasmaCastCorePlugin(QObject *parent = nullptr)
        : QQmlEngineExtensionPlugin(parent)
    {
        volatile auto registration = &qml_register_types_org_colonelpanik_plasmacast_core;
        Q_UNUSED(registration);
    }

    void initializeEngine(QQmlEngine *engine, const char *uri) override
    {
        Q_UNUSED(uri);
        if (engine && !engine->imageProvider(QStringLiteral("plasmacasttiles"))) {
            engine->addImageProvider(QStringLiteral("plasmacasttiles"),
                                     new PlasmaCast::TileImageProvider());
        }
    }
};

#include "PlasmaCastCorePlugin.moc"
