#include <qcodex/localization/message.hpp>
#include "zone.hpp"
#include <algorithm>
#include <atomic>
#include <cstring>
#include <format>
#include <qcodex/measurement/scope.hpp>

namespace qcodex::asset_readers::ff25::native::fastfile::zone {
    namespace {
        std::atomic<std::uint64_t> next_owner{1};
        constexpr std::uint8_t stream_kinds[16] = {2, 3, 3, 3, 3, 3, 3, 0, 0, 0, 2, 0, 0, 0, 0, 0};
        constexpr std::uint64_t alignments[16] = {16, 32, 32, 128, 64, 64, 256, 64, 64, 64, 64, 128, 64, 64, 256, 128};
    } // namespace
    Context::Context(WireInput source,
        std::vector<std::shared_ptr<const Session>> chain,
        std::stop_token stop,
        bool directory_only,
        AssetHeaderReader asset_headers)
        : input(source), cancel(stop), previous(std::move(chain)), asset_headers(std::move(asset_headers)),
          directory_only(directory_only) {}

    bool Context::initialize(diagnostics::Failure &operation_failure) {
        QCODEX_MEASURE_SCOPE(Ff25::Native::InitializeContext);
        auto owner = next_owner.load(std::memory_order_relaxed);
        do {
            if (owner == UINT64_MAX) {
                operation_failure = diagnostics::Failure{
                    "resource_limit", qcodex::localization::message("message.context.zone_session_identity_exhausted")};
                return false;
            }
        } while (!next_owner.compare_exchange_weak(owner, owner + 1, std::memory_order_relaxed));
        data.owner = owner;
        physical_limit = input.size();
        if (!check(operation_failure)) {
            return false;
        }

        std::set<std::uint64_t> owners;
        for (const auto &session : previous) {
            if (!session || !owners.insert(session->data.owner).second) {
                operation_failure = failure(0x235b4c0,
                    0,
                    "invalid_input",
                    qcodex::localization::message(
                        "message.context.previous_session_appears_twice_or_is_null_in_load_chain"));
                return false;
            }
        }
        return import_previous_pools(operation_failure);
    }
    void Context::restore_directory(const Context &prepared) {
        QCODEX_MEASURE_SCOPE(Ff25::Native::RestoreDirectory);
        const auto owner = data.owner;
        const auto source = input;
        const auto stop = cancel;
        *this = prepared;
        input = source;
        cancel = stop;
        const auto previous_owner = data.owner;
        data.owner = owner;
        const auto remap = [&](View &view) {
            if (view.owner == previous_owner) {
                view.owner = owner;
            }
        };
        for (auto &[_, targets] : data.bindings) {
            for (auto &target : targets) {
                remap(target);
            }
        }
        for (auto &view : data.script_strings) {
            remap(view);
        }
        for (auto &[_, view] : data.name_pool) {
            remap(view);
        }
        for (auto &[_, shared] : data.shared_cache) {
            if (shared.object) {
                remap(*shared.object);
            }
        }
    }
    diagnostics::Failure Context::failure(
        std::uint32_t rva, std::size_t at, const char *code, localization::Text message) const {
        auto detail = qcodex::localization::message("message.context.kind_ordinal_rva_0x_field_0x_cursor_0x",
            {message,
                kind == UINT32_MAX ? std::string("unmapped") : std::to_string(kind),
                ordinal,
                std::format("{:x}", rva),
                std::format("{:x}", at),
                std::format("{:x}", cursor)});
        if (!asset_stack.empty()) {
            const auto &header = data.assets[asset_stack.back()].header;
            if (header) {
                detail += std::format(" [header_bytes=0x{:x}]", header->size);
            }
        }
        return diagnostics::Failure{code, std::move(detail)};
    }
    bool Context::import_previous_pools(diagnostics::Failure &operation_failure) {
        QCODEX_MEASURE_SCOPE(Ff25::Native::ImportPreviousPools);
        if (previous.empty()) {
            return true;
        }
        const auto &last = previous.back()->data;
        if (last.state_gap) {
            data.state_gap = last.state_gap;
        }
        data.state_key_gaps = last.state_key_gaps;
        data.shared_unbounded_gap = last.shared_unbounded_gap;
        data.registry_unbounded_gap = last.registry_unbounded_gap;
        data.verified_shared = last.verified_shared;
        data.unverified_allocations = last.unverified_allocations;
        for (const auto &[key, entry] : last.shared_cache) {
            if (!check(operation_failure)) {
                return false;
            }

            if (entry.object) {
                ByteSpan validation;
                if (!bytes(*entry.object, validation, operation_failure)) {
                    return false;
                }
            }
            data.shared_cache.emplace(key, entry);
            previous_cache.insert(key);
        }
        return true;
    }
    bool Context::gap_affected(StateKeySpace space,
        std::uint64_t token,
        std::size_t first,
        const localization::Text *&reason,
        diagnostics::Failure &operation_failure,
        std::optional<std::uint32_t> registry_kind) const {
        auto limit = data.state_key_gaps.size();
        if (space == StateKeySpace::names) {
            if (const auto registered = data.name_gap_limits.find(token); registered != data.name_gap_limits.end()) {
                limit = registered->second;
            }
        }
        auto &proof = gap_proofs[{space, token, first, registry_kind}];
        if (proof.gap_count >= first && proof.gap_count <= limit &&
            (!proof.gap_count || data.state_key_gaps[proof.gap_count - 1] == proof.tail.lock())) {
            if (proof.affected) {
                reason = &data.state_key_gaps[proof.gap_count - 1]->reason;
                return true;
            }
            first = proof.gap_count;
        }
        auto block = std::ranges::lower_bound(gap_blocks, first, {}, &GapBlock::first);
        for (std::size_t n = first; n < limit; ++n) {
            if (!check(operation_failure)) {
                return false;
            }
            if (block != gap_blocks.end() && block->first == n) {
                const auto &group = *block++;
                if (group.filter->excludes(token)) {
                    n += GapFilter::width - 1;
                    continue;
                }
            }
            const auto &gap = data.state_key_gaps[n];
            if (gap->contains(token, space, registry_kind)) {
                proof = {n + 1, gap, true};
                reason = &gap->reason;
                return true;
            }
        }
        proof = {limit, limit ? data.state_key_gaps[limit - 1] : std::weak_ptr<const StateKeyGap>{}, false};
        reason = nullptr;
        return true;
    }
    bool Context::require_state(std::string_view name_space,
        std::uint64_t token,
        diagnostics::Failure &operation_failure,
        std::optional<std::size_t> field) const {
        const auto unresolved = [&](localization::Text reason) {
            return failure(0,
                field.value_or(pending ? pending->field : 0),
                "dependency_unresolved",
                qcodex::localization::message("message.context.unverified_state_dependency",
                    {name_space, std::format("{:016x}", token), reason}));
        };
        // Both pools retain the first registration. A gap cannot replace an
        // established immutable value; it can hide an earlier registration of a
        // new token, or materialize an allocation that was still writable.
        if (name_space == "name_pool" && data.verified_names.contains(token)) {
            const auto found = data.name_pool.find(token);
            if (found != data.name_pool.end() &&
                !data.unverified_allocations.contains({found->second.owner, found->second.allocation})) {
                return true;
            }
            if (found != data.name_pool.end()) {
                operation_failure = unresolved(data.state_gap.value_or("mutable name storage"));
                return false;
            }
        }
        if (name_space == "name_pool") {
            if (const auto missing = data.unverified_names.find(token); missing != data.unverified_names.end()) {
                operation_failure = unresolved(missing->second);
                return false;
            }
        }
        if (name_space == "name_pool" && data.name_gap && token <= token_mask) {
            const auto found = data.name_pool.find(token);
            if (found != data.name_pool.end()) {
                const auto view = found->second;
                bool immutable = !data.unverified_allocations.contains({view.owner, view.allocation}) &&
                    !data.default_clones.contains(view);
                bool owned = view.owner == data.owner;
                for (const auto &session : previous) {
                    if (session->owns(view)) {
                        owned = true;
                        immutable = immutable && session->storage_verified(view) &&
                            !session->storage().default_clones.contains(view);
                    }
                }
                if (owned && immutable) {
                    if (data.registry_unbounded_gap && !data.name_gap_limits.contains(token)) {
                        operation_failure = unresolved(*data.registry_unbounded_gap);
                        return false;
                    }
                    // Name registration uses the literal reference's low60 token.
                    // 八种 low63 形式的并集就是全部 byte 窗口的 low60 投影；
                    // 一次精确搜索保留相同证明，不推测字段对齐、tag 或私有布局。
                    const localization::Text *reason;
                    if (!gap_affected(StateKeySpace::names, token, 0, reason, operation_failure)) {
                        return false;
                    }
                    if (reason) {
                        operation_failure = unresolved(*reason);
                        return false;
                    }
                    return true;
                }
            }
        }
        if (name_space == "shared_cache" && data.verified_shared.contains(token)) {
            const auto found = data.shared_cache.find(token);
            if (found != data.shared_cache.end() && found->second.object &&
                !data.unverified_allocations.contains(
                    {found->second.object->owner, found->second.object->allocation})) {
                return true;
            }
        }
        if (name_space == "shared_cache" && !data.shared_cache.contains(token)) {
            if (data.shared_unbounded_gap) {
                operation_failure = unresolved(*data.shared_unbounded_gap);
                return false;
            }
            const localization::Text *reason;
            if (!gap_affected(StateKeySpace::shared, token, 0, reason, operation_failure)) {
                return false;
            }
            if (reason) {
                operation_failure = unresolved(*reason);
                return false;
            }
            return true;
        }
        const auto &gap = name_space == "name_pool" ? data.name_gap : data.state_gap;
        if (gap) {
            operation_failure = unresolved(*gap);
            return false;
        }
        return true;
    }
    bool Context::state_barrier(localization::Text reason,
        diagnostics::Failure &operation_failure,
        bool local_names,
        std::optional<ByteSpan> serialized,
        std::uint64_t root_key,
        std::optional<std::pair<std::uint32_t, std::uint64_t>> root_registration,
        std::shared_ptr<const StateKeyGap> replay) {
        QCODEX_MEASURE_SCOPE(Ff25::Native::PreserveStateEvidence);
        if (local_names && !data.name_gap) {
            data.name_gap = reason;
        }
        if (!data.state_gap) {
            data.state_gap = reason;
        }
        if (!data.shared_unbounded_gap || !data.registry_unbounded_gap) {
            // 仅同一名称闭包、同一目录序号可传入旧证据。重新执行屏障和计费，不继承登记状态。
            if (replay && replay->retained_bytes() <= max_session - allocated) {
                allocated += replay->retained_bytes();
                data.state_key_gaps.push_back(std::move(replay));
            } else if (!serialized) {
                if (!data.shared_unbounded_gap) {
                    data.shared_unbounded_gap = reason;
                }
                if (!data.registry_unbounded_gap) {
                    data.registry_unbounded_gap = reason;
                }
            } else {
                // 原始证据独占保留；不预建八倍体积的逐 byte qword 数组。
                // 负筛只排除不可能的 token，命中仍以原始窗口和各自掩码精确比较。
                const auto bytes = *serialized;
                const auto windows = bytes.size() >= 8 ? bytes.size() - 7 : 0;
                // 名称闭包中的原生 walker 会先后查询大量共享、注册和名称键。
                // 在 BODY 三倍工作区内复用同一负筛；大型输入仍保留原来的精确扫描路径。
                const bool eager_filter = !source_request_names || input.size() <= max_session / 3;
                const auto filter_bytes =
                    eager_filter ? std::bit_ceil(std::max(std::size_t{4}, (windows + 7) / 8)) * 8 : 0;
                const auto cost = sizeof(StateKeyGap) + bytes.size() + filter_bytes;
                if (cost > max_session - this->allocated) {
                    if (!data.shared_unbounded_gap) {
                        data.shared_unbounded_gap = reason;
                    }
                    if (!data.registry_unbounded_gap) {
                        data.registry_unbounded_gap = reason;
                    }
                } else {
                    auto gap = std::make_shared<StateKeyGap>();
                    gap->reason = reason;
                    if (!gap->prepare(bytes,
                            root_key,
                            max_session - this->allocated,
                            operation_failure,
                            cancel,
                            root_registration,
                            eager_filter,
                            input.model_layouts.get())) {
                        return false;
                    }
                    this->allocated += gap->retained_bytes();
                    data.state_key_gaps.push_back(std::move(gap));
                }
            }
        }
        data.state_floor = completed_assets;
        for (const auto &[token, entry] : data.shared_cache) {
            if (entry.object && (!entry.loaded || !data.verified_shared.contains(token)) &&
                !data.unverified_allocations.contains({entry.object->owner, entry.object->allocation})) {
                edit(data.unverified_allocations, {entry.object->owner, entry.object->allocation}) = true;
            }
        }
        return true;
    }
    bool Context::begin_unit(diagnostics::Failure &operation_failure) {
        if (this->transaction || pending || !asset_stack.empty()) {
            operation_failure = failure(0, 0, "initialization_defect", "Native unit transaction is not closed");
            return false;
        }
        unit_fields.clear();
        unit_structures.clear();
        unit_layouts.clear();
        unit_initializations.clear();
        unit_allocations = data.allocations.size();
        unit_assets = data.assets.size();
        unit_bytes = this->allocated;
        unit_completed = completed_assets;
        unit_reference_depth = reference_depth;
        unit_cursor = cursor;
        unit_state_floor = data.state_floor;
        unit_state_gap = data.state_gap;
        unit_name_gap = data.name_gap;
        unit_shared_key_gaps = data.state_key_gaps.size();
        unit_shared_unbounded_gap = data.shared_unbounded_gap;
        unit_registry_unbounded_gap = data.registry_unbounded_gap;
        unit_registry_overwritten = false;
        if (data.native) {
            unit_spans = data.native->spans.size();
            unit_aliases = data.native->aliases.size();
            unit_capture_suspended = data.native->suspended;
        }
        this->transaction = true;
        return true;
    }
    void Context::commit_unit() {
        this->transaction = false;
        if (capture_fields) {
            data.observed_fields.merge(unit_fields);
            data.observed_structures.merge(unit_structures);
            // 共享父视图可在不同读取单元中补充不同偏移，保留先前已经提交的字段。
            for (auto &[parent, fields] : unit_structures) {
                data.observed_structures.at(parent).merge(fields);
            }
            data.observed_layouts.merge(unit_layouts);
            data.observed_initializations.merge(unit_initializations);
        }
        undo.clear();
        registry_undo.clear();
    }
    void Context::rollback_unit() {
        this->transaction = false;
        unit_fields.clear();
        unit_structures.clear();
        unit_layouts.clear();
        unit_initializations.clear();
        for (auto it = undo.rbegin(); it != undo.rend(); ++it) {
            (*it)();
        }
        undo.clear();
        data.allocations.resize(unit_allocations);
        data.assets.resize(unit_assets);
        this->allocated = unit_bytes;
        completed_assets = unit_completed;
        reference_depth = unit_reference_depth;
        cursor = unit_cursor;
        data.state_floor = unit_state_floor;
        data.state_gap = unit_state_gap;
        data.name_gap = unit_name_gap;
        data.state_key_gaps.resize(unit_shared_key_gaps);
        data.shared_unbounded_gap = unit_shared_unbounded_gap;
        data.registry_unbounded_gap = unit_registry_unbounded_gap;
        if (borrowed.size() > unit_allocations) {
            borrowed.resize(unit_allocations);
        }
        if (data.native) {
            data.native->spans.resize(unit_spans);
            data.native->aliases.resize(unit_aliases);
            data.native->suspended = unit_capture_suspended;
        }
        pending.reset();
        asset_stack.clear();
        if (unit_registry_overwritten) {
            // 真实共享分配覆写会改变旧完成记录的身份，不能保留覆写状态下构建的索引。
            registry_indexes.clear();
        } else {
            for (auto it = registry_undo.rbegin(); it != registry_undo.rend(); ++it) {
                const auto found = registry_indexes.find(it->type);
                if (found == registry_indexes.end()) {
                    continue;
                }
                auto &index = found->second;
                if (it->kind == RegistryUndo::Kind::failure) {
                    index.failures.resize(it->size);
                } else if (it->kind == RegistryUndo::Kind::error) {
                    index.error.reset();
                } else {
                    const auto history = index.entries.find(it->key);
                    if (history != index.entries.end()) {
                        history->second.resize(it->size);
                        if (history->second.empty()) {
                            index.entries.erase(history);
                        }
                    }
                }
            }
        }
        QCODEX_MEASURE_COUNT(Ff25::Native::RegistryRolledBackEntries, registry_undo.size());
        registry_undo.clear();
        logical_stream = 1;
        recursion = 0;
    }
    void Context::observe_model_field(View parent, std::size_t offset, iw_fastfile::ModelFieldRead field) {
        if (capture_model && asset_stack.size() == 1 && kind == 8 && parent.owner == data.owner) {
            edit(data.model_fields, {parent.allocation, parent.offset + offset}) = field;
        }
    }

    void Context::observe_field(View parent, std::size_t offset, ObservedField field) const {
        if (!capture_fields || asset_stack.size() != 1 || parent.owner != data.owner || offset > parent.size ||
            field.width > parent.size - offset) {
            return;
        }
        const BindingKey key{parent.allocation, parent.offset + offset};
        if (field.count_offset) {
            *field.count_offset += parent.offset;
        }
        const auto previous = unit_fields.find(key);
        // 明确的槽类型覆盖读取同一盘面值时使用的 u64。重复标量读取保留较宽的实读范围。
        if (previous == unit_fields.end() ||
            (field.width >= previous->second.width && field.kind >= previous->second.kind)) {
            unit_fields.insert_or_assign(key, field);
        }
    }

    void Context::observe_root_identity(View root, std::uint32_t kind) {
        if (capture_fields && root.owner == data.owner) {
            if (const auto offset = asset_identity_offset(kind, root.size, input.model_layouts.get())) {
                unit_fields.insert_or_assign({root.allocation, root.offset + *offset},
                    ObservedField{
                        .kind = ObservedField::Kind::unsigned_integer, .width = 8, .name = "registered_asset_key"});
            }
        }
    }

    void Context::observe_layout(View record, std::span<const iw_fastfile::SourceWord> fields) {
        if (capture_fields && asset_stack.size() == 1 && record.owner == data.owner && !fields.empty()) {
            unit_layouts.insert_or_assign(record, fields);
        }
    }

    void Context::observe_embedded(View parent,
        View child,
        std::string_view name,
        std::size_t array_stride,
        std::span<const iw_fastfile::SourceWord> parent_words) {
        if (!capture_fields || asset_stack.size() != 1 || parent.owner != data.owner || child.owner != parent.owner ||
            child.allocation != parent.allocation || child.offset < parent.offset ||
            (!array_stride && child == parent)) {
            return;
        }
        const auto offset = child.offset - parent.offset;
        if (offset <= parent.size && child.size && child.size <= parent.size - offset) {
            unit_structures[parent].insert_or_assign(
                offset, ObservedStructure{child, name, array_stride, parent_words});
        }
    }

    void Context::describe_field(View parent,
        std::size_t offset,
        std::string_view name,
        std::string_view count_expression,
        std::string_view branch) const {
        if (capture_fields && asset_stack.size() == 1 && parent.owner == data.owner) {
            const auto at = unit_fields.find({parent.allocation, parent.offset + offset});
            if (at != unit_fields.end()) {
                if (!name.empty()) {
                    at->second.name = name;
                }
                if (!count_expression.empty()) {
                    at->second.count_expression = count_expression;
                }
                if (!branch.empty()) {
                    at->second.branch = branch;
                }
            }
        }
    }

    bool Context::checked_size(std::size_t count,
        std::size_t stride,
        std::size_t &operation_output,
        diagnostics::Failure &operation_failure,
        std::uint32_t rva,
        std::size_t at) const {
        if (stride && count > SIZE_MAX / stride) {
            operation_failure = failure(rva,
                at,
                "invalid_input",
                qcodex::localization::message("message.context.serialized_array_size_overflow"));
            return false;
        }
        operation_output = count * stride;
        return true;
    }
    bool Context::records_source_positions() const {
        return data.native && (!field_spans_only || capture_fields);
    }

    void Context::set_array_count_source(
        View parent, std::size_t slot, std::size_t count_offset, std::size_t width, std::size_t alignment) const {
        if (!capture_fields || asset_stack.size() != 1 || parent.owner != data.owner) {
            return;
        }
        const auto at = unit_fields.find({parent.allocation, parent.offset + slot});
        if (at != unit_fields.end()) {
            at->second.kind = std::max(at->second.kind, ObservedField::Kind::reference);
            at->second.alignment = alignment;
            if (width && count_offset <= parent.size && width <= parent.size - count_offset) {
                at->second.count_offset = parent.offset + count_offset;
                at->second.count_width = width;
            }
        }
    }

    bool Context::capture(std::size_t start,
        std::size_t length,
        std::optional<View> object,
        std::string_view role,
        diagnostics::Failure &operation_failure) {
        if (!records_source_positions() || data.native->suspended || !length) {
            return true;
        }
        const auto asset = asset_stack.empty() ? std::optional<std::size_t>{} : asset_stack.back();
        auto &spans = data.native->spans;
        // 同一事务内相邻的伴随字节共享范围。单字段位置仍由各读取器保留。
        if (!object && spans.size() > unit_spans) {
            auto &previous = spans.back();
            if (!previous.object && previous.asset == asset && previous.stream == logical_stream &&
                previous.role == role && previous.start + previous.length == start) {
                previous.length += length;
                return true;
            }
        }
        if (spans.size() >= 1'000'000) {
            operation_failure = failure(0,
                0,
                "resource_limit",
                qcodex::localization::message("message.context.native_physical_span_count_exceeds_provider_policy"));
            return false;
        }
        spans.push_back({start, length, logical_stream, asset, std::string(role), object});
        return true;
    }
    bool Context::physical_bytes(std::size_t size,
        ByteSpan &operation_output,
        diagnostics::Failure &operation_failure,
        std::uint32_t rva,
        std::size_t at) {
        if (!check(operation_failure)) {
            return false;
        }

        if (cursor > physical_limit || size > physical_limit - cursor) {
            operation_failure = failure(rva,
                at,
                "unsupported_layout",
                qcodex::localization::message("message.context.physical_read_exceeds_verified_asset_range"));
            return false;
        }
        if (!capture(cursor, size, {}, "transport", operation_failure)) {
            return false;
        }

        ByteSpan result;
        if (!input.read(cursor, size, result, operation_failure, cancel)) {
            return false;
        }
        cursor += size;
        operation_output = std::move(result);
        return true;
    }
    bool Context::skip(std::size_t size, diagnostics::Failure &operation_failure, std::uint32_t rva, std::size_t at) {
        if (!check(operation_failure)) {
            return false;
        }

        if (cursor > physical_limit || size > physical_limit - cursor) {
            operation_failure = failure(rva,
                at,
                "unsupported_layout",
                qcodex::localization::message("message.context.physical_read_exceeds_verified_asset_range"));
            return false;
        }
        if (!capture(cursor, size, {}, "transport_skip", operation_failure)) {
            return false;
        }

        cursor += size;
        return true;
    }
    bool Context::allocate(std::size_t size, View &operation_output, diagnostics::Failure &operation_failure) {
        if (size > max_allocation || size > max_session - this->allocated) {
            operation_failure = failure(0x2338e20,
                0,
                "resource_limit",
                qcodex::localization::message("message.context.zone_allocation_exceeds_provider_policy"));
            return false;
        }
        const auto index = data.allocations.size();
        data.allocations.emplace_back(size, 0);
        this->allocated += size;
        operation_output = View{data.owner, index, 0, size};
        return true;
    }
    bool Context::read(std::size_t size,
        std::pair<View, bool> &operation_output,
        diagnostics::Failure &operation_failure,
        std::uint32_t rva,
        std::size_t field) {
        if (!check(operation_failure)) {
            return false;
        }

        view_extent_failure = false;
        const bool physical = logical_stream != 11;
        if (physical && (cursor > physical_limit || size > physical_limit - cursor)) {
            operation_failure = failure(rva,
                field,
                "unsupported_layout",
                qcodex::localization::message("message.context.physical_read_exceeds_verified_asset_range"));
            return false;
        }
        if (size > max_allocation) {
            view_extent_failure = true;
            operation_failure = failure(rva,
                field,
                "resource_limit",
                qcodex::localization::message("message.context.zone_view_exceeds_provider_allocation_extent") +
                    std::format(
                        " [requested_bytes={}, maximum_bytes={}, stream={}]", size, max_allocation, logical_stream));
            return false;
        }
        View view;
        if ((this->directory_only || input.sparse) && physical) {
            view = {data.owner, data.allocations.size(), 0, size};
            data.allocations.emplace_back();
            borrowed.resize(view.allocation + 1);
            borrowed[view.allocation] = std::pair{cursor, size};
        } else {
            View allocated;
            if (!allocate(size, allocated, operation_failure)) {
                return false;
            }
            view = std::move(allocated);
        }
        if (physical) {
            if (!capture(cursor, size, view, "data", operation_failure)) {
                return false;
            }

            if (size && !this->directory_only && !input.sparse) {
                ByteSpan serialized;
                if (!input.read(cursor, size, serialized, operation_failure, cancel)) {
                    return false;
                }
                std::copy(serialized.begin(), serialized.end(), data.allocations[view.allocation].begin());
            }
            cursor += size;
        } else if (capture_fields && size) {
            unit_initializations.insert(view.allocation);
        }
        if (!asset_stack.empty() && !data.assets[asset_stack.back()].header) {
            data.assets[asset_stack.back()].header = view;
        }
        operation_output = std::pair{view, physical || size == 0};
        return true;
    }
    bool Context::bytes(View view,
        ByteSpan &operation_output,
        diagnostics::Failure &operation_failure,
        const ModelLayouts **layout,
        std::uint32_t *changelist) const {
        if (view.owner != data.owner) {
            const auto found = std::ranges::find_if(previous, [&](const auto &s) {
                return s->owns(view);
            });
            if (found == previous.end()) {
                operation_failure = diagnostics::Failure{"invalid_view",
                    qcodex::localization::message("message.context.view_has_no_owning_session_in_previous_load_chain")};
                return false;
            }
            qcodex::asset_readers::ff25::native::fastfile::ByteSpan source_value;
            if (!(*found)->bytes(view, source_value, operation_failure, cancel)) {
                return false;
            }
            if (changelist) {
                *changelist = (*found)->wire_body().source_changelist;
            }
            if (layout) {
                *layout = (*found)->wire_body().model_layouts.get();
            }
            operation_output = source_value;
            return true;
        }
        if (changelist) {
            *changelist = input.source_changelist;
        }
        ByteSpan result;
        if (view.allocation < borrowed.size() && borrowed[view.allocation]) {
            const auto [start, size] = *borrowed[view.allocation];
            if (view.offset > size || view.size > size - view.offset) {
                operation_failure = {"invalid_view", "View exceeds its borrowed source allocation"};
                return false;
            }
            if (!input.read(start + view.offset, view.size, operation_output, operation_failure, cancel)) {
                return false;
            }
            if (layout) {
                *layout = input.model_layouts.get();
            }
            return true;
        } else {
            if (view.allocation >= data.allocations.size()) {
                operation_failure = diagnostics::Failure{
                    "invalid_view", qcodex::localization::message("message.context.unknown_allocation")};
                return false;
            }
            result = data.allocations[view.allocation];
        }
        if (view.offset > result.size() || view.size > result.size() - view.offset) {
            operation_failure = diagnostics::Failure{
                "invalid_view", qcodex::localization::message("message.context.view_exceeds_allocation")};
            return false;
        }
        if (layout) {
            *layout = input.model_layouts.get();
        }
        operation_output = result.subspan(view.offset, view.size);
        return true;
    }
    bool Context::materialize(std::size_t allocation, diagnostics::Failure &operation_failure) {
        if (allocation >= borrowed.size() || !borrowed[allocation]) {
            return true;
        }
        const auto [start, size] = *borrowed[allocation];
        if (size > max_session - this->allocated) {
            operation_failure = diagnostics::Failure{"resource_limit",
                qcodex::localization::message("message.context.directory_reference_storage_exceeds_provider_policy")};
            return false;
        }
        ByteSpan serialized;
        if (!input.read(start, size, serialized, operation_failure, cancel)) {
            return false;
        }
        if (transaction && allocation < unit_allocations) {
            undo.emplace_back([this, allocation, start, size] {
                Bytes().swap(data.allocations[allocation]);
                borrowed[allocation] = std::pair{start, size};
            });
        }
        data.allocations.at(allocation) = Bytes(serialized.begin(), serialized.end());
        this->allocated += size;
        borrowed[allocation].reset();
        return true;
    }
    bool Context::subview(View view,
        std::size_t at,
        std::size_t size,
        View &operation_output,
        diagnostics::Failure &operation_failure,
        std::uint32_t rva) const {
        auto bounds = view;
        bounds.size = 0;
        if (ByteSpan validated_bytes; !bytes(bounds, validated_bytes, operation_failure)) {
            return false;
        }
        if (at > view.size || size > view.size - at) {
            operation_failure = failure(
                rva, at, "object-bounds", qcodex::localization::message("message.context.child_exceeds_parent_object"));
            return false;
        }
        view.offset += at;
        view.size = size;
        operation_output = view;
        return true;
    }
    bool Context::cstring(View &operation_output, diagnostics::Failure &operation_failure) {
        const auto start = cursor;
        if (data.native) {
            data.native->suspended = true;
        }
        Bytes text;
        for (;;) {
            if (!check(operation_failure)) {
                return false;
            }
            const auto available = physical_limit - cursor;
            ByteSpan window;
            if (!available ||
                !input.read(cursor, std::min(available, std::size_t{4096}), window, operation_failure, cancel)) {
                if (operation_failure.code.empty()) {
                    operation_failure = failure(0x24da650, 0, "invalid_input", "Unterminated serialized string");
                }
                return false;
            }
            const auto end = std::ranges::find(window, 0);
            const auto count = end == window.end() ? window.size() : static_cast<std::size_t>(end - window.begin()) + 1;
            if (count > max_allocation - text.size() || count > max_session - this->allocated - text.size()) {
                operation_failure = failure(0x24da650,
                    0,
                    "resource_limit",
                    qcodex::localization::message("message.context.string_exceeds_provider_allocation_policy"));
                return false;
            }
            text.insert(text.end(), window.begin(), window.begin() + count);
            cursor += count;
            if (end != window.end()) {
                break;
            }
        }
        const View view{data.owner, data.allocations.size(), 0, text.size()};
        this->allocated += text.size();
        data.allocations.push_back(std::move(text));
        if (data.native) {
            data.native->suspended = false;
        }
        if (!capture(start, view.size, view, "string", operation_failure)) {
            return false;
        }

        operation_output = std::move(view);
        return true;
    }
    bool Context::reference_slot(View parent,
        std::size_t field_at,
        std::uint32_t rva,
        std::uint64_t key,
        diagnostics::Failure &operation_failure) {
        if (pending) {
            operation_failure = failure(rva,
                field_at,
                "initialization_defect",
                qcodex::localization::message("message.context.reference_slot_was_not_consumed"));
            return false;
        }
        std::uint64_t actual;
        if (!field<std::uint64_t>(parent, field_at, actual, operation_failure, rva)) {
            return false;
        }
        if (actual != key) {
            operation_failure = failure(rva,
                field_at,
                "initialization_defect",
                qcodex::localization::message("message.context.reference_slot_key_differs"));
            return false;
        }
        if (parent.owner != data.owner) {
            operation_failure = failure(rva,
                field_at,
                "semantic_unknown",
                qcodex::localization::message(
                    "message.context.cannot_rewrite_a_reference_slot_owned_by_a_previous_file"));
            return false;
        }
        pending = Slot{parent, field_at, key, rva};
        observe_field(parent, field_at, {.kind = ObservedField::Kind::reference, .width = 8, .reader = rva});
        return true;
    }
    void Context::capture_binding(const Reference &reference) {
        if (reference.pass && reference.slot && reference.materialized) {
            edit(data.bindings,
                {reference.slot->parent.allocation, reference.slot->parent.offset + reference.slot->field}) = {
                *reference.materialized};
        }
        if (reference.pass && reference.slot && reference.materialized && reference.state_dependency) {
            edit(data.binding_dependencies,
                {reference.slot->parent.allocation, reference.slot->parent.offset + reference.slot->field}) =
                *reference.state_dependency;
        }
    }
    bool Context::begin_reference(std::uint64_t key,
        std::uint32_t pass,
        bool remember,
        Reference &operation_output,
        diagnostics::Failure &operation_failure,
        bool consumes_pooled_value,
        ReferenceEffects effects) {
        if (!check(operation_failure)) {
            return false;
        }

        if (pass > 2) {
            operation_failure = failure(0x1f31f50,
                0,
                "semantic_unknown",
                qcodex::localization::message("message.context.unknown_reference_pass"));
            return false;
        }
        Reference ref;
        ref.key = key;
        ref.pass = pass;
        ref.remember = remember;
        ref.slot = std::exchange(pending, {});
        if (ref.slot && ref.slot->key != key) {
            operation_failure = failure(0x1f31f50,
                0,
                "initialization_defect",
                qcodex::localization::message("message.context.source_slot_and_reference_key_differ"));
            return false;
        }
        const bool bit60 = (key & (1ull << 60)) != 0;
        const auto hash = key & token_mask;
        const auto stream_kind = stream_kinds[logical_stream];
        const auto missing_name = [&] {
            return qcodex::localization::message(
                "message.context.name_pool_key_is_absent", {std::format("{:016x}", hash), std::format("{:016x}", key)});
        };
        if (project_values && !(key >> 63) && !bit60 && pass && consumes_pooled_value && ref.slot) {
            const auto unavailable = [&](std::string code, localization::Text message) {
                edit(data.unresolved_bindings,
                    {ref.slot->parent.allocation, ref.slot->parent.offset + ref.slot->field}) = {
                    std::move(code), std::move(message)};
            };
            if (diagnostics::Failure known_failure; !require_state("name_pool", hash, known_failure, ref.slot->field)) {
                const auto &error = known_failure;
                if (error.code != "dependency_unresolved") {
                    operation_failure = diagnostics::Failure(error);
                    return false;
                }
                unavailable(error.code, error.message);
                operation_output = std::move(ref);
                return true;
            }
            if (!data.name_pool.contains(hash)) {
                unavailable("input_missing", missing_name());
                operation_output = std::move(ref);
                return true;
            }
            // This token has no inline branch or extra word. The physical walk can
            // close without its value; only consumers of this field are blocked.
        }
        if (project_values && data.state_gap && !consumes_pooled_value && pass == 1 && !bit60) {
            diagnostics::Failure visibility_failure;
            const bool visibility = require_state((key >> 63) && stream_kind != 3 ? "shared_cache" : "name_pool",
                hash,
                visibility_failure,
                ref.slot ? std::optional{ref.slot->field} : std::nullopt);
            if (!visibility && visibility_failure.code != "dependency_unresolved") {
                operation_failure = visibility_failure;
                return false;
            }
            const bool visible = bool(visibility);
            if (!visible) {
                // Ungated fields always serialize a fresh value. Neither a pool's
                // old object nor its existence controls that physical read. Keep
                // the fresh value private to this projection; do not certify or
                // mutate a hidden shared-cache registration. Bit60 skip branches
                // and every gated consumer still require proven pool visibility.
                if (key >> 63) {
                    ref.has_extra = true;
                    std::uint64_t extra;
                    if (!physical<std::uint64_t>(extra, operation_failure, 0x1f31f50, 8)) {
                        return false;
                    }
                    ref.extra = extra;
                    ref.inline_data = true;
                    if (stream_kind != 3) {
                        ++reference_depth;
                    }
                }
                operation_output = std::move(ref);
                return true;
            }
        }
        if (!(key >> 63)) {
            if (bit60) {
                ref.inline_data = true;
            } else if (pass) {
                if (!require_state("name_pool",
                        hash,
                        operation_failure,
                        ref.slot ? std::optional{ref.slot->field} : std::nullopt)) {
                    return false;
                }

                ref.state_dependency = std::format("name_pool:0x{:016x}", hash);
                const auto found = data.name_pool.find(hash);
                if (found == data.name_pool.end()) {
                    operation_failure = failure(ref.slot ? ref.slot->rva : 0x1f31f50,
                        ref.slot ? ref.slot->parent.offset + ref.slot->field : 0,
                        "input_missing",
                        missing_name());
                    return false;
                }
                ref.materialized = found->second;
            }
        } else {
            ref.has_extra = true;
            if (pass != 2) {
                std::uint64_t extra;
                if (!physical<std::uint64_t>(extra, operation_failure, 0x1f31f50, 8)) {
                    return false;
                }
                ref.extra = extra;
            }
            if (project_values && data.state_gap && consumes_pooled_value && pass == 1 && bit60 && ref.slot &&
                !(stream_kind == 3 && (key & (1ull << 61)))) {
                if (diagnostics::Failure available_failure; !require_state(
                        stream_kind == 3 ? "name_pool" : "shared_cache", hash, available_failure, ref.slot->field)) {
                    const auto &error = available_failure;
                    if (error.code != "dependency_unresolved") {
                        operation_failure = diagnostics::Failure(error);
                        return false;
                    }
                    // Bit60 carries the serialized fallback's physical extent. The
                    // established cached-object branch already skips this extent.
                    // Isolate the unavailable value by that same verified envelope;
                    // its payload and any nested state writes remain untrusted.
                    const auto skipped_start = cursor;
                    if (!skip(
                            static_cast<std::size_t>((ref.extra >> 24) & 0xffffff), operation_failure, 0x1f31f50, 8)) {
                        return false;
                    }

                    edit(data.unresolved_bindings,
                        {ref.slot->parent.allocation, ref.slot->parent.offset + ref.slot->field}) = {
                        error.code, localization::render(error.message)};
                    const auto reason = localization::render(error.message);
                    if (effects == ReferenceEffects::value) {
                        // Retain the original missing writer. Wrapping this token's
                        // previous diagnostic again would create a recursive cause
                        // chain every time the same unresolved value is visited.
                        if (stream_kind == 3 && !(key & (1ull << 61)) && !data.verified_names.contains(hash) &&
                            !data.unverified_names.contains(hash)) {
                            edit(data.unverified_names, hash) = reason;
                        }
                    } else {
                        ByteSpan skipped;
                        if (!input.read(skipped_start, cursor - skipped_start, skipped, operation_failure, cancel) ||
                            !state_barrier(data.state_gap.value_or(reason), operation_failure, true, skipped, key)) {
                            return false;
                        }
                    }
                    operation_output = std::move(ref);
                    return true;
                }
            }
            if (stream_kind == 3) {
                if (key & (1ull << 61)) {
                    ref.inline_data = true;
                } else {
                    if (!require_state("name_pool",
                            hash,
                            operation_failure,
                            ref.slot ? std::optional{ref.slot->field} : std::nullopt)) {
                        return false;
                    }

                    ref.state_dependency = std::format("name_pool:0x{:016x}", hash);
                    if (const auto found = data.name_pool.find(hash); found != data.name_pool.end()) {
                        ref.materialized = found->second;
                    } else {
                        ref.inline_data = true;
                    }
                }
            } else {
                if (!require_state("shared_cache",
                        hash,
                        operation_failure,
                        ref.slot ? std::optional{ref.slot->field} : std::nullopt)) {
                    return false;
                }

                ref.state_dependency = std::format("shared_cache:0x{:016x}", hash);
                if (const auto found = data.shared_cache.find(hash); found != data.shared_cache.end()) {
                    ref.materialized = found->second.object;
                    if (pass && !found->second.loaded) {
                        if (previous_cache.contains(hash)) {
                            operation_failure = failure(0x1f31f50,
                                0,
                                "semantic_unknown",
                                qcodex::localization::message(
                                    "message.context.materializing_an_unloaded_previous_file_shared_allocation_requires_a_mutable_load_chain_arena"));
                            return false;
                        }
                        ref.materialize_existing = true;
                        ref.inline_data = true;
                        ++reference_depth;
                    }
                } else {
                    ref.inline_data = true;
                    const auto size = static_cast<std::size_t>(ref.extra & 0xffffff);
                    const auto alignment = (ref.extra >> 48) & 0x3f;
                    if ((1ull << alignment) > alignments[logical_stream]) {
                        // 材质根布局选择错误时，数组字节可能落在描述符位置。保留对齐门并否决本布局。
                        operation_failure = failure(0x1f31f50,
                            8,
                            kind == 10 ? "unsupported_layout" : "invalid_input",
                            qcodex::localization::message(
                                "message.context.reference_alignment_exponent_is_unsupported") +
                                std::format(
                                    " (key=0x{:016x}, descriptor=0x{:016x}, stream={}, exponent={}, slot_rva=0x{:x}, slot_field=0x{:x})",
                                    key,
                                    ref.extra,
                                    logical_stream,
                                    alignment,
                                    ref.slot ? ref.slot->rva : 0,
                                    ref.slot ? ref.slot->field : 0));
                        return false;
                    }
                    edit(data.shared_cache, hash) = SharedEntry{{}, size, pass != 0};
                    edit(data.verified_shared, hash) = true;
                    ref.registered_cache = true;
                    ++reference_depth;
                }
            }
            if (!ref.inline_data && pass != 2 && bit60) {
                if (!skip(static_cast<std::size_t>((ref.extra >> 24) & 0xffffff), operation_failure, 0x1f31f50, 8)) {
                    return false;
                }
            }
        }
        capture_binding(ref);
        operation_output = std::move(ref);
        return true;
    }
    bool Context::bind_reference(
        Reference &ref, View object, View &operation_output, diagnostics::Failure &operation_failure) {
        if (!check(operation_failure)) {
            return false;
        }

        if (ByteSpan validated_bytes; !bytes(object, validated_bytes, operation_failure)) {
            return false;
        }
        if (ref.slot) {
            const BindingKey slot{ref.slot->parent.allocation, ref.slot->parent.offset + ref.slot->field};
            if (data.unresolved_bindings.contains(slot)) {
                erase(data.unresolved_bindings, slot);
            }
        }
        if (ref.materialize_existing) {
            if (!ref.materialized) {
                operation_failure = diagnostics::Failure{
                    "invalid_input", qcodex::localization::message("message.context.existing_cache_has_no_allocation")};
                return false;
            }
            const auto target = *ref.materialized;
            if (target.owner != data.owner) {
                operation_failure = failure(0x24d9700,
                    0,
                    "semantic_unknown",
                    qcodex::localization::message(
                        "message.context.cannot_mutate_a_previous_file_s_shared_cache_allocation"));
                return false;
            }
            if (ByteSpan validated_bytes; !bytes(target, validated_bytes, operation_failure)) {
                return false;
            }
            if (object.size > target.size) {
                operation_failure = failure(0x24d9700,
                    0,
                    "invalid_input",
                    qcodex::localization::message("message.context.read_exceeds_existing_cache_allocation"));
                return false;
            }
            const auto end = target.offset + object.size;
            const auto overwritten = [&](const auto &pair) {
                const auto [allocation, offset] = pair.first;
                return allocation == target.allocation && offset < end && offset + 8 > target.offset;
            };
            const auto remove = [&](auto &map) {
                for (auto it = map.begin(); it != map.end();) {
                    if (overwritten(*it)) {
                        const auto key = it++->first;
                        erase(map, key);
                    } else {
                        ++it;
                    }
                }
            };
            remove(data.asset_references);
            remove(data.bindings);
            remove(data.binding_dependencies);
            remove(data.unresolved_bindings);
            // A name-pool target can belong to a previous session. The original
            // copy branch indexes the current arena only, so reject that ownership.
            if (object.owner != data.owner) {
                operation_failure = failure(0x24d9700,
                    0,
                    "invalid_view",
                    qcodex::localization::message(
                        "message.context.cache_materialization_source_is_not_owned_by_the_current_arena"));
                return false;
            }
            if (!materialize(object.allocation, operation_failure)) {
                return false;
            }

            if (!materialize(target.allocation, operation_failure)) {
                return false;
            }

            if (this->transaction && target.allocation < unit_allocations) {
                auto saved = data.allocations[target.allocation];
                undo.emplace_back([this, index = target.allocation, saved = std::move(saved)]() mutable {
                    data.allocations[index] = std::move(saved);
                });
            }
            if (object.size) {
                registry_indexes.clear();
                registry_undo.clear();
                unit_registry_overwritten = transaction;
                std::memmove(data.allocations[target.allocation].data() + target.offset,
                    data.allocations[object.allocation].data() + object.offset,
                    object.size);
            }
            View materialized;
            if (!subview(target, 0, object.size, materialized, operation_failure, 0x24d9700)) {
                return false;
            }
            ref.materialized = std::move(materialized);
            if (records_source_positions()) {
                data.native->aliases.emplace_back(*ref.materialized, object);
            }
        } else {
            ref.materialized = object;
            if (ref.registered_cache) {
                const auto found = data.shared_cache.find(ref.key & token_mask);
                if (found == data.shared_cache.end()) {
                    operation_failure = diagnostics::Failure{"initialization_defect",
                        qcodex::localization::message("message.context.registered_cache_entry_disappeared")};
                    return false;
                }
                edit(data.shared_cache, ref.key & token_mask).object = object;
            }
        }
        capture_binding(ref);
        operation_output = *ref.materialized;
        return true;
    }
    void Context::register_name(std::uint64_t token, View view) {
        edit(data.name_pool, token) = view;
        if (!data.registry_unbounded_gap && !data.verified_names.contains(token)) {
            edit(data.name_gap_limits, token) = data.state_key_gaps.size();
        }
    }
    bool Context::finish_reference(Reference &ref, diagnostics::Failure &operation_failure) {
        if (!check(operation_failure)) {
            return false;
        }

        const auto stream_kind = stream_kinds[logical_stream];
        if (ref.has_extra && stream_kind != 3) {
            --reference_depth;
        } else if ((ref.has_extra || ref.remember) && ref.pass != 2 && !(ref.key & (1ull << 61))) {
            const auto key = ref.key & token_mask;
            if (!data.name_pool.contains(key)) {
                if (!ref.materialized) {
                    operation_failure = diagnostics::Failure{"input_missing",
                        qcodex::localization::message("message.context.name_registration_has_no_materialized_object")};
                    return false;
                }
                if (ByteSpan validated_bytes; !bytes(*ref.materialized, validated_bytes, operation_failure)) {
                    return false;
                }
                if (!data.name_gap && !data.unverified_names.contains(key)) {
                    edit(data.verified_names, key) = true;
                }
                register_name(key, *ref.materialized);
            }
        }
        capture_binding(ref);
        return true;
    }
    bool Context::find_completed(std::uint32_t target_kind,
        std::uint64_t key,
        std::optional<View> &operation_output,
        diagnostics::Failure &operation_failure,
        std::optional<std::size_t> before) const {
        std::optional<View> result;
        std::optional<std::size_t> serial;
        std::optional<RegistryFrontier> frontier;
        const RegistryIndex *index;
        if (!registry_index(target_kind, index, operation_failure)) {
            return false;
        }
        for (const auto &[completion, error] : index->failures) {
            if (!before || completion < *before) {
                operation_failure = error;
                return false;
            }
        }
        if (const auto found = index->entries.find(key & name_mask); found != index->entries.end()) {
            const auto &history = found->second;
            auto at =
                before ? std::ranges::lower_bound(history, *before, {}, &RegistryEntry::completion) : history.end();
            if (at != history.begin()) {
                const auto &entry = *std::prev(at);
                serial = entry.completion;
                result = entry.header;
                frontier = entry.frontier;
            }
        }
        if (result && data.state_gap &&
            (!serial || *serial < data.state_floor || data.default_clones.contains(*result))) {
            if (!require_registry_entry(target_kind, *result, key, operation_failure, {}, frontier)) {
                return false;
            }
        }
        if (!result) {
            for (auto it = previous.rbegin(); it != previous.rend(); ++it) {
                if (!check(operation_failure)) {
                    return false;
                }

                std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> found_input_value;
                if (!(*it)->assets_by_identity(target_kind, key, found_input_value, operation_failure)) {
                    return false;
                }
                auto found = std::move(found_input_value);
                if (found) {
                    if (ByteSpan validated_bytes; !bytes(*found, validated_bytes, operation_failure)) {
                        return false;
                    }
                    if (!require_registry_entry(target_kind,
                            *found,
                            key,
                            operation_failure,
                            {},
                            (*it)->registry_frontier(target_kind, key, *found))) {
                        return false;
                    }

                    operation_output = std::move(found);
                    return true;
                }
            }
            if (!require_state("asset_registry", key, operation_failure)) {
                return false;
            }
        }
        operation_output = std::move(result);
        return true;
    }
    bool Context::asset_pointer(View parent,
        std::size_t at,
        std::uint32_t target_kind,
        std::uint32_t rva,
        diagnostics::Failure &operation_failure) {
        if (!check(operation_failure)) {
            return false;
        }

        observe_model_field(parent, at, {iw_fastfile::ModelFieldRead::Kind::asset, 8, 0, 0, target_kind});
        observe_field(
            parent, at, {.kind = ObservedField::Kind::asset, .width = 8, .asset_kind = target_kind, .reader = rva});
        std::uint64_t key;
        if (!field<std::uint64_t>(parent, at, key, operation_failure, rva)) {
            return false;
        }
        if (!key) {
            return true;
        }
        if (parent.owner != data.owner) {
            operation_failure = failure(rva,
                at,
                "semantic_unknown",
                localization::message("message.context.cannot_rewrite_an_asset_slot_owned_by_a_previous_file"));
            return false;
        }
        const BindingKey slot{parent.allocation, parent.offset + at};
        if (data.asset_references.contains(slot)) {
            auto &ref = edit(data.asset_references, slot);
            if (ref.kind != target_kind) {
                operation_failure = failure(rva,
                    at,
                    "semantic_unknown",
                    localization::message("message.context.asset_slot_revisited_with_a_different_type"));
                return false;
            }
            if (ref.address_query || data.bindings.contains(slot) || (!ref.name && (key & name_mask) == name_mask)) {
                ref.address_query = rva;
            } else {
                std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> found;
                if (!find_completed(target_kind, ref.key, found, operation_failure, ref.before)) {
                    return false;
                }
                if (found) {
                    ref.address_query = rva;
                }
            }
            return true;
        }
        return with_stream(1, [&](Context &ctx, diagnostics::Failure &operation_failure) -> bool {
            AssetReference ref{target_kind, key, {}, completed_assets, {}};
            const auto masked = key & name_mask;
            if (masked == name_mask) {
                const auto index = data.assets.size();
                if (!walk_generated(ctx, target_kind, operation_failure)) {
                    return false;
                }

                const auto target = data.assets[index].header;
                if (!target) {
                    operation_failure = diagnostics::Failure{"initialization_defect",
                        localization::message("message.context.inline_asset_has_no_materialized_header")};
                    return false;
                }
                edit(data.bindings, slot) = {*target};
            } else if (masked == 0x3fffffffffffffff) {
                qcodex::asset_readers::ff25::native::fastfile::zone::View name;
                if (!cstring(name, operation_failure)) {
                    return false;
                }
                ByteSpan wire;
                if (!bytes(name, wire, operation_failure)) {
                    return false;
                }
                std::uint64_t identity;
                if (!name_identity(wire, identity, operation_failure, cancel)) {
                    return false;
                }

                ref.key = identity;
                ref.name = name;
            }
            if (ref.name || (masked != name_mask && masked != 0x3fffffffffffffff)) {
                std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> target_value;
                if (diagnostics::Failure target_failure;
                    !assign_registered_asset(target_kind, ref.key, target_value, target_failure, at)) {
                    if (target_failure.code != "dependency_unresolved") {
                        operation_failure = target_failure;
                        return false;
                    }
                    ref.unresolved = asset::DataDiagnostic{target_failure.code, target_failure.message};
                } else if (target_value) {
                    edit(data.bindings, slot) = {*target_value};
                } else if (data.state_gap && (target_kind == 7 || target_kind == 8)) {
                    ref.verified_miss = true;
                }
            }
            edit(data.asset_references, slot) = ref;
            return true;
        }, operation_failure);
    }
    bool Context::asset_target(View parent,
        std::size_t at,
        std::uint32_t target_kind,
        std::uint32_t rva,
        std::optional<View> &operation_output,
        diagnostics::Failure &operation_failure) const {
        std::uint64_t raw;
        if (!field<std::uint64_t>(parent, at, raw, operation_failure, rva)) {
            return false;
        }
        if (!raw) {
            operation_output = std::optional<View>{};
            return true;
        }
        const BindingKey slot{parent.allocation, parent.offset + at};
        const auto visited = data.asset_references.find(slot);
        if (visited == data.asset_references.end()) {
            operation_failure = diagnostics::Failure{"semantic_unknown",
                qcodex::localization::message("message.context.asset_target_has_no_visited_source_slot_loader")};
            return false;
        }
        const auto &ref = visited->second;
        if (ref.unresolved) {
            operation_failure = failure(rva, at, ref.unresolved->code.c_str(), ref.unresolved->message);
            return false;
        }
        if (parent.owner != data.owner || ref.kind != target_kind) {
            operation_failure = failure(rva,
                at,
                "invalid_view",
                qcodex::localization::message("message.context.asset_target_source_owner_or_type_differs"));
            return false;
        }
        if (ref.address_query) {
            operation_failure = failure(*ref.address_query,
                at,
                "semantic_unknown",
                qcodex::localization::message(
                    "message.package.revisited_asset_slot_requires_a_native_address_registry_lookup"));
            return false;
        }
        const auto binding = data.bindings.find(slot);
        if (!ref.name && (raw & name_mask) == name_mask) {
            if (binding == data.bindings.end() || binding->second.size() != 1) {
                operation_failure = failure(rva,
                    at,
                    "initialization_defect",
                    qcodex::localization::message("message.context.inline_asset_target_lacks_a_unique_source_binding"));
                return false;
            }
        }
        if (binding != data.bindings.end()) {
            if (binding->second.size() != 1) {
                operation_failure = failure(rva,
                    at,
                    "ambiguous_reference",
                    qcodex::localization::message("message.context.native_asset_assignment_has_multiple_targets"));
                return false;
            }
            if (ByteSpan validated_bytes; !bytes(binding->second.front(), validated_bytes, operation_failure)) {
                return false;
            }
            operation_output = binding->second.front();
            return true;
        }
        return find_completed(target_kind, ref.key, operation_output, operation_failure, ref.before);
    }
    bool Context::asset_header(View parent,
        std::size_t at,
        std::uint32_t target_kind,
        std::uint32_t rva,
        AssetHeader &output,
        diagnostics::Failure &failure) const {
        std::optional<View> target;
        if (!asset_target(parent, at, target_kind, rva, target, failure)) {
            return false;
        }
        if (target) {
            const bool clone =
                data.default_clones.contains(*target) || std::ranges::any_of(previous, [&](const auto &session) {
                return session->storage().default_clones.contains(*target);
            });
            if (clone && asset_headers) {
                const auto &reference = data.asset_references.at({parent.allocation, parent.offset + at});
                if (!asset_headers(target_kind, reference.key & name_mask, output, failure)) {
                    return false;
                }
                if (!output.bytes.empty()) {
                    return true;
                }
            }
            return bytes(*target, output.bytes, failure, &output.layouts);
        }
        const auto reference = data.asset_references.find({parent.allocation, parent.offset + at});
        if (reference == data.asset_references.end()) {
            output = {};
            return true;
        }
        if (!asset_headers) {
            failure = {"dependency_index_pending", "Structure dependency requires a frozen catalog request"};
            return false;
        }
        return asset_headers(target_kind, reference->second.key & name_mask, output, failure);
    }
} // namespace qcodex::asset_readers::ff25::native::fastfile::zone
