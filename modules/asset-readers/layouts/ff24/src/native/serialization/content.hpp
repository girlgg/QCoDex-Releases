#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include "../fastfile.hpp"
#include <unordered_map>
#include <functional>
#include <map>
#include <qcodex/asset_readers/iw_fastfile/model_reads.hpp>
#include <qcodex/asset_readers/iw_fastfile/observed_field.hpp>
namespace qcodex::asset_readers::ff24::native::serialization {
    /**
     * @brief 持有来源租约、稳定逻辑页及已核验引用位置；只在消费者读取字段时物化。
     * @note bytes() 同步保护惰性缓存，返回的只读 ByteSpan 在 Memory 存活期间有效。
     * offset/resolve 只解释本格式已登记的原生引用，不推断宿主地址。
     */
    struct Memory {
        std::size_t size() const {
            return starts[16] + sizes[16];
        }
        std::array<std::size_t, 17> starts{}, sizes{};
        /// @brief 当前目标模型实读的槽和标量，坐标与本 Memory 的范围一致。
        std::map<std::size_t, iw_fastfile::ModelFieldRead> model_fields;
        /// @brief 实际消费的字段，使用本 Memory 的稳定头或原逻辑流坐标。
        std::map<std::size_t, iw_fastfile::ObservedField> observed_fields;
        std::unordered_map<std::size_t, std::uint32_t> kinds;
        std::unordered_map<std::size_t, std::size_t> header_origins;
        std::size_t table = 0, consumed = 0;
        /// @brief 选定目录项实际消费的 BODY 半开区间。
        struct BodyRange {
            std::size_t ordinal, begin, end;
        };
        std::optional<BodyRange> selected_body_range;
        std::vector<std::string> strings;
        /// @brief FF 目录中的原序脚本字符串槽；通知保存源索引，不以已收集文本的排序替代。
        std::vector<std::optional<std::string>> scriptstrings;
        bool bytes(std::size_t at,
            std::size_t size,
            ByteSpan &operation_output,
            diagnostics::Failure &operation_failure) const;
        /// @brief 从有效正文读取已登记根头的原始字节，保留逻辑物化前的引用槽原值。
        bool original_header(std::size_t at, std::span<std::uint8_t> output, diagnostics::Failure &failure) const;
        using OriginalRead = std::function<bool(std::size_t, std::span<std::uint8_t>, diagnostics::Failure &)>;
        /// @brief 捕获单段有界 BODY 的只读来源，调用者按页读取，offset 相对该段。
        bool open_original_payload(std::size_t at, std::size_t size, OriginalRead &, diagnostics::Failure &) const;
        /// @brief 从已绑定的逻辑流范围读取物化和重定位前的原始字节。
        bool original_payload(std::size_t at, std::span<std::uint8_t> output, diagnostics::Failure &failure) const;
        /// @brief 分窗口读取有界文本，遇零立即停止；未终止通过 terminated=false 报告给语义消费者。
        bool text(std::size_t at, std::size_t limit, std::string &, bool &terminated, diagnostics::Failure &) const;
        bool offset(
            std::uint64_t, std::size_t, std::size_t &operation_output, diagnostics::Failure &operation_failure) const;
        bool resolve(std::size_t slot,
            std::size_t size,
            std::optional<std::size_t> &operation_output,
            diagnostics::Failure &operation_failure) const;
        bool resolve_asset(std::size_t slot,
            std::uint32_t kind,
            std::size_t size,
            std::optional<std::size_t> &operation_output,
            diagnostics::Failure &operation_failure) const;

    private:
        bool original_payload_start(std::size_t, std::size_t, std::size_t &, diagnostics::Failure &) const;
        friend class SourceState;
        struct Storage;
        std::shared_ptr<Storage> storage;
    };
    bool read(std::shared_ptr<Reader>,
        const Directory &,
        std::size_t last,
        Memory &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token,
        std::optional<std::size_t> model_ordinal = {},
        std::optional<std::size_t> observed_ordinal = {},
        std::optional<std::size_t> range_ordinal = {});
} // namespace qcodex::asset_readers::ff24::native::serialization
