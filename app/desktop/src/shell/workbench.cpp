#include <qcodex/measurement/scope.hpp>
#include "workbench.hpp"
#include "workbench_host.hpp"
#include "providers/provider_model.hpp"
#include "games/probe_controller.hpp"
#include "games/library_controller.hpp"
#include "names/dictionary_controller.hpp"
#include "preferences.hpp"
#include "dock_controller.hpp"
#include "viewport_preferences.hpp"
#include "download_preferences.hpp"
#include "update_controller.hpp"
#include "tasks/transfer_tasks.hpp"
#include "catalog/catalog_controller.hpp"
#include "sequence/sequence_controller.hpp"
#include "composition/characters_controller.hpp"
#include "composition/weapons_controller.hpp"
#include "composition/model_configuration.hpp"

#include <QQmlApplicationEngine>
#include <QQmlExtensionPlugin>
#include <QQuickWindow>
#include <QQuickItem>

Q_IMPORT_QML_PLUGIN(QCoDexWorkbenchPlugin)

namespace qcodex::desktop {
    QQuickItem *load_workbench(QQmlApplicationEngine &engine,
        WorkbenchHost &host,
        ProviderModel &providers,
        ProbeController &probe,
        LibraryController &library,
        Preferences &preferences,
        ViewportPreferences &viewport_preferences,
        DownloadPreferences &downloads,
        UpdateController &updater,
        DockController &dock,
        QObject *master_inspector,
        QObject *source_navigation,
        DictionaryController &dictionary,
        NotificationListModel &tasks,
        const QString &version,
        CatalogController *catalog,
        QObject *graphics,
        SequenceController *sequences,
        CharactersController *characters,
        WeaponsController *weapons,
        CatalogController *maps,
        CatalogController *assembly,
        ModelConfigurationController *model_configuration) {
        QCODEX_MEASURE_SCOPE(Desktop::LoadQmlWorkbench);
        engine.setInitialProperties({
            {QStringLiteral("windowHost"), QVariant::fromValue(&host)},
            {QStringLiteral("providerModel"), QVariant::fromValue(&providers)},
            {QStringLiteral("probeController"), QVariant::fromValue(&probe)},
            {QStringLiteral("gameLibrary"), QVariant::fromValue(&library)},
            {QStringLiteral("nameDictionary"), QVariant::fromValue(&dictionary)},
            {QStringLiteral("dockController"), QVariant::fromValue(&dock)},
            {QStringLiteral("sourceNavigation"), QVariant::fromValue(source_navigation)},
            {QStringLiteral("masterInspector"), QVariant::fromValue(master_inspector)},
            {QStringLiteral("preferences"), QVariant::fromValue(&preferences)},
            {QStringLiteral("viewportPreferences"), QVariant::fromValue(&viewport_preferences)},
            {QStringLiteral("downloadPreferences"), QVariant::fromValue(&downloads)},
            {QStringLiteral("updates"), QVariant::fromValue(&updater)},
            {QStringLiteral("transferTasks"), QVariant::fromValue(&tasks)},
            {QStringLiteral("applicationVersion"), version},
            {QStringLiteral("catalogController"), QVariant::fromValue(catalog)},
            {QStringLiteral("mapCatalogController"), QVariant::fromValue(maps)},
            {QStringLiteral("assemblyCatalogController"), QVariant::fromValue(assembly)},
            {QStringLiteral("sequenceEditor"), QVariant::fromValue(sequences)},
            {QStringLiteral("characterRoster"), QVariant::fromValue(characters)},
            {QStringLiteral("weaponRoster"), QVariant::fromValue(weapons)},
            {QStringLiteral("modelConfiguration"), QVariant::fromValue(model_configuration)},
            {QStringLiteral("graphics"), QVariant::fromValue(graphics)},
        });
        engine.loadFromModule("QCoDex.Workbench", "Main");
        auto *root =
            engine.rootObjects().empty() ? nullptr : qobject_cast<QQuickItem *>(engine.rootObjects().constFirst());
        if (root) {
            auto &window = host.window();
            window.contentItem()->setSize(window.size());
            root->setParentItem(window.contentItem());
            root->setSize(window.size());
            QObject::connect(&window, &QQuickWindow::widthChanged, root, [root, &window] {
                window.contentItem()->setWidth(window.width());
                root->setWidth(window.width());
            });
            QObject::connect(&window, &QQuickWindow::heightChanged, root, [root, &window] {
                window.contentItem()->setHeight(window.height());
                root->setHeight(window.height());
            });
        }
        return root;
    }
} // namespace qcodex::desktop
