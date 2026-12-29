#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <qcodex/composition/characters.hpp>
#include "../native/fastfile/package.hpp"
#include <qcodex/catalog/contracts.hpp>
#include "roster_names.hpp"

namespace qcodex::asset_readers::ff25::characters {
    /// @brief 保留原始行序及重复权重，只为已核验的同槽模型生成离线选择。
    std::vector<const composition::CharacterComponent *> alias_choices(
        const composition::CharacterSkin &skin, const composition::CharacterComponent &source);
    /// @brief MP 6CEFF10 的半开区间整数采样。调用者持有随机状态，count 为可用行数。
    std::size_t sample_alias(std::uint32_t &state, std::size_t count);
    /** @brief 读取原生人物内部代号；不解析皮肤、部件或本地化依赖。 */
    bool internal_name(const native::fastfile::PackageGraph &, std::uint64_t, std::string &, diagnostics::Failure &);
    /** @brief 只核验名称选择和皮肤身份，不构建模型槽或预览组合。 */
    bool display_names(const native::fastfile::PackageGraph &,
        const roster_names::Tables &,
        std::uint64_t ordinal,
        asset::DisplayNames &,
        diagnostics::Failure &,
        std::stop_token);
    bool decode(const native::fastfile::PackageGraph &,
        const roster_names::Tables &,
        std::vector<composition::Character> &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token,
        std::optional<std::uint64_t> ordinal = {});
    bool resolve(std::vector<composition::Character> &,
        std::span<const catalog::CatalogEntry>,
        const native::fastfile::PackageGraph &,
        const asset::AssetRef &,
        bool &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token);
    bool name_keys(const native::fastfile::PackageGraph &,
        std::uint64_t,
        std::vector<std::uint64_t> &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token);
    bool validate_previews(const composition::Characters &, diagnostics::Failure &operation_failure);
    bool assemble(const composition::CharacterSelection &,
        std::shared_ptr<const asset::SourceModel> body,
        std::shared_ptr<const asset::SourceModel> head,
        std::shared_ptr<const asset::SourceModel> auxiliary,
        composition::ModelDocument &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token);
    bool assemble_geometry(const composition::CharacterSelection &,
        asset::GeometryPreviewSource body,
        asset::GeometryPreviewSource head,
        std::optional<asset::GeometryPreviewSource> auxiliary,
        composition::ModelDocument &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token);
} // namespace qcodex::asset_readers::ff25::characters
