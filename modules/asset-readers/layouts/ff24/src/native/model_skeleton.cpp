#include "model_record.hpp"
#include <qcodex/asset_readers/model/encoding.hpp>
#include <qcodex/measurement/scope.hpp>
#include <qcodex/localization/message.hpp>
#include "model_skeleton.hpp"
#include "model_cloth.hpp"
#include "model_geometry.hpp"
#include "material_record.hpp"
#include "serialization/structured_model_auxiliary.hpp"
#include <qcodex/animation/animation.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <map>
#include <format>
#include <bit>
#include <qcodex/serialization/cbor.hpp>
template<> struct glz::meta<qcodex::asset_readers::ff24::native::ReferenceSkeletonCoordinates> {
    using T = qcodex::asset_readers::ff24::native::ReferenceSkeletonCoordinates;
    static constexpr auto value = glz::object("header_size",
        &T::header_size,
        "ordinary",
        &T::ordinary,
        "roots",
        &T::roots,
        "extra",
        &T::extra,
        "parent_slot",
        &T::parent_slot,
        "matrix_stride",
        &T::matrix_stride,
        "rotation",
        &T::rotation,
        "translation",
        &T::translation,
        "factor",
        &T::factor);
};
template<> struct glz::meta<qcodex::asset_readers::ff24::native::ReferenceSkeletonSnapshot> {
    using T = qcodex::asset_readers::ff24::native::ReferenceSkeletonSnapshot;
    static constexpr auto value = glz::object("header",
        &T::header,
        "identifiers",
        &T::identifiers,
        "parents",
        &T::parents,
        "reference",
        &T::reference,
        "rotations",
        &T::rotations,
        "translations",
        &T::translations,
        "auxiliary",
        &T::auxiliary,
        "translation_scale_bits",
        &T::translation_scale_bits,
        "attachment_bones",
        &T::attachment_bones,
        "attachment_translations",
        &T::attachment_translations,
        "attachment_rotations",
        &T::attachment_rotations,
        "attachment_identifiers",
        &T::attachment_identifiers,
        "model_header",
        &T::model_header,
        "blend_shape_header",
        &T::blend_shape_header,
        "scalar_channel_header",
        &T::scalar_channel_header,
        "source_layout",
        &T::source_layout);
    static constexpr bool requires_key(std::string_view key, bool) {
        return key == "header" || key == "reference";
    }
};
namespace qcodex::asset_readers::ff24::native {
    namespace {
        bool read_auxiliary_arrays(const serialization::Memory &memory,
            std::size_t at,
            std::uint32_t kind,
            std::span<const std::string_view> names,
            AuxiliaryBoneSnapshot &output,
            diagnostics::Failure &failure);

        bool auxiliary_array_size(ByteSpan header,
            const serialization::StructuredField &field,
            std::size_t &size,
            diagnostics::Failure &failure) {
            std::size_t count = 0;
            for (std::size_t byte = 0; byte < field.count_width; ++byte) {
                count |= std::size_t(header[field.count_offset + byte]) << (byte * 8);
            }
            if (field.count_width < sizeof(count) && count > SIZE_MAX / field.stride) {
                failure = {"invalid_content", "FF24 auxiliary array extent exceeds the source range"};
                return false;
            }
            size = count * field.stride;
            return true;
        }
    }

    bool read_cloth_source(const serialization::Memory &memory,
        std::size_t at,
        AuxiliaryBoneSnapshot &output,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        if (stop.stop_requested()) {
            failure = diagnostics::cancellation_failure();
            return false;
        }
        const auto &layout = *memory.root_layout(110).structured;
        ByteSpan header;
        std::uint64_t key;
        if (!memory.bytes(at, layout.layout.size, header, failure) ||
            !u64(header, layout.layout.at("registered_asset_key"), key, failure)) {
            return false;
        }
        AuxiliaryBoneSnapshot result;
        if (!read_auxiliary_arrays(memory, at, 110, serialization::cloth_arrays, result, failure)) {
            return false;
        }
        if (key >> 63) {
            failure = {"missing_dependency", "FF24 cloth source preparation requires its actual real definition"};
            return false;
        }
        ClothSourceSnapshot source;
        if (!material_name(memory, at + layout.child("root_text")->offset, source.root_text, failure)) {
            return false;
        }
        const auto &sets = *layout.child("binding_sets");
        const auto &text_rows = *layout.child("text_rows");
        const auto &bindings = *sets.element->child("bindings");
        const auto &values = *bindings.element->child("values");
        const auto &set_bytes = result.arrays[1];
        const auto &text_bytes = result.arrays[2];
        std::optional<std::size_t> outer, records;
        if (!memory.resolve(at + sets.offset, set_bytes.size(), outer, failure) ||
            !memory.resolve(at + text_rows.offset, text_bytes.size(), records, failure)) {
            return false;
        }
        for (std::size_t offset = 0; offset < set_bytes.size(); offset += sets.stride) {
            if (stop.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            const auto row_at = *outer + offset;
            const auto row = ByteSpan(set_bytes).subspan(offset, sets.stride);
            std::size_t extent;
            if (!auxiliary_array_size(row, bindings, extent, failure)) {
                return false;
            }
            ClothBindingSetSnapshot set;
            set.header.assign(row.begin(), row.end());
            Bytes inner_headers;
            std::optional<std::size_t> inner;
            if (!material_array(memory, row_at + bindings.offset, extent, inner_headers, failure) ||
                !memory.resolve(row_at + bindings.offset, extent, inner, failure)) {
                return false;
            }
            for (std::size_t binding = 0; binding < inner_headers.size(); binding += bindings.stride) {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                const auto binding_header = ByteSpan(inner_headers).subspan(binding, bindings.stride);
                std::size_t value_bytes;
                if (!auxiliary_array_size(binding_header, values, value_bytes, failure)) {
                    return false;
                }
                ClothBindingSnapshot saved;
                saved.header.assign(binding_header.begin(), binding_header.end());
                if (!material_array(memory, *inner + binding + values.offset, value_bytes, saved.values, failure)) {
                    return false;
                }
                set.bindings.push_back(std::move(saved));
            }
            source.binding_sets.push_back(std::move(set));
        }
        const auto text_slot = text_rows.element->child("text")->offset;
        for (std::size_t offset = 0; offset < text_bytes.size(); offset += text_rows.stride) {
            if (stop.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            std::optional<std::string> text;
            if (!material_name(memory, *records + offset + text_slot, text, failure)) {
                return false;
            }
            source.record24_texts.push_back(std::move(text));
        }
        if (stop.stop_requested()) {
            failure = diagnostics::cancellation_failure();
            return false;
        }
        model_cloth::SourceDocument document;
        if (!model_cloth::read_source(result.arrays.front(), document, failure, stop)) {
            return false;
        }
        ClothTagSourceSummary summary;
        summary.types = document.types.size() - 1;
        summary.items = document.items.size() - 1;
        summary.patches = document.patches.size();
        summary.instances = document.instances;
        summary.primitive_views = document.primitive_views;
        summary.cloths = document.cloths.size();
        for (const auto &cloth : document.cloths) {
            summary.states += cloth.states.size();
            for (const auto &state : cloth.states) {
                summary.state_operations += state.operators.size();
            }
        }
        source.tag_source = summary;
        result.cloth_source = std::move(source);
        output = std::move(result);
        return true;
    }

    bool decode_reference_skeleton(ByteSpan bytes, ReferenceSkeletonSnapshot &output, diagnostics::Failure &failure) {
        ReferenceSkeletonSnapshot candidate;
        constexpr glz::opts options{.format = glz::CBOR,
            .error_on_unknown_keys = false,
            .skip_null_members = false,
            .error_on_missing_keys = true};
        const auto error = glz::read<options>(candidate, bytes);
        if (error) {
            failure = {"invalid_content", glz::format_error(error, bytes)};
            return false;
        }
        if (error.count != bytes.size()) {
            failure = {"invalid_content", "Trailing bytes in native reference skeleton snapshot"};
            return false;
        }
        output = std::move(candidate);
        return true;
    }
    namespace {
        bool read_auxiliary_arrays(const serialization::Memory &memory,
            std::size_t at,
            std::uint32_t kind,
            std::span<const std::string_view> names,
            AuxiliaryBoneSnapshot &output,
            diagnostics::Failure &failure) {
            const auto &layout = *memory.root_layout(kind).structured;
            ByteSpan header;
            std::uint64_t key;
            if (!memory.bytes(at, layout.layout.size, header, failure) ||
                !u64(header, layout.layout.at("registered_asset_key"), key, failure)) {
                return false;
            }
            AuxiliaryBoneSnapshot result;
            result.kind = kind;
            result.key = std::format("{:016x}", key);
            result.header.assign(header.begin(), header.end());
            for (const auto name : names) {
                const auto &field = *layout.child(name);
                std::size_t extent;
                if (!auxiliary_array_size(header, field, extent, failure) ||
                    !material_array(memory, at + field.offset, extent, result.arrays.emplace_back(), failure)) {
                    return false;
                }
            }
            output = std::move(result);
            return true;
        }

        /// @brief 解码已选择的参数布局；浮点数按原坐标核验并保留原始读序。
        bool procedural_parameters(ByteSpan row,
            const serialization::StructuredField &field,
            ProceduralBoneRule &rule,
            diagnostics::Failure &failure) {
            using serialization::ProceduralParameter;
            const auto *branch = field.alternative(rule.source_selector);
            const auto kind = serialization::procedural_parameter(branch);
            if (kind == ProceduralParameter::opaque || kind == ProceduralParameter::response) {
                rule.operation = OpaqueProceduralParameters{rule.source_selector};
                return true;
            }
            const auto bytes = row.subspan(field.offset, branch->layout.size);
            const auto floats = [&](std::string_view name, std::span<float> values) {
                const auto offset = branch->layout.at(name);
                for (std::size_t component = 0; component < values.size(); ++component) {
                    const auto at = offset + component * sizeof(float);
                    if (!model_geometry::f32(bytes, at, values[component], failure)) {
                        return false;
                    }
                    if (!std::isfinite(values[component])) {
                        failure = {"invalid_content",
                            std::format("FF24 procedural record {} selector {} has a nonfinite parameter at +{}",
                                rule.ordinal,
                                rule.source_selector,
                                field.offset + at)};
                        return false;
                    }
                }
                return true;
            };
            const auto scalar = [&](std::string_view name, float &value) {
                return floats(name, std::span<float>(&value, 1));
            };
            const auto distance = [&](ProceduralDistance &parameters) {
                parameters.smoothing = bytes[branch->layout.at("smoothing")];
                return floats("point_a", parameters.point_a) && floats("point_b", parameters.point_b) &&
                    scalar("scale", parameters.scale) && scalar("bias", parameters.bias);
            };
            switch (kind) {
            case ProceduralParameter::position_mix: {
                ProceduralPositionMix parameters;
                if (!scalar("weight", parameters.weight) || !floats("reference_addend", parameters.reference_addend) ||
                    !floats("point_a", parameters.point_a) || !floats("point_b", parameters.point_b) ||
                    !floats("preserve", parameters.preserve)) {
                    return false;
                }
                rule.operation = parameters;
                break;
            }
            case ProceduralParameter::rotation_mix: {
                ProceduralRotationMix parameters;
                if (!floats("post_rotation", parameters.post_rotation) || !floats("preserve", parameters.preserve) ||
                    !scalar("weight", parameters.weight)) {
                    return false;
                }
                rule.operation = parameters;
                break;
            }
            case ProceduralParameter::aim: {
                ProceduralAim parameters;
                if (!floats("point", parameters.point) || !floats("alignment_axis", parameters.alignment_axis) ||
                    !floats("reference_axis", parameters.reference_axis) || !floats("preserve", parameters.preserve) ||
                    !floats("auxiliary_direction", parameters.auxiliary_direction) ||
                    !u32(bytes, branch->layout.at("direction_mode"), parameters.direction_mode, failure)) {
                    return false;
                }
                rule.operation = parameters;
                break;
            }
            case ProceduralParameter::distance_position: {
                ProceduralDistancePosition parameters;
                if (!floats("offset_a", parameters.offset_a) || !floats("offset_b", parameters.offset_b) ||
                    !distance(parameters.distance)) {
                    return false;
                }
                rule.operation = parameters;
                break;
            }
            case ProceduralParameter::distance_rotation: {
                ProceduralDistanceRotation parameters;
                if (!floats("rotation_a", parameters.rotation_a) || !floats("rotation_b", parameters.rotation_b) ||
                    !distance(parameters.distance)) {
                    return false;
                }
                rule.operation = parameters;
                break;
            }
            default:
                break;
            }
            return true;
        }

        /// @brief 沿响应分支的本地绑定取得原始点数据，保留无符号计数乘积。
        bool procedural_response(const serialization::Memory &memory,
            std::size_t row_at,
            ByteSpan row,
            const serialization::StructuredField &field,
            ProceduralBoneRule &rule,
            diagnostics::Failure &failure) {
            const auto &branch = *field.alternative(rule.source_selector);
            for (const auto name : serialization::procedural_response_slots) {
                const auto &channel = *branch.child(name);
                ProceduralResponsePoints points;
                points.row = rule.ordinal;
                points.channel = static_cast<std::uint32_t>(rule.response_points.size());
                if (!u64(row, field.offset + channel.count_offset, points.declared_count, failure)) {
                    return false;
                }
                const auto bytes = static_cast<std::size_t>(points.declared_count * channel.stride);
                std::optional<std::size_t> target;
                if (!memory.resolve(row_at + field.offset + channel.offset, bytes, target, failure)) {
                    return false;
                }
                points.present = target.has_value();
                if (target) {
                    ByteSpan input;
                    if (!memory.bytes(*target, bytes, input, failure)) {
                        return false;
                    }
                    points.values.assign(input.begin(), input.end());
                }
                rule.response_points.push_back(std::move(points));
            }
            return true;
        }
    }

    bool read_dynamic_bone_source(const serialization::Memory &memory,
        std::size_t at,
        AuxiliaryBoneSnapshot &output,
        diagnostics::Failure &failure) {
        return read_auxiliary_arrays(memory, at, 103, serialization::dynamic_bone_arrays, output, failure);
    }

    bool read_procedural_bones(const serialization::Memory &memory,
        std::size_t at,
        ProceduralBones &operation_output,
        diagnostics::Failure &failure,
        std::stop_token stop,
        AuxiliaryBoneSnapshot *original_source) {
        AuxiliaryBoneSnapshot source;
        if (!read_auxiliary_arrays(memory, at, 102, serialization::procedural_bone_arrays, source, failure)) {
            return false;
        }
        ProceduralBones result;
        const auto &layout = *memory.root_layout(102).structured;
        if (!u64(source.header, layout.layout.at("registered_asset_key"), result.key, failure)) {
            return false;
        }
        if (result.key >> 63) {
            failure = {"dependency_resolution_required", "FF24 procedural bones are an external placeholder"};
            return false;
        }
        result.header = source.header;
        result.secondary_rows = source.arrays[1];
        result.auxiliary_keys = source.arrays[3];
        const auto &identifiers = *layout.child("identifiers");
        const auto &identifier_bytes = source.arrays[2];
        result.identifiers.reserve(identifier_bytes.size() / identifiers.stride);
        for (std::size_t offset = 0; offset < identifier_bytes.size(); offset += identifiers.stride) {
            std::uint32_t identifier;
            if (!u32(identifier_bytes, offset + identifiers.element->layout.at("value"), identifier, failure)) {
                return false;
            }
            result.identifiers.push_back(identifier);
        }
        const auto &rows = *layout.child("rules");
        const auto &row_layout = rows.element->layout;
        const auto &parameters = *rows.element->child("parameters");
        const auto &row_bytes = source.arrays.front();
        const auto rule_count = row_bytes.size() / rows.stride;
        std::optional<std::size_t> source_rows;
        result.rules.reserve(rule_count);
        for (std::size_t index = 0; index < rule_count; ++index) {
            if (stop.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            const auto offset = index * rows.stride;
            const auto row = ByteSpan(row_bytes).subspan(offset, rows.stride);
            std::uint16_t target;
            if (!model_geometry::u16(row, row_layout.at("target"), target, failure)) {
                return false;
            }
            if (target >= result.identifiers.size()) {
                failure = {"invalid_content",
                    std::format("FF24 procedural record {} target index {} exceeds {} declared identifiers",
                        index,
                        target,
                        result.identifiers.size())};
                return false;
            }
            ProceduralBoneRule rule;
            rule.ordinal = static_cast<std::uint32_t>(index);
            rule.target_identifier = result.identifiers[target];
            rule.source_flag5 = row[row_layout.at("source_flag5")];
            rule.source_selector = row[parameters.selector_offset];
            rule.raw_row.assign(row.begin(), row.end());
            const auto inputs = row_layout.at("input_identifiers");
            for (std::size_t input = 0; input < rule.input_identifiers.size(); ++input) {
                if (!u32(row, inputs + input * sizeof(std::uint32_t), rule.input_identifiers[input], failure)) {
                    return false;
                }
            }
            if (!procedural_parameters(row, parameters, rule, failure)) {
                return false;
            }
            if (serialization::procedural_parameter(parameters.alternative(rule.source_selector)) ==
                serialization::ProceduralParameter::response) {
                if (!source_rows && !memory.resolve(at + rows.offset, row_bytes.size(), source_rows, failure)) {
                    return false;
                }
                if (!source_rows) {
                    failure = {"invalid_content", "FF24 response input has no original procedural row"};
                    return false;
                }
                if (!procedural_response(memory, *source_rows + offset, row, parameters, rule, failure)) {
                    return false;
                }
                if (original_source) {
                    if (!source.response_points) {
                        source.response_points.emplace();
                    }
                    source.response_points->insert(
                        source.response_points->end(), rule.response_points.begin(), rule.response_points.end());
                }
            }
            result.rules.push_back(std::move(rule));
        }
        if (original_source) {
            *original_source = std::move(source);
        }
        operation_output = std::move(result);
        return true;
    }

    bool model_skeleton(const serialization::Memory &memory,
        std::size_t model,
        std::optional<asset::SkeletonData> &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) {
        QCODEX_MEASURE_SCOPE(Model::Skeleton);
        using namespace model_geometry;
        const auto &layouts = memory.model_layouts();
        const auto &root_layout = layouts.model;
        const auto &skeleton_layout = layouts.skeletal;
        const auto &matrix = layouts.base_matrix;
        const auto parent_stride = layouts.skeleton_child("parents").stride;
        const auto rotation_stride = layouts.skeleton_child("local_rotations").stride;
        const auto translation_stride = layouts.skeleton_child("local_translations").stride;
        const auto identifier_stride = layouts.skeleton_child("bone_identifiers").stride;
        ReferenceSkeletonCoordinates coordinates{.header_size = skeleton_layout.size,
            .ordinary = skeleton_layout.at("ordinary_bone_count"),
            .roots = skeleton_layout.at("root_count"),
            .extra = skeleton_layout.at("extra_bone_count"),
            .parent_slot = skeleton_layout.at("parents"),
            .matrix_stride = matrix.size,
            .factor = matrix.at("rotation_factor")};
        for (std::size_t axis = 0; axis < coordinates.rotation.size(); ++axis) {
            coordinates.rotation[axis] = matrix.at(std::format("rotation_{}", axis));
        }
        for (std::size_t axis = 0; axis < coordinates.translation.size(); ++axis) {
            coordinates.translation[axis] = matrix.at(std::format("translation_{}", axis));
        }
        std::optional<std::size_t> at;
        if (!memory.resolve(model + root_layout.at("skeleton"), skeleton_layout.size, at, operation_failure)) {
            return false;
        }
        if (!at) {
            operation_output = std::optional<asset::SkeletonData>{};
            return true;
        }
        qcodex::asset_readers::ff24::native::ByteSpan header;
        if (!memory.bytes(*at, skeleton_layout.size, header, operation_failure)) {
            return false;
        }
        const auto ordinary = std::size_t(header[skeleton_layout.at("ordinary_bone_count")]);
        const auto declared_roots = std::size_t(header[skeleton_layout.at("root_count")]);
        std::uint16_t read_1;
        if (!u16(header, skeleton_layout.at("extra_bone_count"), read_1, operation_failure)) {
            return false;
        }
        const auto total = ordinary + read_1;
        std::uint64_t parent_pointer;
        if (!u64(header, skeleton_layout.at("parents"), parent_pointer, operation_failure)) {
            return false;
        }
        // 48d10b0的NULL父表分支对ordinary子项和启用client项写00FF无父槽。
        // ordinary=0/root=0的真实变体因此是独立client根；不补造ordinary骨或外部父链。
        const bool client_roots = !ordinary && !declared_roots && read_1 && !parent_pointer;
        const auto roots = client_roots ? total : declared_roots;
        if (!roots || (!client_roots && roots > ordinary) || total > 65536) {
            ByteSpan model_header;
            std::uint64_t key;
            if (!memory.bytes(model, root_layout.at("registered_asset_key") + 8, model_header, operation_failure) ||
                !u64(model_header, root_layout.at("registered_asset_key"), key, operation_failure)) {
                return false;
            }
            std::string parent_context;
            if (!ordinary && !roots && read_1) {
                std::optional<std::size_t> parent_data;
                if (!memory.resolve(*at + skeleton_layout.at("parents"), 2, parent_data, operation_failure)) {
                    return false;
                }
                if (parent_data) {
                    ByteSpan first_parent;
                    std::uint16_t delta;
                    if (!memory.bytes(*parent_data, 2, first_parent, operation_failure) ||
                        !u16(first_parent, 0, delta, operation_failure)) {
                        return false;
                    }
                    parent_context = std::format(", parent_array_present=true, first_parent_delta={}", delta);
                } else {
                    parent_context = ", parent_array_present=false";
                }
            }
            operation_failure = diagnostics::Failure{"invalid_content",
                qcodex::localization::message("message.model-skeleton.iw_ff24_skeleton_counts_are_invalid") +
                    localization::Text(std::format(" (XModel {:016x}: ordinary={}, roots={}, extra={}, total={}{})",
                        key,
                        ordinary,
                        declared_roots,
                        read_1,
                        total,
                        parent_context))};
            return false;
        }
        const auto children = total - declared_roots;
        ByteSpan model_header;
        float model_scale;
        Bytes translation_scale_bits;
        if (!memory.bytes(model, root_layout.at("scale_28") + 4, model_header, operation_failure) ||
            !f32(model_header, root_layout.at("scale_28"), model_scale, operation_failure) ||
            !material_array(memory,
                model + root_layout.at("ordinary_weight_mask"),
                layouts.model_child("ordinary_weight_mask").stride,
                translation_scale_bits,
                operation_failure,
                !ordinary)) {
            return false;
        }
        if (!client_roots && !std::isfinite(model_scale)) {
            operation_failure = {"invalid_translation_basis", "FF24 model translation scale is not finite"};
            return false;
        }
        const auto source_array =
            [&](std::size_t offset, std::size_t bytes, std::string_view field, Bytes &output, bool optional = false) {
            if (material_array(memory, *at + offset, bytes, output, operation_failure, optional)) {
                return true;
            }
            operation_failure.message = operation_failure.message +
                localization::Text(
                    std::format(" (FF24 skeleton field +{} {}, {} declared bytes)", offset, field, bytes));
            return false;
        };
        qcodex::asset_readers::ff24::native::Bytes parents_input_value;
        if (!source_array(skeleton_layout.at("parents"),
                children * parent_stride,
                "parent distances",
                parents_input_value,
                client_roots)) {
            return false;
        }
        auto parents = std::move(parents_input_value);
        qcodex::asset_readers::ff24::native::Bytes rotations_input_value;
        if (!source_array(skeleton_layout.at("local_rotations"),
                children * rotation_stride,
                "original local rotations",
                rotations_input_value,
                client_roots)) {
            return false;
        }
        auto rotations = std::move(rotations_input_value);
        qcodex::asset_readers::ff24::native::Bytes translations_input_value;
        if (!source_array(skeleton_layout.at("local_translations"),
                children * translation_stride,
                "original local translations",
                translations_input_value,
                client_roots)) {
            return false;
        }
        auto translations = std::move(translations_input_value);
        qcodex::asset_readers::ff24::native::Bytes reference_input_value;
        if (!source_array(
                skeleton_layout.at("base_mat"), total * matrix.size, "reference baseMat", reference_input_value)) {
            return false;
        }
        auto reference = std::move(reference_input_value);
        qcodex::asset_readers::ff24::native::Bytes identifiers_input_value;
        if (!source_array(skeleton_layout.at("bone_identifiers"),
                total * identifier_stride,
                "bone identities",
                identifiers_input_value)) {
            return false;
        }
        auto identifiers = std::move(identifiers_input_value);
        std::map<std::uint32_t, std::optional<std::string>> names;
        for (const auto &name : memory.strings) {
            std::uint32_t hash = 0x811c9dc5;
            for (const unsigned char c : name) {
                hash = (hash ^ c) * 0x01000193;
            }
            const auto [found, inserted] = names.emplace(hash, name);
            if (!inserted && found->second != name) {
                found->second.reset();
            }
        }
        asset::SkeletonData result;
        result.ordinary_bone_count = std::uint32_t(ordinary);
        result.root_count = std::uint32_t(roots);
        result.bones.reserve(total);
        for (std::size_t n = 0; n < total; ++n) {
            if ((stop).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }

            asset::Bone bone;
            asset::BoneTranslationBasis translation_basis;
            translation_basis.scale = model_scale;
            if (n < ordinary) {
                std::uint32_t scale_word;
                if (!u32(translation_scale_bits, (n / 32) * 4, scale_word, operation_failure)) {
                    return false;
                }
                if (scale_word & (0x80000000u >> (n % 32))) {
                    translation_basis.scale = 1;
                }
            }
            std::uint32_t read_2;
            if (!u32(identifiers, n * identifier_stride, read_2, operation_failure)) {
                return false;
            }
            bone.identifier = std::format("{:08x}", read_2);
            std::uint32_t read_3;
            if (!u32(identifiers, n * identifier_stride, read_3, operation_failure)) {
                return false;
            }
            if (const auto found = names.find(read_3); found != names.end()) {
                bone.name = found->second;
            }

            float norm = 0;
            for (std::size_t c = 0; c < 4; ++c) {
                float v;
                if (!f32(reference, n * matrix.size + coordinates.rotation[c], v, operation_failure)) {
                    return false;
                }
                bone.reference_world.rotation[c] = v;
                norm += v * v;
            }
            for (std::size_t c = 0; c < 3; ++c) {
                float read_4;
                if (!f32(reference, n * matrix.size + coordinates.translation[c], read_4, operation_failure)) {
                    return false;
                }
                bone.reference_world.translation[c] = read_4;
            }
            if (!bone.reference_world.validate(operation_failure)) {
                return false;
            }

            norm = std::sqrt(norm);
            float read_5;
            if (!f32(reference, n * matrix.size + coordinates.factor, read_5, operation_failure)) {
                return false;
            }
            const float factor = read_5;
            if (!std::isfinite(norm) || std::abs(norm - 1.f) > 0.002f || !std::isfinite(factor) ||
                std::abs(factor - 2.f) > 0.002f || std::abs(factor * norm * norm - 2.f) > 0.002f) {
                operation_failure = diagnostics::Failure{"semantic_unknown",
                    qcodex::localization::message(
                        "message.model-skeleton.iw_ff24_reference_quaternion_factor_exceeds_recovered_unit_rigid_domain")};
                return false;
            }
            for (auto &v : bone.reference_world.rotation) {
                v /= norm;
            }
            if (n < roots) {
                bone.local = bone.reference_world;
            } else {
                const auto i = n - roots;
                std::uint16_t read_6;
                if (!u16(parents, i * parent_stride, read_6, operation_failure)) {
                    return false;
                }
                const auto delta = std::size_t(read_6);
                if (!delta || delta > n) {
                    operation_failure = diagnostics::Failure{"invalid_content",
                        qcodex::localization::message("message.model-skeleton.iw_ff24_parent_delta_is_invalid")};
                    return false;
                }
                bone.parent = std::uint32_t(n - delta);
                std::array<std::int16_t, 4> encoded_rotation;
                for (std::size_t component = 0; component < encoded_rotation.size(); ++component) {
                    std::uint16_t rotation_word;
                    if (!u16(rotations, i * rotation_stride + component * 2, rotation_word, operation_failure)) {
                        return false;
                    }
                    encoded_rotation[component] = std::bit_cast<std::int16_t>(rotation_word);
                }
                asset::BoneTransform source_local;
                if (!model::local_rotation(encoded_rotation, source_local.rotation)) {
                    operation_failure = diagnostics::Failure{"invalid_content",
                        qcodex::localization::message("message.model-skeleton.iw_ff24_local_quaternion_is_invalid")};
                    return false;
                }
                for (std::size_t c = 0; c < 3; ++c) {
                    float read_8;
                    if (!f32(translations, i * translation_stride + c * 4, read_8, operation_failure)) {
                        return false;
                    }
                    source_local.translation[c] = read_8;
                }
                translation_basis.offset = source_local.translation;
                if (!source_local.validate(operation_failure)) {
                    return false;
                }
                // 49569b0准备原始baseLocal及逐骨scalar；4956c30把采样平移乘scalar再加base。
                // local仍描述参考绑定层级，不能被zero_trans直接覆盖为零。
                bone.local = animation::compose(
                    animation::inverse(result.bones[*bone.parent].reference_world), bone.reference_world);
            }
            if (!client_roots) {
                bone.translation_basis = translation_basis;
            }
            result.bones.push_back(std::move(bone));
        }
        ReferenceSkeletonSnapshot snapshot{Bytes(header.begin(), header.end()),
            std::move(identifiers),
            std::move(parents),
            std::move(reference),
            std::move(rotations),
            std::move(translations)};
        if (coordinates != ReferenceSkeletonCoordinates{}) {
            snapshot.source_layout = coordinates;
        }
        snapshot.translation_scale_bits = std::move(translation_scale_bits);
        std::uint16_t attachment_count;
        if (!u16(header, skeleton_layout.at("indexed_count"), attachment_count, operation_failure) ||
            !material_array(memory,
                *at + skeleton_layout.at("indexed_u16"),
                std::size_t(attachment_count) * layouts.skeleton_child("indexed_u16").stride,
                snapshot.attachment_bones,
                operation_failure) ||
            !material_array(memory,
                *at + skeleton_layout.at("indexed_12"),
                std::size_t(attachment_count) * layouts.skeleton_child("indexed_12").stride,
                snapshot.attachment_translations,
                operation_failure) ||
            !material_array(memory,
                *at + skeleton_layout.at("indexed_16"),
                std::size_t(attachment_count) * layouts.skeleton_child("indexed_16").stride,
                snapshot.attachment_rotations,
                operation_failure) ||
            !material_array(memory,
                *at + skeleton_layout.at("indexed_u32"),
                std::size_t(attachment_count) * layouts.skeleton_child("indexed_u32").stride,
                snapshot.attachment_identifiers,
                operation_failure)) {
            return false;
        }
        result.attachment_frames.reserve(attachment_count);
        for (std::size_t index = 0; index < attachment_count; ++index) {
            if (stop.stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }
            asset::BoneAttachmentFrame frame;
            std::uint16_t bone;
            std::uint32_t identifier;
            if (!u16(snapshot.attachment_bones, index * 2, bone, operation_failure) ||
                !u32(snapshot.attachment_identifiers, index * 4, identifier, operation_failure)) {
                return false;
            }
            frame.bone = bone;
            frame.identifier = std::format("{:08x}", identifier);
            for (std::size_t component = 0; component < 3; ++component) {
                if (!f32(snapshot.attachment_translations,
                        index * 12 + component * 4,
                        frame.local.translation[component],
                        operation_failure)) {
                    return false;
                }
            }
            for (std::size_t component = 0; component < 4; ++component) {
                if (!f32(snapshot.attachment_rotations,
                        index * 16 + component * 4,
                        frame.local.rotation[component],
                        operation_failure)) {
                    return false;
                }
            }
            // 实际查询消费者5f585a0按原quat范数构造旋转矩阵，允许非单位存储。
            // 公共rigid frame归一化，原始四数组仍完整保存在snapshot。
            float rotation_norm = 0;
            for (const auto component : frame.local.rotation) {
                rotation_norm += component * component;
            }
            if (!std::isfinite(rotation_norm) || rotation_norm <= 0) {
                operation_failure = {"invalid_attachment_frame", "FF24 attachment frame rotation has no finite norm"};
                return false;
            }
            rotation_norm = std::sqrt(rotation_norm);
            for (auto &component : frame.local.rotation) {
                component /= rotation_norm;
            }
            result.attachment_frames.push_back(std::move(frame));
        }
        ByteSpan original_model_header;
        if (!memory.bytes(model, root_layout.size, original_model_header, operation_failure)) {
            return false;
        }
        snapshot.model_header = Bytes(original_model_header.begin(), original_model_header.end());
        for (const auto [offset, bytes] :
            {std::pair{root_layout.at("record_b0"), 24u}, std::pair{root_layout.at("record_e0"), 40u}}) {
            std::optional<std::size_t> descriptor;
            if (!memory.resolve(model + offset, bytes, descriptor, operation_failure)) {
                return false;
            }
            if (!descriptor) {
                continue;
            }
            ByteSpan raw;
            if (!memory.bytes(*descriptor, bytes, raw, operation_failure)) {
                return false;
            }
            if (offset == root_layout.at("record_b0")) {
                snapshot.blend_shape_header = Bytes(raw.begin(), raw.end());
            } else {
                snapshot.scalar_channel_header = Bytes(raw.begin(), raw.end());
            }
        }
        std::string wire;
        if (const auto error = glz::write_cbor(snapshot, wire)) {
            operation_failure = {"invalid_content", glz::format_error(error, wire)};
            return false;
        }
        result.payload = {"native", "ff24.reference-skeleton", 1, Bytes(wire.begin(), wire.end())};
        if (!result.validate(operation_failure)) {
            return false;
        }

        std::vector<asset::BoneTransform> worlds;
        worlds.reserve(total);
        for (const auto &bone : result.bones) {
            const auto world = bone.parent ? animation::compose(worlds.at(*bone.parent), bone.local) : bone.local;
            worlds.push_back(world);
            float dot = 0;
            for (std::size_t i = 0; i < 4; ++i) {
                dot += world.rotation[i] * bone.reference_world.rotation[i];
            }
            if (std::abs(std::abs(dot) - 1.f) > 0.002f) {
                operation_failure = diagnostics::Failure{"invalid_content",
                    qcodex::localization::message("message.model-skeleton.iw_ff24_local_reference_rotations_differ")};
                return false;
            }
            for (std::size_t i = 0; i < 3; ++i) {
                if (std::abs(world.translation[i] - bone.reference_world.translation[i]) > 0.001f *
                        (1.f +
                            std::max(std::abs(world.translation[i]), std::abs(bone.reference_world.translation[i])))) {
                    operation_failure = diagnostics::Failure{"invalid_content",
                        qcodex::localization::message(
                            "message.model-skeleton.iw_ff24_local_reference_positions_differ")};
                    return false;
                }
            }
        }
        operation_output = std::move(result);
        return true;
    }
} // namespace qcodex::asset_readers::ff24::native
