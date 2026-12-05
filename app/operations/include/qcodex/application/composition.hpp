#pragma once
#include <qcodex/composition/graph.hpp>
#include <qcodex/sources/library.hpp>
#include <qcodex/export/service.hpp>
#include <qcodex/application/catalog.hpp>
namespace qcodex::application {
    /// @brief 组装检查中已按指定语言呈现的普通诊断。
    struct CompositionDiagnostic {
        std::string code, message;
    };
    /// @brief 节点的显示字段与原始引用；名称不替代 asset_id 或 logical_key。
    struct CompositionNode {
        std::uint32_t id = 0;
        std::string slot, reference;
        std::optional<std::string> name, asset_id, logical_key;
        std::string status;
        std::optional<CompositionDiagnostic> diagnostic;
        std::optional<std::string> provenance;
        std::optional<AssetReferenceDescription> asset;
        std::optional<asset::BoneTransform> placement;
        std::vector<std::uint32_t> bone_map;
        std::string role;
    };
    /// @brief 已声明的组装关系及原始挂点哈希。
    struct CompositionEdge {
        std::uint32_t from = 0, to = 0;
        std::string kind, tag_hash;
    };
    /// @brief 皮肤变体槽的原始引用、显示名和可用性。
    struct CompositionSkinComponent {
        std::string slot, reference;
        std::optional<std::string> name;
        std::string status;
        std::optional<CompositionDiagnostic> diagnostic;
    };
    /// @brief 皮肤变体的显示投影，数组位置保持可空整数。
    struct CompositionSkin {
        std::string identity;
        std::optional<std::string> name;
        std::optional<std::uint32_t> array_index;
        std::vector<CompositionSkinComponent> components;
    };
    /// @brief 已拒绝组装能力的原因及恢复说明。
    struct CompositionBlocked {
        std::string state = "blocked", reason, recovery;
    };
    /// @brief 蓝图的实际导入计数和来源证据。
    struct CompositionProven {
        std::string state = "proven";
        std::uint32_t imported = 0, resolved = 0;
        std::vector<CompositionDiagnostic> diagnostics;
        composition::BlueprintProvenance provenance;
    };
    using CompositionBlueprint = std::variant<CompositionBlocked, CompositionProven>;
    /// @brief 组装图的完整普通呈现数据；保存和 CLI 从同一投影消费，不接收前端对象。
    struct CompositionDescription {
        std::string schema = "qcodex.composition/2";
        std::uint32_t schema_version = 2;
        std::string resource_id, root;
        std::optional<std::string> operator_ref, skin;
        std::vector<CompositionNode> nodes;
        std::vector<CompositionEdge> edges;
        std::vector<CompositionSkin> skin_list;
        std::optional<CompositionBlueprint> blueprint;
        CompositionBlocked camo, dual_wield;
        composition::GraphCounts counts;
        std::vector<CompositionDiagnostic> diagnostics;
        std::vector<AssetReferenceDescription> roots;
        std::optional<composition::GraphSkeleton> weapon_skeleton;
        std::optional<composition::GraphSkeleton> character_skeleton;
    };
    /// @brief 核验快照 lease 并生成普通组装呈现数据，成功才发布输出。
    bool describe_composition(const composition::GraphSnapshot &, CompositionDescription &, diagnostics::Failure &);
    bool save_composition(const composition::GraphSnapshot &,
        const std::filesystem::path &,
        diagnostics::Failure &operation_failure,
        std::stop_token);
    /**
     * @brief 完成的组装图快照及可选的实际导出报告。
     */
    struct CompositionResult {
        composition::GraphSnapshot snapshot;
        std::optional<exporting::Report> exported;
    };
    bool compose_graph(const sources::Library &,
        const composition::ICompositionGraph &,
        const exporting::Service &,
        const composition::GraphRequest &,
        const std::filesystem::path &output,
        const std::filesystem::path &export_directory,
        CompositionResult &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token = {});
} // namespace qcodex::application
