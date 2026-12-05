#include <qcodex/http/http.hpp>
#include <qcodex/measurement/measurement.hpp>
#include <qcodex/renderdoc/capture.hpp>
#include "shell/script_session.hpp"
#include <qcodex/localization/message.hpp>
#include <qcodex/render/staging_budget.hpp>
#include <qcodex/desktop/entry.hpp>
#include <qcodex/application/name_exchange.hpp>
#include <qcodex/diagnostics/crash.hpp>
#include <qcodex/diagnostics/log.hpp>
#include <qcodex/render/device_cache.hpp>

#include "providers/provider_model.hpp"
#include "games/probe_controller.hpp"
#include "games/library_controller.hpp"
#include "names/dictionary_controller.hpp"
#include "catalog/catalog_controller.hpp"
#include "shell/workbench.hpp"
#include "shell/workbench_host.hpp"
#include "shell/ui_operations.hpp"
#include "shell/instance_activation.hpp"
#include "shell/preferences.hpp"
#include "localization/localization.hpp"
#include "shell/dock_controller.hpp"
#include "shell/source_navigation.hpp"
#include "preview/installation_identity.hpp"
#include "shell/viewport_preferences.hpp"
#include "shell/download_preferences.hpp"
#include "shell/update_controller.hpp"
#include "rendering/vulkan_bridge.hpp"
#include "rendering/render_controller.hpp"
#include "tasks/transfer_tasks.hpp"
#include "sequence/sequence_controller.hpp"
#include "composition/characters_controller.hpp"
#include "composition/weapons_controller.hpp"
#include "composition/model_configuration.hpp"

#include <QGuiApplication>
#include <QIcon>
#include <QQmlApplicationEngine>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QQuickItem>
#include <QJSValue>
#include <cstdlib>
#include <chrono>
#include <iostream>
#include <syncstream>

namespace qcodex::desktop {

    struct Session::Impl {
        ~Impl() {
            // Retire only this frontend's work. The runtime owns the shared executor,
            // which may still serve ordinary CLI commands after this window closes.
            activation.reset();
            this->engine.reset();
            this->source_navigation.reset();
            this->model_configuration.reset();
            this->character_roster.reset();
            this->weapon_roster.reset();
            this->assembly.reset();
            this->maps.reset();
            this->assets.reset();
            this->master_inspector.reset();
            this->media.reset();
            this->sequence_editor.reset();
            this->loading.reset();
            this->probe.reset();
            this->resource_library.reset();
            this->name_dictionary.reset();
            this->download_preferences.reset();
            this->updater.reset();
            this->preview_preferences.reset();
            this->preferences.reset();
            this->viewport_preferences.reset();
            if (this->graphics) {
                this->graphics->context()->wait_idle();
            }
        }
        bool initialize(int &argc,
            char **argv,
            const Services &,
            const SessionOptions &,
            std::function<bool()> request_exit,
            diagnostics::Failure &);
        int run(diagnostics::Failure &);
        bool prepare_exit();
        UiRunOptions options;
        measurement::Session *measurement_session = nullptr;
        renderdoc::Capture *diagnostic = nullptr;
        std::unique_ptr<QGuiApplication> application;
        std::unique_ptr<Localization> localization;
        std::unique_ptr<ProviderModel> model;
        std::unique_ptr<NotificationListModel> transfer_tasks;
        std::unique_ptr<ProbeController> probe;
        std::unique_ptr<LibraryController> resource_library;
        std::unique_ptr<SequenceController> sequence_editor;
        std::unique_ptr<DictionaryController> name_dictionary;
        std::unique_ptr<DownloadPreferences> download_preferences;
        std::unique_ptr<UpdateController> updater;
        std::unique_ptr<PreviewPreferences> preview_preferences;
        std::unique_ptr<MediaWorkspace> media;
        std::unique_ptr<CharactersController> character_roster;
        std::unique_ptr<WeaponsController> weapon_roster;
        std::unique_ptr<ModelConfigurationController> model_configuration;
        std::unique_ptr<DockController> dock;
        std::unique_ptr<GeometryPreview> master_geometry;
        std::unique_ptr<MaterialInspector> master_inspector;
        std::unique_ptr<application::LoadSession> loading;
        std::unique_ptr<CatalogController> assets;
        std::unique_ptr<CatalogController> maps;
        std::unique_ptr<CatalogController> assembly;
        std::unique_ptr<SourceNavigation> source_navigation;
        std::unique_ptr<Preferences> preferences;
        std::unique_ptr<ViewportPreferences> viewport_preferences;
        std::unique_ptr<VulkanBridge> graphics;
        std::unique_ptr<RenderController> render_jobs;
        std::unique_ptr<WorkbenchHost> host;
        std::unique_ptr<QQmlApplicationEngine> engine;
        std::unique_ptr<InstanceActivation> activation;
        QQuickItem *workbench = nullptr;
    };

    bool Session::Impl::initialize(int &argc,
        char **argv,
        const Services &services,
        const SessionOptions &session_options,
        std::function<bool()> request_exit,
        diagnostics::Failure &failure) try {
        const auto &[providers, games, library, dictionary, memory] = services.sources;
        http::HttpModule::Get().SetMainThreadPost([](std::function<void()> callback) {
            QMetaObject::invokeMethod(QCoreApplication::instance(), std::move(callback), Qt::QueuedConnection);
        });
        const auto &[catalog, catalog_loading, previews, exports, sequences, characters, weapons] = services.workspace;
        auto &jobs = services.jobs;
        auto &settings = services.settings;
        if (!settings.load_desktop(failure) ||
            (settings.initial().dock && !DockController::validate(*settings.initial().dock, failure))) {
            return false;
        }
        auto materials = services.materials.compiler;
        auto compilation = services.materials.shaders;
        const auto &options = session_options.ui;
        auto *instance = session_options.instance;
        const auto &version = services.diagnostics.version;
        auto &measurement_session = services.diagnostics.measurement;
        auto *diagnostic = services.diagnostics.capture;
        const names::ImportStatusReader audit = [&catalog](const source::SourceContext &source,
                                                    std::stop_token stop,
                                                    std::optional<names::ImportStatus> &output,
                                                    diagnostics::Failure &failure) {
            names::ImportStatus status;
            if (!application::read_name_import_status(catalog, source, status, failure, stop)) {
                return false;
            }
            output = std::move(status);
            return true;
        };
        this->options = options;
        this->measurement_session = &measurement_session;
        this->diagnostic = diagnostic;
        qInstallMessageHandler([](QtMsgType type, const QMessageLogContext &context, const QString &message) {
            if (type == QtDebugMsg || type == QtInfoMsg) {
                return;
            }
            const auto text = message.toUtf8();
            diagnostics::log_text(type == QtWarningMsg ? diagnostics::Severity::warning : diagnostics::Severity::error,
                context.category ? context.category : "Qt",
                {context.file ? context.file : "",
                    static_cast<std::uint_least32_t>(context.line),
                    context.function ? context.function : ""},
                std::string_view(text.constData(), static_cast<std::size_t>(text.size())));
            if (type == QtFatalMsg) {
                diagnostics::fatal("Qt fatal diagnostic");
            }
        });
        QCODEX_MEASURE_SCOPE(Desktop::Initialize);
        const auto qt_cache = settings.root().parent_path() / L"data" / L"cache" / L"qt";
        std::error_code cache_error;
        std::filesystem::create_directories(qt_cache / L"qml", cache_error);
        if (cache_error) {
            failure = {"qt_cache_unavailable", cache_error.message()};
            return false;
        }
        const auto pipeline_cache = qt_cache / L"pipeline-vulkan.bin";
        // Set these before Qt constructs its engine or any Quick window (including dialogs).
        const auto qml_cache = QString::fromStdWString((qt_cache / L"qml").native());
        qputenv("QML_DISK_CACHE_PATH", qml_cache.toLocal8Bit());
        // Qt's QML disk cache reads a narrow environment variable. Keep embedded AOT
        // code when this Windows path cannot round-trip; do not write to a damaged path.
        if (QString::fromLocal8Bit(qgetenv("QML_DISK_CACHE_PATH")) != qml_cache) {
            qputenv("QML_DISK_CACHE", "aot");
            qunsetenv("QML_FORCE_DISK_CACHE");
        }
        qputenv("QSG_RHI_DISABLE_DISK_CACHE", "1"); // Disable Qt's automatic AppData path; explicit files still work.
        if (_wputenv_s(L"QSG_RHI_PIPELINE_CACHE_LOAD",
                std::filesystem::exists(pipeline_cache, cache_error) ? pipeline_cache.c_str() : L"") ||
            _wputenv_s(L"QSG_RHI_PIPELINE_CACHE_SAVE", pipeline_cache.c_str())) {
            failure = {"qt_cache_unavailable",
                qcodex::localization::message("message.entry.could_not_set_the_qt_pipeline_cache_directory")};
            return false;
        }
        configure_vulkan_ui();
        if (options.offscreen) {
            qputenv("QT_FORCE_STDERR_LOGGING", "1");
        }
        if (QQuickStyle::name() != QStringLiteral("Basic")) {
            QQuickStyle::setStyle(QStringLiteral("Basic"));
        }
        {
            QCODEX_MEASURE_SCOPE(Desktop::CreateQtApplication);
            auto &application = *(this->application = std::make_unique<QGuiApplication>(argc, argv));
            QGuiApplication::setWindowIcon(QIcon(QStringLiteral(":/qcodex/qcodex.ico")));
            application.setQuitOnLastWindowClosed(false);
        }
        QCoreApplication::setApplicationName(QStringLiteral("QCoDex"));
        QCoreApplication::setOrganizationName(QStringLiteral("QCoDex"));
        QCoreApplication::setApplicationVersion(
            QString::fromUtf8(version.data(), static_cast<qsizetype>(version.size())));

        auto &localization = *(this->localization = std::make_unique<Localization>(settings));
        auto &model = *(this->model = std::make_unique<ProviderModel>(providers));
        auto &transfer_tasks = *(this->transfer_tasks = std::make_unique<NotificationListModel>());
        auto &probe = *(this->probe = std::make_unique<ProbeController>(games, jobs));
        auto &preferences = *(this->preferences = std::make_unique<Preferences>(settings));
        auto &resource_library =
            *(this->resource_library = std::make_unique<LibraryController>(library, memory, jobs, preferences));
        auto &sequence_editor = *(this->sequence_editor = std::make_unique<SequenceController>(
                                      sequences, library, catalog, previews, jobs, characters, weapons, materials));
        QObject::connect(&resource_library, &LibraryController::installationChanged, &sequence_editor, [&] {
            sequence_editor.set_registration(resource_library.active());
        });
        auto &name_dictionary =
            *(this->name_dictionary = std::make_unique<DictionaryController>(dictionary, catalog, jobs));
        auto &download_preferences =
            *(this->download_preferences = std::make_unique<DownloadPreferences>(settings, jobs));
        auto &updater = *(this->updater = std::make_unique<UpdateController>(
                              jobs, session_options.data_root, std::string(version)));
        auto images = std::make_shared<ImageStore>();
        auto &preview_preferences =
            *(this->preview_preferences = std::make_unique<PreviewPreferences>(settings.root() / L"previewers", jobs));
        auto &media = *(this->media = std::make_unique<MediaWorkspace>(
                            catalog, previews, preview_preferences, jobs, images, materials));
        media.document(MediaDocument::Kind::model).set_composition_readers(characters, weapons);
        auto &character_roster = *(this->character_roster = std::make_unique<CharactersController>(
                                       characters, library, catalog, media.document(MediaDocument::Kind::model), jobs));
        auto &weapon_roster = *(this->weapon_roster = std::make_unique<WeaponsController>(
                                    weapons, library, catalog, media.document(MediaDocument::Kind::model), jobs));
        QObject::connect(&weapon_roster,
            &WeaponsController::sourceRequested,
            &sequence_editor,
            &SequenceController::add_composition);
        QObject::connect(&resource_library, &LibraryController::installationChanged, &weapon_roster, [&] {
            weapon_roster.set_registration(resource_library.active());
        });
        QObject::connect(&character_roster,
            &CharactersController::characterRequested,
            &sequence_editor,
            &SequenceController::add_character);
        QObject::connect(&resource_library, &LibraryController::installationChanged, &character_roster, [&] {
            character_roster.set_registration(resource_library.active());
        });
        auto &dock = *(this->dock = std::make_unique<DockController>(settings, jobs));
        auto &master_geometry = *(this->master_geometry = std::make_unique<GeometryPreview>());
        auto &master_inspector = *(this->master_inspector = std::make_unique<MaterialInspector>(
                                       materials, jobs, catalog, previews, master_geometry));
        QObject::connect(
            &media, &MediaWorkspace::registryRequested, &master_inspector, &MaterialInspector::openRegistry);
        auto &map_geometry = media.document(MediaDocument::Kind::map).geometry();
        QObject::connect(&map_geometry, &GeometryPreview::infoChanged, &dock, [&] {
            dock.set_map_title(map_geometry.info().value(QStringLiteral("name")).toString());
        });
        auto &loading = *(this->loading = std::make_unique<application::LoadSession>(catalog, jobs, catalog_loading));
        auto &assets = *(this->assets = std::make_unique<CatalogController>(
                             catalog, loading, previews, preview_preferences, media, exports, std::move(audit), jobs));
        auto &maps = *(this->maps = std::make_unique<CatalogController>(catalog,
                           loading,
                           previews,
                           preview_preferences,
                           media,
                           exports,
                           names::ImportStatusReader{},
                           jobs,
                           false));
        auto &assembly = *(this->assembly = std::make_unique<CatalogController>(catalog,
                               loading,
                               previews,
                               preview_preferences,
                               media,
                               exports,
                               names::ImportStatusReader{},
                               jobs,
                               false));
        assembly.set_assembly_types({}, {});
        auto &model_configuration = *(this->model_configuration = std::make_unique<ModelConfigurationController>(
                                          catalog, characters, weapons, previews, jobs, materials, assets.animation()));
        const auto sync_texture_quality = [&preferences, &assets, &maps, &assembly, &model_configuration] {
            const bool highest = preferences.export_highest_textures();
            assets.set_highest_texture_quality(highest);
            maps.set_highest_texture_quality(highest);
            assembly.set_highest_texture_quality(highest);
            model_configuration.set_highest_texture_quality(highest);
        };
        QObject::connect(&preferences, &Preferences::exportTextureQualityChanged, &model_configuration, sync_texture_quality);
        sync_texture_quality();
        model_configuration.set_model_document(&media.document(MediaDocument::Kind::model));
        auto &model_geometry = media.document(MediaDocument::Kind::model).geometry();
        QObject::connect(&model_geometry, &GeometryPreview::changed, &sequence_editor, [&] {
            const auto model = model_geometry.snapshot();
            std::vector<sequence::Object> objects;
            if (model.composition_source) {
                sequence::Object object;
                object.id = 1;
                object.label = model.composition_source->name;
                object.source = model.composition_source->selection;
                objects.push_back(std::move(object));
            } else if (model.model_source) {
                sequence::Object object;
                object.id = 1;
                object.label = model.info.value("name").toString().toStdString();
                object.source =
                    sequence::ModelSource{model.model_source->asset.asset_id, model.info.value("lod").toUInt()};
                objects.push_back(std::move(object));
            }
            sequence_editor.set_preview_objects(0, std::move(objects));
        });
        QObject::connect(&model_configuration, &ModelConfigurationController::changed, &sequence_editor, [&] {
            if (model_configuration.ready() || model_configuration.parts().empty()) {
                sequence_editor.set_preview_objects(1, model_configuration.sequence_objects());
            }
        });
        QObject::connect(&resource_library, &LibraryController::installationChanged, &model_configuration, [&] {
            model_configuration.set_registration(resource_library.active());
        });
        QObject::connect(&character_roster,
            &CharactersController::configurationRequested,
            &model_configuration,
            &ModelConfigurationController::add_composition);
        QObject::connect(&weapon_roster,
            &WeaponsController::configurationRequested,
            &model_configuration,
            &ModelConfigurationController::add_composition);
        QObject::connect(
            &character_roster, &CharactersController::namesPublished, &assembly, &CatalogController::reloadNames);
        QObject::connect(
            &weapon_roster, &WeaponsController::namesPublished, &assembly, &CatalogController::reloadNames);
        QObject::connect(
            &character_roster, &CharactersController::namesPublished, &assets, &CatalogController::reloadNames);
        QObject::connect(&weapon_roster, &WeaponsController::namesPublished, &assets, &CatalogController::reloadNames);
        auto &source_navigation =
            *(this->source_navigation = std::make_unique<SourceNavigation>(resource_library, assets));
        const auto sync_missing_export = [&] {
            name_dictionary.set_installation(assets.installation(), assets.installation_name());
        };
        QObject::connect(&assets, &CatalogController::changed, &name_dictionary, sync_missing_export);
        sync_missing_export();
        QObject::connect(&sequence_editor,
            &SequenceController::sourceBrowseRequested,
            &source_navigation,
            &SourceNavigation::choose);
        QObject::connect(&sequence_editor,
            &SequenceController::sourceLocateRequested,
            &source_navigation,
            &SourceNavigation::locate);
        const auto sync_source_selection = [&] {
            auto registration = resource_library.active();
            if (registration &&
                (!assets.installation() ||
                    !same_preview_installation(registration->installation, *assets.installation()))) {
                registration.reset();
            }
            const auto selected = assets.selected();
            sequence_editor.set_browser_selection(std::move(registration),
                assets.selected_reference(),
                selected.value(QStringLiteral("modelAvailable")).toBool(),
                selected.value(QStringLiteral("animationAvailable")).toBool(),
                selected.value(QStringLiteral("audioAvailable")).toBool());
        };
        QObject::connect(&assets, &CatalogController::changed, &sequence_editor, sync_source_selection);
        QObject::connect(
            &resource_library, &LibraryController::installationChanged, &sequence_editor, sync_source_selection);
        QObject::connect(&name_dictionary, &DictionaryController::dictionaryChanged, &assets, [&loading] {
            loading.dictionary_changed();
        });
        QObject::connect(
            &name_dictionary, &DictionaryController::dictionaryChanged, &assets, &CatalogController::reloadNames);
        QObject::connect(
            &name_dictionary, &DictionaryController::dictionaryChanged, &maps, &CatalogController::reloadNames);
        QObject::connect(
            &name_dictionary, &DictionaryController::dictionaryChanged, &assembly, &CatalogController::reloadNames);
        QObject::connect(&name_dictionary,
            &DictionaryController::dictionaryChanged,
            &character_roster,
            &CharactersController::refreshNames);
        QObject::connect(&name_dictionary,
            &DictionaryController::dictionaryChanged,
            &weapon_roster,
            &WeaponsController::refreshNames);
        QObject::connect(&assets,
            &CatalogController::mediaNamesChanged,
            sequence_editor.playback(),
            &SequencePlaybackController::refreshNames);
        QObject::connect(&assets,
            &CatalogController::mediaNamesSuspended,
            sequence_editor.playback(),
            &SequencePlaybackController::suspendNames);
        const auto sync_downloads = [&] {
            master_inspector.set_automatic_images(download_preferences.automatic_images());
            master_inspector.set_image_concurrency(static_cast<std::uint32_t>(download_preferences.concurrency()));
            for (auto *doc : media.documents()) {
                auto &inspector = doc->inspector();
                inspector.set_automatic_images(download_preferences.automatic_images());
                inspector.set_image_concurrency(static_cast<std::uint32_t>(download_preferences.concurrency()));
            }
        };
        QObject::connect(&download_preferences, &DownloadPreferences::changed, &master_inspector, sync_downloads);
        QObject::connect(&master_inspector, &MaterialInspector::automaticImagesChanged, &download_preferences, [&] {
            download_preferences.set_automatic_images(master_inspector.automatic_images());
        });
        for (auto *doc : media.documents()) {
            auto &inspector = doc->inspector();
            QObject::connect(&inspector,
                &MaterialInspector::automaticImagesChanged,
                &download_preferences,
                [&download_preferences, &inspector] {
                download_preferences.set_automatic_images(inspector.automatic_images());
            });
        }
        sync_downloads();
        QObject::connect(&probe, &ProbeController::identified, &assets, [&] {
            loading.activate(*probe.identified_installation());
            assets.set_installation(*probe.identified_installation());
            maps.set_installation(*probe.identified_installation());
            assembly.set_assembly_types(characters.root_types(*probe.identified_installation()),
                weapons.root_types(*probe.identified_installation()));
            assembly.set_installation(*probe.identified_installation());
        });
        QObject::connect(&assets,
            &CatalogController::catalogBindingChanged,
            &resource_library,
            &LibraryController::use_catalog_binding);
        QObject::connect(&resource_library, &LibraryController::installationChanged, &assets, [&](bool reuse_index) {
            if (const auto &active = resource_library.active()) {
                loading.activate(active->installation, reuse_index);
                assets.set_installation(active->installation, reuse_index);
                maps.set_installation(active->installation, reuse_index);
                assembly.set_assembly_types(
                    characters.root_types(active->installation), weapons.root_types(active->installation));
                assembly.set_installation(active->installation, reuse_index);
            } else {
                loading.activate({});
                assets.clear_installation();
                maps.clear_installation();
                assembly.clear_installation();
            }
        });
        auto &viewport_preferences =
            *(this->viewport_preferences = std::make_unique<ViewportPreferences>(settings, jobs));
        const auto native_context = std::make_shared<vulkan::Context>([&] {
            vulkan::Options value;
            value.cpu_memory = jobs.memory_budget();
            value.presentation = true;
            value.debug_annotations = diagnostic && diagnostic->available();
            if (compilation && !compilation->storage_root().empty()) {
                value.pipeline_cache = compilation->storage_root() / L"driver-pipelines.bin";
            }
            return value;
        }());
        std::unique_ptr<VulkanBridge> read_1_result_value;
        if (!VulkanBridge::open(native_context,
                jobs,
                std::move(compilation),
                std::make_shared<render::StagingBudget>(jobs.memory_budget()),
                std::make_shared<render::DeviceCache>(native_context),
                read_1_result_value,
                failure)) {
            return false;
        }
        auto read_1 = std::move(read_1_result_value);
        auto &graphics = *(this->graphics = std::move(read_1));
        this->render_jobs =
            std::make_unique<RenderController>(jobs, exports, catalog, materials, graphics.compilation());
        graphics.set_render_jobs(this->render_jobs.get());
        auto &host =
            *(this->host = std::make_unique<WorkbenchHost>(graphics,
                  options,
                  QSize{preferences.initial().value("width").toInt(), preferences.initial().value("height").toInt()},
                  diagnostic));
        auto &engine = *(this->engine = std::make_unique<QQmlApplicationEngine>());
        localization.bind_engine(engine);
        if (!engine.setExternalSingletonInstance("QCoDex.Workbench", "L10n", &localization)) {
            diagnostics::fatal("could not bind the application localization singleton");
        }
        QObject::connect(&localization, &Localization::changed, &engine, &QQmlEngine::retranslate);
        engine.setOfflineStoragePath(QString::fromStdWString((qt_cache / L"offline-storage").native()));
        engine.addImageProvider(QStringLiteral("asset-preview"), new AssetImageProvider(images));
        this->workbench = load_workbench(engine,
            host,
            model,
            probe,
            resource_library,
            preferences,
            viewport_preferences,
            download_preferences,
            updater,
            dock,
            &master_inspector,
            &source_navigation,
            name_dictionary,
            transfer_tasks,
            QCoreApplication::applicationVersion(),
            &assets,
            &graphics,
            &sequence_editor,
            &character_roster,
            &weapon_roster,
            &maps,
            &assembly,
            &model_configuration);
        if (!this->workbench) {
            diagnostics::fatal("embedded workbench QML failed to load; see Qt diagnostics");
        }
        host.set_exit_handler(std::move(request_exit));
        if (!host.initialize(failure)) {
            return false;
        }
        if (instance) {
            activation = std::make_unique<InstanceActivation>(*instance, host.window());
        }
        QTimer::singleShot(0, &resource_library, &LibraryController::restore);
        QTimer::singleShot(0, &sequence_editor, &SequenceController::refresh);
        return true;
    } catch (const vulkan::Error &error) {
        failure = vulkan::failure(error);
        return false;
    }

    int Session::Impl::run(diagnostics::Failure &failure) {
        const auto &options = this->options;
        auto *workbench = this->workbench;
        auto &localization = *this->localization;
        auto &transfer_tasks = *this->transfer_tasks;
        auto &probe = *this->probe;
        auto &resource_library = *this->resource_library;
        auto &sequence_editor = *this->sequence_editor;
        auto &name_dictionary = *this->name_dictionary;
        auto &download_preferences = *this->download_preferences;
        auto &character_roster = *this->character_roster;
        auto &weapon_roster = *this->weapon_roster;
        auto &dock = *this->dock;
        auto &master_inspector = *this->master_inspector;
        auto &assets = *this->assets;
        auto &maps = *this->maps;
        auto &assembly = *this->assembly;
        auto &source_navigation = *this->source_navigation;
        auto &preferences = *this->preferences;
        auto &viewport_preferences = *this->viewport_preferences;
        auto &host = *this->host;
        if (options.offscreen || !options.script.empty()) {
            UiOperations operations(host, *workbench, localization, *this->measurement_session, this->diagnostic);
            operations.bind("localization", localization);
            for (const auto &entry : std::initializer_list<std::pair<const char *, QObject *>>{{"catalog", &assets},
                     {"maps", &maps},
                     {"assemblyCatalog", &assembly},
                     {"modelConfiguration", this->model_configuration.get()},
                     {"gameLibrary", &resource_library},
                     {"probe", &probe},
                     {"dictionary", &name_dictionary},
                     {"dock", &dock},
                     {"sequence", &sequence_editor},
                     {"characters", &character_roster},
                     {"weapons", &weapon_roster},
                     {"downloads", &download_preferences},
                     {"updates", this->updater.get()},
                     {"viewportPreferences", &viewport_preferences},
                     {"renderJobs", this->render_jobs.get()},
                     {"tasks", &transfer_tasks},
                     {"masterInspector", &master_inspector},
                     {"sourceNavigation", &source_navigation},
                     {"preferences", &preferences}}) {
                operations.bind(QString::fromLatin1(entry.first), *entry.second);
            }
            return operations.run(options, failure);
        }
        return QGuiApplication::exec();
    }

    bool Session::Impl::prepare_exit() {
        if (this->host->closing()) {
            return true;
        }
        QVariant ready;
        return QMetaObject::invokeMethod(this->workbench, "prepareClose", Q_RETURN_ARG(QVariant, ready)) &&
            ready.toBool();
    }

    Session::Session() : impl(std::make_unique<Impl>()) {}
    std::unique_ptr<Session> Session::create(int &argc,
        char **argv,
        const Services &services,
        const SessionOptions &options,
        std::function<bool()> request_exit,
        diagnostics::Failure &failure) {
        auto session = std::unique_ptr<Session>(new Session());
        const auto initialized =
            session->impl->initialize(argc, argv, services, options, std::move(request_exit), failure);
        if (!initialized) {
            return nullptr;
        }
        return session;
    }
    Session::~Session() = default;
    int Session::run(diagnostics::Failure &failure) {
        const auto result = impl->run(failure);
        diagnostics::Failure cache_failure;
        if (impl->graphics && !impl->graphics->context()->save_pipeline_cache(cache_failure)) {
            QCODEX_LOG_WARNING("Vulkan", cache_failure, "driver pipeline cache save");
        }
        return result;
    }
    bool Session::prepare_exit() {
        return impl->prepare_exit();
    }

} // namespace qcodex::desktop
