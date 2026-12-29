#include <qcodex/cache/contracts.hpp>
#include <qcodex/localization/message.hpp>
// Native operator (221) and skin (222) records.
#include "roster.hpp"
#include "../catalog/configuration.hpp"
#include "../catalog/dependencies.hpp"
#include "../native/serialization/structured_scripts.hpp"
#include "../native/serialization/structured_layouts.hpp"
#include <qcodex/asset_readers/iw_fastfile/structured_data.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <format>
namespace qcodex::asset_readers::ff24::roster {
    namespace {
        /** @brief 一次角色读取持有实际消费的 profile、名单及记录来源；发布前整体重新核验。 */
        struct CharacterInputs final : asset::ISourceLease {
            std::vector<std::shared_ptr<const asset::ISourceLease>> leases;
            bool relation_inputs(asset::RelationInputs &inputs) const override {
            for (const auto &lease : leases) {
                if (!inputs.collect(lease)) {
                    return false;
                }
            }
            return true;
        }
        bool verify(diagnostics::Failure &failure) const override {
                for (const auto &lease : leases) {
                    if (!lease || !lease->verify(failure)) {
                        return false;
                    }
                }
                return true;
            }
        };
        bool property_text(const catalog_detail::ResolvedRecord &record,
            std::uint64_t property,
            std::optional<std::string> &text,
            diagnostics::Failure &failure) {
            std::optional<catalog_detail::ScriptValue> value;
            const auto &memory = record.source->records;
            const auto object = record.header + memory.script_layouts().root.at("data_descriptor");
            if (!catalog_detail::script_property(memory, object, property, value, failure)) {
                return false;
            }
            text.reset();
            return !value || catalog_detail::script_text(memory, *value, text, failure);
        }
        /** @brief 501c880 原行序匹配身体键；77a7770 的原 hands 属性决定 type2 包，未命中不冒充 fallback。 */
        bool custom_hands(const catalog_detail::ResolvedRecord &body_root,
            catalog_detail::Dependencies &dependencies,
            const Models &models,
            std::uint64_t body_key,
            const composition::CharacterCustomization &customization,
            composition::CharacterComponent &output,
            bool &hands_override_applied,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            using namespace catalog_detail;
            const auto &memory = body_root.source->records;
            const auto &script = memory.script_layouts();
            const auto object = body_root.header + script.root.at("data_descriptor");
            std::optional<ScriptValue> list;
            if (!script_property(memory, object, UINT64_C(0x0f86028eb2247509), list, failure)) {
                return false;
            }
            if (!list || list->tag != script.projection.list_tag) {
                failure = {
                    "customization_body_list_missing", "Explicit profile body root has no native body record list"};
                return false;
            }
            std::vector<ScriptValue> rows;
            if (!script_array(memory, *list, rows, failure)) {
                return false;
            }
            const auto package =
                [&](const ResolvedRecord &record, std::uint64_t record_key, std::string relation) -> bool {
                std::optional<std::string> body_name, hands_name;
                if (!property_text(record, UINT64_C(0x9de543933e6e703a), body_name, failure) ||
                    !property_text(record, UINT64_C(0xa0f7f44c3f15492a), hands_name, failure)) {
                    return false;
                }
                if (!body_name || body_name->empty() || !hands_name || hands_name->empty()) {
                    failure = {"customization_package_missing",
                        "Selected body record lacks the body/hands names required by native package registration"};
                    return false;
                }
                std::optional<ScriptValue> primary;
                const auto &record_memory = record.source->records;
                const auto &record_script = record_memory.script_layouts();
                if (!script_property(record_memory,
                        record.header + record_script.root.at("data_descriptor"),
                        UINT64_C(0x2b7def192bb7c6a8),
                        primary,
                        failure)) {
                    return false;
                }
                native::ByteSpan raw;
                std::uint32_t primary_index;
                if (!primary || primary->tag != record_script.projection.index_tag) {
                    failure = {"customization_package_index_missing",
                        "Selected body record has no native primary package index"};
                    return false;
                }
                if (!record_memory.bytes(primary->payload, 4, raw, failure) ||
                    !native::u32(raw, 0, primary_index, failure)) {
                    return false;
                }
                if (primary_index > UINT16_MAX) {
                    failure = {"customization_package_index_invalid",
                        "Native customization primary package index exceeds u16"};
                    return false;
                }
                std::uint64_t hands_key;
                if (!script_model_key(*hands_name, hands_key, failure)) {
                    return false;
                }
                const asset::AssetRef *explicit_hands = nullptr;
                if (customization.viewhands) {
                    Occurrence selected;
                    if (!occurrence(*customization.viewhands, selected, failure)) {
                        return false;
                    }
                    if (selected.kind == 9 && !(selected.key >> 63) && (selected.key & mask) == hands_key) {
                        explicit_hands = &*customization.viewhands;
                        hands_override_applied = true;
                    }
                }
                return models.character(composition::CharacterSlot::viewhands,
                    hands_key,
                    std::format(
                        "explicit profile={};{};typed115:{:016x};primary_index={};native-77a7770:property=0xa0f7f44c3f15492a;native-77a6b80:body package+0x24 ->type2",
                        customization.profile->asset_id,
                        relation,
                        record_key,
                        primary_index),
                    output,
                    failure,
                    explicit_hands);
            };
            for (std::size_t index = 0; index < rows.size(); ++index) {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                std::optional<std::size_t> row_object;
                if (rows[index].tag != script.projection.object_entry_tag) {
                    failure = {"unsupported_customization_row", "FF24 native body record row is not a ScriptObject"};
                    return false;
                }
                if (!memory.resolve(rows[index].payload, script.object.wire.size, row_object, failure)) {
                    return false;
                }
                if (!row_object) {
                    continue;
                }
                std::optional<ScriptValue> reference;
                if (!script_property(memory, *row_object, UINT64_C(0xb79831bfd2f012cd), reference, failure)) {
                    return false;
                }
                std::optional<std::string> record_name;
                if (reference && !script_text(memory, *reference, record_name, failure)) {
                    return false;
                }
                if (!record_name) {
                    continue;
                }
                const auto record_key = script_reference_key(*record_name, UINT64_C(0x5401bb5448ac823c));
                ResolvedRecord record;
                if (!dependencies.resolve(115, record_key, record, failure)) {
                    return false;
                }
                std::optional<std::string> body_name;
                if (!property_text(record, UINT64_C(0x9de543933e6e703a), body_name, failure)) {
                    return false;
                }
                std::uint64_t candidate_key = 0;
                if (body_name && !script_model_key(*body_name, candidate_key, failure)) {
                    return false;
                }
                if (candidate_key == (body_key & mask)) {
                    return package(record,
                        record_key,
                        std::format(
                            "native-501c880:bodyRoot[{}].property=0xb79831bfd2f012cd;body property=0x9de543933e6e703a matches {:016x}",
                            index,
                            body_key & mask));
                }
            }
            // 5013210 仅在完整原序搜索无匹配后读取该 fallback 引用；不得把它描述为皮肤匹配。
            std::optional<ScriptValue> fallback;
            if (!script_property(memory, object, UINT64_C(0x7cec32e721dd472d), fallback, failure)) {
                return false;
            }
            std::optional<std::string> fallback_name;
            if (fallback && !script_text(memory, *fallback, fallback_name, failure)) {
                return false;
            }
            if (fallback_name) {
                const auto fallback_key = script_reference_key(*fallback_name, UINT64_C(0x5401bb5448ac823c));
                ResolvedRecord fallback_record;
                if (!dependencies.resolve(115, fallback_key, fallback_record, failure)) {
                    return false;
                }
                return package(fallback_record,
                    fallback_key,
                    std::format("native-5013210:fallback property=0x7cec32e721dd472d after no body match for {:016x}",
                        body_key & mask));
            }
            composition::CharacterComponent result;
            result.slot = composition::CharacterSlot::viewhands;
            result.provenance = std::format(
                "explicit profile={};native-501c880 body key {:016x}: no matching record or declared fallback",
                customization.profile->asset_id,
                body_key & mask);
            result.diagnostic = {"customization_body_unmatched",
                "No declared body record matches the skin body and no native fallback is present"};
            output = std::move(result);
            return true;
        }
    }
    bool characters(const std::shared_ptr<cache::ICache> &cpu_cache,
        const source::SourceContext &installation,
        const catalog::ReadSession &view,
        std::string_view root,
        composition::Characters &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop,
        const composition::RosterProgressSink &progress,
        const asset::AssetRef *selected,
        std::string_view selected_skin,
        const PreparedSource *prepared,
        const composition::CharacterCustomization &customization,
        const asset::AssetRef *explicit_head,
        const asset::AssetRef *explicit_body) {
        if (!customization.validate(operation_failure)) {
            return false;
        }
        if (progress) {
            progress({"characters.locate",
                qcodex::localization::message("message.characters.read_character_assets_from_the_catalog")});
        }
        std::vector<catalog::CatalogEntry> rows;
        if (selected) {
            catalog::CatalogEntry row;
            if (!view.asset(selected->asset_id, row, operation_failure)) {
                return false;
            }
            rows.push_back(std::move(row));
        } else {
            std::vector<catalog::CatalogEntry> found;
            if (!entries(view, 221, found, operation_failure, stop)) {
                return false;
            }
            rows = std::move(found);
        }
        if (selected && rows.front().ref != *selected) {
            operation_failure = diagnostics::Failure{"source_changed",
                qcodex::localization::message("message.characters.character_root_asset_reference_changed")};
            return false;
        }
        const auto candidate = std::ranges::find_if(rows, [&](const auto &row) {
            return row.ref.native_key &&
                (selected || root.empty() || row.ref.asset_id == root || row.ref.source_id == root ||
                    row.source_name == root);
        });
        if (candidate == rows.end()) {
            operation_failure = diagnostics::Failure{"source_missing",
                qcodex::localization::message("message.roster.no_matching_character_assets_in_the_catalog")};
            return false;
        }
        catalog::CatalogEntry read_1;
        if (!view.asset(candidate->ref.asset_id, read_1, operation_failure)) {
            return false;
        }
        const auto anchor = std::move(read_1).ref;
        qcodex::asset_readers::ff24::roster::Models local_models;
        if (!prepared &&
            !Models::open(view, local_models, operation_failure, stop, selected || !selected_skin.empty())) {
            return false;
        }
        const auto &models = prepared ? prepared->models : local_models;
        qcodex::compression::Oodle decoder;
        if (!compression::Oodle::open(decoder, operation_failure, stop)) {
            return false;
        }
        if (progress) {
            progress({"characters.read", qcodex::localization::message("message.characters.read_character_file")});
        }
        std::shared_ptr<const qcodex::asset_readers::ff24::catalog_detail::LoadedSource> loaded;
        if (!prepared &&
            !catalog_detail::load_records(cpu_cache, installation, anchor, decoder, loaded, operation_failure, stop)) {
            return false;
        }
        const auto &source = prepared ? *prepared->records : *loaded;
        if (!source.receipt.lease || !source.receipt.lease->verify(operation_failure)) {
            return false;
        }
        const auto &records = source.records;
        qcodex::asset_readers::ff24::roster::Names local_names;
        if (!prepared && !Names::open(records, local_names, operation_failure, stop)) {
            return false;
        }
        const auto &names = prepared ? prepared->names : local_names;
        catalog_detail::Dependencies dependencies(cpu_cache, installation, &view, decoder, stop);
        std::shared_ptr<const catalog_detail::LoadedSource> profile;
        std::optional<catalog_detail::ResolvedRecord> body_root;
        if (customization.profile) {
            catalog_detail::Occurrence profile_identity;
            if (!catalog_detail::occurrence(*customization.profile, profile_identity, operation_failure)) {
                return false;
            }
            if (profile_identity.kind != 115 || profile_identity.key >> 63) {
                operation_failure = {"character_profile_mismatch",
                    "Explicit character profile is not a frozen real ScriptBundle definition"};
                return false;
            }
            catalog_detail::ResolvedRecord profile_record;
            if (!dependencies.read_candidate(*customization.profile, profile_record, operation_failure)) {
                return false;
            }
            profile = profile_record.source;
            const auto profile_object =
                profile_record.header + profile->records.script_layouts().root.at("data_descriptor");
            std::optional<catalog_detail::ScriptValue> body_property;
            std::optional<std::uint64_t> body_root_key;
            if (!catalog_detail::script_property(
                    profile->records, profile_object, UINT64_C(0x0f86028eb2247509), body_property, operation_failure) ||
                (body_property &&
                    !catalog_detail::script_reference(profile->records,
                        *body_property,
                        UINT64_C(0x630c0fff6758a320),
                        body_root_key,
                        operation_failure))) {
                return false;
            }
            if (!body_root_key) {
                operation_failure = {"customization_body_root_missing",
                    "Explicit customization profile does not declare a native body record root"};
                return false;
            }
            catalog_detail::ResolvedRecord root_record;
            if (!dependencies.resolve(115, *body_root_key, root_record, operation_failure)) {
                return false;
            }
            body_root = std::move(root_record);
        }
        composition::Characters out;
        static_cast<asset::SourceReceipt &>(out) = source.receipt;
        out.customization = customization;
        out.anchor = anchor;
        catalog::CatalogQuery query;
        query.limit = 1;
        catalog::CatalogPage read_2;
        if (!view.query(read_2, operation_failure, query)) {
            return false;
        }
        out.catalog_generation = std::move(read_2).status.generation;
        roster_names::Cache language_cache;
        std::set<std::filesystem::path> name_sources;
        bool hands_override_applied = false;
        for (const auto &entry : rows) {
            if ((stop).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }

            if (entry.ref.source_id != anchor.source_id || !entry.ref.native_key) {
                continue;
            }
            std::size_t at;
            if (!source.header(entry.ref, at, operation_failure)) {
                return false;
            }
            const auto &actor = *records.root_layout(221).structured;
            const auto &skins = *actor.child("skins");
            const auto &slot = *skins.element->child("skin");
            const auto &skin_layout = records.root_layout(slot.kind).structured->layout;
            native::ByteSpan bytes;
            if (!records.bytes(at, actor.layout.size, bytes, operation_failure)) {
                return false;
            }
            std::uint64_t identity;
            if (!key(records, at, 221, identity, operation_failure)) {
                return false;
            }
            std::uint64_t default_skin_key;
            if (!native::u64(bytes, actor.layout.at("default_skin_key"), default_skin_key, operation_failure)) {
                return false;
            }
            const auto default_skin = default_skin_key & mask;
            const auto count = iw_fastfile::data_word(bytes.subspan(skins.count_offset, skins.count_width));
            if (count > 4096) {
                operation_failure = diagnostics::Failure{"invalid_content",
                    qcodex::localization::message("message.characters.character_skin_count_limit_exceeded")};
                return false;
            }
            std::optional<std::size_t> array;
            if (!records.resolve(
                    at + skins.offset, static_cast<std::size_t>(count) * skins.stride, array, operation_failure)) {
                return false;
            }
            if (count && !array) {
                operation_failure = diagnostics::Failure{"invalid_content",
                    qcodex::localization::message("message.characters.character_skin_array_missing")};
                return false;
            }
            composition::Character character;
            character.asset = entry.ref;
            character.input_sha256 = source.receipt.input_sha256;
            character.identity = std::format("{:016x}", identity);
            character.display_name = character.codename = names.get(identity);
            character.ordinal = entry.ref.ordinal;
            if (default_skin) {
                character.default_skin = std::format("{:016x}", default_skin);
            }
            std::vector<std::uint64_t> display_keys;
            for (std::size_t i = 0; i < count; ++i) {
                if ((stop).stop_requested()) {
                    operation_failure = diagnostics::cancellation_failure();
                    return false;
                }

                std::optional<std::size_t> skin_at;
                if (!records.resolve_asset(*array + i * skins.stride + slot.offset,
                        slot.kind,
                        skin_layout.size,
                        skin_at,
                        operation_failure)) {
                    return false;
                }
                if (!skin_at) {
                    continue;
                }
                std::uint64_t skin_key;
                if (!key(records, *skin_at, slot.kind, skin_key, operation_failure)) {
                    return false;
                }
                const auto skin_identity = std::format("{:016x}", skin_key);
                if (!selected_skin.empty() && skin_identity != selected_skin) {
                    continue;
                }
                native::ByteSpan skin_bytes;
                if (!records.bytes(*skin_at, skin_layout.size, skin_bytes, operation_failure)) {
                    return false;
                }
                std::uint64_t display_key;
                if (!native::u64(skin_bytes, skin_layout.at("display_key"), display_key, operation_failure)) {
                    return false;
                }
                display_keys.push_back(display_key);
                composition::CharacterSkin skin;
                skin.identity = skin_identity;
                skin.name = names.get(skin_key);
                skin.array_index = static_cast<std::uint32_t>(i);
                skin.default_for_gender = skin_key == default_skin;
                const auto head_key_at = skin_layout.at("head_model_key");
                const auto body_key_at = skin_layout.at("body_model_key");
                std::uint64_t read_4;
                if (!native::u64(skin_bytes, head_key_at, read_4, operation_failure)) {
                    return false;
                }
                composition::CharacterComponent read_5;
                if (!models.character(composition::CharacterSlot::head,
                        read_4,
                        std::format("operatorskin(222):{}+0x{:x}", skin.identity, head_key_at),
                        read_5,
                        operation_failure,
                        (!selected_skin.empty() || skin.default_for_gender) ? explicit_head : nullptr)) {
                    return false;
                }
                skin.components.push_back(std::move(read_5));
                std::uint64_t read_6;
                if (!native::u64(skin_bytes, body_key_at, read_6, operation_failure)) {
                    return false;
                }
                composition::CharacterComponent read_7;
                if (!models.character(composition::CharacterSlot::body,
                        read_6,
                        std::format("operatorskin(222):{}+0x{:x}", skin.identity, body_key_at),
                        read_7,
                        operation_failure,
                        (!selected_skin.empty() || skin.default_for_gender) ? explicit_body : nullptr)) {
                    return false;
                }
                skin.components.push_back(std::move(read_7));
                if (body_root) {
                    composition::CharacterComponent hands;
                    if (!custom_hands(*body_root,
                            dependencies,
                            models,
                            read_6,
                            customization,
                            hands,
                            hands_override_applied,
                            operation_failure,
                            stop)) {
                        return false;
                    }
                    skin.components.push_back(std::move(hands));
                }
                if (skin.components[0].asset_id && skin.components[1].asset_id) {
                    skin.previews.standard =
                        composition::CharacterPair{*skin.components[0].asset_id, *skin.components[1].asset_id};
                }
                character.skins.push_back(std::move(skin));
            }
            std::uint64_t root_display_key;
            if (!localization_key(source, entry.ref, root_display_key, operation_failure)) {
                return false;
            }
            display_keys.push_back(root_display_key);
            roster_names::Tables labels;
            if (!roster_names::read(cpu_cache,
                    installation,
                    entry.ref,
                    view,
                    display_keys,
                    labels,
                    operation_failure,
                    stop,
                    language_cache)) {
                return false;
            }
            for (std::size_t index = 0; index < character.skins.size(); ++index) {
                auto &skin = character.skins[index];
                skin.names = labels.lookup(display_keys[index], skin.name.value_or(skin.identity));
            }
            character.names = labels.lookup(root_display_key, character.codename.value_or(character.identity));
            for (const auto &receipt : labels.sources) {
                if (name_sources.insert(receipt.path).second) {
                    out.name_sources.push_back(receipt);
                }
            }
            out.name_lookups.insert(out.name_lookups.end(), labels.lookups.begin(), labels.lookups.end());
            if (default_skin && !std::ranges::any_of(character.skins, [](const auto &skin) {
                return skin.default_for_gender;
            })) {
                character.diagnostics.push_back({"missing_definition",
                    qcodex::localization::message(
                        "message.characters.the_character_s_declared_default_skin_is_absent_from_its_selection_array")});
            }
            out.characters.push_back(std::move(character));
        }
        if (customization.viewhands && !hands_override_applied) {
            operation_failure = {"character_viewhands_mismatch",
                "Explicit viewhands do not match any selected skin's native customization record"};
            return false;
        }
        auto inputs = std::make_shared<CharacterInputs>();
        inputs->leases.push_back(out.lease);
        std::set<std::filesystem::path> component_paths;
        for (const auto &component : out.components) {
            component_paths.insert(component.path);
        }
        const auto observe = [&](const asset::SourceReceipt &receipt) {
            inputs->leases.push_back(receipt.lease);
            for (const auto &component : receipt.components) {
                if (component_paths.insert(component.path).second) {
                    out.components.push_back(component);
                }
            }
        };
        for (const auto &[id, definition] : dependencies.definitions()) {
            out.dependencies.push_back(definition);
        }
        for (const auto &[id, observation] : dependencies.observations()) {
            observe(observation.receipt);
        }
        for (const auto &receipt : out.name_sources) {
            observe(receipt);
        }
        out.lease = std::move(inputs);
        if (!out.lease->verify(operation_failure)) {
            return false;
        }

        if (progress) {
            progress({"characters.complete",
                qcodex::localization::message("message.characters.character_data_read_complete"),
                out.characters.size(),
                out.characters.size()});
        }
        operation_output = std::move(out);
        return true;
    }
} // namespace qcodex::asset_readers::ff24::roster
