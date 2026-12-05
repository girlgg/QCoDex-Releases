#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <qcodex/composition/graph.hpp>
#include <qcodex/catalog/service.hpp>
#include <map>

namespace qcodex::asset_readers::ff25::graph {
    using namespace composition;
    bool trim(std::string_view, std::string &operation_output, diagnostics::Failure &operation_failure);
    bool lower(std::string_view, std::string &operation_output, diagnostics::Failure &operation_failure);
    std::string hex(std::uint64_t);
    std::optional<std::uint64_t> hash_literal(std::string_view, bool prefix = true);
    struct Lookup {
        const catalog::ReadSession &view;
        std::stop_token stop;
        std::map<std::string, asset::AssetRef> assets;
        std::span<const asset::AssetRef> model_selections;
        /**
         * @brief 在冻结目录中以普通名称键定位模型，不依赖显示名或可选词库。
         * @param[out] operation_output 成功时为唯一完整引用；未登记时为空，同键多来源返回歧义。
         * @note 只为检查图保留目录身份，不声明原生运行时名称绑定。
         */
        bool model(std::string_view,
            std::optional<catalog::CatalogEntry> &operation_output,
            diagnostics::Failure &operation_failure);
        bool node(GraphSlot,
            std::string reference,
            std::string provenance,
            GraphNode &operation_output,
            diagnostics::Failure &operation_failure);
        bool attachment(std::string_view,
            std::optional<catalog::CatalogEntry> &operation_output,
            diagnostics::Failure &operation_failure);
    };
    bool skins(const GraphRequest &,
        Lookup &,
        std::vector<SkinVariant> &operation_output,
        diagnostics::Failure &operation_failure);
    struct BlueprintNode {
        std::string reference, provenance;
        std::optional<std::uint64_t> attachment_owner;
    };
    struct BlueprintImport {
        std::uint32_t type = 0;
        std::uint64_t owner = 0;
        std::uint32_t entry_count = 0, imported = 0, slot_unset = 0, non_string_entries = 0;
        std::vector<BlueprintNode> nodes;
        BlueprintProvenance provenance;
        std::shared_ptr<const asset::ISourceLease> lease;
    };
    bool import_blueprint(const BlueprintRequest &,
        BlueprintImport &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token);
    BlockedState blueprint_blocked();
    BlockedState camo_blocked();
    BlockedState dual_wield_blocked();
} // namespace qcodex::asset_readers::ff25::graph
