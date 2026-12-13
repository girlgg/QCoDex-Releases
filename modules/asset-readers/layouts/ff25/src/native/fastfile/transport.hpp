#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <qcodex/io/read_only_file.hpp>
#include <qcodex/memory/budget.hpp>
#include <functional>
#include <algorithm>
#include <mutex>
#include <qcodex/asset_readers/iw_fastfile/blocks.hpp>
#include <qcodex/asset_readers/iw_fastfile/memory.hpp>

namespace qcodex::asset {
    struct DataBodyView;
}

namespace qcodex::asset_readers::ff25 {
    struct ModelLayouts;
}

namespace qcodex::asset_readers::ff25::native::fastfile {
    using Bytes = std::vector<std::uint8_t>;
    using ByteSpan = std::span<const std::uint8_t>;
    using BlockDecoder = std::function<bool(ByteSpan, std::span<std::uint8_t>, diagnostics::Failure &)>;
    /** @brief 单次原生准备拥有的只读 BODY 页与稳定跨页快照，按实际物化计入共享成本。
     * @note 并发读取串行填充内部页，span 借用本对象，已返回字节保持稳定。
     * 批量读取按系统当前余量在页锁外请求空闲回收。每次 I/O 使用本次调用的取消标记。
     */
    class SparseBody final {
    public:
        static bool create(std::shared_ptr<iw_fastfile::Blocks>,
            std::size_t extent,
            std::shared_ptr<memory::Budget>,
            std::shared_ptr<SparseBody> &,
            diagnostics::Failure &);
        bool read(std::size_t at, std::size_t count, ByteSpan &, diagnostics::Failure &, std::stop_token = {}) const;
        /// @brief 返回当前由本对象持有的 BODY 页与快照成本，单位为字节。
        std::uint64_t retained_bytes() const;

    private:
        SparseBody(std::shared_ptr<iw_fastfile::Blocks>, std::shared_ptr<memory::Budget>);
        std::shared_ptr<memory::Budget> cpu;
        mutable std::mutex mutex;
        mutable memory::Lease charge;
        mutable std::stop_token read_cancel;
        mutable iw_fastfile::LogicalMemory bytes;
    };
    struct NativePayload;
    /** @brief 保留原始逻辑偏移的只读正文视图；可提供完整正文或目录前缀加按需压缩块。 */
    struct WireInput {
        ByteSpan prefix;
        std::size_t extent = 0;
        /// @brief 单次结构读取拥有的稀疏逻辑存储；原始范围仅在字段实际读取时物化。
        std::shared_ptr<SparseBody> sparse;
        std::shared_ptr<const ModelLayouts> model_layouts;
        std::shared_ptr<const void> owner;
        std::shared_ptr<iw_fastfile::Blocks> source_blocks;
        /// @brief 有效 FF/FP 元数据的 changelist，缺失时为零。
        std::uint32_t source_changelist = 0;
        WireInput() = default;
        WireInput(ByteSpan bytes) : prefix(bytes), extent(bytes.size()) {}
        WireInput(const Bytes &bytes) : WireInput(ByteSpan(bytes)) {}
        explicit WireInput(const NativePayload &);
        std::size_t size() const {
            return extent;
        }
        /// @brief 正文检查直接读原始页，不将浏览位置物化到原生解析器的稀疏页内。
        std::shared_ptr<const asset::DataBodyView> body_view(std::optional<std::size_t> root) const;
        bool read(std::size_t at,
            std::size_t count,
            ByteSpan &output,
            diagnostics::Failure &failure,
            std::stop_token cancel = {}) const {
            if (at <= prefix.size() && count <= prefix.size() - at) {
                output = prefix.subspan(at, count);
                return true;
            }
            if (sparse) {
                return sparse->read(at, count, output, failure, cancel);
            }
            failure = {"input_missing", "Serialized read is outside the available BODY input"};
            return false;
        }
    };
    struct NativePatch {
        Bytes header, metadata;
    };
    struct NativePayload {
        NativePayload() = default;
        NativePayload(NativePayload &&) noexcept = default;
        NativePayload(const NativePayload &) = delete;
        NativePayload &operator=(NativePayload &&other) noexcept {
            if (this != &other) {
                NativePayload retired(std::move(*this));
                cpu = std::move(other.cpu);
                charges = std::move(other.charges);
                header = std::move(other.header);
                metadata = std::move(other.metadata);
                body = std::move(other.body);
                body_prefix_blocks = std::move(other.body_prefix_blocks);
                metadata_blob_offset = other.metadata_blob_offset;
                source_changelist = other.source_changelist;
                directory_only = other.directory_only;
                body_delta_size = other.body_delta_size;
                patch = std::move(other.patch);
                leases = std::move(other.leases);
            }
            return *this;
        }
        /// @brief 自有封装及正文缓冲的共享预算；Catalog列表借用其外部准备额度。
        std::shared_ptr<memory::Budget> cpu;
        std::vector<std::shared_ptr<memory::Lease>> charges;
        bool charge(std::uint64_t bytes, diagnostics::Failure &failure) {
            if (!cpu || !bytes) {
                return true;
            }
            auto lease = std::make_shared<memory::Lease>();
            if (!cpu->reserve(bytes, *lease, failure)) {
                return false;
            }
            lease->observe(bytes);
            charges.push_back(std::move(lease));
            return true;
        }
        void settle() {
            std::uint64_t remaining = header.capacity() + metadata.capacity() + body.capacity() +
                body_prefix_blocks.capacity() * sizeof(iw_fastfile::Blocks::BlockOrigin);
            if (patch) {
                remaining += patch->header.capacity() + patch->metadata.capacity();
            }
            for (const auto &lease : charges) {
                const auto bytes = std::min(remaining, lease->bytes());
                lease->observe(bytes);
                lease->shrink(bytes);
                lease->retain();
                remaining -= bytes;
            }
        }
        Bytes header, metadata, body;
        /// @brief 无BODY差分时，正文前缀在base物理文件中的压缩块；容器区域基址已计入。
        std::vector<iw_fastfile::Blocks::BlockOrigin> body_prefix_blocks;
        std::size_t metadata_blob_offset = 0;
        /// @brief 通过元数据校验的有效目标 changelist，存在 FP 时取其目标头。
        std::uint32_t source_changelist = 0;
        /// @brief 仅准备独立目录；body 与 BODY delta 未读取，不声明内容核验完成。
        bool directory_only = false;
        /// @brief 已核验FP头声明的BODY delta解码字节数；零表示沿用FF正文，目录模式也保留。
        std::uint64_t body_delta_size = 0;
        std::optional<NativePatch> patch;
        // Keep all physical inputs stable through publication of derived results.
        std::vector<std::shared_ptr<const io::ReadOnlyFile>> leases;
        bool verify(diagnostics::Failure &operation_failure) const;
    };

    inline WireInput::WireInput(const NativePayload &payload)
        : prefix(payload.body), extent(payload.body.size()), source_changelist(payload.source_changelist) {}
    struct Region {
        std::shared_ptr<const io::ReadOnlyFile> file;
        std::uint64_t offset = 0, length = 0;
        bool directory_input = false;
        std::shared_ptr<memory::Budget> cpu;
        /// @brief 直接填充调用方区域，失败可能已写部分；不分配中转 vector。
        bool read_into(std::uint64_t at, std::span<std::uint8_t>, diagnostics::Failure &, std::stop_token = {}) const;
        bool read(std::uint64_t at,
            std::size_t length,
            Bytes &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token cancel = {}) const;
    };
    struct DecodedBlocks {
        Bytes bytes;
        std::uint64_t end = 0;
        std::size_t blocks = 0;
        std::vector<iw_fastfile::Blocks::BlockOrigin> prefix_origins;
    };
    /** @brief 为冻结物理区域创建共同分块读取器，来源和解码器随返回值保留。 */
    std::shared_ptr<iw_fastfile::Blocks> block_input(
        const Region &, std::uint64_t first, std::uint64_t size, const BlockDecoder &);
    bool decode_blocks(const Region &,
        std::uint64_t first,
        std::uint64_t output_size,
        const BlockDecoder &,
        DecodedBlocks &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel = {},
        std::uint64_t prefix_length = 0);
    /** @brief 已核验封装的正文位置；保留同一物理拥有者，metadata合成后仍可完成BODY。
     * @note first/size为base块流位置和解码长度，delta_first/delta_size仅描述FP正文差分。
     */
    struct BodySource {
        Region base;
        std::optional<Region> delta;
        std::uint64_t first = 0, size = 0, delta_first = 0, delta_size = 0;
    };
    /** @brief 从已打开区域核验头部并读取metadata，不读取BODY或重新打开文件。 */
    bool read_transport(const Region &base,
        const std::optional<Region> &patch,
        NativePayload &,
        BodySource &,
        diagnostics::Failure &,
        std::stop_token = {});
    bool u32(ByteSpan, std::size_t at, std::uint32_t &operation_output, diagnostics::Failure &operation_failure);
    bool u64(ByteSpan, std::size_t at, std::uint64_t &operation_output, diagnostics::Failure &operation_failure);
} // namespace qcodex::asset_readers::ff25::native::fastfile
