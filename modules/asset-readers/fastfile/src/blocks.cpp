#include <qcodex/asset_readers/iw_fastfile/blocks.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <algorithm>
#include <chrono>
#include <array>
#include <cstring>
#include <qcodex/measurement/scope.hpp>

namespace qcodex::asset_readers::iw_fastfile {
    Blocks::Blocks(std::uint64_t first,
        std::uint64_t size,
        std::uint64_t physical_size,
        BlockRead read,
        BlockDecode decode,
        std::shared_ptr<memory::Budget> budget,
        std::uint32_t packed_limit)
        : next(first), size(size), physical_size(physical_size), packed_limit(packed_limit),
          read_bytes(std::move(read)), decode(std::move(decode)), budget(std::move(budget)) {
        if (this->budget) {
            reclaimer = this->budget->reclaimer([this] {
                {
                    const std::unique_lock lock(mutex, std::try_to_lock);
                    if (lock.owns_lock()) {
                        decoded.clear();
                        boundary.reset();
                    }
                }
                const std::unique_lock physical_lock(physical_mutex, std::try_to_lock);
                if (physical_lock.owns_lock()) {
                    physical_window = {};
                }
            });
        }
    }
    Blocks::~Blocks() {
        measure();
    }
    std::vector<Blocks::BlockOrigin> Blocks::prefix_origins(std::uint64_t length) const {
        const std::lock_guard lock(index_mutex);
        std::vector<BlockOrigin> origins;
        for (const auto &block : blocks) {
            if (block.logical >= length) {
                break;
            }
            origins.push_back({block.logical, block.physical - 12, block.unpacked, std::uint64_t(block.packed) + 12});
        }
        return origins;
    }

    std::uint64_t Blocks::end() const {
        const std::lock_guard lock(index_mutex);
        return next;
    }
    Blocks::Statistics Blocks::statistics() const {
        const std::lock_guard lock(mutex);
        return counters;
    }
    void Blocks::measure() {
        const std::lock_guard lock(mutex);
        QCODEX_MEASURE_COUNT(FastFile::BlockDescriptors, counters.descriptors - reported.descriptors);
        QCODEX_MEASURE_COUNT(FastFile::DecodedBlocks, counters.decoded_blocks - reported.decoded_blocks);
        QCODEX_MEASURE_COUNT(FastFile::DecodedBytes, counters.decoded_bytes - reported.decoded_bytes);
        QCODEX_MEASURE_COUNT(FastFile::RequiredBytes, counters.requested_bytes - reported.requested_bytes);
        QCODEX_MEASURE_COUNT(FastFile::DirectDecodedBlocks, counters.direct_blocks - reported.direct_blocks);
        QCODEX_MEASURE_COUNT(FastFile::DirectDecodedBytes, counters.direct_bytes - reported.direct_bytes);
        QCODEX_MEASURE_COUNT(FastFile::BufferedDecodedBytes, counters.buffered_bytes - reported.buffered_bytes);
        reported = counters;
    }

    bool Blocks::window(Workspace &workspace,
        std::uint64_t at,
        std::size_t count,
        std::size_t read_ahead,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        if (at > physical_size || count > physical_size - at) {
            failure = {"invalid_fastfile", "Compressed range exceeds its frozen source"};
            return false;
        }
        if (at >= workspace.first && at - workspace.first <= workspace.bytes.size() &&
            count <= workspace.bytes.size() - (at - workspace.first)) {
            return true;
        }
        const auto length =
            static_cast<std::size_t>(std::min<std::uint64_t>(physical_size - at, std::max(count, read_ahead)));
        // 调用前已在锁外准备固定窗口的成本记录；大于窗口的单块另走直接范围读取。
        std::size_t kept = 0;
        if (at >= workspace.first && at - workspace.first < workspace.bytes.size()) {
            kept = std::min(length, workspace.bytes.size() - static_cast<std::size_t>(at - workspace.first));
        }
        const auto within = at - workspace.first;
        if (length > workspace.bytes.size()) {
            workspace.bytes.resize(length);
        }
        if (kept) {
            std::memmove(workspace.bytes.data(), workspace.bytes.data() + within, kept);
        }
        workspace.bytes.resize(length);
        workspace.first = at;
        if (!read_bytes(at + kept, std::span(workspace.bytes).subspan(kept), failure, stop)) {
            workspace.bytes.clear();
            return false;
        }
        workspace.charge.observe(workspace.bytes.capacity());
        return true;
    }
    bool Blocks::locate(std::uint64_t position,
        Block &output,
        std::size_t &ordinal,
        Workspace &workspace,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        const auto found = [&] {
            const std::lock_guard lock(index_mutex);
            if (position >= indexed) {
                return false;
            }
            ordinal = static_cast<std::size_t>(
                std::lower_bound(blocks.begin(), blocks.end(), position, [](const Block &entry, std::uint64_t at) {
                return entry.logical + entry.unpacked <= at;
            }) - blocks.begin());
            output = blocks[ordinal];
            return true;
        };
        if (found()) {
            return true;
        }
        if (budget && !workspace.read_ahead_charge &&
            !budget->reserve(256 * 1024, workspace.read_ahead_charge, failure)) {
            return false;
        }
        // 只有目录推进者串行读取可变长帧；已有目录查询与缓存不等待其 I/O。
        std::unique_lock indexing_lock(indexing_mutex, std::defer_lock);
        while (!indexing_lock.try_lock_for(std::chrono::milliseconds(10))) {
            if (stop.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            if (found()) {
                return true;
            }
        }
        while (!found()) {
            if (stop.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            // 同一时刻只有本推进者写入；end/statistics 等查询仍按短锁读取。
            const auto logical = indexed;
            auto at = next;
            // IW 每 512 个块描述符前的认证区保持原始物理布局。
            if (!blocks.empty() && (blocks.size() + 1) % 512 == 0) {
                if (at > UINT64_MAX - 0x4000) {
                    failure = {"invalid_fastfile", "Compressed block address overflows"};
                    return false;
                }
                at += 0x4000;
            }
            std::array<std::uint8_t, 12> descriptor;
            if (at > physical_size || descriptor.size() > physical_size - at) {
                failure = {"invalid_fastfile", "Compressed block descriptor exceeds its frozen source"};
                return false;
            }
            if (position - logical >= 65536) {
                // 跳往远处时只读头，不为未请求的载荷预读整段。
                if (!read_bytes(at, descriptor, failure, stop)) {
                    return false;
                }
            } else {
                const std::lock_guard physical_lock(physical_mutex);
                if (!physical_window.charge) {
                    physical_window.charge = std::move(workspace.read_ahead_charge);
                    physical_window.charge.retain();
                }
                if (!window(physical_window, at, descriptor.size(), workspace.read_ahead, failure, stop)) {
                    return false;
                }
                std::copy_n(physical_window.bytes.begin() + (at - physical_window.first),
                    descriptor.size(),
                    descriptor.begin());
            }
            const auto word = [&](std::size_t p) {
                std::uint32_t value = 0;
                for (std::size_t n = 0; n < 4; ++n) {
                    value |= std::uint32_t(descriptor[p + n]) << (8 * n);
                }
                return value;
            };
            const auto packed = word(0), unpacked = word(4);
            const auto padded = (std::uint64_t(packed) + 3) & ~std::uint64_t{3};
            if (word(8) || !packed || packed > packed_limit || !unpacked || unpacked > maximum_decoded_block_bytes ||
                unpacked > size - logical || padded > physical_size - at - descriptor.size()) {
                failure = {"invalid_fastfile", "Compressed block descriptor or output extent differs"};
                return false;
            }
            {
                const std::lock_guard lock(index_mutex);
                blocks.push_back({at + descriptor.size(), logical, packed, unpacked});
                indexed += unpacked;
                next = at + descriptor.size() + padded;
            }
            const std::lock_guard statistics_lock(mutex);
            ++counters.descriptors;
        }
        return true;
    }
    bool Blocks::decode_block(const Block &block,
        Workspace &workspace,
        std::span<std::uint8_t> output,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        if (budget && !budget->grow(workspace.charge, std::max<std::uint64_t>(256 * 1024, block.packed), failure)) {
            return false;
        }
        if (budget && !workspace.read_ahead_charge &&
            !budget->reserve(256 * 1024, workspace.read_ahead_charge, failure)) {
            return false;
        }
        workspace.bytes.resize(block.packed);
        if (block.packed > 256 * 1024) {
            if (!read_bytes(block.physical, workspace.bytes, failure, stop)) {
                return false;
            }
        } else {
            const std::lock_guard physical_lock(physical_mutex);
            if (!physical_window.charge) {
                physical_window.charge = std::move(workspace.read_ahead_charge);
                physical_window.charge.retain();
            }
            if (!window(physical_window, block.physical, block.packed, workspace.read_ahead, failure, stop)) {
                return false;
            }
            std::copy_n(physical_window.bytes.begin() + (block.physical - physical_window.first),
                block.packed,
                workspace.bytes.begin());
        }
        workspace.charge.observe(workspace.bytes.capacity());
        if (!decode(workspace.bytes, output, failure, stop)) {
            return false;
        }
        const std::lock_guard lock(mutex);
        ++counters.decoded_blocks;
        counters.decoded_bytes += block.unpacked;
        return true;
    }
    bool Blocks::read(
        std::uint64_t offset, std::size_t count, Bytes &output, diagnostics::Failure &failure, std::stop_token stop) {
        if (offset > size || count > size - offset) {
            failure = {"invalid_fastfile", "Requested range exceeds the effective FastFile body"};
            return false;
        }
        if (stop.stop_requested()) {
            failure = diagnostics::cancellation_failure();
            return false;
        }
        Bytes result(count);
        if (!transfer(offset, result, Retention::cached, failure, stop)) {
            return false;
        }
        output = std::move(result);
        return true;
    }
    bool Blocks::read_into(
        std::uint64_t offset, std::span<std::uint8_t> output, diagnostics::Failure &failure, std::stop_token stop) {
        return transfer(offset, output, Retention::sequential, failure, stop);
    }
    bool Blocks::transfer(std::uint64_t offset,
        std::span<std::uint8_t> output,
        Retention retention,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        if (offset > size || output.size() > size - offset) {
            failure = {"invalid_fastfile", "Requested range exceeds the effective FastFile body"};
            return false;
        }
        if (stop.stop_requested()) {
            failure = diagnostics::cancellation_failure();
            return false;
        }
        Workspace workspace;
        // 小字段不预读四个逻辑块的物理窗口；大范围继续合并连续块。
        workspace.read_ahead = output.size() > 65536 ? 256 * 1024 : 65536;
        {
            const std::lock_guard lock(mutex);
            counters.requested_bytes += output.size();
        }
        const auto end = offset + output.size();
        auto position = offset;
        while (position < end) {
            Block block;
            std::size_t ordinal;
            if (!locate(position, block, ordinal, workspace, failure, stop)) {
                return false;
            }
            const auto length = std::min(end, block.logical + block.unpacked) - position;
            const auto target = output.subspan(position - offset, length);
            std::shared_ptr<Decoded> available;
            bool owner = false;
            {
                std::unique_lock lock(mutex);
                if (const auto found = decoded.find(ordinal); found != decoded.end()) {
                    available = found->second;
                } else if (boundary && boundary->first == ordinal) {
                    available = boundary->second;
                } else if (const auto found = pending.find(ordinal); found != pending.end()) {
                    available = found->second;
                    available->retain |= retention == Retention::cached;
                    if (!available->changed.wait(lock, stop, [&] {
                        return available->complete;
                    })) {
                        failure = diagnostics::cancellation_failure();
                        return false;
                    }
                    if (!available->succeeded) {
                        continue;
                    }
                } else {
                    available = std::make_shared<Decoded>();
                    available->retain = retention == Retention::cached;
                    pending.emplace(ordinal, available);
                    owner = true;
                }
                available->touched = ++clock;
            }
            if (owner) {
                const bool direct =
                    retention == Retention::sequential && position == block.logical && length == block.unpacked;
                bool succeeded = false;
                try {
                    if (!budget || budget->reserve(block.unpacked + sizeof(Decoded) + 64, available->charge, failure)) {
                        if (!direct) {
                            available->bytes.resize(block.unpacked);
                        }
                        succeeded = decode_block(
                            block, workspace, direct ? target : std::span(available->bytes), failure, stop);
                    }
                    const std::lock_guard lock(mutex);
                    if (succeeded) {
                        if (direct) {
                            ++counters.direct_blocks;
                            counters.direct_bytes += block.unpacked;
                            // 同块等待者只在确实存在时取得独立副本，不借用调用者目标。
                            if (available->retain || available.use_count() > 2) {
                                available->bytes.assign(target.begin(), target.end());
                            }
                        } else {
                            counters.buffered_bytes += block.unpacked;
                        }
                        const auto retained = available->bytes.capacity() + sizeof(Decoded) + 64;
                        available->charge.observe(retained);
                        available->charge.shrink(retained);
                        available->charge.retain();
                        if (available->retain) {
                            // 复用 main 的 8 MiB 软缓存窗口；活动读者独立持有 shared_ptr。
                            while (decoded.size() >= 128) {
                                const auto oldest = std::ranges::min_element(decoded, {}, [](const auto &item) {
                                    return item.second->touched;
                                });
                                decoded.erase(oldest);
                            }
                            decoded[ordinal] = available;
                        } else if (!direct) {
                            boundary.emplace(ordinal, available);
                        }
                    }
                    available->succeeded = succeeded;
                    available->complete = true;
                    pending.erase(ordinal);
                    available->changed.notify_all();
                } catch (...) {
                    const std::lock_guard lock(mutex);
                    available->complete = true;
                    pending.erase(ordinal);
                    available->changed.notify_all();
                    throw;
                }
                if (!succeeded) {
                    return false;
                }
                if (direct) {
                    position += length;
                    continue;
                }
            }
            if (stop.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            std::copy_n(available->bytes.begin() + (position - block.logical), length, target.begin());
            if (retention == Retention::sequential && position + length == block.logical + block.unpacked) {
                const std::lock_guard lock(mutex);
                if (boundary && boundary->second == available) {
                    boundary.reset();
                }
            }
            position += length;
        }
        return true;
    }
}
