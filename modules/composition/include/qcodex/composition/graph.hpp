#pragma once
#include <qcodex/localization/message.hpp>
#include <qcodex/diagnostics/failure.hpp>
#include <qcodex/composition/characters.hpp>

namespace qcodex::composition {
    /**
     * @brief 组装图中已声明的部件位置。
     */
    enum class GraphSlot {
        head,
        head_frontend,
        body,
        body_frontend,
        viewhands,
        viewlegs,
        weapon_left,
        weapon_right,
        attachment,
        camo,
        auxiliary
    };
    /**
     * @brief 骨骼映射、挂点或手部关系的边类型。
     */
    enum class EdgeKind {
        bone_remap,
        mount,
        hand
    };
    /// @brief 节点在拼装交付中的职责。骨架锚点和定义留在关系文件中。
    enum class GraphRole {
        geometry,
        skeleton_anchor,
        definition
    };
    /**
     * @brief 部件节点的引用、解析状态及来源资产标识。
     */
    struct GraphNode {
        std::uint32_t id = 0;
        GraphSlot slot = GraphSlot::attachment;
        std::string reference;
        std::optional<std::string> name, asset_id, logical_key;
        ComponentStatus status = ComponentStatus::unresolved;
        std::optional<asset::DataDiagnostic> diagnostic;
        std::optional<std::string> provenance;
        /// @brief 该部件绑定坐标至组合模型坐标的实际参考变换；未完成挂接时为空。
        std::optional<asset::BoneTransform> placement;
        /// @brief 来源骨索引至实际角色或武器组合骨架索引的完整映射；未完成绑定时为空。
        std::vector<std::uint32_t> bone_map;
        GraphRole role = GraphRole::geometry;
    };
    /** @brief 组合武器的骨骼层级与绑定基准，不替代各部件来源中的变形程序或私有载荷。 */
    struct GraphSkeleton {
        std::uint32_t ordinary_bone_count = 0, root_count = 0;
        std::vector<asset::Bone> bones;
        std::vector<asset::BoneAttachmentFrame> attachment_frames;
    };
    /**
     * @brief 节点间的明确关系及原始 tag_hash。
     */
    struct GraphEdge {
        std::uint32_t from = 0, to = 0;
        EdgeKind kind = EdgeKind::mount;
        std::string tag_hash;
    };
    /**
     * @brief 皮肤变体某槽的原始引用和实际可用性。
     */
    struct SkinComponentRef {
        GraphSlot slot;
        std::string reference;
        std::optional<std::string> name;
        ComponentStatus status = ComponentStatus::unresolved;
        std::optional<asset::DataDiagnostic> diagnostic;
    };
    /**
     * @brief 皮肤变体身份、数组位置与部件引用集合。
     */
    struct SkinVariant {
        std::string identity;
        std::optional<std::string> name;
        std::optional<std::uint32_t> array_index;
        std::vector<SkinComponentRef> components;
    };
    /**
     * @brief 组装被阻止的具体原因和恢复说明。
     */
    struct BlockedState {
        localization::Text reason, recovery;
    };
    /**
     * @brief 蓝图导入保存的来源摘要与外部证据元数据，不构造进程或捕获依赖。
     */
    struct BlueprintProvenance {
        std::string input_sha256, schema, source_task;
        std::vector<std::string> capture_runs;
        std::string capture_mode, dedup_key;
        std::vector<std::string> capture_input_shas;
        std::string catalog;
        bool version_binding_verified = false;
        std::uint32_t selection_type_enum = 0;
        std::uint64_t selection_owner_index = 0;
        std::string selection_name_hash;
        std::uint64_t selection_struct_size = 0, selection_stream_offset = 0;
    };
    /**
     * @brief 蓝图实际导入、解析计数和来源证据。
     */
    struct BlueprintProven {
        std::uint32_t imported = 0, resolved = 0;
        std::vector<asset::DataDiagnostic> diagnostics;
        BlueprintProvenance provenance;
    };
    using BlueprintState = std::variant<BlockedState, BlueprintProven>;
    /**
     * @brief 明确选定的蓝图输入路径与条目。
     */
    struct BlueprintRequest {
        std::filesystem::path input;
        std::string selection;
    };
    /**
     * @brief 角色 / 武器组装选择和可选蓝图，不把名称当作原始引用。
     */
    struct GraphRequest {
        std::string resource_id, root;
        std::optional<std::string> operator_ref, skin, weapon, camo;
        std::vector<std::string> attachments;
        bool dual_wield = false;
        std::optional<BlueprintRequest> blueprint;
        CharacterCustomization character_customization;
        /// @brief 对当前皮肤原始模型键消歧的完整来源；不改变原生头身关系。
        std::optional<asset::AssetRef> character_head, character_body;
        /// @brief 对原生武器部件键消歧的完整来源；不改变附件选择或原生挂点。
        std::vector<asset::AssetRef> weapon_models;
        /// @brief 请求可交付的原生参考放置和骨骼映射，不允许仅有成员关系的图替代。
        bool require_assembly = false;
        /// @brief 显式指定皮肤的头身组合，即使两组共享模型也不回退到另一组。
        std::optional<CharacterKind> character_kind;
    };
    /**
     * @brief 组装图节点、边及实际解析覆盖计数。
     */
    struct GraphCounts {
        std::uint32_t nodes = 0, resolved = 0, unresolved = 0, missing_cdn = 0, edges = 0, skin_variants = 0;
    };
    /**
     * @brief 完成的静态组装关系与诊断快照，保留 schema 和完整来源引用。
     */
    struct GraphSnapshot {
        std::uint32_t schema_version = 2;
        std::string resource_id, root;
        std::optional<std::string> operator_ref, skin;
        /// @brief 单项导出使用的工程身份与文件名。原始定义引用仍保存在 roots。
        std::optional<std::string> selection_id, display_name;
        std::vector<GraphNode> nodes;
        std::vector<GraphEdge> edges;
        std::vector<SkinVariant> skin_list;
        std::optional<BlueprintState> blueprint;
        BlockedState camo, dual_wield;
        GraphCounts counts;
        std::vector<asset::DataDiagnostic> diagnostics;
        std::vector<asset::AssetRef> resolved_assets;
        std::vector<asset::SourceReceipt> sources;
        std::vector<std::shared_ptr<const asset::ISourceLease>> input_leases;
        /// @brief 实际选定的角色、武器等原生定义根；不是模型部件引用的显示替代。
        std::vector<asset::AssetRef> roots;
        /// @brief 仅在所有武器部件均已完成原生挂接和绑定核验时发布。
        std::optional<GraphSkeleton> weapon_skeleton;
        /// @brief 角色部件骨骼映射所引用的已组装参考骨架。
        std::optional<GraphSkeleton> character_skeleton;
        bool verify(diagnostics::Failure &operation_failure) const {
            for (const auto &lease : input_leases) {
                if (!lease->verify(operation_failure)) {
                    return false;
                }
            }
            for (const auto &source : sources) {
                if (source.lease) {
                    if (!source.lease->verify(operation_failure)) {
                        return false;
                    }
                }
            }
            return true;
        }
    };
    /**
     * @brief 提供方声明并实现的组装图能力，不推测未知原生关系。
     */
    class ICompositionGraph {
    public:
        virtual ~ICompositionGraph() = default;
        virtual bool supports(const source::FormatIdentity &) const = 0;
        virtual bool compose(const source::SourceContext &,
            const GraphRequest &,
            GraphSnapshot &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token) const = 0;
    };
}
