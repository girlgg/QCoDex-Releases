#include <qcodex/application/catalog_loading.hpp>
#pragma once
#include <qcodex/application/material_services.hpp>
#include <qcodex/cli/commands.hpp>
#include <qcodex/application/sources.hpp>
#include <qcodex/sources/library.hpp>
#include <qcodex/sources/resource_service.hpp>
#include <qcodex/assets/source_service.hpp>
#include <qcodex/catalog/service.hpp>
#include <qcodex/preview/service.hpp>
#include <qcodex/export/service.hpp>
#include <qcodex/settings/repository.hpp>
#include <qcodex/composition/characters.hpp>
#include <qcodex/composition/weapons.hpp>
#include <qcodex/composition/graph.hpp>
#include <qcodex/jobs/executor.hpp>
#include <qcodex/names/service.hpp>
namespace qcodex::cli {
    /**
     * @brief 命令执行借用的业务依赖；启动所有者须保持它们存活至命令及其后台工作结束。
     * @note 借用的命令依赖由启动所有者管理寿命。
     */
    struct Services {
        const sources::ReaderRegistry &providers;
        const sources::ResourceService &formats;
        const sources::Library &resource_library;
        const assets::SourceService &sources;
        const catalog::Service &catalog;
        const application::CatalogLoading &catalog_loading;
        const preview::Service &previews;
        const exporting::Service &exports;
        const composition::ICharacters &characters;
        const composition::IWeapons &weapons;
        const composition::IOfflineSequence &offline_sequence;
        const composition::ICompositionGraph &composition_graph;
        const names::DictionaryService &name_dictionary;
        jobs::Executor &jobs;
        settings::Repository &settings;
        /// @brief 借用共享 CPU 缓存，以已提交来源事实失效对应作用域。
        const std::shared_ptr<cache::ICache> &memory;
        bool resolve_installation(const std::filesystem::path &path,
            std::string_view registration,
            source::SourceContext &output,
            diagnostics::Failure &failure,
            std::stop_token stop = {},
            std::string_view encoding = {},
            bool allow_unavailable = false) const {
            return application::resolve_source(formats,
                resource_library,
                sources,
                {path, std::string(registration), std::string(encoding), allow_unavailable},
                output,
                failure,
                stop);
        }
    };

    int execute(Services &,
        const CommandLine &,
        application::MaterialServices &,
        const application::PerformanceInput *,
        std::ostream &,
        std::ostream &,
        std::stop_token = {});
} // namespace qcodex::cli
