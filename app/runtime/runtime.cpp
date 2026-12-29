#include <qcodex/application/download_configuration.hpp>
#include <qcodex/measurement/scope.hpp>
#include <qcodex/localization/message.hpp>
#include "runtime.hpp"

#include <qcodex/asset_readers/provider.hpp>
#include <qcodex/asset_readers/source.hpp>
#include <qcodex/material_library/bundle.hpp>
#include <qcodex/asset_readers/names.hpp>
#include <qcodex/asset_readers/composition.hpp>
#include <qcodex/cache/cache.hpp>
#include <qcodex/materials/programs.hpp>
#include <qcodex/http/http.hpp>
#include <qcodex/io/error.hpp>
#include <qcodex/io/path.hpp>
#include <qcodex/image/pixels.hpp>
#include <qcodex/update/portable.hpp>
#include <Windows.h>

#include <memory>
#include <string>
#include <system_error>
#include <utility>
#include <vector>
#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <iostream>
#include <syncstream>

namespace qcodex::app {
    bool default_data_root(std::filesystem::path &root, diagnostics::Failure &failure) {
        if (const auto layout = update::installed_layout(); !layout.root.empty()) {
            root = layout.root / L"data";
            return true;
        }
        std::wstring executable(32768, L'\0');
        const auto count = GetModuleFileNameW(nullptr, executable.data(), static_cast<DWORD>(executable.size()));
        if (!count || count >= executable.size()) {
            failure = {"executable_directory_unavailable",
                localization::message(
                    "message.runtime.could_not_locate_the_qcodex_executable_directory_specify_a_data_directory_with_data")};
            return false;
        }
        executable.resize(count);
        root = std::filesystem::path(executable).parent_path() / L"data";
        return true;
    }

    bool prepare_runtime_root(std::filesystem::path &root, diagnostics::Failure &failure) {
        std::error_code error;
        const auto data_root = std::filesystem::absolute(root, error).lexically_normal();
        if (!error) {
            std::filesystem::create_directories(data_root, error);
        }
        if (!error) {
            const auto probe = data_root /
                (L".qcodex-write-" + std::to_wstring(GetCurrentProcessId()) + L"-" + std::to_wstring(GetTickCount64()));
            const auto handle = CreateFileW(probe.c_str(),
                GENERIC_WRITE,
                0,
                nullptr,
                CREATE_NEW,
                FILE_ATTRIBUTE_TEMPORARY | FILE_FLAG_DELETE_ON_CLOSE,
                nullptr);
            if (handle == INVALID_HANDLE_VALUE) {
                error = std::error_code(static_cast<int>(GetLastError()), std::system_category());
            } else {
                CloseHandle(handle);
            }
        }
        if (error) {
            std::string path_value;
            if (!io::encode_path(data_root.empty() ? root : data_root, path_value, failure)) {
                return false;
            }
            failure = {"data_root_unavailable",
                localization::message(
                    "message.runtime.cannot_write_to_the_qcodex_data_directory_place_the_program_in_a_writable",
                    {path_value, io::error_message(error)})};
            return false;
        }
        root = data_root;
        return true;
    }

    Runtime::Runtime(const std::filesystem::path &root,
        settings::Repository configuration,
        std::shared_ptr<memory::Budget> cpu_memory,
        std::unique_ptr<database::Database> db,
        jobs::Configuration job_configuration)
        : cpu_memory(std::move(cpu_memory)), database(std::move(db)), settings(std::move(configuration)),
          fastfile_layouts(
              asset_readers::load_fastfile_layouts(settings.root(), update::executable_path().parent_path())),
          memory_cache(std::make_shared<cache::Cache>(this->cpu_memory)),
          name_dictionary(std::make_shared<names::DictionaryService>(
              *database, root / L"cache" / L"names", asset_readers::dictionary_files())),
          providers(std::vector<source::ProviderDescriptor>{asset_readers::reader_descriptor()}),
          formats(asset_readers::create_format_adapters(fastfile_layouts),
              this->cpu_memory,
              settings.initial().source_text.encodings,
              std::make_shared<const source::IndexedRevision>(
                  [database = database.get()](const source::FormatIdentity &identity,
                      std::string_view adapter,
                      std::string_view reader,
                      std::span<const source::ObservedFile> files,
                      std::stop_token stop,
                      std::optional<std::string> &revision,
                      diagnostics::Failure &failure) {
                      return catalog::retained_source_revision(
                          *database, identity, adapter, reader, files, stop, revision, failure);
                  })),
          resource_library(database->versions(), formats),
          sources(asset_readers::create_source_adapters(database->assets(),
              root / L"cache" / L"native",
              memory_cache,
              std::make_shared<materials::ProgramInputsIndex>(material_library::material_declarations()),
              name_dictionary,
              fastfile_layouts.fastfile25)),
          jobs(std::move(job_configuration)),
          catalog(*database, root / L"staging" / L"catalog", formats, sources, *name_dictionary, memory_cache),
          exports(root / L"staging" / L"export-plans",
              settings.root() / L"exporters",
              catalog,
              jobs,
              asset_readers::export_bindings(),
              exporting::builtin_export_factories()),
          sequence_library(root / L"documents" / L"animations"),
          characters(asset_readers::make_characters(
              catalog, sources, root / L"cache", memory_cache, fastfile_layouts.fastfile25)),
          weapons(asset_readers::make_weapons(
              catalog, sources, root / L"cache", memory_cache, fastfile_layouts.fastfile25)),
          definitions(asset_readers::make_definitions(
              catalog, database->assets(), sources, memory_cache, fastfile_layouts.fastfile25)),
          definition_index(*database, catalog, sources, *characters, *weapons, *definitions),
          catalog_loading(jobs, catalog, definition_index),
          offline_sequence(asset_readers::make_offline_sequence(catalog)),
          composition_graph(asset_readers::make_composition_graph(catalog, *characters, *weapons, memory_cache)),
          previews(catalog, jobs, asset_readers::preview_bindings(), *name_dictionary) {}

    Runtime::~Runtime() {
        http::HttpModule::Get().StopAccepting();
        jobs.shutdown();
        http::HttpModule::Get().Shutdown();
    }

    std::unique_ptr<Runtime> create_runtime(
        const std::filesystem::path &data_root, jobs::Configuration job_configuration, diagnostics::Failure &failure) {
        QCODEX_MEASURE_SCOPE(App::Runtime::Initialize);
        image::initialize_cpu_processing();
        std::filesystem::path executable_data;
        if (!default_data_root(executable_data, failure)) {
            return nullptr;
        }
        settings::Repository configuration;
        if (!configuration.open(executable_data.parent_path() / L"config", failure)) {
            return nullptr;
        }
        auto cpu_memory = std::make_shared<memory::Budget>(configuration.initial().memory);
        job_configuration.memory = cpu_memory;
        auto database = database::Database::open(data_root / L"qcodex.sqlite3", cpu_memory, failure);
        if (!database) {
            return nullptr;
        }
        auto runtime = std::unique_ptr<Runtime>(new Runtime(data_root,
            std::move(configuration),
            std::move(cpu_memory),
            std::move(database),
            std::move(job_configuration)));
        if (!runtime->name_dictionary->initialize(failure)) {
            return nullptr;
        }

        const auto &download_options = runtime->settings.initial().downloads;
        http::Configuration network;
        application::apply_download_configuration(download_options, network);
        if (!http::HttpModule::Get().Initialize(data_root / L"downloads", runtime->jobs, network, failure)) {
            return nullptr;
        }
        if (!runtime->catalog.initialize(failure)) {
            return nullptr;
        }
        return runtime;
    }

} // namespace qcodex::app
