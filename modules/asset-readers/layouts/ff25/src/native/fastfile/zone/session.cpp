#include <qcodex/measurement/scope.hpp>
#include "source_requests.hpp"
#include <qcodex/localization/message.hpp>
#include "zone.hpp"
#include "tables.hpp"
#include "../../model_record.hpp"
#include <format>
#include <unordered_set>

namespace qcodex::asset_readers::ff25::native::fastfile::zone {
    namespace {
        template<class Read>
        bool resolve_field(const Storage &data,
            const std::set<View> &imported,
            View view,
            std::size_t at,
            std::optional<View> &operation_output,
            diagnostics::Failure &operation_failure,
            Read &&read) {
            qcodex::asset_readers::ff25::native::fastfile::ByteSpan source;
            if (!read(view, source, operation_failure)) {
                return false;
            }
            if (at > source.size() || 8 > source.size() - at) {
                operation_failure = diagnostics::Failure{
                    "invalid_view", localization::message("message.session.reference_field_exceeds_parent")};
                return false;
            }
            const BindingKey slot{view.allocation, view.offset + at};
            if (const auto missing = data.unresolved_bindings.find(slot); missing != data.unresolved_bindings.end()) {
                operation_failure = diagnostics::Failure{missing->second.code, missing->second.message};
                return false;
            }
            if (const auto ref = data.asset_references.find(slot);
                ref != data.asset_references.end() && ref->second.address_query) {
                operation_failure = diagnostics::Failure{"semantic_unknown",
                    localization::message(
                        "message.package.revisited_asset_slot_requires_a_native_address_registry_lookup")};
                return false;
            }
            if (!decode<std::uint64_t>(source.subspan(at, 8))) {
                operation_output = std::optional<View>{};
                return true;
            }
            const auto found = data.bindings.find(slot);
            if (found == data.bindings.end()) {
                operation_failure = diagnostics::Failure{"input_missing",
                    localization::message("message.session.nonzero_field_has_no_materialized_source_binding")};
                return false;
            }
            if (found->second.size() != 1) {
                operation_failure = diagnostics::Failure{"ambiguous_reference",
                    localization::message("message.session.one_source_field_has_different_materialized_targets")};
                return false;
            }
            const auto target = found->second.front();
            if (data.unverified_allocations.contains({target.owner, target.allocation})) {
                operation_failure = diagnostics::Failure{"dependency_unresolved",
                    localization::message("message.context.unverified_state_dependency",
                        {"mutable_storage",
                            std::format("{}:{}", target.owner, target.allocation),
                            data.state_gap.value_or("")})};
                return false;
            }
            if (target.owner == data.owner) {
                qcodex::asset_readers::ff25::native::fastfile::ByteSpan validation;
                if (!read(target, validation, operation_failure)) {
                    return false;
                }
            } else if (!imported.contains(target)) {
                operation_failure = diagnostics::Failure{"invalid_view",
                    localization::message(
                        "message.session.reference_target_was_not_verified_against_its_owning_previous_session")};
                return false;
            }
            operation_output = std::optional{target};
            return true;
        }
        /** @brief 字段只借用已核验绑定；命名 Module 另须完整有序名称闭包，其余登记依赖仍交回原读取。 */
        struct SourceRequestAccess {
            Context &context;
            /// @brief 仅必需 streaminginfo 名称解码借用；记录原解析器已标为未解决的实际字段 token。
            std::set<std::uint64_t> *name_dependencies = nullptr;
            bool bytes(View view, ByteSpan &output, diagnostics::Failure &failure) const {
                if (context.data.unverified_allocations.contains({view.owner, view.allocation}) ||
                    context.data.default_clones.contains(view)) {
                    failure = {"dependency_unresolved", "Source request field requires verified native pool state"};
                    return false;
                }
                return context.bytes(view, output, failure);
            }
            const ModelLayouts *model_layouts(
                View view, diagnostics::Failure &failure, std::uint32_t *changelist = nullptr) const {
                ByteSpan verified;
                const ModelLayouts *layout;
                if (!context.bytes(view, verified, failure, &layout, changelist)) {
                    return nullptr;
                }
                if (!layout) {
                    failure = {"invalid_view", "Source request field has no source layout"};
                }
                return layout;
            }
            bool subview(
                View view, std::size_t at, std::size_t size, View &output, diagnostics::Failure &failure) const {
                return context.subview(view, at, size, output, failure);
            }
            bool resolve(View view, std::size_t at, std::optional<View> &output, diagnostics::Failure &failure) const {
                const bool resolved = resolve_field(context.data,
                    {},
                    view,
                    at,
                    output,
                    failure,
                    [&](View target, ByteSpan &bytes, diagnostics::Failure &error) {
                    return context.bytes(target, bytes, error);
                });
                if (!resolved && name_dependencies &&
                    context.data.unresolved_bindings.contains({view.allocation, view.offset + at})) {
                    ByteSpan raw;
                    if (context.bytes(view, raw, failure) && at <= raw.size() && raw.size() - at >= 8) {
                        const auto token = decode<std::uint64_t>(raw.subspan(at, 8)) & token_mask;
                        if (token) {
                            name_dependencies->insert(token);
                        }
                    }
                }
                return resolved;
            }
            bool asset_field(View view,
                std::size_t at,
                std::uint32_t kind,
                std::optional<View> &output,
                diagnostics::Failure &failure) const {
                ByteSpan source;
                if (!bytes(view, source, failure)) {
                    return false;
                }
                if (at > source.size() || source.size() - at < 8) {
                    failure = {"invalid_view", "Source request asset field exceeds its native header"};
                    return false;
                }
                const auto raw = decode<std::uint64_t>(source.subspan(at, 8));
                if (!raw) {
                    output.reset();
                    return true;
                }
                const auto found = context.data.asset_references.find({view.allocation, view.offset + at});
                const auto masked = raw & name_mask;
                if (context.source_request_names && kind == 378 && found != context.data.asset_references.end() &&
                    !found->second.name && !found->second.address_query && !found->second.unresolved) {
                    // 此分支仅消费本闭包完整读取并完成的 Module。asset_target 保留实际
                    // before/assigned binding；全体同 key Module 的字段等价在输出前另行核验。
                    if (!context.asset_target(view, at, kind, 0, output, failure)) {
                        return false;
                    }
                    if (!output) {
                        failure = {"input_missing", "Source request module has no completed local definition"};
                        return false;
                    }
                    return true;
                }
                // 闭包之外仅与 PackageGraph::asset_field 的匿名内联分支相同。
                // named/default/address-query 仍交原 available，不能用局部 header 代替 canonical 对象。
                if ((found != context.data.asset_references.end() &&
                        (found->second.kind != kind || found->second.name || found->second.address_query ||
                            found->second.unresolved)) ||
                    (masked != name_mask && masked != 0x3fffffffffffffff)) {
                    failure = {"dependency_unresolved", "Source request module requires ordered native registration"};
                    return false;
                }
                return resolve(view, at, output, failure);
            }
        };
        using VerifiedRecord = std::pair<std::optional<View>, std::optional<std::uint64_t>>;
        bool read_verified_record(Context &ctx,
            const Record &record,
            const AssetRange &range,
            VerifiedRecord &operation_output,
            diagnostics::Failure &operation_failure,
            bool &terminal_extent_failure,
            std::optional<std::size_t> *read_stop = nullptr) {
            terminal_extent_failure = false;
            bool extent_failure = false;
            const auto hint = ctx.wire_layout_hints.find(record.kind);
            auto known = hint == ctx.wire_layout_hints.end() ? WireLayoutMask{} : hint->second.first;
            const auto initial = hint == ctx.wire_layout_hints.end() ? WireLayoutMask{} : hint->second.second;
            const auto read = [&](VerifiedRecord &operation_output, diagnostics::Failure &operation_failure) -> bool {
                if (record.kind == UINT32_MAX) {
                    operation_failure = ctx.failure(0xb401880,
                        record.ordinal * 16,
                        "semantic_unknown",
                        qcodex::localization::message("message.session.unknown_asset_type_in_required_prefix",
                            {std::format("{:08x}", record.type_hash)}));
                    return false;
                }
                extent_failure = false;
                std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> header_input_value;
                if (!walk_serialized(ctx, record.kind, record.key, header_input_value, operation_failure)) {
                    return false;
                }
                auto header = std::move(header_input_value);
                if (!ctx.source_request_fields && ctx.cursor != ctx.physical_limit) {
                    extent_failure = true;
                    operation_failure = ctx.failure(0,
                        0,
                        "unsupported_layout",
                        qcodex::localization::message("message.session.native_asset_extent_differs",
                            {range.offset, range.size, ctx.cursor - range.offset}));
                    return false;
                }
                std::optional<std::uint64_t> identity;
                if (header) {
                    qcodex::asset_readers::ff25::native::fastfile::ByteSpan wire;
                    const ModelLayouts *layout;
                    if (!ctx.bytes(*header, wire, operation_failure, &layout)) {
                        return false;
                    }
                    std::uint64_t id;
                    if (!asset_identity(record.kind, wire, layout, id, operation_failure)) {
                        return false;
                    }
                    identity = id;
                }
                if (identity && (*identity & name_mask) != (range.key & name_mask)) {
                    operation_failure = ctx.failure(0,
                        0,
                        "unsupported_layout",
                        qcodex::localization::message(
                            "message.asset-directory.metadata_key_differs_from_its_direct_directory_reference"));
                    return false;
                }
                if (header && identity) {
                    ctx.observe_root_identity(*header, record.kind);
                }
                if (ctx.source_request_fields) {
                    std::vector<std::string> names;
                    if (!header ||
                        !(record.kind == 376
                                ? read_source_mode_names(SourceRequestAccess{ctx}, *header, names, operation_failure)
                                : read_source_transient_names(
                                      SourceRequestAccess{ctx}, *header, names, operation_failure, ctx.cancel))) {
                        return false;
                    }
                }
                operation_output = VerifiedRecord{header, identity};
                return true;
            };
            std::optional<diagnostics::Failure> failure;
            std::size_t failure_cursor = 0;
            bool structural_alternatives = true, failure_extent = false;
            const auto attempt = [&](std::optional<VerifiedRecord> &operation_output,
                                     diagnostics::Failure &operation_failure) -> bool {
                ctx.view_extent_failure = false;
                VerifiedRecord result_value;
                diagnostics::Failure result_failure;
                const bool result = read(result_value, result_failure);
                if (result) {
                    operation_output = std::optional{std::move(result_value)};
                    return true;
                }
                const auto &error = result_failure;
                // A proven wire alternative may mistake pointer bytes for a count.
                const bool bounded_extent =
                    error.code == "resource_limit" && ctx.view_extent_failure && ctx.wire_layout_used.any();
                if (error.kind == diagnostics::FailureKind::cancelled ||
                    (!asset::isolatable_content_error(error.code) && !bounded_extent)) {
                    operation_failure = diagnostics::Failure(error);
                    return false;
                }
                if (error.code != "unsupported_layout" && error.code != "object-bounds" && !bounded_extent) {
                    structural_alternatives = false;
                }
                if (!failure || ctx.cursor > failure_cursor) {
                    failure = error;
                    // 备选布局从源字段请求超过单个视图上限的范围时，只否决本解释。
                    // 保留诊断中的范围，由有序遍历隔离未核验记录并登记状态缺口。
                    if (bounded_extent) {
                        failure->code = "unsupported_layout";
                    }
                    failure_cursor = ctx.cursor;
                    failure_extent = extent_failure;
                }
                operation_output = std::optional<VerifiedRecord>{};
                return true;
            };
            ctx.wire_layout_choices = initial;
            ctx.wire_layout_used.reset();
            std::optional<VerifiedRecord> first;
            if (!attempt(first, operation_failure)) {
                return false;
            }
            // 先前条目的已闭合布局只作试读优先项。当前条目结构失败时，
            // 必须重新核验已恢复的备选配方，不能把旧条目的选择固化为来源级约束。
            if (!first && structural_alternatives) {
                known.reset();
            } else if (!first) {
                // 布局宽度用错时可能把原值读成共享引用。
                known.reset(static_cast<std::size_t>(WireLayout::material_root112));
                known.reset(static_cast<std::size_t>(WireLayout::light_auxiliary88));
                known.reset(static_cast<std::size_t>(WireLayout::xanim_event_expanded_mp));
                known.reset(static_cast<std::size_t>(WireLayout::xanim_transition_count28));
                known.reset(static_cast<std::size_t>(WireLayout::sight_shape_row168));
                known.reset(static_cast<std::size_t>(WireLayout::timelapse_sky));
                known.reset(static_cast<std::size_t>(WireLayout::timelapse_root64));
                known.reset(static_cast<std::size_t>(WireLayout::timelapse_tables_reordered));
                known.reset(static_cast<std::size_t>(WireLayout::ai_interaction_root176));
                known.reset(static_cast<std::size_t>(WireLayout::cinematic_motion_root1400));
                known.reset(static_cast<std::size_t>(WireLayout::sfx_body890));
                known.reset(static_cast<std::size_t>(WireLayout::mayhem_root128));
                known.reset(static_cast<std::size_t>(WireLayout::scriptable_event91_body32));
            }
            // 没有新布局选择时，第一次读取已经覆盖全部合法解释。
            // 保留当前事务，避免回滚后再次读取同一记录并清空已有注册表索引。
            if ((ctx.wire_layout_used & ~known).none()) {
                if (!first) {
                    terminal_extent_failure = failure_extent;
                    if (read_stop) {
                        *read_stop = failure_cursor;
                    }
                    operation_failure = diagnostics::Failure(*failure);
                    return false;
                }
                operation_output = *first;
                return true;
            }
            std::vector<std::pair<WireLayoutMask, WireLayoutMask>> tried{
                {ctx.wire_layout_used, initial & ctx.wire_layout_used}};
            std::vector<WireLayoutMask> candidates;
            std::unordered_set<WireLayoutMask> queued{initial};
            const auto alternatives = [&](WireLayoutMask choices, WireLayoutMask used) {
                for (std::size_t index = 0; index < used.size(); ++index) {
                    if (!used.test(index) || known.test(index)) {
                        continue;
                    }
                    auto next = choices;
                    next.flip(index);
                    if (queued.insert(next).second) {
                        candidates.push_back(next);
                    }
                }
            };
            alternatives(initial, ctx.wire_layout_used);
            std::optional<WireLayoutMask> selected = first ? std::optional{initial} : std::nullopt;
            std::optional<WireLayoutMask> conflicting;
            ctx.rollback_unit();
            for (std::size_t trial = 0; trial < candidates.size(); ++trial) {
                const auto choices = candidates[trial];
                // Choices never reached by a reader cannot change that interpretation.
                if (std::ranges::any_of(tried, [&](const auto &trial) {
                    return (choices & trial.first) == trial.second;
                })) {
                    continue;
                }
                if (!ctx.begin_unit(operation_failure)) {
                    return false;
                }

                ctx.wire_layout_choices = choices;
                ctx.wire_layout_used.reset();
                std::optional<VerifiedRecord> result;
                if (!attempt(result, operation_failure)) {
                    return false;
                }
                tried.emplace_back(ctx.wire_layout_used, choices & ctx.wire_layout_used);
                alternatives(choices, ctx.wire_layout_used);
                ctx.rollback_unit();
                if (result) {
                    if (selected) {
                        conflicting = choices;
                        break;
                    }
                    selected = choices;
                }
            }
            // Leave exactly one active unit for the caller's commit or isolation path.
            if (!ctx.begin_unit(operation_failure)) {
                return false;
            }

            if (conflicting) {
                ctx.deferred_layout = true;
                operation_failure = ctx.failure(0,
                    0,
                    "unsupported_layout",
                    qcodex::localization::message("message.session.native_wire_layout_is_ambiguous") +
                        std::format(" [wire_candidates={},{}]", selected->to_string(), conflicting->to_string()));
                return false;
            }
            if (!selected) {
                terminal_extent_failure = failure_extent && structural_alternatives;
                if (read_stop) {
                    *read_stop = failure_cursor;
                }
                operation_failure = diagnostics::Failure(*failure);
                return false;
            }
            ctx.wire_layout_choices = *selected;
            ctx.wire_layout_used.reset();
            VerifiedRecord result;
            if (!read(result, operation_failure)) {
                return false;
            }
            // The verified complete record or requested field interpretation supplies a preferred layout. Only an
            // interpretation whose other choices failed structural checks contributes
            // evidence; unresolved semantics never disprove another wire layout.
            if (structural_alternatives) {
                auto &bound = ctx.wire_layout_hints[record.kind];
                bound.first |= ctx.wire_layout_used;
                bound.second = (bound.second & ~ctx.wire_layout_used) | (*selected & ctx.wire_layout_used);
            }
            operation_output = std::move(result);
            return true;
        }
    } // namespace
    bool directory(Context &ctx, std::vector<Record> &operation_output, diagnostics::Failure &operation_failure) {
        std::pair<qcodex::asset_readers::ff25::native::fastfile::zone::View, bool> read_1;
        if (!ctx.read(48, read_1, operation_failure)) {
            return false;
        }
        const auto [header, _] = read_1;
        std::uint32_t read_2;
        if (!ctx.field<std::uint32_t>(header, 0, read_2, operation_failure, 0x24d9ae0)) {
            return false;
        }
        std::uint32_t read_3;
        if (!ctx.field<std::uint32_t>(header, 16, read_3, operation_failure, 0x24d9ae0)) {
            return false;
        }
        const auto string_count = read_2, asset_count = read_3;
        if (string_count > 0x7fffffff) {
            operation_failure = ctx.failure(0x1ea3970,
                0,
                "invalid_input",
                qcodex::localization::message("message.session.negative_signed_script_string_count"));
            return false;
        }
        auto scripts = std::make_shared<ScriptTable>();
        scripts->count = string_count;
        if (!ctx.with_stream(15, [&](Context &c, diagnostics::Failure &operation_failure) -> bool {
            std::uint64_t key;
            if (!c.field<std::uint64_t>(header, 8, key, operation_failure, 0x1ea3970)) {
                return false;
            }
            scripts->pointer = key;
            if (!key) {
                if (string_count) {
                    operation_failure = c.failure(0x1ea3970,
                        8,
                        "invalid_input",
                        qcodex::localization::message("message.session.null_script_string_array_has_nonzero_count"));
                    return false;
                }
                return true;
            }
            qcodex::asset_readers::ff25::native::fastfile::zone::Reference ref;
            if (!c.begin_reference(key, 1, false, ref, operation_failure, false)) {
                return false;
            }
            std::size_t read_1;
            if (!c.checked_size(string_count, 8, read_1, operation_failure, 0x1ea3970)) {
                return false;
            }
            std::pair<qcodex::asset_readers::ff25::native::fastfile::zone::View, bool> read_2;
            scripts->slots_offset = c.cursor;
            if (!c.read(read_1, read_2, operation_failure)) {
                return false;
            }
            const auto [allocation, recurse] = read_2;
            qcodex::asset_readers::ff25::native::fastfile::zone::View table;
            if (!c.bind_reference(ref, allocation, table, operation_failure)) {
                return false;
            }
            if (recurse) {
                scripts->slots.reserve(string_count);
                for (std::size_t n = 0; n < string_count; ++n) {
                    std::uint64_t pointer;
                    if (!c.field<std::uint64_t>(table, n * 8, pointer, operation_failure, 0x1ee1cb0)) {
                        return false;
                    }
                    ScriptTableSlot slot{pointer};
                    if (!c.with_stream(1, [&](Context &c, diagnostics::Failure &operation_failure) -> bool {
                        if (pointer) {
                            qcodex::asset_readers::ff25::native::fastfile::zone::Reference text_ref;
                            if (!c.begin_reference(pointer, 1, false, text_ref, operation_failure, false)) {
                                return false;
                            }
                            qcodex::asset_readers::ff25::native::fastfile::zone::View text;
                            slot.offset = c.cursor;
                            if (!c.cstring(text, operation_failure)) {
                                return false;
                            }
                            slot.length = c.cursor - slot.offset;
                            if (qcodex::asset_readers::ff25::native::fastfile::zone::View validated_view;
                                !c.bind_reference(text_ref, text, validated_view, operation_failure)) {
                                return false;
                            }
                            if (!c.finish_reference(text_ref, operation_failure)) {
                                return false;
                            }
                            c.data.script_strings.push_back(text);
                        }
                        return true;
                    }, operation_failure)) {
                        return false;
                    }
                    scripts->slots.push_back(slot);
                }
            }
            return c.finish_reference(ref, operation_failure);
        }, operation_failure)) {
            return false;
        }
        scripts->end = ctx.cursor;
        if (!ctx.with_stream(11, [&](Context &c, diagnostics::Failure &operation_failure) -> bool {
            std::uint64_t key;
            if (!c.field<std::uint64_t>(header, 0x18, key, operation_failure, 0x1f23720)) {
                return false;
            }
            std::uint32_t count;
            if (!c.field<std::uint32_t>(header, 0x20, count, operation_failure, 0x1f23720)) {
                return false;
            }
            if (key) {
                qcodex::asset_readers::ff25::native::fastfile::zone::Reference ref;
                if (!c.begin_reference(key, 1, false, ref, operation_failure, false)) {
                    return false;
                }
                std::size_t read_1;
                if (!c.checked_size(count, 4, read_1, operation_failure, 0x1f23720, 0x20)) {
                    return false;
                }
                std::pair<qcodex::asset_readers::ff25::native::fastfile::zone::View, bool> read_2;
                if (!c.read(read_1, read_2, operation_failure)) {
                    return false;
                }
                const auto [object, _] = read_2;
                if (qcodex::asset_readers::ff25::native::fastfile::zone::View validated_view;
                    !c.bind_reference(ref, object, validated_view, operation_failure)) {
                    return false;
                }
                if (!c.finish_reference(ref, operation_failure)) {
                    return false;
                }
            }

            return true;
        }, operation_failure)) {
            return false;
        }
        qcodex::asset_readers::ff25::native::fastfile::zone::View entries;
        if (!ctx.with_stream(
                15, [&](Context &c, View &operation_output, diagnostics::Failure &operation_failure) -> bool {
            std::uint64_t read_1;
            if (!c.field<std::uint64_t>(header, 0x28, read_1, operation_failure, 0x24d9ae0)) {
                return false;
            }
            if (!read_1 && asset_count) {
                operation_failure = c.failure(0x24d9ae0,
                    0x28,
                    "invalid_input",
                    qcodex::localization::message("message.session.null_asset_table_has_nonzero_count"));
                return false;
            }

            std::size_t read_2;
            if (!c.checked_size(asset_count, 16, read_2, operation_failure, 0x24d9ae0, 0x10)) {
                return false;
            }
            std::pair<qcodex::asset_readers::ff25::native::fastfile::zone::View, bool> read_3;
            if (!c.read(read_2, read_3, operation_failure)) {
                return false;
            }
            operation_output = read_3.first;
            return true;
        }, entries, operation_failure)) {
            return false;
        }
        std::vector<Record> records;
        records.reserve(asset_count);
        for (std::size_t n = 0; n < asset_count; ++n) {
            if (!ctx.check(operation_failure)) {
                return false;
            }

            std::uint32_t hash;
            if (!ctx.field<std::uint32_t>(entries, n * 16, hash, operation_failure, 0xb401880)) {
                return false;
            }
            std::uint64_t key;
            if (!ctx.field<std::uint64_t>(entries, n * 16 + 8, key, operation_failure, 0xb401880)) {
                return false;
            }
            records.push_back({n, hash, type_kind(hash).value_or(UINT32_MAX), key, {}, {}});
        }
        ctx.data.script_table = std::move(scripts);
        operation_output = std::move(records);
        return true;
    }
    bool prepare_directory(ByteSpan input,
        AssetDirectory &output,
        std::shared_ptr<const PreparedDirectory> &prepared,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        Context context(input, {}, stop, false);
        std::vector<Record> records;
        if (!context.initialize(failure) || !directory(context, records, failure)) {
            return false;
        }
        if (records.size() != output.assets.size()) {
            failure = {"invalid_asset_metadata", "Native directory count differs from effective metadata"};
            return false;
        }
        for (std::size_t n = 0; n < records.size(); ++n) {
            const auto &record = records[n];
            const auto &metadata = output.assets[n];
            const auto token = record.key & name_mask;
            if (record.type_hash != metadata.type_hash ||
                (token && token != name_mask && token != 0x3fffffffffffffffull &&
                    token != (metadata.key & name_mask))) {
                failure = {"invalid_asset_metadata", "Native directory identity differs from effective metadata"};
                return false;
            }
        }
        output.directory_end = context.cursor;
        QCODEX_MEASURE_COUNT(Ff25::Native::DirectoryPreparations, 1);
        auto result = std::make_shared<PreparedDirectory>();
        result->bytes = sizeof(PreparedDirectory) + sizeof(Context) + records.capacity() * sizeof(Record) + 4096;
        for (const auto &allocation : context.data.allocations) {
            result->bytes += allocation.capacity() + 64;
        }
        result->bytes += context.data.bindings.size() * 192 + context.data.name_pool.size() * 128 +
            context.data.shared_cache.size() * 160;
        result->bytes += context.data.script_strings.capacity() * sizeof(View) +
            context.data.script_string_sources.size() * 128 + sizeof(ScriptTable) +
            context.data.script_table->slots.capacity() * sizeof(ScriptTableSlot);
        result->records = std::move(records);
        result->context = std::make_shared<Context>(std::move(context));
        prepared = std::move(result);
        return true;
    }
    bool Session::read_source_request_fields(WireInput input,
        const AssetDirectory &ranges,
        const PreparedDirectory &prepared_directory,
        std::vector<SourceRequestField> &operation_output,
        bool &independent,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel,
        std::shared_ptr<const RegistryDefaults> defaults) try {
        independent = false;
        if (!prepared_directory.context || prepared_directory.records.size() != ranges.assets.size() ||
            ranges.directory_end > input.size()) {
            operation_failure = {"invalid_asset_metadata", "Source requests require the verified source directory"};
            return false;
        }
        std::vector<std::size_t> targets;
        for (std::size_t n = 0; n < ranges.assets.size(); ++n) {
            const auto &range = ranges.assets[n];
            const auto &record = prepared_directory.records[n];
            if (record.ordinal != n || record.type_hash != range.type_hash || range.offset > input.size() ||
                range.size > input.size() - range.offset) {
                operation_failure = {"invalid_asset_metadata", "Source request extent differs from its directory"};
                return false;
            }
            if (range.type_hash == 0x29c39002 || range.type_hash == 0xe4ea2a5f) {
                targets.push_back(n);
            }
        }
        Context context(input, {}, cancel, false);
        if (!context.initialize(operation_failure)) {
            return false;
        }
        context.restore_directory(*prepared_directory.context);
        context.registry_defaults = std::move(defaults);
        context.project_values = true;
        context.source_request_fields = true;
        bool prefix_unknown = false;
        std::vector<SourceRequestField> fields;
        fields.reserve(targets.size());
        for (const auto ordinal : targets) {
            if (!context.check(operation_failure)) {
                return false;
            }
            if (ordinal && !prefix_unknown) {
                if (!context.state_barrier("unprepared_source_request_prefix", operation_failure)) {
                    return false;
                }
                prefix_unknown = true;
            }
            const auto &range = ranges.assets[ordinal];
            const auto &record = prepared_directory.records[ordinal];
            context.cursor = static_cast<std::size_t>(range.offset);
            context.physical_limit = static_cast<std::size_t>(range.offset + range.size);
            context.ordinal = ordinal;
            context.kind = record.kind;
            if (!context.begin_unit(operation_failure)) {
                return false;
            }
            VerifiedRecord value;
            diagnostics::Failure field_failure;
            bool terminal_extent_failure;
            const bool verified =
                read_verified_record(context, record, range, value, field_failure, terminal_extent_failure);
            if (verified && (!context.asset_stack.empty() || context.pending)) {
                operation_failure = {"initialization_defect", "Source request native unit did not close"};
                return false;
            }
            SourceRequestField field{ordinal, range.type_hash, range.key, {}};
            const bool projected = verified && value.first &&
                (range.type_hash == 0x29c39002
                        ? read_source_mode_names(SourceRequestAccess{context}, *value.first, field.names, field_failure)
                        : read_source_transient_names(
                              SourceRequestAccess{context}, *value.first, field.names, field_failure, cancel));
            // 同源目录固定完整物理 range；本投影只核验所需字段及定位它们的前序字节，
            // 不将未消费尾部当作完整资产。所有 unit 效果均丢弃；真实池依赖仍交回一次有序准备。
            context.rollback_unit();
            if (!projected) {
                // 部分字段候选尚未取得完整布局资格时，字段不可用不等于整个来源失败。
                // 例如 streaminginfo 的 224B 短候选会被 200B 名称合同拒绝；交回原完整
                // names/available 路径核验范围和全部备选，不把该诊断改作合法布局证据。
                if (!field_failure.code.empty() &&
                    (field_failure.kind == diagnostics::FailureKind::cancelled ||
                        (!asset::isolatable_content_error(field_failure.code) &&
                            field_failure.code != "dependency_visibility_unavailable" &&
                            field_failure.code != "dependency_visibility_unsupported_layout"))) {
                    operation_failure = std::move(field_failure);
                    return false;
                }
                operation_output.clear();
                return true;
            }
            fields.push_back(std::move(field));
        }
        if (!context.check(operation_failure)) {
            return false;
        }
        operation_output = std::move(fields);
        independent = true;
        return true;
    } catch (const std::bad_alloc &) {
        operation_failure = {
            "resource_limit", localization::message("message.session.native_session_allocation_failed")};
        return false;
    }
    bool Session::read_source_request_names(WireInput input,
        const AssetDirectory &ranges,
        const PreparedDirectory &prepared_directory,
        std::vector<SourceRequestField> &operation_output,
        bool &independent,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel,
        std::shared_ptr<const RegistryDefaults> defaults,
        memory::Budget &budget,
        memory::Lease &workspace,
        std::uint64_t base_bytes) try {
        independent = false;
        if (!prepared_directory.context || prepared_directory.records.size() != ranges.assets.size() ||
            ranges.directory_end > input.size()) {
            operation_failure = {"invalid_asset_metadata", "Module names require the verified source directory"};
            return false;
        }
        // 1C97F20 的实际固定调用者：376 的 array/frontend 与154+28；后者由155、185引入。
        // streaminginfo 的 typed XAsset 分派可以再内联这些类型，故76必须走完整原 walker。
        // 其它 unit 不是被认作无写入：保留原 StateKeyGap，只有实际所需 token 的精确负证明可排除。
        std::vector<bool> selected(ranges.assets.size());
        for (std::size_t n = 0; n < ranges.assets.size(); ++n) {
            const auto &range = ranges.assets[n];
            const auto &record = prepared_directory.records[n];
            if (record.ordinal != n || record.type_hash != range.type_hash || range.offset > input.size() ||
                range.size > input.size() - range.offset) {
                operation_failure = {"invalid_asset_metadata", "Module name extent differs from its source directory"};
                return false;
            }
            selected[n] = record.kind == 76 || record.kind == 154 || record.kind == 155 || record.kind == 185 ||
                record.kind == 376 || record.kind == 378;
        }
        std::set<std::uint64_t> name_dependencies, module_dependencies;
        // selected 只增不减。仅对整组仍全部跳过的目录区间复用同一输入的负筛。
        std::vector<std::shared_ptr<const StateKeyGap>> evidence(selected.size());
        std::vector<GapFilter> filters(selected.size() / GapFilter::width);
        std::size_t filter_bytes = filters.capacity() * sizeof(GapFilter);
        for (;;) {
            Context context(input, {}, cancel, false);
            if (!context.initialize(operation_failure)) {
                return false;
            }
            context.restore_directory(*prepared_directory.context);
            context.registry_defaults = defaults;
            context.project_values = true;
            context.source_request_names = true;
            QCODEX_MEASURE_SCOPE(Ff25::Native::SourceNamePass);
            std::size_t consecutive = 0;
            std::size_t reused = 0;
            std::size_t pending_bytes = 0;
            for (const auto &gap : evidence) {
                if (gap) {
                    pending_bytes += gap->retained_bytes() + gap->reason.storage_bytes();
                }
            }
            std::vector<std::pair<std::size_t, View>> requests;
            struct Module {
                std::uint64_t type_count, group;
                std::vector<std::string> names;
            };
            std::map<std::uint64_t, Module> modules;
            std::vector<SourceRequestField> fields;
            // 目录恢复、精确 gap 和完整 walker 都有实际拥有型容器；BODY×3仅为初始估计。
            // 同一工作区按容量增长，直到 Context、回放证据和临时名称全部析构后才可缩小。
            const auto account = [&] {
                const auto nodes = [](const auto &values) {
                    return std::uint64_t(values.size()) *
                        (sizeof(typename std::remove_cvref_t<decltype(values)>::value_type) + 4 * sizeof(void *));
                };
                const auto diagnostic = [](const auto &failure) {
                    return failure.code.capacity() + failure.message.storage_bytes();
                };
                const auto names_bytes = [](const auto &names) {
                    std::uint64_t bytes = names.capacity() * sizeof(std::string);
                    for (const auto &name : names) {
                        bytes += name.capacity();
                    }
                    return bytes;
                };
                const auto &data = context.data;
                auto bytes = std::uint64_t(sizeof(Context)) + context.allocated;
                bytes += data.allocations.capacity() * sizeof(Bytes);
                for (const auto &allocation : data.allocations) {
                    bytes += allocation.capacity() - allocation.size();
                }
                bytes += context.borrowed.capacity() * sizeof(decltype(context.borrowed)::value_type);
                bytes += data.assets.capacity() * sizeof(Asset) + data.script_strings.capacity() * sizeof(View);
                bytes += nodes(data.configured_record_variants);
                bytes += data.state_key_gaps.capacity() * sizeof(decltype(data.state_key_gaps)::value_type);
                // Context::allocated已包含每个StateKeyGap的实际retained_bytes()，不能重复计正文。
                for (const auto &gap : data.state_key_gaps) {
                    bytes += gap->reason.storage_bytes();
                }
                bytes += nodes(data.bindings) + nodes(data.asset_references) + nodes(data.name_pool) +
                    nodes(data.shared_cache) + nodes(data.script_string_sources) + nodes(data.binding_dependencies) +
                    nodes(data.unresolved_bindings) + nodes(data.name_gap_limits) + nodes(data.verified_names) +
                    nodes(data.verified_shared) + nodes(data.unverified_names) + nodes(data.unverified_allocations) +
                    nodes(data.default_clones) + nodes(data.default_redirects);
                for (const auto &[_, targets] : data.bindings) {
                    bytes += targets.capacity() * sizeof(View);
                }
                for (const auto &[_, reference] : data.asset_references) {
                    if (reference.unresolved) {
                        bytes += diagnostic(*reference.unresolved);
                    }
                }
                for (const auto &[_, value] : data.binding_dependencies) {
                    bytes += value.capacity();
                }
                for (const auto &[_, value] : data.unverified_names) {
                    bytes += value.capacity();
                }
                for (const auto &[_, value] : data.unresolved_bindings) {
                    bytes += diagnostic(value);
                }
                for (const auto *text :
                    {&data.shared_unbounded_gap, &data.registry_unbounded_gap, &data.state_gap, &data.name_gap}) {
                    if (*text) {
                        bytes += (*text)->storage_bytes();
                    }
                }
                bytes += nodes(context.wire_layout_hints) + nodes(context.registry_indexes) +
                    nodes(context.gap_proofs) + nodes(context.previous_cache);
                bytes += context.registry_undo.capacity() * sizeof(decltype(context.registry_undo)::value_type) +
                    context.undo.capacity() * sizeof(decltype(context.undo)::value_type) +
                    context.asset_stack.capacity() * sizeof(std::size_t) +
                    context.buffer_descriptors.capacity() * sizeof(BufferDescriptor);
                for (const auto &[_, index] : context.registry_indexes) {
                    bytes +=
                        nodes(index.entries) + index.failures.capacity() * sizeof(decltype(index.failures)::value_type);
                    for (const auto &[key, history] : index.entries) {
                        bytes += history.capacity() * sizeof(RegistryEntry);
                    }
                    for (const auto &[completion, failure] : index.failures) {
                        bytes += diagnostic(failure);
                    }
                    if (index.error) {
                        bytes += diagnostic(*index.error);
                    }
                }
                bytes += filter_bytes + context.gap_blocks.capacity() * sizeof(Context::GapBlock);
                bytes += pending_bytes + evidence.capacity() * sizeof(evidence.front()) +
                    requests.capacity() * sizeof(decltype(requests)::value_type) + (selected.capacity() + 7) / 8 +
                    nodes(name_dependencies) + nodes(module_dependencies) + nodes(modules);
                for (const auto &[_, module] : modules) {
                    bytes += names_bytes(module.names);
                }
                bytes += fields.capacity() * sizeof(SourceRequestField);
                for (const auto &field : fields) {
                    bytes += names_bytes(field.names);
                }
                if (!budget.grow(workspace, base_bytes + bytes, operation_failure)) {
                    // 联合负筛是可选加速，先归还它的工作集，不能挤掉独立的原始证据。
                    if (filters.empty()) {
                        return false;
                    }
                    context.gap_blocks.clear();
                    std::vector<GapFilter>().swap(filters);
                    bytes -= filter_bytes;
                    filter_bytes = 0;
                    operation_failure = {};
                    if (!budget.grow(workspace, base_bytes + bytes, operation_failure)) {
                        return false;
                    }
                }
                workspace.observe(base_bytes + bytes, false);
                return true;
            };
            const auto preserve = [&](std::size_t ordinal) {
                ByteSpan serialized;
                const auto &range = ranges.assets[ordinal];
                const auto &record = prepared_directory.records[ordinal];
                const auto before = context.data.state_key_gaps.size();
                auto &gap = evidence[ordinal];
                if (gap) {
                    pending_bytes -= gap->retained_bytes() + gap->reason.storage_bytes();
                    serialized = gap->serialized;
                } else if (!input.read(range.offset, range.size, serialized, operation_failure, cancel)) {
                    return false;
                }
                if (!context.state_barrier(std::format("source_request_names:ordinal:{}", ordinal),
                        operation_failure,
                        true,
                        serialized,
                        record.key,
                        std::pair{record.kind, range.key},
                        gap)) {
                    return false;
                }
                if (context.data.state_key_gaps.size() != before + 1) {
                    consecutive = 0;
                    gap.reset();
                    return true;
                }
                reused += gap == context.data.state_key_gaps.back();
                gap = context.data.state_key_gaps.back();
                ++consecutive;
                constexpr auto width = GapFilter::width;
                if (!filters.empty() && (ordinal + 1) % width == 0 && consecutive >= width) {
                    auto &filter = filters[ordinal / width];
                    if (filter.bits.empty()) {
                        const auto group = std::span(context.data.state_key_gaps).last(width);
                        if (!filter.build(group, cancel)) {
                            operation_failure = diagnostics::cancellation_failure();
                            return false;
                        }
                        filter_bytes += filter.bits.capacity() * sizeof(std::uint64_t);
                    }
                    context.gap_blocks.push_back({before + 1 - width, &filter});
                }
                return true;
            };
            for (std::size_t n = 0; n < ranges.assets.size(); ++n) {
                if (!context.check(operation_failure)) {
                    return false;
                }
                const auto &range = ranges.assets[n];
                const auto &record = prepared_directory.records[n];
                if (!selected[n]) {
                    if (!preserve(n)) {
                        return false;
                    }
                    if (base_bytes + filter_bytes + pending_bytes + context.allocated > workspace.bytes() &&
                        !account()) {
                        return false;
                    }
                    continue;
                }
                context.cursor = static_cast<std::size_t>(range.offset);
                context.physical_limit = static_cast<std::size_t>(range.offset + range.size);
                context.ordinal = n;
                context.kind = record.kind;
                consecutive = 0;
                // 此闭包只复用完整原 walker。部分字段快路已在之前单独尝试；
                // 这里不把376未消费尾部的池写入或378的未闭绑定当作已知。
                if (!context.begin_unit(operation_failure)) {
                    return false;
                }
                VerifiedRecord value;
                diagnostics::Failure field_failure;
                bool terminal_extent_failure;
                if (!read_verified_record(context, record, range, value, field_failure, terminal_extent_failure)) {
                    if (!account()) {
                        return false;
                    }
                    context.rollback_unit();
                    if (field_failure.kind == diagnostics::FailureKind::cancelled ||
                        !asset::isolatable_content_error(field_failure.code)) {
                        operation_failure = std::move(field_failure);
                        return false;
                    }
                    // 未完成的真实 producer 不能被部分字段或目录同 key 替代。
                    return true;
                }
                if (!context.asset_stack.empty() || context.pending || !value.first) {
                    context.rollback_unit();
                    return true;
                }
                if (!account()) {
                    return false;
                }
                context.commit_unit();
                if (record.kind == 376 || record.kind == 76) {
                    requests.emplace_back(n, *value.first);
                }
                const auto end = static_cast<std::size_t>(range.offset + range.size);
                if (context.cursor != end) {
                    return true;
                }
            }
            QCODEX_MEASURE_COUNT(Ff25::Native::SourceEvidenceReused, reused);
            QCODEX_MEASURE_COUNT(Ff25::Native::SourceGapBlocks, context.gap_blocks.size());
            if (context.data.shared_unbounded_gap || context.data.registry_unbounded_gap) {
                // 保留证据超预算时，原 Context 已提升为不透明边界；不能伪造精确负证明。
                return true;
            }
            const SourceRequestAccess access{context};
            bool names_closed = true;
            const auto dependency = [&](View parent, std::size_t at) {
                ByteSpan raw;
                if (!context.bytes(parent, raw, operation_failure) || at > raw.size() || raw.size() - at < 8) {
                    return false;
                }
                const auto key = decode<std::uint64_t>(raw.subspan(at, 8));
                if (key && (key & token_mask)) {
                    name_dependencies.insert(key & token_mask);
                }
                names_closed = false;
                return true;
            };
            for (const auto &asset : context.data.assets) {
                if (!context.check(operation_failure)) {
                    return false;
                }
                if (asset.kind != 378) {
                    continue;
                }
                if (!asset.success || !asset.header || context.data.default_clones.contains(*asset.header)) {
                    return true;
                }
                ByteSpan header;
                diagnostics::Failure missing;
                if (!access.bytes(*asset.header, header, missing)) {
                    if (missing.kind == diagnostics::FailureKind::cancelled ||
                        !asset::isolatable_content_error(missing.code)) {
                        operation_failure = std::move(missing);
                        return false;
                    }
                    return true;
                }
                const auto *layout = source_module_layout(access, *asset.header, missing);
                if (!layout) {
                    return true;
                }
                const auto &names_field = *layout->child("names");
                const auto &text_field = *names_field.element->child("text");
                const auto key = decode<std::uint64_t>(
                                     header.subspan(layout->wire.at("registered_asset_key"), sizeof(std::uint64_t))) &
                    name_mask;
                if (!key) {
                    return true;
                }
                module_dependencies.insert(key);
                const auto count =
                    decode<std::uint32_t>(header.subspan(names_field.count_offset, sizeof(std::uint32_t)));
                std::optional<View> rows;
                if (!access.resolve(*asset.header, names_field.offset, rows, missing)) {
                    if (!dependency(*asset.header, names_field.offset)) {
                        return false;
                    }
                    continue;
                }
                if ((count && !rows) || (rows && rows->size != std::uint64_t(count) * names_field.stride)) {
                    return true;
                }
                bool module_closed = true;
                if (rows) {
                    for (std::uint32_t index = 0; index < count; ++index) {
                        std::optional<View> text;
                        const auto at = std::size_t(index) * names_field.stride + text_field.offset;
                        if (!access.resolve(*rows, at, text, missing)) {
                            if (!dependency(*rows, at)) {
                                return false;
                            }
                            module_closed = false;
                        }
                    }
                }
                if (!module_closed) {
                    continue;
                }
                const auto opaque =
                    decode<std::uint32_t>(header.subspan(layout->wire.at("opaque_prefix_word"), sizeof(std::uint32_t)));
                Module module{(std::uint64_t(count) << 32) | opaque,
                    decode<std::uint64_t>(header.subspan(layout->wire.at("opaque_suffix"), sizeof(std::uint64_t))),
                    {}};
                if (!read_source_module_names(access, *asset.header, module.names, missing)) {
                    return true;
                }
                const auto [prior, inserted] = modules.try_emplace(key, std::move(module));
                if (!inserted &&
                    (prior->second.type_count != module.type_count || prior->second.group != module.group ||
                        prior->second.names != module.names)) {
                    // 名称投影不能依目录先后挑一个同 key 定义；真实有序 fallback 保留原资产语义。
                    return true;
                }
            }
            for (const auto &[_, reference] : context.data.asset_references) {
                if (reference.kind != 378) {
                    continue;
                }
                if (reference.name || reference.address_query) {
                    return true;
                }
                const auto key = reference.key & name_mask;
                if (key != name_mask && key != 0x3fffffffffffffff) {
                    module_dependencies.insert(key);
                }
            }
            // 76 的文件表、extra 与 synthetic 名称也可能引用前序 CString 池。
            // 先运行原必需字段解码，把真实 unresolved slot 纳入同一 gap/replay 闭包；
            // 不从诊断文本猜 token，也不发布已解出的部分字段。
            const SourceRequestAccess transient_access{context, &name_dependencies};
            fields.reserve(requests.size());
            for (const auto &[ordinal, header] : requests) {
                const auto &range = ranges.assets[ordinal];
                SourceRequestField field{ordinal, range.type_hash, range.key, {}};
                diagnostics::Failure missing;
                const bool decoded = range.type_hash == 0x29c39002
                    ? read_source_mode_names(access, header, field.names, missing)
                    : read_source_transient_names(transient_access, header, field.names, missing, cancel);
                if (!decoded) {
                    if (missing.kind == diagnostics::FailureKind::cancelled ||
                        !asset::isolatable_content_error(missing.code)) {
                        operation_failure = std::move(missing);
                        return false;
                    }
                    names_closed = false;
                    continue;
                }
                fields.push_back(std::move(field));
            }
            bool expanded = false;
            for (std::size_t ordinal = 0; ordinal < evidence.size(); ++ordinal) {
                auto &gap = evidence[ordinal];
                if (!gap) {
                    continue;
                }
                if (!context.check(operation_failure)) {
                    return false;
                }
                const bool needed_name = std::ranges::any_of(name_dependencies, [&](const auto key) {
                    return gap->contains(key, StateKeySpace::names);
                });
                const bool needed_module = std::ranges::any_of(module_dependencies, [&](const auto key) {
                    return gap->contains(key, StateKeySpace::registry, 378);
                });
                if (needed_name || needed_module) {
                    selected[ordinal] = true;
                    gap.reset();
                    expanded = true;
                }
            }
            if (!account()) {
                return false;
            }
            if (expanded) {
                // 精确窗口只定位待核 unit，绝不证明其类型/字符串值。下轮完整原 walker
                // 成功后才有实际 producer；从目录起点重放，保留首写、回滚及登记顺序。
                continue;
            }
            if (!names_closed) {
                return true;
            }
            if (!context.check(operation_failure)) {
                return false;
            }
            if (!account()) {
                return false;
            }
            operation_output = std::move(fields);
            independent = true;
            return true;
        }
    } catch (const std::bad_alloc &) {
        operation_failure = {
            "resource_limit", localization::message("message.session.native_session_allocation_failed")};
        return false;
    }
    bool Session::read_model_names(WireInput input,
        const AssetDirectory &ranges,
        std::shared_ptr<const PreparedDirectory> prepared_directory,
        std::vector<ModelNameField> &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel,
        std::shared_ptr<const RegistryDefaults> defaults,
        const std::function<bool(std::size_t, std::shared_ptr<const Session> &, diagnostics::Failure &)>
            &prepare_ordered) try {
        QCODEX_MEASURE_SCOPE(Ff25::Native::ReadModelNameFields);
        if (!prepared_directory || !prepared_directory->context ||
            prepared_directory->records.size() != ranges.assets.size() || ranges.directory_end > input.size()) {
            operation_failure = {"invalid_asset_metadata", "Model names require the verified source directory"};
            return false;
        }
        struct Field {
            ModelNameField value;
            bool ready = false;
        };
        std::vector<Field> fields;
        for (std::size_t n = 0; n < ranges.assets.size(); ++n) {
            const auto &range = ranges.assets[n];
            const auto &record = prepared_directory->records[n];
            if (record.ordinal != n || record.type_hash != range.type_hash || range.offset > input.size() ||
                range.size > input.size() - range.offset) {
                operation_failure = {"invalid_asset_metadata", "Model name extent differs from its source directory"};
                return false;
            }
            if (range.type_hash == 0xddc67364) {
                fields.push_back({{n, range.key, {}}, false});
            }
        }
        std::size_t independent = 0;
        // 名称字段只保留文本。独立Context在有序前缀准备前销毁，不叠加保留两份arena。
        {
            Context context(input, {}, cancel, false);
            if (!context.initialize(operation_failure)) {
                return false;
            }
            context.restore_directory(*prepared_directory->context);
            context.registry_defaults = defaults;
            context.project_values = false;
            context.model_name_fields = true;
            bool prefix_unknown = false;
            for (auto &field : fields) {
                const auto ordinal = field.value.ordinal;
                const auto &range = ranges.assets[ordinal];
                const auto &record = prepared_directory->records[ordinal];
                if (!context.check(operation_failure)) {
                    return false;
                }
                if (ordinal && !prefix_unknown) {
                    // 未执行的前序记录可能写任意池；只建立一次保守边界，避免逐模型复制/遍历目录状态。
                    if (!context.state_barrier("unprepared_model_prefix", operation_failure)) {
                        return false;
                    }
                    prefix_unknown = true;
                }
                context.cursor = static_cast<std::size_t>(range.offset);
                context.physical_limit = static_cast<std::size_t>(range.offset + range.size);
                context.ordinal = ordinal;
                context.kind = 8;
                if (!context.begin_unit(operation_failure)) {
                    return false;
                }
                diagnostics::Failure field_failure;
                const auto projected = [&] {
                    std::optional<View> header;
                    if (!walk_serialized(context, 8, record.key, header, field_failure)) {
                        return false;
                    }
                    if (!header) {
                        if (context.cursor != context.physical_limit) {
                            field_failure = {"unsupported_layout", "Absent model header leaves serialized content"};
                            return false;
                        }
                        return true;
                    }
                    ByteSpan bytes;
                    const ModelLayouts *layout;
                    std::uint64_t identity;
                    if (!context.bytes(*header, bytes, field_failure, &layout)) {
                        return false;
                    }
                    if (!layout) {
                        field_failure = {"invalid_view", "Model name source has no layout"};
                        return false;
                    }
                    if (!asset_identity(8, bytes, layout, identity, field_failure)) {
                        return false;
                    }
                    if ((identity & name_mask) != (range.key & name_mask)) {
                        field_failure = {"unsupported_layout", "Model name header identity differs from metadata"};
                        return false;
                    }
                    std::optional<View> text;
                    if (!resolve_field(context.data,
                            {},
                            *header,
                            layout->model.at("name"),
                            text,
                            field_failure,
                            [&](View view, ByteSpan &bytes, diagnostics::Failure &failure) {
                        return context.bytes(view, bytes, failure);
                    })) {
                        return false;
                    }
                    if (text) {
                        std::optional<std::string> name;
                        if (!context.bytes(*text, bytes, field_failure) ||
                            !model_name_text(bytes, name, field_failure)) {
                            return false;
                        }
                        field.value.text = name.value_or("");
                    }
                    field.value.key = identity;
                    return true;
                }();
                // 字段已读取也只作为名称证据；未读尾部的注册、共享及别名效果始终丢弃。
                context.rollback_unit();
                if (!projected) {
                    if (field_failure.kind == diagnostics::FailureKind::cancelled ||
                        !asset::isolatable_content_error(field_failure.code)) {
                        operation_failure = std::move(field_failure);
                        return false;
                    }
                    continue;
                }
                field.ready = true;
                ++independent;
            }
        }
        QCODEX_MEASURE_COUNT(Ff25::Native::ModelNameFieldTargets, fields.size());
        QCODEX_MEASURE_COUNT(Ff25::Native::IndependentModelNameFields, independent);
        if (independent != fields.size()) {
            std::shared_ptr<const Session> prefix;
            const auto last_needed = std::ranges::find_if(fields.rbegin(), fields.rend(), [](const auto &field) {
                return !field.ready;
            })->value.ordinal;
            if (!prepare_ordered(last_needed, prefix, operation_failure)) {
                return false;
            }
            QCODEX_MEASURE_COUNT(Ff25::Native::ModelNamePrefixPreparations, 1);
            for (auto &field : fields) {
                if (field.ready) {
                    continue;
                }
                const Record *record;
                if (!prefix->record(field.value.ordinal, record, operation_failure)) {
                    return false;
                }
                if (record->diagnostic) {
                    operation_failure = {record->diagnostic->code, record->diagnostic->message};
                    return false;
                }
                if (!record->header || !record->name_key) {
                    continue;
                }
                std::optional<View> text;
                if (!prefix->resolve(*record->header,
                        prefix->wire_body().model_layouts->model.at("name"),
                        text,
                        operation_failure)) {
                    return false;
                }
                if (text) {
                    ByteSpan bytes;
                    std::optional<std::string> name;
                    if (!prefix->bytes(*text, bytes, operation_failure) ||
                        !model_name_text(bytes, name, operation_failure)) {
                        return false;
                    }
                    field.value.text = name.value_or("");
                }
                field.value.key = *record->name_key;
            }
        }
        if (cancel.stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }
        std::vector<ModelNameField> names;
        names.reserve(fields.size());
        for (auto &field : fields) {
            if (!field.value.text.empty()) {
                names.push_back(std::move(field.value));
            }
        }
        operation_output = std::move(names);
        return true;
    } catch (const std::bad_alloc &) {
        operation_failure = {
            "resource_limit", localization::message("message.session.native_session_allocation_failed")};
        return false;
    }
    std::size_t Session::ordered_end(std::span<const Record> records, const Scope &scope) {
        const bool images = scope.mode == Scope::Mode::image_records;
        std::size_t parsed = 0;
        for (const auto &r : records) {
            const auto matches = [&](std::uint32_t type) {
                return r.type_hash == type ||
                    (!images && scope.mode != Scope::Mode::through_exact &&
                        ((type == 0xd2e4d060 || type == 0xb35135fa) && r.type_hash == 0xddc67364)) ||
                    (scope.mode != Scope::Mode::through_exact && type == 0x6f332041 &&
                        (r.type_hash == 0xa5cb7c68 || r.type_hash == 0x93438d7c || r.type_hash == 0x510c4103));
            };
            if (matches(scope.type_hash) || std::ranges::any_of(scope.additional_types, matches)) {
                parsed = r.ordinal + 1;
            }
        }
        return parsed;
    }

    bool Session::parse(WireInput input,
        const AssetDirectory &ranges,
        std::shared_ptr<const Session> &operation_output,
        diagnostics::Failure &operation_failure,
        Scope scope,
        std::vector<std::shared_ptr<const Session>> previous,
        std::stop_token cancel,
        std::shared_ptr<const RegistryDefaults> defaults,
        std::string source_origin,
        std::shared_ptr<const PreparedDirectory> prepared_directory,
        const AssetHeaderReader &asset_headers,
        LayoutReplay *replay) try {
        QCODEX_MEASURE_SCOPE(Ff25::Native::Parse);
        WireLayoutHints layout_hints;
        const bool images = scope.mode == Scope::Mode::image_records;
        const bool reuse_layout = !images && prepared_directory && !scope.previous_unprepared && previous.empty();
        if (reuse_layout) {
            const std::lock_guard lock(prepared_directory->layout_mutex);
            layout_hints = prepared_directory->layout_hints;
        }
        // 同进程已有布局优先。只允许从空布局开始的完整推导生成跨进程证据。
        if (replay && (!reuse_layout || !layout_hints.empty())) {
            *replay = {};
            replay = nullptr;
        }
        const bool seeded = replay && !replay->hints.empty();
        if (seeded) {
            layout_hints = replay->hints;
        }
        for (;;) {
            QCODEX_MEASURE_SCOPE(Ff25::Native::ParsePass);
            QCODEX_MEASURE_COUNT(Ff25::Native::DeclaredRecords, ranges.assets.size());
            struct RecordCounts {
                std::uint64_t verified = 0, failed = 0;
                ~RecordCounts() {
                    QCODEX_MEASURE_COUNT(Ff25::Native::VerifiedRecords, verified);
                    QCODEX_MEASURE_COUNT(Ff25::Native::FailedRecords, failed);
                }
            } counts;
            Context ctx(input, previous, cancel, false, asset_headers);
            if (!ctx.initialize(operation_failure)) {
                return false;
            }
            ctx.registry_defaults = defaults;
            ctx.wire_layout_hints = layout_hints;
            ctx.physical_limit = static_cast<std::size_t>(ranges.directory_end);
            if (scope.capture) {
                ctx.data.native.emplace();
            }
            std::vector<Record> records;
            std::size_t record_base = 0;
            if (scope.previous_unprepared) {
                if (!ctx.state_barrier(source_origin + ":unprepared_prerequisites", operation_failure, false)) {
                    return false;
                }
            }
            const bool independent = scope.isolate_failures || scope.mode == Scope::Mode::available;
            ctx.project_values = independent;
            if (independent) {
                if (!ctx.begin_unit(operation_failure)) {
                    return false;
                }
            }
            const bool reuse_directory =
                prepared_directory && !scope.capture && !scope.previous_unprepared && previous.empty();
            if (reuse_directory) {
                if (scope.ordinal >= prepared_directory->records.size()) {
                    operation_failure = {"invalid_asset_ref", "Selected occurrence exceeds its prepared directory"};
                    return false;
                }
                ctx.restore_directory(*prepared_directory->context);
                ctx.project_values = independent;
                ctx.registry_defaults = defaults;
                ctx.wire_layout_hints = layout_hints;
                if (scope.mode == Scope::Mode::isolated) {
                    records.push_back(prepared_directory->records[scope.ordinal]);
                    record_base = scope.ordinal;
                } else {
                    records = prepared_directory->records;
                }
            } else {
                std::vector<qcodex::asset_readers::ff25::native::fastfile::zone::Record> read_directory_value;
                diagnostics::Failure read_directory_failure;
                bool read_directory;
                {
                    QCODEX_MEASURE_SCOPE(Ff25::Native::DirectoryReplay);
                    QCODEX_MEASURE_COUNT(Ff25::Native::DirectoryReplays, 1);
                    read_directory = directory(ctx, read_directory_value, read_directory_failure);
                }
                if (read_directory) {
                    records = std::move(read_directory_value);
                    if (independent) {
                        ctx.commit_unit();
                    }
                } else {
                    const auto &error = read_directory_failure;
                    if (error.kind == diagnostics::FailureKind::cancelled || !independent ||
                        !asset::isolatable_content_error(error.code)) {
                        operation_failure = diagnostics::Failure(error);
                        return false;
                    }
                    ctx.rollback_unit();
                    if (!ctx.state_barrier(source_origin + ":directory", operation_failure)) {
                        return false;
                    }

                    // asset_directory has already verified this table against every metadata
                    // type, token identity, range, count and the effective body boundary.
                    const auto table = static_cast<std::size_t>(ranges.directory_end) - ranges.assets.size() * 16;
                    records.reserve(ranges.assets.size());
                    for (std::size_t n = 0; n < ranges.assets.size(); ++n) {
                        if (!ctx.check(operation_failure)) {
                            return false;
                        }

                        const auto type = ranges.assets[n].type_hash;
                        ByteSpan token;
                        if (!input.read(table + n * 16 + 8, 8, token, operation_failure, cancel)) {
                            return false;
                        }
                        records.push_back(
                            {n, type, type_kind(type).value_or(UINT32_MAX), decode<std::uint64_t>(token), {}, {}, {}});
                    }
                    ctx.cursor = static_cast<std::size_t>(ranges.directory_end);
                }
                if (ctx.cursor != ranges.directory_end || records.size() != ranges.assets.size()) {
                    operation_failure = ctx.failure(0,
                        0,
                        "unsupported_layout",
                        qcodex::localization::message(
                            "message.session.native_directory_differs_from_verified_metadata"));
                    return false;
                }
            }
            std::optional<std::uint32_t> requested;
            if (images) {
                // 省略的记录可能改变任意共享池。先标记未知状态，禁止把缺失的登记当作池未命中。
                if (!ctx.state_barrier(source_origin + ":image_records", operation_failure)) {
                    return false;
                }
            }
            if (scope.mode != Scope::Mode::complete) {
                if (scope.mode != Scope::Mode::through_if_present || std::ranges::any_of(records, [&](const auto &r) {
                    return r.type_hash == scope.type_hash;
                })) {
                    requested = scope.type_hash;
                }
            }
            auto parsed = records.size();
            if (requested) {
                parsed = ordered_end(records, scope);
                if (!parsed) {
                    ctx.data.name_pool.clear();
                    ctx.data.shared_cache.clear();
                    ctx.data.name_gap_limits.clear();
                    ctx.data.verified_names.clear();
                    ctx.data.unverified_names.clear();
                    ctx.data.verified_shared.clear();
                    ctx.previous_cache.clear();
                    if (!ctx.import_previous_pools(operation_failure)) {
                        return false;
                    }
                }
            }
            if (scope.last_ordinal) {
                if (*scope.last_ordinal >= ranges.assets.size()) {
                    operation_failure = {"invalid_asset_ref", "Requested state prefix exceeds the source directory"};
                    return false;
                }
                parsed = std::min(parsed, *scope.last_ordinal + 1);
            }
            const bool isolated = scope.mode == Scope::Mode::isolated;
            const bool available = images || scope.mode == Scope::Mode::available;
            const bool isolate_failures = scope.isolate_failures || available;
            std::optional<diagnostics::Failure> strict_layout_failure;
            // Keep the format's existing completion boundary, including later default
            // registrations. Availability is an occurrence request, not permission to
            // certify a pooled binding before its final visibility boundary.
            if (available && (scope.ordinal >= records.size() || records[scope.ordinal].type_hash != scope.type_hash)) {
                operation_failure = ctx.failure(0,
                    0,
                    "invalid_asset_ref",
                    qcodex::localization::message("message.session.native_directory_differs_from_verified_metadata"));
                return false;
            }
            if (isolated) {
                if (scope.ordinal < record_base || scope.ordinal - record_base >= records.size() ||
                    records[scope.ordinal - record_base].type_hash != scope.type_hash) {
                    operation_failure = ctx.failure(0,
                        0,
                        "invalid_asset_ref",
                        qcodex::localization::message(
                            "message.session.native_directory_differs_from_verified_metadata"));
                    return false;
                }
                parsed = scope.ordinal + 1;
                ctx.cursor = static_cast<std::size_t>(ranges.assets[scope.ordinal].offset);
            }
            if (scope.observe_fields && !scope.capture) {
                ctx.data.native.emplace();
                ctx.field_spans_only = true;
            }
            std::size_t skipped = 0;
            for (std::size_t n = isolated ? scope.ordinal : 0; n < parsed; ++n) {
                auto &r = records[n - record_base];
                ctx.ordinal = r.ordinal;
                ctx.capture_model = scope.capture && scope.mode == Scope::Mode::available &&
                    scope.type_hash == 0xddc67364 && scope.ordinal == r.ordinal;
                ctx.capture_fields = scope.observe_fields && available &&
                    (scope.observe_type() ? scope.type_hash == r.type_hash : scope.ordinal == r.ordinal);
                ctx.kind = r.kind;
                const auto &range = ranges.assets[n];
                if (r.type_hash != range.type_hash || ctx.cursor != range.offset) {
                    operation_failure = ctx.failure(0,
                        0,
                        "unsupported_layout",
                        qcodex::localization::message(
                            "message.session.native_directory_differs_from_verified_metadata"));
                    return false;
                }
                ctx.physical_limit = static_cast<std::size_t>(range.offset + range.size);
                if (images) {
                    if (r.type_hash != scope.type_hash) {
                        ctx.cursor = ctx.physical_limit;
                        ++skipped;
                        continue;
                    }
                    if (r.kind != image_kind || (r.key & name_mask) != name_mask) {
                        operation_failure = {"dependency_unresolved", "Image requires an ordered asset registration"};
                        return false;
                    }
                }
                if (!ctx.begin_unit(operation_failure)) {
                    return false;
                }

                VerifiedRecord verified_value;
                diagnostics::Failure verified_failure;
                const bool verified = read_verified_record(ctx,
                    r,
                    range,
                    verified_value,
                    verified_failure,
                    r.terminal_extent_failure,
                    ctx.capture_fields ? &r.read_stop : nullptr);
                if (verified) {
                    if (images &&
                        (!verified_value.first || !verified_value.second || !ctx.data.unresolved_bindings.empty() ||
                            !ctx.data.default_clones.empty())) {
                        operation_failure = {"dependency_unresolved", "Image requires prior package state"};
                        return false;
                    }
                    ++counts.verified;
                    r.header = verified_value.first;
                    r.name_key = verified_value.second;
                    r.body_range = Record::BodyRange{range.offset, ctx.cursor};
                    ctx.commit_unit();
                } else {
                    ++counts.failed;
                    const auto &error = verified_failure;
                    if (images || error.kind == diagnostics::FailureKind::cancelled ||
                        !asset::isolatable_content_error(error.code)) {
                        operation_failure = diagnostics::Failure(error);
                        return false;
                    }
                    if (!isolate_failures && !strict_layout_failure) {
                        // A strict walk may need a later unambiguous occurrence to
                        // identify an earlier wire shape. Survey only after an actual
                        // layout ambiguity, retain its error and publish nothing from
                        // this pass. Ordinary strict failures still stop immediately.
                        if (!ctx.deferred_layout) {
                            operation_failure = diagnostics::Failure(error);
                            return false;
                        }
                        strict_layout_failure = error;
                    }
                    ctx.rollback_unit();
                    r.header.reset();
                    r.name_key.reset();
                    r.body_range.reset();
                    r.diagnostic = asset::DataDiagnostic{error.code, error.message};
                    // Advance only by the independently verified metadata range. The
                    // failed candidate contributes no allocations, bindings or state.
                    ByteSpan serialized;
                    if (!input.read(static_cast<std::size_t>(range.offset),
                            static_cast<std::size_t>(range.size),
                            serialized,
                            operation_failure,
                            cancel) ||
                        !ctx.state_barrier(
                            std::format("{}:ordinal:{}:type:0x{:08x}", source_origin, r.ordinal, r.type_hash),
                            operation_failure,
                            true,
                            serialized,
                            r.key,
                            std::pair{r.kind, range.key})) {
                        return false;
                    }

                    ctx.cursor = static_cast<std::size_t>(range.offset + range.size);
                }
            }
            QCODEX_MEASURE_COUNT(Ff25::Native::ParsedRecords, parsed - record_base - skipped);
            if (images) {
                QCODEX_MEASURE_COUNT(Ff25::Native::SkippedNonImageRecords, skipped);
            }
            if (!requested && ctx.cursor != input.size()) {
                operation_failure = ctx.failure(0x24d9d22,
                    0,
                    "invalid_input",
                    qcodex::localization::message("message.session.zone_has_unconsumed_bytes_after_directory_records"));
                return false;
            }
            if (!ctx.asset_stack.empty() || ctx.pending) {
                operation_failure = ctx.failure(0,
                    0,
                    "initialization_defect",
                    qcodex::localization::message("message.session.zone_object_state_did_not_close"));
                return false;
            }
            if (ctx.deferred_layout && ctx.wire_layout_hints != layout_hints) {
                if (seeded) {
                    operation_failure = {"unsupported_layout", "Cached layout evidence changed during replay"};
                    return false;
                }
                // Replay the whole source before publishing pools or bindings. Later
                // unambiguous records can constrain an earlier occurrence; patching a
                // skipped record in place would lose its original registration order.
                layout_hints = std::move(ctx.wire_layout_hints);
                QCODEX_MEASURE_COUNT(Ff25::Native::LayoutReplays, 1);
                continue;
            }
            if (strict_layout_failure) {
                operation_failure = *strict_layout_failure;
                return false;
            }
            if (replay && !layout_hints.empty()) {
                std::string verified((parsed + 7) / 8, '\0');
                for (std::size_t n = 0; n < parsed; ++n) {
                    if (records[n].body_range) {
                        verified[n / 8] |= static_cast<char>(1u << (n % 8));
                    }
                }
                if (seeded && replay->verified != verified) {
                    operation_failure = {"unsupported_layout", "Cached layout changed verified records"};
                    return false;
                }
                if (!seeded) {
                    replay->hints = std::move(layout_hints);
                    replay->verified = std::move(verified);
                }
            }
            if (ctx.data.native) {
                auto &native = *ctx.data.native;
                for (std::size_t i = 0; i < native.spans.size(); ++i) {
                    if (!ctx.check(operation_failure)) {
                        return false;
                    }

                    const auto &span = native.spans[i];
                    if (span.asset) {
                        native.by_asset[*span.asset].push_back(i);
                    }
                    if (span.object) {
                        native.by_allocation[span.object->allocation].push_back(i);
                    }
                }
                for (std::size_t i = 0; i < ctx.data.assets.size(); ++i) {
                    if (ctx.data.assets[i].header) {
                        native.roots.insert_or_assign(*ctx.data.assets[i].header, i);
                    }
                }
            }
            if (!ctx.check(operation_failure)) {
                return false;
            }

            auto result = std::shared_ptr<Session>(new Session);
            result->owned_bytes = ctx.allocated;
            result->input = ctx.input;
            result->borrowed = std::move(ctx.borrowed);
            for (const auto &[_, targets] : ctx.data.bindings) {
                for (const auto target : targets) {
                    if (target.owner != ctx.data.owner) {
                        if (!ctx.check(operation_failure)) {
                            return false;
                        }

                        if (qcodex::asset_readers::ff25::native::fastfile::ByteSpan validated_bytes;
                            !ctx.bytes(target, validated_bytes, operation_failure)) {
                            return false;
                        }
                        result->imported_bindings.insert(target);
                    }
                }
            }
            result->consumed = ctx.cursor;
            result->parsed = parsed - record_base;
            result->record_base = record_base;
            result->is_complete = !isolated && !ctx.data.state_gap && ctx.data.unresolved_bindings.empty() &&
                parsed == records.size() && ctx.cursor == input.size();
            result->data = std::move(ctx.data);
            result->captured_records = std::move(records);
            result->previous = std::move(ctx.previous);
            if (reuse_layout) {
                const std::lock_guard lock(prepared_directory->layout_mutex);
                for (const auto &[kind, hints] : ctx.wire_layout_hints) {
                    auto &saved = prepared_directory->layout_hints[kind];
                    const auto conflict = saved.first & hints.first & (saved.second ^ hints.second);
                    const auto agreed = hints.first & ~conflict;
                    saved.first = (saved.first | agreed) & ~conflict;
                    saved.second = ((saved.second & ~agreed) | (hints.second & agreed)) & saved.first;
                }
            }
            operation_output = std::move(result);
            return true;
        }
    } catch (const std::bad_alloc &) {
        operation_failure = diagnostics::Failure{
            "resource_limit", localization::message("message.session.native_session_allocation_failed")};
        return false;
    }
    bool Session::unavailable(std::vector<std::shared_ptr<const Session>> previous,
        localization::Text state_gap,
        std::shared_ptr<const Session> &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) {
        Context context({}, std::move(previous), stop, false);
        if (!context.initialize(operation_failure)) {
            return false;
        }
        if (!context.state_barrier(std::move(state_gap), operation_failure)) {
            return false;
        }

        auto result = std::shared_ptr<Session>(new Session);
        result->data = std::move(context.data);
        result->previous = std::move(context.previous);
        operation_output = std::move(result);
        return true;
    }
    bool Session::bytes(
        View view, ByteSpan &operation_output, diagnostics::Failure &operation_failure, std::stop_token cancel) const {
        if (cancel.stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }
        if (!owns(view)) {
            operation_failure = diagnostics::Failure{
                "invalid_view", localization::message("message.session.view_belongs_to_another_session")};
            return false;
        }
        if (view.allocation >= this->data.allocations.size()) {
            operation_failure =
                diagnostics::Failure{"invalid_view", localization::message("message.context.unknown_allocation")};
            return false;
        }
        if (view.allocation < borrowed.size() && borrowed[view.allocation]) {
            const auto [start, size] = *borrowed[view.allocation];
            if (view.offset > size || view.size > size - view.offset) {
                operation_failure = {"invalid_view", "View exceeds its borrowed source allocation"};
                return false;
            }
            return input.read(start + view.offset, view.size, operation_output, operation_failure, cancel);
        }
        const ByteSpan bytes = this->data.allocations[view.allocation];
        if (view.offset > bytes.size() || view.size > bytes.size() - view.offset) {
            operation_failure =
                diagnostics::Failure{"invalid_view", localization::message("message.context.view_exceeds_allocation")};
            return false;
        }
        operation_output = bytes.subspan(view.offset, view.size);
        return true;
    }
    bool Session::subview(View view,
        std::size_t at,
        std::size_t size,
        View &operation_output,
        diagnostics::Failure &operation_failure) const {
        auto bounds = view;
        bounds.size = 0;
        if (ByteSpan validated_bytes; !bytes(bounds, validated_bytes, operation_failure)) {
            return false;
        }
        if (at > view.size || size > view.size - at) {
            operation_failure =
                diagnostics::Failure{"invalid_view", localization::message("message.session.subview_exceeds_parent")};
            return false;
        }
        view.offset += at;
        view.size = size;
        operation_output = view;
        return true;
    }
    bool Session::record(
        std::size_t ordinal, const Record *&operation_output, diagnostics::Failure &operation_failure) const {
        if (ordinal < record_base || ordinal - record_base >= this->parsed) {
            operation_failure = diagnostics::Failure{"invalid_input",
                localization::message("message.session.record_ordinal_exceeds_parsed_directory_prefix")};
            return false;
        }
        operation_output = &captured_records[ordinal - record_base];
        return true;
    }
    bool Session::registry_visible(
        View view, bool &operation_output, localization::Text &reason, diagnostics::Failure &operation_failure) const {
        if (!this->data.state_gap) {
            operation_output = bool(true);
            return true;
        }
        if (!owns(view) || this->data.default_clones.contains(view) || !storage_verified(view)) {
            reason = !owns(view)                           ? "Asset registry view is not owned by this session"
                : this->data.default_clones.contains(view) ? "Asset registry view is an unresolved default clone"
                                                           : "Asset registry view has unverified source storage";
            operation_output = bool(false);
            return true;
        }
        reason = "Asset registry view has no completed registration";
        for (const auto &asset : this->data.assets) {
            if (asset.success && asset.header == view && asset.completion) {
                if (*asset.completion >= this->data.state_floor) {
                    operation_output = bool(true);
                    return true;
                }
                qcodex::asset_readers::ff25::native::fastfile::ByteSpan raw;
                if (!bytes(view, raw, operation_failure)) {
                    return false;
                }
                std::uint64_t identity;
                if (!asset_identity(asset.kind, raw, input.model_layouts.get(), identity, operation_failure)) {
                    return false;
                }
                if (const auto gap = registry_entry_gap(this->data, identity, asset.registry_frontier, asset.kind)) {
                    reason = *gap;
                } else {
                    operation_output = bool(true);
                    return true;
                }
            }
        }
        operation_output = bool(false);
        return true;
    }
    bool Session::resolve(View view,
        std::size_t at,
        std::optional<View> &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel) const {
        return resolve_field(data,
            imported_bindings,
            view,
            at,
            operation_output,
            operation_failure,
            [&](View input, ByteSpan &output, diagnostics::Failure &failure) {
            return bytes(input, output, failure, cancel);
        });
    }
    bool Session::assets_by_identity(std::uint32_t kind,
        std::uint64_t key,
        std::optional<View> &operation_output,
        diagnostics::Failure &operation_failure,
        std::optional<std::size_t> before,
        bool unique) const {
        const std::lock_guard lock(asset_index_mutex);
        auto indexed = asset_indexes.find(kind);
        if (indexed == asset_indexes.end()) {
            AssetIndex index;
            for (std::size_t n = 0; n < this->data.assets.size(); ++n) {
                const auto &asset = this->data.assets[n];
                if (asset.kind != kind || !asset.success || !asset.header) {
                    continue;
                }
                std::uint64_t identity_value;
                diagnostics::Failure identity_failure;
                const bool identity = [&](std::uint64_t &operation_output,
                                          diagnostics::Failure &operation_failure) -> bool {
                    qcodex::asset_readers::ff25::native::fastfile::ByteSpan raw;
                    if (!bytes(*asset.header, raw, operation_failure)) {
                        return false;
                    }
                    std::uint64_t validation_value;
                    if (!asset_identity(kind, raw, input.model_layouts.get(), validation_value, operation_failure)) {
                        return false;
                    }
                    operation_output = validation_value;
                    return true;
                }(identity_value, identity_failure);
                if (identity) {
                    index.keys[identity_value & name_mask].push_back(n);
                } else {
                    index.failures.push_back({n, identity_failure});
                }
            }
            indexed = asset_indexes.emplace(kind, std::move(index)).first;
        }
        const auto &index = indexed->second;
        const auto eligible = [&](std::size_t n) {
            const auto &asset = this->data.assets[n];
            return !before || (asset.completion && *asset.completion < *before);
        };
        const auto failure = std::ranges::find_if(index.failures, [&](const auto &f) {
            return eligible(f.asset);
        });
        std::optional<View> found;
        std::optional<std::size_t> serial;
        const auto matches = index.keys.find(key & name_mask);
        if (matches != index.keys.end()) {
            for (const auto n : matches->second) {
                if (!eligible(n)) {
                    continue;
                }
                if (failure != index.failures.end() && failure->asset < n) {
                    operation_failure = diagnostics::Failure(failure->error);
                    return false;
                }
                const auto &asset = this->data.assets[n];
                const auto header = *asset.header;
                if (unique) {
                    if (found && *found != header) {
                        operation_failure = diagnostics::Failure{"ambiguous_asset",
                            localization::message("message.session.different_headers_have_the_same_asset_key")};
                        return false;
                    }
                    found = header;
                } else {
                    if (!asset.completion) {
                        operation_failure = diagnostics::Failure{"initialization_defect",
                            localization::message("message.context.successful_asset_has_no_completion_serial")};
                        return false;
                    }
                    if (!serial || *asset.completion > *serial) {
                        serial = asset.completion;
                        found = header;
                    }
                }
            }
        }
        if (failure != index.failures.end()) {
            operation_failure = diagnostics::Failure(failure->error);
            return false;
        }
        operation_output = std::move(found);
        return true;
    }
    bool DirectoryIndex::parse(ByteSpan input,
        DirectoryIndex &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel,
        std::span<const std::uint32_t> selected_types) try {
        Context ctx(input, {}, cancel, true);
        if (!ctx.initialize(operation_failure)) {
            return false;
        }
        std::vector<Record> records;
        if (!directory(ctx, records, operation_failure)) {
            return false;
        }
        DirectoryIndex result;
        result.declared_slots = records.size();
        result.scriptstring_count = decode<std::uint32_t>(input.first(4));
        if (!selected_types.empty() && std::ranges::none_of(records, [&](const auto &r) {
            return std::ranges::find(selected_types, r.type_hash) != selected_types.end();
        })) {
            result.consumed = ctx.cursor;
            operation_output = std::move(result);
            return true;
        }
        for (const auto &r : records) {
            const auto masked = r.key & name_mask;
            result.entries.push_back({r.type_hash,
                masked != 0 && masked != name_mask && masked != 0x3fffffffffffffff ? std::optional{r.key}
                                                                                   : std::optional<std::uint64_t>{},
                false});
        }
        for (const auto &r : records) {
            ctx.ordinal = r.ordinal;
            ctx.kind = r.kind;
            const auto start = ctx.cursor;
            std::optional<View> header;
            std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> walked_value;
            diagnostics::Failure walked_failure;
            const bool walked = walk_serialized(ctx, r.kind, r.key, walked_value, walked_failure);
            if (!walked) {
                const auto &error = walked_failure;
                const auto &code = error.code;
                if (error.kind == diagnostics::FailureKind::cancelled) {
                    operation_failure = diagnostics::Failure(error);
                    return false;
                }
                if (code == "migration_pending" || code == "semantic_unknown" || code == "input_missing" ||
                    code == "invalid_input" || code == "unimplemented-reader" || code == "object-bounds" ||
                    code == "resource_limit") {
                    result.diagnostic = DirectoryDiagnostic{code, error.message, r.ordinal, ctx.cursor};
                    break;
                }
                operation_failure = diagnostics::Failure(error);
                return false;
            }
            header = std::move(walked_value);
            auto &entry = result.entries[r.ordinal];
            if (header) {
                qcodex::asset_readers::ff25::native::fastfile::ByteSpan read_1;
                const ModelLayouts *layout;
                if (!ctx.bytes(*header, read_1, operation_failure, &layout)) {
                    return false;
                }
                std::uint64_t read_2;
                if (!asset_identity(r.kind, read_1, layout, read_2, operation_failure)) {
                    return false;
                }
                entry.name_key = read_2;
            } else {
                const auto masked = r.key & name_mask;
                if (!masked) {
                    entry.name_key.reset();
                } else if (masked == 0x3fffffffffffffff) {
                    std::uint64_t read_3;
                    if (!name_identity(input.subspan(start, ctx.cursor - start), read_3, operation_failure, cancel)) {
                        return false;
                    }
                    entry.name_key = read_3;
                } else if (masked == name_mask) {
                    operation_failure = ctx.failure(0x1f221d0,
                        0,
                        "semantic_unknown",
                        qcodex::localization::message("message.session.inline_directory_entry_has_no_identity"));
                    return false;

                } else {
                    entry.name_key = masked;
                }
            }
            entry.walked = true;
            entry.materialized = header.has_value();
        }
        if (!result.diagnostic && (ctx.cursor != input.size() || !ctx.asset_stack.empty() || ctx.pending)) {
            result.diagnostic = DirectoryDiagnostic{"invalid_input",
                qcodex::localization::message("message.session.identity_directory_did_not_close"),
                records.size(),
                ctx.cursor};
        }
        result.consumed = ctx.cursor;
        operation_output = std::move(result);
        return true;

    } catch (const std::bad_alloc &) {
        operation_failure = diagnostics::Failure{
            "resource_limit", localization::message("message.session.native_identity_directory_allocation_failed")};
        return false;
    }
} // namespace qcodex::asset_readers::ff25::native::fastfile::zone
