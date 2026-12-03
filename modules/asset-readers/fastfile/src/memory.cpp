#include <qcodex/asset_readers/iw_fastfile/memory.hpp>
#include <algorithm>
#include <utility>
#include <bit>
#include <qcodex/measurement/scope.hpp>

namespace qcodex::asset_readers::iw_fastfile {
    LogicalMemory::LogicalMemory(LogicalMemory &&other) noexcept {
        *this = std::move(other);
    }
    LogicalMemory &LogicalMemory::operator=(LogicalMemory &&other) noexcept {
        if (this != &other) {
            read_source = std::move(other.read_source);
            backing = other.backing;
            extent = std::exchange(other.extent, 0);
            segments = std::move(other.segments);
            pages = std::move(other.pages);
            buffers = std::move(other.buffers);
            snapshots = std::move(other.snapshots);
            stable_bytes = std::exchange(other.stable_bytes, 0);
            reads = std::exchange(other.reads, 0);
            materializations = std::exchange(other.materializations, 0);
            materialized_bytes = std::exchange(other.materialized_bytes, 0);
            hot_reads = std::exchange(other.hot_reads, 0);
            hot = std::exchange(other.hot, nullptr);
            hot_index = std::exchange(other.hot_index, 0);
        }
        return *this;
    }
    LogicalMemory::~LogicalMemory() {
        QCODEX_MEASURE_COUNT(FastFile::LogicalHotReads, hot_reads);
        QCODEX_MEASURE_COUNT(FastFile::LogicalReads, reads);
        QCODEX_MEASURE_COUNT(FastFile::LogicalMaterializations, materializations);
        QCODEX_MEASURE_COUNT(FastFile::LogicalMaterializedBytes, materialized_bytes);
    }
    bool LogicalMemory::Page::contains(std::size_t start, std::size_t count) const {
        while (count) {
            const auto bit = start % 64;
            const auto length = std::min(count, 64 - bit);
            const auto mask = (UINT64_MAX >> (64 - length)) << bit;
            if ((valid[start / 64] & mask) != mask) {
                return false;
            }
            start += length;
            count -= length;
        }
        return true;
    }
    void LogicalMemory::Page::mark(std::size_t start, std::size_t count, bool value) {
        while (count) {
            const auto bit = start % 64;
            const auto length = std::min(count, 64 - bit);
            const auto mask = (UINT64_MAX >> (64 - length)) << bit;
            if (value) {
                valid[start / 64] |= mask;
            } else {
                valid[start / 64] &= ~mask;
            }
            start += length;
            count -= length;
        }
    }
    void LogicalMemory::reserve(std::size_t size) {
        extent = std::max(extent, size);
        pages.resize(extent / page_size + (extent % page_size != 0));
    }
    void LogicalMemory::source(std::size_t offset, std::size_t count, std::size_t physical) {
        if (!count) {
            return;
        }
        const auto end = offset + count;
        snapshots.clear();
        reserve(end);
        if (segments.empty() || offset >= segments.back().start + segments.back().count) {
            if (!segments.empty() && offset == segments.back().start + segments.back().count &&
                physical == segments.back().physical + segments.back().count) {
                segments.back().count += count;
            } else {
                segments.push_back({offset, count, physical});
            }
        } else {
            // 只有真实来源重绑定才覆盖 provenance；普通字段读取保持其不变。
            std::vector<Segment> replaced;
            replaced.reserve(segments.size() + 2);
            for (const auto &part : segments) {
                const auto part_end = part.start + part.count;
                if (part_end <= offset || part.start >= end) {
                    replaced.push_back(part);
                } else {
                    if (part.start < offset) {
                        replaced.push_back({part.start, offset - part.start, part.physical});
                    }
                    if (part_end > end) {
                        replaced.push_back({end, part_end - end, part.physical + end - part.start});
                    }
                }
            }
            replaced.push_back({offset, count, physical});
            std::ranges::sort(replaced, {}, &Segment::start);
            segments = std::move(replaced);
        }
        for (auto position = offset; position < end;) {
            const auto index = position / page_size, within = position % page_size;
            const auto length = std::min(end - position, page_size - within);
            if (pages[index]) {
                pages[index]->mark(within, length, false);
            }
            position += length;
        }
    }
    std::optional<std::size_t> LogicalMemory::source_offset(std::size_t offset, std::size_t count) const {
        auto next = std::ranges::upper_bound(segments, offset, {}, &Segment::start);
        if (next == segments.begin()) {
            return {};
        }
        const auto &segment = *std::prev(next);
        const auto relative = offset - segment.start;
        if (relative >= segment.count || count > segment.count - relative) {
            return {};
        }
        return segment.physical + relative;
    }
    bool LogicalMemory::copy_source(
        std::size_t offset, std::span<std::uint8_t> output, diagnostics::Failure &failure) const {
        std::ranges::fill(output, 0);
        const auto end = offset + output.size();
        auto at = std::ranges::upper_bound(segments, offset, {}, &Segment::start);
        if (at != segments.begin()) {
            --at;
        }
        for (; at != segments.end() && at->start < end; ++at) {
            const auto first = std::max(offset, at->start), last = std::min(end, at->start + at->count);
            if (first >= last) {
                continue;
            }
            if (!read_source(at->physical + first - at->start, output.subspan(first - offset, last - first), failure)) {
                return false;
            }
        }
        return true;
    }
    bool LogicalMemory::fill(
        Page &page, std::size_t page_start, std::size_t start, std::size_t count, diagnostics::Failure &failure) const {
        if (page.contains(start, count)) {
            return true;
        }
        const auto end = std::min({page_size, extent - page_start, std::max(start + count, start + 256)});
        auto position = start;
        while (position < end) {
            if (page.contains(position, 1)) {
                ++position;
                continue;
            }
            const auto first = position++;
            while (position < end && !page.contains(position, 1)) {
                ++position;
            }
            if (!copy_source(page_start + first, std::span(page.bytes).subspan(first, position - first), failure)) {
                return false;
            }
            page.mark(first, position - first, true);
            ++materializations;
            materialized_bytes += position - first;
        }
        return true;
    }
    bool LogicalMemory::prepare(std::size_t offset,
        std::size_t count,
        std::span<std::uint8_t> destination,
        diagnostics::Failure &failure) const {
        ++reads;
        if (offset > extent || count > extent - offset) {
            failure = {"invalid_fastfile", "Serialization reads an unallocated logical range"};
            return false;
        }
        std::size_t copied = 0;
        while (copied < count) {
            const auto index = (offset + copied) / page_size, within = (offset + copied) % page_size;
            const auto length = std::min(count - copied, page_size - within);
            if (hot && hot_index == index) {
                ++hot_reads;
            } else {
                if (!pages[index]) {
                    pages[index] = std::make_unique<Page>();
                    stable_bytes += sizeof(Page);
                }
                hot = pages[index].get();
                hot_index = index;
            }
            if (!fill(*hot, index * page_size, within, length, failure)) {
                return false;
            }
            if (!destination.empty()) {
                std::copy_n(hot->bytes.begin() + within, length, destination.begin() + copied);
            }
            copied += length;
        }
        return true;
    }
    bool LogicalMemory::read_into(
        std::size_t offset, std::span<std::uint8_t> output, diagnostics::Failure &failure) const {
        return prepare(offset, output.size(), output, failure);
    }
    ByteSpan LogicalMemory::snapshot(std::size_t offset, std::size_t count) const {
        if (backing == Backing::mutable_arena) {
            if (const auto found = snapshots.find({offset, count}); found != snapshots.end()) {
                return buffers[found->second];
            }
            return {};
        }
        const auto next = snapshots.upper_bound({offset, SIZE_MAX});
        if (next != snapshots.begin()) {
            const auto &[key, buffer] = *std::prev(next);
            const auto within = offset - key.first;
            if (within < key.second && count <= key.second - within) {
                return ByteSpan(buffers[buffer]).subspan(within, count);
            }
        }
        return {};
    }

    bool LogicalMemory::read(
        std::size_t offset, std::size_t count, ByteSpan &output, diagnostics::Failure &failure) const {
        if (offset > extent || count > extent - offset) {
            failure = {"invalid_fastfile", "Serialization reads an unallocated logical range"};
            return false;
        }
        if (const auto existing = snapshot(offset, count); !existing.empty()) {
            output = existing;
            return true;
        }
        if (count <= page_size - offset % page_size) {
            if (!prepare(offset, count, {}, failure)) {
                return false;
            }
            output = count ? ByteSpan(pages[offset / page_size]->bytes).subspan(offset % page_size, count) : ByteSpan{};
            return true;
        }
        Bytes joined(count);
        if (backing == Backing::read_only_source) {
            ++reads;
            const auto physical = source_offset(offset, count);
            if (!(physical ? read_source(*physical, joined, failure) : copy_source(offset, joined, failure))) {
                return false;
            }
            QCODEX_MEASURE_COUNT(FastFile::ReadOnlyLogicalSnapshotBytes, count);
        } else if (!read_into(offset, joined, failure)) {
            return false;
        }
        const auto key = std::pair(offset, count);
        const auto index_cost = sizeof(key) + sizeof(std::size_t) + 48;
        buffers.push_back(std::move(joined));
        stable_bytes += sizeof(Bytes) + buffers.back().capacity();
        const auto entry = snapshots.emplace(key, buffers.size() - 1).first;
        stable_bytes += index_cost;
        if (backing == Backing::read_only_source) {
            // 只移除冗余索引。更早返回的 span 仍借用 buffers 中原来的各自字节。
            const auto end = offset + count;
            auto current = snapshots.lower_bound({offset, 0});
            while (current != snapshots.end() && current->first.first < end) {
                if (current == entry) {
                    ++current;
                } else if (current->first.first + current->first.second <= end) {
                    current = snapshots.erase(current);
                    stable_bytes -= index_cost;
                } else {
                    break;
                }
            }
        }
        QCODEX_MEASURE_COUNT(FastFile::LogicalSnapshotBytes, count);
        output = buffers.back();
        return true;
    }
    bool LogicalMemory::write(
        std::size_t offset, std::uint64_t value, std::size_t count, diagnostics::Failure &failure) {
        if (backing == Backing::read_only_source) {
            failure = {"invalid_fastfile", "Cannot write to a read-only logical source"};
            return false;
        }
        if (count > sizeof(value)) {
            failure = {"invalid_fastfile", "Invalid logical scalar width"};
            return false;
        }
        if (!prepare(offset, count, {}, failure)) {
            return false;
        }
        snapshots.clear();
        for (std::size_t n = 0; n < count; ++n) {
            const auto at = offset + n;
            pages[at / page_size]->bytes[at % page_size] = static_cast<std::uint8_t>(value >> (8 * n));
        }
        return true;
    }
    std::uint64_t LogicalMemory::read_growth(std::size_t offset, std::size_t count) const {
        if (!count || offset > extent || count > extent - offset || !snapshot(offset, count).empty()) {
            return 0;
        }
        const auto first = offset / page_size;
        const auto last = (offset + count - 1) / page_size;
        std::uint64_t bytes = first == last ? 0 : sizeof(Bytes) + count + 80;
        if (bytes && backing == Backing::read_only_source) {
            return bytes;
        }
        for (auto index = first; index <= last; ++index) {
            if (!pages[index]) {
                bytes += sizeof(Page);
            }
        }
        return bytes;
    }
    bool LogicalMemory::copy_to(std::size_t offset,
        std::size_t count,
        LogicalMemory &destination,
        std::size_t destination_offset,
        diagnostics::Failure &failure) const {
        if (&destination == this || destination.backing == Backing::read_only_source || offset > extent ||
            count > extent - offset || destination_offset < destination.extent ||
            count > std::size_t(-1) - destination_offset) {
            failure = {"invalid_fastfile", "Logical snapshot exceeds its allocated source or destination tail"};
            return false;
        }
        destination.reserve(destination_offset + count);
        const auto end = offset + count;
        auto segment = std::ranges::upper_bound(segments, offset, {}, &Segment::start);
        if (segment != segments.begin()) {
            --segment;
        }
        for (; segment != segments.end() && segment->start < end; ++segment) {
            const auto first = std::max(offset, segment->start);
            const auto last = std::min(end, segment->start + segment->count);
            if (first < last) {
                destination.source(
                    destination_offset + first - offset, last - first, segment->physical + first - segment->start);
            }
        }
        // 原生修复过的指针和已读取控制字段随头保留；未读字节继续指向有效 FF/FP 正文。
        for (auto position = offset; position < end;) {
            const auto page_index = position / page_size;
            const auto word_end = std::min(end, (position / 64 + 1) * 64);
            const auto *page = pages[page_index].get();
            if (!page) {
                position = word_end;
                continue;
            }
            const auto bits = page->valid[(position % page_size) / 64] >> (position % 64);
            if (!(bits & 1)) {
                position += std::min(word_end - position, std::size_t(std::countr_zero(bits)));
                continue;
            }
            auto copied = std::min(word_end - position, std::size_t(std::countr_one(bits)));
            while (copied) {
                const auto target = destination_offset + position - offset;
                const auto target_page = target / page_size;
                const auto within = target % page_size;
                const auto length = std::min(copied, page_size - within);
                if (!destination.pages[target_page]) {
                    destination.pages[target_page] = std::make_unique<Page>();
                    destination.stable_bytes += sizeof(Page);
                }
                auto &output = *destination.pages[target_page];
                std::copy_n(page->bytes.begin() + position % page_size, length, output.bytes.begin() + within);
                output.mark(within, length, true);
                position += length;
                copied -= length;
            }
        }
        return true;
    }

    std::uint64_t LogicalMemory::retained_bytes() const {
        std::uint64_t bytes = sizeof(*this) + segments.capacity() * sizeof(Segment) + pages.capacity() * sizeof(void *);
        return bytes + stable_bytes;
    }
}
