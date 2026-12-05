#pragma once

#include <QString>

class QQmlApplicationEngine;
class QQuickWindow;
class QQuickItem;
class QObject;

namespace qcodex::desktop {
    class ProviderModel;
    class ProbeController;
    class LibraryController;
    class Preferences;
    class DockController;
    class ViewportPreferences;
    class DownloadPreferences;
    class UpdateController;
    class DictionaryController;
    class NotificationListModel;
    class CatalogController;
    class SequenceController;
    class CharactersController;
    class WeaponsController;
    class WorkbenchHost;
    class ModelConfigurationController;

    // The engine owns the window; its model must outlive the engine.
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
        CatalogController *catalog = nullptr,
        QObject *graphics = nullptr,
        SequenceController *sequences = nullptr,
        CharactersController *characters = nullptr,
        WeaponsController *weapons = nullptr,
        CatalogController *maps = nullptr,
        CatalogController *assembly = nullptr,
        ModelConfigurationController *model_configuration = nullptr);
} // namespace qcodex::desktop
