#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include "bytes.hpp"
#include <qcodex/compression/oodle.hpp>
#include <qcodex/io/read_only_file.hpp>
#include <optional>
#include <qcodex/asset_readers/iw_fastfile/blocks.hpp>
namespace qcodex::asset_readers::ff24::native {
    struct DirectoryEntry {
        std::uint32_t kind = 0;
        std::uint64_t pointer = 0;
        std::size_t offset = 0;
    };
    /// @brief 本FF前缀内的原始表项。字节范围包含终止NUL，NULL项没有字符串范围。
    struct ScriptStringSlot {
        std::uint64_t pointer = 0;
        std::size_t offset = 0, length = 0;
        enum class State {
            null_slot,
            decoded,
            unsupported_encoding,
            unreadable
        } state = State::null_slot;
    };
    struct Directory {
        std::vector<std::optional<std::string>> scriptstrings;
        std::vector<ScriptStringSlot> scriptstring_slots;
        std::uint64_t scriptstring_array = 0;
        std::vector<DirectoryEntry> entries;
        std::size_t body_offset = 0, table_offset = 0, table_virtual = 0, stream15_end = 0;
    };
    /** @brief 拥有FF24有效正文及块输入；最终缓冲与范围缓存沿真实寿命分别计入共享预算。 */
    class Reader final {
    public:
        struct Statistics {
            bool directory_input = false;
            std::uint64_t blocks = 0, read_calls = 0, read_bytes = 0;
            std::uint64_t required_bytes = 0, read_ns = 0, decompress_ns = 0, append_ns = 0, patch_ns = 0;
        };

        /// @brief 共享块输入的累计工作量；只在实际读解压后短锁更新。
        struct Counters {
            std::mutex mutex;
            Statistics values;
        };
        /** @brief 可跨解析请求复用的有效正文；游标、可写逻辑页及取消状态仍属于各 Reader。 */
        struct Input {
            std::size_t size = 0;
            std::shared_ptr<iw_fastfile::Blocks> blocks;
            std::shared_ptr<Counters> counters;
            std::shared_ptr<const Bytes> patched_body, prefix;
            std::shared_ptr<const Directory> directory;
        };
        /// @brief 在完成目录准备后取得不可变输入；不共享本 Reader 的可变前缀或解析状态。
        std::shared_ptr<const Input> prepared_input(const Directory &directory);
        /// @brief 顺序准备正文前缀，直接填充新增尾部；失败不增加已完成的前缀长度。
        bool ensure(std::size_t required, diagnostics::Failure &operation_failure);
        /** @brief 只物化请求范围涉及的独立压缩块，跳过的正文不读取。 */
        bool read(std::size_t offset, std::size_t count, Bytes &, diagnostics::Failure &);
        /// @brief 直接读取到短期调用者缓冲，不保留额外连续副本。
        bool read_into(std::size_t offset, std::span<std::uint8_t>, diagnostics::Failure &);
        bool directory(Directory &operation_output, diagnostics::Failure &operation_failure);
        /// @brief 借用已准备前缀；ensure扩容或Reader销毁后须重新取得视图。
        ByteSpan bytes() const {
            if (effective_body) {
                return *effective_body;
            }
            if (zone_bytes.empty() && prepared && prepared->prefix) {
                return *prepared->prefix;
            }
            return zone_bytes;
        }
        /// @brief 转交已准备正文及同一预算租约，返回视图拥有字节直到最后消费者释放。
        std::shared_ptr<const Bytes> release_bytes() {
            if (effective_body) {
                return effective_body;
            }
            if (zone_bytes.empty() && prepared && prepared->prefix) {
                return prepared->prefix;
            }
            struct Body {
                memory::Lease charge;
                Bytes bytes;
            };
            auto retained = std::make_shared<Body>();
            zone_charge.retain();
            retained->charge = std::move(zone_charge);
            retained->bytes = std::move(zone_bytes);
            const auto *bytes = &retained->bytes;
            return {std::move(retained), bytes};
        }
        std::size_t zone_size() const {
            return native_zone_size;
        }
        bool patched() const {
            return bool(this->patch);
        }
        /// @brief 本 Reader 的逻辑需求与读取窗口内的同源块工作量；并发窗口的累计量不能解释为独占 CPU 时间。
        Statistics statistics() const;
        Reader(std::shared_ptr<const io::ReadOnlyFile> file,
            std::shared_ptr<const io::ReadOnlyFile> patch,
            const compression::Oodle &decoder,
            std::shared_ptr<memory::Budget> budget,
            std::stop_token cancel,
            bool directory_input = false,
            std::shared_ptr<const Input> prepared = {})
            : decoder(decoder.retain()), cancel(cancel), file(std::move(file)), patch(std::move(patch)),
              budget(std::move(budget)), prepared(std::move(prepared)) {
            read_statistics.directory_input = directory_input;
        }
        ~Reader();
        bool initialize(diagnostics::Failure &);
        /// @brief 已完成准备后不把旧请求的取消令牌带入后续字段读取；消费者仍在自身取消点检查。
        void finish_preparation() {
            cancel = {};
        }

    private:
        compression::Oodle decoder;
        std::stop_token cancel;
        std::shared_ptr<const io::ReadOnlyFile> file, patch;
        std::size_t native_zone_size = 0;
        std::shared_ptr<memory::Budget> budget;
        /// @brief 随实际正文缓冲存活的准入；缓冲释放后才归还，补丁结果沿同一Reader保留。
        memory::Lease zone_charge;
        Bytes zone_bytes;
        std::shared_ptr<iw_fastfile::Blocks> input;
        std::shared_ptr<const Bytes> effective_body;
        std::shared_ptr<const Input> prepared;
        Statistics read_statistics, initial_counters;
        std::shared_ptr<Counters> block_counters = std::make_shared<Counters>();
    };
} // namespace qcodex::asset_readers::ff24::native
