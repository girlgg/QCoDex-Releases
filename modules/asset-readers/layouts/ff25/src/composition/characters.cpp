#include <qcodex/localization/message.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include "characters.hpp"
#include <qcodex/asset/diagnostic.hpp>
#include <qcodex/measurement/scope.hpp>
#include "../catalog/occurrence.hpp"
#include "../name_exchange_rules.hpp"
#include "../native/model_record.hpp"
#include <qcodex/io/path.hpp>
#include <charconv>
#include <format>
#include <map>
#include <set>
#include <system_error>

namespace qcodex::asset_readers::ff25::characters {
    std::vector<const composition::CharacterComponent *> alias_choices(
        const composition::CharacterSkin &skin, const composition::CharacterComponent &source) {
        std::vector<const composition::CharacterComponent *> choices;
        for (const auto &part : skin.components) {
            if (part.slot == source.slot && part.alias_key == source.alias_key && part.asset && part.asset_id &&
                part.status == composition::ComponentStatus::resolved) {
                choices.push_back(&part);
            }
        }
        return choices;
    }

    std::size_t sample_alias(std::uint32_t &state, std::size_t count) {
        state = state * 0x343fdu + 0x269ec3u;
        return ((state >> 17) * count) >> 15;
    }

    namespace {
        namespace c = composition;
        namespace ff = native::fastfile;
        constexpr std::uint64_t mask = 0x7fffffffffffffff;
        constexpr std::pair<c::CharacterSlot, std::string_view> slots[] = {{c::CharacterSlot::head, "head"},
            {c::CharacterSlot::head_frontend, "head_frontend"},
            {c::CharacterSlot::body, "body"},
            {c::CharacterSlot::body_frontend, "body_frontend"},
            {c::CharacterSlot::viewhands, "viewhands"},
            {c::CharacterSlot::viewlegs, "viewlegs"}};
        diagnostics::Failure failure(const char *code, localization::Text message) {
            return {code, std::move(message)};
        }
        /// @brief 借用发生项所属来源核验过的 Operator 或 OperatorSkin 布局。
        const native::FeatureRecord *operator_layout(
            const ff::PackageGraph &graph, ff::zone::View view, std::uint32_t kind, diagnostics::Failure &issue) {
            const auto *profile = graph.model_layouts(view, issue);
            if (!profile) {
                return nullptr;
            }
            if (!profile->feature_failure.code.empty()) {
                issue = profile->feature_failure;
                return nullptr;
            }
            const auto *layout = profile->features.root_for_extent(kind, view.size);
            if (!layout) {
                issue = failure("occurrence_mismatch",
                    localization::message(kind == 212
                            ? "message.characters.operatorskin_materialized_object_length_mismatch"
                            : "message.characters.operator_materialized_object_length_mismatch"));
            }
            return layout;
        }
        /// @brief 从已绑定的皮肤读取名称表键，采用皮肤所属来源的布局。
        bool skin_label_key(
            const ff::PackageGraph &graph, ff::zone::View view, std::uint64_t &key, diagnostics::Failure &failure) {
            const auto *layout = operator_layout(graph, view, 212, failure);
            ff::ByteSpan bytes;
            return layout && graph.bytes(view, bytes, failure) &&
                ff::u64(bytes, layout->wire.at("label_key"), key, failure);
        }
        void publish(c::CharacterSkin &skin) {
            const auto component = [&](c::CharacterSlot slot) -> const c::CharacterComponent * {
                const auto usable = std::ranges::find_if(skin.components, [slot](const auto &part) {
                    return part.slot == slot && part.asset && part.status == c::ComponentStatus::resolved;
                });
                if (usable != skin.components.end()) {
                    if (!usable->alias_key) {
                        return &*usable;
                    }
                    // 离线清单和导出需可重复。用别名键初始化独立抽样，交互选择另存会话状态。
                    const auto choices = alias_choices(skin, *usable);
                    auto state = static_cast<std::uint32_t>(*usable->alias_key);
                    return choices.empty() ? nullptr : choices[sample_alias(state, choices.size())];
                }
                const auto found = std::ranges::find(skin.components, slot, &c::CharacterComponent::slot);
                return found == skin.components.end() ? nullptr : &*found;
            };
            const auto configured = [](const auto *part) {
                return part && part->reference && *part->reference != 0;
            };
            const auto pair = [&](bool variant) -> std::optional<c::CharacterPair> {
                const auto head = variant && configured(component(c::CharacterSlot::head_frontend))
                    ? component(c::CharacterSlot::head_frontend)
                    : component(c::CharacterSlot::head);
                const auto body = variant && configured(component(c::CharacterSlot::body_frontend))
                    ? component(c::CharacterSlot::body_frontend)
                    : component(c::CharacterSlot::body);
                const auto auxiliary = component(c::CharacterSlot::auxiliary);
                if (!head || !body || head->status != c::ComponentStatus::resolved ||
                    body->status != c::ComponentStatus::resolved || !head->asset_id || !body->asset_id) {
                    return {};
                }
                if (auxiliary && auxiliary->status != c::ComponentStatus::missing_definition &&
                    (auxiliary->status != c::ComponentStatus::resolved || !auxiliary->asset_id)) {
                    return {};
                }
                c::CharacterPair result{*head->asset_id, *body->asset_id};
                if (auxiliary && auxiliary->status == c::ComponentStatus::resolved) {
                    result.auxiliary_asset_id = auxiliary->asset_id;
                }
                return result;
            };
            skin.previews = {pair(false),
                pair(true),
                configured(component(c::CharacterSlot::head_frontend)) ||
                    configured(component(c::CharacterSlot::body_frontend))};
        }
        bool skin(const ff::PackageGraph &graph,
            ff::zone::View view,
            std::optional<std::uint32_t> index,
            std::uint64_t default_key,
            const roster_names::Tables &labels,
            c::CharacterSkin &operation_output,
            diagnostics::Failure &operation_failure,
            bool names_only) {
            qcodex::asset_readers::ff25::native::fastfile::ByteSpan bytes;
            if (!graph.bytes(view, bytes, operation_failure)) {
                return false;
            }
            const auto *layout = operator_layout(graph, view, 212, operation_failure);
            if (!layout) {
                return false;
            }
            std::set<std::uint64_t> keys;
            for (const auto &zone : graph.zones()) {
                for (const auto &record : zone.session->records()) {
                    if (record.kind == 212 && record.header == view) {
                        if (!record.name_key) {
                            operation_failure = failure("semantic_unknown",
                                qcodex::localization::message(
                                    "message.characters.operatorskin_registration_key_not_recovered"));
                            return false;
                        }
                        keys.insert(*record.name_key);
                    }
                }
            }
            if (keys.size() > 1) {
                operation_failure = failure("ambiguous_asset",
                    qcodex::localization::message(
                        "message.characters.the_same_skin_object_has_different_registration_keys"));
                return false;
            }
            std::uint64_t read_1;
            if (!ff::u64(bytes, layout->wire.at("registered_asset_key"), read_1, operation_failure)) {
                return false;
            }
            const auto self = read_1, key = keys.empty() ? self : *keys.begin();
            if (!key || (key & mask) != (self & mask)) {
                operation_failure = failure("occurrence_mismatch",
                    qcodex::localization::message(
                        "message.characters.operatorskin_own_key_does_not_match_its_registration_key"));
                return false;
            }
            c::CharacterSkin out;
            out.identity = std::format("{:016x}", key & mask);
            std::uint64_t read_2;
            if (!ff::u64(bytes, layout->wire.at("label_key"), read_2, operation_failure)) {
                return false;
            }
            out.names = labels.lookup(read_2, out.identity);
            out.name = roster_names::preferred(out.names);
            out.array_index = index;
            out.default_for_gender = (key & mask) == default_key;
            if (names_only) {
                operation_output = std::move(out);
                return true;
            }
            for (const auto &[slot, field] : slots) {
                const auto offset = layout->wire.at(field);
                std::uint64_t raw;
                if (!ff::u64(bytes, offset, raw, operation_failure)) {
                    return false;
                }
                c::CharacterComponent part;
                part.slot = slot;
                part.provenance = std::format("operatorskin(212) +0x{:02x}", offset);
                if (raw) {
                    part.reference = raw & mask;
                }
                if (!raw) {
                    part.status = c::ComponentStatus::missing_definition;
                    part.diagnostic = asset::DataDiagnostic{"component_slot_unconfigured",
                        qcodex::localization::message(
                            "message.characters.is_0_this_skin_does_not_configure_the_slot", {part.provenance})};
                } else {
                    part.diagnostic = asset::DataDiagnostic{"component_identity_not_in_catalog",
                        qcodex::localization::message(
                            "message.characters.model_identity_not_in_catalog", {part.provenance})};
                }
                out.components.push_back(std::move(part));
            }
            publish(out);
            operation_output = std::move(out);
            return true;
        }
        bool label(const ff::PackageGraph &graph,
            ff::zone::View header,
            std::size_t offset,
            localization::Text field,
            std::vector<asset::DataDiagnostic> &diagnostics,
            std::optional<std::string> &operation_output,
            diagnostics::Failure &operation_failure) {
            std::optional<std::string> read_value;
            diagnostics::Failure read_failure;
            const bool read = [&]() -> bool {
                std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> view;
                if (!graph.resolve(header, offset, view, read_failure)) {
                    return false;
                }
                if (!view) {
                    read_value = std::optional<std::string>{};
                    return true;
                }
                qcodex::asset_readers::ff25::native::fastfile::ByteSpan bytes;
                if (!graph.bytes(*view, bytes, read_failure)) {
                    return false;
                }
                if (bytes.empty() || bytes.back() != 0 || bytes.size() > 1024 ||
                    std::ranges::find(bytes.first(bytes.size() - 1), 0) != bytes.end() - 1) {
                    read_failure = failure("invalid_content",
                        localization::message("message.characters.invalid_character_string_range_or_terminator"));
                    return false;
                }
                std::string text(bytes.begin(), bytes.end() - 1);
                if (std::wstring validated_value; !io::decode_utf8(text, validated_value, read_failure)) {
                    return false;
                }
                read_value = std::optional{std::move(text)};
                return true;
            }();
            if (read) {
                operation_output = std::move(read_value);
                return true;
            }
            if (read_failure.kind == diagnostics::FailureKind::cancelled) {
                operation_failure = read_failure;
                return false;
            }
            diagnostics.push_back(
                {"operator_label_unreadable", std::string("operator ") + field + ": " + read_failure.message});
            operation_output = std::optional<std::string>{};
            return true;
        }
        /** @brief 按 Character 的原生资产槽读取 XModelAlias，保留每一行和未命中的候选键。 */
        bool expand_alias(const ff::PackageGraph &graph,
            ff::zone::View header,
            const native::FeatureField &field,
            std::uint64_t key,
            c::CharacterComponent part,
            c::CharacterSkin &skin,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            std::optional<ff::zone::View> target;
            if (!graph.asset_field(header, field.offset, field.kind, target, failure)) {
                return false;
            }
            part.alias_key = key;
            part.reference.reset();
            part.name.reset();
            part.provenance = std::format("character(61) +0x{:02x} xmodelalias {:016x}", field.offset, key);
            const auto unavailable = [&] {
                part.status = c::ComponentStatus::unresolved;
                part.diagnostic = asset::DataDiagnostic{"alias_unavailable", "Character alias has no available rows"};
                skin.components.push_back(std::move(part));
                return true;
            };
            if (!target) {
                return unavailable();
            }
            const auto *layouts = graph.model_layouts(*target, failure);
            if (!layouts) {
                return false;
            }
            const auto *layout = layouts->features.root_for_extent(field.kind, target->size);
            const auto *rows = layout ? layout->child("rows") : nullptr;
            if (!rows || rows->stride != sizeof(std::uint64_t)) {
                failure = {"occurrence_mismatch", "Invalid XModelAlias row layout"};
                return false;
            }
            ff::ByteSpan bytes;
            std::uint64_t registered, count;
            if (!graph.bytes(*target, bytes, failure) ||
                !ff::u64(bytes, layout->wire.at("registered_asset_key"), registered, failure) ||
                !ff::u64(bytes, rows->count_offset, count, failure)) {
                return false;
            }
            if ((registered & mask) != key) {
                failure = {"occurrence_mismatch", "XModelAlias registration key changed"};
                return false;
            }
            if (!count) {
                return unavailable();
            }
            std::optional<ff::zone::View> array;
            if (!graph.resolve(*target, rows->offset, array, failure)) {
                return false;
            }
            if (!array || count > array->size / rows->stride) {
                failure = {"invalid_content", "XModelAlias rows exceed their source"};
                return false;
            }
            if (!graph.bytes(*array, bytes, failure)) {
                return false;
            }
            for (std::size_t i = 0; i < count; ++i) {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                std::uint64_t model;
                if (!ff::u64(bytes, i * rows->stride, model, failure)) {
                    return false;
                }
                auto &candidate = skin.components.emplace_back(part);
                candidate.provenance += std::format(" row {}", i);
                if (model & mask) {
                    candidate.reference = model & mask;
                } else {
                    candidate.status = c::ComponentStatus::missing_definition;
                }
            }
            return true;
        }

        /// @brief MP 6A69D40 枚举三个别名槽。6A6A5F0 对头部和附加模型优先使用直接脚本引用。
        bool campaign_character(const ff::PackageGraph &graph,
            const ff::zone::Record &record,
            c::Character &output,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            if (!record.header || !record.name_key) {
                failure = {"input_missing", "Character61 has no verified materialized root"};
                return false;
            }
            const auto header = *record.header;
            ff::ByteSpan bytes;
            const ff::LoadedZone *owner;
            if (!graph.bytes(header, bytes, failure) || !graph.origin(header, owner, failure)) {
                return false;
            }
            const auto &layout = owner->session->wire_body().model_layouts->features;
            const auto *root = layout.root_for_extent(record.kind, bytes.size());
            if (!root) {
                failure = {"occurrence_mismatch", "Character61 root differs from the source layout"};
                return false;
            }
            c::Character character;
            character.identity = std::format("{:016x}", *record.name_key & mask);
            character.ordinal = record.ordinal;
            character.default_skin = character.identity;
            character.names.internal_name = character.identity;
            c::CharacterSkin skin;
            skin.identity = character.identity;
            skin.default_for_gender = true;
            for (const auto [slot, field_name] : {std::pair{c::CharacterSlot::head, "head_script"},
                     std::pair{c::CharacterSlot::body, "body_script"},
                     std::pair{c::CharacterSlot::auxiliary, "auxiliary_script"}}) {
                const auto offset = root->wire.at(field_name);
                c::CharacterComponent part;
                part.slot = slot;
                part.provenance = std::format("character(61):{}+0x{:02x} script source", character.identity, offset);
                const auto &sources = owner->session->storage().script_string_sources;
                const auto field = sources.find({header.allocation, header.offset + offset});
                if (field == sources.end()) {
                    failure = {"input_missing", "Character61 script field has no complete source identity"};
                    return false;
                }
                const auto source = field->second;
                const auto *alias = root->child(slot == c::CharacterSlot::auxiliary ? "auxiliary_alias"
                        : slot == c::CharacterSlot::body                            ? "body_alias"
                                                                                    : "head_alias");
                std::uint64_t token = 0;
                if (alias && !ff::u64(bytes, alias->offset, token, failure)) {
                    return false;
                }
                if (source) {
                    std::string text;
                    if (stop.stop_requested()) {
                        failure = diagnostics::cancellation_failure();
                        return false;
                    }
                    diagnostics::Failure script_failure;
                    if (!graph.script_string(*owner, source, text, script_failure)) {
                        if (script_failure.code != "script_string_missing") {
                            failure = std::move(script_failure);
                            return false;
                        }
                        if (!graph.character_model_text(*owner, source, text, failure)) {
                            return false;
                        }
                        part.provenance += " (XModel name)";
                    }
                    std::uint64_t key = 0;
                    if (std::string_view name = text; name.starts_with("#x4")) {
                        name.remove_prefix(3);
                        const auto parsed = std::from_chars(name.data(), name.data() + name.size(), key, 16);
                        if (name.empty() || parsed.ec != std::errc{} || parsed.ptr != name.data() + name.size()) {
                            failure = {"invalid_content", "Character61 explicit model key is not hexadecimal"};
                            return false;
                        }
                    } else {
                        key = name_exchange::asset_hash(text);
                    }
                    part.reference = key & mask;
                    part.name = text;
                    part.provenance += std::format(" {:016x}", source);
                    part.status = c::ComponentStatus::unresolved;
                    part.diagnostic = asset::DataDiagnostic{
                        "component_identity_not_in_catalog", "Character61 model identity is unresolved"};
                }
                if (alias && (token & mask) && !source) {
                    if (!expand_alias(graph, header, *alias, token & mask, std::move(part), skin, failure, stop)) {
                        return false;
                    }
                    continue;
                }
                if (!source) {
                    continue;
                }
                skin.components.push_back(std::move(part));
            }
            character.skins.push_back(std::move(skin));
            output = std::move(character);
            return true;
        }
    } // namespace
    bool internal_name(
        const ff::PackageGraph &graph, std::uint64_t ordinal, std::string &output, diagnostics::Failure &failure) {
        const ff::zone::Record *record;
        if (!graph.zones()[0].session->record(ordinal, record, failure)) {
            return false;
        }
        if (!record->header || !record->name_key || (record->kind != 211 && record->kind != 61)) {
            failure = {"occurrence_mismatch", "Character internal name has no verified root"};
            return false;
        }
        ff::ByteSpan bytes;
        if (!graph.bytes(*record->header, bytes, failure)) {
            return false;
        }
        if (record->kind == 61) {
            const auto *layouts = graph.model_layouts(*record->header, failure);
            if (!layouts) {
                return false;
            }
            if (!layouts->features.root_for_extent(record->kind, bytes.size())) {
                failure = {"occurrence_mismatch", "Character internal-name root length differs from its source layout"};
                return false;
            }
        }
        std::string value = std::format("{:016x}", *record->name_key & mask);
        if (record->kind == 211) {
            const auto *layout = operator_layout(graph, *record->header, 211, failure);
            if (!layout) {
                return false;
            }
            std::vector<asset::DataDiagnostic> diagnostics;
            std::optional<std::string> codename;
            if (!label(graph,
                    *record->header,
                    layout->child("codename")->offset,
                    localization::message("message.characters.code_name"),
                    diagnostics,
                    codename,
                    failure)) {
                return false;
            }
            if (codename && !codename->empty()) {
                value = *codename;
            }
        }
        output = std::move(value);
        return true;
    }
    static bool read_characters(const ff::PackageGraph &graph,
        const roster_names::Tables &labels,
        std::vector<composition::Character> &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop,
        std::optional<std::uint64_t> ordinal,
        bool names_only) {
        std::vector<c::Character> out;
        for (const auto &record : graph.zones()[0].session->records()) {
            if (record.kind == 61 && (!ordinal || record.ordinal == *ordinal)) {
                c::Character character;
                if (names_only) {
                    if (stop.stop_requested()) {
                        operation_failure = diagnostics::cancellation_failure();
                        return false;
                    }
                    if (!internal_name(graph, record.ordinal, character.names.internal_name, operation_failure)) {
                        return false;
                    }
                } else if (!campaign_character(graph, record, character, operation_failure, stop)) {
                    return false;
                }
                out.push_back(std::move(character));
                continue;
            }
            if (record.kind == 211 && (!ordinal || record.ordinal == *ordinal)) {
                if ((stop).stop_requested()) {
                    operation_failure = diagnostics::cancellation_failure();
                    return false;
                }

                if (!record.header) {
                    operation_failure = failure("input_missing",
                        qcodex::localization::message("message.characters.operator_has_no_materialized_record_body"));
                    return false;
                }
                const auto header = *record.header;
                qcodex::asset_readers::ff25::native::fastfile::ByteSpan body;
                if (!graph.bytes(header, body, operation_failure)) {
                    return false;
                }
                const auto *layout = operator_layout(graph, header, 211, operation_failure);
                if (!layout) {
                    return false;
                }
                const auto &skin_array = *layout->child("skins");
                const auto &skin_slot = *skin_array.element->child("skin");
                if (!record.name_key) {
                    operation_failure = failure("semantic_unknown",
                        qcodex::localization::message("message.characters.operator_registration_key_not_recovered"));
                    return false;
                }
                c::Character character;
                character.identity = std::format("{:016x}", *record.name_key & mask);
                character.ordinal = record.ordinal;
                std::optional<std::string> read_1;
                if (!label(graph,
                        header,
                        layout->child("codename")->offset,
                        qcodex::localization::message("message.characters.code_name"),
                        character.diagnostics,
                        read_1,
                        operation_failure)) {
                    return false;
                }
                character.codename = read_1;
                std::optional<std::string> read_2;
                if (!label(graph,
                        header,
                        layout->child("gender")->offset,
                        qcodex::localization::message("message.characters.gender"),
                        character.diagnostics,
                        read_2,
                        operation_failure)) {
                    return false;
                }
                character.gender = read_2;
                std::uint64_t read_3;
                if (!ff::u64(body, skin_array.count_offset, read_3, operation_failure)) {
                    return false;
                }
                const auto raw_count = std::bit_cast<std::int64_t>(read_3);
                std::uint64_t default_key;
                if (!ff::u64(body, layout->wire.at("default_skin_key"), default_key, operation_failure)) {
                    return false;
                }
                const auto folded_default = default_key & mask;
                if (folded_default) {
                    character.default_skin = std::format("{:016x}", folded_default);
                }
                std::size_t count = 0;
                if (raw_count < 0) {
                    character.diagnostics.push_back({"negative_declared_count",
                        qcodex::localization::message(
                            "message.characters.the_record_body_declares_a_negative_entry_count_clamped_to_0",
                            {raw_count})});
                } else if (raw_count > 64) {
                    character.diagnostics.push_back({"declared_count_out_of_range",
                        qcodex::localization::message(
                            "message.characters.the_record_body_declares_entries_exceeding_the_limit_of_64_clamped_to_0",
                            {raw_count})});
                } else {
                    count = static_cast<std::size_t>(raw_count);
                }
                if (count) {
                    std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> selection;
                    if (!graph.resolve(header, skin_array.offset, selection, operation_failure)) {
                        return false;
                    }
                    if (!selection) {
                        operation_failure = failure("input_missing",
                            qcodex::localization::message(
                                "message.characters.operator_declares_skins_but_its_selection_array_is_not_materialized"));
                        return false;
                    }
                    qcodex::asset_readers::ff25::native::fastfile::zone::View read_4;
                    if (!graph.subview(*selection, 0, count * skin_array.stride, read_4, operation_failure)) {
                        return false;
                    }
                    if (qcodex::asset_readers::ff25::native::fastfile::ByteSpan validated_bytes;
                        !graph.bytes(read_4, validated_bytes, operation_failure)) {
                        return false;
                    }
                    for (std::size_t n = 0; n < count; ++n) {
                        if ((stop).stop_requested()) {
                            operation_failure = diagnostics::cancellation_failure();
                            return false;
                        }

                        std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> read_6;
                        if (!graph.asset_field(*selection,
                                n * skin_array.stride + skin_slot.offset,
                                skin_slot.kind,
                                read_6,
                                operation_failure)) {
                            return false;
                        }
                        if (const auto target = read_6) {
                            c::CharacterSkin read_5;
                            if (!skin(graph,
                                    *target,
                                    static_cast<std::uint32_t>(n),
                                    folded_default,
                                    labels,
                                    read_5,
                                    operation_failure,
                                    names_only)) {
                                return false;
                            }
                            character.skins.push_back(read_5);
                        } else {
                            character.diagnostics.push_back({"skin_selection_slot_empty",
                                qcodex::localization::message("message.characters.operator_0x30_entry_is_0", {n})});
                        }
                    }
                }
                // +0x10 声明的默认皮肤可独立于 +0x30 的普通皮肤数组。
                if (folded_default && (count || raw_count == 0) &&
                    std::ranges::none_of(character.skins, &c::CharacterSkin::default_for_gender)) {
                    std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> target;
                    diagnostics::Failure default_failure;
                    c::CharacterSkin default_skin;
                    if (graph.assets_by_name(skin_slot.kind, default_key, target, default_failure) && target &&
                        skin(graph, *target, {}, folded_default, labels, default_skin, default_failure, names_only)) {
                        character.skins.push_back(std::move(default_skin));
                    } else {
                        if (default_failure.code.empty()) {
                            default_failure = failure("input_missing",
                                qcodex::localization::message("message.characters.default_skin_not_materialized"));
                        }
                        if (character.skins.empty() || default_failure.code == "source_changed" ||
                            !asset::isolatable_content_error(default_failure.code)) {
                            operation_failure = std::move(default_failure);
                            return false;
                        }
                        character.diagnostics.push_back({default_failure.code, std::move(default_failure.message)});
                    }
                }
                // +0x08 is accepted only when it exactly identifies one skin in this
                // operator's declared selection array. Do not interpret +0x60.
                std::uint64_t read_8;
                if (!ff::u64(body, layout->wire.at("current_skin_key"), read_8, operation_failure)) {
                    return false;
                }
                const auto selected = std::format("{:016x}", read_8 & mask);
                const auto matches = std::ranges::count(character.skins, selected, &c::CharacterSkin::identity);
                if (matches == 1) {
                    const auto named_skin = std::ranges::find(character.skins, selected, &c::CharacterSkin::identity);
                    if (raw_count == 0 || named_skin->array_index) {
                        character.names = named_skin->names;
                    }
                }
                character.names.internal_name = character.codename.value_or(character.identity);
                character.display_name = roster_names::preferred(character.names);
                out.push_back(std::move(character));
            }
        }
        operation_output = std::move(out);
        return true;
    }
    bool decode(const ff::PackageGraph &graph,
        const roster_names::Tables &labels,
        std::vector<composition::Character> &output,
        diagnostics::Failure &failure,
        std::stop_token stop,
        std::optional<std::uint64_t> ordinal) {
        return read_characters(graph, labels, output, failure, stop, ordinal, false);
    }
    bool display_names(const ff::PackageGraph &graph,
        const roster_names::Tables &labels,
        std::uint64_t ordinal,
        asset::DisplayNames &output,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        std::vector<composition::Character> characters;
        if (!read_characters(graph, labels, characters, failure, stop, ordinal, true)) {
            return false;
        }
        if (characters.size() != 1) {
            failure = {
                "invalid_content", localization::message("message.display-names.character_name_has_no_unique_record")};
            return false;
        }
        output = std::move(characters.front().names);
        return true;
    }
    bool resolve(std::vector<c::Character> &characters,
        std::span<const catalog::CatalogEntry> entries,
        const ff::PackageGraph &graph,
        const asset::AssetRef &root,
        bool &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) {
        QCODEX_MEASURE_SCOPE(Ff25::ResolveCharacterComponents);
        std::map<std::uint64_t, std::vector<const catalog::CatalogEntry *>> candidates;
        for (const auto &entry : entries) {
            if ((stop).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }

            if (entry.ref.type_id != "native:25:ddc67364" || entry.ref.catalog_id != root.catalog_id ||
                !entry.ref.native_key) {
                continue;
            }
            const auto key = name_exchange::parse_hash(*entry.ref.native_key, *name_exchange::rule_for_domain("asset"));
            if (!key) {
                continue;
            }
            auto &rows = candidates[*key & mask];
            if (!std::ranges::any_of(rows, [&](const auto *row) {
                return row->ref.asset_id == entry.ref.asset_id;
            })) {
                rows.push_back(&entry);
            }
        }
        for (auto &character : characters) {
            for (auto &skin : character.skins) {
                for (std::size_t n = 0; n < skin.components.size(); ++n) {
                    auto &part = skin.components[n];
                    if (!part.reference || part.status == c::ComponentStatus::unsupported) {
                        continue;
                    }
                    if ((stop).stop_requested()) {
                        operation_failure = diagnostics::cancellation_failure();
                        return false;
                    }

                    const auto found = candidates.find(*part.reference);
                    const catalog::CatalogEntry *selected = nullptr;
                    std::optional<asset::DataDiagnostic> resolution_issue;
                    if (found != candidates.end()) {
                        if (found->second.size() == 1) {
                            selected = found->second.front();
                        } else {
                            // OperatorSkin +0x30..+0x58 是模型名称键；原生 operator212
                            // 只在 +0x88/+0x90 读取模型指针，不得把名称键伪装成指针字段。
                            std::optional<ff::zone::View> target;
                            diagnostics::Failure resolution_failure;
                            const auto use = ff::PackageGraph::NameReference::operator_model;
                            if (!graph.assets_by_name(8, *part.reference, target, resolution_failure, use)) {
                                // 来源失效须交给目录刷新处理，不能持久化为部件缺失。
                                if (resolution_failure.kind == diagnostics::FailureKind::cancelled ||
                                    resolution_failure.code == "source_changed" || resolution_failure.system_error) {
                                    operation_failure = resolution_failure;
                                    return false;
                                }
                                resolution_issue = asset::DataDiagnostic{
                                    resolution_failure.code, part.provenance + ": " + resolution_failure.message};
                            } else if (target) {
                                const ff::LoadedZone *owner;
                                if (!graph.origin(*target, owner, operation_failure)) {
                                    return false;
                                }
                                std::optional<asset::AssetRef> external;
                                if (!graph.asset_reference(*target, external, operation_failure)) {
                                    return false;
                                }
                                std::set<std::string> matches;
                                for (const auto *row : found->second) {
                                    const auto &ref = row->ref;
                                    if (external) {
                                        if (ref == *external) {
                                            matches.insert(ref.asset_id);
                                            selected = row;
                                        }
                                        continue;
                                    }
                                    catalog_detail::Occurrence occurrence;
                                    if (!catalog_detail::occurrence(ref, occurrence, operation_failure)) {
                                        return false;
                                    }
                                    if (io::path_key(ref.source_path) != io::path_key(owner->source.path) ||
                                        ref.source_revision != owner->source.input_sha256 ||
                                        ref.reader_revision != owner->source.reader_revision ||
                                        occurrence.region != owner->region) {
                                        continue;
                                    }
                                    for (const auto &record : owner->session->records()) {
                                        if (record.kind == 8 && record.header == target &&
                                            record.ordinal == occurrence.ordinal) {
                                            matches.insert(ref.asset_id);
                                            selected = row;
                                        }
                                    }
                                }
                                if (matches.size() != 1) {
                                    selected = nullptr;
                                }
                            }
                        }
                    }
                    if (!selected) {
                        const bool ambiguous = found != candidates.end() && !found->second.empty();
                        part.status = c::ComponentStatus::unresolved;
                        // 脚本原文可独立核验。发生项有歧义时保留文本，仍不发布绑定。
                        if (graph.zones()[0].session->records()[character.ordinal].kind != 61) {
                            part.name.reset();
                        }
                        part.asset_id.reset();
                        part.asset.reset();
                        part.evidence = c::RosterEvidence::proven_body;
                        part.diagnostic = resolution_issue
                            ? std::move(resolution_issue)
                            : std::optional{asset::DataDiagnostic{
                                  ambiguous ? "component_source_ambiguous" : "component_identity_not_in_catalog",
                                  part.provenance +
                                      (ambiguous
                                              ? qcodex::localization::message(
                                                    "message.characters.matches_multiple_catalog_sources_the_in_file_reference_cannot_uniquely_locate_the_component")
                                              : qcodex::localization::message(
                                                    "message.characters.model_identity_not_in_catalog"))}};
                    } else {
                        part.name = selected->name;
                        part.asset_id = selected->ref.asset_id;
                        part.asset = selected->ref;
                        part.status = c::ComponentStatus::resolved;
                        part.evidence = (name_exchange::asset_hash(selected->name) & mask) == *part.reference
                            ? c::RosterEvidence::verified_hash_match
                            : c::RosterEvidence::proven_body;
                        part.diagnostic.reset();
                        if (part.slot == c::CharacterSlot::head_frontend ||
                            part.slot == c::CharacterSlot::body_frontend) {
                            part.diagnostic = asset::DataDiagnostic{"component_usage_context_unknown",
                                qcodex::localization::message(
                                    "message.characters.is_verified_to_participate_in_frontend_head_body_pairing_the_specific_scenario_enabling",
                                    {part.provenance})};
                        }
                    }
                }
                publish(skin);
            }
        }
        for (auto &character : characters) {
            character.names.internal_name = character.codename.value_or(character.identity);
            if (character.names.internal_name.empty()) {
                character.names.internal_name = character.identity;
            }
            character.display_name = roster_names::preferred(character.names);
            if (!character.display_name) {
                character.display_name = character.names.internal_name;
            }
        }
        operation_output = !candidates.empty();
        return true;
    }
    bool name_keys(const ff::PackageGraph &graph,
        std::uint64_t ordinal,
        std::vector<std::uint64_t> &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) {
        std::vector<std::uint64_t> out;
        const ff::zone::Record *record;
        if (!graph.zones()[0].session->record(ordinal, record, operation_failure) || !record->header) {
            operation_failure = failure("source_changed",
                qcodex::localization::message("message.characters.character_record_not_materialized"));
            return false;
        }
        if (record->kind == 61) {
            operation_output = {};
            return true;
        }
        const auto header = *record->header;
        qcodex::asset_readers::ff25::native::fastfile::ByteSpan bytes;
        if (!graph.bytes(header, bytes, operation_failure)) {
            return false;
        }
        const auto *layout = operator_layout(graph, header, 211, operation_failure);
        if (!layout) {
            return false;
        }
        const auto &skin_array = *layout->child("skins");
        const auto &skin_slot = *skin_array.element->child("skin");
        std::uint64_t read_1;
        if (!ff::u64(bytes, skin_array.count_offset, read_1, operation_failure)) {
            return false;
        }
        const auto count = std::bit_cast<std::int64_t>(read_1);
        if (count > 0 && count <= 64) {
            std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> read_5;
            if (!graph.resolve(header, skin_array.offset, read_5, operation_failure)) {
                return false;
            }
            if (const auto array = read_5) {
                for (std::int64_t n = 0; n < count; ++n) {
                    if ((stop).stop_requested()) {
                        operation_failure = diagnostics::cancellation_failure();
                        return false;
                    }

                    std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> read_4;
                    if (!graph.asset_field(*array,
                            static_cast<std::size_t>(n) * skin_array.stride + skin_slot.offset,
                            skin_slot.kind,
                            read_4,
                            operation_failure)) {
                        return false;
                    }
                    if (const auto target = read_4) {
                        std::uint64_t read_3;
                        if (!skin_label_key(graph, *target, read_3, operation_failure)) {
                            return false;
                        }
                        out.push_back(read_3);
                    }
                }
            }

        } else if (count == 0) {
            std::uint64_t read_8;
            if (!ff::u64(bytes, layout->wire.at("default_skin_key"), read_8, operation_failure)) {
                return false;
            }
            // 与组装读取使用相同的默认皮肤判定，空键没有可查询的 operatorskin。
            if ((read_8 & mask) == 0) {
                operation_output.clear();
                return true;
            }
            std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> read_9;
            if (!graph.assets_by_name(skin_slot.kind, read_8, read_9, operation_failure)) {
                return false;
            }
            if (const auto target = read_9) {
                std::uint64_t read_7;
                if (!skin_label_key(graph, *target, read_7, operation_failure)) {
                    return false;
                }
                out.push_back(read_7);
            }
        }
        operation_output = std::move(out);
        return true;
    }
    bool validate_previews(const composition::Characters &value, diagnostics::Failure &operation_failure) {
        for (const auto &character : value.characters) {
            for (const auto &skin : character.skins) {
                auto expected = skin;
                publish(expected);
                if (expected.previews != skin.previews) {
                    operation_failure = diagnostics::Failure{"invalid_roster",
                        qcodex::localization::message(
                            "message.characters.character_preview_declaration_does_not_match_verified_components")};
                    return false;
                }
            }
        }
        return true;
    }

} // namespace qcodex::asset_readers::ff25::characters
