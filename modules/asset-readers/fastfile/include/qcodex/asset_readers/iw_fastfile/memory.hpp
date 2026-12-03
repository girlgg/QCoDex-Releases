#pragma once
#include "blocks.hpp"
#include <array>
#include <deque>
#include <memory>
#include <map>

namespace qcodex::asset_readers::iw_fastfile {
    /** @brief 保存来源范围和稳定逻辑页；读取不拆分来源映射或搬动已借出的页。
     * @note 调用者串行使用，返回 span 借用本对象；写入只修改已物化页。
     * 跨页请求的连续结果保留至销毁，后续写入不追溯修改该连续快照。
     */
    class LogicalMemory final {
    public:
        using Read = std::function<bool(std::size_t, std::span<std::uint8_t>, diagnostics::Failure &)>;
        /// @brief 只读正文可从已有连续范围借用子范围，跨页时直接保存连续副本。
        enum class Backing {
            mutable_arena,
            read_only_source
        };
        explicit LogicalMemory(Read read = {}, Backing backing = Backing::mutable_arena)
            : read_source(std::move(read)), backing(backing) {}
        ~LogicalMemory();
        LogicalMemory(LogicalMemory &&) noexcept;
        LogicalMemory &operator=(LogicalMemory &&) noexcept;
        LogicalMemory(const LogicalMemory &) = delete;
        LogicalMemory &operator=(const LogicalMemory &) = delete;
        void bind(Read read) {
            read_source = std::move(read);
        }
        void reserve(std::size_t size);
        void source(std::size_t offset, std::size_t count, std::size_t physical);
        /// @brief 返回完整连续范围的原始正文位置，逻辑补丁和仅分配范围没有来源坐标。
        std::optional<std::size_t> source_offset(std::size_t offset, std::size_t count) const;
        bool read(std::size_t offset, std::size_t count, ByteSpan &, diagnostics::Failure &) const;
        /** @brief 填充调用者缓冲，不保留跨页副本；页写回与稳定视图仍由本对象拥有。
         * @param[out] output 失败可能已填部分字节，调用者丢弃本次私有结果。
         */
        bool read_into(std::size_t offset, std::span<std::uint8_t> output, diagnostics::Failure &) const;
        bool write(std::size_t offset, std::uint64_t value, std::size_t count, diagnostics::Failure &);
        /** @brief 向另一逻辑存储的未分配尾部复制来源映射及已物化字节，不读取其余来源数据。
         * @note 两者须绑定同一只读来源；复制后来源重绑定和字段写入互不影响。
         */
        bool copy_to(std::size_t offset,
            std::size_t count,
            LogicalMemory &destination,
            std::size_t destination_offset,
            diagnostics::Failure &) const;
        std::size_t size() const {
            return extent;
        }
        std::uint64_t retained_bytes() const;
        /// @brief 当前读取最多新增的稳定页与跨页快照字节；范围无效时返回零，由read报告错误。
        std::uint64_t read_growth(std::size_t offset, std::size_t count) const;

    private:
        static constexpr std::size_t page_size = 4096;
        struct Segment {
            std::size_t start = 0, count = 0, physical = 0;
        };
        struct Page {
            std::array<std::uint8_t, page_size> bytes{};
            std::array<std::uint64_t, page_size / 64> valid{};
            bool contains(std::size_t start, std::size_t count) const;
            void mark(std::size_t start, std::size_t count, bool value);
        };
        bool prepare(std::size_t, std::size_t, std::span<std::uint8_t>, diagnostics::Failure &) const;
        bool fill(Page &, std::size_t page_start, std::size_t start, std::size_t count, diagnostics::Failure &) const;
        bool copy_source(std::size_t offset, std::span<std::uint8_t>, diagnostics::Failure &) const;
        /** @brief 查找可借用的稳定快照；只读索引仅登记无其他范围完整覆盖的快照。 */
        ByteSpan snapshot(std::size_t offset, std::size_t count) const;
        Read read_source;
        Backing backing = Backing::mutable_arena;
        std::size_t extent = 0;
        std::vector<Segment> segments;
        mutable std::vector<std::unique_ptr<Page>> pages;
        mutable std::deque<Bytes> buffers;
        /// @brief 当前写入代次的跨页快照索引；旧快照继续保有，避免使已借用视图失效。
        mutable std::map<std::pair<std::size_t, std::size_t>, std::size_t> snapshots;
        /// @brief 已分配稳定页及跨页连续快照的字节成本，避免每次准入扫描全部逻辑页。
        mutable std::uint64_t stable_bytes = 0;
        mutable std::uint64_t reads = 0, materializations = 0, materialized_bytes = 0, hot_reads = 0;
        mutable Page *hot = nullptr;
        mutable std::size_t hot_index = 0;
    };
}
