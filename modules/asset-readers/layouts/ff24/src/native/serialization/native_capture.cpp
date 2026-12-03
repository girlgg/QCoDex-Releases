#include <qcodex/localization/message.hpp>
// Addresses identify loader storage; portable relationships use physical block IDs and offsets.
#include "native_capture.hpp"
#include "source_state.hpp"
#include <deque>
#include <set>
namespace qcodex::asset_readers::ff24::native::serialization {
    bool Capture::captures_current() const {
        return !selected_records || !record || selected_records->contains(*record);
    }
    std::set<std::size_t> Capture::required_records(std::size_t ordinal, std::uint64_t header) const {
        std::set<std::size_t> required;
        std::deque<std::size_t> queue{ordinal};
        if (const auto root = origin(header, 1)) {
            queue.push_back(root->first);
        }
        while (!queue.empty()) {
            const auto current = queue.front();
            queue.pop_front();
            if (required.insert(current).second) {
                if (const auto found = record_edges.find(current); found != record_edges.end()) {
                    queue.insert(queue.end(), found->second.begin(), found->second.end());
                }
            }
        }
        return required;
    }
    std::optional<std::pair<std::size_t, std::size_t>> Capture::origin(std::uint64_t at, std::size_t length) const {
        auto found = origins.upper_bound(at);
        if (found == origins.begin()) {
            return {};
        }
        --found;
        const auto delta = at - found->first;
        const auto &value = found->second;
        if (delta > value.length || length > value.length - static_cast<std::size_t>(delta)) {
            return {};
        }
        return std::pair{value.block, value.offset + static_cast<std::size_t>(delta)};
    }
    bool Capture::bind(std::uint64_t at, Origin value, diagnostics::Failure &operation_failure) {
        std::uint64_t end;
        if (!checked_add(at, value.length, end, operation_failure)) {
            return false;
        }
        std::vector<std::pair<std::uint64_t, Origin>> overlaps;
        for (auto i = origins.lower_bound(at); i != origins.end() && i->first < end; ++i) {
            overlaps.push_back(*i);
        }
        auto before = origins.lower_bound(at);
        if (before != origins.begin()) {
            --before;
            std::uint64_t before_end;
            if (!checked_add(before->first, before->second.length, before_end, operation_failure)) {
                return false;
            }
            if (before_end > at) {
                overlaps.push_back(*before);
            }
        }
        for (const auto &[base, old] : overlaps) {
            origins.erase(base);
            if (base < at) {
                origins.insert_or_assign(base, Origin{old.block, old.offset, static_cast<std::size_t>(at - base)});
            }
            std::uint64_t old_end;
            if (!checked_add(base, old.length, old_end, operation_failure)) {
                return false;
            }
            if (old_end > end) {
                origins.insert_or_assign(end,
                    Origin{old.block,
                        old.offset + static_cast<std::size_t>(end - base),
                        static_cast<std::size_t>(old_end - end)});
            }
        }
        auto inserted = origins.insert_or_assign(at, value).first;
        if (inserted != origins.begin()) {
            auto previous = std::prev(inserted);
            if (previous->first + previous->second.length == inserted->first &&
                previous->second.block == inserted->second.block &&
                previous->second.offset + previous->second.length == inserted->second.offset) {
                previous->second.length += inserted->second.length;
                origins.erase(inserted);
                inserted = previous;
            }
        }
        const auto next = std::next(inserted);
        if (next != origins.end() && inserted->first + inserted->second.length == next->first &&
            inserted->second.block == next->second.block &&
            inserted->second.offset + inserted->second.length == next->second.offset) {
            inserted->second.length += next->second.length;
            origins.erase(next);
        }
        return true;
    }
    bool Capture::take(std::uint64_t at,
        std::optional<std::size_t> physical,
        std::size_t length,
        std::size_t stream,
        diagnostics::Failure &operation_failure) {
        if (!length) {
            return true;
        }
        if (planning) {
            const auto owner = record.value_or(SIZE_MAX);
            if (!bind(at, {owner, static_cast<std::size_t>(at), length}, operation_failure)) {
                return false;
            }
            std::uint64_t end;
            if (!checked_add(at, length, end, operation_failure)) {
                return false;
            }
            for (auto item = record_pending.lower_bound(at); item != record_pending.end() && item->first < end;) {
                for (const auto source : item->second) {
                    record_edges[source].insert(owner);
                }
                item = record_pending.erase(item);
            }
            return true;
        }
        if (!captures_current()) {
            return true;
        }
        std::size_t id = this->blocks.size(), offset = 0;
        // 正文读取会把同一连续声明拆成许多标量调用；相邻同源字节属于同一块。
        // 仅合并物理、逻辑、所属记录和流全部连续的读段，不丢弃早期记录的别名依赖。
        if (!blocks.empty() && at) {
            auto &previous = blocks.back();
            const auto tail = origin(at - 1, 1);
            const bool adjacent = tail && tail->first == blocks.size() - 1 && tail->second == previous.length - 1;
            std::uint64_t physical_end = 0;
            if (previous.physical &&
                !checked_add(*previous.physical, previous.length, physical_end, operation_failure)) {
                return false;
            }
            if (adjacent && previous.stream == stream && previous.record == record &&
                (physical && previous.physical && physical_end == *physical || !physical && !previous.physical)) {
                std::uint64_t combined;
                if (!checked_add(previous.length, length, combined, operation_failure)) {
                    return false;
                }
                id = blocks.size() - 1;
                offset = previous.length;
                previous.length = static_cast<std::size_t>(combined);
            }
        }
        if (id == blocks.size()) {
            if (blocks.size() >= 1'000'000) {
                operation_failure = diagnostics::Failure{"resource_limit",
                    qcodex::localization::message("message.native-capture.native_data_block_count_limit_exceeded")};
                return false;
            }
            blocks.push_back({physical, length, stream, record});
        }
        if (!bind(at, {id, offset, length}, operation_failure)) {
            return false;
        }

        std::uint64_t end;
        if (!checked_add(at, length, end, operation_failure)) {
            return false;
        }
        for (auto i = pending.lower_bound(at); i != pending.end() && i->first < end;) {
            for (const auto index : i->second) {
                auto &link = this->links[index];
                link.target = id;
                link.target_offset = offset + static_cast<std::size_t>(i->first - at);
                link.waiting.reset();
            }
            i = pending.erase(i);
        }
        return true;
    }
    bool Capture::copy(
        std::uint64_t source, std::uint64_t destination, std::size_t length, diagnostics::Failure &operation_failure) {
        if (!captures_current()) {
            return true;
        }
        const auto value = origin(source, length);
        if (planning && value) {
            record_edges[record.value_or(SIZE_MAX)].insert(value->first);
        }
        if (!value) {
            operation_failure = diagnostics::Failure{"invalid_fastfile",
                qcodex::localization::message(
                    "message.native-capture.registration_record_has_no_original_data_source")};
            return false;
        }
        return bind(destination, {value->first, value->second, length}, operation_failure);
    }
    bool Capture::write(std::uint64_t slot,
        std::uint64_t value,
        std::size_t width,
        bool future,
        diagnostics::Failure &operation_failure) {
        if (!captures_current()) {
            return true;
        }
        const auto source = origin(slot, width);
        if (planning && source) {
            const auto current = record.value_or(SIZE_MAX);
            if (source->first != current) {
                record_edges[source->first].insert(current);
            }
            const bool pointer = width == 8 &&
                ((value >= stream_base && value < source_stream_end) ||
                    (value >= heap_base && value < heap_base + source_range_limit));
            if (pointer) {
                const auto target = !future ? origin(value, 1) : std::nullopt;
                if (target) {
                    record_edges[source->first].insert(target->first);
                } else {
                    record_pending[value].push_back(source->first);
                }
            }
            return true;
        }
        if (!source) {
            return true;
        }
        if (this->links.size() >= 2'000'000) {
            operation_failure = diagnostics::Failure{"invalid_fastfile",
                qcodex::localization::message("message.native-capture.native_load_write_count_limit_exceeded")};
            return false;
        }
        const bool pointer = width == 8 &&
            ((value >= stream_base && value < source_stream_end) ||
                (value >= heap_base && value < heap_base + source_range_limit));
        const auto target = pointer && !future ? origin(value, 1) : std::nullopt;
        if (pointer && !target) {
            pending[value].push_back(this->links.size());
        }
        this->links.push_back({source->first,
            source->second,
            width,
            target ? std::optional{target->first} : std::nullopt,
            target ? target->second : 0,
            value,
            pointer,
            pointer && !target ? std::optional{value} : std::nullopt});
        return true;
    }
    void Capture::script_string_field(std::uint64_t at, std::uint32_t index) {
        if (!captures_current()) {
            return;
        }
        if (const auto field = origin(at, sizeof(index)); field && blocks[field->first].physical) {
            script_string_fields.push_back({field->first, field->second, index});
        }
    }

    bool Capture::range(std::uint64_t at,
        std::size_t length,
        std::pair<std::size_t, std::size_t> &operation_output,
        diagnostics::Failure &operation_failure) const {
        const auto value = origin(at, length);
        if (!value) {
            operation_failure = diagnostics::Failure{"invalid_fastfile",
                qcodex::localization::message("message.native-capture.native_payload_source_or_length_incomplete")};
            return false;
        }
        const auto physical = this->blocks[value->first].physical;
        if (!physical) {
            operation_failure = diagnostics::Failure{"invalid_fastfile",
                qcodex::localization::message(
                    "message.native-capture.runtime_zero_initialized_region_is_not_a_file_payload")};
            return false;
        }
        std::uint64_t start;
        if (!checked_add(*physical, value->second, start, operation_failure)) {
            return false;
        }
        operation_output = std::pair{static_cast<std::size_t>(start), length};
        return true;
    }
    std::optional<std::pair<std::size_t, std::size_t>> Capture::extent(std::uint64_t at) const {
        const auto value = origin(at, 1);
        if (!value) {
            return {};
        }
        const auto &block = this->blocks[value->first];
        if (!block.physical) {
            return {};
        }
        return std::pair{*block.physical + value->second, block.length - value->second};
    }
    std::pair<std::vector<std::pair<std::size_t, NativeBlock>>, std::vector<NativeLink>> Capture::finish(
        std::size_t ordinal, std::uint64_t header) && {
        // A later record can reuse the same scratch address. Forward links were
        // resolved when take observed their bytes, never against this final map.
        std::set<std::size_t> selected;
        std::deque<std::size_t> queue;
        if (const auto root = origin(header, 1)) {
            queue.push_back(root->first);
        }
        for (std::size_t id = 0; id < this->blocks.size(); ++id) {
            if (!this->blocks[id].record || this->blocks[id].record == ordinal) {
                queue.push_back(id);
            }
        }
        std::map<std::size_t, std::vector<std::size_t>> edges;
        for (const auto &link : this->links) {
            if (link.target) {
                edges[link.source].push_back(*link.target);
            }
        }
        while (!queue.empty()) {
            const auto id = queue.front();
            queue.pop_front();
            if (selected.insert(id).second) {
                if (const auto targets = edges.find(id); targets != edges.end()) {
                    queue.insert(queue.end(), targets->second.begin(), targets->second.end());
                }
            }
        }
        std::vector<NativeLink> selected_links;
        for (auto &link : this->links) {
            if (selected.contains(link.source)) {
                selected_links.push_back(std::move(link));
            }
        }
        std::vector<std::pair<std::size_t, NativeBlock>> selected_blocks;
        for (const auto id : selected) {
            selected_blocks.emplace_back(id, this->blocks[id]);
        }
        return {std::move(selected_blocks), std::move(selected_links)};
    }
} // namespace qcodex::asset_readers::ff24::native::serialization
