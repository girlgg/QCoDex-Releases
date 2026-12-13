#include <qcodex/cache/contracts.hpp>
#include <qcodex/localization/message.hpp>
// Use declared blueprint ownership, VM/WM preference and ordinal-zero attachment configuration.
#include "roster.hpp"
#include "../native/model_record.hpp"
#include "../native/serialization/structured_layouts.hpp"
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

        struct WeaponModelSlot {
            std::size_t offset;
            std::uint32_t kind;
        };

        /** @brief 取得当前 WeaponDef 声明中指定视角的基础模型槽。 */
        WeaponModelSlot weapon_model_slot(const native::serialization::StructuredRecord &definition, bool viewmodel) {
            const auto &models = *definition.child("base_models");
            const auto &slot = *models.element->child("asset");
            const auto index = definition.constants.find(viewmodel ? "view_model_index" : "world_model_index")->second;
            return {models.offset + index * models.stride + slot.offset, slot.kind};
        }

        /** @brief 解析武器蓝图内嵌数组中该装备槽的真实 typed 引用。 */
        bool blueprint_part(const Memory &records,
            std::size_t blueprint,
            std::string_view name,
            std::size_t index,
            std::optional<std::size_t> &output,
            diagnostics::Failure &failure) {
            const auto &array = *records.root_layout(163).structured->child(name);
            if (index >= *array.fixed_count) {
                output.reset();
                return true;
            }
            const auto &slot = array.element->fields.front();
            return records.resolve_asset(blueprint + array.offset + index * array.stride + slot.offset,
                slot.kind,
                records.root_layout(slot.kind).size,
                output,
                failure);
        }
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
            const auto &layout = *records.root_layout(61).structured;
            const auto &candidate_groups = *layout.child("candidate_groups");
            const auto &equipment_groups = *layout.child("equipment_groups");
            const auto &candidate_field = *candidate_groups.element->child("attachments");
            const auto &equipment_field = *equipment_groups.element->child("attachments");
            const auto &slot = *candidate_field.element->child("asset");
            const auto &attachment_type = records.root_layout(slot.kind);
            std::array<std::vector<std::size_t>, 17> result;
            for (std::size_t category = 0; category < result.size(); ++category) {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                native::ByteSpan candidate_bytes, equipment_bytes;
                std::uint32_t candidate_count, equipment_count;
                const auto candidate_group = root + candidate_groups.offset + category * candidate_groups.stride;
                const auto equipment_group = root + equipment_groups.offset + category * equipment_groups.stride;
                if (!records.bytes(candidate_group + candidate_field.count_offset,
                        candidate_field.count_width,
                        candidate_bytes,
                        failure) ||
                    !native::u32(candidate_bytes, 0, candidate_count, failure) ||
                    !records.bytes(equipment_group + equipment_field.count_offset,
                        equipment_field.count_width,
                        equipment_bytes,
                        failure) ||
                    !native::u32(equipment_bytes, 0, equipment_count, failure)) {
                    return false;
                }
                if (candidate_count > 65536 || equipment_count > 65536) {
                    failure = {"resource_limit", "FF24 native equipment group exceeds 65536 entries"};
                    return false;
                }
                std::optional<std::size_t> candidates, equipment;
                if (!records.resolve(candidate_group + candidate_field.offset,
                        std::size_t(candidate_count) * candidate_field.stride,
                        candidates,
                        failure) ||
                    !records.resolve(equipment_group + equipment_field.offset,
                        std::size_t(equipment_count) * equipment_field.stride,
                        equipment,
                        failure)) {
                    return false;
                }
                if (!candidates || !equipment) {
                    continue;
                }
                // 原消费者以u16循环计数；普通类别重复匹配时后写覆盖，类别16累积bit。
                for (std::size_t index = 0; index < std::uint16_t(equipment_count); ++index) {
                    std::optional<std::size_t> declared;
                    if (!records.resolve_asset(*equipment + index * equipment_field.stride + slot.offset,
                            slot.kind,
                            attachment_type.size,
                            declared,
                            failure)) {
                        return false;
                    }
                    if (!declared) {
                        continue;
                    }
                    for (std::size_t candidate_index = 0; candidate_index < std::uint16_t(candidate_count);
                        ++candidate_index) {
                        std::optional<std::size_t> candidate;
                        if (!records.resolve_asset(*candidates + candidate_index * candidate_field.stride + slot.offset,
                                slot.kind,
                                attachment_type.size,
                                candidate,
                                failure)) {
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
            const auto &type = records.root_layout(60);
            const auto &layout = *type.structured;
            const auto &table = *layout.child("blueprints");
            const auto &blueprint_slot = *table.element->child("asset");
            const auto &world_models = *layout.child("world_models");
            const auto &view_models = *layout.child("view_models");
            const auto mount_offset = layout.layout.at("mount_name");
            const auto runtime_mode = layout.layout.at("runtime_mode_selector");
            std::uint64_t owner;
            if (!key(records, at, 60, owner, operation_failure)) {
                return false;
            }
            qcodex::asset_readers::ff24::native::ByteSpan header;
            if (!records.bytes(at, layout.layout.size, header, operation_failure)) {
                return false;
            }
            std::uint32_t count;
            if (!native::u32(header, world_models.count_offset, count, operation_failure)) {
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
                if (!native::u32(header, mount_offset, mount, operation_failure) ||
                    !direct_name(records, at + *type.name_offset, name, operation_failure)) {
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
            if (override_at && header[layout.layout.at("blueprint_selector")]) {
                const auto &blueprint_layout = *records.root_layout(blueprint_slot.kind).structured;
                const auto &view = *blueprint_layout.child("view_model");
                const auto &world = *blueprint_layout.child("world_model");
                const auto model_size = records.root_layout(view.kind).size;
                std::uint32_t variants;
                if (!native::u32(header, table.count_offset, variants, operation_failure)) {
                    return false;
                }
                if (variants > 10000) {
                    operation_failure = diagnostics::Failure{"resource_limit",
                        qcodex::localization::message("message.weapons.attachment_blueprint_count_limit_exceeded")};
                    return false;
                }
                std::optional<std::size_t> array;
                if (!records.resolve(
                        at + table.offset, std::size_t(variants) * table.stride, array, operation_failure)) {
                    return false;
                }
                std::uint64_t blueprint_key;
                if (!key(records, *override_at, blueprint_slot.kind, blueprint_key, operation_failure)) {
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
                        if (!records.resolve_asset(*array + i * table.stride + blueprint_slot.offset,
                                blueprint_slot.kind,
                                blueprint_layout.layout.size,
                                item,
                                operation_failure)) {
                            return false;
                        }
                        bool condition_read_2 = static_cast<bool>(item);
                        if (condition_read_2) {
                            std::uint64_t read_1;
                            if (!key(records, *item, blueprint_slot.kind, read_1, operation_failure)) {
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
                    if (!records.bytes(*override_at, blueprint_layout.layout.size, blueprint, operation_failure)) {
                        return false;
                    }
                    const auto mode = blueprint_layout.layout.at("runtime_mode_selector");
                    if (blueprint[mode]) {
                        std::optional<std::size_t> view_model, world_model;
                        if (!records.resolve_asset(
                                *override_at + view.offset, view.kind, model_size, view_model, operation_failure) ||
                            !records.resolve_asset(
                                *override_at + world.offset, world.kind, model_size, world_model, operation_failure)) {
                            return false;
                        }
                        if (view_model != world_model) {
                            return unresolved_mode(
                                std::format("attachmentblueprint(164)+0x{:x};native-63f8220:runtime-mode", mode));
                        }
                    }
                }
                const auto &model = selection.viewmodel ? view : world;
                std::optional<std::size_t> read_3;
                if (!records.resolve_asset(
                        *override_at + model.offset, model.kind, model_size, read_3, operation_failure)) {
                    return false;
                }
                selected = std::move(read_3);
                field = std::format("attachmentblueprint(164)+0x{:x}", model.offset);
            } else if (count) {
                const auto &models = selection.viewmodel ? view_models : world_models;
                const auto &model_slot = *models.element->child("asset");
                std::optional<std::size_t> array;
                if (!records.resolve(
                        at + models.offset, std::size_t(count) * models.stride, array, operation_failure)) {
                    return false;
                }
                if (!array) {
                    operation_failure = diagnostics::Failure{"invalid_content",
                        qcodex::localization::message("message.weapons.attachment_model_array_is_empty")};
                    return false;
                }
                std::optional<std::size_t> read_4;
                if (!records.resolve_asset(*array + model_slot.offset,
                        model_slot.kind,
                        records.root_layout(model_slot.kind).size,
                        read_4,
                        operation_failure)) {
                    return false;
                }
                selected = std::move(read_4);
                field = std::format("attachment(60)+0x{:x}[0]", models.offset);
                if (selection.viewmodel && header[runtime_mode]) {
                    const auto &world_slot = *world_models.element->child("asset");
                    std::optional<std::size_t> world_array, world_model;
                    if (!records.resolve(at + world_models.offset,
                            std::size_t(count) * world_models.stride,
                            world_array,
                            operation_failure) ||
                        (world_array &&
                            !records.resolve_asset(*world_array + world_slot.offset,
                                world_slot.kind,
                                records.root_layout(world_slot.kind).size,
                                world_model,
                                operation_failure))) {
                        return false;
                    }
                    if (selected != world_model) {
                        return unresolved_mode(
                            std::format("attachment(60)+0x{:x};native-63f8220:runtime-mode", runtime_mode));
                    }
                }
            }
            if (selected) {
                std::uint32_t read_5;
                if (!native::u32(header, mount_offset, read_5, operation_failure)) {
                    return false;
                }
                if (!selection.add(*selected,
                        WeaponPartSlot::attachment,
                        std::format("{},owner={:016x},slot={},mount=+0x{:x}{}",
                            field,
                            owner,
                            slot,
                            mount_offset,
                            choice_source),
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
            const auto &type = records.root_layout(61);
            const auto &layout = *type.structured;
            const auto &definition_field = *layout.child("definition");
            const auto &variants = *layout.child("variants");
            const auto &blueprints = *variants.element->child("blueprints");
            const auto &blueprint_slot = *blueprints.element->child("blueprint");
            const auto &candidates = *layout.child("candidate_groups");
            const auto &candidate_table = *candidates.element->child("attachments");
            const auto &candidate_slot = *candidate_table.element->child("asset");
            const std::array bases{weapon_model_slot(*definition_field.element, true),
                weapon_model_slot(*definition_field.element, false)};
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
                if (!records.bytes(at + *type.key_offset, 8, read_1, operation_failure)) {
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
                if (!direct_name(records, at + *type.name_offset, name, operation_failure)) {
                    return false;
                }
                std::optional<std::size_t> definition;
                if (!records.resolve(at + definition_field.offset,
                        definition_field.element->layout.size,
                        definition,
                        operation_failure)) {
                    return false;
                }
                std::array<std::optional<std::size_t>, 2> base_models;
                if (definition) {
                    for (std::size_t index = 0; index < bases.size(); ++index) {
                        const auto &slot = bases[index];
                        if (!records.resolve_asset(*definition + slot.offset,
                                slot.kind,
                                records.root_layout(slot.kind).size,
                                base_models[index],
                                operation_failure)) {
                            return false;
                        }
                    }
                }
                Weapon weapon;
                weapon.asset = row.ref;
                weapon.family = std::format("{:016x}", identity);
                weapon.display_name = name;
                qcodex::asset_readers::ff24::native::ByteSpan read_5;
                if (!records.bytes(at + variants.offset + blueprints.count_offset,
                        blueprints.count_width,
                        read_5,
                        operation_failure)) {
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
                if (!records.resolve(at + variants.offset + blueprints.offset,
                        std::size_t(count) * blueprints.stride,
                        array,
                        operation_failure)) {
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
                    const auto base_field = std::format(
                        "WeaponDef+0x{:02x};model:{}", bases[viewmodel ? 0 : 1].offset, viewmodel ? "view" : "world");
                    std::set<std::uint64_t> seen;
                    for (std::size_t i = 0; i < count; ++i) {
                        if ((stop).stop_requested()) {
                            operation_failure = diagnostics::cancellation_failure();
                            return false;
                        }

                        std::optional<std::size_t> bp;
                        if (!records.resolve_asset(*array + i * blueprints.stride + blueprint_slot.offset,
                                blueprint_slot.kind,
                                records.root_layout(blueprint_slot.kind).size,
                                bp,
                                operation_failure)) {
                            return false;
                        }
                        if (!bp) {
                            continue;
                        }
                        std::uint64_t bpkey;
                        if (!key(records, *bp, blueprint_slot.kind, bpkey, operation_failure)) {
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
                            if (!blueprint_part(records, *bp, "attachments", slot, part, operation_failure)) {
                                return false;
                            }
                            std::optional<std::size_t> override_at;
                            if (!blueprint_part(
                                    records, *bp, "attachment_blueprints", slot, override_at, operation_failure)) {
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
                        if (!records.bytes(
                                at + layout.layout.at("zero_configuration_key"), 8, read_6, operation_failure)) {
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
                        const auto &model = records.model_layouts().model;
                        if (!records.bytes(*base, model.size, header, operation_failure)) {
                            return false;
                        }
                        const auto surface_count = model.at("material_surface_count");
                        if ((std::uint16_t(header[surface_count]) | (std::uint16_t(header[surface_count + 1]) << 8)) ==
                            0) {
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
                                const auto group = at + candidates.offset + category * candidates.stride;
                                std::optional<std::size_t> attachments, selected_attachment;
                                if (!records.resolve(group + candidate_table.offset,
                                        (index + 1) * candidate_table.stride,
                                        attachments,
                                        operation_failure) ||
                                    !attachments ||
                                    !records.resolve_asset(
                                        *attachments + index * candidate_table.stride + candidate_slot.offset,
                                        candidate_slot.kind,
                                        records.root_layout(candidate_slot.kind).size,
                                        selected_attachment,
                                        operation_failure) ||
                                    !selected_attachment) {
                                    if (!attachments || !selected_attachment) {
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
        const auto &layout = *records.root_layout(61).structured;
        const auto &definition_field = *layout.child("definition");
        const auto &variants = *layout.child("variants");
        const auto &blueprints = *variants.element->child("blueprints");
        const auto &blueprint_slot = *blueprints.element->child("blueprint");
        const auto &candidate_groups = *layout.child("candidate_groups");
        const auto &candidate_table = *candidate_groups.element->child("attachments");
        const auto &candidate_slot = *candidate_table.element->child("asset");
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
            if (!records.bytes(
                    root + variants.offset + blueprints.count_offset, blueprints.count_width, count_bytes, failure) ||
                !native::u32(count_bytes, 0, blueprint_count, failure) ||
                !records.resolve(root + variants.offset + blueprints.offset,
                    std::size_t(blueprint_count) * blueprints.stride,
                    blueprint_array,
                    failure)) {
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
                if (!records.resolve_asset(*blueprint_array + index * blueprints.stride + blueprint_slot.offset,
                        blueprint_slot.kind,
                        records.root_layout(blueprint_slot.kind).size,
                        candidate,
                        failure)) {
                    return false;
                }
                if (!candidate) {
                    continue;
                }
                std::uint64_t candidate_key;
                if (!key(records, *candidate, blueprint_slot.kind, candidate_key, failure)) {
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
            if (!records.bytes(root + layout.layout.at("zero_configuration_key"), 8, raw_default, failure) ||
                !native::u64(raw_default, 0, default_key, failure)) {
                return false;
            }
            if (selection_identity != prefix + std::format("zero:{:016x}", default_key & mask)) {
                failure = {"weapon_relation_mismatch", "FF24 native zero configuration identity changed"};
                return false;
            }
        }
        std::optional<std::size_t> definition, base_model;
        if (!records.resolve(
                root + definition_field.offset, definition_field.element->layout.size, definition, failure) ||
            !definition) {
            if (!definition) {
                failure = {"missing_definition", "FF24 weapon has no native WeaponDef"};
            }
            return false;
        }
        bool viewmodel = requested_viewmodel.value_or(true);
        auto model = weapon_model_slot(*definition_field.element, viewmodel);
        if (!records.resolve_asset(
                *definition + model.offset, model.kind, records.root_layout(model.kind).size, base_model, failure)) {
            return false;
        }
        if (!requested_viewmodel && !base_model) {
            viewmodel = false;
            model = weapon_model_slot(*definition_field.element, viewmodel);
            if (!records.resolve_asset(*definition + model.offset,
                    model.kind,
                    records.root_layout(model.kind).size,
                    base_model,
                    failure)) {
                return false;
            }
        }
        if (!base_model) {
            failure = {"missing_definition",
                requested_viewmodel ? std::format("FF24 selected {}-model mode has no WeaponDef+{} model",
                                          viewmodel ? "view" : "world",
                                          model.offset)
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
                    model.offset,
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
                if (!blueprint_part(records, *blueprint, "attachments", category, initial[category], failure) ||
                    !blueprint_part(
                        records, *blueprint, "attachment_blueprints", category, overrides[category], failure)) {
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
            const auto group = root + candidate_groups.offset + category * candidate_groups.stride;
            if (!records.bytes(
                    group + candidate_table.count_offset, candidate_table.count_width, count_bytes, failure) ||
                !native::u32(count_bytes, 0, count, failure)) {
                return false;
            }
            if (count > 65536) {
                failure = {"resource_limit", "FF24 attachment candidate table exceeds 65536 entries"};
                return false;
            }
            if (!records.resolve(
                    group + candidate_table.offset, std::size_t(count) * candidate_table.stride, array, failure)) {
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
                if (!records.resolve_asset(*array + index * candidate_table.stride + candidate_slot.offset,
                        candidate_slot.kind,
                        records.root_layout(candidate_slot.kind).size,
                        candidates[index],
                        failure)) {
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
