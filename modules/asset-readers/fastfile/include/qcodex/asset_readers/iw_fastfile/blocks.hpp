#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <cstdint>
#include <functional>
#include <mutex>
#include <span>
#include <stop_token>
#include <vector>
#include <unordered_map>
#include <optional>
#include <condition_variable>
#include <qcodex/memory/budget.hpp>

namespace qcodex::asset_readers::iw_fastfile {
    using Bytes = std::vector<std::uint8_t>;
    using ByteSpan = std::span<const std::uint8_t>;
    using BlockRead =
        std::function<bool(std::uint64_t, std::span<std::uint8_t>, diagnostics::Failure &, std::stop_token)>;
    using BlockDecode = std::function<bool(ByteSpan, std::span<std::uint8_t>, diagnostics::Failure &, std::stop_token)>;

    /** @brief FF24/25 共同的独立压缩块目录；索引只读描述符，跳过载荷不解压。
     * @note 目录推进与缓存发布分别保护，I/O 和解压不持缓存锁；同块在途请求合并，取消失败可由其他请求重试。
     * 只缓存最近触及的 8 MiB 块并登记真实拥有成本；显式回收可以释放缓存，活动输出由调用者拥有。
     */
    class Blocks final {
    public:
        /// @brief IW 块头允许的最大解压长度，单位为字节。
        static constexpr std::uint32_t maximum_decoded_block_bytes = 65536;

        struct Statistics {
            std::uint64_t descriptors = 0, decoded_blocks = 0, decoded_bytes = 0, requested_bytes = 0;
            std::uint64_t direct_blocks = 0, direct_bytes = 0, buffered_bytes = 0;
        };
        Blocks(std::uint64_t first,
            std::uint64_t size,
            std::uint64_t physical_size,
            BlockRead read,
            BlockDecode decode,
            std::shared_ptr<memory::Budget> budget = {},
            std::uint32_t packed_limit = UINT32_MAX);
        ~Blocks();
        bool read(std::uint64_t offset, std::size_t count, Bytes &, diagnostics::Failure &, std::stop_token = {});
        /** @brief 顺序填充调用者缓冲；未缓存的完整块直接解压，新增工作窗口最多保留一个部分块。
         * @param[out] output 失败时可能已写入部分字节，调用者须丢弃本次私有准备结果；不承诺回滚。
         * @note 输出不得别名本对象内部存储；块边界、输出长度及取消约定与read相同。
         */
        bool read_into(
            std::uint64_t offset, std::span<std::uint8_t> output, diagnostics::Failure &, std::stop_token = {});
        /// @brief 填充调用者缓冲并复用触及块；适合字段物化，失败可留下部分目标。
        bool read_cached_into(std::uint64_t offset,
            std::span<std::uint8_t> output,
            diagnostics::Failure &failure,
            std::stop_token stop = {}) {
            return transfer(offset, output, Retention::cached, failure, stop);
        }
        /// @brief 已索引的独立压缩块；文件偏移含12B块头，正文坐标指解压后范围。
        struct BlockOrigin {
            std::uint64_t body_offset, file_offset;
            std::uint32_t body_length;
            std::uint64_t file_length;
        };
        /// @brief 返回与正文前缀相交的已知块，无额外读取；调用者核验返回范围是否完整。
        std::vector<BlockOrigin> prefix_origins(std::uint64_t length) const;
        std::uint64_t end() const;
        Statistics statistics() const;
        /// @brief 把本对象尚未记录的工作量汇总交付给产品测量，不逐控制字段生成事件。
        void measure();

    private:
        struct Block {
            std::uint64_t physical, logical;
            std::uint32_t packed, unpacked;
        };
        /** @brief 压缩工作缓冲及物理窗口的拥有状态；各传输独占解码工作缓冲，物理窗口由来源共享。 */
        struct Workspace {
            memory::Lease charge, read_ahead_charge;
            Bytes bytes;
            std::uint64_t first = 0;
            std::size_t read_ahead = 65536;
        };
        mutable std::mutex physical_mutex;
        Workspace physical_window;
        bool window(Workspace &, std::uint64_t, std::size_t, std::size_t, diagnostics::Failure &, std::stop_token);
        bool locate(std::uint64_t, Block &, std::size_t &, Workspace &, diagnostics::Failure &, std::stop_token);
        enum class Retention {
            cached,
            sequential
        };

        bool transfer(std::uint64_t, std::span<std::uint8_t>, Retention, diagnostics::Failure &, std::stop_token);
        bool decode_block(const Block &, Workspace &, std::span<std::uint8_t>, diagnostics::Failure &, std::stop_token);
        std::uint64_t next, size, physical_size, indexed = 0;
        std::uint32_t packed_limit;
        BlockRead read_bytes;
        BlockDecode decode;
        mutable std::mutex mutex;
        mutable std::mutex index_mutex;
        std::timed_mutex indexing_mutex;
        std::vector<Block> blocks;
        struct Decoded {
            memory::Lease charge;
            Bytes bytes;
            std::uint64_t touched = 0;
            std::condition_variable_any changed;
            bool complete = false, succeeded = false, retain = false;
        };
        std::unordered_map<std::size_t, std::shared_ptr<Decoded>> decoded, pending;
        /// @brief 顺序读取的唯一部分块工作窗口；预算压力下可与范围缓存一起回收。
        std::optional<std::pair<std::size_t, std::shared_ptr<Decoded>>> boundary;
        std::uint64_t clock = 0;
        Statistics counters, reported;
        std::shared_ptr<memory::Budget> budget;
        memory::Reclaimer reclaimer;
    };
}
