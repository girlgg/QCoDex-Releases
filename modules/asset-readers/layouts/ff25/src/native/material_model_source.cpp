#include <qcodex/diagnostics/cancellation.hpp>
#include <qcodex/materials/declaration_values.hpp>
#include <qcodex/localization/message.hpp>
#include "material_model_source.hpp"
#include "geometry.hpp"
#include <algorithm>
#include <bit>
#include <cmath>
#include <format>

namespace qcodex::asset_readers::ff25::native::material_model_source {
    namespace {
        using Inputs = material::VertexMaterialInputs;
        using Colors = material::VertexColors;
        diagnostics::Failure unknown(localization::Text message) {
            return diagnostics::Failure{"semantic_unknown", message};
        }
        const materials::Declaration &table_object(const materials::Declaration &j, const char *key) {
            static const materials::Declaration empty = materials::Declaration::object_t{};
            return j.contains(key) ? j.at(key) : empty;
        }

        using Snapshot = geometry::MeshSnapshot;
        using Index = geometry::ParsedIndices;
        template<class T>
        bool descriptor(const geometry::NativeChannel<T> &channel,
            const Index &indices,
            const asset::MeshData &mesh,
            std::size_t offset,
            const char *rule,
            bool &matched,
            MaterialError &failure) {
            if (!channel.provenance) {
                matched = false;
                return true;
            }
            const geometry::ByteSpan header = indices.surface_header.bytes;
            std::uint32_t start;
            std::uint16_t flags;
            if (diagnostics::Failure read_failure; !geometry::u32(header, offset, start, read_failure) ||
                !geometry::u16(header, geometry::index_layout(indices).flags, flags, read_failure)) {
                failure = read_failure;
                return false;
            }
            const auto &source = *channel.provenance;
            const auto selected = start == UINT32_MAX ? std::optional<std::uint32_t>{} : std::optional{start};
            matched = source.rule == rule && source.header_offset == offset && source.surface_flags == flags &&
                source.stream_offset == selected && source.buffer_bytes == indices.buffer_bytes &&
                source.declared_vertices == mesh.positions.size();
            return true;
        }
        bool primary_channel(const geometry::NativeChannel<std::uint32_t> &channel,
            const geometry::ParsedIndices &indices,
            const asset::MeshData &mesh,
            std::size_t offset,
            const char *rule,
            MaterialError &failure) {
            const geometry::ByteSpan header = indices.surface_header.bytes;
            std::uint16_t flags;
            std::uint32_t start;
            diagnostics::Failure read_failure;
            if (!geometry::u16(header, geometry::index_layout(indices).flags, flags, read_failure) ||
                !geometry::u32(header, offset, start, read_failure)) {
                failure = read_failure;
                return false;
            }
            const auto &source = channel.provenance;
            const auto selected = start == UINT32_MAX ? std::optional<std::uint32_t>{} : std::optional{start};
            if (channel.state != "decoded" || !source || source->rule != rule || source->header_offset != offset ||
                source->surface_flags != flags || source->stream_offset != selected ||
                source->buffer_bytes != indices.buffer_bytes || source->declared_vertices != mesh.positions.size() ||
                start == UINT32_MAX || !channel.values || channel.values->size() != mesh.positions.size()) {
                failure = unknown(localization::message(
                    "message.material-model-source.original_primary_vertex_source_is_unresolved_or_differs"));
                return false;
            }
            return true;
        }
        bool match_primary_uv(
            const geometry::NativeVertexInputs &inputs, const asset::MeshData &mesh, MaterialError &failure) {
            const auto &channel = inputs.primary_uv_words;
            if (channel.state != "decoded") {
                failure = unknown(
                    localization::message("message.material-model-source.original_primary_model_uv_is_unresolved"));
                return false;
            }
            if (!mesh.uvs || !channel.values || channel.values->size() != mesh.uvs->size()) {
                failure = diagnostics::Failure{"invalid_content",
                    localization::message(
                        "message.material-model-source.native_primary_uv_words_do_not_match_mesh_uvs")};
                return false;
            }
            for (std::size_t n = 0; n < mesh.uvs->size(); ++n) {
                const auto word = (*channel.values)[n];
                for (std::size_t lane = 0; lane < 2; ++lane) {
                    if (std::bit_cast<std::uint32_t>(geometry::half(static_cast<std::uint16_t>(word >> (lane * 16)))) !=
                        std::bit_cast<std::uint32_t>((*mesh.uvs)[n][lane])) {
                        failure = diagnostics::Failure{"invalid_content",
                            localization::message(
                                "message.material-model-source.native_primary_uv_words_do_not_match_mesh_uvs")};
                        return false;
                    }
                }
            }
            return true;
        }
        bool primary_source(const geometry::MeshSnapshot &snapshot,
            const geometry::ParsedIndices &indices,
            const asset::MeshData &mesh,
            bool frame,
            MaterialError &failure) {
            diagnostics::Failure validation_failure;
            if (!geometry::validate_native_vertices(snapshot.native_vertex_inputs,
                    geometry::index_layout(indices),
                    mesh.positions.size(),
                    validation_failure)) {
                failure = validation_failure;
                return false;
            }
            if (!match_primary_uv(snapshot.native_vertex_inputs, mesh, failure) ||
                !primary_channel(snapshot.native_vertex_inputs.primary_uv_words,
                    indices,
                    mesh,
                    geometry::index_layout(indices).uv_offset,
                    "ff25-f0-primary-uv-v1",
                    failure)) {
                return false;
            }
            return !frame ||
                primary_channel(snapshot.native_vertex_inputs.packed_primary_qtangents,
                    indices,
                    mesh,
                    geometry::index_layout(indices).frame_offset,
                    "ff25-f0-primary-qtangent-v1",
                    failure);
        }
        asset::Vec4 packed_frame(std::uint32_t word) {
            asset::Vec4 out;
            for (std::size_t lane = 0; lane < 4; ++lane) {
                out[lane] = static_cast<float>((word >> (lane * 8)) & 255) * std::bit_cast<float>(0x3c008081u) - 1.0f;
            }
            return out;
        }
        std::vector<asset::Vec4> frames(std::span<const std::uint32_t> words) {
            std::vector<asset::Vec4> result;
            result.reserve(words.size());
            for (const auto word : words) {
                result.push_back(packed_frame(word));
            }
            return result;
        }
        bool append_q(Inputs &out,
            const Snapshot &snapshot,
            const Index &indices,
            const asset::MeshData &mesh,
            MaterialError &failure) {
            if (!primary_frame_source(snapshot, indices, mesh, failure)) {
                return false;
            }
            if (diagnostics::Failure validation_failure; !out.validate(mesh.positions.size(), validation_failure)) {
                failure = validation_failure;
                return false;
            }
            if (!out.material_values.empty()) {
                failure = unknown(localization::message(
                    "message.material-model-source.original_primary_q_input_position_is_already_occupied"));
                return false;
            }
            std::vector<asset::Vec4> values;
            values.reserve(mesh.positions.size());
            for (const auto q : *snapshot.native_vertex_inputs.packed_primary_qtangents.values) {
                values.push_back({static_cast<float>(q & 65535), static_cast<float>(q >> 16), 0, 0});
            }
            out.material_values.push_back(std::move(values));
            return true;
        }
        bool append_scope_position(Inputs &out,
            const Snapshot &snapshot,
            const Index &indices,
            const asset::MeshData &mesh,
            MaterialError &failure) {
            const auto &retained = snapshot.native_vertex_inputs.packed_positions;
            if (!retained || retained->state != "decoded" || !retained->values ||
                retained->values->size() != mesh.positions.size()) {
                failure = unknown("Original packed optical position source is unavailable");
                return false;
            }
            bool matched;
            if (!descriptor(*retained,
                    indices,
                    mesh,
                    geometry::index_layout(indices).position_offset,
                    "ff25-f0-packed-position21-v1",
                    matched,
                    failure)) {
                return false;
            }
            if (!matched) {
                failure = unknown("Original packed optical position source differs from the mesh source");
                return false;
            }
            if (out.material_values.size() != 1) {
                failure = unknown("Optical position input requires the preceding original primary Q input");
                return false;
            }
            std::vector<asset::Vec4> values;
            values.reserve(mesh.positions.size());
            for (const auto packed : *retained->values) {
                // 每轴最多21位，转float精确；mode0只声明原始位置，不冒充变形后的float3来源。
                values.push_back({static_cast<float>(packed & 0x1fffffu),
                    static_cast<float>((packed >> 21) & 0x1fffffu),
                    static_cast<float>((packed >> 42) & 0x1fffffu),
                    0});
            }
            out.material_values.push_back(std::move(values));
            return true;
        }
        bool layer_sources(
            const Snapshot &snapshot, const Index &indices, const asset::MeshData &mesh, MaterialError &failure) {
            const geometry::ByteSpan header = indices.surface_header.bytes;
            std::uint16_t flags;
            if (diagnostics::Failure read_failure;
                !geometry::u16(header, geometry::index_layout(indices).flags, flags, read_failure)) {
                failure = read_failure;
                return false;
            }
            const auto check = [&](const auto &channel, std::size_t offset, const char *rule) {
                bool matched;
                if (!descriptor(channel, indices, mesh, offset, rule, matched, failure)) {
                    return false;
                }
                if (!matched) {
                    failure = unknown(localization::message(
                        "message.material-model-source.original_layered_vertex_descriptor_differs"));
                    return false;
                }
                std::uint32_t start;
                if (diagnostics::Failure read_failure; !geometry::u32(header, offset, start, read_failure)) {
                    failure = read_failure;
                    return false;
                }
                if ((channel.state == "decoded" && start != UINT32_MAX && channel.values &&
                        channel.values->size() == mesh.positions.size()) ||
                    (channel.state == "absent" && !(flags & 0xc0))) {
                    return true;
                }
                failure = unknown(localization::message(
                    "message.material-model-source.original_layered_vertex_source_is_unresolved_or_differs"));
                return false;
            };
            return check(snapshot.native_vertex_inputs.secondary_uvs,
                       geometry::index_layout(indices).secondary_uv_offset,
                       "ff25-f0-native-vertex-v1") &&
                check(snapshot.native_vertex_inputs.packed_secondary_normal,
                    geometry::index_layout(indices).secondary_frame_offset,
                    "ff25-f0-secondary-normal-v1");
        }
        bool secondary(Inputs &out,
            const Snapshot &snapshot,
            const Index &indices,
            const asset::MeshData &mesh,
            MaterialError &failure) {
            const auto &inputs = snapshot.native_vertex_inputs;
            const auto &uv = inputs.secondary_uvs;
            if (!uv.provenance || uv.provenance->rule != "ff25-f0-native-vertex-v1" ||
                uv.provenance->header_offset != geometry::index_layout(indices).secondary_uv_offset) {
                failure = unknown(localization::message(
                    "message.material-model-source.original_secondary_uv_provenance_is_unresolved"));
                return false;
            }
            const auto flags = uv.provenance->surface_flags;
            if (uv.state == "decoded" && (flags & 0x40) && !(flags & 0x88)) {
                if (!uv.values) {
                    failure = diagnostics::Failure{"invalid_content", "Missing native secondary UV values"};
                    return false;
                }
                out.texcoords.push_back(*uv.values);
            } else if (uv.state == "absent" && !(flags & 0xc0)) {
                out.texcoords.push_back(out.texcoords.front());
            } else {
                failure = unknown(localization::message(
                    "message.material-model-source.original_secondary_uv_source_is_unresolved_or_outside_the_supported_flag_domain"));
                return false;
            }
            const auto &channel = inputs.packed_secondary_normal;
            if (channel.state == "decoded") {
                if (!channel.values) {
                    failure = diagnostics::Failure{"invalid_content", "Missing native secondary frame values"};
                    return false;
                }
                out.normal_transforms.push_back(frames(*channel.values));
            } else if (channel.state == "absent") {
                out.normal_transforms.emplace_back(mesh.positions.size(), packed_frame(0xff8080ff));
            } else {
                failure = unknown(localization::message(
                    "message.material-model-source.original_secondary_normal_frame_is_unresolved"));
                return false;
            }
            return true;
        }
        bool multiple(const Snapshot &snapshot,
            const Index &indices,
            const asset::MeshData &mesh,
            Colors colors,
            std::uint32_t count,
            std::span<const bool> uv_demand,
            std::span<const bool> frame_demand,
            bool ordinal_angles,
            Inputs &output,
            MaterialError &failure) {
            if (count < 1 || count > 2 || uv_demand.size() != count || frame_demand.size() != count) {
                failure = unknown(
                    localization::message("message.material-model-source.unsupported_ordinal_source_interface_shape"));
                return false;
            }
            if (!primary_frame_source(snapshot, indices, mesh, failure)) {
                return false;
            }
            const auto &inputs = snapshot.native_vertex_inputs;
            const geometry::ByteSpan header = indices.surface_header.bytes;
            std::uint16_t flags;
            if (diagnostics::Failure read_failure;
                !geometry::u16(header, geometry::index_layout(indices).flags, flags, read_failure)) {
                failure = read_failure;
                return false;
            }
            const auto stride = inputs.multiple_secondary_uv_stride;
            const auto used = [](auto values) {
                return std::ranges::any_of(values, [](bool value) {
                    return value;
                });
            };
            if ((used(uv_demand) || used(frame_demand)) && (flags & 0xc0) != 0x80) {
                failure = unknown(localization::message(
                    "message.material-model-source.ordinal_source_encoding_differs_from_the_selected_mesh"));
                return false;
            }
            if (used(uv_demand)) {
                geometry::ByteSpan uv_sets;
                diagnostics::Failure read_failure;
                if (!geometry::range(header, geometry::index_layout(indices).uv_set_count, 1, uv_sets, read_failure)) {
                    failure = read_failure;
                    return false;
                }
                const auto native_uv_sets = uv_sets.front();
                if (native_uv_sets < 1 || native_uv_sets > 3 || stride != native_uv_sets) {
                    failure = unknown(localization::message(
                        "message.material-model-source.required_ordinal_uv_stride_differs_from_the_selected_mesh"));
                    return false;
                }
            }
            Inputs out;
            out.colors = std::move(colors);
            if (!primary_uv(out, snapshot, mesh, failure)) {
                return false;
            }
            for (std::uint32_t ordinal = 0; ordinal < count; ++ordinal) {
                std::vector<asset::Vec2> uv(mesh.positions.size(), {0, 0});
                if (uv_demand[ordinal]) {
                    if (stride <= ordinal) {
                        failure = unknown(localization::message(
                            "message.material-model-source.required_ordinal_uv_is_outside_source_stride"));
                        return false;
                    }
                    const auto &source = ordinal ? inputs.multiple_secondary_uv1 : inputs.multiple_secondary_uvs;
                    bool matched;
                    if (!descriptor(source,
                            indices,
                            mesh,
                            geometry::index_layout(indices).secondary_uv_offset,
                            ordinal ? "ff25-f0-multiple-secondary-uv1-v1" : "ff25-f0-multiple-secondary-uv-v1",
                            matched,
                            failure)) {
                        return false;
                    }
                    if (source.state != "decoded" || !matched || !source.provenance->stream_offset || !source.values ||
                        source.values->size() != mesh.positions.size()) {
                        failure = unknown(localization::message(
                            "message.material-model-source.required_ordinal_uv_source_is_unresolved_or_differs"));
                        return false;
                    }
                    uv = *source.values;
                    for (const auto &value : uv) {
                        for (const auto lane : value) {
                            if (!std::isfinite(lane)) {
                                failure = unknown(localization::message(
                                    "message.material-model-source.required_ordinal_uv_source_is_non_finite"));
                                return false;
                            }
                        }
                    }
                }
                std::vector<asset::Vec4> frame(mesh.positions.size(), {1, 0, 0, 1});
                if (frame_demand[ordinal]) {
                    const auto &source =
                        ordinal ? inputs.packed_multiple_secondary_normal1 : inputs.packed_multiple_secondary_normal;
                    bool matched;
                    if (!descriptor(source,
                            indices,
                            mesh,
                            ordinal ? geometry::index_layout(indices).normal_transform_1_offset
                                    : geometry::index_layout(indices).normal_transform_0_offset,
                            ordinal ? "ff25-f0-multiple-secondary-normal1-v1" : "ff25-f0-multiple-secondary-normal-v1",
                            matched,
                            failure)) {
                        return false;
                    }
                    if (!matched) {
                        failure = unknown(localization::message(
                            "message.material-model-source.required_ordinal_frame_descriptor_differs"));
                        return false;
                    }
                    if (source.state == "decoded" && source.provenance->stream_offset && source.values &&
                        source.values->size() == mesh.positions.size()) {
                        if (ordinal_angles) {
                            std::ranges::transform(*source.values, frame.begin(), geometry::angular_frame);
                        } else {
                            frame = frames(*source.values);
                        }
                    } else if (source.state == "absent" && !source.provenance->stream_offset) {
                        // 两个原角度 VS 的缺流路径直接选原字 16384。
                        const auto neutral =
                            ordinal_angles ? geometry::angular_frame(16384u) : packed_frame(0xff8080ff);
                        frame.assign(mesh.positions.size(), neutral);
                    } else {
                        failure = unknown(localization::message(
                            "message.material-model-source.required_ordinal_frame_source_is_unresolved_or_differs"));
                        return false;
                    }
                }
                out.texcoords.push_back(std::move(uv));
                out.normal_transforms.push_back(std::move(frame));
            }
            if (diagnostics::Failure validation_failure; !out.validate(mesh.positions.size(), validation_failure)) {
                failure = validation_failure;
                return false;
            }
            output = std::move(out);
            return true;
        }
    } // namespace
    bool eye_preview_context(const Snapshot &snapshot, diagnostics::Failure &failure) {
        const auto *indices = std::get_if<geometry::ParsedIndices>(&snapshot.native_indices);
        const auto &context = snapshot.preview_instance;
        if (!context || !indices || snapshot.static_reference_geometry ||
            context->policy != "ff25.qcodex.fresh-ordinary-eye-instance/3" ||
            context->coordinate_frame != "source_model" || context->model_key != indices->origin.model_key ||
            context->lod != indices->origin.lod || context->native_to_preview != indices->native_to_preview ||
            context->native_to_preview != std::array<std::uint32_t, 3>{0, 2, 1}) {
            failure = {"native_eye_instance_unavailable",
                "No matching frozen fresh ordinary-model eye instance context is available"};
            return false;
        }
        return true;
    }
    bool freeze_eye_preview_context(asset::ModelGeometry &model, diagnostics::Failure &failure) {
        for (auto &mesh : model.meshes) {
            Snapshot snapshot;
            if (!geometry::read_mesh_snapshot(mesh.payload, snapshot, failure)) {
                return false;
            }
            const auto *indices = std::get_if<geometry::ParsedIndices>(&snapshot.native_indices);
            if (!indices || snapshot.static_reference_geometry) {
                continue;
            }
            if (std::format("{:016x}", indices->origin.model_key) != model.logical_key ||
                indices->origin.lod != model.selected_lod) {
                failure = {"invalid_content", "Ordinary preview geometry differs from its retained model source"};
                return false;
            }
            if (!geometry::validate_source_indices(*indices, mesh, failure)) {
                return false;
            }
            // 这是 QCoDex 当前请求的新实例合同：在实际交付的模型坐标中准备、无 authored entity/reuse。
            // 不写原始 header，不声明观察了游戏 pose；后续实际放置仍由 draw 的模型变换提供。
            snapshot.preview_instance = geometry::PreviewInstanceContext{"ff25.qcodex.fresh-ordinary-eye-instance/3",
                "source_model",
                indices->origin.model_key,
                indices->origin.lod,
                indices->native_to_preview};
            std::string encoded;
            constexpr glz::opts options{.format = glz::CBOR, .skip_null_members = false};
            if (const auto error = glz::write<options>(snapshot, encoded)) {
                failure = {"invalid_content", glz::format_error(error, encoded)};
                return false;
            }
            mesh.payload.bytes.assign(encoded.begin(), encoded.end());
        }
        return true;
    }
    bool ordinary_eye(const material_evidence::MaterialSnapshot &raw,
        const MaterialPacket &packet,
        const Snapshot &snapshot,
        const asset::MeshData &mesh,
        Inputs &output,
        MaterialError &failure) {
        if (!raw.preview_request || !is_ordinary_model_draw_request(*raw.preview_request)) {
            failure = diagnostics::Failure{
                "native_eye_instance_unavailable", "Current eye preparation requires the ordinary-model draw request"};
            return false;
        }
        diagnostics::Failure context_failure;
        if (!eye_preview_context(snapshot, context_failure)) {
            failure = context_failure;
            return false;
        }
        const Index *indices;
        if (!parsed_indices(raw, snapshot, mesh, indices, failure) ||
            !primary_uv_source(snapshot, *indices, mesh, failure) ||
            !primary_frame_source(snapshot, *indices, mesh, failure)) {
            return false;
        }
        fastfile::ByteSpan eye_axes;
        if (!packet.runtime_constant(43, 72, eye_axes, failure)) {
            return false;
        }
        std::uint32_t flags;
        if (diagnostics::Failure word_failure; !fastfile::u32(eye_axes, 12, flags, word_failure)) {
            failure = word_failure;
            return false;
        }
        // 当前 MP/SP 分别封口 source125/126 的普通 draw16：fresh-A mask→type6→plain CS z=FFFFF。
        // 各自 24B descriptor+9 的 SHL DL,7 和 tag=-4 发布路径保证布局 bit0=0。
        // 因此当前 PS 不改读 entity84；其 class 仅用于物理寻址，不是这里语义轴的默认值。
        // source_model 合同在模型局部坐标表达 placement 的相对轴；实际 draw 变换在 HLSL 中应用。
        // 原始位置、qtangent 与骨骼 reference 均按 XYZ 原序交付；这里使用同一笛卡尔基。
        // native_to_preview={0,2,1} 仅为索引三角形角点绕序，不能作为 XYZ 轴变换。
        const asset::Vec3 x{1, 0, 0}, y{0, 1, 0}, z{0, 0, 1};
        const auto negate = [](const asset::Vec3 &v) {
            return asset::Vec3{-v[0], -v[1], -v[2]};
        };
        asset::Vec3 a, b, c;
        if (flags & 4u) {
            const float cosine = std::bit_cast<float>((flags & 16u) ? 0x3f7efea4u : 0x3f7afe0du);
            const float sine = std::bit_cast<float>((flags & 16u) ? 0xbdb551d7u : 0x3e498c3bu);
            a = negate(z);
            for (std::size_t lane = 0; lane < 3; ++lane) {
                b[lane] = cosine * x[lane] + sine * y[lane];
                c[lane] = -sine * x[lane] + cosine * y[lane];
            }
        } else {
            // PS packet+84 的所有有效选择位均按原始值执行；未把样本 flags=0 当资格常量。
            a = (flags & 1u) ? ((flags & 2u) ? y : x) : negate(z);
            b = (flags & 1u) ? z : x;
            c = (flags & 2u) ? negate(x) : y;
        }
        const float source_length = std::sqrt(c[0] * c[0] + c[1] * c[1] + c[2] * c[2]);
        Inputs result;
        if (!primary_uv(result, snapshot, mesh, failure)) {
            return false;
        }
        // 组合会将实际 component.reference 旋转烘焙进未 skin 的 N/T，原始 source mesh 的
        // N/T/B 仍由这里按 native qtangent 核验。使用真实三列矩阵求逆，不能假设其严格正交。
        // VS 用实际当前 N/T/B 重建同一个源向量，随后才应用 frame+placement；这不是 UV 拟合。
        if (!mesh.normals || !mesh.tangents || mesh.normals->size() != mesh.positions.size() ||
            mesh.tangents->size() != mesh.positions.size()) {
            failure = diagnostics::Failure{
                "native_eye_instance_unavailable", "Original source eye vertex frame is unavailable"};
            return false;
        }
        const auto cross = [](const std::array<double, 3> &u, const std::array<double, 3> &v) {
            return std::array<double, 3>{
                u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0]};
        };
        const auto dot = [](const std::array<double, 3> &u, const std::array<double, 3> &v) {
            return u[0] * v[0] + u[1] * v[1] + u[2] * v[2];
        };
        result.material_values.resize(4);
        for (auto &channel : result.material_values) {
            channel.reserve(mesh.positions.size());
        }
        for (std::size_t vertex = 0; vertex < mesh.positions.size(); ++vertex) {
            const auto &source_n = (*mesh.normals)[vertex];
            const auto &source_t = (*mesh.tangents)[vertex];
            const std::array<double, 3> n{source_n[0], source_n[1], source_n[2]};
            const std::array<double, 3> t{source_t[0], source_t[1], source_t[2]};
            auto b_frame = cross(n, t);
            for (auto &lane : b_frame) {
                lane *= source_t[3];
            }
            const auto inverse_t = cross(b_frame, n);
            const auto inverse_b = cross(n, t);
            const auto inverse_n = cross(t, b_frame);
            const double determinant = dot(t, inverse_t);
            if (!std::isfinite(determinant) || determinant == 0) {
                failure = diagnostics::Failure{"native_eye_instance_unavailable",
                    std::format("Original source eye vertex frame is degenerate at vertex {}", vertex)};
                return false;
            }
            std::size_t channel = 0;
            for (const auto &axis : {a, b, c}) {
                const std::array<double, 3> value{axis[0], axis[1], axis[2]};
                result.material_values[channel++].push_back({static_cast<float>(dot(value, inverse_t) / determinant),
                    static_cast<float>(dot(value, inverse_b) / determinant),
                    static_cast<float>(dot(value, inverse_n) / determinant),
                    0});
            }
            // fresh row0 的 pupil 为负零；原生 >0 门 false，仍从文件 packet88.x 读取 pupil。
            result.material_values[3].push_back({source_length, std::bit_cast<float>(0x80000000u), 0, 0});
        }
        if (!validate_prepared(result, mesh, 4, failure)) {
            return false;
        }
        output = std::move(result);
        return true;
    }
    bool parsed_indices(const material_evidence::MaterialSnapshot &raw,
        const Snapshot &snapshot,
        const asset::MeshData &mesh,
        const Index *&output,
        MaterialError &failure) {
        const auto *source = std::get_if<Index>(&snapshot.native_indices);
        if (!source || source->state != "source_parsed") {
            failure = unknown(localization::message(
                "message.material-model-source.native_triangle_source_is_uninspected_or_unresolved"));
            return false;
        }
        if (diagnostics::Failure validation_failure;
            !geometry::validate_source_indices(*source, mesh, validation_failure)) {
            failure = validation_failure;
            return false;
        }
        const auto &identity = source->origin.identity;
        const auto &expected = raw.source.identity;
        if (identity.provider != expected.provider || identity.family != expected.family ||
            identity.format_version != expected.format_version ||
            identity.adapter_revision != raw.source.adapter_revision) {
            failure =
                unknown(localization::message("message.material-model-source.native_triangle_source_identity_differs"));
            return false;
        }
        output = source;
        return true;
    }
    bool primary_uv(Inputs &out, const Snapshot &snapshot, const asset::MeshData &mesh, MaterialError &failure) {
        if (!match_primary_uv(snapshot.native_vertex_inputs, mesh, failure)) {
            return false;
        }
        out.texcoords.push_back(*mesh.uvs);
        return true;
    }
    bool primary_uv_source(
        const Snapshot &snapshot, const Index &indices, const asset::MeshData &mesh, MaterialError &failure) {
        return primary_source(snapshot, indices, mesh, false, failure);
    }
    bool primary_frame_source(
        const Snapshot &snapshot, const Index &indices, const asset::MeshData &mesh, MaterialError &failure) {
        return primary_source(snapshot, indices, mesh, true, failure);
    }
    bool primary_default_source(
        const Snapshot &snapshot, const Index &indices, const asset::MeshData &mesh, MaterialError &failure) {
        if (diagnostics::Failure validation_failure; !geometry::validate_native_vertices(snapshot.native_vertex_inputs,
                geometry::index_layout(indices),
                mesh.positions.size(),
                validation_failure)) {
            failure = validation_failure;
            return false;
        }
        const geometry::ByteSpan header = indices.surface_header.bytes;
        const auto check = [&](const auto &source, std::size_t offset, const char *rule) {
            std::uint16_t flags;
            std::uint32_t start;
            if (diagnostics::Failure read_failure;
                !geometry::u16(header, geometry::index_layout(indices).flags, flags, read_failure) ||
                !geometry::u32(header, offset, start, read_failure)) {
                failure = read_failure;
                return false;
            }
            bool matched;
            if (!descriptor(source, indices, mesh, offset, rule, matched, failure)) {
                return false;
            }
            if (source.state != "absent" || flags != 8 || start != UINT32_MAX || !matched) {
                failure = unknown(localization::message(
                    "message.material-model-source.original_primary_only_vertex_default_is_unresolved_or_differs"));
                return false;
            }
            return true;
        };
        const auto &inputs = snapshot.native_vertex_inputs;
        return check(inputs.packed_colors, geometry::index_layout(indices).color_offset, "ff25-f0-native-vertex-v1") &&
            check(inputs.secondary_uvs,
                geometry::index_layout(indices).secondary_uv_offset,
                "ff25-f0-native-vertex-v1") &&
            check(inputs.packed_secondary_normal,
                geometry::index_layout(indices).secondary_frame_offset,
                "ff25-f0-secondary-normal-v1");
    }
    bool coverage_alpha(const Snapshot &snapshot,
        const Index &indices,
        const asset::MeshData &mesh,
        Colors &output,
        MaterialError &failure) {
        const auto &source = snapshot.native_vertex_inputs.packed_colors;
        std::uint16_t flags;
        if (diagnostics::Failure read_failure;
            !geometry::u16(indices.surface_header.bytes, geometry::index_layout(indices).flags, flags, read_failure)) {
            failure = read_failure;
            return false;
        }
        bool matched;
        if (!descriptor(source,
                indices,
                mesh,
                geometry::index_layout(indices).color_offset,
                "ff25-f0-native-vertex-v1",
                matched,
                failure)) {
            return false;
        }
        if (!matched) {
            failure = unknown(
                localization::message("message.material-model-source.original_coverage_alpha_descriptor_differs"));
            return false;
        }
        if (source.state == "absent" && !(flags & 5)) {
            output = asset::Vec4{1, 1, 1, 1};
            return true;
        }
        if (source.state == "decoded" && (flags & 1) && source.values &&
            source.values->size() == mesh.positions.size()) {
            std::vector<asset::Vec4> colors;
            colors.reserve(mesh.positions.size());
            for (const auto word : *source.values) {
                const auto alpha = static_cast<float>((word >> 24) & 255) * std::bit_cast<float>(0x3b808081u);
                colors.push_back({alpha, alpha, alpha, alpha});
            }
            output = std::move(colors);
            return true;
        }
        failure = unknown(localization::message(
            "message.material-model-source.original_coverage_alpha_source_is_unresolved_or_differs"));
        return false;
    }
    bool consumes_secondary(const MaterialDemand &demand, bool &consumed, MaterialError &failure) {
        for (std::uint32_t layer = 0; layer < demand.layer_count(); ++layer) {
            bool active;
            if (!demand.layer_active(layer, active, failure)) {
                return false;
            }
            if (!active) {
                continue;
            }
            bool uv;
            if (!demand.uv_consumed(layer, uv, failure)) {
                return false;
            }
            if (!uv) {
                continue;
            }
            std::array<std::uint32_t, 4> words;
            if (!demand.control_words(layer, words, failure)) {
                return false;
            }
            if ((words[0] & (1u << 21)) != 0u) {
                consumed = true;
                return true;
            }
        }
        consumed = false;
        return true;
    }

    bool ordinal(const MaterialDemand &demand,
        const Snapshot &snapshot,
        const Index &indices,
        const asset::MeshData &mesh,
        Colors colors,
        bool ordinal_angles,
        material::VertexMaterialInputs &operation_output,
        MaterialError &operation_failure) {

        const auto &contract = demand.contract();
        std::string mode;
        if (diagnostics::Failure mode_failure;
            !materials::declarations::optional(contract, "geometry", std::string{}, mode, mode_failure)) {
            operation_failure = mode_failure;
            return false;
        }
        unsigned int count;
        if (diagnostics::Failure count_failure;
            !materials::declarations::optional(contract, "multiple_uv_channels", 1u, count, count_failure)) {
            operation_failure = count_failure;
            return false;
        }
        if (ordinal_angles) {
            // 原两层、三层程序在每个后层都使用对应的 UV 与角度/符号流。
            count = demand.layer_count() - 1u;
        }
        std::array<bool, 2> uv{}, frame{};
        if (count < 1 || count > 2) {
            operation_failure = unknown(qcodex::localization::message(
                "message.material-model-source.unsupported_ordinal_source_interface_shape"));
            return false;
        }
        for (std::uint32_t ordinal = 0; ordinal < count; ++ordinal) {
            bool read_1;
            if (!demand.uv_consumed(ordinal + 1, read_1, operation_failure)) {
                return false;
            }

            bool read_2;
            if (!demand.height_affine(ordinal + 1, read_2, operation_failure)) {
                return false;
            }

            const bool local = std::move(read_1), height = std::move(read_2);
            uv[ordinal] = local || height;
            bool read_3;
            if (!demand.frame_consumed(ordinal + 1, read_3, operation_failure)) {
                return false;
            }

            frame[ordinal] = std::move(read_3);
        }
        if (ordinal_angles || mode == "inspected_multiple" || mode == "packed_multiple") {
            // The original count-one packed producer consumes its sole UV/frame
            // even when a programme's later-layer demand would otherwise omit it.
            if (mode == "packed_multiple" && count == 1) {
                uv[0] = true;
                frame[0] = true;
            }
            Inputs out;
            if (!multiple(snapshot,
                    indices,
                    mesh,
                    std::move(colors),
                    count,
                    std::span(uv).first(count),
                    std::span(frame).first(count),
                    ordinal_angles,
                    out,
                    operation_failure)) {
                return false;
            }
            if (mode == "packed_multiple") {
                if (!append_q(out, snapshot, indices, mesh, operation_failure)) {
                    return false;
                }
            }
            operation_output = std::move(out);
            return true;
        }
        Inputs out;
        out.colors = std::move(colors);
        if (mode == "inspected_primary" || mode == "packed_primary" || mode == "packed_scope_optical") {
            if (!primary_frame_source(snapshot, indices, mesh, operation_failure)) {
                return false;
            }

            if (!primary_uv(out, snapshot, mesh, operation_failure)) {
                return false;
            }

            if (mode == "packed_primary" || mode == "packed_scope_optical") {
                if (!append_q(out, snapshot, indices, mesh, operation_failure)) {
                    return false;
                }
            }
            if (mode == "packed_scope_optical" &&
                !append_scope_position(out, snapshot, indices, mesh, operation_failure)) {
                return false;
            }
            operation_output = std::move(out);
            return true;
        }
        if (mode != "inspected_layered" && mode != "packed_layered" && mode != "ordinary_layered" &&
            mode != "primary_or_ordinary_layered") {
            operation_failure = unknown(qcodex::localization::message(
                "message.material-model-source.native_geometry_contract_absent_or_unsupported"));
            return false;
        }
        // Layered publication keeps the same primary descriptor/frame provenance
        // checks as the primary-only producer, independently of secondary demand.
        if (!primary_frame_source(snapshot, indices, mesh, operation_failure)) {
            return false;
        }

        bool requested;
        if (!consumes_secondary(demand, requested, operation_failure)) {
            return false;
        }
        if (requested) {
            if (!layer_sources(snapshot, indices, mesh, operation_failure)) {
                return false;
            }
        }
        if (!primary_uv(out, snapshot, mesh, operation_failure)) {
            return false;
        }

        if (requested) {
            if (!secondary(out, snapshot, indices, mesh, operation_failure)) {
                return false;
            }
        }
        if (mode == "packed_layered") {
            if (!append_q(out, snapshot, indices, mesh, operation_failure)) {
                return false;
            }
        }
        operation_output = std::move(out);
        return true;
    }
    bool validate_prepared(
        const Inputs &out, const asset::MeshData &mesh, std::uint32_t channels, MaterialError &operation_failure) {

        if (out.texcoords.empty() || out.texcoords.size() > 4) {
            operation_failure = unknown(qcodex::localization::message(
                "message.material-model-source.native_uv_channels_exceed_the_finite_signed_wrapping_domain"));
            return false;
        }
        for (const auto &channel : out.texcoords) {
            if (channel.empty()) {
                operation_failure = unknown(qcodex::localization::message(
                    "message.material-model-source.native_uv_channels_exceed_the_finite_signed_wrapping_domain"));
                return false;
            }
            for (const auto &uv : channel) {
                for (auto v : uv) {
                    if (!std::isfinite(v) || v < -2147483648.0f || v > 2147483520.0f) {
                        operation_failure = unknown(qcodex::localization::message(
                            "message.material-model-source.native_uv_channels_exceed_the_finite_signed_wrapping_domain"));
                        return false;
                    }
                }
            }
        }
        if (out.material_values.size() != channels) {
            operation_failure = unknown(qcodex::localization::message(
                "message.material-model-source.native_attributes_do_not_satisfy_the_shader_vertex_interface"));
            return false;
        }
        if (diagnostics::Failure validation_failure; !out.validate(mesh.positions.size(), validation_failure)) {
            operation_failure = validation_failure;
            return false;
        }

        return true;
    }
    bool ScenePoses::prepare(MaterialError &failure) {
        const auto classify = [](const asset::SceneTransform &m) {
            if (std::ranges::any_of(m,
                    [](float v) {
                return !std::isfinite(v);
            }) ||
                m[3] != 0 || m[7] != 0 || m[11] != 0 || m[15] != 1) {
                return Pose::invalid_affine;
            }
            const std::array<std::array<double, 3>, 3> c = {
                {{m[0], m[1], m[2]}, {m[4], m[5], m[6]}, {m[8], m[9], m[10]}}};
            const auto dot = [](const auto &a, const auto &b) {
                return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
            };
            const std::array<double, 3> lengths = {dot(c[0], c[0]), dot(c[1], c[1]), dot(c[2], c[2])};
            const auto determinant = c[0][0] * (c[1][1] * c[2][2] - c[1][2] * c[2][1]) -
                c[1][0] * (c[0][1] * c[2][2] - c[0][2] * c[2][1]) + c[2][0] * (c[0][1] * c[1][2] - c[0][2] * c[1][1]);
            const auto tolerance = lengths[0] * 0.0002;
            if (lengths[0] <= 0 || !std::isfinite(determinant) || determinant <= 0 ||
                std::ranges::any_of(lengths,
                    [&](double v) {
                return std::abs(v - lengths[0]) > tolerance;
            }) ||
                std::abs(dot(c[0], c[1])) > tolerance || std::abs(dot(c[0], c[2])) > tolerance ||
                std::abs(dot(c[1], c[2])) > tolerance) {
                return Pose::non_uniform;
            }
            return Pose::uniform;
        };

        std::vector<Pose> result(this->scene->meshes.size(), Pose::unplaced);
        const auto retain = [&](std::uint32_t mesh_index, Pose pose) {
            if (mesh_index < result.size() &&
                (result[mesh_index] == Pose::unplaced || result[mesh_index] == Pose::uniform)) {
                result[mesh_index] = pose;
            }
        };
        // 直接摆放先于模型摆放，任一网格始终保留实际遇到的首个失败。
        for (const auto &instance : this->scene->instances) {
            if (this->stop.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            retain(instance.mesh_index, classify(instance.transform));
        }
        for (const auto &instance : this->scene->model_instances) {
            if (this->stop.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            if (instance.model_index >= this->scene->models.size()) {
                continue;
            }
            const auto pose = classify(instance.transform);
            for (const auto &lod : this->scene->models[instance.model_index].lods) {
                for (const auto mesh_index : lod.meshes) {
                    retain(mesh_index, pose);
                }
            }
        }
        this->poses = std::move(result);
        return true;
    }

    bool ScenePoses::require_uniform(std::uint32_t mesh_index, MaterialError &failure) {
        if (this->scene && !this->poses && !prepare(failure)) {
            return false;
        }
        const auto pose = this->poses && mesh_index < this->poses->size() ? (*this->poses)[mesh_index] : Pose::unplaced;
        switch (pose) {
        case Pose::uniform:
            return true;
        case Pose::invalid_affine:
            failure = unknown(
                localization::message("message.material-model-source.static_reference_placement_is_not_finite_affine"));
            return false;
        case Pose::non_uniform:
            failure = unknown(localization::message(
                "message.material-model-source.static_reference_placement_exceeds_positive_uniform_scale_and_rotation_domain"));
            return false;
        default:
            failure = unknown(
                localization::message("message.material-model-source.static_reference_mesh_has_no_scene_placement"));
            return false;
        }
    }

    bool ScenePoses::spline_placements(std::uint32_t mesh_index, SplinePlacements &output, MaterialError &failure) {
        if (!this->scene || mesh_index >= this->scene->meshes.size()) {
            failure = diagnostics::Failure{"invalid_content", "Spline placement mesh exceeds the actual Scene"};
            return false;
        }
        if (!this->spline_index) {
            const auto &scene = *this->scene;
            std::vector<std::vector<std::uint32_t>> spline_meshes(scene.models.size());
            for (std::size_t index = 0; index < scene.models.size(); ++index) {
                if (this->stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                auto &members = spline_meshes[index];
                for (const auto &lod : scene.models[index].lods) {
                    for (const auto mesh : lod.meshes) {
                        if (mesh < scene.meshes.size() && scene.meshes[mesh].payload.format == "ff25.spline_mesh") {
                            members.push_back(mesh);
                        }
                    }
                }
                // 同一网格即使出现在同一模型的多个 LOD，也只核验该模型摆放一次。
                std::ranges::sort(members);
                members.erase(std::unique(members.begin(), members.end()), members.end());
            }

            IndexedSplinePlacements indexed;
            indexed.by_mesh.resize(scene.meshes.size());
            indexed.direct.resize(scene.meshes.size());
            for (const auto &instance : scene.model_instances) {
                if (this->stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                if (instance.model_index >= spline_meshes.size()) {
                    indexed.invalid_model = true;
                    break;
                }
                for (const auto mesh : spline_meshes[instance.model_index]) {
                    indexed.by_mesh[mesh].push_back(&instance);
                }
            }
            for (const auto &instance : scene.instances) {
                if (this->stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                if (instance.mesh_index < indexed.direct.size()) {
                    indexed.direct[instance.mesh_index] = true;
                }
            }
            this->spline_index = std::move(indexed);
        }
        const auto &indexed = *this->spline_index;
        output = {indexed.by_mesh[mesh_index], indexed.direct[mesh_index], indexed.invalid_model};
        return true;
    }

    bool source_scene_coordinates(const material_evidence::MaterialSnapshot &raw,
        const asset::SceneGeometry &scene,
        std::uint32_t mesh_index,
        const Snapshot &snapshot,
        ScenePoses &poses,
        MaterialError &operation_failure) {
        if (!snapshot.static_reference_geometry || mesh_index >= scene.meshes.size()) {
            operation_failure = unknown(localization::message(
                "message.material-model-source.source_coordinates_require_current_static_scene_geometry"));
            return false;
        }
        const Index *source;
        if (!parsed_indices(raw, snapshot, scene.meshes[mesh_index], source, operation_failure)) {
            return false;
        }
        const auto &origin = source->origin;
        std::optional<std::pair<std::size_t, std::size_t>> owner;
        for (std::size_t model = 0; model < scene.models.size(); ++model) {
            for (std::size_t level = 0; level < scene.models[model].lods.size(); ++level) {
                for (auto index : scene.models[model].lods[level].meshes) {
                    if (index == mesh_index) {
                        if (owner) {
                            operation_failure = unknown(qcodex::localization::message(
                                "message.material-model-source.source_coordinates_have_duplicate_model_or_lod_ownership"));
                            return false;
                        }
                        owner = std::pair{model, level};
                    }
                }
            }
        }
        if (!owner) {
            operation_failure = unknown(qcodex::localization::message(
                "message.material-model-source.source_coordinates_have_no_original_static_model_lod_owner"));
            return false;
        }
        if (origin.lod != owner->second || std::ranges::any_of(scene.instances, [&](const auto &instance) {
            return instance.mesh_index == mesh_index;
        })) {
            operation_failure = unknown(localization::message(
                "message.material-model-source.source_coordinate_lod_or_instance_ownership_differs"));
            return false;
        }
        const auto &model = scene.models[owner->first];
        for (std::size_t level = 0; level < model.lods.size(); ++level) {
            for (const auto index : model.lods[level].meshes) {
                if (index >= scene.meshes.size()) {
                    operation_failure = unknown(
                        localization::message("message.material-model-source.source_model_mesh_index_exceeds_scene"));
                    return false;
                }
                const auto &mesh = scene.meshes[index];
                Snapshot retained;
                if (diagnostics::Failure read_failure;
                    !geometry::read_mesh_snapshot(mesh.payload, retained, read_failure)) {
                    operation_failure = read_failure;
                    return false;
                }
                const Index *indices;
                if (!parsed_indices(raw, retained, mesh, indices, operation_failure)) {
                    return false;
                }
                if (indices->origin.model_key != origin.model_key || indices->origin.lod != level ||
                    !retained.static_reference_geometry || mesh.skin) {
                    operation_failure = unknown(localization::message(
                        "message.material-model-source.static_model_coordinates_and_lod_source_differ"));
                    return false;
                }
                std::uint32_t start;
                if (diagnostics::Failure read_failure; !geometry::u32(indices->surface_header.bytes,
                        geometry::index_layout(*indices).position_offset,
                        start,
                        read_failure)) {
                    operation_failure = read_failure;
                    return false;
                }
                const auto buffer = indices->buffer_bytes;
                if (start == UINT32_MAX || start > buffer ||
                    std::uint64_t(mesh.positions.size()) * 8 > buffer - start) {
                    operation_failure = unknown(localization::message(
                        "message.material-model-source.static_source_positions_exceed_original_shared_buffer"));
                    return false;
                }
            }
        }
        return poses.require_uniform(mesh_index, operation_failure);
    }
} // namespace qcodex::asset_readers::ff25::native::material_model_source
