#pragma once
#include "folder_dialog.hpp"
#include <qcodex/composition/configuration.hpp>
#include <qcodex/desktop/entry.hpp>
#include <qcodex/preview/service.hpp>
#include <array>

namespace qcodex::desktop {
    /** @brief 用户模型配置草稿和原生来源重准备，最终预览只发布完整组装。 */
    class ModelConfigurationPane final {
    public:
        using Publish = std::function<void(preview::Session)>;
        ModelConfigurationPane(const Services &, Publish);
        void add(const source::Registration &, const catalog::CatalogEntry &);
        void draw(std::string_view);
        void poll();
        bool dirty() const;
        bool save(diagnostics::Failure &);

    private:
        struct Prepared {
            composition::ModelConfiguration config;
            composition::ConfigurationAssembly assembly;
            std::optional<preview::Session> preview;
        };
        void reset();
        void prepare();
        void draw_inputs(std::string_view);

        Services services;
        Publish publish;
        jobs::TaskScope jobs;
        jobs::Task<Prepared> preparing;
        composition::ModelConfiguration draft;
        std::optional<composition::ConfigurationAssembly> assembled;
        std::shared_ptr<FolderDialog> file;
        std::filesystem::path path;
        std::array<char, 256> name{}, anchor{};
        std::size_t selected = 0;
        std::uint64_t revision = 0, saved_revision = 0;
        bool saving = false;
        diagnostics::Failure failure;
    };
}
