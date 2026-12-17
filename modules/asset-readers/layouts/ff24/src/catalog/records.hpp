#pragma once
#include <qcodex/cache/contracts.hpp>
#include <qcodex/diagnostics/failure.hpp>
#include "source_input.hpp"
#include "../native/serialization/content.hpp"
namespace qcodex::asset_readers::ff24::catalog_detail {
    struct Occurrence {
        std::uint32_t kind = 0;
        std::size_t ordinal = 0;
        std::uint64_t key = 0;
        std::optional<std::size_t> origin;
    };
    bool occurrence(const asset::AssetRef &, Occurrence &operation_output, diagnostics::Failure &operation_failure);
    /** @brief 在已持有的正文中核验原 ordinal、完整键和有效头来源；不重新读取物理来源。 */
    bool record_header(const native::serialization::Memory &,
        const Occurrence &,
        std::size_t &operation_output,
        diagnostics::Failure &operation_failure);
    struct LoadedSource {
        asset::AssetRef anchor;
        asset::SourceReceipt receipt;
        native::serialization::Memory records;
        std::uint64_t original_storage_bytes = 0;
        bool complete = false;
        bool header(
            const asset::AssetRef &, std::size_t &operation_output, diagnostics::Failure &operation_failure) const;
    };
}
namespace qcodex::asset_readers::ff24::native::physics_library {
    struct Library;
}
namespace qcodex::asset_readers::ff24::catalog_detail {
    /// @brief 通过同一 FF24 登记查询原始资产能力和默认预览。
    /// @brief 从已核验的分区正文一次性冻结状态表和独立探针行。
    bool zone_probe_fields(const native::serialization::Memory &,
        std::size_t zone,
        std::uint32_t partition,
        std::vector<asset::ProviderPayload> &,
        diagnostics::Failure &,
        std::stop_token);
    bool data_record_type(std::uint32_t kind);
    bool primary_data_record_type(std::uint32_t kind);
    /// @brief 已迁移原生 reader 支持实读字段投影的类型集合。
    bool observed_record_type(std::uint32_t kind);
    /// @brief 投影已物化的原生字段和可验证的目录引用。
    bool data_record(const LoadedSource &,
        const asset::AssetRef &,
        const Occurrence &,
        asset::SourceRecord &,
        diagnostics::Failure &,
        std::stop_token,
        const catalog::IReferences *,
        const native::physics_library::Library *reflection = nullptr);
    /** @brief 读取同一已冻结来源的原生记录；Reader正文及块缓存持有共享预算直到最后消费者释放。
     * @param[in] cpu_cache 提供方注入的运行时缓存，来源及成本随真实所有者保留，不建立进程静态缓存。
     */
    bool load_records(const std::shared_ptr<cache::ICache> &cpu_cache,
        const source::SourceContext &,
        const asset::AssetRef &,
        const compression::Oodle &,
        std::shared_ptr<const LoadedSource> &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token,
        std::optional<std::size_t> last = {});
} // namespace qcodex::asset_readers::ff24::catalog_detail
