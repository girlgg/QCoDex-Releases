#pragma once
#include <qcodex/asset/reference_description.hpp>
#include <qcodex/catalog/service.hpp>
#include <qcodex/preview/factory.hpp>
namespace qcodex::application {
    using asset::AssetReferenceDescription;
    using asset::describe_asset_reference;
    using asset::restore_asset_reference;
    /**
     * @brief 目录查询、分页定位与期望代次，名称展示不改资产原始身份。
     */
    struct CatalogPageRequest {
        catalog::CatalogQuery query;
        std::optional<std::uint32_t> page;
        std::uint64_t generation = 0;
        bool empty_types = false, latest_generation = false;
        std::string locate;
    };
    bool query_catalog(const catalog::Service &,
        const source::SourceContext &,
        const CatalogPageRequest &,
        catalog::CatalogPage &,
        diagnostics::Failure &,
        std::stop_token = {},
        const catalog::CatalogProgressSink & = {});
    bool read_material(const catalog::Service &,
        const source::SourceContext &,
        std::string_view asset,
        asset::MaterialReadOptions,
        preview::Configuration,
        std::shared_ptr<const asset::SourceMaterial> &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token = {});
    bool read_model(const catalog::Service &,
        const source::SourceContext &,
        std::string_view asset,
        asset::ModelReadOptions,
        preview::Configuration,
        std::shared_ptr<const asset::SourceModel> &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token = {});
    bool read_scene(const catalog::Service &,
        const source::SourceContext &,
        std::string_view asset,
        asset::SceneReadOptions,
        preview::Configuration,
        std::shared_ptr<const asset::SourceScene> &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token = {});
} // namespace qcodex::application
