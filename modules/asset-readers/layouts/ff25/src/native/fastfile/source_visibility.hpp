#pragma once
#include "source_input.hpp"
#include <qcodex/catalog/contracts.hpp>
#include <map>
#include <span>
#include <unordered_set>

namespace qcodex::asset_readers::ff25::native::fastfile {
    class PackageLoader;

    /**
     * @brief 在本次 PackageInputs 核验中复用请求可见性包含的同一来源租约。
     * @note 集合只借用由调用方持有的租约身份，随本次同步核验结束。各不同来源和缺席路径仍分别核验。
     */
    bool verify_visibility_input(const asset::ISourceLease &lease,
        std::unordered_set<const asset::ISourceLease *> &verified,
        diagnostics::Failure &failure);
    /// @brief 仅识别已冻结的请求可见性清单。物理文件、等值组和其余租约不得据此跳过。
    bool frozen_visibility_input(const asset::ISourceLease &lease);
    /** @brief QCoDex普通SP与fresh MP client-map请求的保守来源闭包，不等同于任意游戏会话。 */
    struct SourceVisibility {
        /// @brief 保留原生键与其目录发生项；同键可关联多个来源和序号。
        struct DirectoryMatch {
            std::uint64_t key;
            std::size_t source, ordinal;
        };
        /// @brief 所有实际声明和关联输入已固定，集合方可用于筛源；未知声明布局继续拒绝。
        bool established = false;
        /// @brief 正向请求边仅证明目标可达。其他目标须从原始地图重新判定。
        std::optional<asset::SourceReceipt> proof_origin;
        std::filesystem::path proof_target;
        /// @brief 正向证明实际使用的地图及请求声明，供组装记录建立反向依赖。
        std::vector<asset::AssetRef> declarations;
        /// @brief 本产品实际请求上下文的来源策略身份，不声明原游戏配置已观测。
        std::string policy;
        /// @brief 完整原生目录路径键的保守并集，用于验证目录发生项可见性。
        std::unordered_set<std::filesystem::path> permitted_paths;
        /// @brief 与原生目录发生项来源序号对应的路径键。
        std::vector<std::filesystem::path> directory_paths;
        /// @brief 按类型分桶，每桶按原生键排序，保留所有真实声明。
        std::map<std::uint32_t, std::vector<DirectoryMatch>> directory_matches;
        /// @brief 作为请求逻辑名身份依据的冻结 map 发生项。
        std::optional<asset::AssetRef> map_owner;
        /// @brief 保留两端实际输入及未支持的 .fc 缺席状态，供最终图发布前复核。
        std::shared_ptr<const asset::ISourceLease> lease;
        /// @brief 查询冻结目录中的全部匹配项；结果借用本来源集合。
        std::span<const DirectoryMatch> declared(std::uint32_t type, std::uint64_t key) const;
    };

    /**
     * @brief 按原生map身份、metadata mask、公共启动请求和名称batch建立可见候选集合。
     * @param[out] rejected_inputs 仅在名称布局确定不支持时保留已访问的输入，不能作为可见性证明。
     * @note origin 可为已核验的 gfx_map 自身、SP 的原生 entities 或 MP 地图直接名称组的成员。
     * 名称只提供候选，须核验唯一地图身份、原请求 metadata 与成员的实际输入收据。
     * 没有正面边时 established=false；递归依赖只能沿已核验发生项传递同一合同。
     * 模式资产、streaminginfo及ffotd生成域均按当前输入固定；登记prefix及越界回退取保守并集。
     * QCoDex普通读取没有外部argv加载列表或游戏PSO枚举队列；不复现任意native session。
     * MP 的 client 来源投影由实际 gfx_map 建立，不提供 server 或 active gametype 请求。
     */
    bool source_visibility(const source::SourceContext &,
        const PackageLoader &,
        const catalog::IReferences &,
        const asset::SourceReceipt &origin,
        std::optional<EmbeddedRegion>,
        SourceVisibility &,
        diagnostics::Failure &,
        std::stop_token,
        const asset::GeometryReadProgressSink &,
        const std::filesystem::path &target,
        std::shared_ptr<const asset::ISourceLease> &rejected_inputs);
}
