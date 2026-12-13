#include <qcodex/application/catalog_loading.hpp>
#pragma once
#include <qcodex/asset_readers/layout_packages.hpp>

#include <qcodex/sources/reader_registry.hpp>
#include <qcodex/database/database.hpp>
#include <qcodex/sources/resource_service.hpp>
#include <qcodex/sources/library.hpp>
#include <qcodex/jobs/executor.hpp>
#include <qcodex/settings/repository.hpp>
#include <qcodex/assets/source_service.hpp>
#include <qcodex/catalog/service.hpp>
#include <qcodex/http/http.hpp>
#include <qcodex/cache/contracts.hpp>
#include <qcodex/preview/service.hpp>
#include <qcodex/settings/downloads.hpp>
#include <qcodex/names/service.hpp>
#include <qcodex/export/service.hpp>
#include <qcodex/sequences/library.hpp>
#include <qcodex/composition/characters.hpp>
#include <qcodex/composition/weapons.hpp>
#include <qcodex/composition/offline_sequence.hpp>
#include <qcodex/composition/graph.hpp>

namespace qcodex::app {
    struct Runtime {
        ~Runtime();
        std::shared_ptr<memory::Budget> cpu_memory;
        std::unique_ptr<database::Database> database;
        settings::Repository settings;
        asset_readers::FastFileLayouts fastfile_layouts;
        std::shared_ptr<cache::ICache> memory_cache;
        std::shared_ptr<names::DictionaryService> name_dictionary;
        sources::ReaderRegistry providers;
        sources::ResourceService formats;
        sources::Library resource_library;
        assets::SourceService sources;
        jobs::Executor jobs;
        catalog::Service catalog;
        exporting::Service exports;
        sequence::Library sequence_library;
        std::unique_ptr<composition::ICharacters> characters;
        std::unique_ptr<composition::IWeapons> weapons;
        std::unique_ptr<composition::IDefinitions> definitions;
        composition::IndexService definition_index;
        application::CatalogLoading catalog_loading;
        std::unique_ptr<composition::IOfflineSequence> offline_sequence;
        std::unique_ptr<composition::ICompositionGraph> composition_graph;
        // Service scopes drain borrowed work before their dependencies disappear.
        // Close sessions while executor and source services are still alive.
        preview::Service previews;

    private:
        Runtime(const std::filesystem::path &,
            settings::Repository,
            std::shared_ptr<memory::Budget>,
            std::unique_ptr<database::Database>,
            jobs::Configuration);
        friend std::unique_ptr<Runtime> create_runtime(
            const std::filesystem::path &, jobs::Configuration, diagnostics::Failure &);
    };

    [[nodiscard]] bool default_data_root(std::filesystem::path &, diagnostics::Failure &);
    [[nodiscard]] bool prepare_runtime_root(std::filesystem::path &, diagnostics::Failure &);
    [[nodiscard]] std::unique_ptr<Runtime> create_runtime(
        const std::filesystem::path &data_root, jobs::Configuration, diagnostics::Failure &);

} // namespace qcodex::app
