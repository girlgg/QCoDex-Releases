#include <qcodex/application/notification.hpp>
#include "launch.hpp"
#include <qcodex/localization/catalog.hpp>
#include "runtime.hpp"
#include <qcodex/cli/frontend.hpp>
#include <qcodex/cli/application.hpp>
#include <qcodex/mcp/stdio.hpp>
#include <qcodex/application/material_services.hpp>
#include <qcodex/material_library/bundle.hpp>
#include <qcodex/materials/compiler.hpp>
#include <qcodex/pipeline/workbench.hpp>
#include <qcodex/pipeline/ff.hpp>
#include <qcodex/pipeline/bf.hpp>
#include <qcodex/renderdoc/capture.hpp>

#include <qcodex/desktop/entry.hpp>
#include <qcodex/diagnostics/crash.hpp>
#include <qcodex/diagnostics/log.hpp>
#include <qcodex/instance/single_instance.hpp>
#include <qcodex/io/path.hpp>
#include <qcodex/update/portable.hpp>
#include <qcodex/measurement/measurement.hpp>
#include <qcodex/measurement/scope.hpp>
#include <Windows.h>
#include <chrono>
#include <filesystem>
#include <iostream>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace qcodex::app {
    namespace {
        int report_failure(std::ostream &, const diagnostics::Failure &);

        /// @brief 同一 Windows 登录会话的产品级桌面标识，不随安装路径或 data-root 改变。
        constexpr std::wstring_view desktop_instance_identity = L"Local\\QCoDex.Desktop";

        // Startup-only process environment: implicit layer discovery precedes Vulkan.
        // Keep the generic temporary directories untouched for every other module/child.
        bool prepare_capture_environment(const std::filesystem::path &installation, diagnostics::Failure &failure) {
            std::error_code error;
            const auto root = std::filesystem::absolute(installation, error);
            if (error || !std::filesystem::is_regular_file(root / L"renderdoc.json", error)) {
                failure = {"capture_environment", "The selected installation has no Vulkan layer manifest"};
                return false;
            }
            if (GetModuleHandleW(L"vulkan-1.dll")) {
                failure = {"initialization_order", "Prepare RenderDoc before Vulkan loader initialization"};
                return false;
            }
            const auto inherited = _wgetenv(L"VK_ADD_IMPLICIT_LAYER_PATH");
            const std::wstring previous = inherited ? inherited : L"";
            const auto enabled = _wgetenv(L"ENABLE_VULKAN_RENDERDOC_CAPTURE");
            const std::wstring previous_enabled = enabled ? enabled : L"";
            const auto search = root.wstring() + (previous.empty() ? L"" : L";" + previous);
            if (_wputenv_s(L"VK_ADD_IMPLICIT_LAYER_PATH", search.c_str()) ||
                _wputenv_s(L"ENABLE_VULKAN_RENDERDOC_CAPTURE", L"1")) {
                _wputenv_s(L"VK_ADD_IMPLICIT_LAYER_PATH", previous.c_str());
                _wputenv_s(L"ENABLE_VULKAN_RENDERDOC_CAPTURE", previous_enabled.c_str());
                failure = {"capture_environment", "Could not configure the Vulkan implicit capture layer"};
                return false;
            }
            return true;
        }

        bool needs_material_services(const cli::CommandLine &request) {
            return request.command == cli::Command::desktop || request.command == cli::Command::material_scan ||
                (request.command == cli::Command::material_data && request.implementation) ||
                request.command == cli::Command::preview_audit ||
                (request.command == cli::Command::preview &&
                    (request.preview().operation == cli::PreviewOperation::capture ||
                        request.preview().operation == cli::PreviewOperation::render));
        }

        // Owns this launch's arguments, services and frontend, including partial startup.
        class LaunchContext final {
        public:
            ~LaunchContext() {
                shutdown();
                localization::bind_catalog(nullptr);
            }

            bool pre_init(int argc, wchar_t **wide_arguments, diagnostics::Failure &);

            std::optional<int> early_exit() const {
                return early_code;
            }

            bool init(diagnostics::Failure &);

            int run();

        private:
            bool prepare_jobs(const cli::CommandLine &, diagnostics::Failure &);

            bool ensure_services(jobs::Configuration, diagnostics::Failure &);

            bool init_services(diagnostics::Failure &);

            bool init_frontend(const cli::CommandLine &, diagnostics::Failure &);

            bool ensure_material_services(diagnostics::Failure &);

            int execute_command(const cli::CommandLine &, std::ostream &, std::ostream &, std::stop_token);

            bool request_exit();

            void shutdown();

            localization::Catalog translations;
            std::optional<int> early_code;

            std::filesystem::path root;
            update::Layout portable = update::installed_layout();
            update::Trial trial;
            io::FileLock portable_run, portable_data;
            jobs::Configuration job_configuration = jobs::Configuration::automatic();
            std::unique_ptr<instance::SingleInstance> instance;
            measurement::Session measurement;
            std::unique_ptr<Runtime> runtime;
            application::MaterialServices materials;
            std::optional<application::PerformanceInput> performance;
            std::unique_ptr<desktop::Session> frontend;
            cli::Frontend commands;
            renderdoc::Capture renderdoc;
            bool confirming_exit = false;
            bool exit_accepted = false;
        };

        bool LaunchContext::pre_init(int argc, wchar_t **wide_arguments, diagnostics::Failure &failure) {
            QCODEX_MEASURE_SCOPE(App::PreInit);
            const auto executable = update::executable_path();
            if (executable.empty()) {
                failure = {"executable_directory_unavailable", "Cannot locate the application language directory"};
                return false;
            }
            if (!translations.open(executable.parent_path() / L"languages", failure)) {
                return false;
            }
            localization::bind_catalog(&translations);
            if (!update::enter_product(portable, argc, wide_arguments, trial, portable_run, failure)) {
                return false;
            }
            application::NotificationCenter::Initialize();
            std::vector<std::string> arguments;
            for (int i = 1; i < argc; ++i) {
                std::string argument;
                if (!io::encode_utf16(wide_arguments[i], argument, failure)) {
                    return false;
                }
                arguments.push_back(std::move(argument));
            }
            std::vector<std::string_view> input;
            for (const auto &argument : arguments) {
                input.push_back(argument);
            }
            std::filesystem::path default_root;
            if (!default_data_root(default_root, failure)) {
                return false;
            }
            if (!commands.prepare(input, std::move(default_root), failure)) {
                return false;
            }
            this->root = commands.root();
            diagnostics::set_log_directory(this->root / L"logs");
            early_code = commands.early_exit(std::cout, std::cerr);
            if (early_code) {
                return true;
            }
            if (const auto &command = commands.command()) {
                if (command->command == cli::Command::desktop && !command->ui().offscreen &&
                    command->ui().script.empty()) {
                    const auto acquisition = instance::SingleInstance::acquire(
                        desktop_instance_identity, this->instance, failure, desktop::allow_instance_foreground);
                    if (acquisition == instance::SingleInstance::Acquisition::failed) {
                        return false;
                    }
                    if (acquisition == instance::SingleInstance::Acquisition::notified) {
                        early_code = 0;
                        return true;
                    }
                }
                if (!prepare_jobs(*command, failure)) {
                    return false;
                }
            }
            if (!commands.renderdoc_installation().empty()) {
                if (!prepare_capture_environment(commands.renderdoc_installation(), failure) ||
                    !this->renderdoc.initialize(commands.renderdoc_installation(), failure)) {
                    return false;
                }
            }

            return true;
        }

        bool LaunchContext::prepare_jobs(const cli::CommandLine &command, diagnostics::Failure &failure) {
            performance.reset();
            auto configuration = jobs::Configuration::automatic();
            if (command.command == cli::Command::preview_audit &&
                !command.preview_audit().performance_settings.empty()) {
                application::PerformanceInput performance;
                if (!application::read_performance_input(
                        command.preview_audit().performance_settings, performance, failure)) {
                    return false;
                }
                this->performance = std::move(performance);
                const auto set = [&](jobs::Lane lane, const auto &count) {
                    if (count) {
                        auto &value = configuration.lanes[static_cast<std::size_t>(lane)];
                        configuration.threads[static_cast<std::size_t>(lane)] = *count;
                        value.concurrency = *count;
                        if (lane == jobs::Lane::io) {
                            configuration.lanes[static_cast<std::size_t>(jobs::Lane::backend)].concurrency = *count;
                        }
                        value.pending = value.concurrency * 4;
                    }
                };
                set(jobs::Lane::cpu, this->performance->compilation.cpu_workers);
                set(jobs::Lane::io, this->performance->compilation.backend_workers);
            }
            job_configuration = std::move(configuration);
            return true;
        }

        bool LaunchContext::ensure_services(jobs::Configuration configuration, diagnostics::Failure &failure) {
            QCODEX_MEASURE_SCOPE(App::EnsureServices);
            if (runtime) {
                return true;
            }
            if (!prepare_runtime_root(root, failure)) {
                return false;
            }
            if (!portable.root.empty() && !trial.owner &&
                !io::FileLock::acquire(root / L"portable-update.lock",
                    portable_data,
                    failure,
                    {},
                    io::LockPolicy::try_once,
                    io::LockMode::shared)) {
                return false;
            }
            runtime = create_runtime(root, std::move(configuration), failure);
            return bool(runtime);
        }

        bool LaunchContext::init(diagnostics::Failure &failure) {
            QCODEX_MEASURE_SCOPE(App::Init);
            if (!init_services(failure)) {
                return false;
            }
            const auto &command = commands.command();
            if (command && command->command == cli::Command::desktop) {
                if (!init_frontend(*command, failure)) {
                    return false;
                }
                if (trial.owner) {
                    if (!frontend) {
                        failure = {"update_trial", "新版没有建立独立桌面会话"};
                        return false;
                    }
                    return update::finish_trial(portable, trial, portable_run, failure) &&
                        io::FileLock::acquire(root / L"portable-update.lock",
                            portable_data,
                            failure,
                            {},
                            io::LockPolicy::try_once,
                            io::LockMode::shared);
                }
            }
            return true;
        }

        bool LaunchContext::init_services(diagnostics::Failure &failure) {
            QCODEX_MEASURE_SCOPE(App::InitServices);
            if (!commands.command() || commands.command()->command == cli::Command::diagnostics) {
                return true;
            }
            if (!ensure_services(std::move(job_configuration), failure)) {
                return false;
            }
            if (needs_material_services(*commands.command())) {
                if (!ensure_material_services(failure)) {
                    return false;
                }
            }
            return true;
        }

        bool LaunchContext::ensure_material_services(diagnostics::Failure &failure) {
            if (!runtime->settings.load_shaders(failure)) {
                return false;
            }
            if (!materials.shaders) {
                materials.shaders =
                    std::make_shared<shader::CompilerCache>(runtime->cpu_memory, root / L"cache" / L"shaders" / L"v2");
                materials.shaders->bind(runtime->jobs);
                std::vector<material::Bundle> bundles{material_library::material_bundle(), pipeline::bf_programs()};
                materials.compiler = std::make_shared<const materials::Compiler>(std::move(bundles), materials.shaders);
                materials.bf = pipeline::make_bf(materials.compiler);
                materials.ff = pipeline::make_ff(materials.compiler);
                materials.workbench = pipeline::make_workbench(materials.compiler);
            }
            materials.shaders->set_max_compilations(performance && performance->compilation.cpu_workers
                    ? *performance->compilation.cpu_workers
                    : runtime->settings.initial().shaders.parallelism);
            return true;
        }

        bool LaunchContext::init_frontend(const cli::CommandLine &command, diagnostics::Failure &failure) {
            QCODEX_MEASURE_SCOPE(App::InitFrontend);
            const auto &ui = command.ui();
            if (!this->instance && !ui.offscreen && ui.script.empty()) {
                const auto acquisition = instance::SingleInstance::acquire(
                    desktop_instance_identity, this->instance, failure, desktop::allow_instance_foreground);
                if (acquisition == instance::SingleInstance::Acquisition::failed) {
                    return false;
                }
                if (acquisition == instance::SingleInstance::Acquisition::notified) {
                    return true;
                }
            }

            desktop::Services desktop_services{{runtime->providers,
                                                   runtime->formats,
                                                   runtime->resource_library,
                                                   *runtime->name_dictionary,
                                                   runtime->memory_cache},
                {runtime->catalog,
                    runtime->catalog_loading,
                    runtime->previews,
                    runtime->exports,
                    runtime->sequence_library,
                    *runtime->characters,
                    *runtime->weapons,
                    *runtime->composition_graph},
                runtime->jobs,
                runtime->settings,
                materials,
                {measurement, &renderdoc, QCODEX_VERSION}};
            desktop::SessionOptions options{
                {ui.offscreen, ui.script, ui.output, ui.width, ui.height, ui.pixel_ratio, ui.automation},
                instance.get(),
                root};
            frontend = desktop::Session::create(desktop_services, options, [this] {
                return request_exit();
            }, failure);
            if (!this->frontend) {
                return false;
            }
            return true;
        }

        int LaunchContext::execute_command(
            const cli::CommandLine &command, std::ostream &output, std::ostream &errors, std::stop_token stop) {
            if (command.command == cli::Command::mcp_attach) {
                // 转发进程只借用当前桌面，不占用便携包的数据或运行使用权。
                portable_run = {};
                return mcp::run(std::cin, output, QCODEX_VERSION, stop);
            }
            diagnostics::Failure failure;
            if (command.command == cli::Command::diagnostics) {
                if (command.diagnostics().operation == cli::DiagnosticOperation::memory_status &&
                    !ensure_services(std::move(job_configuration), failure)) {
                    return report_failure(errors, failure);
                }
                return cli::run_diagnostics({{measurement, &renderdoc, QCODEX_VERSION},
                                                runtime ? runtime->cpu_memory : nullptr,
                                                runtime ? runtime->memory_cache : nullptr},
                    command.diagnostics(),
                    {output, errors},
                    stop);
            }
            if (!prepare_jobs(command, failure) || !ensure_services(std::move(job_configuration), failure)) {
                return report_failure(errors, failure);
            }
            auto *services = runtime.get();
            if (needs_material_services(command)) {
                if (!ensure_material_services(failure)) {
                    return report_failure(errors, failure);
                }
            }
            if (command.command == cli::Command::desktop) {
                if (!frontend && !init_frontend(command, failure)) {
                    return report_failure(errors, failure);
                }
                if (!this->frontend) {
                    return 0;
                }
                const auto result = this->frontend->run(failure);
                this->frontend.reset();
                if (this->instance) {
                    this->instance->begin_shutdown();
                }
                this->instance.reset();
                application::NotificationCenter::Shutdown();
                exit_accepted = false;
                if (!failure.code.empty()) {
                    return report_failure(errors, failure);
                }
                return result;
            }
            QCODEX_MEASURE_SCOPE(App::ExecuteCommand);
            cli::Services dependencies{services->providers,
                services->formats,
                services->resource_library,
                services->sources,
                services->catalog,
                services->catalog_loading,
                services->previews,
                services->exports,
                *services->characters,
                *services->weapons,
                *services->offline_sequence,
                *services->composition_graph,
                *services->name_dictionary,
                services->jobs,
                services->settings,
                services->memory_cache};
            auto result = cli::execute(
                dependencies, command, this->materials, performance ? &*performance : nullptr, output, errors, stop);
            return result;
        }

        int LaunchContext::run() {
            QCODEX_MEASURE_SCOPE(App::Run);
            return commands.run(
                [this](
                    const cli::CommandLine &request, std::ostream &output, std::ostream &errors, std::stop_token stop) {
                return execute_command(request, output, errors, stop);
            });
        }

        bool LaunchContext::request_exit() {
            QCODEX_MEASURE_SCOPE(App::RequestExit);
            if (exit_accepted) {
                return true;
            }
            if (confirming_exit) {
                return false;
            }
            confirming_exit = true;
            exit_accepted = !this->frontend || this->frontend->prepare_exit();
            confirming_exit = false;
            return exit_accepted;
        }

        void LaunchContext::shutdown() {
            // 先结束关闭流程的测量作用域，再停止采集，避免等待自身尚未退出的区间。
            {
                QCODEX_MEASURE_SCOPE(App::Shutdown);
                if (this->instance) {
                    this->instance->begin_shutdown();
                }
                if (this->runtime) {
                    this->runtime->jobs.shutdown();
                }
                this->frontend.reset();
                this->materials.bf.reset();
                this->materials.ff.reset();
                this->materials.workbench.reset();
                this->materials.compiler.reset();
                this->materials.shaders.reset();
                this->runtime.reset();
                this->instance.reset();
            }
            if (measurement.active()) {
                const auto report = measurement.stop();
                if (report.failure) {
                    cli::write_error(std::cerr, *report.failure);
                }
            }
        }

        int report_failure(std::ostream &errors, const diagnostics::Failure &issue) {
            cli::write_error(errors, issue);
            return issue.kind == diagnostics::FailureKind::cancelled ? 130 : 1;
        }
    } // namespace

    int launch(int argc, wchar_t **wide_arguments) {
        LaunchContext context;
        diagnostics::Failure failure;
        if (!context.pre_init(argc, wide_arguments, failure)) {
            return report_failure(std::cerr, failure);
        }
        if (const auto code = context.early_exit()) {
            return *code;
        }
        if (!context.init(failure)) {
            return report_failure(std::cerr, failure);
        }
        return context.run();
    }
} // namespace qcodex::app
