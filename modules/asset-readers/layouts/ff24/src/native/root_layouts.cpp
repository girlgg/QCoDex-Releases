#include "root_layouts.hpp"
#include "image_layout.hpp"
#include "material_layout.hpp"
#include "model_record.hpp"
#include "physics_library_layout.hpp"
#include "shader_layouts.hpp"
#include "sndasset.hpp"
#include "sound_table_layouts.hpp"
#include "text_layout.hpp"
#include "xanim_layout.hpp"
#include "serialization/source_state.hpp"
#include "serialization/rawfile.hpp"
#include "serialization/string_table.hpp"
#include "serialization/structured_model_auxiliary.hpp"
#include "serialization/structured_scripts.hpp"
#include <glaze/json/generic.hpp>
#include <qcodex/asset_readers/ff24/provider.hpp>
#include <qcodex/asset_readers/iw_fastfile/physics_asset_layout.hpp>
#include <qcodex/asset_readers/iw_fastfile/physics_debug_layout.hpp>
#include <qcodex/asset_readers/iw_fastfile/physics_event_layout.hpp>
#include <qcodex/asset_readers/iw_fastfile/physics_fx_layout.hpp>
#include <qcodex/asset_readers/iw_fastfile/record_layout.hpp>
#include <qcodex/crypto/sha256.hpp>
#include <qcodex/serialization/values.hpp>
#include <algorithm>
#include <bit>
#include <charconv>
#include <format>

namespace qcodex::asset_readers::ff24 {
    namespace {
        using Value = glz::generic_sorted_u64;
        constexpr auto filename = "ff24-roots.toml";
        constexpr auto code = "invalid_ff24_root_layout";
        constexpr auto rawfile_name = "ff24-rawfile.toml";
        constexpr auto rawfile_code = "invalid_ff24_rawfile_layout";
        constexpr auto table_name = "ff24-stringtable.toml";
        constexpr auto table_code = "invalid_ff24_string_table_layout";
        constexpr auto model_name = "ff24-model.toml";
        constexpr auto model_code = "invalid_ff24_model_layout";
        constexpr auto animation_name = "ff24-xanim.toml";
        constexpr auto animation_code = "invalid_ff24_animation_layout";
        constexpr auto text_name = "ff24-text.toml";
        constexpr auto text_code = "invalid_ff24_text_layout";
        constexpr auto sound_name = "ff24-sndasset.toml";
        constexpr auto sound_code = "invalid_ff24_sound_layout";
        constexpr auto sound_tables_name = "ff24-sound-tables.toml";
        constexpr auto sound_tables_code = "invalid_ff24_sound_tables_layout";
        constexpr auto image_name = "ff24-image.toml";
        constexpr auto image_code = "invalid_ff24_image_layout";
        constexpr std::uint32_t payload_kinds[] = {52, 69, 70, 76, 85, 130, 143, 187, 206, 228, 244};

        const Value *member(const Value &value, std::string_view key) {
            return value.is_object() && value.contains(key) ? &value.at(key) : nullptr;
        }

        template<class T> bool integer(const Value &declaration, std::string_view key, T &output) {
            const auto *field = member(declaration, key);
            return field && serialization::read_integer_value(*field, output);
        }

        template<class T>
        bool optional_value(const Value &declaration, std::string_view key, std::optional<T> &output) {
            const auto *field = member(declaration, key);
            if (!field) {
                return true;
            }
            T value;
            if (!serialization::read_integer_value(*field, value)) {
                return false;
            }
            output = value;
            return true;
        }

        bool has_projection(const iw_fastfile::RecordLayout &layout,
            std::string_view group,
            std::initializer_list<std::string_view> fields) {
            const auto at = layout.projections.find(group);
            return at != layout.projections.end() && std::ranges::all_of(fields, [&](const auto field) {
                return std::ranges::find(at->second, field, &iw_fastfile::SourceWord::name) != at->second.end();
            });
        }

        bool parse_rawfile(
            const Value &document, native::serialization::rawfile::Layout &output, diagnostics::Failure &failure) {
            const auto *version = member(document, "schema_version");
            const auto *suffix = member(document, "plain_suffix_bytes");
            const auto *structures = member(document, "struct");
            std::uint32_t schema = 0;
            if (!version || !serialization::read_integer_value(*version, schema) || schema != 1 || !structures ||
                !suffix || !serialization::read_integer_value(*suffix, output.plain_suffix)) {
                failure = {rawfile_code, "Invalid FF24 RawFile structure or plain suffix length"};
                return false;
            }
            constexpr std::string_view children[] = {"payload_slot"};
            return iw_fastfile::RecordLayoutReader(*structures, rawfile_name, rawfile_code)
                .record("RawFile",
                    true,
                    children,
                    {{"registered_asset_key", 8},
                        {"storage_type_hash", 4},
                        {"compressed_payload_length", 4},
                        {"plain_payload_length", 4}},
                    output.record,
                    failure);
        }

        bool parse_string_table(
            const Value &document, native::serialization::string_table::Layout &out, diagnostics::Failure &failure) {
            namespace table = native::serialization::string_table;
            using table::column_children;
            using table::Encoding;
            using table::root_children;
            std::uint32_t version;
            const auto *structures = member(document, "struct");
            const auto *values = member(document, "value");
            const auto *display = member(document, "display_indices");
            if (!integer(document, "schema_version", version) || version != 1 || !structures || !values ||
                !values->is_object() || !display || !display->is_string() ||
                !integer(document, "column_alignment", out.column_alignment) ||
                !integer(document, "auxiliary_stride", out.auxiliary_stride) ||
                !integer(document, "auxiliary_alignment", out.auxiliary_alignment) ||
                !integer(document, "index_stride", out.index_stride) ||
                !integer(document, "index_alignment", out.index_alignment) ||
                !std::has_single_bit(out.column_alignment) || !std::has_single_bit(out.auxiliary_alignment) ||
                !std::has_single_bit(out.index_alignment) || !out.auxiliary_stride ||
                out.auxiliary_stride > native::serialization::source_range_limit || out.index_stride < 2 ||
                out.index_stride > native::serialization::source_range_limit) {
                failure = {table_code, "Invalid FF24 StringTable header"};
                return false;
            }
            out.display_indices = display->get_string();
            const auto index_slots = std::span(column_children).first<3>();
            if (std::ranges::find(index_slots, out.display_indices) == index_slots.end()) {
                failure = {table_code, "StringTable display_indices must name a declared index slot"};
                return false;
            }
            using ValueEncoding = std::pair<std::string_view, table::Value>;
            constexpr ValueEncoding encodings[] = {{"cstring", {8, Encoding::cstring}},
                {"i64", {8, Encoding::i64}},
                {"f32", {4, Encoding::f32}},
                {"bool", {1, Encoding::boolean}},
                {"symbol", {0, Encoding::symbol}}};
            for (const auto &[label, declaration] : values->get_object()) {
                std::uint32_t tag;
                const auto end = label.data() + label.size();
                const auto converted = std::from_chars(label.data(), end, tag);
                const auto *encoding = member(declaration, "encoding");
                std::size_t stride;
                if (converted.ec != std::errc{} || converted.ptr != end || tag >= out.values.size() ||
                    std::to_string(tag) != label || !integer(declaration, "stride", stride) || !encoding ||
                    !encoding->is_string()) {
                    failure = {table_code, std::format("Invalid StringTable tag {}", label)};
                    return false;
                }
                const auto choice = std::ranges::find(encodings, encoding->get_string(), &ValueEncoding::first);
                if (choice == std::end(encodings) ||
                    (choice->second.stride ? choice->second.stride != stride
                                           : stride != 1 && stride != 4 && stride != 8)) {
                    failure = {table_code, std::format("Invalid StringTable encoding for tag {}", tag)};
                    return false;
                }
                out.values[tag] = {stride, choice->second.encoding};
            }
            const iw_fastfile::RecordLayoutReader records{*structures, table_name, table_code};
            if (!records.record("StringTable",
                    true,
                    root_children,
                    {{"registered_asset_key", 8}, {"row_count", 4}},
                    out.root,
                    failure) ||
                !records.record("StringTableColumn", false, column_children, {{"tag", 1}}, out.column, failure)) {
                return false;
            }
            for (const auto name : root_children) {
                if (!records.array_count("StringTable", name, 4, out.root, failure)) {
                    return false;
                }
            }
            for (const auto name : column_children) {
                if (!records.array_count("StringTableColumn", name, 2, out.column, failure)) {
                    return false;
                }
            }
            return true;
        }

        bool parse_surface_layouts(const iw_fastfile::RecordLayoutReader &records,
            native::model_record::Layouts &out,
            diagnostics::Failure &failure) {
            using namespace native::model_record;
            constexpr std::string_view buffer_children[] = {"inline_data"};
            constexpr std::string_view blend_children[] = {"controls"};
            std::vector<iw_fastfile::RecordLayoutReader::Width> surface_widths = {{"rigid_count", 1},
                {"subdivision_count", 1},
                {"flags", 2},
                {"base_triangle_count", 2},
                {"base_cluster_count", 2},
                {"total_cluster_count", 2},
                {"base_vertex_count", 4},
                {"vertex_count", 4},
                {"triangle_count", 4},
                {"color_offset", 4},
                {"skin_byte_count", 4},
                {"position_scale", 4}};
            for (const auto name : skin_counts) {
                surface_widths.emplace_back(name, 2);
            }
            const std::span<const std::string_view> surface_words[] = {
                geometry_streams, extra_streams, bounds_center, bounds_extent};
            for (const auto fields : surface_words) {
                for (const auto name : fields) {
                    surface_widths.emplace_back(name, 4);
                }
            }
            if (!records.record("XSurf", false, surface_children, surface_widths, out.surface, failure) ||
                !records.record("SharedBuffer", true, buffer_children, {{"flags", 1}}, out.buffer, failure) ||
                !records.record("RigidGroup",
                    false,
                    {},
                    {{"joint", 2},
                        {"vertex_count", 2},
                        {"triangle_start", 2},
                        {"triangle_count", 2},
                        {"cluster_start", 2},
                        {"cluster_count", 2}},
                    out.rigid,
                    failure) ||
                !records.record("Subdivision",
                    true,
                    subdivision_children,
                    {{"additional_vertex_count", 4},
                        {"base_vertex_count", 4},
                        {"additional_triangle_count", 4},
                        {"base_triangle_count", 4},
                        {"additional_cluster_count", 2},
                        {"base_cluster_count", 2},
                        {"face_count", 4},
                        {"quad_count", 4},
                        {"vertex_count", 4},
                        {"fixed_vertex_record_count", 4},
                        {"normal_count", 4}},
                    out.subdivision,
                    failure) ||
                !records.record("RigidBounds",
                    false,
                    {},
                    {{"component_0", 2},
                        {"component_1", 2},
                        {"component_2", 2},
                        {"component_3", 2},
                        {"component_4", 2},
                        {"component_5", 2}},
                    out.rigid_bounds,
                    failure) ||
                !records.record("SurfaceBlendShape",
                    false,
                    blend_children,
                    {{"buffer_offset", 4},
                        {"byte_count", 4},
                        {"model_weight_count", 2},
                        {"control_bound", 2},
                        {blend_vertex_counts[0], 2},
                        {blend_vertex_counts[1], 2},
                        {blend_vertex_counts[2], 2}},
                    out.blend,
                    failure)) {
                return false;
            }
            for (const auto slot : {"rigid_groups", "subdivision", "rigid_bounds"}) {
                if (!records.array_count("XSurf", slot, 1, out.surface, failure)) {
                    return false;
                }
            }
            for (const auto slot : subdivision_children) {
                if (!records.array_count("Subdivision", slot, 4, out.subdivision, failure)) {
                    return false;
                }
            }
            return records.array_count("SharedBuffer", "inline_data", 4, out.buffer, failure) &&
                records.array_count("SurfaceBlendShape", "controls", 2, out.blend, failure);
        }

        bool read_model_children(
            const Value &structures, native::model_record::Layouts &out, diagnostics::Failure &failure) {
            using Child = native::model_record::ChildLayout;
            const auto &model = structures.at("XModel").at("fields");
            const auto &skeleton = structures.at("XModelSkeleton").at("fields");
            const auto reject = [&](std::string_view field) {
                failure = {model_code, std::format("Invalid FF24 model child layout for {}", field)};
                return false;
            };
            const auto read_array = [&](const Value &fields,
                                        const iw_fastfile::RecordLayout &owner,
                                        std::string_view field,
                                        Child &rule,
                                        std::size_t expected_alignment) {
                const auto *declaration = member(fields, field);
                std::size_t alignment;
                if (!declaration || !integer(*declaration, "alignment", alignment) || !std::has_single_bit(alignment) ||
                    alignment > expected_alignment) {
                    return reject(field);
                }
                rule.alignment_mask = alignment - 1;
                if (const auto *presence = member(*declaration, "presence")) {
                    if (!presence->is_boolean()) {
                        return reject(field);
                    }
                    rule.presence = presence->get_boolean();
                }
                const auto *count = member(*declaration, "count");
                if (count && count->is_string()) {
                    const auto found = owner.fields.find(count->get_string());
                    if (found == owner.fields.end()) {
                        return reject(field);
                    }
                    rule.count = Child::Count::field;
                    rule.count_width = found->second.width;
                } else if (const auto *role = member(*declaration, "count_role")) {
                    if (!role->is_string() || (role->get_string() != "children" && role->get_string() != "total")) {
                        return reject(field);
                    }
                    rule.count = role->get_string() == "children" ? Child::Count::children : Child::Count::total;
                } else if (member(*declaration, "fixed_count") &&
                    (!integer(*declaration, "fixed_count", rule.fixed_count) || !rule.fixed_count)) {
                    return reject(field);
                }
                if (rule.stride) {
                    if (const auto *element = member(*declaration, "element");
                        element && (!element->is_string() || element->get_string() != "XModelBaseMatrix")) {
                        return reject(field);
                    }
                } else if (!integer(*declaration, "stride", rule.stride) || !rule.stride ||
                    rule.stride > iw_fastfile::RecordLayoutReader::max_size) {
                    return reject(field);
                }
                return true;
            };
            const auto asset = [&](const Value &fields, std::string_view name, Child &rule) {
                const auto *declaration = member(fields, name);
                std::uint32_t kind;
                if (!declaration || !integer(*declaration, "kind", kind) || kind >= native::asset_types.size()) {
                    return reject(name);
                }
                rule.kind = kind;
                return true;
            };
            for (const auto name : {"ordinary_weight_mask",
                     "array_a0",
                     "material_weights",
                     "record_d8",
                     "materials",
                     "lods",
                     "skeleton"}) {
                auto &rule = out.model_assets.try_emplace(name).first->second;
                if (std::string_view(name) == "lods") {
                    rule.stride = out.lod.size;
                } else if (std::string_view(name) == "skeleton") {
                    rule.stride = out.skeletal.size;
                }
                if (!read_array(model, out.model, name, rule, 256)) {
                    return false;
                }
            }
            for (const auto name : {"scriptable", "material_animation", "materials"}) {
                if (!asset(model, name, out.model_assets.try_emplace(name).first->second)) {
                    return false;
                }
            }
            Child lod;
            if (!asset(structures.at("XModelLod").at("fields"), "surface_set", lod)) {
                return false;
            }
            out.lod_surface_kind = *lod.kind;
            for (const auto name : native::model_record::skeletal_children) {
                auto &rule = out.skeleton_assets.try_emplace(std::string(name)).first->second;
                if (name == "record_28" || name == "record_30") {
                    if (!asset(skeleton, name, rule)) {
                        return false;
                    }
                    continue;
                }
                if (name == "base_mat") {
                    rule.stride = out.base_matrix.size;
                }
                if (!read_array(skeleton, out.skeletal, name, rule, 256)) {
                    return false;
                }
            }
            if (out.skeleton_child("bone_identifiers").stride < out.identifier_width ||
                out.skeleton_child("parents").stride < 2 || out.skeleton_child("local_rotations").stride < 8 ||
                out.skeleton_child("local_translations").stride < 12 ||
                out.model_child("materials").stride < sizeof(std::uint64_t) || out.lod_surface_kind != 8 ||
                out.model_child("materials").kind != 11 ||
                out.model_child("ordinary_weight_mask").stride % sizeof(std::uint32_t)) {
                return reject("typed array");
            }
            return true;
        }

        bool parse_model(const Value &document, native::model_record::Layouts &out, diagnostics::Failure &failure) {
            using namespace native::model_record;
            std::uint32_t version;
            const auto *structures = member(document, "struct");
            if (!integer(document, "schema_version", version) || version != 1 || !structures ||
                !integer(document, "bone_identifier_width", out.identifier_width) || out.identifier_width != 4 ||
                !integer(document, "shared_external_mask", out.shared_external_mask) || !out.shared_external_mask) {
                failure = {model_code, "Invalid FF24 model schema or bone identifier width"};
                return false;
            }
            const iw_fastfile::RecordLayoutReader records{*structures, model_name, model_code};
            if (!records.record("XModel",
                    true,
                    model_children,
                    {{"registered_asset_key", 8},
                        {"material_surface_count", 2},
                        {"lod_count", 1},
                        {"image_count", 2},
                        {"count_18", 1},
                        {"conditional_lod_floor_13", 1},
                        {"flags_20", 4},
                        {"scale_28", 4}},
                    out.model,
                    failure) ||
                !records.record("XModelLod",
                    false,
                    lod_children,
                    {{"surf", 8},
                        {"distance_0", 4},
                        {"distance_1", 4},
                        {"distance_2", 4},
                        {"surface_count", 2},
                        {"surface_start", 2}},
                    out.lod,
                    failure) ||
                !records.record("XModelSkeleton",
                    false,
                    skeletal_children,
                    {{"ordinary_bone_count", 1},
                        {"root_count", 1},
                        {"count_02", 1},
                        {"count_03", 1},
                        {"indexed_count", 2},
                        {"extra_bone_count", 2}},
                    out.skeletal,
                    failure) ||
                !records.record("XModelBaseMatrix",
                    false,
                    {},
                    {{"rotation_0", 4},
                        {"rotation_1", 4},
                        {"rotation_2", 4},
                        {"rotation_3", 4},
                        {"translation_0", 4},
                        {"translation_1", 4},
                        {"translation_2", 4},
                        {"rotation_factor", 4}},
                    out.base_matrix,
                    failure) ||
                !records.record("XModelSurfs",
                    true,
                    surface_set_children,
                    {{"registered_asset_key", 8}, {"geometry_stream_key", 8}, {"surface_count", 2}},
                    out.surface_set,
                    failure)) {
                return false;
            }
            constexpr iw_fastfile::RecordLayoutReader::Width model_counts[] = {
                {"materials", 2}, {"lods", 1}, {"array_a0", 1}, {"material_weights", 2}, {"image_records", 2}};
            for (const auto &[name, width] : model_counts) {
                if (!records.array_count("XModel", name, width, out.model, failure)) {
                    return false;
                }
            }
            constexpr iw_fastfile::RecordLayoutReader::Width skeletal_counts[] = {{"indexed_u16", 2},
                {"indexed_12", 2},
                {"indexed_16", 2},
                {"indexed_u32", 2},
                {"array_38", 1},
                {"array_40", 1},
                {"ordinary_u8", 1}};
            for (const auto &[name, width] : skeletal_counts) {
                if (!records.array_count("XModelSkeleton", name, width, out.skeletal, failure)) {
                    return false;
                }
            }
            if (!records.array_count("XModelSurfs", "surfaces", 2, out.surface_set, failure) ||
                !read_model_children(*structures, out, failure)) {
                return false;
            }
            out.projection = {out.model.words,
                out.lod.words,
                out.skeletal.words,
                out.model.at("materials"),
                out.model.at("lods"),
                out.model.at("skeleton"),
                out.skeletal.at("parents"),
                out.skeletal.at("bone_identifiers"),
                out.skeletal.at("local_rotations"),
                out.skeletal.at("local_translations"),
                out.skeletal.at("base_mat"),
                11,
                8,
                out.identifier_width,
                out.model.at("material_weights"),
                true};
            out.projection.base_mat_words = out.base_matrix.words;
            return parse_surface_layouts(records, out, failure);
        }

        bool read_payload(const Value &declaration, std::size_t size, native::CountedPayload &out) {
            std::optional<std::uint32_t> extra_count;
            if (!integer(declaration, "at", out.slot) || !integer(declaration, "count_at", out.count_offset) ||
                !integer(declaration, "count_width", out.count_width) || !integer(declaration, "stride", out.stride) ||
                !integer(declaration, "alignment", out.alignment) ||
                !optional_value(declaration, "stream", out.stream) ||
                !optional_value(declaration, "extra_count", extra_count)) {
                return false;
            }
            if (const auto *signed_count = member(declaration, "signed_count")) {
                if (!signed_count->is_boolean()) {
                    return false;
                }
                out.signed_count = signed_count->get_boolean();
            }
            out.extra_count = extra_count.value_or(0);
            return out.slot <= size && 8 <= size - out.slot && out.count_offset <= size &&
                out.count_width <= size - out.count_offset && (out.count_width == 2 || out.count_width == 4) &&
                (!(out.extra_count || out.signed_count) || out.count_width == 4) && out.stride &&
                out.stride <= native::serialization::source_range_limit && std::has_single_bit(out.alignment) &&
                out.alignment <= native::serialization::source_range_limit && (!out.stream || *out.stream < 16);
        }

        bool parse_animation(const Value &document, native::xanim_layout::Layout &out, diagnostics::Failure &failure) {
            using namespace native::xanim_layout;
            unsigned version;
            const auto *structures = member(document, "struct");
            if (!structures || !integer(document, "schema_version", version) || version != 1 ||
                !integer(document, "byte_frame_limit", out.byte_frame_limit) || !out.byte_frame_limit ||
                out.byte_frame_limit > 256 ||
                !integer(document, "constant_last_key_index", out.constant_last_key_index) ||
                !integer(document, "script_parameter_tag", out.script_parameter_tag) ||
                !integer(document, "notify_alignment", out.notify_alignment) ||
                !std::has_single_bit(out.notify_alignment) || out.notify_alignment > 4096 ||
                !integer(document, "parameter_alignment", out.parameter_alignment) ||
                !std::has_single_bit(out.parameter_alignment) || out.parameter_alignment > 4096 ||
                !integer(document, "external_mask", out.external_mask) || !out.external_mask) {
                failure = {animation_code, "Invalid FF24 animation layout version, frame limit or storage mask"};
                return false;
            }
            const iw_fastfile::RecordLayoutReader records{*structures, animation_name, animation_code};
            std::vector<iw_fastfile::RecordLayoutReader::Width> root_widths = {{"registered_asset_key", 8},
                {"framerate", 4},
                {"seconds_reciprocal", 4},
                {"byte_pool_count", 4},
                {"short_pool_count", 2},
                {"int_pool_count", 2},
                {"numframes", 2},
                {"channel_count", 2},
                {"mapping_count", 2},
                {"bitmap_bit_count", 4},
                {"stream_flags", 1},
                {"stream_flags_word", 4},
                {"byte_5c", 1},
                {"byte_pool_start", 4},
                {"short_pool_start", 4},
                {"int_pool_start", 4}};
            for (const auto field : channel_classes) {
                root_widths.emplace_back(field, 2);
            }
            std::vector<iw_fastfile::RecordLayoutReader::Width> primary_widths;
            for (const auto field : primary_partitions) {
                primary_widths.emplace_back(field, 2);
            }
            constexpr std::string_view notify_children[] = {"parameters"};
            constexpr std::string_view stream_children[] = {"resident_bytes"};
            constexpr std::string_view sampled_children[] = {"samples"};
            if (!records.record("XAnim", true, children, root_widths, out.root, failure) ||
                !records.record("Notify",
                    false,
                    notify_children,
                    {{"script_string_index", 4}, {"normalized_frame", 4}, {"backlink", 4}, {"flags", 4}},
                    out.notify,
                    failure) ||
                !records.record("NotifyParameter", false, {}, {{"tag", 4}, {"value", 4}}, out.parameter, failure) ||
                !records.record("StreamRecord",
                    false,
                    stream_children,
                    {{"resource_key", 8}, {"word_08", 4}},
                    out.stream,
                    failure) ||
                !records.record("DeltaTracks", false, delta_children, {}, out.delta, failure) ||
                !records.record("PrimaryChannels", false, primary_children, primary_widths, out.primary, failure) ||
                !records.record("DeltaTrackPrefix",
                    false,
                    {},
                    {{"last_key_index", 2}, {"compact_samples", 1}},
                    out.delta_prefix,
                    failure) ||
                !records.record("DynamicTranslation",
                    false,
                    sampled_children,
                    {{translation_mins[0], 4},
                        {translation_mins[1], 4},
                        {translation_mins[2], 4},
                        {translation_scale[0], 4},
                        {translation_scale[1], 4},
                        {translation_scale[2], 4}},
                    out.dynamic_translation,
                    failure) ||
                !records.record("DynamicRotation", false, sampled_children, {}, out.dynamic_rotation, failure) ||
                !records.record("ConstantTranslation",
                    false,
                    {},
                    {{delta_values[0], 4}, {delta_values[1], 4}, {delta_values[2], 4}},
                    out.constant_tracks[0],
                    failure) ||
                !records.record("ConstantRotation2D",
                    false,
                    {},
                    {{delta_values[0], 2}, {delta_values[1], 2}},
                    out.constant_tracks[1],
                    failure) ||
                !records.record("ConstantRotation3D",
                    false,
                    {},
                    {{delta_values[0], 2}, {delta_values[1], 2}, {delta_values[2], 2}, {delta_values[3], 2}},
                    out.constant_tracks[2],
                    failure)) {
                return false;
            }
            const iw_fastfile::RecordLayoutReader::Width counted[] = {{"bone_identifiers", 2},
                {"notifications", 1},
                {"frame_indices", 4},
                {"secondary_identifiers", 2},
                {"short_offsets", 1},
                {"byte_offsets", 1},
                {"channel_bitmap", 4},
                {"stream_records", 1}};
            for (const auto &[slot, width] : counted) {
                if (!records.array_count("XAnim", slot, width, out.root, failure)) {
                    return false;
                }
            }
            for (const auto slot : primary_children) {
                if (!records.array_count("PrimaryChannels", slot, 2, out.primary, failure)) {
                    return false;
                }
            }
            if (!has_projection(out.stream, "external", {"resource_key", "word_08"})) {
                failure = {animation_code, "FF24 stream records require both external field projections"};
                return false;
            }
            return records.array_count("Notify", "parameters", 4, out.notify, failure) &&
                records.array_count("StreamRecord", "resident_bytes", 4, out.stream, failure);
        }

        bool parse_text(const Value &document, native::TextLayouts &out, diagnostics::Failure &failure) {
            unsigned version;
            const auto *structures = member(document, "struct");
            if (!structures || !integer(document, "schema_version", version) || version != 1 ||
                !integer(document, "string_alignment", out.string_alignment) ||
                !integer(document, "key_value_alignment", out.key_value_alignment) ||
                !std::has_single_bit(out.string_alignment) || !std::has_single_bit(out.key_value_alignment) ||
                out.string_alignment > native::serialization::source_range_limit ||
                out.key_value_alignment > native::serialization::source_range_limit) {
                failure = {text_code, "Invalid FF24 text schema or row alignment"};
                return false;
            }
            const iw_fastfile::RecordLayoutReader records{*structures, text_name, text_code};
            constexpr std::string_view value[] = {"value"};
            constexpr std::string_view strings[] = {"strings"};
            constexpr std::string_view pairs[] = {"pairs"};
            constexpr iw_fastfile::RecordLayoutReader::Width key = {"registered_asset_key", 8};
            return records.record("Localize", true, value, {key}, out.localize, failure) &&
                records.record("NetConstStrings", true, strings, {key}, out.netconststrings, failure) &&
                records.record("KeyValuePairs", true, pairs, {key}, out.keyvaluepairs, failure) &&
                records.record("StringRow", false, value, {}, out.string_row, failure) &&
                records.record("KeyValueRow", false, value, {}, out.key_value_row, failure) &&
                records.array_count("NetConstStrings", "strings", 4, out.netconststrings, failure) &&
                records.array_count("KeyValuePairs", "pairs", 4, out.keyvaluepairs, failure);
        }

        bool parse_sound(const Value &document, native::sndasset::Layout &out, diagnostics::Failure &failure) {
            unsigned version;
            const auto *structures = member(document, "struct");
            if (!structures || !integer(document, "schema_version", version) || version != 1 ||
                !integer(document, "max_stream_padding", out.max_stream_padding) ||
                out.max_stream_padding > native::serialization::source_range_limit ||
                !integer(document, "preload_alignment", out.preload_alignment) ||
                !std::has_single_bit(out.preload_alignment) ||
                !integer(document, "backing_alignment", out.backing_alignment) ||
                !std::has_single_bit(out.backing_alignment) ||
                !integer(document, "backing_inline_mask", out.backing_inline_mask) || !out.backing_inline_mask ||
                !integer(document, "opus_selector", out.opus_selector) ||
                !integer(document, "procedural_selector", out.procedural_selector) ||
                !integer(document, "reverb_selector", out.reverb_selector) ||
                !integer(document, "empty_selector", out.empty_selector) ||
                !integer(document, "resident_token", out.resident_token)) {
                failure = {sound_code, "Invalid FF24 sound schema, alignment or codec selector"};
                return false;
            }
            std::array selectors{out.opus_selector, out.procedural_selector, out.reverb_selector, out.empty_selector};
            std::ranges::sort(selectors);
            if (std::ranges::adjacent_find(selectors) != selectors.end()) {
                failure = {sound_code, "FF24 sound codec selectors must be distinct"};
                return false;
            }
            const iw_fastfile::RecordLayoutReader records{*structures, sound_name, sound_code};
            if (!records.record("SndAsset",
                    true,
                    native::sndasset::children,
                    {{"registered_asset_key", 8},
                        {"resident_key_or_inline_descriptor", 8},
                        {"resident_length", 4},
                        {"resident_flags", 4},
                        {"external_stream_key", 8},
                        {"resident_pcm_prefix_bytes", 4},
                        {"seek_table_bytes", 4},
                        {"encoded_audio_bytes", 4},
                        {"sample_frames", 4},
                        {"sample_rate_hz", 4},
                        {"codec_selector", 1},
                        {"channel_count", 1}},
                    out.root,
                    failure) ||
                !records.array_count("SndAsset", "inline_preload", 4, out.root, failure) ||
                !records.record("ResidentOpusWrapper",
                    false,
                    {},
                    {{"reserved_zero", 8}, {"payload_token", 8}, {"payload_length", 4}},
                    out.resident_wrapper,
                    failure)) {
                return false;
            }
            if (!has_projection(out.root, "resident_inline", {"resident_length", "resident_flags"})) {
                failure = {sound_code, "FF24 sound requires both inline resident fields"};
                return false;
            }
            return true;
        }

        bool parse_sound_globals(const Value &document,
            const iw_fastfile::RecordLayoutReader &records,
            native::SoundTableLayouts &out,
            diagnostics::Failure &failure) {
            const auto *globals = member(document, "global");
            const auto *options = member(document, "global_options");
            const auto aligned = [](const Value &table, std::string_view field, std::size_t &alignment) {
                return integer(table, field, alignment) && alignment <= 4096 && std::has_single_bit(alignment);
            };
            if (!globals || !globals->is_object() || globals->get_object().size() != 14 || !options ||
                !aligned(*options, "name_array_alignment", out.name_array_alignment) ||
                !aligned(*options, "name_index_alignment", out.name_index_alignment)) {
                failure = {sound_tables_code, "Invalid FF24 global sound table declarations"};
                return false;
            }
            const auto &name_children = native::sound_name_children;
            const auto &value_children = native::sound_value_children;
            if (!records.record("SoundNameRow", false, name_children, {}, out.name_row, failure) ||
                !records.record("SoundNameValueRow", false, value_children, {}, out.name_value, failure) ||
                !records.record("SoundNameIndex", false, {}, {}, out.name_index, failure) ||
                !records.record("SoundNamePointer", false, {}, {{"string", 8}}, out.name_pointer, failure) ||
                !records.record("SoundKey", false, {}, {}, out.name_key, failure)) {
                return false;
            }
            for (const auto field : std::span{name_children}.subspan(3)) {
                if (!records.array_count("SoundNameRow", field, 4, out.name_row, failure)) {
                    return false;
                }
            }
            for (const auto field : std::span{value_children}.subspan(1)) {
                if (!records.array_count("SoundNameValueRow", field, 4, out.name_value, failure)) {
                    return false;
                }
            }
            for (std::uint32_t kind = 22; kind <= 36; ++kind) {
                if (kind == 29) {
                    continue;
                }
                const auto *definition = member(*globals, std::to_string(kind));
                const auto *name = definition ? member(*definition, "record") : nullptr;
                const auto *arrays = definition ? member(*definition, "arrays") : nullptr;
                if (!name || !name->is_string() || !arrays || !arrays->is_object() || arrays->get_object().empty()) {
                    failure = {
                        sound_tables_code, std::format("Missing FF24 sound table root or arrays for kind {}", kind)};
                    return false;
                }
                auto &global = out.globals.try_emplace(kind).first->second;
                global.name = name->get_string();
                std::vector<std::string_view> children;
                for (const auto &[field, array_definition] : arrays->get_object()) {
                    const auto *row = member(array_definition, "row");
                    const auto *read_names = member(array_definition, "read_names");
                    native::SoundTableLayouts::Array array;
                    array.field = field;
                    array.read_names = read_names && read_names->is_boolean() && read_names->get_boolean();
                    if (!row || !row->is_string() || !aligned(array_definition, "alignment", array.alignment) ||
                        !optional_value(array_definition, "target_kind", array.target_kind) ||
                        (array.target_kind && *array.target_kind >= native::asset_types.size()) ||
                        (read_names && !read_names->is_boolean()) ||
                        (array.read_names && (row->get_string() != "SoundNameRow" || array.target_kind))) {
                        failure = {
                            sound_tables_code, std::format("Invalid FF24 sound table array {}.{}", global.name, field)};
                        return false;
                    }
                    if (array.read_names) {
                        array.row = &out.name_row;
                    } else {
                        const auto [layout, added] = out.global_rows.try_emplace(row->get_string());
                        if (added && !records.record(layout->first, false, {}, {}, layout->second, failure)) {
                            return false;
                        }
                        array.row = &layout->second;
                    }
                    if (array.target_kind) {
                        const auto *asset = member(array_definition, "asset_field");
                        const auto slot = asset && asset->is_string() ? array.row->fields.find(asset->get_string())
                                                                      : array.row->fields.end();
                        if (slot == array.row->fields.end() || slot->second.width != 8 || slot->second.padding) {
                            failure = {sound_tables_code, "FF24 sound table asset array lacks a valid slot"};
                            return false;
                        }
                        array.asset_offset = slot->second.offset;
                    }
                    children.push_back(field);
                    global.arrays.push_back(std::move(array));
                }
                if (!records.record(global.name, true, children, {}, global.root, failure)) {
                    return false;
                }
                for (const auto field : children) {
                    if (!records.array_count(global.name, field, 4, global.root, failure)) {
                        return false;
                    }
                }
            }
            return true;
        }

        bool parse_sound_tables(const Value &document, native::SoundTableLayouts &out, diagnostics::Failure &failure) {
            const auto *structures = member(document, "struct");
            const auto *matrices = member(document, "speaker_matrix");
            unsigned version;
            if (!structures || !matrices || !matrices->is_object() || matrices->get_object().empty() ||
                !integer(document, "schema_version", version) || version != 1) {
                failure = {sound_tables_code, "Invalid FF24 fixed sound table declarations"};
                return false;
            }
            const iw_fastfile::RecordLayoutReader records{*structures, sound_tables_name, sound_tables_code};
            constexpr iw_fastfile::RecordLayoutReader::Width key = {"registered_asset_key", 8};
            if (!records.record("MaterialSfxTable", true, {}, {key}, out.material_sfx, failure) ||
                !records.record(
                    "SpeakerMap", true, {}, {key, {"fixed_coefficients_gate", 1}}, out.speaker_map, failure) ||
                !records.record("SpeakerVector", false, {}, {}, out.speaker_vector, failure) ||
                !records.record("SpeakerCoefficient", false, {}, {{"gain", 4}}, out.speaker_coefficient, failure) ||
                !records.record("SurfaceInfo", true, {}, {}, out.surface_info, failure) ||
                !records.record("SurfaceInfoRow", false, {}, {}, out.surface_row, failure) ||
                !records.record("SoundEvent", true, {}, {key}, out.sound_event, failure) ||
                !records.record("SoundMasterPreset", true, {}, {key}, out.master_preset, failure)) {
                return false;
            }
            const auto array = [&](const iw_fastfile::RecordLayout &layout, std::string_view name, std::size_t stride) {
                const auto field = layout.fields.find(name);
                return field != layout.fields.end() && !field->second.padding && !(field->second.width % stride);
            };
            if (!array(out.material_sfx, "surface_sound_alias_keys", 8) ||
                !array(out.surface_info, "records", out.surface_row.size) ||
                !array(out.speaker_map, "geometric_inputs", out.speaker_vector.size)) {
                failure = {sound_tables_code, "An inline sound table field is missing or misaligned for its record"};
                return false;
            }
            const auto projection = out.speaker_map.projections.find("fixed_coefficients");
            if (projection == out.speaker_map.projections.end()) {
                failure = {sound_tables_code, "Missing FF24 speaker coefficient projection"};
                return false;
            }
            for (const auto &[name, columns] : matrices->get_object()) {
                std::size_t outputs;
                const auto field = std::ranges::find(projection->second, name, &iw_fastfile::SourceWord::name);
                const auto stride = out.speaker_coefficient.size;
                if (field == projection->second.end() || field->alignment_padding ||
                    !serialization::read_integer_value(columns, outputs) || !outputs ||
                    outputs > field->width / stride || field->width % (outputs * stride)) {
                    failure = {sound_tables_code, std::format("Invalid FF24 speaker matrix {}", name)};
                    return false;
                }
                out.matrices.push_back({name, outputs});
            }
            return parse_sound_globals(document, records, out, failure);
        }

        bool parse_image(const Value &document, native::ImageLayout &out, diagnostics::Failure &failure) {
            const auto *structures = member(document, "struct");
            auto &wire = out.coordinates;
            unsigned version;
            if (!structures || !integer(document, "schema_version", version) || version != 1 ||
                !integer(document, "streamed_mask", wire.streamed_mask) || !wire.streamed_mask ||
                !integer(document, "palette_mask", out.palette_mask) || !out.palette_mask ||
                !integer(document, "independent_mips_mask", wire.independent_mips_mask) ||
                !wire.independent_mips_mask || !integer(document, "dimension_mask", wire.dimension_mask) ||
                !wire.dimension_mask || !integer(document, "volume_dimension", wire.volume_dimension) ||
                !wire.volume_dimension || !integer(document, "array_dimension", wire.array_dimension) ||
                !wire.array_dimension || wire.volume_dimension == wire.array_dimension ||
                (wire.dimension_mask & wire.volume_dimension) != wire.volume_dimension ||
                (wire.dimension_mask & wire.array_dimension) != wire.array_dimension ||
                !integer(document, "resident_stream", out.resident_stream) || out.resident_stream >= 16 ||
                !integer(document, "resident_alignment", out.resident_alignment) ||
                !std::has_single_bit(out.resident_alignment) ||
                !integer(document, "stream_table_alignment", out.stream_table_alignment) ||
                !std::has_single_bit(out.stream_table_alignment) ||
                out.resident_alignment > native::serialization::source_range_limit ||
                out.stream_table_alignment > native::serialization::source_range_limit) {
                failure = {image_code, "Invalid FF24 image schema, flags, stream or alignment"};
                return false;
            }
            constexpr std::string_view bit_names[] = {"stream_width_bits",
                "stream_height_bits",
                "stream_extent_bits",
                "stream_mip_bits",
                "stream_independent_mip_bits"};
            unsigned total = 0;
            for (std::size_t index = 0; index < wire.stream_bits.size(); ++index) {
                auto &width = wire.stream_bits[index];
                if (!integer(document, bit_names[index], width) || !width || width > 32) {
                    failure = {image_code, "Invalid FF24 image stream field width"};
                    return false;
                }
                if (index < 4) {
                    total += width;
                }
            }
            if (total != 64 || wire.stream_bits[4] > wire.stream_bits[3]) {
                failure = {image_code, "FF24 image stream field widths must describe one packed u64"};
                return false;
            }
            const iw_fastfile::RecordLayoutReader records{*structures, image_name, image_code};
            if (!records.record("Image",
                    true,
                    native::image_children,
                    {{"registered_asset_key", 8},
                        {"flags", 4},
                        {"width", 2},
                        {"height", 2},
                        {"depth", 2},
                        {"array_layers", 2},
                        {"decal_channel_metadata", 4},
                        {"internal_format", 1},
                        {"mip_count", 1}},
                    out.root,
                    failure) ||
                !records.array_count("Image", "palette", 2, out.root, failure) ||
                !records.array_count("Image", "resident_data", 4, out.root, failure) ||
                !records.array_count("Image", "stream_table", 1, out.root, failure) ||
                !records.record(
                    "ImageStream", false, {}, {{"resource_key", 8}, {"packed_extent", 8}}, out.stream, failure)) {
                return false;
            }
            wire.root_size = out.root.size;
            wire.stream_stride = out.stream.size;
            wire.asset_key = out.root.at("registered_asset_key");
            wire.flags = out.root.at("flags");
            wire.resident_bytes = out.root.count_at("resident_data");
            wire.width = out.root.at("width");
            wire.height = out.root.at("height");
            wire.depth = out.root.at("depth");
            wire.array_layers = out.root.at("array_layers");
            wire.internal_format = out.root.at("internal_format");
            wire.mip_count = out.root.at("mip_count");
            wire.stream_count = out.root.count_at("stream_table");
            wire.stream_key = out.stream.at("resource_key");
            wire.packed_extent = out.stream.at("packed_extent");
            for (std::size_t index = 0; index < wire.source_slots.size(); ++index) {
                wire.source_slots[index] = out.root.at(native::image_children[index]);
            }
            return true;
        }

        constexpr auto material_name = "ff24-material.toml";

        bool parse_material(const Value &document, native::MaterialLayout &layout, diagnostics::Failure &failure) {
            constexpr auto code = "invalid_ff24_material_layout";
            const auto *structures = member(document, "struct");
            constexpr std::string_view alignments[] = {
                "image_binding_alignment", "image_alignment", "constant_index_alignment", "constant_value_alignment"};
            std::uint32_t version;
            if (!structures || !integer(document, "schema_version", version) || version != 1 ||
                !integer(document, "decal_selector", layout.decal_selector)) {
                failure = {code, "Invalid FF24 material declaration"};
                return false;
            }
            for (std::size_t i = 0; i < layout.alignments.size(); ++i) {
                auto &alignment = layout.alignments[i];
                if (!integer(document, alignments[i], alignment) || alignment > 4096 ||
                    !std::has_single_bit(alignment)) {
                    failure = {code, "Invalid FF24 material child alignment"};
                    return false;
                }
            }
            const iw_fastfile::RecordLayoutReader reader{*structures, material_name, code};
            if (!reader.record("Material",
                    true,
                    native::material_children,
                    {{"registered_asset_key", 8}, {"technique_selector", 4}, {"descriptor_index", 4}},
                    layout.root,
                    failure) ||
                !reader.record("ImageBinding",
                    false,
                    {},
                    {{"binding_key", 1}, {"image_slot_index", 1}},
                    layout.image_binding,
                    failure) ||
                !reader.record("ImageReference", false, {}, {{"asset", 8}}, layout.image, failure) ||
                !reader.record("ConstantIndex", false, {}, {{"index", 2}}, layout.constant_index, failure) ||
                !reader.record("ConstantValue", false, {}, {{"value", 16}}, layout.value, failure)) {
                return false;
            }
            for (const auto child : std::span{native::material_children}.subspan(1)) {
                if (!reader.array_count("Material", child, 1, layout.root, failure)) {
                    return false;
                }
            }
            if (layout.root.at("registered_asset_key") != 0) {
                failure = {code, "FF24 material key must occupy the native identity slot"};
                return false;
            }
            layout.coordinates = {layout.root.size, layout.root.at("descriptor_index")};
            for (std::size_t i = 0; i < layout.coordinates.counts.size(); ++i) {
                layout.coordinates.counts[i] = layout.root.count_at(native::material_children[i + 1]);
            }
            return true;
        }

        constexpr auto shaders_name = "ff24-shaders.toml";

        bool parse_shaders(const Value &document, native::ShaderLayouts &layout, diagnostics::Failure &failure) {
            constexpr auto shader_code = "invalid_ff24_shader_layout";
            const auto *structures = member(document, "struct");
            const auto alignment = [&](std::string_view field, std::size_t &value) {
                return integer(document, field, value) && std::has_single_bit(value) && value <= 4096;
            };
            std::uint32_t version;
            if (!structures || !integer(document, "schema_version", version) || version != 1 ||
                !alignment("record_alignment", layout.record_alignment) ||
                !alignment("pointer_table_alignment", layout.pointer_table_alignment) ||
                !alignment("payload_alignment", layout.payload_alignment) ||
                !alignment("technique_alignment", layout.technique_alignment) ||
                !alignment("shader_alignment", layout.shader_alignment) ||
                !alignment("resident_alignment", layout.resident_alignment) ||
                !alignment("wrapper_alignment", layout.wrapper_alignment) ||
                !integer(document, "resident_mask", layout.resident_mask) ||
                !std::has_single_bit(layout.resident_mask)) {
                failure = {shader_code, "Invalid FF24 shader declaration or alignment"};
                return false;
            }
            const iw_fastfile::RecordLayoutReader reader{*structures, shaders_name, shader_code};
            if (!(reader.record("ComputeShader",
                      true,
                      native::compute_shader_children,
                      {{"registered_asset_key", 8}},
                      layout.compute,
                      failure) &&
                    reader.array_count("ComputeShader", "variants", 4, layout.compute, failure) &&
                    reader.record("LibraryShader",
                        true,
                        native::library_shader_children,
                        {{"registered_asset_key", 8}},
                        layout.library,
                        failure) &&
                    reader.array_count("LibraryShader", "records", 4, layout.library, failure) &&
                    reader.array_count("LibraryShader", "payload", 4, layout.library, failure) &&
                    reader.record(
                        "ComputeVariant", false, native::shader_record_children, {}, layout.compute_record, failure) &&
                    reader.array_count("ComputeVariant", "payload", 4, layout.compute_record, failure) &&
                    reader.record(
                        "LibraryRecord", false, native::shader_record_children, {}, layout.library_record, failure) &&
                    reader.array_count("LibraryRecord", "payload", 4, layout.library_record, failure) &&
                    reader.record("ShaderRecordSlot", false, {}, {{"record", 8}}, layout.record_slot, failure))) {
                return false;
            }
            if (!reader.record("TechSet",
                    true,
                    native::techset_children,
                    {{"registered_asset_key", 8}, {"mask_0_63", 8}, {"mask_64_127", 8}},
                    layout.techset,
                    failure) ||
                !reader.record("TechniqueSlot", false, {}, {{"record", 8}}, layout.technique_slot, failure) ||
                !reader.record("Technique",
                    false,
                    native::technique_children,
                    {{"pipeline_variant_columns", 1},
                        {"argument_group_a", 1},
                        {"argument_group_b", 1},
                        {"argument_group_c", 1},
                        {"argument_group_d", 1},
                        {"argument_group_e", 1},
                        {"argument_count", 1},
                        {"raster_state", 8},
                        {"blend_state", 8}},
                    layout.technique,
                    failure) ||
                !reader.record("Shader",
                    true,
                    native::shader_descriptor_children,
                    {{"registered_asset_key", 8}, {"bytecode_declared", 4}, {"bytecode_flags", 4}, {"stream_key", 8}},
                    layout.shader,
                    failure) ||
                !reader.record("ShaderWrapper", false, {}, {{"bytecode_size", 8}}, layout.wrapper, failure) ||
                !reader.array_count("Shader", "bytecode", 4, layout.shader, failure)) {
                return false;
            }
            for (const auto name : {"pipeline_entries", "variant_rows", "arguments"}) {
                if (!reader.array_count("Technique", name, 1, layout.technique, failure)) {
                    return false;
                }
            }
            constexpr std::string_view row_names[] = {
                "TechniquePipelineEntry", "TechniquePipelineDefaults", "TechniqueVariantRow", "TechniqueArgument"};
            constexpr std::string_view row_alignments[] = {"pipeline_entries_alignment",
                "pipeline_defaults_alignment",
                "variant_rows_alignment",
                "arguments_alignment"};
            for (std::size_t index = 0; index < layout.technique_rows.size(); ++index) {
                if (!alignment(row_alignments[index], layout.technique_row_alignments[index])) {
                    failure = {shader_code, "Invalid FF24 technique array alignment"};
                    return false;
                }
                if (!reader.record(row_names[index], false, {}, {}, layout.technique_rows[index], failure)) {
                    return false;
                }
            }
            layout.shader_coordinates = {layout.shader.size,
                layout.shader.at("registered_asset_key"),
                layout.shader.at("bytecode_declared"),
                layout.shader.at("stream_key")};
            layout.technique_coordinates = {layout.technique.size,
                layout.technique.at("raster_state"),
                layout.technique.at("blend_state"),
                {layout.technique.at("argument_group_a"),
                    layout.technique.at("argument_group_b"),
                    layout.technique.at("argument_group_c"),
                    layout.technique.at("argument_group_d"),
                    layout.technique.at("argument_group_e"),
                    layout.technique.at("argument_count")}};
            return true;
        }

        constexpr auto physics_library_name = "ff24-physics-library.toml";

        bool parse_physics_library(
            const Value &document, native::physics_library::Layout &layout, diagnostics::Failure &failure) {
            using namespace native::physics_library;
            constexpr auto library_code = "invalid_ff24_physics_library_layout";
            const auto *structures = member(document, "struct");
            const auto *branches = member(document, "branch");
            const auto *order = member(document, "selector_order");
            std::uint32_t version;
            if (!structures || !branches || !order || !order->is_array() ||
                order->get_array().size() != layout.selector_order.size() ||
                !integer(document, "schema_version", version) || version != 1 ||
                !integer(document, "payload_alignment", layout.payload_alignment) ||
                !std::has_single_bit(layout.payload_alignment) || layout.payload_alignment > 4096) {
                failure = {library_code, "Invalid FF24 physics library schema, selector order or alignment"};
                return false;
            }
            const iw_fastfile::RecordLayoutReader reader{*structures, physics_library_name, library_code};
            constexpr std::string_view children[] = {"payload"};
            if (!reader.record("PhysicsLibrary",
                    true,
                    children,
                    {{"registered_asset_key", 8},
                        {"material", 1},
                        {"body_quality", 1},
                        {"motion_properties", 1},
                        {"reflection_type", 1}},
                    layout.root,
                    failure) ||
                !reader.array_count("PhysicsLibrary", "payload", 4, layout.root, failure)) {
                return false;
            }
            std::array<bool, std::size(selector_fields)> seen{};
            for (std::size_t index = 0; index < layout.selector_order.size(); ++index) {
                const auto &field = order->get_array()[index];
                const auto found = field.is_string() ? std::ranges::find(selector_fields, field.get_string())
                                                     : std::end(selector_fields);
                if (found == std::end(selector_fields) || seen[found - std::begin(selector_fields)]) {
                    failure = {library_code, "FF24 physics library selector order must list each branch once"};
                    return false;
                }
                const auto branch = static_cast<std::size_t>(found - std::begin(selector_fields));
                seen[branch] = true;
                layout.selector_order[index] = branch;
            }
            for (std::size_t index = 0; index < layout.lists.size(); ++index) {
                const auto *branch = member(*branches, selector_fields[index]);
                const auto string_field = [&](std::string_view name, std::string &out, bool optional = false) {
                    const auto *field = branch ? member(*branch, name) : nullptr;
                    if (!field) {
                        return optional;
                    }
                    if (!field->is_string() || field->get_string().empty()) {
                        return false;
                    }
                    out = field->get_string();
                    return true;
                };
                auto &list = layout.lists[index];
                if (!string_field("root", list.root) || !string_field("values", list.values) ||
                    !string_field("names", list.names, true) || !string_field("crc32s", list.crc32s) ||
                    !string_field("entry_type", list.entry_type)) {
                    failure = {library_code, "Invalid FF24 TAG0 library list mapping"};
                    return false;
                }
            }
            return true;
        }

        bool parse(const Value &document, RootLayouts &output, diagnostics::Failure &failure) {
            const auto *version = member(document, "schema_version");
            const auto *roots = member(document, "root");
            std::uint32_t schema = 0;
            if (!version || !serialization::read_integer_value(*version, schema) || schema != 1 || !roots ||
                !roots->is_object() || roots->get_object().size() != output.roots.size()) {
                failure = {code, "ff24-roots.toml must list each native kind exactly once"};
                return false;
            }
            struct TypedRoot {
                std::size_t kind;
                std::string_view name;
                const iw_fastfile::RecordLayout *layout;
            };
            const TypedRoot typed_roots[] = {{0, "PhysicsLibrary", &output.physics_library->root},
                {1, "EventAsset", &output.physics_events->root},
                {2, "EventAsset", &output.physics_events->root},
                {3, "PhysicsAsset", &output.physics_asset->root},
                {140, "RagdollAsset", &output.physics_asset->ragdoll.root},
                {4, "PhysicsFxPipeline", &output.physics_fx->pipeline},
                {5, "PhysicsFxShape", &output.physics_fx->shape},
                {6, "PhysicsDebugData", &output.physics_debug->root},
                {7, "XAnim", &output.animation->root},
                {8, "XModelSurfs", &output.model->surface_set},
                {9, "XModel", &output.model->model},
                {11, "Material", &output.material->root},
                {12, "ComputeShader", &output.shaders->compute},
                {14, "LibraryShader", &output.shaders->library},
                {15, "Shader", &output.shaders->shader},
                {16, "Shader", &output.shaders->shader},
                {17, "Shader", &output.shaders->shader},
                {18, "Shader", &output.shaders->shader},
                {20, "TechSet", &output.shaders->techset},
                {21, "Image", &output.image->root},
                {29, "SurfaceInfo", &output.sound_tables->surface_info},
                {59, "Localize", &output.text->localize},
                {68, "RawFile", &output.rawfile->record},
                {71, "StringTable", &output.string_table->root},
                {75, "NetConstStrings", &output.text->netconststrings},
                {115, "ScriptBundle", &output.script->root},
                {122, "KeyValuePairs", &output.text->keyvaluepairs},
                {188, "SoundEvent", &output.sound_tables->sound_event},
                {193, "SndAsset", &output.sound->root},
                {200, "MaterialSfxTable", &output.sound_tables->material_sfx},
                {217, "SpeakerMap", &output.sound_tables->speaker_map},
                {245, "SoundMasterPreset", &output.sound_tables->master_preset}};
            for (std::size_t kind = 0; kind < output.roots.size(); ++kind) {
                auto &layout = output.roots[kind];
                const auto *definition = member(*roots, std::to_string(kind));
                layout.name = native::asset_types[kind].name;
                if (const auto *fixed = definition ? member(*definition, "fixed_body") : nullptr) {
                    if (!fixed->is_boolean() || !fixed->get_boolean() || member(*definition, "payload")) {
                        failure = {code, std::format("Invalid FF24 fixed body declaration for kind {}", kind)};
                        return false;
                    }
                    layout.fixed_body = true;
                }
                if (const auto *sound = output.sound_tables->global(static_cast<std::uint32_t>(kind))) {
                    const auto *record = definition ? member(*definition, "record") : nullptr;
                    if (!record || !record->is_string() || record->get_string() != sound->name || layout.fixed_body ||
                        !optional_value(*definition, "fixed_key", layout.fixed_key) || !layout.fixed_key) {
                        failure = {
                            code, std::format("FF24 global sound kind {} requires its record and fixed key", kind)};
                        return false;
                    }
                    layout.size = sound->root.size;
                    layout.child_stream = sound->root.child_stream;
                    continue;
                }
                const auto typed = std::ranges::find(typed_roots, kind, &TypedRoot::kind);
                if (typed != std::end(typed_roots)) {
                    const auto &record_layout = *typed->layout;
                    const auto *record = definition ? member(*definition, "record") : nullptr;
                    if (!record || !record->is_string() || record->get_string() != typed->name ||
                        (layout.fixed_body && !record_layout.read_order.empty())) {
                        failure = {code, std::format("FF24 kind {} must reference the {} record", kind, typed->name)};
                        return false;
                    }
                    layout.size = record_layout.size;
                    if (kind == 29) {
                        if (!optional_value(*definition, "fixed_key", layout.fixed_key) || !layout.fixed_key) {
                            failure = {code, "FF24 SoundSurfaceInfo requires its registered fixed key"};
                            return false;
                        }
                    } else {
                        layout.key_offset = record_layout.at("registered_asset_key");
                    }
                    layout.child_stream = record_layout.child_stream;
                    if (kind == 9) {
                        layout.name_offset = record_layout.at("name");
                    }
                    continue;
                }
                if (const auto *name = definition ? member(*definition, "record") : nullptr) {
                    const auto record =
                        name->is_string() ? output.structured.find(name->get_string()) : output.structured.end();
                    if (record == output.structured.end() || !record->second.root || layout.fixed_body) {
                        failure = {code, std::format("Invalid FF24 configuration root for kind {}", kind)};
                        return false;
                    }
                    const auto &record_layout = record->second.layout;
                    const auto key = record_layout.fields.find("registered_asset_key");
                    if (const auto *name_field = member(*definition, "name_field")) {
                        const auto *slot =
                            name_field->is_string() ? record->second.child(name_field->get_string()) : nullptr;
                        if (member(*definition, "name_at") || !slot ||
                            slot->action != native::serialization::StructuredAction::cstring) {
                            failure = {code, std::format("Invalid FF24 configuration name field for kind {}", kind)};
                            return false;
                        }
                        layout.name_offset = slot->offset;
                    } else if (!optional_value(*definition, "name_at", layout.name_offset)) {
                        failure = {code, std::format("Invalid FF24 configuration name offset for kind {}", kind)};
                        return false;
                    }
                    if (layout.name.empty() || !native::asset_types[kind].registered_key ||
                        key == record_layout.fields.end() || key->second.width != 8 || key->second.padding ||
                        (layout.name_offset &&
                            (*layout.name_offset > record_layout.size ||
                                8 > record_layout.size - *layout.name_offset))) {
                        failure = {code, std::format("Invalid FF24 configuration root identity for kind {}", kind)};
                        return false;
                    }
                    layout.structured = &record->second;
                    layout.size = record_layout.size;
                    layout.key_offset = key->second.offset;
                    layout.child_stream = record_layout.child_stream;
                    continue;
                }
                const auto *size = definition ? member(*definition, "size") : nullptr;
                if (!size || !qcodex::serialization::read_integer_value(*size, layout.size) || !layout.size ||
                    layout.size > native::serialization::source_range_limit ||
                    !optional_value(*definition, "name_at", layout.name_offset) ||
                    !optional_value(*definition, "key_at", layout.key_offset) ||
                    !optional_value(*definition, "fixed_key", layout.fixed_key)) {
                    failure = {code, std::format("Invalid fixed FF24 root for kind {}", kind)};
                    return false;
                }
                for (const auto offset : {layout.name_offset, layout.key_offset}) {
                    if (offset && (*offset > layout.size || 8 > layout.size - *offset)) {
                        failure = {code, std::format("FF24 kind {} identity slot exceeds its root", kind)};
                        return false;
                    }
                }
                const auto *payload = member(*definition, "payload");
                const auto takes_payload = std::ranges::find(payload_kinds, kind) != std::end(payload_kinds);
                if (takes_payload != (payload != nullptr) ||
                    (payload && !read_payload(*payload, layout.size, layout.payload.emplace()))) {
                    failure = {code, std::format("Invalid counted payload for FF24 kind {}", kind)};
                    return false;
                }
            }
            for (const auto [kind, name] :
                std::initializer_list<std::pair<std::size_t, std::string_view>>{{10, "Mayhem"},
                    {54, "GradingClut"},
                    {55, "FogSpline"},
                    {56, "AnimClass"},
                    {57, "PlayerAnim"},
                    {58, "Gesture"},
                    {60, "Attachment"},
                    {61, "Weapon"},
                    {65, "AIType"},
                    {66, "Character"},
                    {80, "StreamingInfo"},
                    {86, "Suit"},
                    {87, "SuitAnimPackage"},
                    {92, "AnimPackage"},
                    {100, "AIAnimSet"},
                    {116, "BlendSpace2D"},
                    {134, "EffectMapZone"},
                    {148, "WaterSystem"},
                    {159, "WaterVisibility"},
                    {163, "WeaponBlueprint"},
                    {164, "AttachmentBlueprint"},
                    {220, "OperatorList"},
                    {221, "Operator"},
                    {222, "OperatorSkin"}}) {
                const auto *record = output.roots[kind].structured;
                if (!record || record->name != name) {
                    failure = {code, std::format("FF24 kind {} must reference the {} record", kind, name)};
                    return false;
                }
            }
            for (const auto kind : {60, 61}) {
                if (!output.roots[kind].name_offset) {
                    failure = {code, std::format("FF24 kind {} requires its configured name field", kind)};
                    return false;
                }
            }
            return true;
        }
    }

    std::shared_ptr<const RootLayouts> load_root_layouts(
        const std::filesystem::path &config, const std::filesystem::path &executable_directory) {
        auto result = std::make_shared<RootLayouts>();
        std::string text, rawfile_text, table_text, model_text, animation_text, text_records, sound_text,
            sound_tables_text, physics_text, physics_debug_text, physics_asset_text, physics_library_text,
            physics_fx_text, image_text, material_text, shaders_text, structured_text, script_text;
        Value document, rawfile_document, table_document, model_document, animation_document, text_document,
            sound_document, sound_tables_document, image_document, material_document, shaders_document,
            physics_library_document;
        auto rawfile = std::make_shared<native::serialization::rawfile::Layout>();
        if (!iw_fastfile::read_layout_document(
                config, executable_directory, rawfile_name, rawfile_text, rawfile_document, result->failure) ||
            !parse_rawfile(rawfile_document, *rawfile, result->failure)) {
            return result;
        }
        result->rawfile = std::move(rawfile);
        auto table = std::make_shared<native::serialization::string_table::Layout>();
        if (!iw_fastfile::read_layout_document(
                config, executable_directory, table_name, table_text, table_document, result->failure) ||
            !parse_string_table(table_document, *table, result->failure)) {
            return result;
        }
        result->string_table = std::move(table);
        auto model = std::make_shared<native::model_record::Layouts>();
        if (!iw_fastfile::read_layout_document(
                config, executable_directory, model_name, model_text, model_document, result->failure) ||
            !parse_model(model_document, *model, result->failure)) {
            return result;
        }
        result->model = std::move(model);
        auto animation = std::make_shared<native::xanim_layout::Layout>();
        if (!iw_fastfile::read_layout_document(
                config, executable_directory, animation_name, animation_text, animation_document, result->failure) ||
            !parse_animation(animation_document, *animation, result->failure)) {
            return result;
        }
        result->animation = std::move(animation);
        auto text_layouts = std::make_shared<native::TextLayouts>();
        if (!iw_fastfile::read_layout_document(
                config, executable_directory, text_name, text_records, text_document, result->failure) ||
            !parse_text(text_document, *text_layouts, result->failure)) {
            return result;
        }
        result->text = std::move(text_layouts);
        auto sound = std::make_shared<native::sndasset::Layout>();
        if (!iw_fastfile::read_layout_document(
                config, executable_directory, sound_name, sound_text, sound_document, result->failure) ||
            !parse_sound(sound_document, *sound, result->failure)) {
            return result;
        }
        result->sound = std::move(sound);
        auto sound_tables = std::make_shared<native::SoundTableLayouts>();
        if (!iw_fastfile::read_layout_document(config,
                executable_directory,
                sound_tables_name,
                sound_tables_text,
                sound_tables_document,
                result->failure) ||
            !parse_sound_tables(sound_tables_document, *sound_tables, result->failure)) {
            return result;
        }
        result->sound_tables = std::move(sound_tables);
        auto events = std::make_shared<iw_fastfile::PhysicsEventLayouts>();
        if (!iw_fastfile::read_physics_event_layouts(
                config, executable_directory, "ff24-physics-events.toml", physics_text, *events, result->failure)) {
            return result;
        }
        if (events->alignment > native::serialization::source_range_limit || events->sound_target != 200 ||
            events->visual_target != 62) {
            result->failure = {
                "invalid_physics_event_layout", "Mismatched FF24 physics rule dependencies or alignment"};
            return result;
        }
        result->physics_events = std::move(events);
        auto physics_debug = std::make_shared<iw_fastfile::PhysicsDebugLayouts>();
        if (!iw_fastfile::read_physics_debug_layouts(config,
                executable_directory,
                "ff24-physics-debug.toml",
                true,
                physics_debug_text,
                *physics_debug,
                result->failure)) {
            return result;
        }
        result->physics_debug = std::move(physics_debug);
        auto physics_asset = std::make_shared<iw_fastfile::PhysicsAssetLayouts>();
        if (!iw_fastfile::read_physics_asset_layouts(config,
                executable_directory,
                "ff24-physics-asset.toml",
                false,
                physics_asset_text,
                *physics_asset,
                result->failure)) {
            return result;
        }
        if (physics_asset->sound_target != 1 || physics_asset->visual_target != 2 ||
            physics_asset->effect_target != 62) {
            result->failure = {"invalid_physics_asset_layout", "Mismatched FF24 collision event or effect kinds"};
            return result;
        }
        result->physics_asset = std::move(physics_asset);
        auto physics_library = std::make_shared<native::physics_library::Layout>();
        if (!iw_fastfile::read_layout_document(config,
                executable_directory,
                physics_library_name,
                physics_library_text,
                physics_library_document,
                result->failure) ||
            !parse_physics_library(physics_library_document, *physics_library, result->failure)) {
            return result;
        }
        result->physics_library = std::move(physics_library);
        auto physics_fx = std::make_shared<iw_fastfile::PhysicsFxLayouts>();
        if (!iw_fastfile::read_physics_fx_layouts(
                config, executable_directory, "ff24-physics-fx.toml", physics_fx_text, *physics_fx, result->failure)) {
            return result;
        }
        if (physics_fx->sound_target != 200 || !physics_fx->payload.inline_sdk_marker.empty()) {
            result->failure = {
                "invalid_physics_fx_layout", "The FF24 shape requires its material SFX type and TAG0 item layout"};
            return result;
        }
        result->physics_fx = std::move(physics_fx);
        auto image = std::make_shared<native::ImageLayout>();
        if (!iw_fastfile::read_layout_document(
                config, executable_directory, image_name, image_text, image_document, result->failure) ||
            !parse_image(image_document, *image, result->failure)) {
            return result;
        }
        result->image = std::move(image);
        auto material = std::make_shared<native::MaterialLayout>();
        if (!iw_fastfile::read_layout_document(
                config, executable_directory, material_name, material_text, material_document, result->failure) ||
            !parse_material(material_document, *material, result->failure)) {
            return result;
        }
        result->material = std::move(material);
        auto shaders = std::make_shared<native::ShaderLayouts>();
        if (!iw_fastfile::read_layout_document(
                config, executable_directory, shaders_name, shaders_text, shaders_document, result->failure) ||
            !parse_shaders(shaders_document, *shaders, result->failure)) {
            return result;
        }
        result->shaders = std::move(shaders);
        auto script = std::make_shared<native::serialization::ScriptLayouts>();
        if (!native::serialization::load_script_layouts(
                config, executable_directory, script_text, *script, result->failure)) {
            return result;
        }
        result->script = std::move(script);
        if (!native::serialization::load_structured_layouts(
                config, executable_directory, *result->script, structured_text, result->structured, result->failure)) {
            return result;
        }
        if (iw_fastfile::read_layout_document(
                config, executable_directory, filename, text, document, result->failure) &&
            parse(document, *result, result->failure) &&
            native::serialization::validate_model_auxiliary_layouts(result->roots[102].structured,
                result->roots[103].structured,
                result->roots[106].structured,
                result->roots[110].structured,
                result->failure)) {
            text.push_back('\0');
            text.append(rawfile_text);
            text.push_back('\0');
            text.append(table_text);
            text.push_back('\0');
            text.append(model_text);
            text.push_back('\0');
            text.append(animation_text);
            text.push_back('\0');
            text.append(text_records);
            text.push_back('\0');
            text.append(sound_text);
            text.push_back('\0');
            text.append(sound_tables_text);
            text.push_back('\0');
            text.append(physics_text);
            text.push_back('\0');
            text.append(physics_debug_text);
            text.push_back('\0');
            text.append(physics_asset_text);
            text.push_back('\0');
            text.append(physics_library_text);
            text.push_back('\0');
            text.append(physics_fx_text);
            text.push_back('\0');
            text.append(image_text);
            text.push_back('\0');
            text.append(material_text);
            text.push_back('\0');
            text.append(shaders_text);
            text.push_back('\0');
            text.append(structured_text);
            text.push_back('\0');
            text.append(script_text);
            crypto::sha256(std::as_bytes(std::span{text}), result->revision, result->failure);
        }
        return result;
    }

    bool validate_root_layouts(const RootLayouts &layouts, diagnostics::Failure &failure) {
        if (layouts.failure.code.empty()) {
            return true;
        }
        failure = layouts.failure;
        return false;
    }
}
