#include <qcodex/asset_readers/model/encoding.hpp>
#include <qcodex/measurement/scope.hpp>
#include <qcodex/localization/message.hpp>
#include "model_skeleton.hpp"
#include "model_cloth.hpp"
#include "model_geometry.hpp"
#include "material_record.hpp"
#include <qcodex/animation/animation.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <map>
#include <format>
#include <bit>
#include <qcodex/serialization/cbor.hpp>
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
        &T::scalar_channel_header);
    static constexpr bool requires_key(std::string_view key, bool) {
        return key == "header" || key == "reference";
    }
};
namespace qcodex::asset_readers::ff24::native {
    bool read_cloth_source(const serialization::Memory &memory,
        std::size_t at,
        AuxiliaryBoneSnapshot &output,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        if (stop.stop_requested()) {
            failure = diagnostics::cancellation_failure();
            return false;
        }
        ByteSpan header;
        std::uint64_t key;
        std::uint32_t blob_size, outer_count, record_count, terminal_count;
        if (!memory.bytes(at, 136, header, failure) || !u64(header, 0, key, failure) ||
            !u32(header, 12, blob_size, failure) || !u32(header, 40, outer_count, failure) ||
            !u32(header, 72, record_count, failure) || !u32(header, 128, terminal_count, failure)) {
            return false;
        }
        if (key >> 63) {
            failure = {"missing_dependency", "FF24 cloth source preparation requires its actual real definition"};
            return false;
        }
        AuxiliaryBoneSnapshot result;
        result.kind = 110;
        result.key = std::format("{:016x}", key);
        result.header.assign(header.begin(), header.end());
        for (const auto [offset, bytes] : {std::pair{16u, std::size_t(blob_size)},
                 std::pair{32u, std::size_t(outer_count) * 16},
                 std::pair{64u, std::size_t(record_count) * 24},
                 std::pair{120u, std::size_t(terminal_count) * 32}}) {
            Bytes data;
            if (!material_array(memory, at + offset, bytes, data, failure)) {
                return false;
            }
            result.arrays.push_back(std::move(data));
        }
        ClothSourceSnapshot source;
        if (!material_name(memory, at + 48, source.root_text, failure)) {
            return false;
        }
        std::optional<std::size_t> outer, records;
        if (!memory.resolve(at + 32, std::size_t(outer_count) * 16, outer, failure) ||
            !memory.resolve(at + 64, std::size_t(record_count) * 24, records, failure)) {
            return false;
        }
        for (std::size_t index = 0; index < outer_count; ++index) {
            if (stop.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            const auto row_at = *outer + index * 16;
            const auto row = ByteSpan(result.arrays[1]).subspan(index * 16, 16);
            std::uint32_t inner_count;
            if (!u32(row, 8, inner_count, failure)) {
                return false;
            }
            ClothBindingSetSnapshot set;
            set.header.assign(row.begin(), row.end());
            Bytes inner_headers;
            std::optional<std::size_t> inner;
            if (!material_array(memory, row_at, std::size_t(inner_count) * 16, inner_headers, failure) ||
                !memory.resolve(row_at, std::size_t(inner_count) * 16, inner, failure)) {
                return false;
            }
            for (std::size_t binding = 0; binding < inner_count; ++binding) {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                const auto binding_header = ByteSpan(inner_headers).subspan(binding * 16, 16);
                std::uint32_t value_count;
                if (!u32(binding_header, 8, value_count, failure)) {
                    return false;
                }
                ClothBindingSnapshot saved;
                saved.header.assign(binding_header.begin(), binding_header.end());
                if (!material_array(
                        memory, *inner + binding * 16, std::size_t(value_count) * 4, saved.values, failure)) {
                    return false;
                }
                set.bindings.push_back(std::move(saved));
            }
            source.binding_sets.push_back(std::move(set));
        }
        for (std::size_t index = 0; index < record_count; ++index) {
            if (stop.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            std::optional<std::string> text;
            if (!material_name(memory, *records + index * 24 + 8, text, failure)) {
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
        bool decode_procedural_bones(const AuxiliaryBoneSnapshot &source,
            ProceduralBones &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token stop) {
            using namespace model_geometry;
            std::uint16_t rule_count, identifier_count;
            ProceduralBones result;
            const auto &header = source.header;
            if (source.kind != 102 || header.size() != 56 || source.arrays.size() != 4 ||
                !u64(header, 0, result.key, operation_failure) || !u16(header, 24, rule_count, operation_failure) ||
                !u16(header, 30, identifier_count, operation_failure)) {
                operation_failure = {
                    "invalid_content", "FF24 procedural preparation requires its complete original header and arrays"};
                return false;
            }
            if (result.key >> 63) {
                operation_failure = {
                    "dependency_resolution_required", "FF24 procedural bones are an external placeholder"};
                return false;
            }
            const auto &rows = source.arrays[0];
            const auto &identifiers = source.arrays[2];
            if (rows.size() != std::size_t(rule_count) * 232 ||
                identifiers.size() != std::size_t(identifier_count) * 4 ||
                source.arrays[1].size() != std::size_t(header[32]) * 108 ||
                source.arrays[3].size() != std::size_t(header[36]) * 4) {
                operation_failure = {
                    "invalid_content", "FF24 procedural array sizes differ from their original declarations"};
                return false;
            }
            result.header = header;
            result.secondary_rows = source.arrays[1];
            result.auxiliary_keys = source.arrays[3];
            const std::span<const ProceduralResponsePoints> response_points = source.response_points
                ? std::span<const ProceduralResponsePoints>(*source.response_points)
                : std::span<const ProceduralResponsePoints>{};
            result.identifiers.reserve(identifier_count);
            for (std::size_t index = 0; index < identifier_count; ++index) {
                std::uint32_t identifier;
                if (!u32(identifiers, index * 4, identifier, operation_failure)) {
                    return false;
                }
                result.identifiers.push_back(identifier);
            }
            result.rules.reserve(rule_count);
            for (std::uint32_t index = 0; index < rule_count; ++index) {
                if (stop.stop_requested()) {
                    operation_failure = diagnostics::cancellation_failure();
                    return false;
                }
                const auto row = ByteSpan(rows).subspan(std::size_t(index) * 232, 232);
                std::uint16_t target;
                if (!u16(row, 2, target, operation_failure)) {
                    return false;
                }
                if (target >= result.identifiers.size()) {
                    operation_failure = {"invalid_content",
                        std::format("FF24 procedural record {} target index {} exceeds {} declared identifiers",
                            index,
                            target,
                            result.identifiers.size())};
                    return false;
                }
                ProceduralBoneRule rule;
                rule.ordinal = index;
                rule.target_identifier = result.identifiers[target];
                rule.source_flag5 = row[5];
                rule.raw_row.assign(row.begin(), row.end());
                for (std::size_t input = 0; input < rule.input_identifiers.size(); ++input) {
                    if (!u32(row, 8 + input * 4, rule.input_identifiers[input], operation_failure)) {
                        return false;
                    }
                }
                const auto floats = [&](std::size_t offset, std::span<float> values) {
                    for (std::size_t component = 0; component < values.size(); ++component) {
                        if (!f32(row, offset + component * 4, values[component], operation_failure)) {
                            return false;
                        }
                        if (!std::isfinite(values[component])) {
                            operation_failure = {"invalid_content",
                                std::format("FF24 procedural record {} selector {} has a nonfinite parameter at +{}",
                                    index,
                                    row[0],
                                    offset + component * 4)};
                            return false;
                        }
                    }
                    return true;
                };
                const auto scalar = [&](std::size_t offset, float &value) {
                    return floats(offset, std::span<float>(&value, 1));
                };
                const auto distance = [&](ProceduralDistance &parameters) {
                    parameters.smoothing = row[96];
                    return floats(64, parameters.point_a) && floats(76, parameters.point_b) &&
                        scalar(88, parameters.scale) && scalar(92, parameters.bias);
                };
                switch (row[0]) {
                case 0: {
                    ProceduralPositionMix parameters;
                    if (!scalar(32, parameters.weight) || !floats(60, parameters.reference_addend) ||
                        !floats(72, parameters.point_a) || !floats(84, parameters.point_b) ||
                        !floats(96, parameters.preserve)) {
                        return false;
                    }
                    rule.operation = parameters;
                    break;
                }
                case 1: {
                    ProceduralRotationMix parameters;
                    if (!floats(32, parameters.post_rotation) || !floats(48, parameters.preserve) ||
                        !scalar(60, parameters.weight)) {
                        return false;
                    }
                    rule.operation = parameters;
                    break;
                }
                case 2: {
                    ProceduralAim parameters;
                    if (!floats(32, parameters.point) || !floats(44, parameters.alignment_axis) ||
                        !floats(56, parameters.reference_axis) || !floats(68, parameters.preserve) ||
                        !floats(80, parameters.auxiliary_direction) ||
                        !u32(row, 92, parameters.direction_mode, operation_failure)) {
                        return false;
                    }
                    rule.operation = parameters;
                    break;
                }
                case 3: {
                    ProceduralDistancePosition parameters;
                    if (!floats(32, parameters.offset_a) || !floats(48, parameters.offset_b) ||
                        !distance(parameters.distance)) {
                        return false;
                    }
                    rule.operation = parameters;
                    break;
                }
                case 4: {
                    ProceduralDistanceRotation parameters;
                    if (!floats(32, parameters.rotation_a) || !floats(48, parameters.rotation_b) ||
                        !distance(parameters.distance)) {
                        return false;
                    }
                    rule.operation = parameters;
                    break;
                }
                case 5: {
                    for (std::uint32_t channel = 0; channel < 6; ++channel) {
                        const auto points = std::ranges::find_if(response_points, [&](const auto &value) {
                            return value.row == index && value.channel == channel;
                        });
                        std::uint64_t count;
                        if (!u64(row, 56 + std::size_t(channel) * 32, count, operation_failure)) {
                            return false;
                        }
                        if (points == response_points.end() || points->declared_count != count ||
                            (points->present && points->values.size() != count * std::uint64_t{8}) ||
                            (!points->present && !points->values.empty())) {
                            operation_failure = {"missing_deformation_data",
                                std::format("FF24 procedural row {} channel {} lacks its original response points",
                                    index,
                                    channel)};
                            return false;
                        }
                        rule.response_points.push_back(*points);
                    }
                    rule.operation = OpaqueProceduralParameters{row[0]};
                    break;
                }
                default:
                    rule.operation = OpaqueProceduralParameters{row[0]};
                    break;
                }
                result.rules.push_back(std::move(rule));
            }
            operation_output = std::move(result);
            return true;
        }
    }
    bool read_procedural_bones(const serialization::Memory &memory,
        std::size_t at,
        ProceduralBones &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) {
        using namespace model_geometry;
        ByteSpan header;
        std::uint16_t rule_count, identifier_count;
        AuxiliaryBoneSnapshot source;
        source.kind = 102;
        if (!memory.bytes(at, 56, header, operation_failure) || !u16(header, 24, rule_count, operation_failure) ||
            !u16(header, 30, identifier_count, operation_failure)) {
            return false;
        }
        source.header.assign(header.begin(), header.end());
        source.arrays.resize(4);
        if (!material_array(memory, at + 8, std::size_t(rule_count) * 232, source.arrays[0], operation_failure) ||
            !material_array(memory, at + 16, std::size_t(header[32]) * 108, source.arrays[1], operation_failure) ||
            !material_array(memory, at + 40, std::size_t(identifier_count) * 4, source.arrays[2], operation_failure) ||
            !material_array(memory, at + 48, std::size_t(header[36]) * 4, source.arrays[3], operation_failure)) {
            return false;
        }
        std::optional<std::size_t> source_rows;
        for (std::uint32_t index = 0; index < rule_count; ++index) {
            if (stop.stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }
            const auto row = ByteSpan(source.arrays[0]).subspan(std::size_t(index) * 232, 232);
            if (row[0] != 5) {
                continue;
            }
            if (!source_rows &&
                !memory.resolve(at + 8, std::size_t(rule_count) * 232, source_rows, operation_failure)) {
                return false;
            }
            if (!source_rows) {
                operation_failure = {"invalid_content", "FF24 response input has no original procedural row"};
                return false;
            }
            if (!source.response_points) {
                source.response_points.emplace();
            }
            for (std::uint32_t channel = 0; channel < 6; ++channel) {
                ProceduralResponsePoints points;
                points.row = index;
                points.channel = channel;
                if (!u64(row, 56 + std::size_t(channel) * 32, points.declared_count, operation_failure)) {
                    return false;
                }
                // 03b1f7f0的原u64乘8按无符号回绕，与结构读取器保持同一范围。
                const auto bytes = static_cast<std::size_t>(points.declared_count * std::uint64_t{8});
                std::optional<std::size_t> values;
                if (!memory.resolve(*source_rows + std::size_t(index) * 232 + 64 + std::size_t(channel) * 32,
                        bytes,
                        values,
                        operation_failure)) {
                    return false;
                }
                points.present = values.has_value();
                if (values) {
                    ByteSpan input;
                    if (!memory.bytes(*values, bytes, input, operation_failure)) {
                        return false;
                    }
                    points.values.assign(input.begin(), input.end());
                }
                source.response_points->push_back(std::move(points));
            }
        }
        return decode_procedural_bones(source, operation_output, operation_failure, stop);
    }
    bool model_skeleton(const serialization::Memory &memory,
        std::size_t model,
        std::optional<asset::SkeletonData> &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) {
        QCODEX_MEASURE_SCOPE(Model::Skeleton);
        using namespace model_geometry;
        std::optional<std::size_t> at;
        if (!memory.resolve(model + 0x70, 128, at, operation_failure)) {
            return false;
        }
        if (!at) {
            operation_output = std::optional<asset::SkeletonData>{};
            return true;
        }
        qcodex::asset_readers::ff24::native::ByteSpan header;
        if (!memory.bytes(*at, 128, header, operation_failure)) {
            return false;
        }
        const auto ordinary = std::size_t(header[0]);
        const auto declared_roots = std::size_t(header[1]);
        std::uint16_t read_1;
        if (!u16(header, 6, read_1, operation_failure)) {
            return false;
        }
        const auto total = ordinary + read_1;
        std::uint64_t parent_pointer;
        if (!u64(header, 72, parent_pointer, operation_failure)) {
            return false;
        }
        // 48d10b0的NULL父表分支对ordinary子项和启用client项写00FF无父槽。
        // ordinary=0/root=0的真实变体因此是独立client根；不补造ordinary骨或外部父链。
        const bool client_roots = !ordinary && !declared_roots && read_1 && !parent_pointer;
        const auto roots = client_roots ? total : declared_roots;
        if (!roots || (!client_roots && roots > ordinary) || total > 65536) {
            ByteSpan model_header;
            std::uint64_t key;
            if (!memory.bytes(model, 8, model_header, operation_failure) ||
                !u64(model_header, 0, key, operation_failure)) {
                return false;
            }
            std::string parent_context;
            if (!ordinary && !roots && read_1) {
                std::optional<std::size_t> parent_data;
                if (!memory.resolve(*at + 0x48, 2, parent_data, operation_failure)) {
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
        if (!memory.bytes(model, 44, model_header, operation_failure) ||
            !f32(model_header, 40, model_scale, operation_failure) ||
            !material_array(memory, model + 104, 32, translation_scale_bits, operation_failure, !ordinary)) {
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
        if (!source_array(72, children * 2, "parent distances", parents_input_value, client_roots)) {
            return false;
        }
        auto parents = std::move(parents_input_value);
        qcodex::asset_readers::ff24::native::Bytes rotations_input_value;
        if (!source_array(80, children * 8, "original local rotations", rotations_input_value, client_roots)) {
            return false;
        }
        auto rotations = std::move(rotations_input_value);
        qcodex::asset_readers::ff24::native::Bytes translations_input_value;
        if (!source_array(88, children * 12, "original local translations", translations_input_value, client_roots)) {
            return false;
        }
        auto translations = std::move(translations_input_value);
        qcodex::asset_readers::ff24::native::Bytes reference_input_value;
        if (!source_array(104, total * 32, "reference baseMat", reference_input_value)) {
            return false;
        }
        auto reference = std::move(reference_input_value);
        qcodex::asset_readers::ff24::native::Bytes identifiers_input_value;
        if (!source_array(112, total * 4, "bone identities", identifiers_input_value)) {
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
            if (!u32(identifiers, n * 4, read_2, operation_failure)) {
                return false;
            }
            bone.identifier = std::format("{:08x}", read_2);
            std::uint32_t read_3;
            if (!u32(identifiers, n * 4, read_3, operation_failure)) {
                return false;
            }
            if (const auto found = names.find(read_3); found != names.end()) {
                bone.name = found->second;
            }

            float norm = 0;
            for (std::size_t c = 0; c < 4; ++c) {
                float v;
                if (!f32(reference, n * 32 + c * 4, v, operation_failure)) {
                    return false;
                }
                bone.reference_world.rotation[c] = v;
                norm += v * v;
            }
            for (std::size_t c = 0; c < 3; ++c) {
                float read_4;
                if (!f32(reference, n * 32 + 16 + c * 4, read_4, operation_failure)) {
                    return false;
                }
                bone.reference_world.translation[c] = read_4;
            }
            if (!bone.reference_world.validate(operation_failure)) {
                return false;
            }

            norm = std::sqrt(norm);
            float read_5;
            if (!f32(reference, n * 32 + 28, read_5, operation_failure)) {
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
                if (!u16(parents, i * 2, read_6, operation_failure)) {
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
                    if (!u16(rotations, i * 8 + component * 2, rotation_word, operation_failure)) {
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
                    if (!f32(translations, i * 12 + c * 4, read_8, operation_failure)) {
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
        snapshot.translation_scale_bits = std::move(translation_scale_bits);
        std::uint16_t attachment_count;
        if (!u16(header, 4, attachment_count, operation_failure) ||
            !material_array(
                memory, *at + 8, std::size_t(attachment_count) * 2, snapshot.attachment_bones, operation_failure) ||
            !material_array(memory,
                *at + 16,
                std::size_t(attachment_count) * 12,
                snapshot.attachment_translations,
                operation_failure) ||
            !material_array(memory,
                *at + 24,
                std::size_t(attachment_count) * 16,
                snapshot.attachment_rotations,
                operation_failure) ||
            !material_array(memory,
                *at + 32,
                std::size_t(attachment_count) * 4,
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
        if (!memory.bytes(model, 232, original_model_header, operation_failure)) {
            return false;
        }
        snapshot.model_header = Bytes(original_model_header.begin(), original_model_header.end());
        for (const auto [offset, bytes] : {std::pair{176u, 24u}, std::pair{224u, 40u}}) {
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
            if (offset == 176) {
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
