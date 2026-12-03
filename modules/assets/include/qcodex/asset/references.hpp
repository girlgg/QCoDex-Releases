#pragma once
#include <qcodex/localization/message.hpp>
#include <qcodex/asset/asset_ref.hpp>

namespace qcodex::asset {
    /**
     * @brief 读取器发现的原生引用节点和条目位置证据。
     * @note 提供方已解释物理身份；ordinal 只属于根输入 / 对象，目录负责解析已发布条目引用。
     */
    struct DiscoveredReferenceNode {
        std::string id, name, kind, type_id;
        std::optional<localization::Text> diagnostic;
        std::vector<std::uint64_t> ordinals;
        /// @brief 已经由冻结目录解析的跨源完整引用；发布前仍须复核，不能由名称或根内 ordinal 拼造。
        std::optional<AssetRef> asset;
    };
    /**
     * @brief 带字段与种类说明的有向引用边。
     */
    struct ReferenceEdge {
        std::string from, to, field, kind;
        auto operator<=>(const ReferenceEdge &) const = default;
    };
    /**
     * @brief 提供方读取范围内发现的引用图及覆盖声明。
     */
    struct ReferenceDiscovery {
        std::string reader, part;
        localization::Text coverage;
        std::vector<DiscoveredReferenceNode> nodes;
        std::vector<ReferenceEdge> edges;
    };
    /**
     * @brief 已解析目录资产或保留诊断的引用节点。
     */
    struct ReferenceNode {
        std::string id, name, kind;
        std::optional<AssetRef> asset;
        std::optional<localization::Text> diagnostic;
    };
    /**
     * @brief 引用遍历根、深度、节点上限及是否实际发现来源引用。
     */
    struct ReferenceRequest {
        std::string root;
        std::uint32_t depth = 1, max_nodes = 100;
        bool discover = false;
        std::uint32_t lod = 0;
    };
    /**
     * @brief 引用查询结果与截断状态，indexed_roots 说明已索引覆盖。
     */
    struct ReferenceGraph {
        std::string root;
        std::vector<ReferenceNode> nodes;
        std::vector<ReferenceEdge> edges;
        std::uint64_t indexed_roots = 0;
        bool truncated = false;
        std::vector<localization::Text> coverage;
    };
}
