#include "model_record.hpp"
#include "fastfile/zone/tables.hpp"
#include <qcodex/crypto/sha256.hpp>
#include <qcodex/serialization/values.hpp>
#include <glaze/json/generic.hpp>
#include <algorithm>
#include <array>
#include <bit>
#include <format>

namespace qcodex::asset_readers::ff25 {
    namespace {
        using Value = glz::generic_sorted_u64;
        using namespace std::string_view_literals;

        constexpr std::array model_children{"name"sv,
            "block_58"sv,
            "scriptable"sv,
            "skeleton"sv,
            "physics"sv,
            "character_collision_bounds"sv,
            "packed_80"sv,
            "materials"sv,
            "lods"sv,
            "array_98"sv,
            "buffer_records"sv,
            "material_rows"sv,
            "material_animation"sv,
            "record_c0"sv,
            "bounds"sv,
            "record_d0"sv};
        constexpr std::array lod_children{"surface_set"sv};
        constexpr std::array surface_set_children{"surfaces"sv, "geometry_buffer"sv, "instance_buffer"sv};
        constexpr std::array surface_children{
            "geometry_buffer"sv, "instance_buffer"sv, "rigid_groups"sv, "subdivision"sv, "rigid_auxiliary"sv};
        constexpr std::array shared_children{"inline_data"sv};
        constexpr std::array subdivision_children{"facePoints"sv, "edgePoints"sv, "vertexPoints"sv, "normals"sv};

        const Value *member(const Value &value, std::string_view name) {
            if (!value.is_object() || !value.contains(name)) {
                return nullptr;
            }
            return &value.at(name);
        }

        template<class Integer> bool integer(const Value &value, std::string_view name, Integer &output) {
            const auto *item = member(value, name);
            return item && serialization::read_integer_value(*item, output);
        }

        bool invalid(std::string_view location, std::string_view problem, diagnostics::Failure &failure) {
            failure = {"invalid_ff25_model_layout", std::format("ff25-model.toml [{}]: {}", location, problem)};
            return false;
        }

        /// @brief 核验骨架的盘面成员、行步长和由原计数字段选出的有序子体。
        bool parse_skeleton(const Value &structures,
            const iw_fastfile::RecordLayoutReader &reader,
            ModelSkeletonLayout &output,
            diagnostics::Failure &failure) {
            using Action = ModelSkeletonLayout::Action;
            using Count = ModelSkeletonLayout::Count;
            const auto *definition = member(structures, "XModelSkeleton");
            const auto *fields = definition ? member(*definition, "fields") : nullptr;
            if (!fields || !fields->is_object() || !integer(*definition, "reader", output.reader) || !output.reader) {
                return invalid("XModelSkeleton", "invalid fields or reader", failure);
            }
            std::vector<std::string_view> children;
            for (const auto &[name, field] : fields->get_object()) {
                if (member(field, "action")) {
                    children.push_back(name);
                }
            }
            if (!reader.record("XModelSkeleton",
                    false,
                    children,
                    {{"ordinary_bone_count", 1},
                        {"root_count", 1},
                        {"count_02", 1},
                        {"count_03", 1},
                        {"indexed_count", 2},
                        {"extra_bone_count", 2},
                        {"identifier_alias_flags", 1}},
                    output.wire,
                    failure) ||
                !reader.record("XModelBaseMatrix",
                    false,
                    {},
                    {{"rotation_0", 4},
                        {"rotation_1", 4},
                        {"rotation_2", 4},
                        {"rotation_3", 4},
                        {"translation_0", 4},
                        {"translation_1", 4},
                        {"translation_2", 4}},
                    output.base_matrix,
                    failure)) {
                return false;
            }
            constexpr std::pair<std::string_view, Count> counts[] = {{"fixed", Count::fixed},
                {"ordinary", Count::ordinary},
                {"total", Count::total},
                {"non_root", Count::non_root},
                {"indexed", Count::indexed},
                {"group_02", Count::group_02},
                {"group_03", Count::group_03}};
            constexpr std::pair<std::string_view, Action> actions[] = {{"array", Action::array},
                {"asset", Action::asset},
                {"components", Action::components},
                {"animation_auxiliary", Action::animation_auxiliary}};
            for (const auto name : children) {
                const auto &field = fields->at(name);
                const auto &action = field.at("action");
                const auto verb = action.is_string()
                    ? std::ranges::find(actions, action.get_string(), &std::pair<std::string_view, Action>::first)
                    : std::end(actions);
                if (verb == std::end(actions)) {
                    return invalid(name, "invalid skeleton child action", failure);
                }
                auto &child = output.children.try_emplace(std::string(name)).first->second;
                child.action = verb->second;
                child.slot = output.wire.at(name);
                child.rva = output.reader;
                if (member(field, "rva") && !integer(field, "rva", child.rva)) {
                    return invalid(name, "invalid skeleton child reader", failure);
                }
                if (child.action == Action::asset) {
                    if (!integer(field, "kind", child.kind) ||
                        std::ranges::find(native::fastfile::zone::native_types,
                            child.kind,
                            &native::fastfile::zone::NativeType::kind) ==
                            std::end(native::fastfile::zone::native_types)) {
                        return invalid(name, "invalid skeleton reference type", failure);
                    }
                    continue;
                }
                const auto *count = member(field, "count_rule");
                const auto *gate = member(field, "gated");
                const auto mode = count && count->is_string()
                    ? std::ranges::find(counts, count->get_string(), &std::pair<std::string_view, Count>::first)
                    : std::end(counts);
                if (mode == std::end(counts) || !gate || !gate->is_boolean() ||
                    (mode->second == Count::fixed &&
                        (!integer(field, "fixed_count", child.fixed_count) || !child.fixed_count))) {
                    return invalid(name, "invalid skeleton array count or presence rule", failure);
                }
                child.count = mode->second;
                child.gated = gate->get_boolean();
                if (child.action == Action::array) {
                    const auto *element = member(field, "element");
                    if (element && element->is_string() && element->get_string() == "XModelBaseMatrix") {
                        child.stride = output.base_matrix.size;
                    } else if (element || !integer(field, "stride", child.stride) || !child.stride ||
                        child.stride > iw_fastfile::RecordLayoutReader::max_size) {
                        return invalid(name, "invalid skeleton row layout", failure);
                    }
                }
            }
            for (const auto [name, minimum] :
                std::initializer_list<std::pair<std::string_view, std::size_t>>{{"parents", 2},
                    {"local_rotations", 8},
                    {"local_translations", 12},
                    {"bone_identifiers", 8},
                    {"base_mat", output.base_matrix.size}}) {
                const auto found = output.children.find(name);
                if (found == output.children.end() || found->second.action != Action::array ||
                    found->second.stride < minimum) {
                    return invalid(name, "missing or incomplete bone row", failure);
                }
            }
            for (const auto step : output.wire.read_order) {
                output.order.push_back(&output.child(children[step]));
            }
            return true;
        }

        /// @brief 装入模型根引用的子体和备选来源布局，供原生遍历与记录投影共用。
        bool parse_model_payloads(const Value &document, ModelLayouts &output, diagnostics::Failure &failure) {
            const auto &structures = document.at("struct");
            const auto &fields = structures.at("XModel").at("fields");
            const auto record = [&](const Value *name) -> const native::FeatureRecord * {
                if (!name || !name->is_string()) {
                    return nullptr;
                }
                const auto found = output.features.records.find(name->get_string());
                return found == output.features.records.end() || found->second.root ? nullptr : &found->second;
            };
            const auto *components = member(structures.at("XModelSkeleton").at("fields"), "components");
            output.model_components = components ? record(member(*components, "element")) : nullptr;
            if (!output.model_components) {
                return invalid("XModelSkeleton.components", "missing model component layout", failure);
            }
            for (const auto name : {"packed_80",
                     "materials",
                     "array_98",
                     "buffer_records",
                     "material_rows",
                     "record_c0",
                     "bounds",
                     "record_d0"}) {
                const auto *declaration = member(fields, name);
                const auto *gate = declaration ? member(*declaration, "gated") : nullptr;
                auto &payload = output.model_payloads.try_emplace(name).first->second;
                if (!declaration || !gate || !gate->is_boolean() || !integer(*declaration, "rva", payload.reader)) {
                    return invalid(name, "missing array gate or reader", failure);
                }
                payload.gated = gate->get_boolean();
                if (const auto *count = member(*declaration, "count")) {
                    const auto field =
                        count->is_string() ? output.model.fields.find(count->get_string()) : output.model.fields.end();
                    if (field == output.model.fields.end() || field->second.padding ||
                        (field->second.width != 1 && field->second.width != 2 && field->second.width != 4) ||
                        member(*declaration, "fixed_count")) {
                        return invalid(name, "invalid model array count source", failure);
                    }
                    payload.count_offset = field->second.offset;
                    payload.count_width = field->second.width;
                } else if (!integer(*declaration, "fixed_count", payload.fixed_count) || !payload.fixed_count) {
                    return invalid(name, "missing model array count", failure);
                }
                if (const auto *element = member(*declaration, "element")) {
                    payload.element = record(element);
                    if (!payload.element || member(*declaration, "stride")) {
                        return invalid(name, "invalid model array element", failure);
                    }
                    payload.stride = payload.element->wire.size;
                } else if (!integer(*declaration, "stride", payload.stride) || !payload.stride ||
                    payload.stride > iw_fastfile::RecordLayoutReader::max_size) {
                    return invalid(name, "missing model array stride", failure);
                }
                if (const auto *alternate = member(*declaration, "alternate")) {
                    const auto *wire_name = member(*alternate, "wire");
                    const auto wire = wire_name && wire_name->is_string()
                        ? native::feature_wire_layout(wire_name->get_string())
                        : std::nullopt;
                    const auto *element = record(member(*alternate, "record"));
                    if (!payload.element || !wire || !element || !payload.fixed_count || payload.count_width) {
                        return invalid(name, "invalid model array alternate layout", failure);
                    }
                    payload.alternate.emplace(*wire, element);
                }
                if (const auto *build = member(*declaration, "build")) {
                    payload.build_element = record(member(*build, "record"));
                    if (!payload.element || !payload.fixed_count || !payload.build_element ||
                        !integer(*build, "changelist", payload.changelist) || !payload.changelist) {
                        return invalid(name, "invalid model child build layout", failure);
                    }
                }
            }
            const auto *materials = output.model_payloads.at("materials").element;
            const auto *slot = materials ? materials->child("material") : nullptr;
            if (!slot || slot->action != native::FeatureAction::asset || slot->kind != 10 ||
                output.model_payloads.at("materials").count_width != 2) {
                return invalid("XModel.materials", "material reference layout differs from its consumers", failure);
            }
            output.material_slot = slot;
            output.model_projection.material_kind = slot->kind;
            output.model_projection.material_offset = slot->offset;
            return true;
        }

        bool read_model_asset(
            const Value &fields, std::string_view name, ModelAssetLayout &asset, diagnostics::Failure &failure) {
            const auto *declaration = member(fields, name);
            if (!declaration || !integer(*declaration, "kind", asset.kind) ||
                !integer(*declaration, "rva", asset.reader) || !asset.reader ||
                std::ranges::none_of(native::fastfile::zone::native_types, [&](const auto &type) {
                return type.kind == asset.kind;
            })) {
                return invalid(name, "invalid model asset reference", failure);
            }
            return true;
        }

        bool read_subdivision_inputs(const Value &record, ModelLayouts &output, diagnostics::Failure &failure) {
            const auto &fields = record.at("fields");
            if (!integer(record, "stream", output.subdivision_stream) || output.subdivision_stream >= 16 ||
                !integer(record, "reader", output.subdivision_reader) ||
                !integer(record, "verified_surface_flags", output.subdivision_surface_flags) ||
                !integer(record, "verified_lod_mask", output.subdivision_lod_mask) || !output.subdivision_lod_mask) {
                return invalid("Subdivision", "invalid stream or verified branch selector", failure);
            }
            for (std::size_t step = 0; step < subdivision_children.size(); ++step) {
                const auto name = subdivision_children[step];
                const auto *declaration = member(fields, name);
                const auto *count = declaration ? member(*declaration, "count") : nullptr;
                const auto source = count && count->is_string() ? output.subdivision.fields.find(count->get_string())
                                                                : output.subdivision.fields.end();
                auto &input = output.subdivision_inputs[step];
                if (source == output.subdivision.fields.end() || source->second.width != 4 || source->second.padding ||
                    !integer(*declaration, "scale", input.scale) || !input.scale ||
                    !integer(*declaration, "unit_bytes", input.unit_bytes) || !input.unit_bytes ||
                    input.unit_bytes > iw_fastfile::RecordLayoutReader::max_size ||
                    !integer(*declaration, "mask", input.mask) || !input.mask) {
                    return invalid(name, "invalid subdivision count or extent", failure);
                }
                input.slot = output.subdivision.at(name);
                input.count_slot = source->second.offset;
            }
            return true;
        }

        bool parse(const Value &document, ModelLayouts &output, diagnostics::Failure &failure) {
            std::uint32_t version = 0;
            const auto *structures = member(document, "struct");
            if (!integer(document, "schema_version", version) || version != 2 || !structures ||
                !integer(document, "shared_buffer_inline_mask", output.shared_buffer_inline_mask) ||
                !output.shared_buffer_inline_mask) {
                return invalid("file", "invalid schema_version, struct table or inline mask", failure);
            }
            const iw_fastfile::RecordLayoutReader layout{*structures, "ff25-model.toml", "invalid_ff25_model_layout"};
            if (!layout.record("XModel",
                    true,
                    model_children,
                    {{"registered_asset_key", 8},
                        {"material_surface_count", 2},
                        {"lod_count", 1},
                        {"buffer_count", 2},
                        {"translation_scale", 4}},
                    output.model,
                    failure) ||
                !parse_skeleton(*structures, layout, output.skeletal, failure) ||
                !layout.record("XModelLod",
                    false,
                    lod_children,
                    {{"distance", 4}, {"surface_count", 2}, {"surface_start", 2}, {"subdivision_flags", 1}},
                    output.lod,
                    failure) ||
                !layout.record("XModelSurfs",
                    true,
                    surface_set_children,
                    {{"registered_asset_key", 8}, {"surface_count", 2}},
                    output.surface_set,
                    failure) ||
                !layout.record("XSurf",
                    false,
                    surface_children,
                    {{"flags", 2},
                        {"vertex_count", 2},
                        {"triangle_count", 2},
                        {"meshlet_count", 2},
                        {"rigid_count", 1},
                        {"subdivision_count", 1},
                        {"index_byte_count", 4},
                        {"expanded_vertex_count", 4},
                        {"expanded_triangle_count", 4},
                        {"expanded_meshlet_count", 4},
                        {"skin_byte_count", 4},
                        {"auxiliary_stream_byte_count", 4},
                        {"position_scale", 4},
                        {"position_offset", 4},
                        {"uv_offset", 4},
                        {"frame_offset", 4},
                        {"remap_offset", 4},
                        {"meshlet_offset", 4},
                        {"index_bits_offset", 4},
                        {"self_visibility_offset", 4},
                        {"vertex_color_offset", 4},
                        {"secondary_attributes_offset", 4},
                        {"secondary_frame_offset", 4},
                        {"normal_transform_0_offset", 4},
                        {"normal_transform_1_offset", 4},
                        {"uv_set_count", 1},
                        {"skin_offset", 4},
                        {"auxiliary_stream_offset", 4},
                        {"skin_group_1_vertices", 2},
                        {"skin_group_2_vertices", 2},
                        {"skin_group_3_vertices", 2},
                        {"skin_group_4_vertices", 2},
                        {"skin_group_5_vertices", 2},
                        {"skin_group_6_vertices", 2},
                        {"skin_group_7_vertices", 2},
                        {"skin_group_8_vertices", 2},
                        {"bounds_center_x", 4},
                        {"bounds_center_y", 4},
                        {"bounds_center_z", 4},
                        {"bounds_half_size_x", 4},
                        {"bounds_half_size_y", 4},
                        {"bounds_half_size_z", 4},
                        {"bone_mask_0", 4},
                        {"bone_mask_1", 4},
                        {"bone_mask_2", 4},
                        {"bone_mask_3", 4},
                        {"bone_mask_4", 4},
                        {"bone_mask_5", 4},
                        {"bone_mask_6", 4},
                        {"bone_mask_7", 4}},
                    output.surface,
                    failure) ||
                !layout.record("XSurfMeshlet",
                    false,
                    {},
                    {{"triangle_range", 4}, {"remap_range", 4}, {"packed_byte_offset", 4}, {"packing_selector", 4}},
                    output.meshlet,
                    failure) ||
                !layout.record("SharedBuffer",
                    false,
                    shared_children,
                    {{"inline_byte_count", 4}, {"flags", 4}, {"buffer_byte_count", 4}, {"geometry_stream_key", 8}},
                    output.shared_buffer,
                    failure) ||
                !layout.record("RigidGroup",
                    false,
                    {},
                    {{"joint", 2},
                        {"reserved", 2},
                        {"vertex_start", 2},
                        {"vertex_count", 2},
                        {"triangle_start", 2},
                        {"triangle_count", 2},
                        {"meshlet_start", 2},
                        {"meshlet_count", 2}},
                    output.rigid_group,
                    failure) ||
                !layout.record("Subdivision",
                    false,
                    subdivision_children,
                    {{"additional_vertex_count", 4},
                        {"base_vertex_count", 4},
                        {"additional_triangle_count", 4},
                        {"base_triangle_count", 4},
                        {"additional_cluster_count", 4},
                        {"base_cluster_count", 4},
                        {"face_count", 4},
                        {"quad_count", 4},
                        {"face_points_bytes", 4},
                        {"edge_count", 4},
                        {"edge_partition_1_end", 4},
                        {"edge_partition_2_end", 4},
                        {"vertex_count", 4},
                        {"fixed_vertex_record_count", 4},
                        {"vertex_points_bytes", 4},
                        {"normal_count", 4},
                        {"normals_bytes", 4}},
                    output.subdivision,
                    failure) ||
                !layout.record("RigidAuxiliary", false, {}, {}, output.rigid_auxiliary, failure)) {
                return false;
            }
            if (!layout.array_count("XModel", "materials", 2, output.model, failure) ||
                !layout.array_count("XModel", "lods", 1, output.model, failure) ||
                !layout.array_count("XModel", "buffer_records", 2, output.model, failure) ||
                !layout.array_count("XModelSurfs", "surfaces", 2, output.surface_set, failure) ||
                !layout.array_count("XSurf", "rigid_groups", 1, output.surface, failure) ||
                !layout.array_count("XSurf", "subdivision", 1, output.surface, failure)) {
                return false;
            }
            if (!output.shared_buffer.projections.contains("geometry_stream_key")) {
                return invalid("SharedBuffer", "geometry_stream_key must have a replacement projection", failure);
            }
            for (std::size_t lane = 0; lane < 6; ++lane) {
                const auto field = output.rigid_auxiliary.fields.find(std::format("component_{}", lane));
                if (field == output.rigid_auxiliary.fields.end() || field->second.width != 2 || field->second.padding) {
                    return invalid("RigidAuxiliary", "missing binary16 component", failure);
                }
            }
            const auto &model_fields = structures->at("XModel").at("fields");
            for (const auto name : {"scriptable", "character_collision_bounds", "material_animation"}) {
                if (!read_model_asset(
                        model_fields, name, output.model_assets.try_emplace(name).first->second, failure)) {
                    return false;
                }
            }
            if (!read_model_asset(
                    structures->at("XModelLod").at("fields"), "surface_set", output.lod_surface, failure) ||
                !read_subdivision_inputs(structures->at("Subdivision"), output, failure)) {
                return false;
            }
            if (output.lod_surface.kind != 7) {
                return invalid("XModelLod.surface_set", "LOD target must be XModelSurfs", failure);
            }
            const auto &mask = model_fields.at("block_58");
            if (!integer(mask, "byte_count", output.translation_scale_mask_bytes) ||
                !output.translation_scale_mask_bytes || output.translation_scale_mask_bytes % sizeof(std::uint32_t) ||
                output.translation_scale_mask_bytes > iw_fastfile::RecordLayoutReader::max_size) {
                return invalid("XModel.block_58", "invalid translation scale mask extent", failure);
            }
            const auto &skeletal = output.skeletal.wire;
            output.model_projection = {output.model.words,
                output.lod.words,
                skeletal.words,
                output.model.at("materials"),
                output.model.at("lods"),
                output.model.at("skeleton"),
                skeletal.at("parents"),
                skeletal.at("bone_identifiers"),
                skeletal.at("local_rotations"),
                skeletal.at("local_translations"),
                skeletal.at("base_mat"),
                10,
                output.lod_surface.kind,
                sizeof(std::uint64_t),
                std::nullopt,
                false};
            output.model_projection.base_mat_words = output.skeletal.base_matrix.words;
            return true;
        }
        bool parse_rawfile(const Value &document, ModelLayouts &output, diagnostics::Failure &failure) {
            constexpr std::array children{"buffer"sv};
            std::uint32_t version = 0;
            const auto *structures = member(document, "struct");
            if (!integer(document, "schema_version", version) || version != 1 || !structures ||
                !integer(document, "plain_suffix_bytes", output.rawfile_plain_suffix)) {
                failure = {"invalid_ff25_rawfile_layout", "ff25-rawfile.toml has an invalid version or header"};
                return false;
            }
            const iw_fastfile::RecordLayoutReader layout{
                *structures, "ff25-rawfile.toml", "invalid_ff25_rawfile_layout"};
            return layout.record("RawFile",
                true,
                children,
                {{"registered_asset_key", 8}, {"export_path_key", 4}, {"packed_length", 4}, {"plain_length", 4}},
                output.rawfile,
                failure);
        }

        bool parse_string_table(const Value &document, ModelLayouts &output, diagnostics::Failure &failure) {
            constexpr auto origin = "ff25-stringtable.toml";
            constexpr auto code = "invalid_ff25_stringtable_layout";
            std::uint32_t version = 0;
            const auto *structures = member(document, "struct");
            if (!integer(document, "schema_version", version) || version != 1 || !structures ||
                !integer(document, "aux_stride", output.string_table_aux_stride) ||
                !integer(document, "index_stride", output.string_table_index_stride) ||
                !output.string_table_aux_stride || output.string_table_aux_stride > 65536 ||
                !output.string_table_index_stride || output.string_table_index_stride > 8) {
                failure = {code, "ff25-stringtable.toml has an invalid version, structure table or array stride"};
                return false;
            }
            const auto *widths = member(document, "value_widths");
            for (const auto &[key, width] : std::array{std::pair{"scalar1", std::uint8_t{1}},
                     std::pair{"scalar4", std::uint8_t{4}},
                     std::pair{"scalar8", std::uint8_t{8}}}) {
                const auto *tags = widths ? member(*widths, key) : nullptr;
                if (!tags || !tags->is_array()) {
                    failure = {code, std::format("{} requires a value_widths.{} array", origin, key)};
                    return false;
                }
                for (const auto &entry : tags->get_array()) {
                    std::uint8_t tag;
                    if (!serialization::read_integer_value(entry, tag) || !output.string_table_values[tag].string) {
                        failure = {code, std::format("{} has an invalid or duplicated value tag", origin)};
                        return false;
                    }
                    output.string_table_values[tag] = {width, false};
                }
            }
            const iw_fastfile::RecordLayoutReader layout{*structures, origin, code};
            if (!layout.record("StringTable",
                    true,
                    string_table_children,
                    {{"registered_asset_key", 8}, {"row_count", 4}},
                    output.string_table,
                    failure) ||
                !layout.record("StringTableRow",
                    false,
                    string_table_row_children,
                    {{"tag", 1}},
                    output.string_table_row,
                    failure)) {
                return false;
            }
            for (const auto name : string_table_children) {
                if (!layout.array_count("StringTable", name, 4, output.string_table, failure)) {
                    return false;
                }
            }
            for (const auto name : string_table_row_children) {
                if (!layout.array_count("StringTableRow", name, 2, output.string_table_row, failure)) {
                    return false;
                }
            }
            return true;
        }

        template<class T> bool optional_integer(const Value &entry, std::string_view name, T &output) {
            const auto *value = member(entry, name);
            return !value || serialization::read_integer_value(*value, output);
        }

        bool optional_flag(const Value &entry, std::string_view name, bool &output) {
            const auto *value = member(entry, name);
            if (value) {
                if (!value->is_boolean()) {
                    return false;
                }
                output = value->get_boolean();
            }
            return true;
        }

        const Value *flat_roots(const Value &document, std::size_t count) {
            std::uint32_t version = 0;
            const auto *roots = member(document, "root");
            if (!integer(document, "schema_version", version) || version != 1 || !roots || !roots->is_object() ||
                roots->get_object().size() != count) {
                return nullptr;
            }
            return roots;
        }

        bool parse_sound(const Value &document, SoundLayout &output, diagnostics::Failure &failure) {
            constexpr auto filename = "ff25-sndasset.toml";
            constexpr auto code = "invalid_ff25_sound_layout";
            const auto *structures = member(document, "struct");
            const auto parse_storage = [](const Value &value, SoundLayout::Storage &storage) {
                return integer(value, "storage_mask", storage.mask) && storage.mask &&
                    integer(value, "inline_storage", storage.inline_value) && storage.inline_value &&
                    (storage.inline_value & storage.mask) == storage.inline_value;
            };
            unsigned version;
            if (!structures || !integer(document, "schema_version", version) || version != 1 ||
                !parse_storage(document, output.default_storage) ||
                !integer(document, "backing_inline_mask", output.backing_inline_mask) || !output.backing_inline_mask ||
                !integer(document, "codec_mask", output.codec_mask) || !output.codec_mask ||
                !integer(document, "opus_codec", output.opus_codec) ||
                (output.opus_codec & output.codec_mask) != output.opus_codec) {
                failure = {code, "Invalid FF25 sound schema or storage and codec selectors"};
                return false;
            }
            if (const auto *builds = member(document, "storage_builds")) {
                if (!builds->is_array()) {
                    failure = {code, "FF25 sound storage builds must be an array"};
                    return false;
                }
                for (const auto &build : builds->get_array()) {
                    std::uint32_t changelist;
                    SoundLayout::Storage storage;
                    if (!integer(build, "changelist", changelist) || !changelist || !parse_storage(build, storage) ||
                        !output.storage_builds.emplace(changelist, storage).second) {
                        failure = {code, "Invalid or duplicate FF25 sound storage build"};
                        return false;
                    }
                }
            }
            const iw_fastfile::RecordLayoutReader records{*structures, filename, code};
            constexpr std::string_view children[] = {"external_key_or_dataref_owner", "inline_token_or_resident_key"};
            if (!records.record("SndAsset",
                    true,
                    children,
                    {{"registered_asset_key", 8},
                        {"cached_pcm_bytes", 4},
                        {"seek_table_bytes", 4},
                        {"coded_audio_bytes", 4},
                        {"sample_frames", 4},
                        {"word_2c", 4},
                        {"source_flags", 1},
                        {"codec_and_flags", 1},
                        {"sample_rate_hz", 2},
                        {"word_34", 2},
                        {"word_36", 2},
                        {"word_38", 4},
                        {"channel_count", 1},
                        {"backing_size", 4},
                        {"backing_flags", 4}},
                    output.root,
                    failure) ||
                !records.array_count("SndAsset", "inline_token_or_resident_key", 4, output.root, failure)) {
                return false;
            }
            if (output.root.at("registered_asset_key") != 0) {
                failure = {code, "The FastFile directory anchors the SndAsset registered key at offset zero"};
                return false;
            }
            return true;
        }

        bool parse_image(const Value &document, ImageLayout &output, diagnostics::Failure &failure) {
            constexpr auto filename = "ff25-image.toml";
            constexpr auto code = "invalid_ff25_image_layout";
            const auto *structures = member(document, "struct");
            const auto *packing = member(document, "packing");
            auto &wire = output.coordinates;
            unsigned version;
            if (!structures || !packing || !integer(document, "schema_version", version) || version != 1 ||
                !integer(document, "optional_buffer_mask", output.optional_buffer_mask) ||
                !output.optional_buffer_mask || !integer(document, "streamed_mask", wire.streamed_mask) ||
                !wire.streamed_mask || wire.streamed_mask > UINT8_MAX ||
                !integer(document, "independent_mips_mask", wire.independent_mips_mask) ||
                !wire.independent_mips_mask || !integer(document, "stream_count_mask", wire.stream_count_mask) ||
                !wire.stream_count_mask || !integer(document, "dimension_mask", wire.dimension_mask) ||
                !wire.dimension_mask || !integer(document, "volume_dimension", wire.volume_dimension) ||
                !wire.volume_dimension || !integer(document, "cube_dimension", wire.cube_dimension) ||
                !wire.cube_dimension || !integer(document, "array_dimension", wire.array_dimension) ||
                !wire.array_dimension || !integer(document, "resident_stream", output.resident_stream) ||
                output.resident_stream >= 16) {
                failure = {code, "Invalid FF25 image schema, flag or stream"};
                return false;
            }
            if (const auto *tight = member(document, "tight_rows")) {
                if (!integer(*tight, "changelist", output.tight_changelist) || !output.tight_changelist ||
                    !integer(*tight, "mask", output.tight_mask) || !integer(*tight, "value", output.tight_value) ||
                    (output.tight_value & ~output.tight_mask) ||
                    (output.tight_value & wire.streamed_mask) != wire.streamed_mask ||
                    (output.tight_mask & wire.dimension_mask) != wire.dimension_mask ||
                    !integer(*tight, "mip_alignment", output.tight_mip_alignment) ||
                    !std::has_single_bit(output.tight_mip_alignment) || output.tight_mip_alignment > 4096) {
                    failure = {code, "Invalid FF25 image tight row layout"};
                    return false;
                }
            }
            const auto read_packing = [&](std::string_view family, ImageStreamPacking &out) {
                const auto *format = member(*packing, family);
                return format && integer(*format, "dimension_bits", out.dimension_bits) &&
                    integer(*format, "dimension_bias", out.dimension_bias) &&
                    integer(*format, "extent_shift", out.extent_shift) &&
                    integer(*format, "extent_width", out.extent_width) &&
                    integer(*format, "extent_scale", out.extent_scale) &&
                    integer(*format, "mip_shift", out.mip_shift) && integer(*format, "mip_width", out.mip_width) &&
                    out.valid();
            };
            if (!read_packing("direct", wire.direct) || !read_packing("compact", wire.compact) ||
                wire.direct.dimension_bits == wire.compact.dimension_bits ||
                wire.volume_dimension == wire.cube_dimension || wire.volume_dimension == wire.array_dimension ||
                wire.cube_dimension == wire.array_dimension ||
                (wire.dimension_mask & (wire.volume_dimension | wire.cube_dimension | wire.array_dimension)) !=
                    (wire.volume_dimension | wire.cube_dimension | wire.array_dimension)) {
                failure = {code, "Invalid FF25 image packing or dimension selectors"};
                return false;
            }
            const iw_fastfile::RecordLayoutReader records{*structures, filename, code};
            if (!records.record("Image",
                    true,
                    image_children,
                    {{"registered_asset_key", 8},
                        {"flags", 4},
                        {"water_surface_channels", 4},
                        {"width", 2},
                        {"height", 2},
                        {"depth", 2},
                        {"array_layers", 2},
                        {"internal_format", 1},
                        {"word_2b", 1},
                        {"mip_count", 1}},
                    output.root,
                    failure) ||
                !records.array_count("Image", "optional_buffer", 2, output.root, failure) ||
                !records.array_count("Image", "resident", 4, output.root, failure) ||
                !records.array_count("Image", "streams", 1, output.root, failure) ||
                !records.record("ImageStream",
                    false,
                    {},
                    {{"stream_key", 8}, {"auxiliary_word", 8}, {"packed_word", 8}},
                    output.stream,
                    failure)) {
                return false;
            }
            if (output.root.at("registered_asset_key") != 0) {
                failure = {code, "The FastFile directory anchors the Image registered key at offset zero"};
                return false;
            }
            wire.root_size = output.root.size;
            wire.stream_stride = output.stream.size;
            wire.asset_key = output.root.at("registered_asset_key");
            wire.flags = output.root.at("flags");
            wire.resident_bytes = output.root.count_at("resident");
            wire.width = output.root.at("width");
            wire.height = output.root.at("height");
            wire.depth = output.root.at("depth");
            wire.array_layers = output.root.at("array_layers");
            wire.internal_format = output.root.at("internal_format");
            wire.variant_word = output.root.at("word_2b");
            wire.mip_count = output.root.at("mip_count");
            wire.stream_count = output.root.count_at("streams");
            wire.stream_key = output.stream.at("stream_key");
            wire.stream_auxiliary = output.stream.at("auxiliary_word");
            wire.packed_word = output.stream.at("packed_word");
            for (std::size_t index = 0; index < wire.source_slots.size(); ++index) {
                wire.source_slots[index] = output.root.at(image_children[index]);
            }
            output.count_descriptions = {std::format("flags & 0x{:02X}: u16(+0x{:02X}); otherwise 0",
                                             output.optional_buffer_mask,
                                             output.root.count_at("optional_buffer")),
                std::format("u8(+0x{:02X}) & 0x{:02X}", wire.stream_count, wire.stream_count_mask),
                std::format("flags & 0x{:02X} clear: stream {}, u32(+0x{:02X})",
                    wire.streamed_mask,
                    output.resident_stream,
                    wire.resident_bytes)};
            return true;
        }

        bool parse_scalar_roots(const Value &document, ModelLayouts &output, diagnostics::Failure &failure) {
            using native::fastfile::zone::scalar_root_kinds;
            constexpr auto code = "invalid_ff25_fixed_roots";
            const auto *roots = flat_roots(document, std::size(scalar_root_kinds));
            if (!roots) {
                failure = {code, "ff25-fixed-roots.toml must list the fixed root kinds"};
                return false;
            }
            for (const auto kind : scalar_root_kinds) {
                const auto *definition = member(*roots, std::to_string(kind));
                ScalarRootLayout layout;
                if (!definition || !integer(*definition, "size", layout.size) || !layout.size ||
                    !optional_integer(*definition, "alternate_size", layout.alternate_size) ||
                    !optional_integer(*definition, "expanded_size", layout.expanded_size)) {
                    failure = {code, std::format("Invalid fixed root extent for FF25 kind {}", kind)};
                    return false;
                }
                if (const auto *build = member(*definition, "build")) {
                    if (!integer(*build, "changelist", layout.changelist) || !layout.changelist ||
                        !integer(*build, "size", layout.build_size) || !layout.build_size) {
                        failure = {code, std::format("Invalid fixed root build for FF25 kind {}", kind)};
                        return false;
                    }
                }
                output.scalar_roots.emplace(kind, layout);
            }
            return true;
        }

        bool parse_array_roots(const Value &document, ModelLayouts &output, diagnostics::Failure &failure) {
            using native::fastfile::zone::array_root_kinds;
            constexpr auto code = "invalid_ff25_array_roots";
            const auto *roots = flat_roots(document, std::size(array_root_kinds));
            if (!roots) {
                failure = {code, "ff25-array-roots.toml must list the raw array root kinds"};
                return false;
            }
            for (const auto kind : array_root_kinds) {
                const auto *definition = member(*roots, std::to_string(kind));
                const auto *arrays = definition ? member(*definition, "arrays") : nullptr;
                RawArrayRootLayout layout;
                if (!definition || !integer(*definition, "size", layout.size) || !layout.size ||
                    !integer(*definition, "child_stream", layout.stream) || layout.stream >= 16 ||
                    !integer(*definition, "reader_rva", layout.rva) || !arrays || !arrays->is_array() ||
                    arrays->get_array().empty()) {
                    failure = {code, std::format("Invalid raw array root for FF25 kind {}", kind)};
                    return false;
                }
                for (const auto &entry : arrays->get_array()) {
                    RawArrayRootLayout::Array array;
                    if (!integer(entry, "at", array.slot) || array.slot > layout.size || 8 > layout.size - array.slot ||
                        !integer(entry, "count_at", array.count_at) || array.count_at > layout.size ||
                        4 > layout.size - array.count_at || !integer(entry, "stride", array.stride) || !array.stride ||
                        !optional_integer(entry, "alternate_stride", array.alternate_stride) ||
                        !optional_flag(entry, "signed_count", array.signed_count) ||
                        !optional_flag(entry, "gated", array.gated)) {
                        failure = {code, std::format("Invalid array field for FF25 kind {}", kind)};
                        return false;
                    }
                    layout.arrays.push_back(array);
                }
                if (kind >= 315 && kind <= 317) {
                    const auto *payload = member(*definition, "tag0_payload_type");
                    if (!payload || !payload->is_string() || payload->get_string().empty() ||
                        !integer(*definition, "tag0_data_alignment", layout.tag0_data_alignment) ||
                        !std::has_single_bit(layout.tag0_data_alignment) || layout.tag0_data_alignment > 4096 ||
                        layout.arrays.size() != 1 || layout.arrays.front().stride != 1 ||
                        layout.arrays.front().alternate_stride || layout.arrays.front().signed_count ||
                        layout.arrays.front().slot < 8 || layout.arrays.front().count_at < 8 ||
                        (layout.arrays.front().slot < layout.arrays.front().count_at + 4 &&
                            layout.arrays.front().count_at < layout.arrays.front().slot + 8)) {
                        failure = {code, std::format("Invalid FF25 TAG0 library root for kind {}", kind)};
                        return false;
                    }
                    layout.tag0_payload_type = payload->get_string();
                }
                output.array_roots.emplace(kind, std::move(layout));
            }
            return true;
        }
    }

    static bool parse_animation_payload(const Value &document,
        const iw_fastfile::RecordLayoutReader &reader,
        AnimationPayloadLayout &layout,
        diagnostics::Failure &failure) {
        const auto *options = member(document, "payload");
        const auto aligned = [&](std::string_view name, std::size_t &output) {
            return integer(*options, name, output) && output <= 4096 && std::has_single_bit(output);
        };
        if (!options || !integer(*options, "compact_frame_maximum", layout.compact_frame_maximum) ||
            layout.compact_frame_maximum > UINT8_MAX ||
            !integer(*options, "inline_key_limit", layout.inline_key_limit) || layout.inline_key_limit < 2 ||
            layout.inline_key_limit > UINT16_MAX ||
            !integer(*options, "multistream_key_minimum", layout.multistream_key_minimum) ||
            layout.multistream_key_minimum > layout.inline_key_limit ||
            !integer(*options, "directory_page_frames", layout.directory_page_frames) ||
            layout.directory_page_frames < 2 || layout.directory_page_frames > UINT16_MAX ||
            !aligned("channel_alignment", layout.channel_alignment) ||
            !aligned("frame_table_alignment", layout.frame_table_alignment) ||
            !aligned("bone_hash_alignment", layout.bone_hash_alignment) ||
            !aligned("static_end_alignment", layout.static_end_alignment) ||
            !integer(*options, "static_trailing_bytes", layout.static_trailing_bytes) ||
            layout.static_trailing_bytes > 4096) {
            failure = {"invalid_ff25_xanim_layout", "Invalid decoded XAnim payload parameters"};
            return false;
        }
        return reader.record("AnimationStreamHeader",
                   false,
                   {},
                   {{"narrow_frames", 4},
                       {"channels", 4},
                       {"translation_ranges", 4},
                       {"rotation_pools", 16},
                       {"translation_pools", 16},
                       {"bone_hashes", 4},
                       {"wide_frames", 4},
                       {"wide_frames_alternative", 4},
                       {"events", 4},
                       {"event_parameters", 4},
                       {"event_count", 2},
                       {"event_parameter_count", 2},
                       {"track_header", 4},
                       {"track_bone_order", 4},
                       {"track_scale_bias", 4},
                       {"track_values", 4}},
                   layout.header,
                   failure) &&
            reader.record(
                "TranslationRange", false, {}, {{"minimum", 12}, {"scale", 12}}, layout.translation_range, failure) &&
            reader.record("StaticTranslation", false, {}, {{"coordinates", 12}}, layout.static_translation, failure) &&
            reader.record("StreamEvent",
                false,
                {},
                {{"identifier_word", 4}, {"normalized_time", 4}, {"parameter", 2}, {"type_word", 2}},
                layout.event,
                failure) &&
            reader.record("StreamEventParameter", false, {}, {{"kind", 8}, {"value", 8}}, layout.parameter, failure) &&
            reader.record("TrackHeader",
                false,
                {},
                {{"segments", 18}, {"total", 2}, {"scale_bias_count", 2}, {"stride", 2}},
                layout.track,
                failure) &&
            reader.record("RotationPair", false, {}, {{"values", 4}}, layout.rotation_pair, failure) &&
            reader.record("RotationQuaternion", false, {}, {{"values", 8}}, layout.rotation_quaternion, failure) &&
            reader.record("QuantizedTranslation8", false, {}, {{"values", 3}}, layout.translation8, failure) &&
            reader.record("QuantizedTranslation16", false, {}, {{"values", 6}}, layout.translation16, failure);
    }

    static bool parse_animation(
        const Value &document, std::string_view root_name, AnimationLayout &output, diagnostics::Failure &failure) {
        constexpr auto filename = "ff25-xanim.toml";
        constexpr auto code = "invalid_ff25_xanim_layout";
        const auto *structures = member(document, "struct");
        std::uint32_t version;
        if (!structures || !integer(document, "schema_version", version) || version != 1 ||
            !integer(document, "compact_scalar_base", output.scalar_bases[0]) ||
            !integer(document, "expanded_scalar_base", output.scalar_bases[1]) ||
            !integer(document, "resident_stream_mask", output.resident_mask) || !output.resident_mask ||
            output.scalar_bases[0] == output.scalar_bases[1]) {
            failure = {code, "Invalid FF25 XAnim layout header"};
            return false;
        }
        const iw_fastfile::RecordLayoutReader reader{*structures, filename, code};
        using Width = iw_fastfile::RecordLayoutReader::Width;
        std::vector<Width> scalar_fields{{"wide_frame_words", 4},
            {"framerate", 4},
            {"seconds_reciprocal", 4},
            {"narrow_frame_bytes", 2},
            {"numframes", 2},
            {"declared_bone_count", 2}};
        for (const auto count : animation_channel_counts) {
            scalar_fields.emplace_back(count, 2);
        }
        const bool has_materials = root_name == "XAnim";
        std::span<const std::string_view> children = animation_children;
        std::vector<Width> required{{"registered_asset_key", 8},
            {"identifier_words", 8},
            {"records_60", 8},
            {"stream_records", 8},
            {"animation_payload", 8},
            {"auxiliary_78", 8}};
        if (has_materials) {
            required.emplace_back("materials", 8);
        } else {
            children = children.first(children.size() - 1);
        }
        if (!reader.record(root_name, true, children, required, output.root, failure) ||
            !reader.record("XAnimScalars", false, {}, scalar_fields, output.scalars, failure) ||
            !reader.record("Identifier", false, {}, {{"source_low_word", 4}}, output.identifier, failure) ||
            !reader.record("Event", false, animation_event_children, {{"entries", 8}}, output.event, failure) ||
            !reader.record("EventParameter", false, {}, {}, output.parameter, failure) ||
            !reader.record("Stream",
                false,
                {},
                {{"resident_slot", 8}, {"source_word_08", 8}, {"declared_size", 4}, {"metadata_14", 4}},
                output.stream,
                failure) ||
            !reader.record("Auxiliary",
                false,
                animation_auxiliary_children,
                {{"array_10", 8}, {"array_18", 8}, {"array_20", 8}, {"array_28", 8}},
                output.auxiliary,
                failure) ||
            !reader.record("AuxiliaryU32", false, {}, {}, output.auxiliary_rows[0], failure) ||
            !reader.record("AuxiliaryU64", false, {}, {}, output.auxiliary_rows[1], failure) ||
            !reader.record("AuxiliaryRow", false, {}, {}, output.auxiliary_rows[2], failure) ||
            !reader.record("MaterialReference", false, {}, {{"asset", 8}}, output.material, failure) ||
            !reader.array_count(root_name, "identifier_words", 2, output.root, failure) ||
            !reader.array_count(root_name, "records_60", 1, output.root, failure) ||
            !reader.array_count(root_name, "stream_records", 1, output.root, failure) ||
            (has_materials && !reader.array_count(root_name, "materials", 1, output.root, failure)) ||
            !reader.array_count("Event", "entries", 4, output.event, failure)) {
            return false;
        }
        for (const auto field : animation_auxiliary_children) {
            if (!reader.array_count("Auxiliary", field, 4, output.auxiliary, failure)) {
                return false;
            }
        }
        if (output.root.at("registered_asset_key") != 0) {
            failure = {code, "FF25 XAnim registered key must use the FastFile root identity slot"};
            return false;
        }
        for (std::size_t variant = 0; variant < output.scalar_bases.size(); ++variant) {
            const auto base = output.scalar_bases[variant];
            if (base > output.root.size || output.scalars.size > output.root.size - base) {
                failure = {code, "FF25 XAnim scalar region exceeds the root"};
                return false;
            }
            auto &fields = output.root_words[variant];
            fields = output.root.words;
            for (auto field : output.scalars.words) {
                field.offset += base;
                fields.push_back(field);
            }
            std::ranges::sort(fields, {}, &iw_fastfile::SourceWord::offset);
            for (std::size_t i = 1; i < fields.size(); ++i) {
                if (fields[i - 1].offset + fields[i - 1].width > fields[i].offset) {
                    failure = {code, "FF25 XAnim scalar fields overlap root fields"};
                    return false;
                }
            }
        }
        return parse_animation_payload(document, reader, output.payload, failure);
    }

    static bool parse_material(const Value &document, native::MaterialLayouts &layout, diagnostics::Failure &failure) {
        constexpr auto filename = "ff25-material.toml";
        constexpr auto code = "invalid_ff25_material_layout";
        const auto *structures = member(document, "struct");
        std::uint32_t version;
        if (!structures || !integer(document, "schema_version", version) || version != 1 ||
            !integer(document, "root_changelist", layout.root_changelist) || !layout.root_changelist ||
            !integer(document, "decal_discriminator", layout.decal_discriminator) || !layout.decal_discriminator ||
            !integer(document, "state_stream", layout.state_stream) || layout.state_stream >= 16 ||
            !integer(document, "movie_pool_mask", layout.movie_pool_mask) || !layout.movie_pool_mask) {
            failure = {code, "Invalid FF25 material layout header"};
            return false;
        }
        const iw_fastfile::RecordLayoutReader reader{*structures, filename, code};
        const auto read_root = [&](std::string_view name, native::MaterialLayout &root) {
            if (!reader.record(name,
                    true,
                    native::material_children,
                    {{"registered_asset_key", 8},
                        {"technique_discriminator", 8},
                        {"gpu_word_58", 4},
                        {"layer_count", 4},
                        {"gpu_record_bytes", 4},
                        {"gpu_flags", 1},
                        {"mark_flags", 1},
                        {"layer_texture_count", 1},
                        {"layer_constant_count", 1}},
                    root,
                    failure)) {
                return false;
            }
            for (const auto field : {"table_28", "images", "table_38", "values"}) {
                if (!reader.array_count(name, field, 1, root, failure)) {
                    return false;
                }
            }
            return true;
        };
        if (!read_root("Material", layout.root) || !read_root("MaterialCompact", layout.compact) ||
            !reader.record("Binding", false, {}, {{"resource", 1}, {"slot", 1}}, layout.binding, failure) ||
            !reader.record("ImageReference", false, {}, {{"asset", 8}}, layout.image, failure) ||
            !reader.record("ConstantValue", false, {}, {{"value", 16}}, layout.value, failure) ||
            !reader.record("GpuState", false, {}, {}, layout.state, failure)) {
            return false;
        }
        if (layout.root.size == layout.compact.size || layout.root.at("registered_asset_key") != 0 ||
            layout.compact.at("registered_asset_key") != 0) {
            failure = {code, "FF25 material roots require distinct lengths and the native key at zero"};
            return false;
        }
        return true;
    }

    static bool parse_techset(
        const Value &document, bool cod25, TechsetLayouts &layout, diagnostics::Failure &failure) {
        constexpr auto filename = "ff25-techset.toml";
        constexpr auto code = "invalid_ff25_techset_layout";
        const auto *structures = member(document, "struct");
        std::uint32_t version;
        if (!structures || !integer(document, "schema_version", version) || version != 1 ||
            !integer(document, "resident_shader_mask", layout.resident_mask) || !layout.resident_mask ||
            !integer(document, "shader_alignment", layout.shader_alignment) || layout.shader_alignment > 4096 ||
            !std::has_single_bit(layout.shader_alignment)) {
            failure = {code, "Invalid FF25 TechSet layout header"};
            return false;
        }
        const iw_fastfile::RecordLayoutReader reader{*structures, filename, code};
        const auto technique_name = cod25 ? "TechniqueCod25" : "Technique";
        const auto variant_name = cod25 ? "ComputeShaderVariantCod25" : "ComputeShaderVariant";
        const auto library_name = cod25 ? "LibraryShaderCod25" : "LibraryShader";
        const auto candidate_name = cod25 ? "LibraryShaderCandidateCod25" : "LibraryShaderCandidate";
        static constexpr std::string_view children[] = {"techniques"};
        const auto root = [&](std::string_view name, iw_fastfile::RecordLayout &record) {
            if (!reader.record(name, true, children, {{"registered_asset_key", 8}}, record, failure)) {
                return false;
            }
            const auto masks = record.fields.find("masks");
            if (record.at("registered_asset_key") != 0 || masks == record.fields.end() || masks->second.padding ||
                masks->second.width % sizeof(std::uint64_t) || masks->second.width > 128) {
                failure = {code, "FF25 TechSet requires its native key and a bounded array of mask words"};
                return false;
            }
            return true;
        };
        const auto shader = [&](std::string_view name, iw_fastfile::RecordLayout &record) {
            return reader.record(name,
                false,
                {},
                {{"registered_shader_key", 8}, {"resident_slot", 8}, {"storage", 8}, {"bytecode_bytes", 4}},
                record,
                failure);
        };
        if (!root("Techset", layout.root) || !root("TechsetCompact", layout.compact) ||
            !reader.record("TechniqueSlot", false, {}, {{"record", 8}}, layout.reference, failure) ||
            !reader.record(technique_name,
                false,
                technique_children,
                {{"auxiliary_signature_prefix", 6},
                    {"color_attachment_count", 1},
                    {"auxiliary_signature_suffix_head", 1},
                    {"auxiliary_signature_suffix_tail", 5},
                    {"raster_state", 8},
                    {"blend_state_low", 8},
                    {"blend_state_high", 8},
                    {"shader_stage_mode", 1}},
                layout.technique,
                failure) ||
            !reader.record("TechniqueArray08", false, {}, {}, layout.technique_arrays[0], failure) ||
            !reader.record("TechniqueArray60",
                false,
                {},
                {{"depth_format", 1},
                    {"sample_count", 1},
                    {"color_format_0", 1},
                    {"color_format_1", 1},
                    {"color_format_2", 1}},
                layout.technique_arrays[1],
                failure) ||
            !reader.record("TechniqueArray80", false, {}, {}, layout.technique_arrays[2], failure) ||
            !reader.record("ShaderWrapper", false, {}, {{"bytecode_size", 8}}, layout.shader_wrapper, failure) ||
            !reader.record("ComputeShader",
                true,
                compute_shader_children,
                {{"registered_asset_key", 8}},
                layout.compute,
                failure) ||
            !reader.array_count("ComputeShader", "groups", 4, layout.compute, failure) ||
            !reader.record("ComputeShaderGroup", false, compute_group_children, {}, layout.compute_group, failure) ||
            !reader.record(variant_name, false, shader_bytecode_children, {}, layout.compute_variant, failure) ||
            !reader.array_count(variant_name, "bytecode", 4, layout.compute_variant, failure) ||
            !reader.record(
                library_name, true, library_shader_children, {{"registered_asset_key", 8}}, layout.library, failure) ||
            !reader.array_count(library_name, "bytecode", 4, layout.library, failure) ||
            !reader.array_count(library_name, "candidates", 4, layout.library, failure) ||
            !reader.record(candidate_name, false, shader_bytecode_children, {}, layout.library_candidate, failure) ||
            !reader.array_count(candidate_name, "bytecode", 4, layout.library_candidate, failure) ||
            !reader.record("ShaderRecordSlot", false, {}, {{"field_00", 8}}, layout.record_slot, failure) ||
            !shader("Shader", layout.shader) || !shader("ShaderCompact", layout.shader_compact)) {
            return false;
        }
        for (const auto field : std::span{technique_children}.subspan(std::size(technique_shader_stages))) {
            if (!reader.array_count(technique_name, field, 1, layout.technique, failure)) {
                return false;
            }
        }
        if (layout.root.size == layout.compact.size || layout.shader.size == layout.shader_compact.size) {
            failure = {code, "FF25 TechSet and shader variants require distinct record sizes"};
            return false;
        }
        if (layout.compute.at("registered_asset_key") != 0 || layout.library.at("registered_asset_key") != 0) {
            failure = {code, "FF25 standalone shaders require their registered key in the native identity slot"};
            return false;
        }
        return true;
    }

    std::shared_ptr<const ModelLayouts> load_model_layouts(
        const std::filesystem::path &config, const std::filesystem::path &executable_directory) {
        auto result = std::make_shared<ModelLayouts>();
        std::string model_text, rawfile_text, string_table_text, scalar_roots_text, array_roots_text, sound_text,
            physics_events_text, physics_debug_text, physics_asset_text, physics_tag0_text, physics_fx_text, image_text,
            animation_text, material_text, techset_text, feature_text;
        Value model_document, rawfile_document, string_table_document, scalar_roots_document, array_roots_document,
            sound_document, image_document, animation_document, material_document, techset_document;
        auto model_loaded =
            iw_fastfile::read_layout_document(
                config, executable_directory, "ff25-model.toml", model_text, model_document, result->failure) &&
            parse(model_document, *result, result->failure);
        const auto rawfile_loaded = iw_fastfile::read_layout_document(config,
                                        executable_directory,
                                        "ff25-rawfile.toml",
                                        rawfile_text,
                                        rawfile_document,
                                        result->rawfile_failure) &&
            parse_rawfile(rawfile_document, *result, result->rawfile_failure);
        const auto table_loaded = iw_fastfile::read_layout_document(config,
                                      executable_directory,
                                      "ff25-stringtable.toml",
                                      string_table_text,
                                      string_table_document,
                                      result->string_table_failure) &&
            parse_string_table(string_table_document, *result, result->string_table_failure);
        const auto scalar_roots_loaded = iw_fastfile::read_layout_document(config,
                                             executable_directory,
                                             "ff25-fixed-roots.toml",
                                             scalar_roots_text,
                                             scalar_roots_document,
                                             result->scalar_roots_failure) &&
            parse_scalar_roots(scalar_roots_document, *result, result->scalar_roots_failure);
        const auto array_roots_loaded = iw_fastfile::read_layout_document(config,
                                            executable_directory,
                                            "ff25-array-roots.toml",
                                            array_roots_text,
                                            array_roots_document,
                                            result->array_roots_failure) &&
            parse_array_roots(array_roots_document, *result, result->array_roots_failure);
        const auto sound_loaded = iw_fastfile::read_layout_document(config,
                                      executable_directory,
                                      "ff25-sndasset.toml",
                                      sound_text,
                                      sound_document,
                                      result->sound_failure) &&
            parse_sound(sound_document, result->sound, result->sound_failure);
        auto events_loaded = iw_fastfile::read_physics_event_layouts(config,
            executable_directory,
            "ff25-physics-events.toml",
            physics_events_text,
            result->physics_events,
            result->physics_events_failure);
        if (events_loaded &&
            (result->physics_events.root.at("registered_asset_key") != 0 || result->physics_events.alignment != 1 ||
                result->physics_events.sound_target != 193 || result->physics_events.visual_target != 58)) {
            result->physics_events_failure = {
                "invalid_physics_event_layout", "Mismatched FF25 physics rule dependencies, key anchor or alignment"};
            events_loaded = false;
        }
        const auto image_loaded =
            iw_fastfile::read_layout_document(
                config, executable_directory, "ff25-image.toml", image_text, image_document, result->image_failure) &&
            parse_image(image_document, result->image, result->image_failure);
        bool animation_loaded = iw_fastfile::read_layout_document(config,
                                    executable_directory,
                                    "ff25-xanim.toml",
                                    animation_text,
                                    animation_document,
                                    result->animation_failure) &&
            parse_animation(animation_document, "XAnim", result->animation, result->animation_failure);
        if (animation_loaded && member(animation_document, "cod25_changelist")) {
            if (!integer(animation_document, "cod25_changelist", result->cod25_animation_changelist) ||
                !result->cod25_animation_changelist) {
                animation_loaded = false;
                result->animation_failure = {"invalid_ff25_xanim_layout", "Invalid cod25_changelist"};
            } else {
                animation_loaded = parse_animation(
                    animation_document, "XAnimCod25", result->cod25_animation, result->animation_failure);
            }
        }
        const auto material_loaded = iw_fastfile::read_layout_document(config,
                                         executable_directory,
                                         "ff25-material.toml",
                                         material_text,
                                         material_document,
                                         result->material_failure) &&
            parse_material(material_document, result->material, result->material_failure);
        bool techset_loaded = iw_fastfile::read_layout_document(config,
                                  executable_directory,
                                  "ff25-techset.toml",
                                  techset_text,
                                  techset_document,
                                  result->techset_failure) &&
            parse_techset(techset_document, false, result->techset, result->techset_failure);
        if (techset_loaded && member(techset_document, "cod25_changelist")) {
            if (!integer(techset_document, "cod25_changelist", result->cod25_techset_changelist) ||
                !result->cod25_techset_changelist) {
                techset_loaded = false;
                result->techset_failure = {"invalid_ff25_techset_layout", "Invalid cod25_changelist"};
            } else {
                techset_loaded = parse_techset(techset_document, true, result->cod25_techset, result->techset_failure);
            }
        }
        auto physics_debug_loaded = iw_fastfile::read_physics_debug_layouts(config,
            executable_directory,
            "ff25-physics-debug.toml",
            false,
            physics_debug_text,
            result->physics_debug,
            result->physics_debug_failure);
        if (physics_debug_loaded && result->physics_debug.root.at("registered_asset_key") != 0) {
            result->physics_debug_failure = {
                "invalid_physics_debug_layout", "The FF25 physics debug root requires its native identity slot"};
            physics_debug_loaded = false;
        }
        auto physics_fx_loaded = iw_fastfile::read_physics_fx_layouts(config,
            executable_directory,
            "ff25-physics-fx.toml",
            physics_fx_text,
            result->physics_fx,
            result->physics_fx_failure);
        if (physics_fx_loaded &&
            (result->physics_fx.pipeline.at("registered_asset_key") != 0 ||
                result->physics_fx.shape.at("registered_asset_key") != 0 || result->physics_fx.sound_target != 193 ||
                result->physics_fx.payload.inline_sdk_marker.empty())) {
            result->physics_fx_failure = {
                "invalid_physics_fx_layout", "The FF25 physics FX roots require their native key and sound kind"};
            physics_fx_loaded = false;
        }
        auto physics_asset_loaded = iw_fastfile::read_physics_asset_layouts(config,
            executable_directory,
            "ff25-physics-asset.toml",
            true,
            physics_asset_text,
            result->physics_asset,
            result->physics_asset_failure);
        if (physics_asset_loaded &&
            (result->physics_asset.root.at("registered_asset_key") != 0 || result->physics_asset.sound_target != 0 ||
                result->physics_asset.visual_target != 1 || result->physics_asset.effect_target != 58)) {
            result->physics_asset_failure = {
                "invalid_physics_asset_layout", "Mismatched FF25 collision key, event or effect kinds"};
            physics_asset_loaded = false;
        }
        if (physics_asset_loaded) {
            physics_asset_loaded = native::physics_layout::read_layouts(
                config, executable_directory, physics_tag0_text, result->physics_tag0, result->physics_asset_failure);
        }
        auto features_loaded = native::read_feature_layouts(
            config, executable_directory, feature_text, result->features, result->feature_failure);
        if (model_loaded && features_loaded) {
            model_loaded = parse_model_payloads(model_document, *result, result->failure);
        }
        if (features_loaded && image_loaded) {
            const auto &image_fields = result->image.root.fields;
            for (const auto &[name, record] : result->features.records) {
                const auto unresolved = std::ranges::find_if(record.fields, [&](const auto &field) {
                    if (!field.image_count) {
                        return false;
                    }
                    const auto found = image_fields.find(field.image_count->field);
                    return found == image_fields.end() || found->second.padding ||
                        !std::has_single_bit(found->second.width) || found->second.width > sizeof(std::uint64_t);
                });
                if (unresolved != record.fields.end()) {
                    result->feature_failure = {"invalid_ff25_feature_layout",
                        std::format("Invalid image count source for FF25 {}.{}", name, unresolved->name)};
                    features_loaded = false;
                    break;
                }
            }
        }
        if (model_loaded && rawfile_loaded && table_loaded && scalar_roots_loaded && array_roots_loaded &&
            sound_loaded && events_loaded && physics_debug_loaded && physics_asset_loaded && physics_fx_loaded &&
            image_loaded && animation_loaded && material_loaded && techset_loaded && features_loaded) {
            model_text.push_back('\0');
            model_text.append(rawfile_text);
            model_text.push_back('\0');
            model_text.append(string_table_text);
            model_text.push_back('\0');
            model_text.append(scalar_roots_text);
            model_text.push_back('\0');
            model_text.append(array_roots_text);
            model_text.push_back('\0');
            model_text.append(sound_text);
            model_text.push_back('\0');
            model_text.append(physics_events_text);
            model_text.push_back('\0');
            model_text.append(physics_debug_text);
            model_text.push_back('\0');
            model_text.append(physics_asset_text);
            model_text.push_back('\0');
            model_text.append(physics_tag0_text);
            model_text.push_back('\0');
            model_text.append(physics_fx_text);
            model_text.push_back('\0');
            model_text.append(image_text);
            model_text.push_back('\0');
            model_text.append(animation_text);
            model_text.push_back('\0');
            model_text.append(material_text);
            model_text.push_back('\0');
            model_text.append(techset_text);
            model_text.push_back('\0');
            model_text.append(feature_text);
            crypto::sha256(std::as_bytes(std::span{model_text}), result->revision, result->failure);
        }
        return result;
    }

    bool validate_model_layouts(const ModelLayouts &layouts, diagnostics::Failure &failure) {
        for (const auto *problem : {&layouts.failure,
                 &layouts.rawfile_failure,
                 &layouts.string_table_failure,
                 &layouts.scalar_roots_failure,
                 &layouts.array_roots_failure,
                 &layouts.sound_failure,
                 &layouts.physics_events_failure,
                 &layouts.physics_debug_failure,
                 &layouts.physics_asset_failure,
                 &layouts.physics_fx_failure,
                 &layouts.feature_failure,
                 &layouts.image_failure,
                 &layouts.animation_failure,
                 &layouts.material_failure,
                 &layouts.techset_failure}) {
            if (!problem->code.empty()) {
                failure = *problem;
                return false;
            }
        }
        return true;
    }
}
