#include <qcodex/cache/contracts.hpp>
#include <qcodex/localization/message.hpp>
// Use declared blueprint ownership, VM/WM preference and ordinal-zero attachment configuration.
#include "roster.hpp"
#include <qcodex/crypto/sha256.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <qcodex/serialization/json.hpp>
#include <algorithm>
#include <array>
#include <charconv>
#include <format>
#include <set>
namespace qcodex::asset_readers::ff24::roster {
    namespace {
        using namespace composition;
        struct Selection {
            const catalog_detail::LoadedSource &source;
            const Models &models;
            WeaponAppearance value;
            std::vector<std::string> tags;
            bool valid, viewmodel;
            std::span<const asset::AssetRef> frozen_models{};
            bool add(std::size_t at,
                WeaponPartSlot slot,
                std::string provenance,
                std::uint32_t tag,
                diagnostics::Failure &operation_failure) {
                const auto &records = source.records;
                native::ByteSpan native_header;
                std::uint64_t native_key;
                if (!records.bytes(at, 8, native_header, operation_failure) ||
                    !native::u64(native_header, 0, native_key, operation_failure)) {
                    return false;
                }
                const auto read_1 = native_key & mask;
                composition::WeaponComponent part;
                const asset::AssetRef *explicit_source = nullptr;
                for (const auto &ref : frozen_models) {
                    if (!(native_key >> 63)) {
                        break;
                    }
                    catalog_detail::Occurrence occurrence;
                    if (!catalog_detail::occurrence(ref, occurrence, operation_failure)) {
                        return false;
                    }
                    if (occurrence.kind != 9 || (occurrence.key & mask) != read_1) {
                        continue;
                    }
                    if (explicit_source && *explicit_source != ref) {
                        operation_failure = {"ambiguous_model_selection",
                            "Frozen weapon selection contains different sources for the same model key"};
                        return false;
                    }
                    explicit_source = &ref;
                }
                if (!models.native_weapon(
                        source, at, slot, std::move(provenance), part, operation_failure, explicit_source)) {
                    return false;
                }
                if (!part.name) {
                    std::optional<std::string> read_2;
                    if (!direct_name(records, at + 8, read_2, operation_failure)) {
                        return false;
                    }
                    part.name = std::move(read_2);
                }
                valid &= part.asset_id.has_value();
                value.parts.push_back(std::move(part));
                tags.push_back(std::format("{:08x}", tag));
                return true;
            }
            WeaponAppearance finish() {
                if (valid && !value.parts.empty()) {
                    WeaponSelection preview;
                    preview.blueprint_identity = value.selection;
                    preview.display_name = localization::render(value.name.value_or(value.selection), "en");
                    preview.mount_tags = std::move(tags);
                    for (const auto &part : value.parts) {
                        preview.model_asset_ids.push_back(*part.asset_id);
                    }
                    value.preview = std::move(preview);
                }
                return std::move(value);
            }
        };
        /** @brief 按2a39560的对象相等映射，把root第三组转换为原生候选索引。 */
        bool equipment_indices(const Memory &records,
            std::size_t root,
            std::array<std::vector<std::size_t>, 17> &output,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            std::array<std::vector<std::size_t>, 17> result;
            for (std::size_t category = 0; category < 17; ++category) {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                native::ByteSpan candidate_bytes, equipment_bytes;
                std::uint32_t candidate_count, equipment_count;
                if (!records.bytes(root + 88 + category * 16, 4, candidate_bytes, failure) ||
                    !native::u32(candidate_bytes, 0, candidate_count, failure) ||
                    !records.bytes(root + 704 + category * 16, 4, equipment_bytes, failure) ||
                    !native::u32(equipment_bytes, 0, equipment_count, failure)) {
                    return false;
                }
                if (candidate_count > 65536 || equipment_count > 65536) {
                    failure = {"resource_limit", "FF24 native equipment group exceeds 65536 entries"};
                    return false;
                }
                std::optional<std::size_t> candidates, equipment;
                if (!records.resolve(
                        root + 96 + category * 16, std::size_t(candidate_count) * 8, candidates, failure) ||
                    !records.resolve(
                        root + 712 + category * 16, std::size_t(equipment_count) * 8, equipment, failure)) {
                    return false;
                }
                if (!candidates || !equipment) {
                    continue;
                }
                // 原消费者以u16循环计数；普通类别重复匹配时后写覆盖，类别16累积bit。
                for (std::size_t index = 0; index < std::uint16_t(equipment_count); ++index) {
                    std::optional<std::size_t> declared;
                    if (!records.resolve_asset(*equipment + index * 8, 60, 2632, declared, failure)) {
                        return false;
                    }
                    if (!declared) {
                        continue;
                    }
                    for (std::size_t candidate_index = 0; candidate_index < std::uint16_t(candidate_count);
                        ++candidate_index) {
                        std::optional<std::size_t> candidate;
                        if (!records.resolve_asset(*candidates + candidate_index * 8, 60, 2632, candidate, failure)) {
                            return false;
                        }
                        if (candidate != declared) {
                            continue;
                        }
                        const auto limit = category == 13 ? 2047u : category == 16 ? 16u : 255u;
                        if (candidate_index >= limit) {
                            failure = {
                                "invalid_content", "FF24 native equipment index exceeds its packed descriptor field"};
                            return false;
                        }
                        if (category < 16) {
                            result[category].clear();
                        }
                        if (std::ranges::find(result[category], candidate_index) == result[category].end()) {
                            result[category].push_back(candidate_index);
                        }
                    }
                }
            }
            std::ranges::sort(result[16]);
            output = std::move(result);
            return true;
        }
        bool attachment(const Memory &records,
            std::size_t at,
            std::optional<std::size_t> override_at,
            std::size_t slot,
            Selection &selection,
            diagnostics::Failure &operation_failure,
            std::stop_token stop,
            std::string choice_source = {}) {
            std::uint64_t owner;
            if (!key(records, at, 60, owner, operation_failure)) {
                return false;
            }
            qcodex::asset_readers::ff24::native::ByteSpan header;
            if (!records.bytes(at, 2632, header, operation_failure)) {
                return false;
            }
            std::uint32_t count;
            if (!native::u32(header, 0x174, count, operation_failure)) {
                return false;
            }
            if (count > 256) {
                operation_failure = diagnostics::Failure{"resource_limit",
                    qcodex::localization::message("message.weapons.attachment_model_variant_count_limit_exceeded")};
                return false;
            }
            std::optional<std::size_t> selected;
            std::string field;
            const auto unresolved_mode = [&](std::string branch) -> bool {
                std::uint32_t mount;
                std::optional<std::string> name;
                if (!native::u32(header, 0x278, mount, operation_failure) ||
                    !direct_name(records, at + 8, name, operation_failure)) {
                    return false;
                }
                WeaponComponent part;
                part.reference = std::format("attachment(60):{:016x}", owner);
                part.name = std::move(name);
                part.provenance = std::format("{},owner={:016x},slot={}{}", branch, owner, slot, choice_source);
                part.diagnostic = asset::DataDiagnostic{"runtime_model_mode_unresolved",
                    "FF24 native model selection can switch this view-model request to the world-model field; the required runtime mode is absent"};
                selection.valid = false;
                selection.value.parts.push_back(std::move(part));
                selection.tags.push_back(std::format("{:08x}", mount));
                return true;
            };
            // 原生63f8220：+0x34非零且variant code非零时走typed164；否则按原数组索引。
            if (override_at && header[0x34]) {
                std::uint32_t variants;
                if (!native::u32(header, 0x30, variants, operation_failure)) {
                    return false;
                }
                if (variants > 10000) {
                    operation_failure = diagnostics::Failure{"resource_limit",
                        qcodex::localization::message("message.weapons.attachment_blueprint_count_limit_exceeded")};
                    return false;
                }
                std::optional<std::size_t> array;
                if (!records.resolve(at + 0x38, std::size_t(variants) * 8, array, operation_failure)) {
                    return false;
                }
                std::uint64_t blueprint_key;
                if (!key(records, *override_at, 164, blueprint_key, operation_failure)) {
                    return false;
                }
                bool owned = false;
                if (array) {
                    for (std::size_t i = 0; i < variants; ++i) {
                        if ((stop).stop_requested()) {
                            operation_failure = diagnostics::cancellation_failure();
                            return false;
                        }

                        std::optional<std::size_t> item;
                        if (!records.resolve_asset(*array + i * 8, 164, 360, item, operation_failure)) {
                            return false;
                        }
                        bool condition_read_2 = static_cast<bool>(item);
                        if (condition_read_2) {
                            std::uint64_t read_1;
                            if (!key(records, *item, 164, read_1, operation_failure)) {
                                return false;
                            }
                            condition_read_2 = static_cast<bool>(read_1 == blueprint_key);
                        }
                        if (condition_read_2) {
                            owned = true;
                            break;
                        }
                    }
                }
                if (!owned) {
                    operation_failure = diagnostics::Failure{"invalid_content",
                        qcodex::localization::message(
                            "message.weapons.weapon_blueprint_attachment_override_does_not_belong_to_the_native_attachment_variant_table")};
                    return false;
                }
                if (selection.viewmodel) {
                    native::ByteSpan blueprint;
                    if (!records.bytes(*override_at, 360, blueprint, operation_failure)) {
                        return false;
                    }
                    if (blueprint[0x131]) {
                        std::optional<std::size_t> view_model, world_model;
                        if (!records.resolve_asset(*override_at + 40, 9, 232, view_model, operation_failure) ||
                            !records.resolve_asset(*override_at + 16, 9, 232, world_model, operation_failure)) {
                            return false;
                        }
                        if (view_model != world_model) {
                            return unresolved_mode("attachmentblueprint(164)+0x131;native-63f8220:runtime-mode");
                        }
                    }
                }
                const auto offset = selection.viewmodel ? 0x28 : 0x10;
                std::optional<std::size_t> read_3;
                if (!records.resolve_asset(*override_at + offset, 9, 232, read_3, operation_failure)) {
                    return false;
                }
                selected = std::move(read_3);
                field = selection.viewmodel ? "attachmentblueprint(164)+0x28" : "attachmentblueprint(164)+0x10";
            } else if (count) {
                std::optional<std::size_t> array;
                if (!records.resolve(
                        at + (selection.viewmodel ? 0x180 : 0x178), std::size_t(count) * 8, array, operation_failure)) {
                    return false;
                }
                if (!array) {
                    operation_failure = diagnostics::Failure{"invalid_content",
                        qcodex::localization::message("message.weapons.attachment_model_array_is_empty")};
                    return false;
                }
                std::optional<std::size_t> read_4;
                if (!records.resolve_asset(*array, 9, 232, read_4, operation_failure)) {
                    return false;
                }
                selected = std::move(read_4);
                field = selection.viewmodel ? "attachment(60)+0x180[0]" : "attachment(60)+0x178[0]";
                if (selection.viewmodel && header[0x170]) {
                    std::optional<std::size_t> world_array, world_model;
                    if (!records.resolve(at + 0x178, std::size_t(count) * 8, world_array, operation_failure) ||
                        (world_array && !records.resolve_asset(*world_array, 9, 232, world_model, operation_failure))) {
                        return false;
                    }
                    if (selected != world_model) {
                        return unresolved_mode("attachment(60)+0x170;native-63f8220:runtime-mode");
                    }
                }
            }
            if (selected) {
                std::uint32_t read_5;
                if (!native::u32(header, 0x278, read_5, operation_failure)) {
                    return false;
                }
                if (!selection.add(*selected,
                        WeaponPartSlot::attachment,
                        std::format("{},owner={:016x},slot={},mount=+0x278{}", field, owner, slot, choice_source),
                        read_5,
                        operation_failure)) {
                    return false;
                }
            }

            return true;
        }
        bool decode(const catalog_detail::LoadedSource &loaded,
            const std::vector<catalog::CatalogEntry> &rows,
            const Models &models,
            const Names *prepared_names,
            std::vector<Weapon> &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token stop,
            std::span<const asset::AssetRef> frozen_models) {
            const auto &records = loaded.records;
            qcodex::asset_readers::ff24::roster::Names local_names;
            if (!prepared_names && !Names::open(records, local_names, operation_failure, stop)) {
                return false;
            }
            const auto &names = prepared_names ? *prepared_names : local_names;
            std::vector<Weapon> out;
            for (const auto &row : rows) {
                if ((stop).stop_requested()) {
                    operation_failure = diagnostics::cancellation_failure();
                    return false;
                }

                if (row.ref.source_id != loaded.anchor.source_id || !row.ref.native_key) {
                    continue;
                }
                std::size_t at;
                if (!loaded.header(row.ref, at, operation_failure)) {
                    return false;
                }
                qcodex::asset_readers::ff24::native::ByteSpan read_1;
                if (!records.bytes(at, 8, read_1, operation_failure)) {
                    return false;
                }
                std::uint64_t read_2;
                if (!native::u64(std::move(read_1), 0, read_2, operation_failure)) {
                    return false;
                }
                if (read_2 >> 63) {
                    continue;
                }
                std::uint64_t identity;
                if (!key(records, at, 61, identity, operation_failure)) {
                    return false;
                }
                std::optional<std::string> name;
                if (!direct_name(records, at + 8, name, operation_failure)) {
                    return false;
                }
                std::optional<std::size_t> definition;
                if (!records.resolve(at + 0x20, 0x4058, definition, operation_failure)) {
                    return false;
                }
                std::array<std::optional<std::size_t>, 2> base_models;
                if (definition) {
                    if (!records.resolve_asset(*definition + 8, 9, 232, base_models[0], operation_failure) ||
                        !records.resolve_asset(*definition + 56, 9, 232, base_models[1], operation_failure)) {
                        return false;
                    }
                }
                Weapon weapon;
                weapon.asset = row.ref;
                weapon.family = std::format("{:016x}", identity);
                weapon.display_name = name;
                qcodex::asset_readers::ff24::native::ByteSpan read_5;
                if (!records.bytes(at + 0x3d0, 4, read_5, operation_failure)) {
                    return false;
                }
                std::uint32_t count;
                if (!native::u32(std::move(read_5), 0, count, operation_failure)) {
                    return false;
                }
                if (count > 10000) {
                    operation_failure = diagnostics::Failure{"resource_limit",
                        qcodex::localization::message("message.weapons.weapon_blueprint_count_limit_exceeded")};
                    return false;
                }
                std::optional<std::size_t> array;
                if (!records.resolve(at + 0x3d8, std::size_t(count) * 8, array, operation_failure)) {
                    return false;
                }
                if (count && !array) {
                    operation_failure = diagnostics::Failure{"invalid_content",
                        qcodex::localization::message("message.weapons.weapon_blueprint_array_is_empty")};
                    return false;
                }
                struct ModelMode {
                    std::optional<std::size_t> base;
                    bool viewmodel, preferred;
                    std::string_view suffix;
                };
                // 既有身份保留优先 VM、缺失才 WM 的行为；显式身份只读自己声明的分支。
                std::vector<ModelMode> modes{
                    {base_models[0] ? base_models[0] : base_models[1], base_models[0].has_value(), true, {}}};
                if (base_models[0]) {
                    modes.push_back({base_models[0], true, false, "/model:view"});
                }
                if (base_models[1]) {
                    modes.push_back({base_models[1], false, false, "/model:world"});
                }
                std::array<std::vector<std::size_t>, 17> equipment;
                if ((base_models[0] || base_models[1]) &&
                    !equipment_indices(records, at, equipment, operation_failure, stop)) {
                    return false;
                }
                for (const auto &mode : modes) {
                    const auto base = mode.base;
                    const bool viewmodel = mode.viewmodel;
                    const std::string base_field =
                        viewmodel ? "WeaponDef+0x08;model:view" : "WeaponDef+0x38;model:world";
                    std::set<std::uint64_t> seen;
                    for (std::size_t i = 0; i < count; ++i) {
                        if ((stop).stop_requested()) {
                            operation_failure = diagnostics::cancellation_failure();
                            return false;
                        }

                        std::optional<std::size_t> bp;
                        if (!records.resolve_asset(*array + i * 8, 163, 488, bp, operation_failure)) {
                            return false;
                        }
                        if (!bp) {
                            continue;
                        }
                        std::uint64_t bpkey;
                        if (!key(records, *bp, 163, bpkey, operation_failure)) {
                            return false;
                        }
                        if (!seen.insert(bpkey).second) {
                            continue;
                        }
                        WeaponAppearance appearance;
                        appearance.selection = std::format("61:{:016x}/163:{:016x}{}", identity, bpkey, mode.suffix);
                        appearance.origin = WeaponAppearanceOrigin::blueprint;
                        appearance.name = names.get(bpkey);
                        appearance.name = appearance.name.value_or(appearance.selection) +
                            localization::Text(viewmodel ? " [VM]" : " [WM]");
                        Selection selection{
                            loaded, models, std::move(appearance), {}, base.has_value(), viewmodel, frozen_models};
                        if (base) {
                            if (!selection.add(*base,
                                    WeaponPartSlot::weapon_right,
                                    std::format("weapon(61):{:016x}.{}", identity, base_field),
                                    0,
                                    operation_failure)) {
                                return false;
                            }
                        }
                        for (const std::size_t slot :
                            {0u, 5u, 10u, 12u, 14u, 13u, 16u, 9u, 8u, 7u, 6u, 11u, 4u, 3u, 2u, 1u, 15u}) {
                            std::optional<std::size_t> part;
                            if (!records.resolve_asset(*bp + 0x28 + slot * 8, 60, 2632, part, operation_failure)) {
                                return false;
                            }
                            std::optional<std::size_t> override_at;
                            if (!records.resolve_asset(
                                    *bp + 0xb0 + slot * 8, 164, 360, override_at, operation_failure)) {
                                return false;
                            }
                            if (part) {
                                if (!attachment(
                                        records, *part, override_at, slot, selection, operation_failure, stop)) {
                                    return false;
                                }
                            }
                        }
                        weapon.blueprints.push_back(selection.finish());
                    }
                    if (base) {
                        WeaponAppearance appearance;
                        qcodex::asset_readers::ff24::native::ByteSpan read_6;
                        if (!records.bytes(at + 0x18, 8, read_6, operation_failure)) {
                            return false;
                        }
                        std::uint64_t read_7;
                        if (!native::u64(std::move(read_6), 0, read_7, operation_failure)) {
                            return false;
                        }
                        appearance.selection =
                            std::format("61:{:016x}/zero:{:016x}{}", identity, read_7 & mask, mode.suffix);
                        appearance.origin = WeaponAppearanceOrigin::native_zero;
                        appearance.name = name;
                        appearance.name = appearance.name.value_or(appearance.selection) +
                            localization::Text(viewmodel ? " [VM]" : " [WM]");
                        Selection selection{loaded, models, std::move(appearance), {}, true, viewmodel, frozen_models};
                        if (!selection.add(*base,
                                WeaponPartSlot::weapon_right,
                                std::format("weapon(61):{:016x}.{};native-zero-configuration", identity, base_field),
                                0,
                                operation_failure)) {
                            return false;
                        }

                        qcodex::asset_readers::ff24::native::ByteSpan header;
                        if (!records.bytes(*base, 232, header, operation_failure)) {
                            return false;
                        }
                        if ((std::uint16_t(header[16]) | (std::uint16_t(header[17]) << 8)) == 0) {
                            selection.value.parts[0].diagnostic = asset::DataDiagnostic{"no_geometry_declared",
                                qcodex::localization::message(
                                    "Native zero configuration declares a reference skeleton without geometry; attachment choices require native configuration inputs")};
                        }
                        weapon.default_variants.push_back(selection.finish());
                        WeaponAppearance equipped;
                        equipped.selection = std::format("61:{:016x}/equipment{}", identity, mode.suffix);
                        equipped.origin = WeaponAppearanceOrigin::default_equipment;
                        equipped.name = name;
                        equipped.name = equipped.name.value_or(equipped.selection) +
                            localization::Text(viewmodel ? " [VM]" : " [WM]");
                        Selection equipment_selection{
                            loaded, models, std::move(equipped), {}, true, viewmodel, frozen_models};
                        if (!equipment_selection.add(*base,
                                WeaponPartSlot::weapon_right,
                                std::format("weapon(61):{:016x}.{};native-equipment-2a39560", identity, base_field),
                                0,
                                operation_failure)) {
                            return false;
                        }
                        for (const std::size_t category :
                            {0u, 5u, 10u, 12u, 14u, 13u, 16u, 9u, 8u, 7u, 6u, 11u, 4u, 3u, 2u, 1u, 15u}) {
                            for (const auto index : equipment[category]) {
                                std::optional<std::size_t> candidates, selected_attachment;
                                if (!records.resolve(
                                        at + 96 + category * 16, (index + 1) * 8, candidates, operation_failure) ||
                                    !candidates ||
                                    !records.resolve_asset(
                                        *candidates + index * 8, 60, 2632, selected_attachment, operation_failure) ||
                                    !selected_attachment) {
                                    if (!candidates || !selected_attachment) {
                                        operation_failure = {
                                            "invalid_content", "FF24 mapped native equipment candidate is missing"};
                                    }
                                    return false;
                                }
                                if (!attachment(records,
                                        *selected_attachment,
                                        {},
                                        category == 16 ? 16 + index : category,
                                        equipment_selection,
                                        operation_failure,
                                        stop,
                                        std::format(";native-equipment-2a39560:Weapon+704[{}]->Weapon+96[{}][{}]",
                                            category,
                                            category,
                                            index))) {
                                    return false;
                                }
                            }
                        }
                        if (mode.preferred) {
                            weapon.default_appearance = equipment_selection.finish();
                        } else {
                            weapon.default_variants.push_back(equipment_selection.finish());
                        }
                    } else {
                        weapon.diagnostics.push_back({"missing_definition",
                            qcodex::localization::message(
                                "message.weapons.weapon_declares_no_displayable_vm_or_wm_base_model")});
                    }
                }
                out.push_back(std::move(weapon));
            }
            operation_output = std::move(out);
            return true;
        }
    } // namespace
    bool weapon_model_order(const WeaponConfigurationDetails &details,
        std::optional<std::size_t> viewhands,
        std::vector<std::size_t> &output,
        diagnostics::Failure &failure) {
        const auto count = details.model_categories.size();
        if (viewhands && *viewhands != count) {
            failure = {"invalid_content", "FF24 viewhands source must follow the selected weapon source parts"};
            return false;
        }
        std::vector<std::size_t> weapons;
        for (std::size_t part = 0; part < count; ++part) {
            weapons.push_back(part);
        }
        std::ranges::stable_sort(weapons, [&](auto a, auto b) {
            return details.model_categories[a] < details.model_categories[b];
        });
        std::vector<std::size_t> result;
        if (viewhands) {
            result.push_back(*viewhands);
        }
        result.insert(result.end(), weapons.begin(), weapons.end());
        output = std::move(result);
        return true;
    }
    bool weapon_configuration(const catalog_detail::LoadedSource &loaded,
        const catalog::ReadSession &view,
        const composition::WeaponSelection &base,
        std::span<const composition::WeaponSlotSelection> selections,
        composition::WeaponAppearance &appearance,
        composition::WeaponOptions &options,
        diagnostics::Failure &failure,
        std::stop_token stop,
        WeaponConfigurationDetails *details) {
        using namespace composition;
        if (!base.validate(failure) || !loaded.receipt.lease || !loaded.receipt.lease->verify(failure)) {
            return false;
        }
        if (!base.root || base.roster_input_sha256 != loaded.receipt.input_sha256) {
            failure = {"weapon_source_changed", "FF24 weapon configuration requires its frozen root and input digest"};
            return false;
        }
        std::size_t root;
        if (!loaded.header(*base.root, root, failure)) {
            return false;
        }
        const auto &records = loaded.records;
        std::uint64_t weapon_key;
        if (!key(records, root, 61, weapon_key, failure)) {
            return false;
        }
        const auto prefix = std::format("61:{:016x}/", weapon_key);
        std::string_view selection_identity = base.blueprint_identity;
        std::optional<bool> requested_viewmodel;
        if (selection_identity.ends_with("/model:view")) {
            requested_viewmodel = true;
            selection_identity.remove_suffix(std::string_view("/model:view").size());
        } else if (selection_identity.ends_with("/model:world")) {
            requested_viewmodel = false;
            selection_identity.remove_suffix(std::string_view("/model:world").size());
        }
        if (!selection_identity.starts_with(prefix)) {
            failure = {"weapon_relation_mismatch", "FF24 selection does not belong to the frozen weapon root"};
            return false;
        }
        std::optional<std::size_t> blueprint;
        const bool native_equipment = selection_identity == prefix + "equipment";
        if (selection_identity.starts_with(prefix + "163:")) {
            native::ByteSpan count_bytes;
            std::uint32_t blueprint_count;
            std::optional<std::size_t> blueprint_array;
            if (!records.bytes(root + 976, 4, count_bytes, failure) ||
                !native::u32(count_bytes, 0, blueprint_count, failure) ||
                !records.resolve(root + 984, std::size_t(blueprint_count) * 8, blueprint_array, failure)) {
                return false;
            }
            if (blueprint_count > 10000) {
                failure = {"resource_limit", "FF24 weapon blueprint table exceeds 10000 entries"};
                return false;
            }
            if (blueprint_count && !blueprint_array) {
                failure = {"invalid_content", "FF24 weapon blueprint table is missing"};
                return false;
            }
            for (std::size_t index = 0; index < blueprint_count; ++index) {
                std::optional<std::size_t> candidate;
                if (!records.resolve_asset(*blueprint_array + index * 8, 163, 488, candidate, failure)) {
                    return false;
                }
                if (!candidate) {
                    continue;
                }
                std::uint64_t candidate_key;
                if (!key(records, *candidate, 163, candidate_key, failure)) {
                    return false;
                }
                if (selection_identity == prefix + std::format("163:{:016x}", candidate_key)) {
                    if (blueprint && *blueprint != *candidate) {
                        failure = {"weapon_relation_ambiguous",
                            "FF24 weapon has multiple different records for the selected blueprint"};
                        return false;
                    }
                    blueprint = candidate;
                }
            }
            if (!blueprint) {
                failure = {"weapon_relation_mismatch", "FF24 blueprint is absent from the weapon-owned table"};
                return false;
            }
        } else if (!native_equipment) {
            native::ByteSpan raw_default;
            std::uint64_t default_key;
            if (!records.bytes(root + 24, 8, raw_default, failure) ||
                !native::u64(raw_default, 0, default_key, failure)) {
                return false;
            }
            if (selection_identity != prefix + std::format("zero:{:016x}", default_key & mask)) {
                failure = {"weapon_relation_mismatch", "FF24 native zero configuration identity changed"};
                return false;
            }
        }
        std::optional<std::size_t> definition, base_model;
        if (!records.resolve(root + 32, 16472, definition, failure) || !definition) {
            if (!definition) {
                failure = {"missing_definition", "FF24 weapon has no native WeaponDef"};
            }
            return false;
        }
        bool viewmodel = requested_viewmodel.value_or(true);
        if (!records.resolve_asset(*definition + (viewmodel ? 8 : 56), 9, 232, base_model, failure)) {
            return false;
        }
        if (!requested_viewmodel && !base_model) {
            viewmodel = false;
            if (!records.resolve_asset(*definition + 56, 9, 232, base_model, failure)) {
                return false;
            }
        }
        if (!base_model) {
            failure = {"missing_definition",
                requested_viewmodel ? (viewmodel ? "FF24 selected view-model mode has no WeaponDef+8 model"
                                                 : "FF24 selected world-model mode has no WeaponDef+56 model")
                                    : "FF24 weapon has no declared VM or WM base model"};
            return false;
        }
        Models models;
        if (!Models::open(view, models, failure, stop, true)) {
            return false;
        }
        std::vector<asset::AssetRef> frozen_models;
        for (std::size_t part = 0; part < base.model_asset_ids.size(); ++part) {
            catalog::CatalogEntry entry;
            if (!view.asset(base.model_asset_ids[part], entry, failure)) {
                return false;
            }
            if (!base.model_references.empty() && base.model_references[part] != entry.ref) {
                failure = {"source_changed", "Frozen weapon component reference differs from the catalog"};
                return false;
            }
            catalog_detail::Occurrence model;
            if (!catalog_detail::occurrence(entry.ref, model, failure)) {
                return false;
            }
            if (model.kind != 9 || model.key >> 63) {
                failure = {"invalid_model_selection", "Frozen weapon component must be a real typed9 model occurrence"};
                return false;
            }
            frozen_models.push_back(std::move(entry.ref));
        }
        WeaponAppearance result;
        result.selection = base.blueprint_identity;
        result.origin = blueprint ? WeaponAppearanceOrigin::blueprint
            : native_equipment    ? WeaponAppearanceOrigin::default_equipment
                                  : WeaponAppearanceOrigin::native_zero;
        result.name = base.display_name;
        Selection selected{loaded, models, std::move(result), {}, true, viewmodel, frozen_models};
        if (!selected.add(*base_model,
                WeaponPartSlot::weapon_right,
                std::format("weapon(61):{:016x}.WeaponDef+0x{:02x};model:{};{}",
                    weapon_key,
                    viewmodel ? 8 : 56,
                    viewmodel ? "view" : "world",
                    blueprint              ? "native-blueprint"
                        : native_equipment ? "native-equipment-2a39560"
                                           : "native-zero-configuration"),
                0,
                failure)) {
            return false;
        }
        std::array<std::optional<std::size_t>, 17> initial{}, overrides{};
        std::array<std::vector<std::size_t>, 17> equipment;
        if (native_equipment && !equipment_indices(records, root, equipment, failure, stop)) {
            return false;
        }
        if (blueprint) {
            for (std::size_t category = 0; category < 17; ++category) {
                if (!records.resolve_asset(*blueprint + 40 + category * 8, 60, 2632, initial[category], failure) ||
                    !records.resolve_asset(*blueprint + 176 + category * 8, 164, 360, overrides[category], failure)) {
                    return false;
                }
            }
        }
        std::map<std::size_t, std::size_t> edits;
        for (const auto &item : selections) {
            std::size_t slot = 0, option = 0;
            const auto parsed_slot = std::from_chars(item.slot.data(), item.slot.data() + item.slot.size(), slot);
            const auto parsed_option =
                std::from_chars(item.option.data(), item.option.data() + item.option.size(), option);
            if (item.slot.empty() || item.option.empty() || parsed_slot.ec != std::errc{} ||
                parsed_slot.ptr != item.slot.data() + item.slot.size() || parsed_option.ec != std::errc{} ||
                parsed_option.ptr != item.option.data() + item.option.size() || slot > 31 ||
                !edits.emplace(slot, option).second) {
                failure = {"invalid_selection",
                    "FF24 attachment choices require unique numeric slots 0..31 and numeric option codes"};
                return false;
            }
        }
        std::vector<std::optional<std::size_t>> categories(selected.value.parts.size());
        WeaponOptions available;
        available.identity = loaded.receipt.identity;
        available.lease = loaded.receipt.lease;
        std::array<std::string, 2> binding{loaded.receipt.input_sha256, base.blueprint_identity};
        std::string binding_json;
        if (const auto error = glz::write<qcodex::serialization::JsonWriteOptions{}>(binding, binding_json)) {
            failure = {"invalid_content", glz::format_error(error, binding_json)};
            return false;
        }
        available.source = {"native",
            "ff24.weapon-configuration",
            1,
            std::vector<std::uint8_t>(binding_json.begin(), binding_json.end())};
        // 0640d070 的实际类别顺序；类别16由descriptor位掩码逐最低置位展开。
        constexpr std::array<std::size_t, 17> order{0, 5, 10, 12, 14, 13, 16, 9, 8, 7, 6, 11, 4, 3, 2, 1, 15};
        for (const auto category : order) {
            if (stop.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            native::ByteSpan count_bytes;
            std::uint32_t count;
            std::optional<std::size_t> array;
            if (!records.bytes(root + 88 + category * 16, 4, count_bytes, failure) ||
                !native::u32(count_bytes, 0, count, failure)) {
                return false;
            }
            if (count > 65536) {
                failure = {"resource_limit", "FF24 attachment candidate table exceeds 65536 entries"};
                return false;
            }
            if (!records.resolve(root + 96 + category * 16, std::size_t(count) * 8, array, failure)) {
                return false;
            }
            if (count && !array) {
                failure = {"invalid_content", "FF24 attachment candidate array is missing"};
                return false;
            }
            const auto limit = category == 13 ? 2047u : category == 16 ? 16u : 255u;
            const auto length = std::min<std::size_t>(count, limit);
            std::vector<std::optional<std::size_t>> candidates(length);
            std::optional<std::size_t> initial_index;
            std::uint64_t initial_key = 0;
            if (initial[category] && !key(records, *initial[category], 60, initial_key, failure)) {
                return false;
            }
            for (std::size_t index = 0; index < length; ++index) {
                if (!records.resolve_asset(*array + index * 8, 60, 2632, candidates[index], failure)) {
                    return false;
                }
                if (candidates[index] && initial[category]) {
                    std::uint64_t candidate_key;
                    if (!key(records, *candidates[index], 60, candidate_key, failure)) {
                        return false;
                    }
                    if (candidate_key == initial_key) {
                        if (initial_index) {
                            failure = {"weapon_relation_ambiguous",
                                "FF24 blueprint attachment has multiple candidate indices"};
                            return false;
                        }
                        initial_index = index;
                    }
                }
            }
            if (native_equipment && category < 16 && !equipment[category].empty()) {
                initial_index = equipment[category].back();
                if (*initial_index >= length || !candidates[*initial_index]) {
                    failure = {"invalid_content", "FF24 mapped native equipment candidate is unavailable"};
                    return false;
                }
                initial[category] = candidates[*initial_index];
            }
            const auto make_option = [&](std::size_t index, std::string id, WeaponOption &option) -> bool {
                option.id = std::move(id);
                option.label = std::format("attachment[{}]", index);
                if (!candidates[index]) {
                    option.unavailable = "Native candidate slot is NULL";
                    return true;
                }
                std::optional<std::string> name;
                if (!direct_name(records, *candidates[index] + 8, name, failure)) {
                    return false;
                }
                if (name) {
                    option.label = *name;
                }
                WeaponAppearance option_appearance;
                Selection probe{loaded, models, std::move(option_appearance), {}, true, viewmodel, frozen_models};
                diagnostics::Failure option_failure;
                if (!attachment(records, *candidates[index], {}, category, probe, option_failure, stop)) {
                    if (option_failure.kind == diagnostics::FailureKind::cancelled ||
                        option_failure.code == "source_changed") {
                        failure = std::move(option_failure);
                        return false;
                    }
                    option.unavailable = option_failure.message;
                    return true;
                }
                for (const auto &part : probe.value.parts) {
                    if (part.asset_id) {
                        option.model_asset_ids.push_back(*part.asset_id);
                    } else if (part.diagnostic) {
                        option.unavailable = part.diagnostic->message;
                    }
                }
                return true;
            };
            const auto append = [&](std::optional<std::size_t> target,
                                    std::optional<std::size_t> override_at,
                                    std::size_t slot) -> bool {
                if (target && !attachment(records, *target, override_at, slot, selected, failure, stop)) {
                    return false;
                }
                while (categories.size() < selected.value.parts.size()) {
                    categories.push_back(category);
                }
                return true;
            };
            if (category == 16) {
                if (initial[category] && !initial_index && std::ranges::any_of(edits, [](const auto &edit) {
                    return edit.first >= 16;
                })) {
                    failure = {"weapon_relation_mismatch",
                        "FF24 blueprint category16 attachment has no native bit index; explicit bit edits cannot preserve that selection"};
                    return false;
                }
                if (initial[category] && !initial_index) {
                    if (!append(initial[category], overrides[category], 16)) {
                        return false;
                    }
                }
                for (std::size_t index = 0; index < length; ++index) {
                    const auto slot = 16 + index;
                    WeaponSlot item;
                    item.id = std::to_string(slot);
                    item.label = std::format("category16.bit{}", index);
                    item.selected = initial_index == index ||
                            (native_equipment && std::ranges::find(equipment[16], index) != equipment[16].end())
                        ? "1"
                        : "0";
                    if (const auto edit = edits.find(slot); edit != edits.end()) {
                        if (edit->second > 1) {
                            failure = {"invalid_selection", "FF24 category16 bit options are 0 or 1"};
                            return false;
                        }
                        item.selected = std::to_string(edit->second);
                        edits.erase(edit);
                    }
                    item.options.push_back({"0", "Clear native attachment bit", {}, {}});
                    WeaponOption candidate;
                    if (!make_option(index, "1", candidate)) {
                        return false;
                    }
                    if (item.selected == "1") {
                        if (candidate.unavailable) {
                            failure = {"weapon_preview_unresolved", *candidate.unavailable};
                            return false;
                        }
                        if (!append(
                                candidates[index], initial_index == index ? overrides[category] : std::nullopt, slot)) {
                            return false;
                        }
                    }
                    item.options.push_back(std::move(candidate));
                    available.attachment_slots.push_back(std::move(item));
                }
                continue;
            }
            WeaponSlot item;
            item.id = std::to_string(category);
            item.label = std::format("category{}", category);
            item.selected = std::to_string(initial_index ? *initial_index + 1 : 0);
            if (initial[category] && !initial_index) {
                item.unavailable = "The native blueprint attachment is not in this candidate array";
            }
            std::optional<std::size_t> chosen = initial[category], chosen_override = overrides[category];
            if (const auto edit = edits.find(category); edit != edits.end()) {
                if (edit->second > length) {
                    failure = {"invalid_selection",
                        "FF24 attachment index is outside the native candidate array or packed field"};
                    return false;
                }
                chosen = edit->second ? candidates[edit->second - 1] : std::nullopt;
                if (edit->second && !chosen) {
                    failure = {"missing_definition", "FF24 explicitly selected attachment candidate is NULL"};
                    return false;
                }
                if (!initial_index || edit->second != *initial_index + 1) {
                    chosen_override.reset();
                }
                item.selected = std::to_string(edit->second);
                item.unavailable.reset();
                edits.erase(edit);
            }
            item.options.push_back({"0", "No native attachment choice", {}, {}});
            for (std::size_t index = 0; index < length; ++index) {
                WeaponOption candidate;
                if (!make_option(index, std::to_string(index + 1), candidate)) {
                    return false;
                }
                item.options.push_back(std::move(candidate));
            }
            if (!append(chosen, chosen_override, category)) {
                return false;
            }
            available.attachment_slots.push_back(std::move(item));
        }
        if (!edits.empty()) {
            failure = {"invalid_selection", "FF24 attachment bit does not exist in the native candidate array"};
            return false;
        }
        auto prepared = selected.finish();
        if (prepared.preview) {
            prepared.preview->root = base.root;
            prepared.preview->roster_input_sha256 = loaded.receipt.input_sha256;
            for (const auto &part : prepared.parts) {
                prepared.preview->model_references.push_back(*part.asset);
            }
        }
        if (!loaded.receipt.lease->verify(failure)) {
            return false;
        }
        appearance = std::move(prepared);
        options = std::move(available);
        if (details) {
            *details = {viewmodel, std::move(categories)};
        }
        return true;
    }
    bool weapons(const std::shared_ptr<cache::ICache> &cpu_cache,
        const source::SourceContext &installation,
        const catalog::ReadSession &view,
        composition::Weapons &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop,
        const composition::RosterProgressSink &progress,
        const asset::AssetRef *selected,
        const PreparedSource *prepared,
        std::span<const asset::AssetRef> frozen_models) {
        for (const auto &ref : frozen_models) {
            catalog::CatalogEntry entry;
            catalog_detail::Occurrence model;
            if (!view.asset(ref.asset_id, entry, operation_failure) ||
                !catalog_detail::occurrence(ref, model, operation_failure)) {
                return false;
            }
            if (entry.ref != ref) {
                operation_failure = {"source_changed", "Frozen weapon model source differs from the current catalog"};
                return false;
            }
            if (model.kind != 9 || model.key >> 63) {
                operation_failure = {"invalid_model_selection",
                    "FF24 weapon model source choices require frozen real typed9 definitions"};
                return false;
            }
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
            if (!entries(view, 61, found, operation_failure, stop)) {
                return false;
            }
            rows = std::move(found);
        }
        if (selected && rows.front().ref != *selected) {
            operation_failure = diagnostics::Failure{"source_changed",
                qcodex::localization::message("message.weapon-service.weapon_root_asset_reference_changed")};
            return false;
        }
        std::map<std::string, catalog::CatalogEntry> by_source;
        for (const auto &row : rows) {
            if (row.ref.native_key) {
                by_source.try_emplace(row.ref.source_id, row);
            }
        }
        std::vector<catalog::CatalogEntry> anchors;
        for (const auto &[id, row] : by_source) {
            anchors.push_back(row);
        }
        std::ranges::sort(anchors, {}, [](const auto &row) {
            return row.ref.source_id;
        });
        composition::Weapons out;
        out.identity = installation.identity;
        qcodex::asset_readers::ff24::roster::Models local_models;
        if (!prepared && !Models::open(view, local_models, operation_failure, stop, selected != nullptr)) {
            return false;
        }
        const auto &models = prepared ? prepared->models : local_models;
        qcodex::compression::Oodle decoder;
        if (!compression::Oodle::open(decoder, operation_failure, stop)) {
            return false;
        }
        std::vector<std::array<std::string, 2>> inputs;
        std::map<std::string, composition::Weapon> merged;
        roster_names::Cache language_cache;
        std::set<std::filesystem::path> name_sources;
        for (std::size_t i = 0; i < anchors.size(); ++i) {
            if ((stop).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }

            catalog::CatalogEntry read_1;
            if (!view.asset(anchors[i].ref.asset_id, read_1, operation_failure)) {
                return false;
            }
            const auto anchor = std::move(read_1).ref;
            if (progress) {
                progress({"weapons.read",
                    qcodex::localization::message("message.weapons.read_weapon_source", {anchors[i].source_name}),
                    i,
                    anchors.size()});
            }
            std::shared_ptr<const qcodex::asset_readers::ff24::catalog_detail::LoadedSource> loaded;
            if (!prepared &&
                !catalog_detail::load_records(
                    cpu_cache, installation, anchor, decoder, loaded, operation_failure, stop)) {
                return false;
            }
            const auto &source = prepared ? *prepared->records : *loaded;
            if (!source.receipt.lease || !source.receipt.lease->verify(operation_failure)) {
                return false;
            }
            inputs.push_back({anchor.source_id, source.receipt.input_sha256});

            std::vector<Weapon> decoded_weapons;
            if (!decode(source,
                    rows,
                    models,
                    prepared ? &prepared->names : nullptr,
                    decoded_weapons,
                    operation_failure,
                    stop,
                    frozen_models)) {
                return false;
            }
            std::vector<std::uint64_t> display_keys;
            for (const auto &weapon : decoded_weapons) {
                std::uint64_t display_key;
                if (!localization_key(source, weapon.asset, display_key, operation_failure)) {
                    return false;
                }
                display_keys.push_back(display_key);
            }
            roster_names::Tables labels;
            if (!roster_names::read(cpu_cache,
                    installation,
                    anchor,
                    view,
                    display_keys,
                    labels,
                    operation_failure,
                    stop,
                    language_cache)) {
                return false;
            }
            for (const auto &receipt : labels.sources) {
                if (name_sources.insert(receipt.path).second) {
                    out.sources.push_back(receipt);
                }
            }
            out.name_lookups.insert(out.name_lookups.end(), labels.lookups.begin(), labels.lookups.end());
            std::size_t name_index = 0;
            for (auto &weapon : std::move(decoded_weapons)) {
                weapon.names = labels.lookup(display_keys[name_index++], weapon.display_name.value_or(weapon.family));
                weapon.display_name = weapon.names.internal_name;
                const auto bind_input = [&](WeaponAppearance &appearance) {
                    if (appearance.preview) {
                        appearance.preview->roster_input_sha256 = source.receipt.input_sha256;
                        appearance.preview->root = weapon.asset;
                    }
                };
                if (weapon.default_appearance) {
                    bind_input(*weapon.default_appearance);
                }
                for (auto &appearance : weapon.default_variants) {
                    bind_input(appearance);
                }
                for (auto &appearance : weapon.blueprints) {
                    bind_input(appearance);
                }
                merged.emplace(weapon.asset.asset_id, std::move(weapon));
            }

            out.sources.push_back(source.receipt);
        }
        std::string bytes;
        if (const auto error = glz::write<qcodex::serialization::JsonWriteOptions{}>(inputs, bytes)) {
            operation_failure = {"invalid_content", glz::format_error(error, bytes)};
            return false;
        }
        crypto::Sha256 read_3;
        if (!crypto::Sha256::open(read_3, operation_failure)) {
            return false;
        }
        crypto::Sha256 digest = std::move(read_3);
        if (!digest.append(std::as_bytes(std::span(bytes)), operation_failure, stop)) {
            return false;
        }

        std::string read_4;
        if (!digest.finish(read_4, operation_failure, stop)) {
            return false;
        }
        out.input_sha256 = std::move(read_4);
        for (auto &[asset_id, weapon] : merged) {
            const auto update = [&](auto &appearance, diagnostics::Failure &operation_failure) -> bool {
                if (appearance.preview) {
                    for (const auto &id : appearance.preview->model_asset_ids) {
                        catalog::CatalogEntry read_1;
                        if (!view.asset(id, read_1, operation_failure)) {
                            return false;
                        }
                        appearance.preview->model_references.push_back(std::move(read_1).ref);
                    }
                }
                return true;
            };
            if (weapon.default_appearance) {
                if (!update(*weapon.default_appearance, operation_failure)) {
                    return false;
                }
            }
            for (auto &variant : weapon.default_variants) {
                if (!update(variant, operation_failure)) {
                    return false;
                }
            }
            for (auto &bp : weapon.blueprints) {
                if (!update(bp, operation_failure)) {
                    return false;
                }
            }
            out.weapons.push_back(std::move(weapon));
        }
        if (!out.verify(operation_failure)) {
            return false;
        }

        if (progress) {
            progress({"weapons.complete",
                qcodex::localization::message("message.weapons.weapon_data_read_complete"),
                anchors.size(),
                anchors.size()});
        }
        operation_output = std::move(out);
        return true;
    }
} // namespace qcodex::asset_readers::ff24::roster
