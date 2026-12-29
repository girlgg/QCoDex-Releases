#pragma once
#include <qcodex/preview/service.hpp>
#include <qcodex/composition/characters.hpp>
#include <qcodex/composition/weapons.hpp>
#include <qcodex/sources/library.hpp>
namespace qcodex::application {
    bool open_preview(const preview::Service &,
        const source::SourceContext &,
        preview::Request,
        preview::Session &operation_output,
        diagnostics::Failure &operation_failure,
        preview::Session *previous = nullptr,
        bool previous_settled = false);
    /// @brief 立即返回加载中的组装会话，角色和武器来源由预览线程按冻结选择读取。
    bool start_composition_preview(const preview::Service &, const composition::ICharacters &, const composition::IWeapons &,
        std::string, const source::SourceContext &, composition::ModelSource, preview::Session &, diagnostics::Failure &);
    bool open_composition(const preview::Service &,
        const composition::ICharacters &,
        const composition::IWeapons &,
        std::string_view registration,
        const source::SourceContext &,
        const composition::ModelSource &,
        preview::Request,
        preview::Session &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token = {},
        bool initial_cache_only = false,
        const composition::RosterProgressSink & = {},
        const asset::StreamProgressSink & = {});
    /**
     * @brief 保存 / 读取的预览选择，含登记身份、格式和组装来源。
     */
    struct PreviewSelection {
        std::string registration;
        source::FormatIdentity identity;
        composition::ModelSource source;
    };
    bool read_preview_selection(const std::filesystem::path &,
        PreviewSelection &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token = {});
    bool read_preview_configuration(const std::filesystem::path &,
        preview::Configuration &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token = {});
} // namespace qcodex::application
