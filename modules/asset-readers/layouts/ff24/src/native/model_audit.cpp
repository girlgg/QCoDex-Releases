#include "model_record.hpp"
#include "model_audit.hpp"
#include "material_record.hpp"
#include "model_geometry.hpp"
#include "packed_geometry.hpp"
#include "model_skeleton.hpp"
#include "animation_curve.hpp"
#include "xanim.hpp"
#include "blend_shapes.hpp"
#include "serialization/structured_model_auxiliary.hpp"
#include <qcodex/crypto/sha256.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <format>
#include <map>
#include <cmath>

namespace qcodex::asset_readers::ff24::native {
    namespace {
        using namespace model_geometry;

        bool resolved_source(
            std::uint32_t kind, std::uint64_t key, const ModelAuditSource &source, diagnostics::Failure &failure) {
            if (!source.memory) {
                failure = {"invalid_content", "FF24 model inspection dependency has no source"};
                return false;
            }
            const auto found = source.memory->kinds.find(source.header);
            ByteSpan header;
            std::uint64_t actual_key;
            if (found == source.memory->kinds.end() || found->second != kind) {
                failure = {"source_changed", "FF24 model inspection dependency changed its registered kind"};
                return false;
            }
            const auto key_offset = source.memory->root_layout(kind).key_offset.value_or(0);
            if (!source.memory->bytes(source.header + key_offset, 8, header, failure) ||
                !u64(header, 0, actual_key, failure)) {
                return false;
            }
            if ((actual_key >> 63) || actual_key != (key & 0x7fffffffffffffff)) {
                failure = {"source_changed", "FF24 model inspection dependency is not the exact real native key"};
                return false;
            }
            return true;
        }

        bool surface_set(const serialization::Memory &memory,
            std::size_t at,
            const std::optional<asset::SkeletonData> &skeleton,
            asset::ParseAuditRecord &record,
            diagnostics::Failure &failure,
            std::stop_token stop,
            const ModelAuditDependency &resolve,
            const ModelAuditStreams &read_stream,
            std::optional<std::uint32_t> expected_count = {}) {
            const auto &model_layouts = memory.model_layouts();
            const auto clusters = triangle_cluster_layout(memory.configuration_record("PackedTriangleCluster").layout,
                memory.configuration_record("PackedTriangleLookup").layout);
            const auto &layout = model_layouts.surface_set;
            const auto &surface_layout = model_layouts.surface;
            const auto &buffer_layout = model_layouts.buffer;
            ByteSpan header;
            std::uint64_t key;
            std::uint16_t count;
            if (!memory.bytes(at, layout.size, header, failure) ||
                !u64(header, layout.at("registered_asset_key"), key, failure) ||
                !u16(header, layout.count_at("surfaces"), count, failure)) {
                return false;
            }
            if (key >> 63) {
                ++record.values["surface_set_external_references"];
                ++record.values[std::format("surface_set_external_key_{:016x}", key)];
                if (resolve) {
                    ModelAuditSource actual;
                    if (!resolve(8, key, actual, failure)) {
                        return false;
                    }
                    if (!resolved_source(8, key, actual, failure)) {
                        return false;
                    }
                    return surface_set(*actual.memory,
                        actual.header,
                        skeleton,
                        record,
                        failure,
                        stop,
                        {},
                        read_stream,
                        expected_count);
                }
                return true;
            }
            ++record.values["surface_sets_declared"];
            if (expected_count && count != *expected_count) {
                failure = {"invalid_content", "FF24 surface-set count differs from the owning LOD declaration"};
                return false;
            }
            std::optional<std::size_t> surfaces, shared;
            if (!memory.resolve(
                    at + layout.at("surfaces"), std::size_t(count) * surface_layout.size, surfaces, failure) ||
                !memory.resolve(at + layout.at("shared_buffer"), buffer_layout.size, shared, failure)) {
                return false;
            }
            if (count && !surfaces) {
                failure = {"missing_dependency", "FF24 declared surface array is absent"};
                return false;
            }
            std::map<std::tuple<bool, std::uint64_t, std::size_t>, std::string> digests;
            std::map<std::pair<std::uint64_t, std::size_t>, StreamData> streams;
            for (std::uint32_t index = 0; index < count; ++index) {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                const auto surface_at = *surfaces + std::size_t(index) * surface_layout.size;
                ByteSpan surface;
                std::uint16_t flags;
                std::uint32_t vertices, triangles;
                if (!memory.bytes(surface_at, surface_layout.size, surface, failure) ||
                    !u16(surface, surface_layout.at("flags"), flags, failure) ||
                    !u32(surface, surface_layout.at("vertex_count"), vertices, failure) ||
                    !u32(surface, surface_layout.at("triangle_count"), triangles, failure)) {
                    return false;
                }
                ++record.values["surfaces_declared"];
                ++record.values[std::format("surface_flags_{:04x}", flags)];
                record.values["vertices_declared"] += vertices;
                record.values["triangles_declared"] += triangles;
                record.values["row112_declared"] += surface[surface_layout.count_at("subdivision")];
                SurfaceBlendShapes blend_shapes;
                if (!read_surface_blend_shapes(memory, surface_at, blend_shapes, failure, stop)) {
                    return false;
                }
                ++record.values["surface_blend_shape_descriptors_inspected"];
                if (blend_shapes.present) {
                    ++record.values["surface_blend_shape_descriptors_present"];
                    record.values["surface_blend_shape_descriptor_bytes_verified"] += blend_shapes.header.size();
                    record.values["surface_blend_shape_controls_verified"] += blend_shapes.controls.size();
                    record.values["surface_blend_shape_control_bytes_verified"] += blend_shapes.control_bytes.size();
                    record.values["surface_blend_shape_shared_bytes_declared"] += blend_shapes.shared_bytes;
                    record.values["surface_blend_shape_model_weights_declared"] += blend_shapes.model_weights;
                    for (std::size_t group = 0; group < blend_shapes.vertex_groups.size(); ++group) {
                        record.values[std::format("surface_blend_shape_vertex_group_{}_declared", group)] +=
                            blend_shapes.vertex_groups[group];
                    }
                }
                std::optional<std::size_t> direct;
                if (!memory.resolve(
                        surface_at + surface_layout.at("shared_buffer"), buffer_layout.size, direct, failure)) {
                    return false;
                }
                const auto info_at = direct ? direct : shared;
                if (!info_at) {
                    ++record.values["surface_buffers_missing"];
                    continue;
                }
                ByteSpan info;
                std::uint32_t size;
                if (!memory.bytes(*info_at, buffer_layout.size, info, failure) ||
                    !u32(info, buffer_layout.count_at("inline_data"), size, failure)) {
                    return false;
                }
                const bool streamed = info[buffer_layout.at("flags")] & model_layouts.shared_external_mask;
                ByteSpan data;
                std::uint64_t data_identity;
                SurfaceLocation location;
                if (streamed) {
                    std::uint64_t stream_key;
                    if (!u64(header, layout.at("geometry_stream_key"), stream_key, failure)) {
                        return false;
                    }
                    ++record.values["streamed_surfaces_declared"];
                    ++record.values[std::format("stream_key_{:016x}", stream_key)];
                    record.values["streamed_buffer_bytes_declared"] += size;
                    if (!read_stream) {
                        continue;
                    }
                    const auto stream_identity = std::pair{stream_key, std::size_t(size)};
                    auto stream = streams.find(stream_identity);
                    if (stream == streams.end()) {
                        StreamData input;
                        if (!read_stream(stream_key, size, input, failure)) {
                            return false;
                        }
                        record.values["geometry_stream_bytes_read"] += input.bytes.size();
                        ++record.values["geometry_streams_read"];
                        stream = streams.emplace(stream_identity, std::move(input)).first;
                    }
                    data = stream->second.bytes;
                    data_identity = stream_key;
                    location = {"local_stream", std::format("{:016x}", stream_key), stream->second.source};
                } else {
                    std::optional<std::size_t> data_at;
                    if (!memory.resolve(*info_at + buffer_layout.at("inline_data"), size, data_at, failure)) {
                        return false;
                    }
                    if (!data_at) {
                        ++record.values["surface_buffers_missing"];
                        continue;
                    }
                    if (!memory.bytes(*data_at, size, data, failure)) {
                        return false;
                    }
                    data_identity = *data_at;
                    location = {"resident", {}, {}};
                }
                Bytes rigid;
                if (!material_array(memory,
                        surface_at + surface_layout.at("rigid_groups"),
                        std::size_t(surface[surface_layout.count_at("rigid_groups")]) * model_layouts.rigid.size,
                        rigid,
                        failure)) {
                    return false;
                }
                const auto identity = std::tuple{streamed, data_identity, std::size_t(size)};
                auto digest = digests.find(identity);
                if (digest == digests.end()) {
                    std::string hash;
                    if (!crypto::sha256(std::as_bytes(data), hash, failure, stop)) {
                        return false;
                    }
                    digest = digests.emplace(identity, std::move(hash)).first;
                }
                asset::MeshData mesh;
                if (!decode_surface(surface,
                        model_layouts,
                        clusters,
                        data,
                        rigid,
                        skeleton ? std::optional{skeleton->bones.size()} : std::nullopt,
                        info,
                        key,
                        location,
                        digest->second,
                        index,
                        index,
                        mesh,
                        failure,
                        stop,
                        &blend_shapes)) {
                    return false;
                }
                if (blend_shapes.present) {
                    ++record.values["surface_blend_shape_payloads_verified"];
                    record.values["surface_blend_shape_shared_bytes_verified"] += blend_shapes.shared_bytes;
                }
                ++record
                      .values[streamed ? "streamed_surfaces_geometry_verified" : "resident_surfaces_geometry_verified"];
                record.values["vertices_geometry_verified"] += mesh.positions.size();
                record.values["triangles_geometry_verified"] += mesh.triangles.size();
                if (skeleton) {
                    asset::ModelGeometry binding;
                    binding.skeleton = skeleton;
                    binding.meshes.push_back(std::move(mesh));
                    diagnostics::Failure binding_failure;
                    if (!bind_reference(binding, binding_failure, stop)) {
                        if (binding_failure.kind == diagnostics::FailureKind::cancelled ||
                            binding_failure.code != "semantic_unknown") {
                            failure = binding_failure;
                            return false;
                        }
                        ++record.values["surface_membership_unverified"];
                        record.diagnostics.push_back({binding_failure.code,
                            std::format("surface {}: {}", index, localization::render(binding_failure.message, "en"))});
                    } else {
                        ++record.values["surface_membership_verified"];
                        if (binding.meshes.front().skin->reference_pose_only) {
                            ++record.values["surface_deformation_restricted"];
                        }
                    }
                }
            }
            return true;
        }
    }

    bool audit_model(const serialization::Memory &memory,
        std::uint32_t kind,
        std::size_t at,
        asset::ParseAuditRecord &output,
        diagnostics::Failure &failure,
        std::stop_token stop,
        const ModelAuditDependency &resolve,
        const ModelAuditStreams &read_stream) {
        if (kind != 8 && kind != 9) {
            failure = {"unsupported_asset", "FF24 model inspection requires kind 8 or 9"};
            return false;
        }
        // 审计失败仍保留此前逐步核验的来源事实；最终状态及失败原因由正常审计调用方记录。
        auto &record = output;
        record.checker = "ff24.model-native-layout-source-geometry";
        const auto &layouts = memory.model_layouts();
        const auto &root = kind == 9 ? layouts.model : layouts.surface_set;
        record.header_bytes = root.size;
        ByteSpan header;
        std::uint64_t key;
        if (!memory.bytes(at, static_cast<std::size_t>(record.header_bytes), header, failure) ||
            !u64(header, root.at("registered_asset_key"), key, failure)) {
            return false;
        }
        record.structure_verified = true;
        record.status = "partial";
        if (key >> 63) {
            record.values["external_asset_reference"] = 1;
            if (resolve) {
                ModelAuditSource actual;
                if (!resolve(kind, key, actual, failure)) {
                    return false;
                }
                if (!resolved_source(kind, key, actual, failure)) {
                    return false;
                }
                if (!audit_model(*actual.memory, kind, actual.header, record, failure, stop, resolve, read_stream)) {
                    return false;
                }
                return true;
            }
            record.diagnostics.push_back({"dependency_resolution_required",
                "External FF24 model or surface-set placeholder requires its actual frozen source"});
            return true;
        }
        if (kind == 8) {
            if (!surface_set(memory, at, {}, record, failure, stop, resolve, read_stream)) {
                return false;
            }
            record.diagnostics.push_back({"owner_model_required",
                "Independent surface sets do not declare the owning XModel skeleton or material bindings"});
        } else {
            ModelScalarChannels scalar_channels;
            if (!read_model_scalar_channels(memory, at, scalar_channels, failure, stop)) {
                return false;
            }
            record.values["scalar_descriptor_present"] = scalar_channels.present;
            if (scalar_channels.present) {
                record.values["scalar_descriptor_bytes_verified"] = scalar_channels.header.size();
                record.values["scalar_rows_declared"] = scalar_channels.header[0];
                record.values["scalar_columns_declared"] = scalar_channels.columns;
                record.values["scalar_identifiers_present"] = scalar_channels.identifiers_present;
                record.values["scalar_values_present"] = scalar_channels.values_present;
                record.values["scalar_matrix_present"] = scalar_channels.matrix_present;
                record.values["scalar_identifier_bytes_verified"] = scalar_channels.identifier_bytes.size();
                record.values["scalar_value_bytes_verified"] = scalar_channels.value_bytes.size();
                record.values["scalar_matrix_bytes_verified"] = scalar_channels.matrix_bytes.size();
            }
            ModelBlendShapes blend_shapes;
            if (!read_model_blend_shapes(memory, at, blend_shapes, failure, stop)) {
                return false;
            }
            record.values["blend_shape_descriptor_present"] = blend_shapes.present;
            if (blend_shapes.present) {
                record.values["blend_shape_descriptor_bytes_verified"] = blend_shapes.header.size();
                record.values["blend_shape_targets_declared"] = blend_shapes.targets;
                record.values["blend_shape_weight_identifiers_declared"] = blend_shapes.identifiers.size();
                record.values["blend_shape_mappings_declared"] = blend_shapes.mappings.size();
                record.values["blend_shape_identifier_bytes_verified"] = blend_shapes.identifier_bytes.size();
                record.values["blend_shape_mapping_bytes_verified"] = blend_shapes.mapping_bytes.size();
            }
            std::optional<asset::SkeletonData> skeleton;
            if (!model_skeleton(memory, at, skeleton, failure, stop)) {
                return false;
            }
            if (skeleton) {
                record.values["bones_verified"] = skeleton->bones.size();
                record.values["ordinary_bones"] = skeleton->ordinary_bone_count;
                record.values["root_bones"] = skeleton->root_count;
                record.values["attachment_frames_verified"] = skeleton->attachment_frames.size();
                ReferenceSkeletonSnapshot snapshot;
                if (!decode_reference_skeleton(skeleton->payload.bytes, snapshot, failure)) {
                    return false;
                }
                std::optional<std::size_t> skeleton_at;
                if (!memory.resolve(at + layouts.model.at("skeleton"), layouts.skeletal.size, skeleton_at, failure)) {
                    return false;
                }
                if (!skeleton_at) {
                    failure = {"invalid_content", "FF24 model inspection lost its declared skeleton header"};
                    return false;
                }
                for (const auto [offset, auxiliary_kind] : {std::pair{layouts.skeletal.at("record_28"), 102u},
                         std::pair{layouts.skeletal.at("record_30"), 103u}}) {
                    std::uint64_t reference;
                    if (!u64(snapshot.header, offset, reference, failure)) {
                        return false;
                    }
                    if (reference) {
                        ++record.values[std::format("auxiliary_{}_declared", auxiliary_kind)];
                        std::optional<std::size_t> auxiliary_at;
                        if (!memory.resolve_asset(*skeleton_at + offset, auxiliary_kind, 8, auxiliary_at, failure)) {
                            return false;
                        }
                        if (!auxiliary_at) {
                            failure = {"missing_dependency", "FF24 declared model auxiliary reference is absent"};
                            return false;
                        }
                        ByteSpan auxiliary_header;
                        std::uint64_t auxiliary_key;
                        if (!memory.bytes(*auxiliary_at, 8, auxiliary_header, failure) ||
                            !u64(auxiliary_header, 0, auxiliary_key, failure)) {
                            return false;
                        }
                        ++record.values[std::format(
                            "auxiliary_{}_reference_key_{:016x}", auxiliary_kind, auxiliary_key & 0x7fffffffffffffff)];
                        if (auxiliary_key >> 63) {
                            ++record.values[std::format("auxiliary_{}_external_references", auxiliary_kind)];
                        } else {
                            ++record.values[std::format("auxiliary_{}_resident_references", auxiliary_kind)];
                        }
                    }
                }
            }
            // 原模型 physics56 的 cloth 槽独立于骨架有无；这里只核原声明，不推定运行状态。
            std::optional<std::size_t> physics;
            if (!memory.resolve(at + 120, 56, physics, failure)) {
                return false;
            }
            if (physics) {
                ByteSpan physics_header;
                if (!memory.bytes(*physics, 56, physics_header, failure)) {
                    return false;
                }
                const auto count = std::size_t(physics_header[0]);
                record.values["cloth_references_declared"] = count;
                std::optional<std::size_t> cloth_slots;
                if (!memory.resolve(*physics + 40, count * 8, cloth_slots, failure)) {
                    return false;
                }
                if (count && !cloth_slots) {
                    failure = {"missing_dependency", "FF24 model inspection has an absent cloth reference array"};
                    return false;
                }
                for (std::size_t index = 0; index < count; ++index) {
                    if (stop.stop_requested()) {
                        failure = diagnostics::cancellation_failure();
                        return false;
                    }
                    std::optional<std::size_t> cloth;
                    if (!memory.resolve_asset(*cloth_slots + index * 8, 110, 8, cloth, failure)) {
                        return false;
                    }
                    if (!cloth) {
                        ++record.values["cloth_reference_null_slots"];
                        continue;
                    }
                    ByteSpan cloth_header;
                    std::uint64_t cloth_key;
                    if (!memory.bytes(*cloth, 8, cloth_header, failure) || !u64(cloth_header, 0, cloth_key, failure)) {
                        return false;
                    }
                    ++record.values[std::format("auxiliary_110_reference_key_{:016x}", cloth_key & 0x7fffffffffffffff)];
                    ++record.values[(cloth_key >> 63) ? "cloth_external_references" : "cloth_resident_references"];
                }
            }
            std::uint16_t material_count;
            if (!u16(header, layouts.model.count_at("materials"), material_count, failure)) {
                return false;
            }
            record.values["material_slots_declared"] = material_count;
            const auto lod_count = header[layouts.model.count_at("lods")];
            record.values["lods_declared"] = lod_count;
            if (!material_count) {
                record.values["no_geometry_declared"] = 1;
            } else {
                Bytes lods;
                if (!lod_count || lod_count > 16 ||
                    !material_array(memory,
                        at + layouts.model.at("lods"),
                        std::size_t(lod_count) * layouts.lod.size,
                        lods,
                        failure)) {
                    if (failure.code.empty()) {
                        failure = {"invalid_content", "FF24 nonempty model has an invalid LOD count"};
                    }
                    return false;
                }
                std::optional<std::size_t> lod_at;
                if (!memory.resolve(at + layouts.model.at("lods"), lods.size(), lod_at, failure)) {
                    return false;
                }
                for (std::size_t index = 0; index < lod_count; ++index) {
                    std::uint16_t count, start;
                    if (!u16(lods, index * layouts.lod.size + layouts.lod.at("surface_count"), count, failure) ||
                        !u16(lods, index * layouts.lod.size + layouts.lod.at("surface_start"), start, failure)) {
                        return false;
                    }
                    if (std::size_t(start) + count > material_count) {
                        failure = {"invalid_content", "FF24 LOD surface range exceeds original material slots"};
                        return false;
                    }
                    record.values["lod_surfaces_declared"] += count;
                    std::optional<std::size_t> set;
                    if (!memory.resolve_asset(*lod_at + index * layouts.lod.size + layouts.lod.at("surface_set"),
                            8,
                            layouts.surface_set.size,
                            set,
                            failure)) {
                        return false;
                    }
                    if (set &&
                        !surface_set(memory, *set, skeleton, record, failure, stop, resolve, read_stream, count)) {
                        failure.message = failure.message +
                            localization::Text(std::format(" (FF24 XModel {:016x}, LOD {})", key, index));
                        return false;
                    }
                    if (!set && count) {
                        ++record.values["surface_sets_missing"];
                    }
                }
            }
        }
        if (record.values["streamed_surfaces_declared"] != record.values["streamed_surfaces_geometry_verified"]) {
            record.diagnostics.push_back({"streamed_geometry_not_read",
                "Logical-source inspection preserves streamed surface declarations; external payloads were not read"});
        }
        record.status = record.diagnostics.empty() ? "complete" : "partial";
        return true;
    }

    bool audit_model_auxiliary(const serialization::Memory &memory,
        std::uint32_t kind,
        std::size_t at,
        asset::ParseAuditRecord &output,
        diagnostics::Failure &failure,
        std::stop_token stop,
        const ModelAuditDependency &resolve) {
        if (kind != 102 && kind != 103 && kind != 110) {
            failure = {"unsupported_asset", "FF24 auxiliary model inspection requires kind 102, 103 or 110"};
            return false;
        }
        asset::ParseAuditRecord record = output;
        record.checker = "ff24.model-auxiliary-source-fields";
        const auto &type = memory.root_layout(kind);
        record.header_bytes = type.size;
        ByteSpan header;
        std::uint64_t key;
        if (!memory.bytes(at, static_cast<std::size_t>(record.header_bytes), header, failure) ||
            !u64(header, type.key_offset.value_or(0), key, failure)) {
            return false;
        }
        record.structure_verified = true;
        record.status = "partial";
        if (key >> 63) {
            record.values["external_asset_reference"] = 1;
            if (resolve) {
                ModelAuditSource actual;
                if (!resolve(kind, key, actual, failure) || !resolved_source(kind, key, actual, failure) ||
                    !audit_model_auxiliary(*actual.memory, kind, actual.header, record, failure, stop, resolve)) {
                    return false;
                }
            } else {
                record.diagnostics.push_back(
                    {"dependency_resolution_required", "Auxiliary bone asset is an external native placeholder"});
            }
            output = std::move(record);
            return true;
        }
        if (kind == 102) {
            ProceduralBones program;
            if (!read_procedural_bones(memory, at, program, failure, stop)) {
                return false;
            }
            const auto &layout = *type.structured;
            const auto &rules = *layout.child("rules");
            const auto &secondary = *layout.child("secondary_rows");
            const auto &identifiers = *layout.child("identifiers");
            const auto &auxiliary = *layout.child("auxiliary_keys");
            const auto &parameters = *rules.element->child("parameters");
            const std::pair<const serialization::StructuredField *, std::size_t> arrays[] = {
                {&rules, program.rules.size()},
                {&secondary, program.secondary_rows.size() / secondary.stride},
                {&identifiers, program.identifiers.size()},
                {&auxiliary, program.auxiliary_keys.size() / auxiliary.stride}};
            std::map<std::size_t, std::size_t> counts;
            for (const auto &[field, count] : arrays) {
                record.values[std::format("array_at_{}_count", field->offset)] = count;
                counts[field->stride] += count;
            }
            for (const auto &[stride, count] : counts) {
                record.values[std::format("records_{}_declared", stride)] = count;
            }
            constexpr std::array<std::uint64_t, 6> finite_parameters = {13, 8, 15, 14, 16, 0};
            for (const auto &rule : program.rules) {
                ++record.values[std::format("selector_{}_declared", rule.source_selector)];
                ++record.values[std::format("target_{:08x}_declared", rule.target_identifier)];
                ++record.values[std::format("record_flag5_{:02x}", rule.source_flag5)];
                for (const auto &points : rule.response_points) {
                    ++record.values["response_input_channels_declared"];
                    record.values["response_input_channels_nonnull"] += points.present;
                    record.values["response_point_bytes_verified"] += points.values.size();
                    const auto *branch = parameters.alternative(rule.source_selector);
                    const auto stride = branch->child(serialization::procedural_response_slots[points.channel])->stride;
                    record.values[std::format("response_points_{}_verified", stride)] += points.values.size() / stride;
                }
                for (const auto input : rule.input_identifiers) {
                    ++record.values[input ? "nonzero_bone_inputs" : "zero_bone_inputs"];
                }
                record.values["finite_procedural_parameters_verified"] += finite_parameters[rule.operation.index()];
                if (std::holds_alternative<OpaqueProceduralParameters>(rule.operation)) {
                    ++record.values["procedural_records_uninterpreted_parameters"];
                }
            }
            record.status = "complete";
            output = std::move(record);
            return true;
        }
        if (kind == 110) {
            AuxiliaryBoneSnapshot source;
            if (!read_cloth_source(memory, at, source, failure, stop)) {
                return false;
            }
            const auto &layout = *type.structured;
            const auto &names = serialization::cloth_arrays;
            for (std::size_t index = 0; index < std::size(names); ++index) {
                const auto &field = *layout.child(names[index]);
                const auto count = source.arrays[index].size() / field.stride;
                record.values[std::format("array_at_{}_count", field.offset)] = count;
                record.values[std::format("records_{}_declared", field.stride)] += count;
            }
            record.values["cloth_blob_bytes_verified"] = source.arrays.front().size();
            const auto &nested = *source.cloth_source;
            record.values["cloth_binding_sets_verified"] = nested.binding_sets.size();
            record.values["cloth_root_text_present"] = nested.root_text.has_value();
            const auto text_stride = layout.child("text_rows")->stride;
            record.values[std::format("cloth_record{}_text_slots_verified", text_stride)] =
                nested.record24_texts.size();
            for (const auto &text : nested.record24_texts) {
                record.values[std::format("cloth_record{}_texts_present", text_stride)] += text.has_value();
            }
            const auto &sets = *layout.child("binding_sets");
            const auto value_stride = sets.element->child("bindings")->element->child("values")->stride;
            for (const auto &set : nested.binding_sets) {
                record.values["cloth_binding_rows_verified"] += set.bindings.size();
                for (const auto &binding : set.bindings) {
                    record.values[std::format("cloth_binding_values_{}_verified", value_stride)] +=
                        binding.values.size() / value_stride;
                }
            }
            const auto &tag = *nested.tag_source;
            record.values["cloth_source_types_verified"] = tag.types;
            record.values["cloth_source_items_verified"] = tag.items;
            record.values["cloth_source_patches_verified"] = tag.patches;
            record.values["cloth_source_instances_verified"] = tag.instances;
            record.values["cloth_source_primitive_views_verified"] = tag.primitive_views;
            record.values["cloth_source_cloths_verified"] = tag.cloths;
            record.values["cloth_source_states_verified"] = tag.states;
            record.values["cloth_source_state_operations_verified"] = tag.state_operations;
            record.status = "complete";
            output = std::move(record);
            return true;
        }
        AuxiliaryBoneSnapshot source;
        if (!read_dynamic_bone_source(memory, at, source, failure)) {
            return false;
        }
        const auto &layout = *type.structured;
        const auto &names = serialization::dynamic_bone_arrays;
        for (std::size_t i = 0; i < std::size(names); ++i) {
            const auto &field = *layout.child(names[i]);
            const auto count = source.arrays[i].size() / field.stride;
            record.values[std::format("array_at_{}_count", field.offset)] = count;
            record.values[std::format("records_{}_declared", field.stride)] += count;
        }
        const auto &rows = *layout.child("rows");
        const auto &row_layout = rows.element->layout;
        const auto &bytes = source.arrays.front();
        const auto count = bytes.size() / rows.stride;
        std::optional<std::size_t> source_rows;
        if (!memory.resolve(at + rows.offset, bytes.size(), source_rows, failure)) {
            return false;
        }
        for (std::size_t index = 0; index < count; ++index) {
            if (stop.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            const auto row = ByteSpan(bytes).subspan(index * rows.stride, rows.stride);
            std::uint32_t target;
            if (!u32(row, row_layout.at("bone_identifier"), target, failure)) {
                return false;
            }
            ++record.values[std::format("target_{:08x}_declared", target)];
            for (const auto &[name, field] : row_layout.fields) {
                if (name.starts_with("source_byte_")) {
                    ++record.values[std::format("source_byte_{}_{:02x}", field.offset, row[field.offset])];
                }
            }
            for (const auto name : serialization::dynamic_bone_curve_slots) {
                const auto &field = *rows.element->child(name);
                const auto &curve_type = memory.root_layout(field.kind);
                std::optional<std::size_t> curve_at;
                if (!memory.resolve_asset(*source_rows + index * rows.stride + field.offset,
                        field.kind,
                        curve_type.size,
                        curve_at,
                        failure)) {
                    return false;
                }
                if (!curve_at) {
                    ++record.values["null_curve_slots"];
                    continue;
                }
                ++record.values["curve_references_declared"];
                ByteSpan curve_header;
                std::uint64_t curve_key;
                if (!memory.bytes(*curve_at, curve_type.size, curve_header, failure) ||
                    !u64(curve_header, curve_type.key_offset.value_or(0), curve_key, failure)) {
                    return false;
                }
                ModelAuditSource curve{&memory, *curve_at};
                if (curve_key >> 63) {
                    ++record.values["external_curve_references"];
                    if (!resolve) {
                        continue;
                    }
                    if (!resolve(field.kind, curve_key, curve, failure) ||
                        !resolved_source(field.kind, curve_key, curve, failure)) {
                        return false;
                    }
                }
                AnimationCurve data;
                if (!read_animation_curve(*curve.memory, curve.header, data, failure, stop)) {
                    return false;
                }
                ++record.values["curve_references_verified"];
                record.values["curve_points_verified"] += data.points.size();
            }
        }
        if (record.values["curve_references_declared"] != record.values["curve_references_verified"]) {
            record.diagnostics.push_back({"dependency_resolution_required",
                "Original dynamic-bone curve references were read, but some frozen source bodies were not resolved"});
        }
        record.status = record.diagnostics.empty() ? "complete" : "partial";
        output = std::move(record);
        return true;
    }
}
