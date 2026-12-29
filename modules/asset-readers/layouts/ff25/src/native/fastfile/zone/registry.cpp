#include <qcodex/localization/message.hpp>
#include "zone.hpp"
#include "../../model_record.hpp"
#include <format>
#include <cstring>
#include <qcodex/measurement/scope.hpp>

namespace qcodex::asset_readers::ff25::native::fastfile::zone {
    namespace {
        std::uint64_t fingerprint(std::uint64_t key) {
            key ^= key >> 30;
            key *= 0xbf58476d1ce4e5b9;
            key ^= key >> 27;
            key *= 0x94d049bb133111eb;
            return key ^ (key >> 31);
        }
        std::uint64_t word(const std::uint8_t *bytes) {
            std::uint64_t value;
            std::memcpy(&value, bytes, sizeof(value));
            return value;
        }
    }
    bool GapFilter::build(std::span<const std::shared_ptr<const StateKeyGap>> gaps, std::stop_token cancel) {
        std::size_t bytes = 0;
        for (const auto &gap : gaps) {
            bytes += gap->serialized.size();
        }
        // 每个原始字节至多八位，超大组限制工作集。独立于单记录负筛的位选择。
        bits.resize(std::min(std::size_t{65536}, std::bit_floor(std::max(std::size_t{4}, bytes / 8))));
        const auto mask = bits.size() * 64 - 1;
        const auto insert = [&](std::uint64_t value) {
            const auto hash = fingerprint(value & token_mask);
            for (const auto shift : {7, 28, 43}) {
                const auto bit = (hash >> shift) & mask;
                bits[bit / 64] |= std::uint64_t{1} << (bit % 64);
            }
        };
        insert(unnamed_identity);
        for (const auto &gap : gaps) {
            insert(gap->root_key);
            const auto &data = gap->serialized;
            for (std::size_t offset = 0; offset + 8 <= data.size(); ++offset) {
                if (!(offset & 0xfff) && cancel.stop_requested()) {
                    return false;
                }
                insert(word(data.data() + offset));
            }
        }
        return true;
    }
    bool GapFilter::excludes(std::uint64_t token) const {
        const auto hash = fingerprint(token & token_mask);
        const auto mask = bits.size() * 64 - 1;
        for (const auto shift : {7, 28, 43}) {
            const auto bit = (hash >> shift) & mask;
            if (!(bits[bit / 64] & (std::uint64_t{1} << (bit % 64)))) {
                return true;
            }
        }
        return false;
    }
    StateKeyGap::~StateKeyGap() {
        QCODEX_MEASURE_COUNT(Ff25::Native::EvidenceQueries, queries.load());
        QCODEX_MEASURE_COUNT(Ff25::Native::EvidenceScans, scans.load());
        QCODEX_MEASURE_COUNT(Ff25::Native::EvidenceScannedBytes, scanned_bytes.load());
    }
    bool StateKeyGap::prepare(ByteSpan bytes,
        std::uint64_t root,
        std::size_t retained_limit,
        diagnostics::Failure &failure,
        std::stop_token stop,
        std::optional<std::pair<std::uint32_t, std::uint64_t>> root_registration,
        bool eager_filter,
        const ModelLayouts *layout) {
        root_key = root;
        serialized.assign(bytes.begin(), bytes.end());
        if (root_registration) {
            const auto [kind, identity] = *root_registration;
            const auto offset = asset_identity_offset(kind, 0, layout);
            if (offset && *offset <= bytes.size() && bytes.size() - *offset >= 8 &&
                (word(bytes.data() + *offset) & name_mask) == (identity & name_mask)) {
                root_identity = std::pair{kind, *offset};
            }
        }
        const auto windows = bytes.size() >= 8 ? bytes.size() - 7 : 0;
        if (eager_filter) {
            filter.resize(std::bit_ceil(std::max(std::size_t{4}, (windows + 7) / 8)), 0);
            const auto mask = filter.size() * 64 - 1;
            for (std::size_t at = 0; at < windows; ++at) {
                if (!(at & 0xfff) && stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                const auto hash = fingerprint(word(bytes.data() + at) & token_mask);
                for (const auto shift : {0, 21, 42}) {
                    const auto bit = (hash >> shift) & mask;
                    filter[bit / 64] |= std::uint64_t{1} << (bit % 64);
                }
            }
        }
        const auto retained = retained_bytes();
        if (retained < retained_limit) {
            const auto available = std::bit_floor((retained_limit - retained) / sizeof(Proof));
            const auto desired = std::bit_ceil(std::max(std::size_t{4}, windows / 256));
            proofs.resize(std::min(available, desired));
        }
        return true;
    }
    std::size_t StateKeyGap::retained_bytes() const {
        return sizeof(*this) + serialized.capacity() + filter.capacity() * sizeof(std::uint64_t) +
            proofs.capacity() * sizeof(Proof);
    }
    bool StateKeyGap::contains(
        std::uint64_t key, StateKeySpace space, std::optional<std::uint32_t> registry_kind) const {
        const auto recording = measurement::detail::recording.load(std::memory_order_relaxed);
        if (recording) {
            queries.fetch_add(1, std::memory_order_relaxed);
        }
        const auto shared = space == StateKeySpace::shared;
        const auto projection = space == StateKeySpace::registry ? name_mask : token_mask;
        const bool different_root_kind = space == StateKeySpace::registry && registry_kind && root_identity &&
            *registry_kind != root_identity->first;
        if (shared ? ((root_key >> 63) && (root_key & token_mask) == key)
                   : ((!different_root_kind && (root_key & projection) == key) ||
                         (unnamed_identity & projection) == key)) {
            return true;
        }
        const auto hash = fingerprint(key & token_mask);
        if (!filter.empty()) {
            const auto mask = filter.size() * 64 - 1;
            for (const auto shift : {0, 21, 42}) {
                const auto bit = (hash >> shift) & mask;
                if (!(filter[bit / 64] & (std::uint64_t{1} << (bit % 64)))) {
                    return false;
                }
            }
        }
        // gap可由多个只读Session共享；只有负筛阳性才进入精确表和同步扫描。
        // 表在prepare时已经计费，直接映射碰撞只替换结果，不改变精确判断。
        std::unique_lock lock(proof_mutex, std::defer_lock);
        Proof *proof = nullptr;
        if (!proofs.empty()) {
            lock.lock();
            const auto slot = (hash ^ (static_cast<std::uint64_t>(space) * 0x9e3779b97f4a7c15ull) ^
                                  registry_kind.value_or(UINT32_MAX)) &
                (proofs.size() - 1);
            proof = &proofs[slot];
            if (proof->occupied && proof->key == key && proof->space == space &&
                proof->registry_kind == registry_kind) {
                return proof->affected;
            }
        }
        if (recording) {
            scans.fetch_add(1, std::memory_order_relaxed);
        }
        bool affected = false;
        auto visited = serialized.size();
        const auto matches = [&](std::size_t offset) {
            // 注册表以(type,key)定位。已确认根名称属于另一类型，不能将这一个字段
            // 当成目标类型的写入；其余所有原始窗口仍按既有规则检查。
            if (different_root_kind && offset == root_identity->second) {
                return false;
            }
            const auto value = word(serialized.data() + offset);
            return shared ? ((value >> 63) && (value & token_mask) == key) : ((value & projection) == key);
        };
        // 完整掩码字节相等是原64位谓词的必要条件；只筛候选，不认证任何字段或字符串。
        // 优先非零高字节，避免对常见零填充逐字节命中。无可筛字节仍执行原始全窗口路径。
        std::optional<std::size_t> filter_byte;
        std::uint8_t required_byte = 0;
        for (std::size_t byte = sizeof(projection); byte != 0; --byte) {
            const auto shift = (byte - 1) * 8;
            const auto expected = static_cast<std::uint8_t>(key >> shift);
            if (static_cast<std::uint8_t>(projection >> shift) == 0xff && expected) {
                filter_byte = byte - 1;
                required_byte = expected;
                break;
            }
        }
        if (filter_byte && serialized.size() >= sizeof(std::uint64_t)) {
            const auto windows = serialized.size() - sizeof(std::uint64_t) + 1;
            const auto *next = serialized.data() + *filter_byte;
            const auto *end = next + windows;
            while (next != end) {
                const auto *candidate = static_cast<const std::uint8_t *>(
                    std::memchr(next, required_byte, static_cast<std::size_t>(end - next)));
                if (!candidate) {
                    break;
                }
                const auto offset = static_cast<std::size_t>(candidate - serialized.data()) - *filter_byte;
                if (matches(offset)) {
                    affected = true;
                    visited = offset + sizeof(std::uint64_t);
                    break;
                }
                next = candidate + 1;
            }
        } else {
            for (std::size_t at = 7; at < serialized.size(); ++at) {
                if (matches(at - 7)) {
                    affected = true;
                    visited = at + 1;
                    break;
                }
            }
        }
        if (recording) {
            scanned_bytes.fetch_add(visited, std::memory_order_relaxed);
        }
        if (proof) {
            *proof = {key, registry_kind, space, true, affected};
        }
        return affected;
    }
    const localization::Text *registry_entry_gap(const Storage &data,
        std::uint64_t key,
        std::optional<RegistryFrontier> after,
        std::optional<std::uint32_t> registry_kind) {
        if (data.registry_unbounded_gap) {
            return &*data.registry_unbounded_gap;
        }
        // A real registration supersedes uncertainty that preceded it. The shared
        // immutable tail anchors its exact prefix even across retained sessions.
        // A different load chain supplies no ordering proof and keeps every gap.
        std::size_t first = 0;
        if (after && after->gap_count <= data.state_key_gaps.size() &&
            (!after->gap_count || data.state_key_gaps[after->gap_count - 1] == after->tail)) {
            first = after->gap_count;
        }
        for (std::size_t n = first; n < data.state_key_gaps.size(); ++n) {
            const auto &gap = data.state_key_gaps[n];
            if (gap->contains(key & name_mask, StateKeySpace::registry, registry_kind)) {
                return &gap->reason;
            }
        }
        return nullptr;
    }
    bool Context::require_registry_entry(std::uint32_t registry_kind,
        View view,
        std::uint64_t key,
        diagnostics::Failure &operation_failure,
        std::optional<std::size_t> field,
        std::optional<RegistryFrontier> after) const {
        if (!data.state_gap) {
            return true;
        }
        bool uncertain =
            data.default_clones.contains(view) || data.unverified_allocations.contains({view.owner, view.allocation});
        for (const auto &session : previous) {
            if (session->owns(view)) {
                uncertain |= session->storage().default_clones.contains(view) || !session->storage_verified(view);
            }
        }
        // A derived-name miss can create a default clone without a literal key in
        // the unread range. Such entries, and mutable storage, are not certified by
        // a negative search for genuine header replacement identities.
        if (uncertain) {
            return require_state("asset_registry", key, operation_failure, field);
        }
        const localization::Text *reason = nullptr;
        if (data.registry_unbounded_gap) {
            reason = &*data.registry_unbounded_gap;
        } else {
            std::size_t first = 0;
            if (after && after->gap_count <= data.state_key_gaps.size() &&
                (!after->gap_count || data.state_key_gaps[after->gap_count - 1] == after->tail)) {
                first = after->gap_count;
            }
            if (!gap_affected(
                    StateKeySpace::registry, key & name_mask, first, reason, operation_failure, registry_kind)) {
                return false;
            }
        }
        if (reason) {
            operation_failure = failure(0,
                field.value_or(0),
                "dependency_unresolved",
                qcodex::localization::message("message.context.unverified_state_dependency",
                    {"asset_registry", std::format("{:016x}", key), *reason}));
            return false;
        }
        return true;
    }
    std::optional<std::uint64_t> RegistryDefaults::identity(std::uint32_t kind) const {
        if (kind >= identities.size() || !(identities[kind] & name_mask)) {
            return {};
        }
        return identities[kind];
    }
    std::optional<std::size_t> RegistryDefaults::image_header_bytes(std::uint32_t kind) const {
        return kind == 14 && header_bytes.size() > kind && header_bytes[kind] == 64 ? std::optional<std::size_t>{64}
                                                                                    : std::optional<std::size_t>{};
    }
    bool Context::registry_index(
        std::uint32_t target_kind, const RegistryIndex *&output, diagnostics::Failure &failure) const {
        if (!registry_indexes.contains(target_kind)) {
            RegistryIndex index;
            for (std::size_t at = 0; at < data.assets.size(); ++at) {
                const auto &asset = data.assets[at];
                if (asset.kind != target_kind || !asset.success) {
                    continue;
                }
                if (!check(failure)) {
                    return false;
                }
                if (!asset.completion) {
                    if (transaction && at >= unit_assets) {
                        registry_undo.push_back({target_kind, 0, 0, RegistryUndo::Kind::error});
                    }
                    index.error = diagnostics::Failure{"initialization_defect",
                        localization::message("message.registry.registered_asset_has_no_completion_serial")};
                    break;
                }
                if (!asset.header) {
                    continue;
                }
                ByteSpan header;
                const ModelLayouts *layout;
                std::uint64_t identity;
                diagnostics::Failure identity_failure;
                if (!bytes(*asset.header, header, identity_failure, &layout) ||
                    !asset_identity(target_kind, header, layout, identity, identity_failure)) {
                    if (identity_failure.kind == diagnostics::FailureKind::cancelled) {
                        failure = std::move(identity_failure);
                        return false;
                    }
                    if (transaction && *asset.completion >= unit_completed) {
                        registry_undo.push_back({target_kind, 0, index.failures.size(), RegistryUndo::Kind::failure});
                    }
                    index.failures.emplace_back(*asset.completion, std::move(identity_failure));
                    continue;
                }
                auto &history = index.entries[identity & name_mask];
                if (transaction && *asset.completion >= unit_completed) {
                    registry_undo.push_back({target_kind, identity & name_mask, history.size()});
                }
                history.push_back({*asset.completion, *asset.header, asset.registry_frontier});
            }
            for (auto &[key, history] : index.entries) {
                std::ranges::sort(history, {}, &RegistryEntry::completion);
            }
            registry_indexes.emplace(target_kind, std::move(index));
            QCODEX_MEASURE_COUNT(Ff25::Native::RegistryIndexBuilds, 1);
        }
        output = &registry_indexes.at(target_kind);
        if (output->error) {
            failure = *output->error;
            return false;
        }
        return true;
    }
    bool Context::registered_asset(std::uint32_t target_kind,
        std::uint64_t key,
        std::optional<View> &operation_output,
        diagnostics::Failure &operation_failure,
        std::optional<std::size_t> field) {
        const RegistryIndex *prepared;
        if (!registry_index(target_kind, prepared, operation_failure)) {
            return false;
        }
        const auto &index = *prepared;
        if (!index.failures.empty()) {
            operation_failure = index.failures.front().second;
            return false;
        }
        if (const auto found = index.entries.find(key & name_mask); found != index.entries.end()) {
            const auto &entry = found->second.back();
            if (data.state_gap && (entry.completion < data.state_floor || data.default_clones.contains(entry.header))) {
                if (!require_registry_entry(target_kind, entry.header, key, operation_failure, field, entry.frontier)) {
                    return false;
                }
            }
            operation_output = std::optional{entry.header};
            return true;
        }
        for (auto it = previous.rbegin(); it != previous.rend(); ++it) {
            if (!check(operation_failure)) {
                return false;
            }

            std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> view_input_value;
            if (!(*it)->assets_by_identity(target_kind, key, view_input_value, operation_failure)) {
                return false;
            }
            auto view = std::move(view_input_value);
            if (view) {
                if (ByteSpan validated_bytes; !bytes(*view, validated_bytes, operation_failure)) {
                    return false;
                }
                if (!require_registry_entry(target_kind,
                        *view,
                        key,
                        operation_failure,
                        field,
                        (*it)->registry_frontier(target_kind, key, *view))) {
                    return false;
                }

                operation_output = std::move(view);
                return true;
            }
        }
        // 模型和表面按类型与低 63 位注册。只有本地和前置包都未命中时才证明缺失。
        const auto identity = key & name_mask;
        constexpr auto named = 0x3fffffffffffffffull;
        if (data.state_gap && (target_kind == 7 || target_kind == 8) && identity && identity != name_mask &&
            identity != named) {
            const localization::Text *reason = nullptr;
            const char *scope = "unbounded";
            if (data.registry_unbounded_gap) {
                reason = &*data.registry_unbounded_gap;
            } else {
                scope = "identity";
                if (!gap_affected(StateKeySpace::registry, identity, 0, reason, operation_failure, target_kind)) {
                    return false;
                }
                // 名称引用可经派生键触发默认注册。未读结构含名称哨兵时不能仅凭数值键缺席放行。
                if (!reason) {
                    scope = "name";
                    if (!gap_affected(StateKeySpace::registry, named, 0, reason, operation_failure)) {
                        return false;
                    }
                }
            }
            if (reason) {
                operation_failure = failure(0,
                    field.value_or(0),
                    "dependency_unresolved",
                    qcodex::localization::message("message.context.unverified_state_dependency",
                        {"asset_registry", std::format("{:016x}", key), *reason}) +
                        std::format(" [target_kind={}, gap={}]", target_kind, scope));
                return false;
            }
        } else if (!require_state("asset_registry", key, operation_failure, field)) {
            return false;
        }

        operation_output = std::optional<View>{};
        return true;
    }
    bool Context::registry_asset_completed(std::size_t asset, diagnostics::Failure &operation_failure) {
        auto &entry = data.assets.at(asset);
        entry.registry_frontier = {
            data.state_key_gaps.size(), data.state_key_gaps.empty() ? nullptr : data.state_key_gaps.back()};
        const auto found = registry_indexes.find(entry.kind);
        if (found == registry_indexes.end() || !entry.header) {
            return true;
        }
        std::uint64_t identity_value;
        if (diagnostics::Failure identity_failure;
            ![&](std::uint64_t &operation_output, diagnostics::Failure &operation_failure) -> bool {
            ByteSpan header;
            const ModelLayouts *layout;
            if (!bytes(*entry.header, header, operation_failure, &layout)) {
                return false;
            }
            std::uint64_t validation_value;
            if (!asset_identity(entry.kind, header, layout, validation_value, operation_failure)) {
                return false;
            }
            operation_output = validation_value;
            return true;
        }(identity_value, identity_failure)) {
            if (identity_failure.kind == diagnostics::FailureKind::cancelled) {
                operation_failure = identity_failure;
                return false;
            }
            if (transaction) {
                registry_undo.push_back({entry.kind, 0, found->second.failures.size(), RegistryUndo::Kind::failure});
            }
            found->second.failures.emplace_back(entry.completion.value_or(0), identity_failure);
            return true;
        }
        if (!entry.completion) {
            operation_failure = diagnostics::Failure{"initialization_defect",
                localization::message("message.registry.native_registration_serial_unavailable")};
            return false;
        }
        if (!found->second.error) {
            auto &history = found->second.entries[identity_value & name_mask];
            if (transaction) {
                registry_undo.push_back({entry.kind, identity_value & name_mask, history.size()});
            }
            history.push_back({*entry.completion, *entry.header, entry.registry_frontier});
        }
        return true;
    }
    View Context::redirect_default(View view) const {
        for (std::size_t n = 0; n < data.default_redirects.size(); ++n) {
            const auto found = data.default_redirects.find(view);
            if (found == data.default_redirects.end()) {
                break;
            }
            view = found->second;
        }
        return view;
    }
    bool Context::assign_registered_asset(std::uint32_t target_kind,
        std::uint64_t key,
        std::optional<View> &operation_output,
        diagnostics::Failure &operation_failure,
        std::optional<std::size_t> field) {
        std::optional<View> view;
        if (!registered_asset(target_kind, key, view, operation_failure, field)) {
            return false;
        }
        if (view) {
            operation_output = std::optional{redirect_default(*view)};
            return true;
        }
        if (!registry_defaults) {
            operation_output = std::optional<View>{};
            return true;
        }
        const auto size = registry_defaults->image_header_bytes(target_kind);
        const auto identity = registry_defaults->identity(target_kind);
        if (!size || !identity) {
            operation_output = std::optional<View>{};
            return true;
        }
        std::optional<View> registered;
        if (!registered_asset(target_kind, *identity, registered, operation_failure)) {
            return false;
        }
        if (!registered) {
            operation_output = std::optional<View>{};
            return true;
        }
        const auto source = redirect_default(*registered);
        ByteSpan input_bytes;
        if (!bytes(source, input_bytes, operation_failure)) {
            return false;
        }
        if (input_bytes.size() != *size) {
            operation_failure = diagnostics::Failure{"invalid_content",
                qcodex::localization::message(
                    "message.registry.registered_default_header_differs_from_native_type_extent")};
            return false;
        }
        Bytes header(input_bytes.begin(), input_bytes.end());
        const auto masked = key & name_mask;
        for (std::size_t n = 0; n < 8; ++n) {
            header[n] = static_cast<std::uint8_t>(masked >> (n * 8));
        }
        // The native runtime handle is derived state, never a portable GPU ID.
        std::fill(header.begin() + 16, header.begin() + 20, 0);
        View target;
        if (!allocate(*size, target, operation_failure)) {
            return false;
        }
        data.allocations[target.allocation] = std::move(header);
        const auto *bindings = &data.bindings;
        const auto *dependencies = &data.binding_dependencies;
        const auto *unresolved = &data.unresolved_bindings;
        if (source.owner != data.owner) {
            const auto owner = std::ranges::find_if(previous, [&](const auto &s) {
                return s->owns(source);
            });
            if (owner == previous.end()) {
                operation_failure = diagnostics::Failure{"invalid_view",
                    qcodex::localization::message("message.registry.registered_default_owner_is_absent")};
                return false;
            }
            bindings = &(*owner)->storage().bindings;
            dependencies = &(*owner)->storage().binding_dependencies;
            unresolved = &(*owner)->storage().unresolved_bindings;
        }
        std::vector<std::pair<std::size_t, std::vector<View>>> fields;
        for (const auto &[slot, values] : *bindings) {
            if (slot.first == source.allocation && slot.second >= source.offset &&
                slot.second < source.offset + source.size) {
                fields.emplace_back(slot.second - source.offset, values);
            }
        }
        for (const auto &[field, values] : fields) {
            for (const auto v : values) {
                ByteSpan validation;
                if (!bytes(v, validation, operation_failure)) {
                    return false;
                }
            }
            edit(data.bindings, {target.allocation, target.offset + field}) = values;
        }
        for (const auto &[slot, dependency] : *dependencies) {
            if (slot.first == source.allocation && slot.second >= source.offset &&
                slot.second < source.offset + source.size) {
                edit(data.binding_dependencies, {target.allocation, target.offset + slot.second - source.offset}) =
                    dependency;
            }
        }
        for (const auto &[slot, issue] : *unresolved) {
            if (slot.first == source.allocation && slot.second >= source.offset &&
                slot.second < source.offset + source.size) {
                edit(data.unresolved_bindings, {target.allocation, target.offset + slot.second - source.offset}) =
                    issue;
            }
        }
        if (records_source_positions()) {
            for (const auto [offset, length] : {std::pair<std::size_t, std::size_t>{8, 8}, {20, *size - 20}}) {
                auto to = target, from = source;
                to.offset += offset;
                from.offset += offset;
                to.size = length;
                from.size = length;
                data.native->aliases.emplace_back(to, from);
            }
        }
        data.default_clones.insert(target);
        if (transaction) {
            undo.emplace_back([this, target] {
                data.default_clones.erase(target);
            });
        }
        data.assets.push_back({target_kind, target, true, completed_assets});
        if (!registry_asset_completed(data.assets.size() - 1, operation_failure)) {
            return false;
        }

        if (completed_assets == SIZE_MAX) {
            operation_failure = diagnostics::Failure{"resource_limit",
                qcodex::localization::message("message.registry.native_registration_serial_exhausted")};
            return false;
        }
        ++completed_assets;
        operation_output = std::move(target);
        return true;
    }
    bool Context::register_default_replacement(std::size_t index, diagnostics::Failure &operation_failure) {
        const auto current = data.assets.at(index);
        if (current.kind != 14 || !current.header) {
            return true;
        }
        const auto header = *current.header;
        ByteSpan source;
        const ModelLayouts *layout;
        if (!bytes(header, source, operation_failure, &layout)) {
            return false;
        }
        if (!layout || !layout->image_failure.code.empty()) {
            operation_failure =
                layout ? layout->image_failure : diagnostics::Failure{"invalid_view", "Image source has no layout"};
            return false;
        }
        const auto &image = layout->image.coordinates;
        if (source.size() != image.root_size ||
            !(decode<std::uint32_t>(source.subspan(image.flags, sizeof(std::uint32_t))) & image.streamed_mask)) {
            return true;
        }
        std::uint64_t key;
        if (!asset_identity(current.kind, source, layout, key, operation_failure)) {
            return false;
        }

        std::optional<View> registered;
        std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> resolved_value;
        if (diagnostics::Failure resolved_failure;
            !registered_asset(current.kind, key, resolved_value, resolved_failure)) {
            if (resolved_failure.code != "dependency_unresolved" || !data.state_gap) {
                operation_failure = resolved_failure;
                return false;
            }
            return true;
        }
        registered = std::move(resolved_value);
        if (!registered) {
            return true;
        }
        const auto old = redirect_default(*registered);
        bool is_default = data.default_clones.contains(old);
        if (!is_default) {
            for (const auto &session : previous) {
                if (session->storage().default_clones.contains(old) &&
                    !session->storage().default_redirects.contains(old)) {
                    is_default = true;
                    break;
                }
            }
        }
        if (is_default) {
            edit(data.default_redirects, old) = header;
        }
        return true;
    }
    std::optional<RegistryFrontier> Session::registry_frontier(std::uint32_t kind, std::uint64_t key, View view) const {
        const std::lock_guard lock(asset_index_mutex);
        const auto index = asset_indexes.find(kind);
        if (index == asset_indexes.end() || index->second.keys.find(key & name_mask) == index->second.keys.end()) {
            return {};
        }
        std::optional<std::size_t> serial;
        std::optional<RegistryFrontier> result;
        for (const auto n : index->second.keys.at(key & name_mask)) {
            const auto &entry = this->data.assets[n];
            if (entry.header == view && entry.completion && (!serial || *entry.completion > *serial)) {
                serial = entry.completion;
                result = entry.registry_frontier;
            }
        }
        return result;
    }
    bool Session::assigned_asset(View parent,
        std::size_t at,
        std::optional<View> &operation_output,
        diagnostics::Failure &operation_failure) const {
        ByteSpan wire;
        if (!bytes(parent, wire, operation_failure)) {
            return false;
        }
        if (at > wire.size() || 8 > wire.size() - at) {
            operation_failure = diagnostics::Failure{
                "invalid_view", qcodex::localization::message("message.registry.asset_slot_exceeds_its_parent")};
            return false;
        }
        const BindingKey slot{parent.allocation, parent.offset + at};
        if (const auto ref = this->data.asset_references.find(slot);
            ref != this->data.asset_references.end() && ref->second.address_query) {
            operation_failure = diagnostics::Failure{"semantic_unknown",
                qcodex::localization::message(
                    "message.package.revisited_asset_slot_requires_a_native_address_registry_lookup")};
            return false;
        }
        if (this->data.bindings.contains(slot)) {
            return resolve(parent, at, operation_output, operation_failure);
        }
        operation_output = std::optional<View>{};
        return true;
    }
    std::optional<View> Session::default_redirect(View view) const {
        const auto found = this->data.default_redirects.find(view);
        return found == this->data.default_redirects.end() ? std::optional<View>{} : found->second;
    }
} // namespace qcodex::asset_readers::ff25::native::fastfile::zone
