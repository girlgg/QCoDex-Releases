#include "session.hpp"
#include <qcodex/materials/source_materials.hpp>
#include "about_pane.hpp"
#include "assembly_pane.hpp"
#include "catalog_pane.hpp"
#include "lui_tab.hpp"
#include "dictionary_pane.hpp"
#include "export_pane.hpp"
#include "inspection.hpp"
#include "preview_tab.hpp"
#include "python_console.hpp"
#include "model_configuration.hpp"
#include "notification_popup.hpp"
#include "render_pane.hpp"
#include "scene_view.hpp"
#include "script_transport.hpp"
#include "script_input.hpp"
#include "settings_pane.hpp"
#include "tool_window.hpp"
#include "update_pane.hpp"
#include "widgets.hpp"
#include <qcodex/serialization/values.hpp>
#include "workspace.hpp"
#include <qcodex/application/sequences.hpp>
#include <qcodex/application/catalog.hpp>
#include <qcodex/automation/pipe.hpp>
#include <qcodex/application/diagnostics.hpp>
#include <qcodex/application/preview.hpp>
#include <qcodex/application/render.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <qcodex/diagnostics/log.hpp>
#include <qcodex/instance/single_instance.hpp>
#include <qcodex/io/path.hpp>
#include <qcodex/http/http.hpp>
#include <SDL3/SDL.h>
#include <imgui_internal.h>
#include <cmath>
#include <charconv>
#include <map>
#include <ranges>
#include <qcodex/localization/catalog.hpp>
#include <qcodex/render/device_cache.hpp>
#include <qcodex/render/staging_budget.hpp>
#include <qcodex/renderdoc/capture.hpp>
#include <qcodex/preview/configuration.hpp>
#include <qcodex/sequences/edit_session.hpp>
#include <qcodex/shader/compiler.hpp>
#include <imgui.h>
#include <Windows.h>
#include <objbase.h>

namespace qcodex::desktop {
    namespace {
        using ScriptValue = ScriptTransport::Value;
        const ScriptValue *field(const ScriptValue::object_t &object, std::string_view key) {
            const auto found = object.find(std::string(key));
            return found == object.end() ? nullptr : &found->second;
        }

        std::string_view string_field(const ScriptValue::object_t &object, std::string_view key) {
            const auto *value = field(object, key);
            return value && value->is_string() ? std::string_view(value->get<std::string>()) : std::string_view{};
        }

        bool optional_number(const ScriptValue::object_t &object, std::string_view key, std::optional<float> &value) {
            const auto *data = field(object, key);
            if (!data) {
                return true;
            }
            double number = 0;
            if (data->is_double()) {
                number = data->get<double>();
            } else if (data->is_uint64()) {
                number = static_cast<double>(data->get<std::uint64_t>());
            } else if (data->is_int64()) {
                number = static_cast<double>(data->get<std::int64_t>());
            } else {
                return false;
            }
            if (!std::isfinite(number) || std::abs(number) > std::numeric_limits<float>::max()) {
                return false;
            }
            value = static_cast<float>(number);
            return true;
        }

        std::string ui_language(const settings::LocalizationOptions &preferences) {
            if (localization::has_language(preferences.language)) {
                return preferences.language;
            }
            ULONG count = 0;
            ULONG size = 0;
            if (!GetUserPreferredUILanguages(MUI_LANGUAGE_NAME, &count, nullptr, &size) || !size) {
                return "en";
            }
            std::wstring buffer(size, L'\0');
            if (!GetUserPreferredUILanguages(MUI_LANGUAGE_NAME, &count, buffer.data(), &size)) {
                return "en";
            }
            std::vector<std::string> candidates;
            const wchar_t *name = buffer.c_str();
            for (ULONG i = 0; i < count; ++i) {
                const std::wstring_view locale(name);
                std::string encoded;
                diagnostics::Failure failure;
                if (io::encode_utf16(locale, encoded, failure)) {
                    candidates.push_back(std::move(encoded));
                }
                name += locale.size() + 1;
            }
            return localization::match_languages(candidates);
        }

        std::string menu_label(std::string label) {
            if (label.size() >= 4 && label.ends_with(')') && label[label.size() - 4] == '(' &&
                label[label.size() - 3] == '&') {
                label.resize(label.size() - 4);
            }
            std::erase(label, '&');
            return label;
        }
    }

    struct NativeSession::State {
        State(const Services &services, const SessionOptions &options, std::function<bool()> request_exit)
            : services(services), options(options), request_exit(std::move(request_exit)), language("en"),
              workspace(services.settings, language), requests(services.jobs, jobs::Lane::io),
              releases(services.jobs, jobs::Lane::io) {}
        ~State();

        bool initialize(diagnostics::Failure &);
        void poll();
        void open_asset(preview::Session,
            std::optional<asset::AssetRef> = {},
            std::string = {},
            std::optional<source::SourceContext> = {},
            std::optional<ModelMaterials::Binding> = {},
            bool original_asset = false);
        bool open_assembly(const source::Registration &, composition::ModelSource, diagnostics::Failure &);
        bool open_entry(const source::SourceContext &, preview::Request, std::string, diagnostics::Failure &);
        void open_model_material(const source::SourceContext &, const preview::Snapshot &, ModelMaterials::Binding);
        void open_material_program(const materials::ProgramKey &);
        PreviewTab *find_preview(std::string_view) const;
        PreviewTab *current_preview() const;
        std::string_view panel_target(std::string_view) const;
        void poll_previews();
        void draw_sequence_preview();
        void open_sequence(std::string);
        void prepare_sequence();
        void add_sequence_asset(source::Registration, asset::AssetRef, bool animation);
        void create_sequence(source::Registration, std::string name);
        void import_sequence(std::filesystem::path);
        void seek_sequence(float seconds);
        void draw_timeline();
        bool draw_title_bar();
        void draw_asset_browser();
        void draw_status_bar();
        void show_updates();
        void hide_updates();
        void draw_updates();
        void draw_export_windows();
        std::optional<std::uint32_t> surface_viewport(std::string_view) const;
        void draw_exit();
        void open_settings(SettingsPage);
        void draw_preview_settings();
        void change_language(const std::string &);
        std::string text(std::string_view id) const;
        bool save_sequence();
        bool move_sequence_clip(std::uint64_t id, float start, bool &changed, diagnostics::Failure &);
        bool change_sequence_history(bool redo, bool &changed, diagnostics::Failure &);
        bool start_automation(diagnostics::Failure &);
        void poll_automation();
        void start_asset_search(automation::Call call);
        automation::Reply execute_automation(const automation::Request &);
        automation::Value::object_t sequence_state() const;
        void poll_script();
        void reply(ScriptValue, const diagnostics::Failure * = nullptr);
        void dispatch_script();
        bool poll_script_capture();
        bool poll_gpu_capture();
        SceneView *script_view(std::string_view target) const;

        Services services;
        SessionOptions options;
        std::function<bool()> request_exit;
        std::string language;
        std::shared_ptr<vulkan::Context> context;
        std::unique_ptr<NativeDesktop> desktop;
        Workspace workspace;
        NotificationView notification_view;
        NotificationPopup notifications;
        std::optional<SceneView::Services> preview_graphics;
        std::unique_ptr<SceneView> empty_view, sequence_view, secondary;
        PreviewLayout sequence_layout;
        std::unique_ptr<CatalogPane> browser;
        CatalogPane::View browser_view = CatalogPane::View::assets;
        std::unique_ptr<ExportPane> exporter;
        std::unique_ptr<DictionaryPane> dictionary;
        std::shared_ptr<std::atomic_uint64_t> name_epoch = std::make_shared<std::atomic_uint64_t>(1);
        delegates::Connection name_subscription;
        std::unique_ptr<UpdatePane> updater;
        ToolWindow update_window{"###qcodex.tool.updates"};
        ToolWindow export_window{"###qcodex.tool.model-export"};
        ToolWindow render_window{"###qcodex.tool.render-jobs"};
        AboutPane about{update::executable_path().parent_path() / L"licenses"};
        std::unique_ptr<Inspection> inspector;
        std::unique_ptr<AssemblyPane> assembly;
        std::unique_ptr<ModelConfigurationPane> model_configuration;
        std::unique_ptr<RenderPane> render_jobs;
        std::unique_ptr<SettingsPane> settings_pane;
        std::vector<std::unique_ptr<PreviewTab>> previews;
        std::optional<materials::ProgramKey> requested_program;
        std::vector<std::unique_ptr<LuiTab>> lui_tabs;
        std::uint64_t next_lui = 0;
        std::map<materials::ProgramKey, std::string> program_documents;
        std::uint64_t next_program_document = 1;
        std::string current_preview_id, opened_preview_id, script_preview_id, render_preview_id;
        sequence::EditSession edited;
        automation::Channel editor_channel;
        std::unique_ptr<automation::Pipe> editor_pipe;
        PythonConsole python_console;
        struct AssetSearch {
            automation::Call call;
            jobs::Task<automation::Reply> task;
        };
        std::optional<AssetSearch> asset_search;
        std::string edit_session_id;
        sequence::Scan sequences;
        std::shared_ptr<const application::PreparedSequence> prepared_sequence;
        std::shared_ptr<sequence::EvaluationWorkspace> evaluation;
        jobs::TaskScope requests;
        jobs::TaskScope releases;
        std::vector<std::unique_ptr<PreviewTab>> retiring;
        void collect_previews();
        jobs::Task<sequence::Scan> sequence_scan;
        jobs::Task<sequence::Document> sequence_open;
        jobs::Task<std::shared_ptr<const application::PreparedSequence>> sequence_prepare;
        jobs::Task<std::shared_ptr<const preview::RenderInput>> sequence_geometry;
        jobs::Task<sequence::PreparedSource> sequence_add;
        jobs::Task<std::shared_ptr<const pipeline::GeometryPose>> sequence_pose;
        std::optional<composition::ModelSource> sequence_model;
        std::shared_ptr<FolderDialog> sequence_import;
        std::array<char, 192> sequence_name{};
        diagnostics::Failure work_error, sequence_error, close_error, preferences_error, language_error;
        settings::DesktopOptions preferences = services.settings.initial().desktop;
        settings::LocalizationOptions language_preferences = services.settings.initial().localization;
        settings::LightingSection lighting = services.settings.initial().lighting;
        int settings_view = 0;
        std::uint64_t preview_settings_session = 0;
        std::array<char, 16384> preview_settings_json{};
        float time = 0.0F;
        std::size_t selected_clip = 0;
        std::uint64_t sequence_generation = 0;
        std::uint64_t selected_object = 0;
        std::optional<float> moving_clip_start;
        bool sequence_playing = false, sequence_loop = true;
        bool sequence_pose_dirty = false;
        bool open_exit = false;
        bool cancel_exit = false;
        bool discard_changes = false;
        bool exit = false;
        std::optional<ScriptTransport> script;
        ScriptInput script_input;
        std::optional<ScriptTransport::Request> script_request;
        std::shared_ptr<WindowPresentation::Capture> script_capture;
        std::shared_ptr<GpuCapture> script_gpu;
        application::CaptureCorrelation script_gpu_correlation;
        std::filesystem::path script_capture_path;
        SceneView *script_capture_view = nullptr;
        std::optional<SceneView::Frame> script_capture_frame;
        std::string script_capture_target;
        std::chrono::steady_clock::time_point script_deadline;
        std::uint64_t frame_at_request = 0;
        std::optional<std::uint32_t> viewport_at_request;
        bool script_started = false;
        int script_status = 0;
    };

    NativeSession::State::~State() {
        editor_channel.close();
        if (asset_search) {
            asset_search->call.reply.set_value(automation::failed("editor_unavailable", "The editor is closing"));
        }
        editor_pipe.reset();
        python_console.close();
        for (const auto &tab : previews) {
            tab->close();
        }
        for (const auto &tab : previews) {
            tab->session.wait_idle();
        }
        requests.shutdown();
        http::HttpModule::Get().SetMainThreadPost({});
        if (context) {
            diagnostics::Failure failure;
            if (!context->save_pipeline_cache(failure)) {
                QCODEX_LOG_WARNING("Vulkan", failure, "driver pipeline cache save");
            }
        }
    }

    bool NativeSession::State::initialize(diagnostics::Failure &failure) {
        auto preferred_language = ui_language(language_preferences);
        if (preferred_language != language) {
            localization::LanguageMessages messages;
            if (localization::read_language(preferred_language, messages, language_error)) {
                localization::select_language(std::move(messages));
                language = std::move(preferred_language);
                workspace.set_language(language);
            } else {
                QCODEX_LOG_WARNING("Localization", language_error, "language={}", preferred_language);
            }
        }
        vulkan::Options gpu;
        gpu.cpu_memory = services.jobs.memory_budget();
        gpu.presentation = !options.ui.offscreen;
        gpu.debug_annotations = services.diagnostics.capture && services.diagnostics.capture->available();
        if (services.materials.shaders && !services.materials.shaders->storage_root().empty()) {
            gpu.pipeline_cache = services.materials.shaders->storage_root() / L"driver-pipelines.bin";
        }
        context = std::make_shared<vulkan::Context>(std::move(gpu));
        const auto &preferences = services.settings.initial().desktop;
        const auto offscreen = options.ui.offscreen;
        desktop = NativeDesktop::open(context,
            {offscreen ? options.ui.width : preferences.width,
                offscreen ? options.ui.height : preferences.height,
                preferences.dark,
                offscreen,
                static_cast<float>(options.ui.pixel_ratio)},
            failure);
        if (!desktop) {
            return false;
        }
        http::HttpModule::Get().SetMainThreadPost([](std::function<void()> callback) {
            auto post = std::make_unique<std::function<void()>>(std::move(callback));
            if (SDL_RunOnMainThread([](void *value) {
                std::unique_ptr<std::function<void()>> work(static_cast<std::function<void()> *>(value));
                (*work)();
            }, post.get(), false)) {
                post.release();
            }
        });
        SceneView::Services graphics{*desktop,
            services.jobs,
            context,
            services.materials.shaders,
            std::make_shared<render::DeviceCache>(context),
            std::make_shared<render::StagingBudget>(services.jobs.memory_budget()),
            std::make_shared<std::array<render::EnvironmentInput, 6>>(),
            [this](const preview::LightingOptions &options, diagnostics::Failure &failure) {
            auto updated = lighting;
            updated.configuration.lighting = options;
            updated.configuration.environment_path.reset();
            if (!services.settings.save(updated, failure)) {
                return false;
            }
            lighting = std::move(updated);
            empty_view->set_lighting(options);
            sequence_view->set_lighting(options);
            secondary->set_lighting(options);
            for (auto &tab : previews) {
                tab->view.set_lighting(options);
            }
            return true;
        }};
        preview_graphics.emplace(graphics);
        empty_view = std::make_unique<SceneView>(graphics, language);
        sequence_view = std::make_unique<SceneView>(graphics, language);
        secondary = std::make_unique<SceneView>(std::move(graphics), language);
        if (lighting.configuration.lighting) {
            empty_view->set_lighting(*lighting.configuration.lighting);
            sequence_view->set_lighting(*lighting.configuration.lighting);
            secondary->set_lighting(*lighting.configuration.lighting);
        }
        exporter = std::make_unique<ExportPane>(services.workspace.composition_graph,
            services.workspace.exports,
            services.workspace.catalog,
            services.jobs,
            language);
        name_subscription = services.sources.dictionary.changed().Subscribe([epoch = name_epoch] {
            ++*epoch;
        });
        dictionary = std::make_unique<DictionaryPane>(services.sources.dictionary,
            services.jobs,
            language,
            services.workspace.catalog,
            preview_graphics->programs,
            options.data_root / L"cache" / L"name-recovery",
            [this]() -> const source::SourceContext * {
            if (!browser || !browser->registration()) {
                return nullptr;
            }
            return &browser->registration()->installation;
        });
        updater = std::make_unique<UpdatePane>(services.jobs, options.data_root, services.diagnostics.version);
        assembly = std::make_unique<AssemblyPane>(services,
            [this](
                const source::Registration &source, composition::ModelSource selection, diagnostics::Failure &failure) {
            return open_assembly(source, std::move(selection), failure);
        },
            [this](source::SourceContext installation, application::AssemblySelection selection) {
            if (exporter->select(std::move(installation), {}, true, std::move(selection))) {
                export_window.show();
            }
        });
        model_configuration = std::make_unique<ModelConfigurationPane>(services, [this](preview::Session session) {
            open_asset(std::move(session));
        });
        render_jobs = std::make_unique<RenderPane>(services);
        browser = std::make_unique<CatalogPane>(services,
            *assembly,
            [this](const source::SourceContext &installation,
                preview::Request request,
                std::string label,
                diagnostics::Failure &failure) {
            return open_entry(installation, std::move(request), std::move(label), failure);
        },
            [this](source::SourceContext installation, exporting::Scope scope) {
            exporter->select(std::move(installation), std::move(scope), true);
            export_window.show();
        },
            [this](const asset::AssetRef &asset, diagnostics::Failure &failure) {
            return exporter->bind_asset(asset, failure);
        },
            [this](const source::Registration &source, const catalog::CatalogEntry &entry) {
            if (browser_view == CatalogPane::View::ui && entry.record_available &&
                ImGui::MenuItem(text("ui.Lui.open").c_str())) {
                lui_tabs.push_back(std::make_unique<LuiTab>(std::format("lui-{}", ++next_lui),
                    source.installation,
                    entry,
                    services,
                    requests,
                    *preview_graphics));
            }
            if (assembly->supports(entry.ref) && ImGui::MenuItem(text("ui.AssemblyPane.assembly").c_str())) {
                assembly->open(source, entry.ref);
                workspace.show("assembly");
            }
            if (entry.model_available && ImGui::MenuItem(text("ui.Workspace.add_configuration_model").c_str())) {
                model_configuration->add(source, entry);
                workspace.show("model-configuration");
            }
            const auto types =
                services.workspace.previews.native_types(entry.ref.identity, {"qcodex.preview.input.animation", 1});
            const bool animation = std::ranges::find(types, entry.ref.type_id) != types.end();
            if (edited.document() && !sequence_add.valid()) {
                if (entry.model_available && ImGui::MenuItem(text("ui.SequencePane.add_selected_model").c_str())) {
                    add_sequence_asset(source, entry.ref, false);
                }
                if (animation && ImGui::MenuItem(text("ui.SequencePane.add_selected_animation").c_str())) {
                    add_sequence_asset(source, entry.ref, true);
                }
            }
        },
            language);
        settings_pane = std::make_unique<SettingsPane>(services.settings,
            services.jobs,
            *browser,
            *dictionary,
            language_preferences,
            language_error,
            [this](const std::string &id) {
            change_language(id);
        });
        inspector = std::make_unique<Inspection>(*services.materials.compiler,
            [this](const asset::AssetRef &ref, const source::SourceContext *installation, bool original) {
            browser->open_ref(ref, work_error, installation, original);
        },
            [this](const materials::ProgramKey &key) {
            requested_program = key;
        });
        if (!workspace.add(panel_types::assets,
                "assets",
                [this] {
            draw_asset_browser();
        },
                {},
                true) ||
            !workspace.add(panel_types::render,
                "render",
                [this] {
            empty_view->draw({}, text("ui.RenderViewport.open_a_model_map_or_animation_from_the_asset_browser"));
        },
                {},
                true) ||
            !workspace.add(panel_types::render,
                "render-2",
                [this] {
            secondary->draw();
        },
                "ui.Workspace.second_sequence_view") ||
            !workspace.add(panel_types::sequence_view,
                "sequence-view",
                [this] {
            draw_sequence_preview();
        },
                {},
                true) ||
            !workspace.add(panel_types::dictionary,
                "dictionary",
                [this] {
            dictionary->draw();
        }) ||
            !workspace.add(panel_types::material_programs,
                "material-programs",
                [this] {
            inspector->draw_programs(language);
        }) ||
            !workspace.add(panel_types::assembly,
                "assembly",
                [this] {
            assembly->draw(language);
        }) ||
            !workspace.add(panel_types::model_configuration,
                "model-configuration",
                [this] {
            model_configuration->draw(language);
        }) ||
            !workspace.add(panel_types::settings,
                "settings",
                [this] {
            settings_pane->draw(language);
        }) ||
            !workspace.add(panel_types::python_console,
                "python-console",
                [this] {
            python_console.draw(editor_channel, language);
        }) ||
            !workspace.add(panel_types::preview_settings, "preview-settings", [this] {
            draw_preview_settings();
        })) {
            failure = {"desktop_panels", "Unable to register workbench panels."};
            return false;
        }
        GUID session_guid{};
        wchar_t session_text[40]{};
        if (FAILED(CoCreateGuid(&session_guid)) ||
            !StringFromGUID2(session_guid, session_text, std::size(session_text))) {
            failure = {"automation_identity", "Could not identify this editor session"};
            return false;
        }
        if (!io::encode_utf16(session_text, edit_session_id, failure) ||
            (options.ui.automation && !start_automation(failure))) {
            return false;
        }
        if (!options.ui.script.empty()) {
            script.emplace();
            if (!script->open(options.ui.script, failure)) {
                return false;
            }
        }
        sequence_scan = requests.launch("desktop.sequence-list",
            [library = &services.workspace.sequences](jobs::TaskContext &task) -> tasks::Result<sequence::Scan> {
            const auto stop = task.stop_token();
            sequence::Scan result;
            diagnostics::Failure failure;
            if (!library->scan(result, failure, stop)) {
                return failure;
            }
            return result;
        });
        return true;
    }

    std::string NativeSession::State::text(std::string_view id) const {
        return localization::translate(id, language);
    }

    bool NativeSession::State::open_entry(const source::SourceContext &installation,
        preview::Request request,
        std::string label,
        diagnostics::Failure &failure) {
        const auto &reference = std::get<preview::AssetOrigin>(request.origin).asset;
        const auto original_asset = request.original_asset;
        for (const auto &existing : previews) {
            if (existing->reference == reference && existing->original_asset == original_asset &&
                existing->session.matches_dependencies(request.dependency_selections) &&
                (existing->failure.code.empty() || existing->has_texture())) {
                current_preview_id = existing->id;
                opened_preview_id = existing->id;
                workspace.show(existing->id);
                return true;
            }
        }
        const auto key = reference;
        preview::Session session;
        if (!application::open_preview(
                services.workspace.previews, installation, std::move(request), session, failure)) {
            return false;
        }
        open_asset(std::move(session), key, std::move(label), installation, {}, original_asset);
        return true;
    }

    bool NativeSession::State::open_assembly(
        const source::Registration &source, composition::ModelSource selection, diagnostics::Failure &failure) {
        preview::CompositionOrigin key{source.installation.identity, source.id, {}, selection};
        std::string label;
        std::visit([&](auto &value) {
            if constexpr (requires { value.display_name; }) {
                label = std::exchange(value.display_name, {});
            } else if constexpr (requires { value.base.display_name; }) {
                label = std::exchange(value.base.display_name, {});
            }
        }, key.selection);
        for (const auto &existing : previews) {
            const auto &origin = existing->assembly;
            if (origin && origin->registration == key.registration && origin->identity == key.identity &&
                origin->selection == key.selection) {
                current_preview_id = existing->id;
                opened_preview_id = existing->id;
                workspace.show(existing->id);
                return true;
            }
        }
        preview::Session session;
        if (!application::start_composition_preview(services.workspace.previews,
                services.workspace.characters,
                services.workspace.weapons,
                source.id,
                source.installation,
                std::move(selection),
                session,
                failure)) {
            return false;
        }
        open_asset(std::move(session), {}, std::move(label), source.installation);
        previews.back()->assembly = std::move(key);
        return true;
    }

    void NativeSession::State::open_model_material(
        const source::SourceContext &installation, const preview::Snapshot &model, ModelMaterials::Binding binding) {
        auto request = model.request;
        if (const auto *document = std::get_if<std::shared_ptr<const composition::ModelDocument>>(&model.source)) {
            if (!*document || binding.part >= (*document)->parts.size()) {
                return;
            }
            // 组装请求的依赖属于整个配置。材质编辑会话从该部件的完整原始引用重新核验。
            const auto &part = (*document)->parts[binding.part];
            request.origin = preview::AssetOrigin{part.asset_ref()};
            request.dependency_selections.clear();
        }
        request.configuration.values["lod"] = binding.lod;
        request.inspect_materials = true;
        preview::Session session;
        diagnostics::Failure failure;
        if (!application::open_preview(
                services.workspace.previews, installation, std::move(request), session, failure)) {
            application::NotificationCenter::begin(localization::message("ui.PreviewTab.loading_materials"))
                .finish({.failure = std::move(failure)});
            return;
        }
        open_asset(std::move(session), {}, text("ui.PreviewTab.materials"), installation, binding);
    }

    void NativeSession::State::open_asset(preview::Session session,
        std::optional<asset::AssetRef> reference,
        std::string label,
        std::optional<source::SourceContext> installation,
        std::optional<ModelMaterials::Binding> material,
        bool original_asset) {
        const auto id = "preview-" + std::to_string(session.id());
        if (label.empty()) {
            label = text("message.dock-controller.render_preview");
        }
        PreviewTab::OpenBoundMaterial open_material;
        std::shared_ptr<const source::SourceContext> material_source;
        if (installation) {
            material_source = std::make_shared<const source::SourceContext>(std::move(*installation));
            if (!material && !original_asset) {
                open_material = [this, source = material_source](const auto &model, auto binding) {
                    open_model_material(*source, model, binding);
                };
            }
        }
        auto tab = std::make_unique<PreviewTab>(id,
            std::move(label),
            std::move(reference),
            std::move(session),
            *preview_graphics,
            requests,
            services.workspace.catalog,
            services.materials,
            language,
            std::move(open_material),
            material,
            std::move(material_source),
            original_asset);
        if (lighting.configuration.lighting) {
            tab->view.set_lighting(*lighting.configuration.lighting);
        }
        previews.push_back(std::move(tab));
        current_preview_id = id;
        opened_preview_id = id;
    }

    PreviewTab *NativeSession::State::find_preview(std::string_view id) const {
        const auto found = std::ranges::find_if(previews, [&](const auto &tab) {
            return tab->id == id;
        });
        return found == previews.end() ? nullptr : found->get();
    }

    void NativeSession::State::open_material_program(const materials::ProgramKey &key) {
        if (const auto existing = program_documents.find(key); existing != program_documents.end()) {
            workspace.show(existing->second);
            return;
        }
        auto view = std::make_shared<Inspection::ProgramView>();
        view->key = key;
        const auto &compiler = *services.materials.compiler;
        if (compiler.compose(key, view->program, view->failure) &&
            compiler.program_source(key, view->original, view->failure)) {
            compiler.declaration_source(key, view->declaration, view->failure);
            for (const auto &phase : view->program->phases) {
                if (phase.name == "main") {
                    view->page = static_cast<int>(&phase - view->program->phases.data());
                    break;
                }
            }
        }
        auto title = key.program.empty() ? key.algorithm : key.program;
        if (!view->original.segments.empty()) {
            const auto &path = view->original.segments.front().origin;
            title = path.substr(path.find_last_of('/') + 1);
        }
        const auto id = "shader-" + std::to_string(next_program_document++);
        if (workspace.add_document(panel_types::material_shader, id, std::move(title), [this, view] {
            inspector->draw_program_source(*view, language);
        })) {
            program_documents.emplace(key, id);
        }
    }

    PreviewTab *NativeSession::State::current_preview() const {
        if (auto *selected = find_preview(current_preview_id)) {
            return selected;
        }
        return previews.empty() ? nullptr : previews.back().get();
    }

    std::string_view NativeSession::State::panel_target(std::string_view id) const {
        if (id == "timeline" || id == "sequenceViewport.viewport") {
            return "sequence-view";
        }
        if (id == "render" || id == "modelViewport.viewport" || id == "mapViewport.viewport") {
            if (const auto *tab = current_preview()) {
                return tab->id;
            }
            return "render";
        }
        for (const auto &tab : previews | std::views::reverse) {
            if (id == "original-asset" && tab->original_asset) {
                return tab->id;
            }
            if (!tab->snapshot) {
                continue;
            }
            const auto &source = tab->snapshot->source;
            if ((id == "image" && std::holds_alternative<std::shared_ptr<const asset::SourceImage>>(source)) ||
                (id == "audio" && std::holds_alternative<std::shared_ptr<const asset::SourceAudio>>(source)) ||
                (id == "material" && std::holds_alternative<std::shared_ptr<const asset::SourceMaterial>>(source)) ||
                (id == "original-asset" &&
                    std::holds_alternative<std::shared_ptr<const asset::SourceRecord>>(source))) {
                return tab->id;
            }
        }
        return id;
    }

    void NativeSession::State::collect_previews() {
        std::erase_if(retiring, [this](const auto &tab) {
            if (!tab->session.settled() || !tab->view.drained()) {
                return false;
            }
            tab->view.release_retired(releases, std::move(tab->snapshot));
            return true;
        });
    }

    void NativeSession::State::poll_previews() {
        collect_previews();
        const auto closed = workspace.take_closed_documents();
        for (const auto &id : closed) {
            std::erase_if(lui_tabs, [&](const auto &tab) {
                return tab->id == id;
            });
            std::erase_if(program_documents, [&](const auto &document) {
                return document.second == id;
            });
            if (const auto *tab = find_preview(id); tab && script_capture_view == &tab->view) {
                desktop->cancel_capture(script_capture);
                script_capture.reset();
                const diagnostics::Failure failure{"preview_closed", "The screenshot preview was closed"};
                reply(nullptr, &failure);
            }
            const auto found = std::ranges::find(previews, id, &PreviewTab::id);
            if (found != previews.end()) {
                (*found)->close();
                retiring.push_back(std::move(*found));
                previews.erase(found);
            }
        }
        if (auto program = std::exchange(requested_program, {})) {
            open_material_program(*program);
        }
        for (const auto &tab : lui_tabs) {
            tab->poll();
            if (std::exchange(tab->pending_registration, false)) {
                workspace.hide("render");
                workspace.add_document(panel_types::lui, tab->id, tab->title, [this, item = tab.get()] {
                    item->draw(language);
                });
            }
        }
        if (previews.empty() && lui_tabs.empty() && program_documents.empty() && !closed.empty()) {
            current_preview_id.clear();
            workspace.show("render");
        }
        for (const auto &tab : previews) {
            tab->poll(services.workspace.previews, settings_pane->automatic_images());
            tab->poll_material_names(services.sources.dictionary, name_epoch->load());
            if (std::exchange(tab->pending_registration, false)) {
                workspace.hide("render");
                const auto type = tab->original_asset ? panel_types::original_asset : panel_types::render;
                workspace.add_document(type, tab->id, tab->document_title(), [this, item = tab.get()] {
                    if (ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows)) {
                        current_preview_id = item->id;
                    }
                    item->draw(*inspector, previews, [this, item] {
                        render_preview_id = item->id;
                        render_jobs->set_sequence(false);
                        render_window.show();
                    });
                });
            } else {
                workspace.update_document_title(tab->id, tab->document_title());
            }
        }
    }

    void NativeSession::State::draw_sequence_preview() {
        sequence_layout.draw([this] {
            sequence_view->draw([this] {
                render_jobs->set_sequence(true);
                render_window.show();
            }, text("ui.Main.animation_project"));
        }, {}, [this] {
            draw_timeline();
        }, language);
    }

    void NativeSession::State::open_sequence(std::string id) {
        sequence_open.cancel();
        sequence_error = {};
        sequence_open = requests.launch("desktop.open-sequence",
            [services = services, id = std::move(id)](jobs::TaskContext &task) -> tasks::Result<sequence::Document> {
            const auto stop = task.stop_token();
            sequence::Document document;
            diagnostics::Failure failure;
            if (!application::open_sequence(
                    services.workspace.sequences, services.sources.library, id, document, failure, stop)) {
                return failure;
            }
            return document;
        });
    }

    void NativeSession::State::create_sequence(source::Registration registration, std::string name) {
        sequence_open = requests.launch("desktop.create-sequence",
            [services = services, registration = std::move(registration), name = std::move(name)](
                jobs::TaskContext &task) -> tasks::Result<sequence::Document> {
            sequence::Document document;
            diagnostics::Failure failure;
            if (!application::create_sequence(services.workspace.sequences,
                    services.sources.library,
                    registration,
                    name,
                    document,
                    failure,
                    task.stop_token())) {
                return failure;
            }
            return document;
        });
    }

    void NativeSession::State::import_sequence(std::filesystem::path path) {
        sequence_open = requests.launch("desktop.import-sequence",
            [services = services, path = std::move(path)](
                jobs::TaskContext &task) -> tasks::Result<sequence::Document> {
            sequence::Document document;
            diagnostics::Failure failure;
            if (!application::import_sequence(services.workspace.sequences,
                    services.sources.library,
                    path,
                    document,
                    failure,
                    task.stop_token())) {
                return failure;
            }
            return document;
        });
    }

    void NativeSession::State::add_sequence_asset(
        source::Registration registration, asset::AssetRef asset, bool animation) {
        const auto &document = edited.document();
        if (!document || registration.id != document->project.resource_id ||
            registration.installation.identity != document->project.identity || sequence_open.valid()) {
            sequence_error = {"sequence_source_mismatch",
                localization::message(
                    "ui.SequencePane.the_selected_source_must_belong_to_the_project_s_registered_installation_add_or")};
            return;
        }
        sequence_model.reset();
        sequence_error = {};
        if (!animation) {
            sequence_model = composition::NativeModelSource{asset.asset_id, 0};
        }
        sequence_add = requests.launch("desktop.read-sequence-source",
            [services = services,
                request =
                    application::SequenceSourceRequest{std::move(registration), std::move(asset), {}, animation, 0}](
                jobs::TaskContext &task) -> tasks::Result<sequence::PreparedSource> {
            sequence::PreparedSource source;
            diagnostics::Failure failure;
            if (!application::prepare_sequence_source(services.sources.library,
                    services.workspace.catalog,
                    services.workspace.characters,
                    services.workspace.weapons,
                    request,
                    source,
                    failure,
                    task.stop_token())) {
                return failure;
            }
            return source;
        });
        sequence_layout.show_timeline();
        workspace.show("sequence-view");
    }

    void NativeSession::State::prepare_sequence() {
        if (!edited.document()) {
            return;
        }
        sequence_prepare.cancel();
        sequence_geometry.cancel();
        sequence_geometry = {};
        sequence_pose.cancel();
        sequence_pose = {};
        evaluation.reset();
        const auto &document = *edited.document();
        if (document.project.objects.empty()) {
            sequence_prepare = {};
            prepared_sequence.reset();
            evaluation.reset();
            sequence_view->set_document({});
            secondary->set_document({});
            return;
        }
        const application::SequencePreviewRequest input{document.project, document.id, ++sequence_generation};
        sequence_prepare = requests.launch("desktop.prepare-sequence",
            [services = services, input, previous = prepared_sequence](
                jobs::TaskContext &task) -> tasks::Result<std::shared_ptr<const application::PreparedSequence>> {
            const auto stop = task.stop_token();
            auto result = std::make_shared<application::PreparedSequence>();
            diagnostics::Failure failure;
            if (!application::prepare_sequence(services.sources.library,
                    services.workspace.catalog,
                    services.workspace.previews,
                    services.workspace.characters,
                    services.workspace.weapons,
                    input,
                    previous.get(),
                    *result,
                    failure,
                    stop)) {
                return failure;
            }
            return std::shared_ptr<const application::PreparedSequence>(std::move(result));
        });
    }

    void NativeSession::State::poll() {
        browser->poll();
        exporter->poll();
        dictionary->poll();
        assembly->poll();
        model_configuration->poll();
        render_jobs->poll();
        updater->poll();
        poll_previews();
        if (sequence_import) {
            std::filesystem::path path;
            if (sequence_import->take(path, sequence_error)) {
                sequence_import.reset();
                if (!path.empty()) {
                    import_sequence(std::move(path));
                }
            }
        }
        if (sequence_scan.valid() && sequence_scan.ready()) {
            auto result = sequence_scan.get();
            sequence_scan = {};
            if (result) {
                sequences = std::move(result).value();
            } else {
                sequence_error = result.error();
            }
        }
        if (sequence_open.valid() && sequence_open.ready()) {
            auto result = sequence_open.get();
            sequence_open = {};
            if (!result) {
                sequence_error = result.error();
            } else if (edited.load(std::move(result).value(), sequence_error)) {
                sequence_add.cancel();
                sequence_add = {};
                selected_clip = 0;
                selected_object = 0;
                time = 0;
                sequence_playing = false;
                evaluation.reset();
                sequence_view->set_document({});
                secondary->set_document({});
                const auto &document = *edited.document();
                if (std::ranges::find(sequences.documents, document.id, &sequence::Document::id) ==
                    sequences.documents.end()) {
                    sequences.documents.push_back(document);
                }
                prepare_sequence();
                workspace.show("sequence-view");
            }
        }
        if (sequence_add.valid() && sequence_add.ready()) {
            auto result = sequence_add.get();
            sequence_add = {};
            if (!result) {
                sequence_error = result.error();
            } else {
                sequence::SourceEditResult added;
                const auto &source = result.value();
                if (source.animation) {
                    edited.add(sequence::AnimationEdit{source.animation, source.label, {}, selected_object, {}, time},
                        added,
                        sequence_error);
                } else if (source.model && sequence_model) {
                    edited.add(sequence::ModelEdit{source.model, *sequence_model, source.label}, added, sequence_error);
                    if (added.changed) {
                        selected_object = added.target;
                    }
                }
                if (added.changed) {
                    prepare_sequence();
                }
            }
        }
        if (sequence_prepare.valid() && sequence_prepare.ready()) {
            auto result = sequence_prepare.get();
            sequence_prepare = {};
            if (!result) {
                sequence_error = result.error();
            } else {
                prepared_sequence = std::move(result).value();
                evaluation.reset();
                if (prepared_sequence->playback) {
                    evaluation = std::make_shared<sequence::EvaluationWorkspace>(prepared_sequence->playback);
                }
                if (prepared_sequence->snapshot) {
                    sequence_geometry = start_preview_geometry(
                        requests, services.workspace.catalog, services.materials, prepared_sequence->snapshot);
                } else {
                    sequence_view->set_document({});
                    secondary->set_document({});
                }
            }
        }
        if (sequence_geometry.valid() && sequence_geometry.ready()) {
            auto result = sequence_geometry.get();
            sequence_geometry = {};
            if (!result) {
                sequence_error = result.error();
            } else {
                auto document = std::move(result).value();
                sequence_view->set_document(document);
                secondary->set_document(std::move(document));
                seek_sequence(time);
            }
        }
        if (sequence_pose.valid() && sequence_pose.ready()) {
            auto result = sequence_pose.get();
            sequence_pose = {};
            if (result) {
                auto pose = std::move(result).value();
                sequence_view->set_pose(pose);
                secondary->set_pose(std::move(pose));
            } else {
                sequence_error = result.error();
                sequence_playing = false;
            }
        }
        if (evaluation && sequence_pose_dirty && !sequence_pose.valid() && !sequence_geometry.valid()) {
            sequence_pose_dirty = false;
            sequence_pose = requests.launch("desktop.evaluate-sequence-pose",
                [evaluation = evaluation, time = time, playing = sequence_playing](
                    jobs::TaskContext &task) -> tasks::Result<std::shared_ptr<const pipeline::GeometryPose>> {
                diagnostics::Failure failure;
                std::shared_ptr<const pipeline::GeometryPose> pose;
                if (task.stop_token().stop_requested()) {
                    return diagnostics::Failure{
                        "cancelled", "Sequence pose request was cancelled", diagnostics::FailureKind::cancelled};
                }
                if (!preview::evaluate_sequence_pose(*evaluation, time, playing, pose, failure)) {
                    return failure;
                }
                return pose;
            });
        }
    }

    bool NativeSession::State::save_sequence() {
        const auto &document = edited.document();
        if (!document || !edited.dirty()) {
            return true;
        }
        sequence::Document saved;
        return services.workspace.sequences.save(document->id, document->project, saved, sequence_error) &&
            edited.accept_saved(saved, sequence_error);
    }

    bool NativeSession::State::move_sequence_clip(
        std::uint64_t id, float start, bool &changed, diagnostics::Failure &failure) {
        if (!edited.document()) {
            failure = {"no_document", "Open a sequence document first"};
            return false;
        }
        auto project = edited.document()->project;
        const auto clip = std::ranges::find(project.clips, id, &sequence::Clip::id);
        if (clip == project.clips.end()) {
            failure = {"invalid_parameters", "Select a clip by ID and supply its new start in seconds"};
            return false;
        }
        clip->start = start;
        if (!edited.apply(std::move(project), changed, failure)) {
            return false;
        }
        if (changed) {
            prepare_sequence();
        }
        return true;
    }

    bool NativeSession::State::change_sequence_history(bool redo, bool &changed, diagnostics::Failure &failure) {
        if (!(redo ? edited.redo(changed, failure) : edited.undo(changed, failure))) {
            return false;
        }
        if (changed) {
            prepare_sequence();
        }
        return true;
    }

    void NativeSession::State::seek_sequence(float seconds) {
        if (!evaluation) {
            return;
        }
        time = std::clamp(seconds, 0.0F, evaluation->playback().duration);
        sequence_pose_dirty = true;
    }

    void NativeSession::State::draw_timeline() {
        const auto &document = edited.document();
        const auto label = document ? document->name : text("ui.Main.animation_project");
        ImGui::BeginDisabled(edited.dirty() || sequence_open.valid() || sequence_import);
        if (ImGui::BeginCombo("##animation-project", label.c_str())) {
            for (const auto &available : sequences.documents) {
                if (ImGui::Selectable(available.name.c_str(), document && available.id == document->id)) {
                    open_sequence(available.id);
                }
            }
            ImGui::EndCombo();
        }
        ImGui::InputText("##sequence-name", sequence_name.data(), sequence_name.size());
        if (const auto &source = browser->registration();
            source && sequence_name.front() && ImGui::Button(text("ui.SequencePane.new").c_str())) {
            create_sequence(*source, sequence_name.data());
        }
        if (ImGui::Button(text("ui.SequencePane.import_and_open").c_str())) {
            sequence_import = FolderDialog::open_sequence();
        }
        ImGui::EndDisabled();
        if (!sequence_error.code.empty()) {
            ImGui::TextWrapped("%s", localization::render(sequence_error.message, language).c_str());
        }
        if (!document) {
            return;
        }
        if (ImGui::Button(text("ui.SequencePane.save").c_str())) {
            save_sequence();
        }
        ImGui::SameLine();
        ImGui::BeginDisabled(!edited.can_undo());
        if (ImGui::Button(text("ui.SequencePane.undo").c_str())) {
            bool changed = false;
            change_sequence_history(false, changed, sequence_error);
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
        ImGui::BeginDisabled(!edited.can_redo());
        if (ImGui::Button(text("ui.SequencePane.redo").c_str())) {
            bool changed = false;
            change_sequence_history(true, changed, sequence_error);
        }
        ImGui::EndDisabled();
        if (evaluation) {
            const float duration = evaluation->playback().duration;
            const auto action = text(sequence_playing ? "ui.AnimationTimeline.pause" : "ui.AnimationTimeline.play");
            if (ui::tool_button(
                    "##timeline-transport", sequence_playing ? ui::Icon::pause : ui::Icon::play, action.c_str()) ||
                (ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows) && !ImGui::GetIO().WantTextInput &&
                    ImGui::IsKeyPressed(ImGuiKey_Space, false))) {
                sequence_playing = !sequence_playing;
                if (sequence_playing && time >= duration) {
                    seek_sequence(0);
                }
            }
            ImGui::SameLine();
            ImGui::Checkbox(text("ui.AnimationTimeline.loop").c_str(), &sequence_loop);
            if (ImGui::SliderFloat("##sequence-time", &time, 0.0F, duration, "%.3f s")) {
                seek_sequence(time);
            }
        }
        {
            const auto &objects = document->project.objects;
            const auto current = std::ranges::find(objects, selected_object, &sequence::Object::id);
            const auto caption = current == objects.end() ? text("ui.SequencePane.select_object") : current->label;
            if (ImGui::BeginCombo("##sequence-object", caption.c_str())) {
                for (const auto &object : objects) {
                    const auto label = object.label + "###" + std::to_string(object.id);
                    if (ImGui::Selectable(label.c_str(), object.id == selected_object)) {
                        selected_object = object.id;
                    }
                }
                ImGui::EndCombo();
            }
        }
        const auto &clips = document->project.clips;
        float end = 1.0F;
        for (const auto &clip : clips) {
            end = std::max(end, clip.start + clip.duration);
        }
        for (std::size_t index = 0; index < clips.size(); ++index) {
            const auto &clip = clips[index];
            ImGui::PushID(reinterpret_cast<const void *>(static_cast<std::uintptr_t>(clip.id)));
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted(clip.label.c_str());
            ImGui::SameLine();
            const float width = std::max(80.0F, ImGui::GetContentRegionAvail().x);
            const float start = selected_clip == index && moving_clip_start ? *moving_clip_start : clip.start;
            const auto row = ImGui::GetCursorScreenPos();
            const ImVec2 left{row.x + width * start / end, row.y};
            const ImVec2 right{std::min(row.x + width, left.x + std::max(8.0F, width * clip.duration / end)),
                row.y + ImGui::GetFrameHeight()};
            auto *draw = ImGui::GetWindowDrawList();
            draw->AddRectFilled(left,
                right,
                ImGui::GetColorU32(selected_clip == index ? ImGuiCol_HeaderActive : ImGuiCol_Header),
                3.0F);
            ImGui::InvisibleButton("##clip", {width, ImGui::GetFrameHeight()});
            if (ImGui::IsItemActivated()) {
                selected_clip = index;
                if (ImGui::GetIO().MousePos.x >= left.x && ImGui::GetIO().MousePos.x <= right.x) {
                    moving_clip_start = clip.start;
                }
            }
            if (selected_clip == index && moving_clip_start) {
                if (ImGui::IsItemActive() && ImGui::IsMouseDragging(ImGuiMouseButton_Left)) {
                    moving_clip_start =
                        std::max(0.0F, clip.start + ImGui::GetMouseDragDelta(ImGuiMouseButton_Left).x * end / width);
                }
                if (ImGui::IsItemDeactivated()) {
                    const auto start = *moving_clip_start;
                    moving_clip_start.reset();
                    bool changed = false;
                    if (move_sequence_clip(clip.id, start, changed, sequence_error) && changed) {
                        ImGui::PopID();
                        return;
                    }
                }
            }
            ImGui::PopID();
        }
        if (selected_clip < clips.size()) {
            float start = clips[selected_clip].start;
            if (ImGui::InputFloat("##clip-start", &start, 0, 0, "%.3f s", ImGuiInputTextFlags_EnterReturnsTrue)) {
                bool changed = false;
                move_sequence_clip(clips[selected_clip].id, start, changed, sequence_error);
            }
        }
    }

    void NativeSession::State::change_language(const std::string &id) {
        auto next = language_preferences;
        next.language = id;
        language_error = {};
        auto selected = ui_language(next);
        const bool changed = selected != language;
        localization::LanguageMessages messages;
        if (changed && !localization::read_language(selected, messages, language_error)) {
            return;
        }
        if (!services.settings.save(next, language_error)) {
            return;
        }
        language_preferences = std::move(next);
        if (!changed) {
            return;
        }
        localization::select_language(std::move(messages));
        language = std::move(selected);
        workspace.set_language(language);
        browser->set_language(language);
        empty_view->set_language(language);
        for (const auto &tab : previews) {
            tab->set_language(language);
        }
        sequence_view->set_language(language);
        secondary->set_language(language);
        exporter->set_language(language);
        dictionary->set_language(language);
    }

    void NativeSession::State::draw_asset_browser() {
        using View = CatalogPane::View;
        struct Category {
            View view;
            ui::Icon icon;
            const char *label;
        };
        constexpr std::array categories{
            Category{View::assets, ui::Icon::list, "ui.AssetPane.asset"},
            Category{View::assembly, ui::Icon::assembly, "ui.AssemblyPane.assembly"},
            Category{View::maps, ui::Icon::map, "ui.AssetPane.map"},
            Category{View::particles, ui::Icon::sun, "ui.AssetPane.particles"},
            Category{View::ui, ui::Icon::layers, "ui.AssetPane.ui"},
        };
        static_assert(categories.size() == static_cast<std::size_t>(View::count));
        const float scale = ImGui::GetFontSize() / ui::body_size;
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {4.0F * scale, 4.0F * scale});
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {4.0F * scale, 4.0F * scale});
        ImGui::PushStyleColor(ImGuiCol_ChildBg, ImGui::GetStyleColorVec4(ImGuiCol_TitleBg));
        if (ImGui::BeginChild("##browser-rail", {44.0F * scale, 0.0F}, ImGuiChildFlags_AlwaysUseWindowPadding)) {
            for (const auto &category : categories) {
                ImGui::PushID(category.label);
                if (ui::navigation_item("##category",
                        category.icon,
                        text(category.label).c_str(),
                        browser_view == category.view,
                        true)) {
                    browser->commit_search(browser_view);
                    browser_view = category.view;
                }
                ImGui::PopID();
            }
            const float button_size = ImGui::GetFrameHeight();
            ImGui::SetCursorPosY(std::max(
                ImGui::GetCursorPosY(), ImGui::GetCursorPosY() + ImGui::GetContentRegionAvail().y - button_size));
            ImGui::SetCursorPosX((ImGui::GetWindowWidth() - button_size) / 2.0F);
            if (ui::tool_button("##browser-settings", ui::Icon::settings, text("ui.Main.settings_2").c_str())) {
                open_settings(SettingsPage::library);
            }
        }
        ImGui::EndChild();
        ImGui::PopStyleColor();
        ImGui::PopStyleVar(2);
        ImGui::SameLine(0.0F, 0.0F);
        ImGui::PushID(static_cast<int>(browser_view));
        if (ImGui::BeginChild("##browser-content",
                {},
                ImGuiChildFlags_AlwaysUseWindowPadding,
                ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse)) {
            browser->draw(browser_view);
        }
        ImGui::EndChild();
        ImGui::PopID();
    }

    void NativeSession::State::draw_status_bar() {
        const float scale = ImGui::GetMainViewport()->DpiScale;
        const float bar_height = 30.0F * scale;
        constexpr ImGuiWindowFlags flags = ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoScrollbar |
            ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoBringToFrontOnFocus;
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {12.0F * scale, 3.0F * scale});
        ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0F);
        const bool draw_bar = ImGui::BeginViewportSideBar(
            "##workbench-status", ImGui::GetMainViewport(), ImGuiDir_Down, bar_height, flags);
        ImGui::PopStyleVar(2);
        if (draw_bar) {
            const auto &entries = notification_view.refresh();

            const auto pos = ImGui::GetWindowPos();
            const auto width = ImGui::GetWindowWidth();
            auto &draw = *ImGui::GetWindowDrawList();
            draw.AddLine(pos, {pos.x + width, pos.y}, ImGui::GetColorU32(ImGuiCol_Border));
            ImGui::PushFont(nullptr, 14.0F);
            ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, {8.0F * scale, 3.0F * scale});
            ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 0.0F);
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4{});
            const float button_y = (bar_height - ImGui::GetFrameHeight()) / 2.0F;
            auto notification_label = text("ui.Main.background_tasks");
            if (entries.active_count) {
                notification_label += "  " + std::to_string(entries.active_count);
            }
            const float anchor_right = width - 8.0F * scale;
            const float button_x = anchor_right - ui::toolbar_button_width(notification_label.c_str());
            ImGui::SetCursorPos({button_x, button_y});
            const bool toggled = ui::toolbar_button(
                ui::Icon::bell, (notification_label + "###notification-center").c_str(), notifications.visible());
            const bool shortcut = ImGui::Shortcut(
                ImGuiMod_Ctrl | ImGuiKey_3, ImGuiInputFlags_RouteGlobal | ImGuiInputFlags_RouteUnlessBgFocused);

            const auto *preview = current_preview();
            const auto *map_status = preview ? preview->map_status() : nullptr;
            const auto *map_error = preview ? preview->map_error() : nullptr;
            const bool preview_failed = preview && !preview->failure.code.empty() &&
                preview->failure.kind != diagnostics::FailureKind::cancelled;
            const auto &catalog_failure = browser->failure(browser_view);
            const bool catalog_failed =
                !catalog_failure.code.empty() && catalog_failure.kind != diagnostics::FailureKind::cancelled;
            const bool busy =
                (preview && preview->preparing() && preview->failure.code.empty()) || browser->busy(browser_view);
            const auto status = text(preview_failed                              ? "ui.Main.preview_failed"
                    : catalog_failed                                             ? "ui.Main.could_not_load_assets"
                    : map_status && (map_error || preview->preparing() || !busy) ? map_status
                    : busy                                                       ? "ui.Main.loading"
                    : browser->registration()                                    ? "ui.Main.ready"
                                                                                 : "ui.Main.no_catalog");
            const auto dot_color = busy && !preview_failed && !catalog_failed && !map_error
                ? ImGui::GetColorU32(ImGuiCol_NavCursor)
                : ui::status_ink(preview_failed || catalog_failed || map_error);
            draw.AddCircleFilled({pos.x + 15.0F * scale, pos.y + bar_height / 2.0F}, 3.0F * scale, dot_color);

            const ImVec2 label_pos{pos.x + 25.0F * scale, pos.y + (bar_height - ImGui::GetFontSize()) / 2.0F};
            const float label_end = pos.x + button_x - 8.0F * scale;
            if (label_end > label_pos.x) {
                draw.PushClipRect(label_pos, {label_end, pos.y + bar_height}, true);
                draw.AddText(label_pos, ImGui::GetColorU32(ImGuiCol_TextDisabled), status.c_str());
                if (map_error && !preview_failed && !catalog_failed &&
                    ImGui::IsMouseHoveringRect(label_pos, {label_end, pos.y + bar_height})) {
                    ImGui::SetTooltip(
                        "%s · %s", map_error->code.c_str(), localization::render(map_error->message, language).c_str());
                }
                draw.PopClipRect();
            }
            ImGui::PopStyleColor();
            ImGui::PopStyleVar(2);
            ImGui::PopFont();
            notifications.draw({pos.x + anchor_right, pos.y}, toggled || shortcut, entries, language);
        }
        ImGui::End();
    }

    bool NativeSession::State::draw_title_bar() {
        if (!ImGui::BeginMainMenuBar()) {
            desktop->set_title_bar_drag_region(0, 0, 0);
            return false;
        }
        bool close = false;
        if (ImGui::BeginMenu(menu_label(text("ui.Main.file")).c_str())) {
            if (ImGui::MenuItem(text("ui.Main.settings").c_str())) {
                open_settings(SettingsPage::library);
            }
            ImGui::Separator();
            close = ImGui::MenuItem(text("ui.Main.close_window").c_str());
            ImGui::EndMenu();
        }
        if (ImGui::BeginMenu(menu_label(text("ui.Main.view")).c_str())) {
            workspace.draw_view_menu_items();
            if (ImGui::MenuItem(text("ui.ExportDialog.export_assets").c_str(), nullptr, export_window.visible())) {
                if (export_window.visible()) {
                    export_window.hide();
                } else {
                    export_window.show();
                }
            }
            if (ImGui::MenuItem(text("ui.Workspace.offline_render").c_str(), nullptr, render_window.visible())) {
                if (render_window.visible()) {
                    render_window.hide();
                } else {
                    render_window.show();
                }
            }
            ImGui::Separator();
            if (ImGui::MenuItem(text("ui.Python.local_automation").c_str(), nullptr, bool(editor_pipe))) {
                if (editor_pipe) {
                    editor_pipe.reset();
                } else if (diagnostics::Failure failure; !start_automation(failure)) {
                    application::NotificationCenter::begin(localization::message("ui.Python.local_automation"))
                        .finish({.failure = std::move(failure)});
                }
            }
            if (ImGui::MenuItem(text("ui.Main.background_tasks").c_str(), "Ctrl+3", notifications.visible())) {
                notifications.request_visible(!notifications.visible());
            }
            ImGui::EndMenu();
        }
        if (ImGui::BeginMenu(menu_label(text("ui.Main.help")).c_str())) {
            if (ImGui::MenuItem(text("ui.UpdateDialog.check").c_str())) {
                show_updates();
            }
            if (ImGui::MenuItem(text("ui.Main.about_qcodex").c_str())) {
                about.show();
            }
            ImGui::EndMenu();
        }
        const auto origin = ImGui::GetWindowPos();
        const auto menus_end = ImGui::GetCursorScreenPos();
        const float right = origin.x + ImGui::GetWindowWidth();
        const float height = ImGui::GetWindowHeight();
        const float buttons_left = std::max(menus_end.x, right - 4.0F * ImGui::GetFrameHeight() - 1.0F);
        constexpr float caption_icon_scale = 0.82F;
        ImGui::SetCursorScreenPos({buttons_left, origin.y});
        const bool change_theme = ui::tool_button("##title-theme",
            preferences.dark ? ui::Icon::sun : ui::Icon::moon,
            text(preferences.dark ? "ui.Main.switch_to_light_theme" : "ui.Main.switch_to_dark_theme").c_str(),
            caption_icon_scale);
        ImGui::SameLine(0.0F, 0.0F);
        ImGui::BeginDisabled(options.ui.offscreen);
        if (ui::tool_button(
                "##title-minimize", ui::Icon::minimize, text("ui.Main.minimize").c_str(), caption_icon_scale)) {
            desktop->minimize_main_window();
        }
        ImGui::SameLine(0.0F, 0.0F);
        if (ui::tool_button("##title-maximize",
                desktop->main_window_maximized() ? ui::Icon::restore : ui::Icon::maximize,
                text("ui.Main.maximize_or_restore").c_str(),
                caption_icon_scale)) {
            desktop->toggle_main_window_maximized();
        }
        ImGui::EndDisabled();
        ImGui::SameLine(0.0F, 0.0F);
        close = ui::tool_button(
                    "##title-close", ui::Icon::close, text("ui.Main.close_window").c_str(), caption_icon_scale) ||
            close;
        ImGui::GetWindowDrawList()->AddLine({origin.x, origin.y + height - 0.5F},
            {right, origin.y + height - 0.5F},
            ImGui::GetColorU32(ImGuiCol_Border));

        const bool popup_open = ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel);
        const auto viewport_origin = ImGui::GetMainViewport()->Pos;
        desktop->set_title_bar_drag_region(static_cast<int>(std::ceil(menus_end.x - viewport_origin.x)),
            static_cast<int>(buttons_left - viewport_origin.x),
            popup_open ? 0 : static_cast<int>(origin.y + height - viewport_origin.y));
        ImGui::EndMainMenuBar();
        if (change_theme) {
            preferences.dark = !preferences.dark;
        }
        return close;
    }

    void NativeSession::State::open_settings(SettingsPage page) {
        settings_pane->show(page);
        workspace.show("settings");
    }

    void NativeSession::State::draw_preview_settings() {
        const auto choice =
            std::array{"ui.Main.asset_browser", "ui.SequencePane.scene_playback", "ui.Workspace.second_sequence_view"};
        auto *current = current_preview();
        const auto views =
            std::array{current ? &current->view : empty_view.get(), sequence_view.get(), secondary.get()};
        if (ImGui::BeginCombo("##preview-settings-view", text(choice[settings_view]).c_str())) {
            for (int i = 0; i < static_cast<int>(choice.size()); ++i) {
                if (ImGui::Selectable(text(choice[i]).c_str(), i == settings_view)) {
                    settings_view = i;
                }
            }
            ImGui::EndCombo();
        }
        constexpr std::array modes{"Lit", "Unlit", "Wireframe", "Normals"};
        auto &settings_target = *views[settings_view];
        const auto view_mode = settings_target.display_mode();
        auto flags = settings_target.overlays();
        auto mode = static_cast<int>(view_mode);
        if (ImGui::Combo("##surface-mode", &mode, modes.data(), static_cast<int>(modes.size()))) {
            settings_target.set_display(static_cast<render::SurfaceMode>(mode), flags);
        }
        if (ImGui::CheckboxFlags(text("ui.SequencePane.skeleton_details").c_str(), &flags, render::display_skeleton)) {
            settings_target.set_display(static_cast<render::SurfaceMode>(mode), flags);
        }
        if (!lighting.configuration.lighting) {
            lighting.configuration.lighting = preview::default_lighting();
        }
        auto options = *lighting.configuration.lighting;
        auto &rig = options.rigs[options.preset];
        if (ImGui::SliderFloat("EV", &rig.exposure, -8, 8) && preview::validate_lighting(options, preferences_error)) {
            lighting.configuration.lighting = options;
            for (auto *view : views) {
                view->set_lighting(options);
            }
        }
        if (ImGui::Button(text("ui.SequencePane.save").c_str())) {
            services.settings.save(lighting, preferences_error);
        }
        const auto snapshot = current && !current->is_bound_material() ? current->snapshot : nullptr;
        if (snapshot && !snapshot->request.previewer_id.empty()) {
            const auto &request = snapshot->request;
            if (preview_settings_session != snapshot->session_id) {
                preview_settings_session = snapshot->session_id;
                preview_settings_json.fill(0);
                std::string values;
                if (!glz::write<serialization::JsonWriteOptions{}>(request.configuration.values, values) &&
                    values.size() < preview_settings_json.size()) {
                    std::ranges::copy(values, preview_settings_json.begin());
                }
            }
            ImGui::TextUnformatted(request.previewer_id.c_str());
            ImGui::InputTextMultiline(
                "##previewer-configuration", preview_settings_json.data(), preview_settings_json.size(), {-1, 120});
            if (ImGui::Button(text("ui.Workspace.apply_previewer_settings").c_str())) {
                auto configuration = request.configuration;
                const std::string_view json = preview_settings_json.data();
                if (const auto error = glz::read<serialization::JsonReadOptions{}>(configuration.values, json)) {
                    preferences_error = {"invalid_preview_configuration", glz::format_error(error, json)};
                } else if (current->session.update(configuration, preferences_error)) {
                    preview::save_factory_configuration(services.settings.root() / L"previewers",
                        request.previewer_id,
                        configuration,
                        preferences_error);
                }
            }
        }
        if (!preferences_error.code.empty()) {
            ImGui::TextWrapped("%s", localization::render(preferences_error.message, language).c_str());
        }
    }

    void NativeSession::State::show_updates() {
        update_window.show();
        updater->check_on_first_open();
    }

    void NativeSession::State::hide_updates() {
        update_window.hide();
        if (updater->install_pending()) {
            updater->cancel_install();
            cancel_exit = true;
        }
    }

    void NativeSession::State::draw_updates() {
        if (!update_window.visible()) {
            return;
        }
        const auto title = text("ui.UpdateDialog.check");
        const auto close_label = localization::render(localization::message("ui.UiDialog.close", {title}), language);
        if (!update_window.begin(*desktop, title, close_label, 590.0F)) {
            if (!update_window.visible()) {
                hide_updates();
            }
            return;
        }
        const bool install = updater->draw(language);
        update_window.end();
        if (install) {
            exit = request_exit();
        }
    }

    void NativeSession::State::draw_export_windows() {
        const auto begin = [this](ToolWindow &window, const std::string &title) {
            const auto close_label =
                localization::render(localization::message("ui.UiDialog.close", {title}), language);
            return window.begin(*desktop, title, close_label, 960.0F);
        };
        if (export_window.visible() && begin(export_window, exporter->title())) {
            const bool close = exporter->draw();
            export_window.end();
            if (close) {
                export_window.hide();
            }
        }
        if (render_window.visible() && begin(render_window, text("ui.Workspace.offline_render"))) {
            const auto *selected = render_preview_id.empty() ? current_preview() : find_preview(render_preview_id);
            const bool close = render_jobs->draw(selected ? selected->view : *empty_view,
                *sequence_view,
                prepared_sequence ? prepared_sequence->playback : nullptr,
                settings_pane->denoise(),
                language);
            render_window.end();
            if (close) {
                render_window.hide();
            }
        }
    }

    std::optional<std::uint32_t> NativeSession::State::surface_viewport(std::string_view target) const {
        if (target == "about") {
            return about.viewport();
        }
        if (target == "render-jobs") {
            return render_window.viewport();
        }
        if (target == "model-export" || target == "export") {
            return export_window.viewport();
        }
        return target == "updates" ? update_window.viewport() : workspace.viewport(panel_target(target));
    }

    void NativeSession::State::draw_exit() {
        const auto title = text("ui.Main.close_window") + "###close-workbench";
        if (std::exchange(open_exit, false)) {
            if (updater->install_pending()) {
                if (const auto host = update_window.viewport()) {
                    if (const auto *viewport = ImGui::FindViewportByID(*host)) {
                        ImGui::SetNextWindowViewport(viewport->ID);
                        ImGui::SetNextWindowPos(viewport->GetCenter(), ImGuiCond_Appearing, {0.5F, 0.5F});
                    }
                }
            }
            ImGui::OpenPopup(title.c_str());
        }
        const bool cancelled = std::exchange(cancel_exit, false);
        if (cancelled) {
            updater->cancel_install();
        }
        if (!ImGui::BeginPopupModal(title.c_str())) {
            return;
        }
        if (cancelled || (!edited.dirty() && !model_configuration->dirty() && close_error.code.empty())) {
            updater->cancel_install();
            ImGui::CloseCurrentPopup();
            ImGui::EndPopup();
            return;
        }
        if (edited.dirty() || model_configuration->dirty()) {
            if (edited.dirty()) {
                ImGui::TextUnformatted(edited.document()->name.c_str());
            }
            if (model_configuration->dirty()) {
                ImGui::TextUnformatted(text("ui.Workspace.model_configuration").c_str());
            }
            if (ImGui::Button(text("ui.SequencePane.save").c_str())) {
                if (model_configuration->save(close_error) && save_sequence()) {
                    ImGui::CloseCurrentPopup();
                    exit = request_exit();
                } else if (close_error.code == "model_configuration_path") {
                    ImGui::CloseCurrentPopup();
                    workspace.show("model-configuration");
                }
            }
            ImGui::SameLine();
            if (ImGui::Button(text("ui.SequencePane.discard_changes_and_continue").c_str())) {
                discard_changes = true;
                ImGui::CloseCurrentPopup();
                exit = request_exit();
            }
        } else if (!close_error.code.empty()) {
            ImGui::TextWrapped("%s", localization::render(close_error.message, language).c_str());
        }
        if (ImGui::Button(text("ui.CharactersPane.cancel").c_str()) || ImGui::Shortcut(ImGuiKey_Escape)) {
            updater->cancel_install();
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }

    void NativeSession::State::reply(ScriptValue result, const diagnostics::Failure *failure) {
        script->respond(*script_request, std::move(result), failure);
        script_request.reset();
        script_capture_view = nullptr;
        script_capture_frame.reset();
        if (failure && !script->live()) {
            script_status = 1;
            script.reset();
            exit = options.ui.offscreen || request_exit();
        }
    }

    bool NativeSession::State::poll_script_capture() {
        if (!script_capture) {
            return false;
        }
        if (!script_capture->failure.code.empty()) {
            const auto failure = std::move(script_capture->failure);
            script_capture.reset();
            reply(nullptr, &failure);
            return true;
        }
        if (!script_capture->completion || !script_capture->completion->retired()) {
            return true;
        }
        if (script_capture_view &&
            (script_capture_view->frame_state().revision != script_capture_frame->revision ||
                surface_viewport(script_capture_target) != script_capture_frame->viewport)) {
            const diagnostics::Failure superseded{"superseded", "The view moved or changed during the screenshot"};
            script_capture.reset();
            reply(nullptr, &superseded);
            return true;
        }
        render::RenderedFrame frame;
        preview::FramePublication published;
        const bool presented = script_capture->presented;
        diagnostics::Failure failure;
        const bool success = script_capture->image.read(frame, failure) &&
            application::publish_capture_frame(
                services.workspace.exports, script_capture_path, std::move(frame), {}, published, failure, {});
        script_capture.reset();
        if (!success) {
            reply(nullptr, &failure);
        } else {
            auto path = std::filesystem::absolute(script_capture_path);
            std::string utf8;
            if (!io::encode_path(path, utf8, failure)) {
                reply(nullptr, &failure);
            } else {
                ScriptValue::object_t result{{"path", utf8}, {"gpuComplete", true}, {"presented", presented}};
                if (script_capture_frame) {
                    result.emplace("generation", script_capture_frame->generation);
                    result.emplace("viewRevision", script_capture_frame->revision);
                    result.emplace("viewport", script_capture_frame->viewport);
                }
                reply(std::move(result));
            }
        }
        return true;
    }

    bool NativeSession::State::poll_gpu_capture() {
        if (!script_gpu) {
            return false;
        }
        if (!script_gpu->finished()) {
            return true;
        }
        auto completed = std::exchange(script_gpu, {});
        if (!completed->failure.code.empty()) {
            desktop->cancel_capture(script_capture);
            script_capture.reset();
            reply(nullptr, &completed->failure);
            return true;
        }
        if (script_capture && (!script_capture->completion || !script_capture->completion->retired()) &&
            script_capture->failure.code.empty()) {
            script_gpu = std::move(completed);
            return true;
        }
        diagnostics::Failure failure;
        std::string json;
        ScriptValue decoded;
        std::string rendered_frame;
        const ScriptValue::object_t frame_fact{
            {"viewport", completed->viewport}, {"gpuComplete", true}, {"presented", completed->presented}};
        if (glz::write<serialization::JsonWriteOptions{}>(frame_fact, rendered_frame)) {
            const diagnostics::Failure malformed{"capture_metadata", "Cannot encode the completed capture window"};
            reply(nullptr, &malformed);
            return true;
        }
        if (!application::capture_report(*completed->result, script_gpu_correlation, rendered_frame, json, failure)) {
            reply(nullptr, &failure);
            return true;
        }
        if (const auto error = glz::read<serialization::JsonReadOptions{}>(decoded, json)) {
            failure = {"invalid_report", glz::format_error(error, json)};
            reply(nullptr, &failure);
            return true;
        }
        if (script_capture) {
            auto capture = std::exchange(script_capture, {});
            render::RenderedFrame frame;
            preview::FramePublication publication;
            failure = capture->failure;
            if (failure.code.empty() && capture->image.read(frame, failure) &&
                application::publish_capture_frame(
                    services.workspace.exports, script_capture_path, std::move(frame), {}, publication, failure, {})) {
                std::string path;
                if (io::encode_path(std::filesystem::absolute(script_capture_path), path, failure)) {
                    decoded["screenshot"] =
                        ScriptValue::object_t{{"path", path}, {"gpuComplete", true}, {"presented", capture->presented}};
                }
            }
            if (!failure.code.empty()) {
                decoded["screenshotError"] = ScriptValue::object_t{
                    {"code", failure.code}, {"message", localization::render(failure.message, "en")}};
            }
        }
        reply(std::move(decoded));
        return true;
    }

    SceneView *NativeSession::State::script_view(std::string_view target) const {
        if (auto *tab = find_preview(panel_target(target))) {
            return tab->has_texture() || tab->original_asset ? nullptr : &tab->view;
        }
        if (panel_target(target) == "render") {
            return empty_view.get();
        }
        if (target == "sequence-view" || target == "sequenceViewport.viewport") {
            return sequence_view.get();
        }
        if (target == "render-2") {
            return secondary.get();
        }
        return nullptr;
    }

    void NativeSession::State::dispatch_script() {
        const auto &request = *script_request;
        const auto *params = field(request.fields, "params");
        if (params && !params->is_object()) {
            const diagnostics::Failure failure{"invalid_parameters", "params must be an object"};
            reply(nullptr, &failure);
            return;
        }
        const auto &arguments = params ? params->get<ScriptValue::object_t>() : request.fields;
        const auto *async = field(request.fields, "async");
        const bool asynchronous = async && async->is_boolean() && async->get<bool>();
        diagnostics::Failure failure;
        if (request.operation == "tasks.status" || request.operation == "tasks.wait" ||
            request.operation == "tasks.cancel" || request.operation == "tasks.pause" ||
            request.operation == "tasks.resume" || request.operation == "tasks.dismiss") {
            std::uint64_t task_id = 0;
            const auto *value = field(arguments, "taskId");
            if (!value || !serialization::read_integer_value(*value, task_id)) {
                failure = {"invalid_parameters", "A numeric notification taskId is required"};
            } else {
                using application::NotificationAction;
                using application::NotificationCenter;
                const auto found = NotificationCenter::snapshot(task_id);
                if (!found) {
                    failure = {"unknown_task", std::to_string(task_id)};
                } else {
                    if (request.operation == "tasks.cancel") {
                        NotificationCenter::request(task_id, NotificationAction::cancel);
                    } else if (request.operation == "tasks.pause") {
                        NotificationCenter::request(task_id, NotificationAction::pause);
                    } else if (request.operation == "tasks.resume") {
                        NotificationCenter::request(task_id, NotificationAction::resume);
                    } else if (request.operation == "tasks.dismiss") {
                        NotificationCenter::dismiss(task_id);
                    }
                    const auto state = NotificationCenter::snapshot(task_id).value_or(*found);
                    if (request.operation == "tasks.wait" && state.active()) {
                        return;
                    }
                    constexpr std::array statuses{
                        "running", "succeeded", "failed", "cancelled", "information", "warning"};
                    ScriptValue::object_t result{{"taskId", task_id},
                        {"state", statuses[static_cast<std::size_t>(state.state)]},
                        {"cancelRequested", state.cancel_requested},
                        {"completed", state.progress.completed}};
                    if (state.failure) {
                        result.emplace("failure",
                            ScriptValue::object_t{{"code", state.failure->code},
                                {"message", localization::render(state.failure->message, "en")}});
                    }
                    reply(std::move(result));
                    return;
                }
            }
        } else if (request.operation == "renderdoc.capture") {
            const auto target = string_field(arguments, "target");
            const auto viewport = target.empty() ? std::optional{desktop->main_viewport()} : surface_viewport(target);
            const auto *view = script_view(target);
            const auto state = view ? view->frame_state() : SceneView::Frame{};
            const auto path = string_field(arguments, "path");
            const auto screenshot = string_field(arguments, "screenshot");
            std::filesystem::path capture_path;
            if (!services.diagnostics.capture || !services.diagnostics.capture->available()) {
                failure = {"renderdoc_unavailable", "Start the product with an available RenderDoc installation"};
            } else if (!viewport || path.empty()) {
                failure = {"invalid_parameters", "RenderDoc capture requires an output path and an open target"};
            } else if (view && !view->error().code.empty()) {
                failure = view->error();
            } else if (view && (!state.complete || state.viewport != *viewport)) {
                return;
            } else if (io::decode_path(path, capture_path, failure) &&
                (screenshot.empty() || io::decode_path(screenshot, script_capture_path, failure))) {
                auto &correlation = script_gpu_correlation;
                correlation = {std::to_string(request.index), {}, std::string(target), "null", options.ui.offscreen};
                if (view) {
                    const ScriptValue::object_t expected{{"generation", state.generation},
                        {"viewRevision", state.revision},
                        {"viewport", state.viewport},
                        {"afterFrame", state.number}};
                    if (const auto error =
                            glz::write<serialization::JsonWriteOptions{}>(expected, correlation.expected_frame_json)) {
                        const diagnostics::Failure malformed{"capture_metadata", "Cannot encode view correlation"};
                        reply(nullptr, &malformed);
                        return;
                    }
                }
                std::uint64_t token = 0;
                std::string title;
                if (application::capture_title(correlation, title, failure) &&
                    services.diagnostics.capture->arm(capture_path, std::move(title), token, failure)) {
                    script_gpu = std::make_shared<GpuCapture>(*services.diagnostics.capture, token);
                    desktop->capture_gpu_frame(*viewport, script_gpu);
                    if (!screenshot.empty()) {
                        script_capture = desktop->capture_window(*viewport);
                    }
                    return;
                }
            }
        } else if (request.operation == "renderdoc.status" || request.operation == "measurement.report" ||
            request.operation == "measurement.start" || request.operation == "measurement.stop") {
            std::string output;
            const auto &diagnostics = services.diagnostics;
            bool success = false;
            if (request.operation == "renderdoc.status") {
                success = application::capture_status(diagnostics, output, failure);
            } else if (request.operation == "measurement.start") {
                application::MeasurementRequest measurement;
                measurement.label = string_field(arguments, "label");
                if (io::decode_path(string_field(arguments, "directory"), measurement.directory, failure) &&
                    io::decode_path(string_field(arguments, "tools"), measurement.tools, failure)) {
                    success = application::start_measurement(diagnostics, measurement, output, failure);
                }
            } else if (request.operation == "measurement.stop") {
                success = application::stop_measurement(diagnostics.measurement, output, failure);
            } else {
                success = application::write_measurement(diagnostics.measurement, output, failure);
            }
            if (success) {
                ScriptValue decoded;
                if (const auto error = glz::read<serialization::JsonReadOptions{}>(decoded, output)) {
                    failure = {"invalid_report", glz::format_error(error, output)};
                } else {
                    reply(std::move(decoded));
                    return;
                }
            }
        } else if (request.operation == "screenshot" || request.operation == "desktop.screenshot") {
            const auto path = string_field(arguments, "path");
            const auto target = string_field(arguments, "target");
            if (path.empty()) {
                failure = {"invalid_parameters", "Screenshot requires a PNG path"};
            } else if (io::decode_path(path, script_capture_path, failure)) {
                auto viewport = target.empty() ? std::optional{desktop->main_viewport()} : surface_viewport(target);
                if (!viewport) {
                    const diagnostics::Failure invalid{"invalid_target", "The screenshot panel is not open"};
                    reply(nullptr, &invalid);
                    return;
                }
                script_capture_frame.reset();
                script_capture_view = script_view(target);
                script_capture_target = target;
                if (script_capture_view) {
                    const auto established = script_capture_view->frame_state();
                    if (!script_capture_view->error().code.empty()) {
                        reply(nullptr, &script_capture_view->error());
                        return;
                    }
                    if (!established.complete || established.viewport != *viewport) {
                        return;
                    }
                    std::uint64_t generation = established.generation, revision = established.revision, after = 0;
                    for (const auto &[key, output] :
                        std::initializer_list<std::pair<std::string_view, std::uint64_t *>>{
                            {"generation", &generation}, {"viewRevision", &revision}, {"afterFrame", &after}}) {
                        if (const auto *number = field(arguments, key);
                            number && !serialization::read_integer_value(*number, *output)) {
                            const diagnostics::Failure invalid{"invalid_parameters", std::string(key)};
                            reply(nullptr, &invalid);
                            return;
                        }
                    }
                    if (generation != established.generation || revision != established.revision) {
                        const diagnostics::Failure superseded{"superseded", "The screenshot view changed"};
                        reply(nullptr, &superseded);
                        return;
                    }
                    if (established.number <= after) {
                        return;
                    }
                    script_capture_frame = established;
                }
                script_capture = desktop->capture_window(*viewport);
                return;
            }
        } else if (request.operation == "desktop.query") {
            if (!script_started) {
                std::optional<std::vector<std::string>> types;
                if (const auto *array = field(arguments, "types")) {
                    if (!array->is_array()) {
                        const diagnostics::Failure invalid{"invalid_parameters", "types must be an array"};
                        reply(nullptr, &invalid);
                        return;
                    }
                    types.emplace();
                    for (const auto &item : array->get<ScriptValue::array_t>()) {
                        if (!item.is_string()) {
                            const diagnostics::Failure invalid{"invalid_parameters", "types must contain strings"};
                            reply(nullptr, &invalid);
                            return;
                        }
                        types->push_back(item.get<std::string>());
                    }
                }
                script_started = browser->search(
                    string_field(arguments, "source"), string_field(arguments, "search"), std::move(types), failure);
            }
            if (script_started) {
                if (browser->querying_assets()) {
                    return;
                }
                failure = browser->failure();
                if (failure.code.empty()) {
                    const auto &page = browser->last_page();
                    reply(ScriptValue::object_t{
                        {"generation", page.status.generation}, {"matched", page.matched}, {"page", page.page_number}});
                    return;
                }
            }
        } else if (request.operation == "desktop.open") {
            const auto id = string_field(arguments, "asset");
            const auto selection_path = string_field(arguments, "selection");
            if (id.empty() == selection_path.empty()) {
                failure = {"invalid_parameters", "Specify either an asset or a preview selection"};
            } else {
                if (!script_started && browser->querying_assets() && !browser->registration()) {
                    return;
                }
                if (!script_started) {
                    std::optional<std::uint32_t> max_edge;
                    if (const auto *value = field(arguments, "maxEdge")) {
                        if (!serialization::read_integer_value(*value, max_edge.emplace()) || *max_edge > 16384) {
                            failure = {"invalid_parameters", "maxEdge must be an integer from 0 to 16384"};
                            reply(nullptr, &failure);
                            return;
                        }
                    }
                    std::vector<std::string> dependencies;
                    if (const auto *array = field(arguments, "dependencyAssets")) {
                        if (!array->is_array()) {
                            failure = {"invalid_parameters", "dependencyAssets must be an array of asset identifiers"};
                            reply(nullptr, &failure);
                            return;
                        }
                        for (const auto &item : array->get<ScriptValue::array_t>()) {
                            if (!item.is_string() || item.get_string().empty()) {
                                failure = {
                                    "invalid_parameters", "dependencyAssets requires nonempty asset identifiers"};
                                reply(nullptr, &failure);
                                return;
                            }
                            dependencies.push_back(item.get_string());
                        }
                    }
                    if (!selection_path.empty()) {
                        std::filesystem::path path;
                        application::PreviewSelection selection;
                        const auto &registration = browser->registration();
                        if (max_edge || !dependencies.empty()) {
                            failure = {"invalid_parameters", "Selection already specifies its model inputs"};
                        } else if (io::decode_path(selection_path, path, failure) &&
                            application::read_preview_selection(path, selection, failure)) {
                            if (!registration || registration->id != selection.registration ||
                                registration->installation.identity != selection.identity) {
                                failure = {
                                    "source_changed", "Select the matching installation before opening a composition"};
                            } else {
                                script_started = open_assembly(*registration, std::move(selection.source), failure);
                            }
                        }
                    } else {
                        script_started = browser->open_id(id, failure, max_edge, dependencies);
                    }
                    if (script_started) {
                        script_preview_id = opened_preview_id;
                        if (const auto *tab = find_preview(script_preview_id); tab && asynchronous) {
                            reply(ScriptValue::object_t{{"accepted", true},
                                {"taskId", tab->notification_id},
                                {"session", tab->session.id()},
                                {"panel", tab->id}});
                            return;
                        }
                    }
                }
                if (script_started) {
                    const auto *tab = find_preview(script_preview_id);
                    if (!tab) {
                        failure = {"preview_closed", "The requested preview was closed"};
                    } else if (!tab->failure.code.empty()) {
                        failure = tab->failure;
                    } else if (!tab->preparing()) {
                        reply(ScriptValue::object_t{{"asset", id},
                            {"session", tab->session.id()},
                            {"generation", tab->snapshot->read_generation},
                            {"panel", tab->id}});
                        return;
                    } else {
                        return;
                    }
                }
            }
        } else if (request.operation == "desktop.export") {
            if (!script_started) {
                const auto id = string_field(arguments, "asset");
                const auto &source = browser->registration();
                catalog::CatalogEntry entry;
                if (!source || id.empty()) {
                    failure = {"invalid_parameters", "Select a source and provide an asset ID"};
                } else if (browser->asset(id, entry, failure)) {
                    exporting::Scope scope;
                    scope.kind = exporting::ScopeKind::references;
                    scope.references = {std::move(entry.ref)};
                    script_started = exporter->select(source->installation, std::move(scope));
                    if (!script_started) {
                        failure = {"export_busy", "An export is already using the desktop panel"};
                    }
                }
            }
            if (script_started) {
                if (exporter->inspecting_scope() || exporter->running()) {
                    return;
                }
                failure = exporter->last_failure();
                if (failure.code.empty()) {
                    if (const auto &report = exporter->last_report()) {
                        std::string json;
                        ScriptValue result;
                        if (exporting::report_json(report->report, json, failure)) {
                            if (const auto error = glz::read<serialization::JsonReadOptions{}>(result, json)) {
                                failure = {"invalid_report", glz::format_error(error, json)};
                            } else {
                                reply(std::move(result));
                                return;
                            }
                        }
                    } else {
                        std::filesystem::path directory;
                        const auto path = string_field(arguments, "directory");
                        if (path.empty()) {
                            failure = {"invalid_parameters", "Export requires a directory"};
                        } else if (io::decode_path(path, directory, failure)) {
                            if (exporter->begin_export(std::move(directory), string_field(arguments, "format"))) {
                                if (asynchronous) {
                                    reply(
                                        ScriptValue::object_t{{"accepted", true}, {"taskId", exporter->active_task()}});
                                }
                                return;
                            }
                            failure = exporter->last_failure();
                        }
                    }
                }
            }
        } else if (request.operation == "desktop.render") {
            const auto target = string_field(arguments, "target");
            const auto *tab = find_preview(panel_target(target));
            const auto *width = field(arguments, "width"), *height = field(arguments, "height");
            VkExtent2D extent{};
            if (!tab || !width || !height || !serialization::read_integer_value(*width, extent.width) ||
                !serialization::read_integer_value(*height, extent.height)) {
                failure = {"invalid_parameters", "Specify preview target, width and height"};
            } else if (render_jobs->submit_frame(
                           tab->view, string_field(arguments, "output"), extent, settings_pane->denoise(), failure)) {
                reply(ScriptValue::object_t{
                    {"pipeline", std::string(pipeline::name(tab->view.current_pipeline()))}, {"submitted", true}});
                return;
            }
        } else if (request.operation == "desktop.materials") {
            const auto target = string_field(arguments, "target");
            auto *tab = target.empty() ? current_preview() : find_preview(panel_target(target));
            if (!tab || !tab->snapshot || !tab->view.published_input() ||
                tab->view.published_input()->snapshot != tab->snapshot || tab->model_materials.parts().empty()) {
                failure = {"materials_unavailable", "The target has no published model materials"};
                reply(nullptr, &failure);
                return;
            }
            auto &list = tab->model_materials;
            using Operation = ModelMaterials::Operation;
            const auto action = string_field(arguments, "action");
            std::string opened;
            if (!action.empty()) {
                static constexpr std::pair<std::string_view, Operation> operations[] = {
                    {"visibility", Operation::visibility},
                    {"isolate", Operation::isolate},
                    {"highlight", Operation::highlight},
                    {"reset", Operation::reset},
                    {"open", Operation::open}};
                const auto command = std::ranges::find_if(operations, [&](const auto &item) {
                    return item.first == action;
                });
                std::size_t index = 0;
                const auto *row = field(arguments, "row");
                if (command == std::end(operations) ||
                    (command->second != Operation::reset &&
                        (!row || !serialization::read_integer_value(*row, index) ||
                            index >= list.materials().size()))) {
                    failure = {"invalid_parameters", "Expected a material action and valid row"};
                    reply(nullptr, &failure);
                    return;
                }
                const auto actions = list.apply(command->second, index);
                const auto before = previews.size();
                tab->apply_material_actions(actions);
                if (actions.open) {
                    if (previews.size() == before) {
                        failure = {"material_unavailable", "Could not open the bound material"};
                        reply(nullptr, &failure);
                        return;
                    }
                    opened = opened_preview_id;
                }
            }
            tab->reveal_materials = true;
            ScriptValue::array_t parts;
            for (const auto &group : list.parts()) {
                ScriptValue::array_t rows;
                for (auto index = group.first; index < group.end; ++index) {
                    const auto &row = list.materials()[index];
                    const auto binding = row.current.value_or(row.first);
                    rows.emplace_back(ScriptValue::object_t{{"row", index},
                        {"key", row.key},
                        {"name", row.name},
                        {"slot", binding.slot},
                        {"lod", binding.lod},
                        {"current", row.current.has_value()},
                        {"visible", list.visible(index)},
                        {"isolated", list.isolated(index)},
                        {"highlighted", row.highlighted}});
                }
                parts.emplace_back(ScriptValue::object_t{{"part", group.part},
                    {"asset", group.asset_id},
                    {"name", group.name},
                    {"materials", std::move(rows)}});
            }
            reply(ScriptValue::object_t{{"parts", std::move(parts)}, {"opened", opened}});
            return;
        } else if (request.operation == "desktop.view") {
            const auto target = string_field(arguments, "target");
            auto *view = script_view(target);
            if (field(arguments, "pipeline")) {
                const diagnostics::Failure invalid{
                    "invalid_parameters", "The viewport chooses its pipeline from the source"};
                reply(nullptr, &invalid);
                return;
            }
            const auto renderer = string_field(arguments, "renderer");
            if (field(arguments, "renderer")) {
                const auto *scene =
                    view && view->published_input() ? view->published_input()->geometry.scene.get() : nullptr;
                if (!scene || renderer.empty() || scene->pipeline->resolve_renderer(*scene, renderer).empty()) {
                    const diagnostics::Failure invalid{
                        "incompatible_renderer", "Select a renderer available for this scene"};
                    reply(nullptr, &invalid);
                    return;
                }
            }
            const auto display = string_field(arguments, "surfaceMode");
            if (field(arguments, "surfaceMode") &&
                (!view || (display != "lit" && display != "wire") || (display == "wire" && !view->wire_available()))) {
                const diagnostics::Failure invalid{"invalid_parameters", "Select an available lit or wire mode"};
                reply(nullptr, &invalid);
                return;
            }
            std::optional<preview::PreparedGeometry::MapFocus> focus;
            if (const auto *data = field(arguments, "focus")) {
                std::optional<float> x, y, z, radius;
                if (!data->is_object() || !optional_number(data->get<ScriptValue::object_t>(), "x", x) ||
                    !optional_number(data->get<ScriptValue::object_t>(), "y", y) ||
                    !optional_number(data->get<ScriptValue::object_t>(), "z", z) ||
                    !optional_number(data->get<ScriptValue::object_t>(), "radius", radius) || !x || !y || !z ||
                    !radius || *radius <= 0) {
                    const diagnostics::Failure invalid{
                        "invalid_parameters", "Expected focus x, y, z and positive radius"};
                    reply(nullptr, &invalid);
                    return;
                }
                focus = preview::PreparedGeometry::MapFocus{{*x, *y, *z}, *radius};
            }
            std::optional<float> yaw, pitch, zoom, vertical_fov, effect_time;
            if (view && optional_number(arguments, "yaw", yaw) && optional_number(arguments, "pitch", pitch) &&
                optional_number(arguments, "zoom", zoom) &&
                optional_number(arguments, "verticalFovDegrees", vertical_fov) &&
                optional_number(arguments, "effectTimeSeconds", effect_time) &&
                view->set_camera(yaw, pitch, zoom, vertical_fov, focus, effect_time)) {
                if (!renderer.empty()) {
                    view->set_renderer(renderer);
                }
                if (!display.empty()) {
                    view->set_display(
                        display == "lit" ? render::SurfaceMode::lit : render::SurfaceMode::wire, view->overlays());
                }
                reply(ScriptValue::object_t{{"viewRevision", view->frame_state().revision}});
                return;
            }
            failure = {
                "invalid_parameters", "Request a render panel and valid yaw, pitch, zoom or verticalFovDegrees values"};
        } else if (request.operation == "sequence.open") {
            const auto id = string_field(arguments, "id");
            if (id.empty()) {
                failure = {"invalid_parameters", "Opening a sequence requires its stable identifier"};
            } else if (edited.dirty()) {
                failure = {"document_modified", "Save or close the edited sequence before opening another"};
            } else {
                if (!script_started) {
                    open_sequence(std::string(id));
                    sequence_layout.show_timeline();
                    workspace.show("sequence-view");
                    script_started = true;
                }
                if (sequence_open.valid()) {
                    return;
                }
                if (!sequence_error.code.empty()) {
                    failure = sequence_error;
                } else if (const auto &document = edited.document(); document && document->id == id) {
                    reply(ScriptValue::object_t{{"id", id}, {"clips", document->project.clips.size()}});
                    return;
                }
            }
        } else if (request.operation == "sequence.edit_clip" || request.operation == "sequence.undo" ||
            request.operation == "sequence.redo" || request.operation == "sequence.save") {
            if (!edited.document()) {
                failure = {"no_document", "Open a sequence document first"};
            } else {
                bool changed = false, success = false;
                if (request.operation == "sequence.undo") {
                    success = change_sequence_history(false, changed, failure);
                } else if (request.operation == "sequence.redo") {
                    success = change_sequence_history(true, changed, failure);
                } else if (request.operation == "sequence.save") {
                    success = save_sequence();
                    if (!success) {
                        failure = sequence_error;
                    }
                } else {
                    std::uint64_t id = 0;
                    std::optional<float> start;
                    const auto *id_field = field(arguments, "clip");
                    if (id_field && serialization::read_integer_value(*id_field, id) &&
                        optional_number(arguments, "start", start) && start) {
                        success = move_sequence_clip(id, *start, changed, failure);
                    }
                    if (!success && failure.code.empty()) {
                        failure = {"invalid_parameters", "Select a clip by ID and supply its new start in seconds"};
                    }
                }
                if (success) {
                    reply(ScriptValue::object_t{{"changed", changed}, {"dirty", edited.dirty()}});
                    return;
                }
            }
        } else if (request.operation == "desktop.wait") {
            const auto phase = string_field(arguments, "phase");
            const auto target = string_field(arguments, "target");
            if (phase == "render") {
                if (render_jobs->busy_rendering()) {
                    return;
                }
                if (!render_jobs->error().code.empty()) {
                    reply(nullptr, &render_jobs->error());
                    return;
                }
                const auto &report = render_jobs->last_report();
                std::string json;
                ScriptValue result;
                if (!report) {
                    failure = {"missing_render", "No completed offline render"};
                } else if (application::render_report_json(*report, json, failure)) {
                    if (const auto error = glz::read<serialization::JsonReadOptions{}>(result, json)) {
                        failure = {"invalid_report", glz::format_error(error, json)};
                    } else {
                        reply(std::move(result));
                        return;
                    }
                }
                reply(nullptr, &failure);
                return;
            }
            if (phase == "query" && !browser->querying_assets()) {
                reply(ScriptValue::object_t{{"phase", "query"}});
                return;
            }
            const auto *tab = target.empty() ? current_preview() : find_preview(panel_target(target));
            if (phase == "source" && tab && !tab->preparing() && tab->failure.code.empty()) {
                if (const auto *error = tab->map_error()) {
                    reply(nullptr, error);
                    return;
                }
                reply(ScriptValue::object_t{{"phase", "source"}, {"generation", tab->snapshot->read_generation}});
                return;
            }
            if (phase == "upload" || phase == "frame") {
                const bool sequence_target =
                    target == "sequence-view" || target == "sequenceViewport.viewport" || target == "render-2";
                if (auto *view = script_view(target);
                    view && (tab || sequence_target || phase == "upload") && string_field(arguments, "host").empty()) {
                    if (sequence_target && !sequence_error.code.empty()) {
                        reply(nullptr, &sequence_error);
                        return;
                    }
                    if (tab && field(arguments, "pipeline")) {
                        auto expected = pipeline::parse_kind(string_field(arguments, "pipeline"));
                        if (!expected || *expected != view->current_pipeline()) {
                            const diagnostics::Failure mismatch{
                                "pipeline_mismatch", "The requested pipeline was not published"};
                            reply(nullptr, &mismatch);
                            return;
                        }
                    }
                    const auto state = view->frame_state();
                    std::uint64_t generation = state.generation, revision = state.revision, after = 0;
                    for (const auto &[key, output] :
                        std::initializer_list<std::pair<std::string_view, std::uint64_t *>>{
                            {"generation", &generation}, {"viewRevision", &revision}, {"afterFrame", &after}}) {
                        if (const auto *number = field(arguments, key);
                            number && !serialization::read_integer_value(*number, *output)) {
                            const diagnostics::Failure invalid{"invalid_parameters", std::string(key)};
                            reply(nullptr, &invalid);
                            return;
                        }
                    }
                    if (state.generation && (state.generation != generation || state.revision != revision)) {
                        const diagnostics::Failure superseded{"superseded", "The target document or view changed"};
                        reply(nullptr, &superseded);
                        return;
                    }
                    if (!view->error().code.empty()) {
                        reply(nullptr, &view->error());
                        return;
                    }
                    if ((phase == "upload" && state.uploaded) ||
                        (phase == "frame" && state.complete && state.number > after &&
                            (options.ui.offscreen || state.presented))) {
                        ScriptValue::array_t levels, mips;
                        ScriptValue::object_t particles;
                        for (const auto &[name, value] : state.particles) {
                            particles.emplace(name, value);
                        }
                        const auto &input = view->published_input();
                        if (input && (input->geometry.scene_source || input->geometry.preview_source) &&
                            input->geometry.materials && input->geometry.materials->appearance) {
                            std::array<std::uint64_t, 32> counts{};
                            for (const auto &slot : input->geometry.materials->appearance->images) {
                                const auto &image = slot.description;
                                if (image.map_mip_streamable && image.selected_mip &&
                                    *image.selected_mip < counts.size()) {
                                    ++counts[*image.selected_mip];
                                }
                            }
                            for (auto count : counts) {
                                mips.emplace_back(count);
                            }
                            while (!mips.empty() && counts[mips.size() - 1] == 0) {
                                mips.pop_back();
                            }
                        }
                        for (const auto count : state.visible_by_lod) {
                            levels.emplace_back(count);
                        }
                        const auto reads = input && input->geometry.preview_source
                            ? input->geometry.preview_source->map_reads
                            : asset::SourceGeometryPreview::MapReads{};
                        const auto overlap =
                            input ? input->geometry.map_overlap : asset::SourceGeometryPreview::MapOverlap{};
                        std::uint64_t upgraded_slots = 0;
                        if (input && input->geometry.materials && input->geometry.materials->appearance) {
                            const auto &images = input->geometry.materials->appearance->images;
                            for (const auto &[index, lease] : input->image_leases) {
                                if (lease && index < images.size() && images[index].description.selected_mip == 0) {
                                    ++upgraded_slots;
                                }
                            }
                        }
                        const auto hd = tab ? tab->image_report : PreviewTab::ImageReport{};
                        reply(ScriptValue::object_t{{"phase", phase},
                            {"textureUpgrade",
                                ScriptValue::object_t{{"taskId", hd.notification},
                                    {"active", hd.active},
                                    {"total", hd.total},
                                    {"updated", hd.updated},
                                    {"cacheHits", hd.cached},
                                    {"failed", hd.failed},
                                    {"downloadBytes", hd.bytes},
                                    {"publishedBatches", hd.batches},
                                    {"publishedSlots", upgraded_slots}}},
                            {"mapReads",
                                ScriptValue::object_t{{"partitionOpens", reads.partitions},
                                    {"surfaceOpens", reads.surface_partitions},
                                    {"partitionHits", reads.partition_hits},
                                    {"dependencyPages", reads.dependency_pages},
                                    {"dependencyHits", reads.dependency_hits},
                                    {"surfaces", reads.surfaces},
                                    {"reusedSurfaces", reads.reused_surfaces},
                                    {"indexed", reads.indexed},
                                    {"measured", reads.measured},
                                    {"unlocated", reads.unlocated},
                                    {"missing", reads.missing},
                                    {"levels", reads.levels},
                                    {"commonLevels", reads.common_levels},
                                    {"actualLevels", reads.actual_levels},
                                    {"substituteLevels", reads.substitute_levels},
                                    {"reusedLevels", reads.reused_levels},
                                    {"sharedLevels", reads.shared_levels},
                                    {"sharedSurfaceBytes", reads.shared_surface_bytes},
                                    {"sharedModelBytes", reads.shared_model_bytes},
                                    {"newModelBytes", reads.new_model_bytes},
                                    {"localGeometryBytes", reads.local_geometry_bytes},
                                    {"transferEstimate", reads.transfer_bytes},
                                    {"geometryEstimate", reads.geometry_estimate},
                                    {"availableLevels", reads.available_levels},
                                    {"availableBytes", reads.available_bytes},
                                    {"publishedCommon", overlap.common},
                                    {"publishedReused", overlap.reused},
                                    {"publishedSharedBytes", overlap.reused_bytes},
                                    {"exitedLevels", overlap.retired},
                                    {"exitedBytes", overlap.retired_bytes},
                                    {"transferBytes", input ? input->geometry.map_transfer : 0},
                                    {"admissionBytes", input ? input->geometry.map_estimate : 0},
                                    {"bytes", reads.bytes},
                                    {"commonBytes", reads.common_bytes}}},
                            {"visibleByLod", std::move(levels)},
                            {"particles", std::move(particles)},
                            {"mapImagesByMip", std::move(mips)},
                            {"uploadBytes", state.upload_bytes},
                            {"deviceReuses", state.device_reuses},
                            {"reusedMapImages", input ? input->geometry.reused_map_images : 0u},
                            {"requestedMapImages", input ? input->geometry.requested_map_images : 0u},
                            {"generation", state.generation},
                            {"viewRevision", state.revision},
                            {"frame", state.number},
                            {"viewport", state.viewport},
                            {"pipeline", std::string(pipeline::name(view->current_pipeline()))},
                            {"renderer", std::string(view->current_renderer())},
                            {"lightingSource",
                                input && input->geometry.scene && input->geometry.scene->owns_lighting() ? "scene"
                                                                                                         : "preview"},
                            {"recordedDisplay", state.recorded_display},
                            {"drawCalls", state.draw_calls},
                            {"triangles", state.triangles},
                            {"computeDispatches", state.compute_dispatches},
                            {"gpuComplete", state.complete},
                            {"presented", state.presented}});
                    }
                    return;
                }
            }
            if (phase == "frame") {
                const auto viewport =
                    target.empty() ? std::optional{desktop->main_viewport()} : surface_viewport(target);
                const auto host = string_field(arguments, "host");
                if (host != "" && host != "main" && host != "floating") {
                    const diagnostics::Failure invalid{"invalid_parameters", "host must be main or floating"};
                    reply(nullptr, &invalid);
                    return;
                }
                if (viewport && (host != "main" || *viewport == desktop->main_viewport()) &&
                    (host != "floating" || *viewport != desktop->main_viewport())) {
                    const auto frame = desktop->viewport_frames(*viewport);
                    if (frame > (*viewport == viewport_at_request ? frame_at_request : 0)) {
                        reply(ScriptValue::object_t{{"phase", "frame"},
                            {"frame", frame},
                            {"viewport", *viewport},
                            {"presented", !options.ui.offscreen}});
                        return;
                    }
                }
            }
            if (phase != "query" && phase != "source" && phase != "frame") {
                failure = {"invalid_parameters", "Unsupported desktop wait phase"};
            } else if (phase == "source" && tab && !tab->failure.code.empty()) {
                failure = tab->failure;
            } else {
                return;
            }
        } else if (request.operation == "workspace.show" || request.operation == "workspace.hide") {
            const auto pane = string_field(arguments, "panel");
            if (pane.empty()) {
                failure = {"invalid_parameters", "A panel instance is required"};
            } else {
                const bool show = request.operation == "workspace.show";
                if (pane == "export" || pane == "model-export" || pane == "render-jobs") {
                    auto &window = pane == "render-jobs" ? render_window : export_window;
                    if (show) {
                        window.show();
                    } else {
                        window.hide();
                    }
                } else if (pane == "tasks") {
                    notifications.request_visible(show);
                } else if (pane == "updates") {
                    if (show) {
                        show_updates();
                    } else {
                        hide_updates();
                    }
                } else if (pane == "about") {
                    if (show) {
                        about.show();
                    } else {
                        about.hide();
                    }
                } else if (show) {
                    if (pane == "timeline") {
                        sequence_layout.show_timeline();
                    }
                    workspace.show(panel_target(pane));
                } else {
                    workspace.hide(panel_target(pane));
                }
                reply(ScriptValue::object_t{{"accepted", true}});
                return;
            }
        } else if (request.operation == "workspace.float" || request.operation == "workspace.dock") {
            const auto *panels = field(arguments, "panels");
            std::vector<std::string> ids;
            if (panels && panels->is_array()) {
                for (const auto &id : panels->get<ScriptValue::array_t>()) {
                    if (id.is_string()) {
                        ids.emplace_back(panel_target(id.get<std::string>()));
                    } else {
                        ids.clear();
                        break;
                    }
                }
            }
            if (workspace.place(std::move(ids), request.operation == "workspace.float")) {
                reply(ScriptValue::object_t{{"accepted", true}});
                return;
            }
            failure = {"invalid_parameters", "Valid panel instances are required"};
        } else if (request.operation == "workspace.inspect") {
            const auto presentation = desktop->presentation_status();
            ScriptValue::object_t result{{"mainFrames", desktop->main_frames()},
                {"presentFences", presentation.present_fences},
                {"mainSwapchainGeneration", presentation.main_generation},
                {"retiredSwapchains", presentation.retired_chains},
                {"closingWindows", presentation.closing_windows},
                {"presentedFloatingWindows", desktop->presented_floating_windows()}};
            if (const auto *panels = field(arguments, "panels"); panels && panels->is_array()) {
                ScriptValue::object_t hosts;
                for (const auto &panel : panels->get<ScriptValue::array_t>()) {
                    if (!panel.is_string()) {
                        continue;
                    }
                    const auto &id = panel.get<std::string>();
                    if (const auto viewport = surface_viewport(id)) {
                        hosts.emplace(id,
                            ScriptValue::object_t{{"viewport", *viewport},
                                {"floating", *viewport != desktop->main_viewport()},
                                {"frames", desktop->viewport_frames(*viewport)}});
                    }
                }
                result.emplace("panels", std::move(hosts));
            }
            reply(std::move(result));
            return;
        } else if (request.operation == "click" || request.operation == "doubleClick" || request.operation == "input" ||
            request.operation == "drag" || request.operation == "pointer" || request.operation == "key" ||
            request.operation == "wheel") {
            if (script_input.enqueue(request.operation, arguments, failure)) {
                reply(ScriptValue::object_t{{"accepted", true}});
                return;
            }
        } else if (request.operation == "resize") {
            const auto *x = field(arguments, "width");
            const auto *y = field(arguments, "height");
            int width = 0;
            int height = 0;
            if (!x || !y || !serialization::read_integer_value(*x, width) ||
                !serialization::read_integer_value(*y, height) || width < 320 || width > 8192 || height < 320 ||
                height > 8192) {
                failure = {"invalid_parameters", "Desktop size is outside the supported range"};
            } else if (desktop->resize(width, height, failure)) {
                reply(ScriptValue::object_t{{"width", width}, {"height", height}});
                return;
            }
        } else if (request.operation == "invoke") {
            const auto target = string_field(request.fields, "target");
            const auto method = string_field(request.fields, "method");
            if (target == "workbench" && method == "openSettings") {
                int category = 0;
                const auto *args = field(request.fields, "args");
                if (args &&
                    (!args->is_array() || args->get<ScriptValue::array_t>().size() > 1 ||
                        (!args->get<ScriptValue::array_t>().empty() &&
                            !serialization::read_integer_value(args->get<ScriptValue::array_t>().front(), category)) ||
                        category < 0 || category > static_cast<int>(SettingsPage::rendering))) {
                    const diagnostics::Failure invalid{"invalid_parameters", "Settings category must be 0..4"};
                    reply(nullptr, &invalid);
                    return;
                }
                open_settings(static_cast<SettingsPage>(category));
                reply(ScriptValue::object_t{{"accepted", true}});
                return;
            }
            failure = {"unsupported_ui_method", std::string(target) + "." + std::string(method)};
        } else if (request.operation == "desktop.cancel_close") {
            cancel_exit = true;
            reply(ScriptValue::object_t{{"closed", false}});
            return;
        } else if (request.operation == "quit" || request.operation == "desktop.close") {
            const auto closed = request_exit();
            reply(ScriptValue::object_t{{"closed", closed}});
            exit = closed;
            return;
        } else {
            failure = {"unsupported_ui_operation", request.operation};
        }
        reply(nullptr, &failure);
    }

    void NativeSession::State::poll_script() {
        if (!script || desktop->main_frames() == 0 || script_input.pending()) {
            return;
        }
        if (!script_request) {
            ScriptTransport::Request request;
            diagnostics::Failure failure;
            switch (script->next(request, failure)) {
            case ScriptTransport::Read::waiting:
                return;
            case ScriptTransport::Read::finished:
                script.reset();
                exit = request_exit();
                return;
            case ScriptTransport::Read::invalid:
                script_request = std::move(request);
                reply(nullptr, &failure);
                return;
            case ScriptTransport::Read::request:
                script_request = std::move(request);
                script_started = false;
                int timeout = 10000;
                viewport_at_request = desktop->main_viewport();
                if (const auto *params = field(script_request->fields, "params"); params && params->is_object()) {
                    const auto &arguments = params->get<ScriptValue::object_t>();
                    const auto target = string_field(arguments, "target");
                    if (!target.empty()) {
                        viewport_at_request = surface_viewport(target);
                    }
                    if (const auto *value = field(arguments, "timeoutMs");
                        value && (!serialization::read_integer_value(*value, timeout) || timeout <= 0)) {
                        const diagnostics::Failure invalid{
                            "invalid_parameters", "timeoutMs must be a positive integer"};
                        reply(nullptr, &invalid);
                        return;
                    }
                }
                script_deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeout);
                frame_at_request = viewport_at_request ? desktop->viewport_frames(*viewport_at_request) : 0;
                break;
            }
        }
        if (std::chrono::steady_clock::now() >= script_deadline) {
            desktop->cancel_capture(script_capture);
            script_capture.reset();
            desktop->cancel_gpu_capture();
            script_gpu.reset();
            if (script_started && script_request->operation == "desktop.export") {
                exporter->cancel();
            }
            const diagnostics::Failure failure{"timeout", "The desktop operation did not reach its requested state"};
            reply(nullptr, &failure);
            return;
        }
        if (poll_gpu_capture() || poll_script_capture()) {
            return;
        }
        dispatch_script();
    }

    NativeSession::NativeSession(std::unique_ptr<State> state) : state(std::move(state)) {}

    bool NativeSession::State::start_automation(diagnostics::Failure &failure) {
        editor_pipe = automation::Pipe::listen(editor_channel, failure);
        return bool(editor_pipe);
    }

    automation::Value::object_t NativeSession::State::sequence_state() const {
        const auto &document = *edited.document();
        automation::Value::array_t clips;
        clips.reserve(document.project.clips.size());
        for (const auto &clip : document.project.clips) {
            clips.emplace_back(automation::Value::object_t{{"id", std::to_string(clip.id)},
                {"label", clip.label},
                {"start_seconds", static_cast<double>(clip.start)},
                {"duration_seconds", static_cast<double>(clip.duration)}});
        }
        return {{"document_id", document.id},
            {"edit_session", edit_session_id},
            {"name", document.name},
            {"revision", std::to_string(edited.revision())},
            {"dirty", edited.dirty()},
            {"can_undo", edited.can_undo()},
            {"can_redo", edited.can_redo()},
            {"clips", std::move(clips)}};
    }

    automation::Reply NativeSession::State::execute_automation(const automation::Request &request) {
        using automation::Action;
        const auto &parameters = request.parameters;
        if (request.action == Action::preview_open) {
            const auto token = string_field(parameters, "asset_ref");
            application::AssetReferenceDescription description;
            if (token.empty() || glz::read<serialization::JsonReadOptions{}>(description, token)) {
                return automation::failed("invalid_parameters", "Use the asset_ref returned by asset_search");
            }
            asset::AssetRef reference;
            diagnostics::Failure failure;
            if (!application::restore_asset_reference(description, reference, failure) ||
                !browser->open_ref(reference, failure)) {
                return {nullptr, std::move(failure)};
            }
            auto *tab = find_preview(opened_preview_id);
            if (!tab) {
                return automation::failed("preview_unavailable", "The editor did not open a preview panel");
            }
            constexpr std::array states{
                "loading", "ready", "failed", "cancelled", "stale", "closed", "partial", "unavailable"};
            return {automation::Value::object_t{
                        {"panel", tab->id}, {"source_status", states[static_cast<std::size_t>(tab->session.status())]}},
                {}};
        }
        if (!edited.document()) {
            return automation::failed("no_document", "Open a sequence document first");
        }
        if (request.action == Action::sequence_get) {
            return {sequence_state(), {}};
        }
        if (sequence_open.valid() || sequence_import) {
            return automation::failed("editor_busy", "Wait for the current sequence open or import to finish");
        }
        const auto document = string_field(parameters, "document_id");
        const auto session = string_field(parameters, "edit_session");
        const auto revision = string_field(parameters, "expected_revision");
        if (document.empty() || session.empty() || revision.empty()) {
            return automation::failed("invalid_parameters", "Provide document_id, edit_session and expected_revision");
        }
        if (document != edited.document()->id || session != edit_session_id ||
            revision != std::to_string(edited.revision())) {
            return {sequence_state(), {"revision_conflict", "The sequence changed. Read its current state and retry."}};
        }
        diagnostics::Failure failure;
        bool changed = false, saved = false;
        switch (request.action) {
        case Action::sequence_move_clip: {
            const auto clip = string_field(parameters, "clip_id");
            std::optional<float> start;
            std::uint64_t id = 0;
            if (clip.empty()) {
                return automation::failed("invalid_parameters", "clip_id is required");
            }
            const auto [end, error] = std::from_chars(clip.data(), clip.data() + clip.size(), id);
            if (error != std::errc{} || end != clip.data() + clip.size() ||
                !optional_number(parameters, "start_seconds", start) || !start || *start < 0) {
                return automation::failed("invalid_parameters", "Supply a clip ID and nonnegative start_seconds");
            }
            if (!move_sequence_clip(id, *start, changed, failure)) {
                return {sequence_state(), std::move(failure)};
            }
            break;
        }
        case Action::sequence_undo:
            if (!change_sequence_history(false, changed, failure)) {
                return {sequence_state(), std::move(failure)};
            }
            break;
        case Action::sequence_save:
            saved = edited.dirty();
            if (!save_sequence()) {
                return {sequence_state(), sequence_error};
            }
            break;
        default:
            return automation::failed("invalid_parameters", "Unknown editor action");
        }
        auto result = sequence_state();
        result["changed"] = changed;
        result["saved"] = saved;
        return {std::move(result), {}};
    }

    void NativeSession::State::start_asset_search(automation::Call call) {
        if (asset_search) {
            call.reply.set_value(automation::failed("editor_busy", "An asset search is already running"));
            return;
        }
        const auto &selection = browser->registration();
        if (!selection) {
            call.reply.set_value(automation::failed("no_source", "Select a source in the current editor"));
            return;
        }
        const auto &parameters = call.request.parameters;
        for (const auto name : {"text", "source_id", "cursor"}) {
            if (const auto *value = field(parameters, name); value && !value->is_string()) {
                call.reply.set_value(automation::failed("invalid_parameters", std::string(name) + " must be text"));
                return;
            }
        }
        application::CatalogPageRequest request;
        request.latest_generation = true;
        request.query.limit = 25;
        request.query.text = string_field(parameters, "text");
        request.query.source_id = string_field(parameters, "source_id");
        if (const auto cursor = string_field(parameters, "cursor"); !cursor.empty()) {
            request.query.cursor = std::string(cursor);
        }
        if (const auto *limit = field(parameters, "limit"); limit &&
            (!serialization::read_integer_value(*limit, request.query.limit) || !request.query.limit ||
                request.query.limit > 100)) {
            call.reply.set_value(automation::failed("invalid_parameters", "limit must be an integer from 1 to 100"));
            return;
        }
        if (const auto *types = field(parameters, "type_ids")) {
            if (!types->is_array() ||
                !std::ranges::all_of(types->get<automation::Value::array_t>(), [](const auto &type) {
                return type.is_string();
            })) {
                call.reply.set_value(automation::failed("invalid_parameters", "type_ids must be an array of strings"));
                return;
            }
            for (const auto &type : types->get<automation::Value::array_t>()) {
                request.query.type_ids.push_back(type.get<std::string>());
            }
        }
        auto task = requests.launch("desktop.automation-asset-search",
            [catalog = &services.workspace.catalog,
                installation = selection->installation,
                request = std::move(request)](jobs::TaskContext &context) -> tasks::Result<automation::Reply> {
            catalog::CatalogPage page;
            diagnostics::Failure failure;
            if (!application::query_catalog(*catalog, installation, request, page, failure, context.stop_token())) {
                return failure;
            }
            automation::Value::array_t entries;
            entries.reserve(page.entries.size());
            for (const auto &entry : page.entries) {
                application::AssetReferenceDescription description;
                if (!application::describe_asset_reference(entry.ref, description, failure)) {
                    return failure;
                }
                std::string token;
                if (glz::write<serialization::JsonWriteOptions{}>(description, token)) {
                    return diagnostics::Failure{"asset_reference", "Could not encode the asset reference"};
                }
                entries.emplace_back(automation::Value::object_t{{"name", entry.name},
                    {"type_id", entry.ref.type_id},
                    {"source_id", entry.ref.source_id},
                    {"asset_ref", std::move(token)}});
            }
            return automation::Reply{
                automation::Value::object_t{{"entries", std::move(entries)},
                    {"generation", std::to_string(page.status.generation)},
                    {"matched", std::to_string(page.matched)},
                    {"next_cursor",
                        page.next_cursor ? automation::Value(*page.next_cursor) : automation::Value(nullptr)}},
                {}};
        });
        asset_search.emplace(AssetSearch{std::move(call), std::move(task)});
    }

    void NativeSession::State::poll_automation() {
        if (asset_search && asset_search->call.stop.stop_requested()) {
            asset_search->task.cancel();
        }
        if (asset_search && asset_search->task.ready()) {
            auto result = asset_search->task.get();
            asset_search->call.reply.set_value(
                result ? std::move(result).value() : automation::Reply{nullptr, result.error()});
            asset_search.reset();
        }
        for (auto &call : editor_channel.take()) {
            if (call.stop.stop_requested()) {
                call.reply.set_value(
                    automation::failed("cancelled", "The editor action was cancelled before execution"));
            } else if (call.request.action == automation::Action::asset_search) {
                start_asset_search(std::move(call));
            } else {
                call.reply.set_value(execute_automation(call.request));
            }
        }
    }

    NativeSession::~NativeSession() = default;

    std::unique_ptr<NativeSession> NativeSession::open(const Services &services,
        const SessionOptions &options,
        std::function<bool()> request_exit,
        diagnostics::Failure &failure) {
        auto state = std::make_unique<State>(services, options, std::move(request_exit));
        if (!state->initialize(failure)) {
            return {};
        }
        return std::unique_ptr<NativeSession>(new NativeSession(std::move(state)));
    }

    int NativeSession::run(diagnostics::Failure &failure) {
        std::shared_ptr<WindowPresentation::Capture> screenshot;
        while (!state->exit) {
            bool close_requested = false;
            state->desktop->process_events(close_requested, [this](std::uint32_t viewport) {
                return state->workspace.redock_viewport(viewport);
            });
            if (state->options.instance &&
                WaitForSingleObject(state->options.instance->notification_handle(), 0) == WAIT_OBJECT_0) {
                state->desktop->raise_main_window();
            }
            if (close_requested && state->request_exit()) {
                break;
            }
            state->poll();
            state->script_input.deliver();
            state->workspace.begin_frame();
            state->desktop->begin_frame(state->preferences.dark);
            if (state->sequence_playing && state->evaluation) {
                const auto duration = state->evaluation->playback().duration;
                float next = state->time + ImGui::GetIO().DeltaTime;
                if (next >= duration) {
                    if (state->sequence_loop && duration > 0) {
                        next = std::fmod(next, duration);
                    } else {
                        state->sequence_playing = false;
                    }
                }
                state->seek_sequence(next);
            }
            if (screenshot) {
                if (!screenshot->failure.code.empty()) {
                    failure = screenshot->failure;
                    ImGui::EndFrame();
                    return 1;
                }
                if (screenshot->completion && screenshot->completion->retired()) {
                    render::RenderedFrame frame;
                    preview::FramePublication publication;
                    ImGui::EndFrame();
                    return screenshot->image.read(frame, failure) &&
                            application::publish_capture_frame(state->services.workspace.exports,
                                state->options.ui.output,
                                std::move(frame),
                                {},
                                publication,
                                failure,
                                {})
                        ? 0
                        : 1;
                }
            } else if (!state->options.ui.output.empty() && state->desktop->main_frames() > 0) {
                screenshot = state->desktop->capture_window(state->desktop->main_viewport());
            }
            if (state->draw_title_bar() && state->request_exit()) {
                ImGui::EndFrame();
                break;
            }
            state->draw_status_bar();
            state->workspace.draw();
            state->sequence_view->finish_frame();
            state->secondary->finish_frame();
            for (const auto &tab : state->previews) {
                tab->view.finish_frame();
            }
            state->draw_updates();
            state->draw_export_windows();
            state->about.draw(*state->desktop, state->services.diagnostics.version, state->language);
            state->draw_exit();
            state->poll_script();
            state->poll_automation();
            if (state->exit) {
                ImGui::EndFrame();
                break;
            }
            if (!state->desktop->present(failure)) {
                return 1;
            }
        }
        // 关闭协商已经结束。仅处理窗口事件和收尾画面，不再轮询会派发查询的面板或脚本。
        state->browser->request_shutdown();
        for (auto &tab : state->previews) {
            tab->close();
            state->retiring.push_back(std::move(tab));
        }
        state->previews.clear();
        state->requests.request_shutdown();
        state->sequence_view->request_shutdown();
        state->secondary->request_shutdown();
        while (true) {
            bool close_requested = false;
            state->desktop->process_events(close_requested, {});
            state->collect_previews();
            if (state->browser->idle() && state->requests.idle() && state->retiring.empty() &&
                state->sequence_view->drained() && state->secondary->drained()) {
                state->sequence_view->release_retired(state->releases, {});
                state->secondary->release_retired(state->releases, {});
                if (state->releases.idle()) {
                    break;
                }
            }
            state->desktop->begin_frame(state->preferences.dark);
            const auto *viewport = ImGui::GetMainViewport();
            ImGui::SetNextWindowViewport(viewport->ID);
            ImGui::SetNextWindowPos(viewport->GetCenter(), ImGuiCond_Always, {0.5F, 0.5F});
            ImGui::Begin("###closing",
                nullptr,
                ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_AlwaysAutoResize |
                    ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoDocking);
            ImGui::TextUnformatted(state->text("ui.Main.cancelling").c_str());
            ImGui::End();
            if (!state->desktop->present(failure)) {
                return 1;
            }
        }
        return state->script_status;
    }

    bool NativeSession::prepare_exit() {
        if ((state->edited.dirty() || state->model_configuration->dirty()) && !state->discard_changes) {
            state->open_exit = true;
            return false;
        }
        state->discard_changes = false;
        if (!state->settings_pane->save_pending(state->close_error)) {
            state->open_exit = true;
            return false;
        }
        if (!state->options.ui.offscreen) {
            state->desktop->preferred_main_window_size(state->preferences.width, state->preferences.height);
            if (const auto &selected = state->browser->registration()) {
                state->preferences.last_source_id = selected->id;
                if (!io::encode_path(
                        selected->installation.input, state->preferences.last_source_path, state->close_error)) {
                    state->open_exit = true;
                    return false;
                }
            }
            if (!(state->preferences == state->services.settings.initial().desktop) &&
                !state->services.settings.save(state->preferences, state->close_error)) {
                state->open_exit = true;
                return false;
            }
        }
        if (!state->workspace.save(state->close_error)) {
            state->open_exit = true;
            return false;
        }
        if (!state->updater->commit_close(state->language.starts_with("zh"), state->close_error)) {
            state->open_exit = true;
            return false;
        }
        return true;
    }
}
