#include <qcodex/asset_readers/iw_fastfile/lighting_signature.hpp>
#include <qcodex/measurement/scope.hpp>
#include "../parallel_read.hpp"
#include <qcodex/localization/message.hpp>
// Native material relationships and source fields from preview/appearance/controller.rs.
#include "materials.hpp"
#include "material_preview.hpp"
#include "geometry.hpp"
#include "world_deformation.hpp"
#include "world_evidence.hpp"
#include "images.hpp"
#include "image_resource.hpp"
#include "material_packet.hpp"
#include "model_record.hpp"
#include "read_progress.hpp"
#include <qcodex/asset_readers/model/encoding.hpp>
#include <qcodex/asset_readers/model/material_preview.hpp>
#include <qcodex/materials/geometry.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <qcodex/io/path.hpp>
#include <algorithm>
#include <cmath>
#include <bit>
#include <format>
#include <tuple>

namespace qcodex::asset_readers::ff25::native::material_evidence {
    bool retain(const MaterialSnapshot &record, asset::ProviderPayload &output, diagnostics::Failure &failure) {
        std::string bytes;
        constexpr glz::opts options{.format = glz::CBOR, .skip_null_members = false};
        if (const auto error = glz::write<options>(record, bytes)) {
            failure = {"invalid_content", glz::format_error(error, bytes)};
            return false;
        }
        output = {"native", "ff25.material", 2, std::vector<std::uint8_t>(bytes.begin(), bytes.end())};
        return true;
    }
    /// @brief 只解码本提供方的当前版本，完整消费并验证所有必需键后才发布记录。
    bool read(const asset::ProviderPayload &payload, MaterialSnapshot &output, diagnostics::Failure &failure) {
        if (payload.provider_id != "native" || payload.format != "ff25.material" || payload.version != 2) {
            failure = {"invalid_content", "Native material source payload format differs"};
            return false;
        }
        MaterialSnapshot candidate;
        constexpr glz::opts options{.format = glz::CBOR,
            .error_on_unknown_keys = false,
            .skip_null_members = false,
            .error_on_missing_keys = true};
        const auto error = glz::read<options>(candidate, payload.bytes);
        if (error || error.count != payload.bytes.size()) {
            failure = {"invalid_content", "Invalid retained native material payload"};
            return false;
        }
        output = std::move(candidate);
        return true;
    }
}
namespace qcodex::asset_readers::ff25::native {
    namespace {
        using namespace fastfile;
        namespace iw_model = qcodex::asset_readers::model;

        /// @brief 薄片按面取标量，方向型程序另传八面体坐标和锥角。
        enum class SelfVisibility {
            none,
            front,
            sided,
            directional
        };

        /// @brief 世界 VS 传逐层 UV 与附加切线系。RGB 保存各层的原始角度及符号，A 留给覆盖。
        bool read_world_layers(const asset::MeshData &mesh, material::VertexMaterialInputs &inputs) {
            WorldSnapshot source;
            diagnostics::Failure failure;
            if (!read_world_snapshot(mesh.payload, source, failure)) {
                return false;
            }
            const auto count = mesh.positions.size();
            const auto layers = source.source_uv_layers;
            const auto &uv = source.uv_layers.values;
            if (!uv || uv->size() != count || !layers || layers > 4 || source.packed_normal_transforms.size() != 3) {
                return false;
            }
            inputs.texcoords.resize(layers);
            for (auto &channel : inputs.texcoords) {
                channel.reserve(count);
            }
            std::vector<asset::Vec4> frames(count, {-1.f, -1.f, -1.f, 1.f});
            for (std::size_t vertex = 0; vertex < count; ++vertex) {
                const auto &coordinates = (*uv)[vertex];
                if (coordinates.size() != layers) {
                    return false;
                }
                for (std::size_t layer = 0; layer < layers; ++layer) {
                    const auto &pair = coordinates[layer];
                    inputs.texcoords[layer].push_back({std::bit_cast<float>(pair[0]), std::bit_cast<float>(pair[1])});
                }
            }
            for (std::size_t layer = 1; layer < layers; ++layer) {
                const auto &frame = source.packed_normal_transforms[layer - 1];
                if (!frame.values && frame.state != "absent") {
                    return false;
                }
                if (frame.values && frame.values->size() != count) {
                    return false;
                }
                // VS %154、214–219。未提供角度流时取零弧度。负值标记共用主 UV 的层。
                for (std::size_t vertex = 0; vertex < count; ++vertex) {
                    frames[vertex][layer - 1] =
                        frame.values ? static_cast<float>((*frame.values)[vertex] & 65535u) : 16384.f;
                }
            }
            const auto &colors = source.packed_colors;
            if (colors.values) {
                if (colors.values->size() != count) {
                    return false;
                }
                for (std::size_t vertex = 0; vertex < count; ++vertex) {
                    frames[vertex][3] = static_cast<float>((*colors.values)[vertex] >> 24u) / 255.f;
                }
            }
            inputs.colors = std::move(frames);
            return true;
        }

        /// @brief 缺省颜色使用单位权重，副 UV 流明确缺席时由 VS 复用主坐标。
        template<bool secondary, SelfVisibility visibility = SelfVisibility::none>
        bool read_vertex_inputs(const asset::MeshData &mesh, material::VertexMaterialInputs &inputs) {
            geometry::MeshSnapshot snapshot;
            diagnostics::Failure failure;
            const auto curve =
                mesh.payload.format == "ff25.spline_mesh" || mesh.payload.format == "ff25.procedural_rest_mesh";
            if (curve ? !curve_material_source(mesh, snapshot)
                      : !geometry::read_mesh_snapshot(mesh.payload, snapshot, failure)) {
                return false;
            }
            if constexpr (secondary) {
                const auto &uv = snapshot.native_vertex_inputs.secondary_uvs;
                if (!mesh.primary_uvs() || (!uv.values && uv.state != "absent")) {
                    return false;
                }
                inputs.texcoords.push_back(*mesh.primary_uvs());
                inputs.texcoords.push_back(uv.values ? *uv.values : *mesh.primary_uvs());
                // 模型 VS 的 SCEONDARY_NORMAL 是四个独立的归一化字节，插值后由 PS 逐行点乘。
                const auto &frame = snapshot.native_vertex_inputs.packed_secondary_normal;
                if ((!frame.values && frame.state != "absent") ||
                    (frame.values && frame.values->size() != mesh.positions.size())) {
                    return false;
                }
                auto &matrices = inputs.normal_transforms.emplace_back();
                matrices.reserve(mesh.positions.size());
                for (std::size_t i = 0; i < mesh.positions.size(); ++i) {
                    const auto word = frame.values ? (*frame.values)[i] : 0xff8080ffu;
                    asset::Vec4 matrix{};
                    for (unsigned j = 0; j < 4; ++j) {
                        matrix[j] = float((word >> (8u * j)) & 255u) * (2.f / 255.f) - 1.f;
                    }
                    matrices.push_back(matrix);
                }
            }
            if constexpr (visibility != SelfVisibility::none) {
                const auto &self = snapshot.native_vertex_inputs.packed_self_visibility;
                if (self && self->values) {
                    if (!mesh.primary_uvs() || self->values->size() != mesh.positions.size()) {
                        return false;
                    }
                    if constexpr (!secondary) {
                        inputs.texcoords.push_back(*mesh.primary_uvs());
                        inputs.texcoords.emplace_back(mesh.positions.size());
                    }
                    // 模型 UV2/3 在组装时复用为两对标量，世界多层保留自己的坐标。
                    inputs.texcoords.reserve(4);
                    auto &occlusion = inputs.texcoords.emplace_back();
                    if constexpr (visibility == SelfVisibility::directional) {
                        inputs.texcoords.emplace_back().reserve(mesh.positions.size());
                    }
                    occlusion.reserve(mesh.positions.size());
                    for (const auto word : *self->values) {
                        const float front = word ? float((word >> 18u) & 127u) / 127.f : 1.f;
                        const float back =
                            word && visibility == SelfVisibility::sided ? float(word >> 25u) / 127.f : front;
                        if constexpr (visibility == SelfVisibility::directional) {
                            // 存 1-b 和 a。零字或缺流都得到 (0,0)，八面体 x 加一保留缺省标记。
                            occlusion.push_back({1.f - front, float(word >> 25u) / 127.f});
                            inputs.texcoords.back().push_back(
                                {word ? float((word & 511u) + 1u) : 0.f, float((word >> 9u) & 511u)});
                        } else {
                            occlusion.push_back({1.f - front, 1.f - back});
                        }
                    }
                }
            }
            const auto &channel = snapshot.native_vertex_inputs.packed_colors;
            if (!channel.values) {
                return channel.state == "absent";
            }
            if (channel.values->size() != mesh.positions.size()) {
                return false;
            }
            std::vector<asset::Vec4> values;
            values.reserve(mesh.positions.size());
            for (auto word : *channel.values) {
                // 保留原字节顺序。主色在层选择时重排，预通道只读高字节。
                values.push_back({float(word & 255u) / 255.f,
                    float((word >> 8u) & 255u) / 255.f,
                    float((word >> 16u) & 255u) / 255.f,
                    float(word >> 24u) / 255.f});
            }
            inputs.colors = std::move(values);
            return true;
        }
    }
    /** @brief 从已校验的材质包准备首层基础色及可解释的局部输入，独立于原生程序命中。 */
    std::optional<iw_model::BasicMaterialInput> basic_slot_input(const material_evidence::MaterialSnapshot &raw,
        std::size_t image_count,
        asset::DataDiagnostic &failure,
        const iw_model::BasicMaterialInput::ColorDistribution &distribution) {
        if (!raw.gpu_layout || raw.gpu_layout->matches_header != true || raw.gpu_layout->layer_count == 0u) {
            failure = {"native_slot_layout_unavailable", "The native texture slots cannot be verified in this layout"};
            return {};
        }
        MaterialError issue;
        const auto packet = MaterialPacket::program_inputs(raw, image_count);
        iw_model::BasicMaterialInput input;
        const auto &layout = *raw.gpu_layout;
        const auto has = [&](std::string_view kind, unsigned resource, std::uint64_t offset) {
            return std::ranges::any_of(layout.binding_offsets, [&](const auto &field) {
                return field.kind == kind && field.resource == resource && field.offset == offset;
            });
        };
        // 只有一个请求且无层输入的辅助绘制不能按普通主色补全。
        if (layout.layer_stride == 0 && raw.techset_snapshot) {
            const auto &set = *raw.techset_snapshot;
            if (set.techniques.size() == 1 && layout.prefix_textures_offset == layout.first_layer_offset) {
                const material_evidence::Technique *only = nullptr;
                NativePassState pass;
                if (require_material_pass(raw, 0u, only, issue) && material_pass_state(*only, pass, issue) &&
                    !pass.rt0.write_mask && !pass.depth_write && pass.depth_stencil.stencil &&
                    pass.depth_stencil.stencil->write_mask) {
                    const auto &stencil = *pass.depth_stencil.stencil;
                    if (layout.binding_offsets.empty() && only->shaders.size() >= 2 && only->shaders[0] &&
                        only->shaders[0]->stage == "vs" && only->shaders[1] && only->shaders[1]->stage == "ps" &&
                        !only->shaders[1]->bytecode_size && pass.depth_test &&
                        pass.depth_stencil.compare == material::Compare::greater_equal && stencil.read_mask == 0 &&
                        stencil.write_mask == 2 &&
                        stencil.front ==
                            material::StencilFace{material::Compare::always,
                                material::StencilOp::keep,
                                material::StencilOp::keep,
                                material::StencilOp::replace} &&
                        stencil.back == material::StencilFace{}) {
                        auto &state = input.stencil_only.emplace();
                        state.two_sided = pass.two_sided;
                        state.depth_stencil = pass.depth_stencil;
                        // 公共状态以正向深度表示，提交时再转换为反向深度。
                        state.depth_stencil->compare = material::Compare::less_equal;
                        // 独立预览仅标记本位，原版动态参考值不在 technique 中。
                        state.stencil_reference = 2u;
                        input.issues.push_back({material::IssueSeverity::warning,
                            "algorithm",
                            "native_scope_stencil_context",
                            "stencil",
                            "Preview marks bit 1 at mesh depth without game view flags or runtime stencil reference"});
                        return input;
                    }
                    failure = {
                        "native_stencil_only", "Stencil-only request requires the original attachment and reference"};
                    return {};
                }
                if (layout.binding_offsets.empty() && require_material_pass(raw, 9u, only, issue)) {
                    failure = {"native_request9_only", "Request 9 has no material inputs or ordinary colour pass"};
                    return {};
                }
            }
            if (has("constant", 58, 40) && has("texture", 31, 56)) {
                ByteSpan constant;
                if (!packet.scoped_constant(58, {}, constant, issue) ||
                    !packet.scoped_texture(31, {}, input.color, issue)) {
                    const auto reason = material_failure(issue);
                    failure = {"native_sky_binding", reason.message};
                } else {
                    failure = {"native_sky_projection", "C58/R31 projection requires scene sky selection and radiance"};
                }
                return {};
            }
        }
        const auto warning = [&](const char *code, const char *behavior, localization::Text reason) {
            input.issues.push_back({material::IssueSeverity::warning, "algorithm", code, behavior, std::move(reason)});
        };

        const material_evidence::Technique *color = nullptr;
        NativePassState state;
        if (require_material_pass(raw, 18u, color, issue) && material_pass_state(*color, state, issue)) {
            if (color->shaders.size() >= 2 && color->shaders[0] && color->shaders[1]) {
                const auto &vs = *color->shaders[0];
                const auto &ps = *color->shaders[1];
                if (vs.stage == "vs" && ps.stage == "ps") {
                    input.irradiance_interface =
                        iw_fastfile::irradiance_interface(vs.lighting_signature, ps.lighting_signature);
                }
            }
            input.two_sided = *state.two_sided;
            const material_evidence::Technique *depth = nullptr;
            NativePassState prepass;
            input.paired_depth = state.blend == "opaque" && !state.depth_write &&
                state.depth_stencil.compare == material::Compare::equal &&
                require_material_pass(raw, 0u, depth, issue) && material_pass_state(*depth, prepass, issue) &&
                prepass.depth_write && prepass.depth_stencil.compare == material::Compare::greater_equal &&
                prepass.two_sided == state.two_sided;
            if (state.blend == "additive") {
                input.blend = material::BlendMode::additive;
            } else if (state.blend == "translucent") {
                input.blend = material::BlendMode::translucent;
            } else if (state.blend == "premultiplied") {
                input.blend = material::BlendMode::premultiplied;
            }
            if (input.blend) {
                input.depth = !state.depth_test ? material::DepthMode::disabled
                    : state.depth_write         ? material::DepthMode::read_write
                                                : material::DepthMode::read_only;
            }
        } else {
            warning("native_slot_draw_state_approximated",
                "blend_and_depth",
                "The native color pass state is unavailable; the preview uses opaque draw state");
        }

        // 图集按分段识别。附加 C82 / R69 会同时移动纹理表和层首。
        if (layout.layer_stride == 4u && layout.layer_count == 1u && has("constant", 61, 40) &&
            has("constant", 62, 56) && has("texture", 44, layout.prefix_textures_offset) &&
            has("texture", 76, layout.first_layer_offset)) {
            auto &atlas = input.atlas.emplace();
            const auto vector = [&](std::uint8_t resource, auto &target) {
                ByteSpan bytes;
                diagnostics::Failure error;
                if (!packet.scoped_constant(resource, {}, bytes, issue)) {
                    return false;
                }
                for (std::size_t i = 0; i < target.size(); ++i) {
                    if (!geometry::f32(bytes, 4 * i, target[i], error) || !std::isfinite(target[i])) {
                        return false;
                    }
                }
                return true;
            };
            if (!vector(61, atlas.extent) || !vector(62, atlas.center) ||
                !std::ranges::all_of(atlas.extent,
                    [](float value) {
                return value > 0;
            }) ||
                atlas.extent[3] < 1 || std::floor(atlas.extent[3]) != atlas.extent[3] ||
                !packet.scoped_texture(44, {}, input.color, issue) ||
                !packet.scoped_texture(45, {}, atlas.direction, issue) ||
                !packet.scoped_texture(47, {}, atlas.reflectance, issue) ||
                !packet.scoped_texture(48, {}, atlas.depth, issue) ||
                (atlas.extent[3] > 1 && !packet.scoped_texture(49, {}, atlas.contour.emplace(), issue))) {
                failure = {"native_atlas_unavailable", "View atlas geometry or texture inputs unavailable"};
                return {};
            }
            if (has("constant", 82, 120) && has("texture", 69, 160)) {
                warning("native_atlas_variation",
                    "color",
                    "View atlas uses base color without the frame-dependent R69 lookup");
            }
            const material_evidence::Technique *sun = nullptr;
            if (require_material_pass(raw, 5u, sun, issue)) {
                warning("native_atlas_sun_depth",
                    "sun_depth",
                    "View atlas shadow requires light-facing geometry and sampled fragment depth");
            }
            input.read_vertex_inputs = read_vertex_inputs<false>;
            return input;
        }
        if (layout.layer_stride == 0 && input.blend == material::BlendMode::additive &&
            has("texture", 42, layout.prefix_textures_offset) &&
            has("texture", 43, layout.prefix_textures_offset + 4)) {
            const auto &stencil = state.depth_stencil.stencil;
            const material_evidence::Technique *alternate = nullptr;
            if (layout.binding_offsets.size() == 2 && layout.prefix_textures_offset == 40 &&
                require_material_pass(raw, 19u, alternate, issue) && layout.first_layer_offset == 48 &&
                state.depth_test && !state.depth_write &&
                state.depth_stencil.compare == material::Compare::greater_equal && stencil &&
                stencil->read_mask == 128 && !stencil->write_mask &&
                stencil->front.compare == material::Compare::equal) {
                std::uint32_t secondary = 0;
                if (!packet.scoped_texture(42, {}, input.color, issue) ||
                    !packet.scoped_texture(43, {}, secondary, issue)) {
                    failure = {"native_transmission_binding", material_failure(issue).message};
                    return {};
                }
                input.transmission_filter = secondary;
                input.blend = material::BlendMode::accumulation;
                warning("native_scope_transmission_context",
                    "transmission",
                    "Centered white RGB transmission without runtime parallax, scope buffer, bit 7 gating or mixed OIT");
                return input;
            }
            failure = {"native_additive_pair", "R42/R43 require separate coordinates and additive pass outputs"};
            return {};
        }
        // 请求 8/9/14 共用四个层常量，R73 紧跟可选的 R72。前缀随功能变化。
        if (!color && layout.layer_count == 1 && has("constant", 87, layout.first_layer_offset) &&
            has("constant", 93, layout.first_layer_offset + 48) &&
            has("texture",
                73,
                layout.first_layer_offset + (has("texture", 72, layout.first_layer_offset + 64) ? 68 : 64))) {
            const material_evidence::Technique *effect = nullptr;
            if (require_material_pass(raw, 8u, effect, issue) && require_material_pass(raw, 9u, effect, issue) &&
                require_material_pass(raw, 14u, effect, issue)) {
                failure = {"native_effect_projection",
                    "Effect requests 8/9/14 use a compact R73 layer with no ordinary colour pass"};
                return {};
            }
        }
        if (!packet.scoped_texture(71u, 0u, input.color, issue)) {
            const auto reason = material_failure(issue);
            const auto *detail = std::get_if<MaterialInputError>(&issue);
            const auto code = detail && detail->operation == "texture_operand" ? "native_color_operand_absent"
                : detail && detail->storage == MaterialStorage::absent         ? "native_color_reference_absent"
                : detail && detail->storage == MaterialStorage::unreadable     ? "native_color_reference_unreadable"
                : detail && detail->storage == MaterialStorage::ambiguous      ? "native_color_operand_ambiguous"
                                                                               : "native_color_binding_invalid";
            failure = {code, localization::Text("R71 layer 0: ") + reason.message};
            return {};
        }

        std::array<std::uint32_t, 4> prefix{}, control{}, coefficients{}, tint{}, uv{};
        // 两种首层布局共用层内相对位置。长前缀将层首移至 R90，仍用压缩的 UV 字。
        const auto layer_head = [&](std::uint32_t resource, std::uint32_t layer = 0) {
            return layout.layer_stride == 204u && std::ranges::count_if(layout.binding_offsets, [&](const auto &field) {
                return field.kind == "constant" && field.offset == layout.first_layer_offset + layer * 204u &&
                    field.resource == resource;
            }) == 1;
        };
        const bool native_scale = packet.uses_half_layer_uv_scale();
        const bool packed = !native_scale && layer_head(90u);
        // 请求 18 的 R86 模型层。按实际层首校验常量和纹理，208 字节布局在权重前多一个描述符。
        const bool extended_model = layout.layer_stride == 208u && layout.first_layer_offset == 320u;
        const bool model_coordinates = [&] {
            if (!raw.preview_request || raw.preview_request->geometry != material_evidence::PreviewGeometry::model ||
                !color || !layout.matches_header.value_or(false) || !layout.layer_count || layout.layer_count > 4 ||
                !has("constant", 8, 40)) {
                return false;
            }
            if (!extended_model &&
                (layout.layer_stride != 204u ||
                    (layout.first_layer_offset != 104u && layout.first_layer_offset != 120u &&
                        layout.first_layer_offset != 220u))) {
                return false;
            }
            for (unsigned i = 0; i < layout.layer_count; ++i) {
                const auto base = layout.first_layer_offset + layout.layer_stride * i;
                const auto row = 86u + 11u * i;
                const auto slot = 71u + 16u * i;
                if (!has("constant", row, base) || !has("constant", row + 1, base + 16) ||
                    !has("constant", row + 4, base + 64) || !has("constant", row + 10, base + 144) ||
                    !has("texture", slot, base + 160) || !has("texture", slot + 1, base + 164) ||
                    !has("texture", slot + 4, base + 176) ||
                    !has("texture", slot + 10, base + layout.layer_stride - 12)) {
                    return false;
                }
            }
            return true;
        }();
        const bool shifted = !native_scale && (layer_head(86u) || (extended_model && model_coordinates));
        const bool half_layer = native_scale || shifted;
        const auto words = [&](std::uint8_t resource, std::optional<std::uint32_t> layer, auto &output) {
            ByteSpan bytes;
            if (layer) {
                resource = static_cast<std::uint8_t>(resource + *layer * 11u + (packed ? 5u : shifted ? 1u : 0u));
            }
            if (!packet.scoped_constant(resource, layer, bytes, issue)) {
                return false;
            }
            diagnostics::Failure failure;
            for (std::size_t lane = 0; lane < output.size(); ++lane) {
                if (!u32(bytes, lane * 4, output[lane], failure)) {
                    return false;
                }
            }
            return true;
        };
        const auto finite = [](const auto &values) {
            return std::ranges::all_of(values, [](float value) {
                return std::isfinite(value);
            });
        };
        const bool has_prefix = words(8u, {}, prefix);
        // 已解析的 R8.w 控制菲涅耳幂及查表通道。R8.z 同位是不同路径。
        input.short_fresnel = has_prefix && (prefix[3] & 0x2000u) != 0 &&
            std::ranges::any_of(layout.binding_offsets, [](const auto &field) {
            return field.kind == "constant" && field.resource == 8u && field.offset == 40u;
        });
        const bool local_controls = has_prefix && words(85u, 0u, control) && words(89u, 0u, uv);
        const auto uv_selector = (prefix[0] >> 7u) & 7u;
        // 模型请求 18 的 FLAGS 位 30 控制光泽重映射，坐标由位 21 选择。
        const bool model_response = local_controls && model_coordinates;
        // 短前缀的 VS 只提供主 UV，不能据控制位自动构造第二套输入。
        const bool model_frame = model_response && layout.first_layer_offset != 104u;
        const bool static_uv = local_controls && (prefix[2] & 0x20000u) == 0u &&
            ((control[1] & (packed ? 0x2000u : 0x1000u)) != 0u) &&
            (control[0] & (model_response ? 0x200000u : 0x40200000u)) == 0u && (uv[1] >> 16u) == 0u && uv[2] == 0u &&
            uv[3] == 0x3c003c00u;
        // 请求 0/5 的一类 VS 只写距离衰减。限制在已核验的 71 间隔请求组，
        // 另一个请求组有额外方向项，不能仅凭 TechSet bit1 识别。
        const bool masked_depth = raw.techset_snapshot && raw.techset_snapshot->header.bytes.size() >= 10 &&
            (raw.techset_snapshot->header.bytes[8] & 0x20u);
        const auto coverage_group = [&] {
            if (!local_controls || !masked_depth) {
                return false;
            }
            const auto &masks = raw.techset_snapshot->masks;
            return masks.size() >= 3 && (masks[1] & (1ull << (89 - 64))) && (masks[2] & (1ull << (160 - 128)));
        }();
        const auto base = layout.first_layer_offset;
        const bool compact_prefix = !native_scale && !shifted && !packed && base >= 68 &&
            has("constant", 83, base - 52) && has("constant", 77, base - 68);
        // C85 请求 0/5 只取首层 +8/+12 压缩变换和 +172 遮罩。
        // 204/208 在层尾才分歧。即使位 10 关闭，程序仍采样 R74，不能依赖附加层混合成功。
        // 无 C77 的短前缀仍以 C83 结束。只对深度放宽，不据此开启额外主色层。
        const bool compact_depth = !native_scale && !shifted && !packed && base >= 52 &&
            has("constant", 83, base - 52) && has("constant", 8, 40);
        const bool compact_coverage = compact_depth && coverage_group && input.paired_depth && raw.preview_request &&
            raw.preview_request->geometry == material_evidence::PreviewGeometry::model &&
            layout.matches_header.value_or(false) && layout.layer_count >= 1 && layout.layer_count <= 4 &&
            (layout.layer_stride == 204u || layout.layer_stride == 208u) && has("constant", 85, base) &&
            has("constant", 86, base + 16) && has("constant", 89, base + 64) && has("texture", 74, base + 172) &&
            !(control[1] & 1u) && !(prefix[0] & (3u << 21u));
        const bool world_layers = packet.uses_world_layers() && color && !input.blend;
        // 世界请求 0/5 在 VS 读取首组 float2，PS 固定采样层内 +172。
        // 两种签名分别传 COLOR.wxyz 或常量一，技术集和前缀不一致时不推断。
        const bool world_color = has_prefix && (prefix[2] & (1u << 21u));
        const bool world_coverage = world_layers && coverage_group && input.paired_depth && uv_selector == 3u &&
            (layout.first_layer_offset == 100u || layout.first_layer_offset == 104u) &&
            raw.techset_snapshot->header.bytes.size() > 16u &&
            (raw.techset_snapshot->header.bytes[8] & 0x22u) == 0x20u &&
            bool(raw.techset_snapshot->header.bytes[16] & 2u) == world_color && !(prefix[0] & (3u << 21u)) &&
            !(control[1] & 1u);
        // 请求 0 / 5 均在 VS 乘距离平滑衰减。缺少实例末距与场景行 381.y 时保留静态权重。
        // 0x28 组还乘颜色高字节，0x2a 组直接输出衰减量，不得再次乘颜色。
        const bool static_fade = coverage_group && (packet.uses_model_half_uv_scale() || shifted) &&
            (prefix[0] & (3u << 21u)) == (1u << 22u);
        const bool distance_only = coverage_group && (raw.techset_snapshot->header.bytes[8] & 2u) &&
            (static_fade || !(prefix[0] & (3u << 21u)));
        if (input.blend) {
            // 请求 18 的单层透射先求顶点权重 × R74.r，未启用有色透射时两次应用覆盖。
            const auto weight = (control[0] >> 4u) & 7u;
            std::uint32_t mask;
            if (shifted && local_controls && layout.layer_count == 1u && (control[0] & 0x400u) &&
                (weight == 0u || weight == 4u || weight == 5u) && packet.scoped_texture(74u, 0u, mask, issue)) {
                input.coverage = mask;
                input.camera_coverage = true;
                input.coverage_response = (control[0] & 0x800000u) ? 1u : 3u;
                input.unit_coverage_weight = weight == 5u || (prefix[0] & (1u << 27u)) != 0u;
                input.double_coverage = (prefix[1] & 0x400000u) == 0u && (prefix[2] & 0x100000u) == 0u;
                if (!input.unit_coverage_weight) {
                    input.read_vertex_inputs = read_vertex_inputs<false>;
                }
            }
            warning("native_slot_opacity_approximated",
                "opacity",
                input.coverage ? "First-layer coverage is available without dynamic transmission or distortion"
                               : "The native blend mode has no verified opacity response");
        }
        // 请求 0 使用首层 R74.r。选择器 4 重映射为 0，5 直接返回 1。
        // 请求 0 有无采样由技术集决定。首层 bit10 不能把仅执行动态 discard 的程序改成镂空。
        // C86 的请求 0 也直接比较 R74.r × 权重。即使不使用辅助纹理，位 10 仍可能关闭。
        const bool half_coverage = coverage_group && half_layer && has("constant", 86, base) &&
            has("texture", 74, base + 172) && raw.preview_request &&
            raw.preview_request->geometry == material_evidence::PreviewGeometry::model &&
            layout.matches_header.value_or(false) && (layout.layer_stride == 204u || layout.layer_stride == 208u);
        if (input.paired_depth && local_controls && masked_depth &&
            (world_coverage || compact_coverage || half_coverage || (control[0] & 0x400u))) {
            std::uint32_t index;
            const auto weight = (control[0] >> 4u) & 7u;
            if ((weight == 0u || weight == 4u || weight == 5u) && packet.scoped_texture(74u, 0u, index, issue)) {
                input.coverage = index;
                input.camera_coverage = true;
                input.unit_coverage_weight =
                    weight == 5u || (world_coverage ? !world_color : distance_only || (prefix[0] & (1u << 27u)) != 0u);
                const bool clamp_uv = coverage_group && (control[1] & (1u << 28u));
                input.coverage_response = packed ? 2u : !(control[0] & 0x800000u) ? 3u : clamp_uv ? 4u : 1u;
                if (static_fade && weight != 5u) {
                    warning("native_coverage_distance_fade",
                        "depth_coverage",
                        "Static vertex coverage is available without the instance fade distance and view ramp");
                }
                if (!input.unit_coverage_weight) {
                    input.read_vertex_inputs = read_vertex_inputs<false>;
                }
            }
            warning("native_slot_coverage_partial",
                "depth_coverage",
                input.coverage ? "First-layer coverage uses preview sampling without native frame constants"
                               : "The prepass needs an unresolved coverage texture or vertex weight");
        }
        const auto half = [](std::uint32_t word) {
            return iw_model::half_float(static_cast<std::uint16_t>(word));
        };
        // 首层来自前缀实际长度。C85 与 C90 共用相对贴图位置，控制位与缩放编码分别处理。
        const bool file_layers = raw.preview_request &&
            raw.preview_request->geometry == material_evidence::PreviewGeometry::model && layout.layer_count > 1 &&
            layout.matches_header.value_or(false) && has("constant", 8, 40);
        const auto layer_layout = [&](unsigned i, unsigned first_constant) {
            if (i > (UINT8_MAX - 82u) / 16u) {
                return false;
            }
            const auto base = layout.first_layer_offset + i * 204u;
            const auto head = first_constant + 11u * i;
            const auto row = [&](unsigned slot, unsigned offset) {
                return has("texture", slot + 16u * i, base + offset);
            };
            return layer_head(head, i) && has("constant", head + 1, base + 16) &&
                has("constant", head + 6, base + 96) && row(71, 160) && row(72, 164) && row(73, 168) && row(74, 172) &&
                row(75, 176) && row(76, 180) && row(78, 188) && row(81, 192) && row(82, 196);
        };
        const bool packed_layers = file_layers && packed && layer_layout(0, 90);
        const bool compact_layers = file_layers && compact_prefix && layer_layout(0, 85);
        const bool model_layers = (packet.uses_model_half_uv_scale() || shifted || compact_layers) &&
            (!raw.preview_request || raw.preview_request->geometry != material_evidence::PreviewGeometry::world);
        input.folded_normal = local_controls && (model_layers || packed || world_layers);
        // 请求 18，COD25 %6716–6734、COD26 %1538–1558。R8.y bit12 控制背面的切线和副切线。
        if (input.folded_normal && input.two_sided && !input.blend && layout.prefix_constants_offset == 40u) {
            using Backface = decltype(input.backface_normal);
            input.backface_normal = (prefix[1] & 0x1000u) ? Backface::full : Backface::geometric;
        }
        const auto transform = [&](auto &surface, const auto &head, std::uint32_t layer) {
            std::array<std::uint32_t, 4> angle{};
            if (half_layer && !words(95u, layer, angle)) {
                return false;
            }
            const auto word = head[2];
            const std::array scale = half_layer ? std::array{half(word), half(word >> 16u)}
                                                : std::array{half((word << 4u) & 32752u), half((word >> 7u) & 32752u)};
            const asset::Vec2 offset{half(head[3]), half(head[3] >> 16u)};
            const auto rotation = half(half_layer ? angle[0] >> 16u : (word >> 22u) << 5u);
            if (!std::isfinite(scale[0]) || !std::isfinite(scale[1]) || scale[0] <= 0 || scale[1] <= 0 ||
                !std::isfinite(offset[0]) || !std::isfinite(offset[1]) || !std::isfinite(rotation)) {
                return false;
            }
            surface.scale = (world_layers || model_response) && (head[1] & 0x100000u) ? asset::Vec2{1.f, 1.f} : scale;
            surface.offset = offset;
            surface.angle = rotation;
            return true;
        };
        const bool primary_uv = static_uv &&
            (uv_selector == 1u || world_coverage || (model_response && uv_selector == 3u)) &&
            transform(input, control, 0);
        if (!primary_uv) {
            warning("native_slot_uv_approximated",
                "uv",
                "The preview uses primary mesh UV without unsupported native UV controls");
        }
        if (input.camera_coverage && (control[1] & 1u) && coverage_group) {
            std::array<std::uint32_t, 4> plane{}, rates{}, tile{};
            iw_model::BasicMaterialInput::CoverageTransition transition;
            const std::uint8_t first = shifted ? 76u : 75u;
            if (half_coverage && words(first, {}, plane) && words(first + 1, {}, rates) && words(86u, 0u, tile) &&
                packet.scoped_texture(82u, 0u, transition.image, issue)) {
                transition.plane = std::bit_cast<std::array<float, 4>>(plane);
                transition.curve = std::bit_cast<std::array<float, 4>>(rates);
                transition.object_space = (prefix[2] & 32u) != 0;
                if (!transition.object_space) {
                    transition.curve = {half((tile[3] << 4u) & 32752u), half((tile[3] >> 7u) & 32752u), 0, 0};
                }
                transition.reverse = (control[1] & 32u) != 0;
                transition.pulse = (control[1] & 2u) != 0;
                transition.periodic = (control[1] & 6u) == 6u;
                if (finite(transition.plane) && finite(transition.curve)) {
                    input.coverage_transition = transition;
                    warning("native_coverage_progress",
                        "depth_coverage",
                        "Static coverage without entity transition progress");
                }
            }
            if (!input.coverage_transition) {
                warning("native_sun_auxiliary_binding", "sun_depth", "Missing auxiliary coverage inputs");
            }
        }
        // 请求 8 的透射 PS 以首层 +184 的 RGB 和 +32 的低三字节计算光学厚度。
        const material_evidence::Technique *transmission = nullptr;
        if (require_material_pass(raw, 8u, transmission, issue)) {
            NativePassState pass;
            std::uint32_t image;
            std::array<std::uint32_t, 4> multiplier{};
            const auto at = [&](const char *kind, unsigned relative, unsigned resource) {
                return std::ranges::any_of(layout.binding_offsets, [&](const auto &field) {
                    return field.kind == kind && field.offset == layout.first_layer_offset + relative &&
                        field.resource == resource;
                });
            };
            // 请求 8 的 VS 单独读取几何主 UV。单位变换无需依赖相机的坐标选择器。
            std::array<std::uint32_t, 4> angle{};
            const bool projection_uv = primary_uv ||
                (static_uv && control[2] == 0x3c003c00u && !control[3] && words(95u, 0u, angle) && !(angle[0] >> 16u));
            if (projection_uv && model_layers && layer_head(86u) && at("texture", 184, 77) && at("constant", 32, 88) &&
                material_pass_state(*transmission, pass, issue) && pass.blend == "additive" && pass.two_sided &&
                pass.depth_test && !pass.depth_write &&
                pass.depth_stencil.compare == material::Compare::greater_equal && transmission->shaders.size() >= 2 &&
                transmission->shaders[0] && transmission->shaders[1] && transmission->shaders[0]->stage == "vs" &&
                transmission->shaders[1]->stage == "ps" && packet.scoped_texture(77u, 0u, image, issue) &&
                words(87u, 0u, multiplier)) {
                input.transmission = image;
                for (unsigned i = 0; i < 3; ++i) {
                    const float channel = float((multiplier[0] >> (8 * i)) & 255u) / 255.f;
                    input.transmission_tint[i] = channel * channel;
                }
            } else {
                warning("native_transmission_layout",
                    "shadow_transmission",
                    "Unverified transmission inputs or projection state");
            }
        }
        // 请求 5 的阶段、状态和 TechSet 共同决定投影。相机控制字只用于相机。
        const auto prepare_sun = [&]() -> std::optional<asset::SunDepth> {
            const material_evidence::Technique *sun = nullptr;
            NativePassState depth;
            if (!require_material_pass(raw, 5u, sun, issue) || !material_pass_state(*sun, depth, issue) ||
                !depth.depth_write || depth.depth_stencil.compare != material::Compare::greater_equal ||
                !depth.sun_bias || !depth.two_sided || !raw.techset_snapshot ||
                raw.techset_snapshot->header.bytes.size() < 10 || sun->shaders.size() < 2 || !sun->shaders[0] ||
                sun->shaders[0]->stage != "vs" || !sun->shaders[1] || sun->shaders[1]->stage != "ps") {
                warning("native_sun_depth_unavailable", "sun_depth", "Missing directional depth stages or state");
                return {};
            }
            const auto &header = raw.techset_snapshot->header.bytes;
            if (header[9] & 0x40u) {
                warning(
                    "native_sun_explicit_depth", "sun_depth", "Explicit fragment depth needs projection parameters");
                return {};
            }
            asset::SunDepth result{*depth.two_sided};
            if (!masked_depth) {
                return result;
            }
            if (!local_controls ||
                !(packed || model_layers || ((compact_coverage || world_coverage) && input.camera_coverage))) {
                warning("native_sun_layout", "sun_depth", "Unknown shadow layer layout");
                return {};
            }
            // 双采样的进度在实体记录 +224。前缀常量与层纹理按各自的声明寻址。
            if ((control[1] & 1u) && !input.coverage_transition) {
                return {};
            }
            // 请求 5 的单遮罩 PS 将同一插值量复制到四个分量。4 重映射到 0，5 绕过插值直接取一。
            const auto weight = (control[0] >> 4u) & 7u;
            if (((header[8] & 2u) && !distance_only) || weight > 5u ||
                (weight != 5u && !static_fade && (prefix[0] & (3u << 21u)))) {
                warning("native_sun_weight", "sun_depth", "Unverified directional or distance coverage weight");
                return {};
            }
            std::uint32_t mask;
            std::array<std::uint32_t, 4> tile{};
            // 请求 5 直接读取几何主 UV。相机选择器未解时，只接受对应编码的单位变换。
            std::array<std::uint32_t, 4> angle{};
            // C85 的两个 11 位缩放字段都是 0x3c0，最高 10 位旋转为零。
            constexpr auto packed_identity = 0x3c0u | (0x3c0u << 11u);
            const bool identity_uv = static_uv && uv_selector == 3u && !control[3] &&
                (compact_coverage
                        ? control[2] == packed_identity
                        : model_layers && control[2] == 0x3c003c00u && words(95u, 0u, angle) && !(angle[0] >> 16u));
            const bool clamp_uv = (control[1] & (1u << 28u)) != 0u;
            if (!(primary_uv || identity_uv) || !words(86u, 0u, tile) || (tile[0] >> 16u) != 0x101u ||
                (packed && clamp_uv) || !packet.scoped_texture(74u, 0u, mask, issue)) {
                warning("native_sun_mask", "sun_depth", "Unverified primary shadow mask or coordinates");
                return {};
            }
            if (packed) {
                result.coverage = asset::SunCoverage::footprint;
            } else {
                result.coverage =
                    clamp_uv ? asset::SunCoverage::clamped_dimension_gain : asset::SunCoverage::dimension_gain;
            }
            result.vertex_weight = world_coverage ? !input.unit_coverage_weight
                                                  : !distance_only && weight != 5u && !(prefix[0] & (1u << 27u));
            if (result.vertex_weight) {
                input.read_vertex_inputs = read_vertex_inputs<false>;
            }
            input.coverage = mask;
            return result;
        };
        if (state.blend == "opaque") {
            input.sun_depth = prepare_sun();
        }
        // FLAGS29 在平方根域围绕源色重映射，反射率另加两个高字节之差。
        const auto set_tint = [&](auto &surface, std::uint32_t flags, const auto &values) {
            surface.nonlinear_tint = (flags & 0x80000000u) != 0;
            for (std::size_t lane = 0; lane < 3; ++lane) {
                const float channel = float((values[0] >> (8u * lane)) & 255u) / 255.f;
                if (flags & 0x20000000u) {
                    const float target = float((values[1] >> (8u * lane)) & 255u) / 255.f;
                    const float gain = half(values[2 + lane / 2] >> (16 * (lane % 2)));
                    surface.tint[lane] = gain;
                    surface.tint_bias[lane] = target - channel * gain;
                } else {
                    surface.tint[lane] = surface.nonlinear_tint ? channel : channel * channel;
                }
            }
            if (flags & 0x20000000u) {
                surface.remap = true;
                surface.tint_bias[3] = (float(values[1] >> 24u) - float(values[0] >> 24u)) / 255.f;
            }
        };
        // 204 字节层和 172/208 布局的 +24 高半字低字节为距离增益。复用图在单通道分支只读 G。
        const auto diffusion = [&](unsigned i, iw_model::BasicMaterialInput::Diffusion &out) {
            const auto gain = (coefficients[2] >> 16u) & 255u;
            const bool extended = layout.first_layer_offset == 172u && layout.layer_stride == 208u;
            if (input.blend || (layout.layer_stride != 204u && !extended) ||
                !(control[1] & (packed ? 0x2000u : 0x1000u)) || !(control[0] & 0x10000u) || !gain) {
                return;
            }
            std::uint32_t image;
            if (!packet.scoped_texture(static_cast<std::uint8_t>(78u + 16u * i), i, image, issue)) {
                warning("native_diffusion_unavailable", "diffusion", "Missing layer diffusion texture");
                return;
            }
            // 两组伴随主色请求的间距在已核实构建中分别为 71 和 101。不能仅凭文件版本选择。
            const material_evidence::Technique *companion = nullptr;
            input.diffusion_mis = require_material_pass(raw, 89u, companion, issue) &&
                require_material_pass(raw, 160u, companion, issue) &&
                !require_material_pass(raw, 119u, companion, issue);
            out = {image, 2.f * float(gain) / 255.f, (control[0] & 0x1000000u) != 0};
            // 请求 18。R8.y bit22 的另一条路径没有使用此双指数剖面。
            std::array<std::uint32_t, 4> thickness{};
            if (input.camera_coverage && (packed || shifted) && (control[0] & 0x4000u) && !(prefix[1] & 0x400000u) &&
                words(87u, i, thickness)) {
                const float scale = half((thickness[2] << 4u) & 32752u);
                if (std::isfinite(scale) && scale > 0.f) {
                    out.thickness_gain = scale;
                    input.tint_distance = (prefix[0] & 0x20000u) != 0u;
                }
            }
        };
        if (local_controls && words(86u, 0u, coefficients)) {
            diffusion(0, input.diffusion);
            if ((coefficients[0] & 0xffff0000u) == 0x01010000u) {
                input.reflectance_word = coefficients[0];
            }
            input.normal_expected = (control[0] & 0x100u) != 0u;
            input.normal_word = coefficients[1];
            std::uint32_t image = 0;
            if (input.normal_expected && packet.scoped_texture(72u, 0u, image, issue)) {
                input.normal = image;
            }
            if (model_response && (control[0] & 0x40000000u) && input.normal && words(89u, 0u, uv)) {
                const asset::Vec3 curve{half(uv[0]), half(uv[0] >> 16u), half(uv[1])};
                if (std::ranges::all_of(curve, [](float v) {
                    return std::isfinite(v);
                })) {
                    input.gloss_curve = {curve[0], curve[1], curve[2], 1.f};
                } else {
                    warning("native_slot_gloss", "normal", "Non-finite gloss remapping coefficients");
                }
            }
            const bool local_tint =
                (control[0] & 0x80u) != 0u && (control[0] & (model_response ? 0x200000u : 0x40200000u)) == 0u;
            if (local_tint && words(88u, 0u, tint)) {
                set_tint(input, control[0], tint);
                // C8.z bit22 仅声明逐实例标量。首层仍由 C85.x bit7 和实际 C81/R69 配对控制。
                if ((prefix[2] & 0x400000u) && !packed && !shifted && !input.atlas &&
                    (distribution.value >= 0 || distribution.image)) {
                    std::array<std::uint32_t, 4> values{};
                    iw_model::BasicMaterialInput::InstanceColor color_input;
                    color_input.distribution = distribution;
                    for (unsigned lane = 0; lane < 3; ++lane) {
                        color_input.center[lane] = float((tint[1] >> (8u * lane)) & 255u) / 255.f;
                        color_input.gain[lane] = half(tint[2 + lane / 2] >> (16 * (lane % 2)));
                    }
                    const bool controls_available = words(81u, {}, values);
                    color_input.controls = std::bit_cast<asset::Vec4>(values);
                    if (controls_available && finite(color_input.gain) && finite(color_input.controls) &&
                        packet.scoped_texture(69u, {}, color_input.palette, issue)) {
                        input.instance_color = color_input;
                    } else {
                        warning("native_instance_color_unavailable", "instance_color", "Invalid instance color inputs");
                    }
                }
                input.tint_mask_expected = (control[0] & 0x1000u) != 0u;
                if (input.tint_mask_expected && packet.scoped_texture(76u, 0u, image, issue)) {
                    input.tint_mask = image;
                }
            }
        }
        // 层允许覆盖与 PS 可读取实体记录是两个独立条件。静态绘制也会携带 EXEC 高位。
        bool runtime_weight = false;
        const auto emission_gain = [&](std::uint32_t word) {
            return asset::Vec3{half((word << 4u) & 32752u), half((word >> 7u) & 32752u), half((word >> 22u) << 5u)};
        };
        bool frame_emission = false;
        // 请求 18 的实例控制位于层首之前。只有 Alpha 过渡的短前缀也可含 R73。
        const bool model_surface = color && raw.preview_request &&
            raw.preview_request->geometry == material_evidence::PreviewGeometry::model &&
            layout.matches_header.value_or(false) && local_controls && !input.blend && layout.layer_count &&
            (layout.layer_stride == 204 || layout.layer_stride == 208) && has("constant", 8, 40);
        if (model_surface && base >= 108 && !packed) {
            const auto head = shifted ? 86u : 85u;
            const auto response = shifted ? 78u : 77u;
            std::array<std::uint32_t, 4> values{};
            if (has("constant", head, base) && has("constant", head - 2, base - 52) &&
                has("constant", response, base - 68) && words(response, {}, values)) {
                // 普通粒子提交全一掩码。独立辐射控制不能再乘实例 RGB。
                input.instance_response = 1;
                if (std::bit_cast<float>(values[3]) == 0.f) {
                    input.instance_response |= 2;
                } else {
                    warning(
                        "native_instance_emission_override", "emission", "Independent instance emission is unresolved");
                }
            }
            if ((control[0] & 512u) && has("constant", head, base) && has("constant", head + 2, base + 32) &&
                has("texture", 73, base + 168)) {
                std::uint32_t image;
                if (words(87u, 0u, values) && packet.scoped_texture(73u, 0u, image, issue) &&
                    finite(emission_gain(values[1]))) {
                    input.emission = image;
                    input.emission_gain = emission_gain(values[1]);
                    frame_emission = true;
                } else {
                    warning("native_slot_emission_binding", "emission", "Invalid primary emission input");
                }
            }
        }
        const auto buffers = color && (model_layers || packed_layers || world_layers) && layout.layer_count > 1
            ? layer_buffers(*color)
            : std::nullopt;
        bool instances = false;
        for (std::uint32_t i = 1; i < layout.layer_count; ++i) {
            const bool packed_head = packed_layers && layer_layout(i, 90);
            if (!local_controls || !(model_layers || packed_head || world_layers) ||
                (compact_layers && !layer_layout(i, 85)) || !words(85u, i, control)) {
                warning("native_slot_layer_layout", "layer_composition", "Additional layer layout unavailable");
                break;
            }
            const auto flags = control[0], exec = control[1];
            if (world_layers ? !(flags | exec) : !exec) {
                continue;
            }
            if (exec & (packed_head ? 0x8000u : 0x4000u)) {
                if (buffers && buffers->external && raw.preview_request && raw.preview_request->camo_reference_policy) {
                    warning("native_slot_camo_omitted",
                        "camo",
                        "The weapon uses file values without a runtime camo selection");
                } else if (buffers && buffers->external) {
                    warning("native_slot_external_layers",
                        "layer_composition",
                        "The pixel program selects external layers through entity and layer buffers");
                } else {
                    warning("native_slot_layer_route_unknown",
                        "layer_composition",
                        "External layer control has no verified entity and layer buffer pair");
                }
                break;
            }
            // 请求 18 的两种本地循环分别以 EXEC 的位 13、12 决定是否进入表面求值。
            if (packed_head && !(exec & 0x2000u)) {
                continue;
            }
            // 204 字节普通层从 EXEC 取 bit12。附加高位不改变已验证布局的文件层运算，
            // NOG 分量开关取自 FLAGS[27:25]。外部记录保留在独立的诊断分支。
            const bool local_repeat = layout.layer_stride == 204u &&
                (layout.first_layer_offset == 120u || layout.first_layer_offset == 124u ||
                    layout.first_layer_offset == 216u);
            // C85 两种前缀的 EXEC[27:26] 不参与文件层混合。
            const bool model_detail = model_response && (flags & 0x800u) && !(exec & 64u);
            const auto allowed_exec = ((local_repeat || compact_layers || model_response) ? 0xdc00000u : 0x1c00000u) |
                (extended_model && model_response ? 0x80u : 0u) | (model_detail ? 0x8000u : 0u);
            // 世界 PS 按层数遍历，低位控制与模型 EXEC 不通用。未核实的动态路径保留诊断。
            const bool supported = world_layers ? !(exec & ~0x1d09040u) && !(flags & 0x50200200u)
                : packed_head
                ? (exec & ~0x07002b43u) == 0 && !(flags & 0x40000000u) && (!(exec & 2u) || (exec & 1u))
                : (exec & ~allowed_exec) == 0x1000u && !(flags & (model_detail ? 0x50000200u : 0x50000a00u));
            if (i > 3 || !supported || !words(86u, i, coefficients) || !words(89u, i, uv) || (uv[1] >> 16u) || uv[2] ||
                uv[3] != 0x3c003c00u) {
                warning("native_slot_layer_controls",
                    "layer_composition",
                    "Unsupported layer weight or coordinate controls");
                break;
            }
            iw_model::BasicMaterialInput::Layer layer;
            diffusion(i, layer.diffusion);
            // PS 选择 COLOR.xyzw，顶点输入按原始字节顺序存放 (y,z,w,x)。
            const auto selector = (flags >> 4u) & 7u;
            const auto lane = selector == 4u ? i : selector;
            const bool unit =
                lane >= 4u || (lane == 0u && (prefix[0] & (1u << 27))) || (lane == 1u && (prefix[2] & (1u << 22)));
            layer.surface_uv = world_layers ? i : 0u;
            layer.channel = world_layers || unit ? 4u : (lane + 3u) % 4u;
            layer.binary_mask = (flags & 0x800000u) != 0;
            layer.color_mode = flags & 3u;
            layer.normal_mode = (flags >> 2u) & 3u;
            layer.channels = (flags >> 25u) & 7u;
            layer.normal_word = coefficients[1];
            layer.reflectance_word = coefficients[0];
            const bool rgb = (flags & 128u) && layer.color_mode != 3;
            const bool nog = (flags & 256u) && layer.channels && layer.normal_mode != 3;
            const auto texture = [&](std::uint32_t slot, auto &target) {
                std::uint32_t image;
                if (!packet.scoped_texture(static_cast<std::uint8_t>(slot + 16 * i), i, image, issue)) {
                    return false;
                }
                target = image;
                return true;
            };
            if ((world_layers || model_detail) && (flags & 0x800u)) {
                // t42 层内 +176 的细节图。EXEC 位 15 选择直接乘，其他情况按 +28 重映射。
                const auto curve = coefficients[3];
                layer.detail_curve = {half((curve << 4u) & 32752u), half((curve >> 7u) & 32752u)};
                if (!texture(75, layer.detail_mask) || (exec & 64u) || !std::isfinite(layer.detail_curve[0]) ||
                    !std::isfinite(layer.detail_curve[1])) {
                    warning("native_slot_layer_binding",
                        "layer_composition",
                        "Layer detail mask or coordinates unavailable");
                    break;
                }
                layer.multiply_detail = (exec & 0x8000u) != 0u;
            }
            if (packed_head) {
                // C91.w 的两个 11 位半精度值同时控制渐变和细节遮罩。
                const auto pair = [&](std::uint32_t word) {
                    return asset::Vec2{half((word << 4u) & 32752u), half((word >> 7u) & 32752u)};
                };
                const auto curve = pair(coefficients[3]);
                std::array<std::uint32_t, 4> response{}, detail{}, light{};
                if (!words(91u, i, response) || ((exec & 1u) && !texture(82, layer.transition)) ||
                    ((flags & 0x800u) &&
                        (!texture(75, layer.detail_mask) || ((exec & 64u) && !words(90u, i, detail)))) ||
                    ((flags & 512u) && layer.color_mode < 2u &&
                        (!texture(73, layer.emission) || !words(87u, i, light)))) {
                    warning("native_slot_layer_binding", "layer_composition", "Packed layer inputs are incomplete");
                    break;
                }
                layer.packed_weight = true;
                layer.screen_weight = (flags & 0x10000000u) != 0;
                layer.pulse = (exec & 2u) != 0;
                layer.separate_detail_uv = (exec & 64u) != 0;
                layer.detail_curve = curve;
                if (layer.transition) {
                    const float gain = (exec & 0x800u) ? half(response[3]) * half(response[2] >> 16u) : 1.f;
                    layer.transition_curve = {curve[0], curve[1], gain};
                }
                if (layer.detail_mask && layer.separate_detail_uv) {
                    const auto scale = pair(detail[0]);
                    layer.detail_transform = {scale[0], scale[1], half(detail[1]), half(detail[1] >> 16u)};
                    layer.detail_angle = half((detail[0] >> 22u) << 5u);
                }
                if (layer.emission) {
                    layer.emission_gain = emission_gain(light[1]);
                }
                if (exec & 256u) {
                    layer.view_response[0] = half(response[0]);
                }
                if (exec & 512u) {
                    layer.view_response[1] = half(response[0] >> 16u);
                    layer.view_response[2] = half(response[1]);
                }

                if (!finite(layer.view_response) || !finite(layer.transition_curve) || !finite(layer.emission_gain) ||
                    !finite(layer.detail_transform) || !std::isfinite(layer.detail_angle) ||
                    !finite(layer.detail_curve)) {
                    warning("native_slot_layer_binding", "layer_composition", "Invalid packed layer parameters");
                    break;
                }
                runtime_weight |= layer.screen_weight || layer.transition.has_value();
                frame_emission |= layer.emission && !(flags & 0x100000u);
            }
            if (!transform(layer, control, i) || !texture(81, layer.weight) ||
                ((flags & 1024u) && !texture(74, layer.mask)) || (nog && !texture(72, layer.normal)) ||
                (rgb && (flags & 0x1000u) && !texture(76, layer.tint_mask)) ||
                (rgb && (!texture(71, layer.color) || !words(88u, i, tint) || (coefficients[0] >> 16u) != 0x101u))) {
                warning("native_slot_layer_binding",
                    "layer_composition",
                    "A layer binding or transform cannot be verified");
                break;
            }
            if (rgb) {
                set_tint(layer, flags, tint);
                if (!std::ranges::all_of(layer.tint, [](float x) {
                    return std::isfinite(x);
                })) {
                    warning("native_slot_layer_binding", "layer_composition", "Non-finite tint remapping coefficients");
                    break;
                }
            }
            layer.secondary_uv = (flags & 0x200000u) != 0;
            if (layer.secondary_uv && nog && (layer.channels & 1u) && !model_frame) {
                warning("native_slot_secondary_frame", "normal", "Secondary tangent frame unavailable");
                break;
            }
            instances |= (exec & (packed_head ? 0x07000000u : 0x1c00000u)) != 0;
            input.layers.push_back(layer);
        }
        const bool secondary = std::ranges::any_of(input.layers, [](const auto &layer) {
            return layer.secondary_uv;
        });
        if (world_layers && (!input.layers.empty() || (world_coverage && input.camera_coverage))) {
            input.read_vertex_inputs = read_world_layers;
        } else if (input.diffusion.thickness_gain > 0.f) {
            // R90 盆景 PS 仅读 SELFVIS1，R86 草叶 PS 可按朝向选择 SELFVIS2。
            if (packed) {
                input.read_vertex_inputs = secondary ? read_vertex_inputs<true, SelfVisibility::front>
                                                     : read_vertex_inputs<false, SelfVisibility::front>;
            } else {
                input.read_vertex_inputs = secondary ? read_vertex_inputs<true, SelfVisibility::sided>
                                                     : read_vertex_inputs<false, SelfVisibility::sided>;
            }
        } else if (input.irradiance_interface && input.paired_depth && raw.preview_request &&
            raw.preview_request->geometry == material_evidence::PreviewGeometry::model && color &&
            color->shaders[1]->self_visibility_components &&
            color->shaders[0]->self_visibility_components >= color->shaders[1]->self_visibility_components) {
            input.self_visibility_components = color->shaders[1]->self_visibility_components;
            warning("native_directional_visibility",
                "indirect_lighting",
                "Directional self visibility uses scalar screen visibility without directional screen moments");
            input.read_vertex_inputs = secondary ? read_vertex_inputs<true, SelfVisibility::directional>
                                                 : read_vertex_inputs<false, SelfVisibility::directional>;
        } else if (!input.layers.empty()) {
            input.read_vertex_inputs = secondary ? read_vertex_inputs<true> : read_vertex_inputs<false>;
        }
        if (runtime_weight) {
            warning("native_slot_runtime_weight",
                "layer_composition",
                "Layer progression and screen masks use the inactive state without game runtime inputs");
        }
        if (frame_emission) {
            warning("native_slot_frame_emission", "emission", "Layer radiance uses unit frame compensation");
        }
        if (instances && !buffers) {
            warning("native_slot_instance_unknown",
                "layer_composition",
                "Cannot verify the pixel program's entity binding");
        } else if (instances && buffers->entity) {
            warning("native_slot_instance", "layer_composition", "Using file values without per-instance overrides");
        }
        return input;
    }
    namespace {

        material_evidence::ByteString binary(ByteSpan b) {
            return material_evidence::ByteString{Bytes(b.begin(), b.end())};
        }
        material_evidence::Diagnostic evidence_diagnostic(const asset::DataDiagnostic &value) {
            return {value.code, localization::render(value.message, "en")};
        }
        std::optional<material_evidence::Diagnostic> evidence_diagnostic(
            const std::optional<asset::DataDiagnostic> &value) {
            return value ? std::optional{evidence_diagnostic(*value)} : std::nullopt;
        }
        asset::DataDiagnostic diagnostic(const char *code, localization::Text message) {
            return {code, std::move(message)};
        }
        bool unavailable_dependency(const diagnostics::Failure &failure) {
            return failure.code == "ambiguous_dependency" || failure.code == "dependency_unresolved" ||
                failure.code == "dependency_index_pending" || failure.code == "dependency_index_incomplete" ||
                failure.code == "dependency_index_stale" || failure.code == "missing_dependency" ||
                failure.code == "input_missing" || failure.code == "semantic_unknown";
        }
        bool reference(
            std::uint32_t kind, Bytes bytes, material_evidence::Dependency &output, diagnostics::Failure &failure) {
            std::optional<std::string> key;
            if (bytes.size() >= 8) {
                std::uint64_t value;
                if (!u64(bytes, 0, value, failure)) {
                    return false;
                }
                key = std::format("{:016x}", value);
            }
            output = {kind, std::move(key), binary(bytes)};
            return true;
        }

        bool gpu_layout(ByteSpan h,
            const MaterialLayout &material_root,
            const MaterialLayouts &layouts,
            ByteSpan textures,
            ByteSpan constants,
            bool type171,
            std::vector<asset::DataDiagnostic> &diagnostics,
            std::optional<material_evidence::GpuLayout> &operation_output,
            diagnostics::Failure &operation_failure) {
            const auto stride_bytes = layouts.binding.size;
            const auto resource = layouts.binding.at("resource");
            const auto t = std::uint64_t(textures.size() / stride_bytes);
            const auto c = std::uint64_t(constants.size() / stride_bytes);
            std::uint32_t read_1;
            if (!u32(h, material_root.at("layer_count"), read_1, operation_failure)) {
                return false;
            }
            const auto layers = std::uint64_t(read_1);
            const auto tl = std::uint64_t(h[material_root.at("layer_texture_count")]);
            const auto cl = std::uint64_t(h[material_root.at("layer_constant_count")]);
            if (t != h[material_root.count_at("table_28")] || c != h[material_root.count_at("table_38")] ||
                layers * tl > t || layers * cl > c) {
                diagnostics.push_back(diagnostic("gpu_layout_not_derivable",
                    qcodex::localization::message(
                        "message.materials.binding_count_and_layer_count_do_not_permit_construction_of_the_gpu_record")));
                operation_output.reset();
                return true;
            }
            const auto pc = c - layers * cl;
            const auto pt = t - layers * tl;
            const auto total = 40 + 16 * c + 4 * t;
            const auto prefix_textures = 40 + 16 * pc;
            const auto first_layer = prefix_textures + 4 * pt;
            const auto stride = 16 * cl + 4 * tl;
            std::uint32_t gpu_bytes;
            if (!u32(h, material_root.at("gpu_record_bytes"), gpu_bytes, operation_failure)) {
                return false;
            }
            std::optional<bool> matches;
            if (gpu_bytes) {
                matches = total == gpu_bytes;
                if (total != gpu_bytes) {
                    diagnostics.push_back(diagnostic("gpu_layout_header_mismatch",
                        qcodex::localization::message(
                            "message.materials.formula_layout_differs_from_0x60_the_field_may_have_been_overwritten_with_a")));
                }
            } else if (!c && !t && !layers) {
                diagnostics.push_back(diagnostic("gpu_record_absent",
                    qcodex::localization::message(
                        "message.materials.the_zero_value_branch_does_not_construct_a_gpu_record")));
                operation_output.reset();
                return true;

            } else {
                diagnostics.push_back(diagnostic("gpu_record_not_built",
                    qcodex::localization::message(
                        "message.materials.gpu_record_not_constructed_only_the_formula_derived_layout_is_recorded")));
            }
            std::vector<material_evidence::BindingOffset> offsets;
            for (std::size_t n = 0; n < c; ++n) {
                const auto within = n >= pc ? n - pc : 0;
                const auto offset = n < pc
                    ? 40 + 16 * n
                    : first_layer + (cl ? within / cl : 0) * stride + 16 * (within % (std::max)(cl, std::uint64_t{1}));
                std::optional<std::string> lane;
                if (n < pc && constants[n * stride_bytes + resource] == 37) {
                    lane = (h[material_root.at("gpu_flags")] & layouts.movie_pool_mask) && type171
                        ? "type171_pool_index_unavailable"
                        : "0x1fff";
                }
                offsets.push_back({"constant", n, constants[n * stride_bytes + resource], offset, std::move(lane)});
            }
            for (std::size_t n = 0; n < t; ++n) {
                const auto within = n >= pt ? n - pt : 0;
                const auto offset = n < pt ? prefix_textures + 4 * n
                                           : first_layer + (tl ? within / tl : 0) * stride + 16 * cl +
                        4 * (within % (std::max)(tl, std::uint64_t{1}));
                offsets.push_back({"texture", n, textures[n * stride_bytes + resource], offset, {}});
            }
            operation_output = material_evidence::GpuLayout{
                total, layers, 40, prefix_textures, first_layer, stride, matches, std::move(offsets)};
            return true;
        }
        template<class T> bool serialize_record(const T &record, std::string &output, diagnostics::Failure &failure) {
            std::string candidate;
            if (const auto error = glz::write<serialization::JsonWriteOptions{}>(record, candidate)) {
                failure = {"invalid_content", glz::format_error(error, candidate)};
                return false;
            }
            output = std::move(candidate);
            return true;
        }
    } // namespace
    bool MaterialReader::copy(
        View view, std::size_t size, fastfile::Bytes &operation_output, diagnostics::Failure &operation_failure) const {
        if ((stop).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        qcodex::asset_readers::ff25::native::fastfile::zone::View read_1;
        if (!graph.subview(view, 0, size, read_1, operation_failure)) {
            return false;
        }
        qcodex::asset_readers::ff25::native::fastfile::ByteSpan bytes;
        if (!graph.bytes(std::move(read_1), bytes, operation_failure)) {
            return false;
        }
        operation_output = Bytes(bytes.begin(), bytes.end());
        return true;
    }
    bool MaterialReader::array_view(View parent,
        std::size_t field,
        std::size_t size,
        MaterialReader::View &operation_output,
        diagnostics::Failure &operation_failure) const {
        std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> view;
        if (!graph.resolve(parent, field, view, operation_failure)) {
            return false;
        }
        if (!view) {
            operation_failure = diagnostics::Failure{"input_missing",
                qcodex::localization::message("message.materials.nonempty_material_array_has_a_null_reference")};
            return false;
        }
        qcodex::asset_readers::ff25::native::fastfile::zone::View read_1;
        if (!graph.subview(*view, 0, size, read_1, operation_failure)) {
            return false;
        }
        operation_output = std::move(read_1);
        return true;
    }
    bool MaterialReader::array_bytes(View parent,
        std::size_t field,
        std::size_t size,
        fastfile::Bytes &operation_output,
        diagnostics::Failure &operation_failure) const {
        if (!size) {
            operation_output = Bytes{};
            return true;
        }
        View view;
        if (!array_view(parent, field, size, view, operation_failure)) {
            return false;
        }
        fastfile::Bytes read_1;
        if (!copy(view, size, read_1, operation_failure)) {
            return false;
        }
        operation_output = std::move(read_1);
        return true;
    }
    bool MaterialReader::image(View view, std::uint32_t &operation_output, diagnostics::Failure &operation_failure) {
        if (const auto found = this->images.find(view); found != this->images.end()) {
            operation_output = found->second;
            return true;
        }
        qcodex::asset_readers::ff25::native::ImageInput input;
        if (!image_input(graph, view, input, operation_failure, stop)) {
            return false;
        }
        asset::ImageData description;
        if (!describe_image(input, description, operation_failure)) {
            return false;
        }
        for (const auto slot : input.layout().source_slots) {
            std::fill_n(input.header.begin() + slot, 8, 0);
        }
        const qcodex::asset_readers::ff25::native::fastfile::LoadedZone *read_1;
        if (!graph.origin(view, read_1, operation_failure)) {
            return false;
        }
        const auto &origin = (*read_1).source;
        std::string read_2;
        if (!io::encode_path(origin.path, read_2, operation_failure)) {
            return false;
        }
        description.source = std::move(read_2);
        asset::ProviderPayload payload;
        if (!retain_image_payload(origin, std::move(input), payload, operation_failure)) {
            return false;
        }
        const auto index = static_cast<std::uint32_t>(this->result.images.size());
        this->result.images.push_back({std::move(description),
            std::move(payload),
            diagnostic("not_requested",
                qcodex::localization::message(
                    "message.materials.pixel_reading_has_not_been_requested_for_this_image"))});
        this->images.emplace(view, index);
        operation_output = std::move(index);
        return true;
    }
    bool MaterialReader::shader(std::optional<View> view,
        const char *stage,
        std::optional<material_evidence::Shader> &output,
        diagnostics::Failure &failure) {
        if (!view) {
            output.reset();
            return true;
        }
        Bytes header;
        if (!copy(*view, view->size, header, failure)) {
            return false;
        }
        const TechsetLayouts *layouts;
        ShaderDescriptor descriptor;
        if (!techset_layouts(graph, *view, layouts, failure) ||
            !shader_descriptor(*layouts, header, descriptor, failure)) {
            return false;
        }
        if (shaders) {
            auto &sources = shader_sources[header];
            if (!std::ranges::contains(sources, *view)) {
                sources.push_back(*view);
            }
        }
        output = material_evidence::Shader{std::format("{:016x}", descriptor.key),
            descriptor.storage && !descriptor.resident ? std::optional{std::format("{:016x}", descriptor.storage)}
                                                       : std::nullopt,
            descriptor.bytecode_bytes,
            stage,
            "not_requested",
            {},
            {},
            {},
            0,
            binary(header)};
        return true;
    }
    bool MaterialReader::technique(
        View view, std::uint32_t index, material_evidence::Technique &output, diagnostics::Failure &failure) {
        const TechsetLayouts *layouts;
        Bytes header;
        if (!techset_layouts(graph, view, layouts, failure) || !copy(view, layouts->technique.size, header, failure)) {
            return false;
        }
        material_evidence::Technique result{index, binary(header), {}, {}};
        const auto &layout = layouts->technique;
        const auto &variants = layouts->technique_arrays[1];
        const material_evidence::TechniqueCoordinates coordinates{layout.at("raster_state"),
            layout.at("blend_state_low"),
            layout.at("blend_state_high"),
            layout.at("color_attachment_count"),
            layout.at("shader_stage_mode"),
            layout.count_at("array_60"),
            layout.at("array_60"),
            variants.size,
            {variants.at("depth_format"),
                variants.at("sample_count"),
                variants.at("color_format_0"),
                variants.at("color_format_1"),
                variants.at("color_format_2")}};
        result.source_layout = coordinates;
        for (std::size_t n = 0; n < std::size(technique_shader_stages); ++n) {
            std::optional<View> target;
            if (!graph.resolve(view, layout.at(technique_children[n]), target, failure)) {
                return false;
            }
            std::optional<material_evidence::Shader> descriptor;
            if (!shader(target, technique_shader_stages[n], descriptor, failure)) {
                return false;
            }
            result.shaders.push_back(std::move(descriptor));
        }
        for (std::size_t n = 0; n < layouts->technique_arrays.size(); ++n) {
            const auto field = technique_children[n + std::size(technique_shader_stages)];
            const auto offset = layout.at(field);
            const auto stride = layouts->technique_arrays[n].size;
            const auto count = header[layout.count_at(field)];
            Bytes bytes;
            if (!array_bytes(view, offset, stride * count, bytes, failure)) {
                return false;
            }
            result.arrays.push_back({offset, stride, count, binary(bytes)});
        }
        output = std::move(result);
        return true;
    }
    bool MaterialReader::techset(
        std::optional<View> view, std::optional<material_evidence::Techset> &output, diagnostics::Failure &failure) {
        if (!view) {
            output.reset();
            return true;
        }
        if (const auto found = techsets.find(*view); found != techsets.end()) {
            output = found->second;
            return true;
        }
        const TechsetLayouts *layouts;
        Bytes header;
        if (!techset_layouts(graph, *view, layouts, failure) || !copy(*view, view->size, header, failure)) {
            return false;
        }
        TechniqueSetLayout layout;
        if (!technique_set_layout(*layouts, header, layout, failure)) {
            return false;
        }
        std::uint64_t key;
        if (!u64(header, 0, key, failure)) {
            return false;
        }
        material_evidence::Techset result{std::format("{:016x}", key), binary(header), std::move(layout.masks), {}};
        if (layout.technique_count) {
            View refs;
            if (!array_view(
                    *view, layout.references_offset, layout.technique_count * layouts->reference.size, refs, failure)) {
                return false;
            }
            for (std::size_t n = 0; n < layout.technique_count; ++n) {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                std::optional<View> target;
                if (!graph.resolve(
                        refs, n * layouts->reference.size + layouts->reference.at("record"), target, failure)) {
                    return false;
                }
                if (target) {
                    material_evidence::Technique record;
                    if (!technique(*target, static_cast<std::uint32_t>(n), record, failure)) {
                        return false;
                    }
                    result.techniques.push_back(std::move(record));
                } else {
                    result.techniques.push_back(std::nullopt);
                }
            }
        }
        output = std::move(result);
        return true;
    }
    bool MaterialReader::fetch_shaders(
        std::optional<material_evidence::Techset> &snapshot, diagnostics::Failure &failure) {
        if (!shaders || !snapshot) {
            return true;
        }
        for (auto &technique : snapshot->techniques) {
            if (!technique) {
                continue;
            }
            for (std::size_t n = 0; n < 2; ++n) {
                auto &descriptor = technique->shaders[n];
                if (!descriptor) {
                    continue;
                }
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                const auto &bytes = descriptor->header.bytes;
                const auto &sources = shader_sources.at(bytes);
                ShaderFetch result;
                if (!shaders->fetch(graph, bytes, sources, result, failure)) {
                    return false;
                }
                descriptor->stream_state = result.state;
                descriptor->lighting_signature = std::move(result.lighting_signature);
                descriptor->self_visibility_components = result.self_visibility_components;
                descriptor->dxbc_sha256 = result.sha256;
                descriptor->dxbc_size = result.sha256 ? std::optional{descriptor->bytecode_size} : std::nullopt;
                if (result.diagnostic) {
                    descriptor->diagnostic = evidence_diagnostic(*result.diagnostic);
                }
            }
        }
        return true;
    }
    bool material_layouts(const fastfile::PackageGraph &graph,
        fastfile::zone::View view,
        const MaterialLayouts *&output,
        diagnostics::Failure &failure) {
        const fastfile::LoadedZone *owner;
        if (!graph.origin(view, owner, failure)) {
            return false;
        }
        const auto &layout = *owner->session->wire_body().model_layouts;
        if (!layout.material_failure.code.empty()) {
            failure = layout.material_failure;
            return false;
        }
        output = &layout.material;
        return true;
    }

    namespace {
        /// @brief 查询禁收位来自物理头。实例主色程序还检查 GPU +40 的 C8.x bit29。
        iw_fastfile::MarkReception mark_permission(
            const material_evidence::MaterialSnapshot &raw, const MaterialLayout &root) {
            if (raw.header.bytes[root.at("mark_flags")] & 0x20u) {
                return iw_fastfile::MarkReception::material_disabled;
            }
            // COD26 82CCD67 按绑定表第二字节索引 16 B 值。无此前缀的程序不解释其他常量。
            if (raw.gpu_layout && raw.gpu_layout->matches_header.value_or(false) &&
                raw.gpu_layout->prefix_textures_offset > 40 && !raw.constant_bindings.empty() &&
                raw.constant_bindings.front().resource == 8) {
                const auto slot = raw.constant_bindings.front().value;
                if (!slot || *slot >= raw.constant_values.size()) {
                    return iw_fastfile::MarkReception::unresolved;
                }
                if (raw.constant_values[*slot].bytes.bytes[3] & 0x20u) {
                    return iw_fastfile::MarkReception::surface_disabled;
                }
            }
            return iw_fastfile::MarkReception::allowed;
        }
    }

    bool MaterialReader::material(View view, std::uint32_t &operation_output, diagnostics::Failure &operation_failure) {
        if ((stop).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        if (const auto found = this->materials.find(view); found != this->materials.end()) {
            operation_output = found->second;
            return true;
        }
        const fastfile::LoadedZone *material_origin;
        if (!graph.origin(view, material_origin, operation_failure)) {
            return false;
        }
        const auto &profile = *material_origin->session->wire_body().model_layouts;
        if (!profile.material_failure.code.empty()) {
            operation_failure = profile.material_failure;
            return false;
        }
        const auto &layouts = profile.material;
        const auto *material_root = layouts.for_size(view.size);
        if (!material_root) {
            operation_failure = {"unsupported_layout", "Unrecognized FF25 material header size"};
            return false;
        }
        fastfile::Bytes h;
        if (!copy(view, material_root->size, h, operation_failure)) {
            return false;
        }
        asset::MaterialData material;
        std::uint64_t read_1;
        if (!u64(h, material_root->at("registered_asset_key"), read_1, operation_failure)) {
            return false;
        }
        material.logical_key = std::format("{:016x}", read_1);
        std::optional<View> image_refs;
        const auto image_count = h[material_root->count_at("images")];
        const auto texture_count = h[material_root->count_at("table_28")];
        const auto constant_count = h[material_root->count_at("table_38")];
        const auto value_count = h[material_root->count_at("values")];
        if (image_count) {
            View refs;
            if (!array_view(view,
                    material_root->at("images"),
                    std::size_t(image_count) * layouts.image.size,
                    refs,
                    operation_failure)) {
                return false;
            }
            image_refs = refs;
        }
        fastfile::Bytes textures;
        if (!array_bytes(view,
                material_root->at("table_28"),
                std::size_t(texture_count) * layouts.binding.size,
                textures,
                operation_failure)) {
            return false;
        }
        fastfile::Bytes constants;
        if (!array_bytes(view,
                material_root->at("table_38"),
                std::size_t(constant_count) * layouts.binding.size,
                constants,
                operation_failure)) {
            return false;
        }
        fastfile::Bytes values;
        if (!array_bytes(view,
                material_root->at("values"),
                std::size_t(value_count) * layouts.value.size,
                values,
                operation_failure)) {
            return false;
        }
        std::uint64_t read_2;
        if (!u64(h, material_root->at("technique_discriminator"), read_2, operation_failure)) {
            return false;
        }
        const auto dependency_kind = read_2 == layouts.decal_discriminator ? 125u : 13u;
        std::optional<View> dependency_view;
        std::optional<material_evidence::Dependency> dependency;
        std::optional<std::string> techset_key;
        std::optional<material_evidence::Techset> snapshot;
        std::vector<material_evidence::DependencyIssue> dependency_issues;
        const auto &native_references = material_origin->session->storage().asset_references;
        const auto declared_dependency = [&](std::size_t field) -> std::optional<std::string> {
            const auto found = native_references.find({view.allocation, view.offset + field});
            if (found == native_references.end()) {
                return {};
            }
            return std::format("{:016x}", found->second.key);
        };
        const auto technique_field = material_root->at("technique");
        if (dependency_kind == 13) {
            techset_key = declared_dependency(technique_field);
        }
        diagnostics::Failure dependency_failure;
        const auto read_dependency = [&]() -> bool {
            if (!graph.asset_field(view, technique_field, dependency_kind, dependency_view, dependency_failure)) {
                return false;
            }
            if (dependency_view) {
                fastfile::Bytes read_3;
                if (dependency_kind == 125) {
                    const auto *source_layout = graph.model_layouts(*dependency_view, dependency_failure);
                    if (!source_layout) {
                        return false;
                    }
                    if (!source_layout->features.root_for_extent(dependency_kind, dependency_view->size)) {
                        dependency_failure = {"unsupported_layout", "FF25 decal dependency has no source layout"};
                        return false;
                    }
                }
                if (!copy(*dependency_view, dependency_view->size, read_3, dependency_failure)) {
                    return false;
                }
                material_evidence::Dependency read_4;
                if (!reference(dependency_kind, std::move(read_3), read_4, dependency_failure)) {
                    return false;
                }
                dependency = std::move(read_4);
                if (dependency_kind == 13) {
                    techset_key = dependency->key;
                }
            } else {
                material.diagnostics.push_back(
                    diagnostic(dependency_kind == 13 ? "missing_techset" : "missing_material_dependency",
                        qcodex::localization::message("message.materials.material_dependency_reference_missing")));
            }
            if (dependency_kind == 13) {
                std::optional<material_evidence::Techset> value;
                if (!techset(dependency_view, value, dependency_failure)) {
                    return false;
                }
                snapshot = std::move(value);
            }
            if (dependency_kind == 13 && dependency_view) {
                if (!techsets.contains(*dependency_view)) {
                    if (!fetch_shaders(snapshot, dependency_failure)) {
                        return false;
                    }

                    techsets.emplace(*dependency_view, snapshot);
                }
            }
            return true;
        };
        if (!read_dependency()) {
            if (!unavailable_dependency(dependency_failure)) {
                operation_failure = dependency_failure;
                return false;
            }
            const auto issue = asset::DataDiagnostic{dependency_failure.code,
                std::format("FF25 material {} dependency kind {} field {:#x}: ",
                    material.logical_key,
                    dependency_kind,
                    technique_field) +
                    dependency_failure.message};
            dependency_issues.push_back(
                {dependency_kind, technique_field, declared_dependency(technique_field), evidence_diagnostic(issue)});
            material.diagnostics.push_back(issue);
        }
        std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> state_view;
        if (!graph.resolve(view, material_root->at("record_48"), state_view, operation_failure)) {
            return false;
        }
        Bytes state;
        if (state_view) {
            fastfile::Bytes value;
            if (!copy(*state_view, layouts.state.size, value, operation_failure)) {
                return false;
            }
            state = std::move(value);
        }
        // 原始状态块随 gpu.state 保留；具体 pass 状态由准备链解码，存在本身不是问题。
        std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> type171_view;
        diagnostics::Failure type171_failure;
        const auto movie_field = material_root->at("movie");
        if (!graph.asset_field(view, movie_field, 171, type171_view, type171_failure)) {
            if (!unavailable_dependency(type171_failure)) {
                operation_failure = type171_failure;
                return false;
            }
            const auto issue = asset::DataDiagnostic{type171_failure.code,
                std::format("FF25 material {} dependency kind 171 field {:#x}: ", material.logical_key, movie_field) +
                    type171_failure.message};
            dependency_issues.push_back(
                {171, movie_field, declared_dependency(movie_field), evidence_diagnostic(issue)});
            material.diagnostics.push_back(issue);
        }
        std::optional<material_evidence::Dependency> type171;
        if (type171_view) {
            fastfile::Bytes bytes;
            if (!copy(*type171_view, 0xb0, bytes, operation_failure)) {
                return false;
            }
            material_evidence::Dependency value;
            if (!reference(171, std::move(bytes), value, operation_failure)) {
                return false;
            }
            type171 = std::move(value);
        }
        const auto binding_stride = layouts.binding.size;
        const auto resource_field = layouts.binding.at("resource");
        const auto slot_field = layouts.binding.at("slot");
        const auto image_field = layouts.image.at("asset");
        std::vector<material_evidence::Slot> native_slots;
        for (std::size_t n = 0; n < image_count; ++n) {
            if ((stop).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }

            asset::MaterialTextureSlot slot;
            slot.index = static_cast<std::uint32_t>(n);
            const char *source_state = "unresolved";
            if (diagnostics::Failure attempt_1_failure; ![&]() -> bool {
                std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> target;
                diagnostics::Failure target_failure;
                if (!graph.asset_field(
                        *image_refs, n * layouts.image.size + image_field, 14, target, target_failure, true)) {
                    attempt_1_failure = target_failure;
                    return false;
                }
                if (target) {
                    std::uint32_t read_1;
                    if (!image(*target, read_1, attempt_1_failure)) {
                        return false;
                    }
                    slot.image = read_1;
                    source_state = "resolved";
                } else {
                    slot.diagnostic = diagnostic(
                        "null_image", qcodex::localization::message("message.materials.empty_image_reference"));
                    source_state = "known_null";
                }
                return true;
            }()) {
                const auto &e = attempt_1_failure;
                if (e.kind == diagnostics::FailureKind::cancelled || e.code == "source_changed") {
                    operation_failure = e;
                    return false;
                }
                slot.diagnostic = asset::DataDiagnostic{e.code, e.message};
            }

            std::vector<std::uint32_t> resources;
            for (std::size_t at = 0; at < textures.size(); at += binding_stride) {
                if (textures[at + slot_field] == n) {
                    resources.push_back(textures[at + resource_field]);
                }
            }
            slot.resources = resources;
            native_slots.push_back({source_state,
                static_cast<std::uint32_t>(n),
                std::move(resources),
                slot.image,
                evidence_diagnostic(slot.diagnostic)});
            material.texture_slots.push_back(std::move(slot));
        }
        std::vector<material_evidence::TextureBinding> texture_bindings;
        std::vector<material_evidence::ConstantBinding> constant_bindings;
        std::vector<material_evidence::ConstantValue> constant_values;
        bool invalid_texture = false, invalid_constant = false;
        for (std::size_t at = 0; at < textures.size(); at += binding_stride) {
            const auto slot = textures[at + slot_field];
            std::optional<std::uint32_t> target;
            std::optional<asset::DataDiagnostic> reason;
            if (slot < material.texture_slots.size()) {
                target = material.texture_slots[slot].image;
                if (!target) {
                    reason = material.texture_slots[slot].diagnostic.value_or(diagnostic(
                        "missing_image", qcodex::localization::message("message.materials.empty_image_slot")));
                }
            } else {
                reason = diagnostic("invalid_texture_binding",
                    qcodex::localization::message("message.materials.texture_binding_image_index_out_of_range"));
                invalid_texture = true;
            }
            texture_bindings.push_back({textures[at + resource_field], slot, target, evidence_diagnostic(reason)});
        }
        const auto &value_field = layouts.value.fields.find("value")->second;
        for (std::size_t n = 0; n < value_count; ++n) {
            const auto at = n * layouts.value.size + value_field.offset;
            constant_values.push_back(
                {static_cast<std::uint32_t>(n), binary(ByteSpan(values).subspan(at, value_field.width))});
        }
        for (std::size_t at = 0; at < constants.size(); at += binding_stride) {
            const auto slot = constants[at + slot_field];
            const bool valid = slot < constant_values.size();
            invalid_constant = invalid_constant || !valid;
            if (valid) {
                const auto bytes =
                    ByteSpan(values).subspan(slot * layouts.value.size + value_field.offset, value_field.width);
                material.constants.push_back({constants[at + resource_field], slot, {bytes.begin(), bytes.end()}});
            }
            constant_bindings.push_back({constants[at + resource_field],
                slot,
                valid ? std::optional<std::uint32_t>{slot} : std::nullopt,
                valid ? std::nullopt
                      : std::optional{evidence_diagnostic(diagnostic("invalid_constant_binding",
                            localization::message("message.materials.constant_binding_value_index_out_of_range")))}});
        }
        if (invalid_texture) {
            material.diagnostics.push_back(diagnostic("invalid_texture_binding",
                qcodex::localization::message("message.materials.texture_binding_points_outside_the_image_array")));
        }
        if (invalid_constant) {
            material.diagnostics.push_back(diagnostic("invalid_constant_binding",
                qcodex::localization::message("message.materials.constant_binding_points_outside_the_value_array")));
        }
        std::optional<material_evidence::GpuLayout> layout;
        if (dependency_issues.empty() &&
            !gpu_layout(h,
                *material_root,
                layouts,
                textures,
                constants,
                bool(type171_view),
                material.diagnostics,
                layout,
                operation_failure)) {
            return false;
        }
        std::uint32_t read_5;
        if (!u32(h, material_root->at("gpu_word_58"), read_5, operation_failure)) {
            return false;
        }
        std::uint32_t read_6;
        if (!u32(h, material_root->at("gpu_record_bytes"), read_6, operation_failure)) {
            return false;
        }
        std::uint32_t read_7;
        if (!u32(h, material_root->at("layer_count"), read_7, operation_failure)) {
            return false;
        }
        const material_evidence::Gpu gpu{read_5,
            read_6,
            read_7,
            h[material_root->at("gpu_flags")],
            texture_count,
            constant_count,
            h[material_root->at("layer_texture_count")],
            h[material_root->at("layer_constant_count")],
            image_count,
            value_count,
            binary(state),
            std::move(type171),
            evidence_diagnostic(diagnostic("offline_gpu_fields",
                localization::message(
                    "message.materials.load_fields_and_formula_layout_preserved_they_do_not_indicate_allocated_gpu_records")))};
        std::vector<material_evidence::Diagnostic> diagnostics;
        for (const auto &value : material.diagnostics) {
            diagnostics.push_back(evidence_diagnostic(value));
        }
        const auto &source = material_origin->source;
        std::string read_9;
        if (!io::encode_path(source.path, read_9, operation_failure)) {
            return false;
        }
        const material_evidence::MaterialSnapshot raw{material.logical_key,
            binary(h),
            std::move(techset_key),
            std::move(dependency),
            std::move(native_slots),
            std::move(texture_bindings),
            std::move(constant_bindings),
            std::move(constant_values),
            gpu,
            std::move(snapshot),
            std::move(layout),
            std::move(diagnostics),
            {std::move(read_9),
                source.input_sha256,
                source.adapter_revision,
                source.reader_revision,
                source.patched,
                {source.identity.provider_id, source.identity.family_id, source.identity.format_version}},
            std::move(dependency_issues)};
        if (!material_evidence::retain(raw, material.payload, operation_failure)) {
            return false;
        }
        if (export_materials &&
            !record_export_material(material, raw, image_refs, layouts.image.size, image_field, operation_failure)) {
            return false;
        }
        const auto index = static_cast<std::uint32_t>(this->result.materials.size());
        if (!export_materials) {
            mark_permissions.push_back(mark_permission(raw, *material_root));
        }
        this->result.materials.push_back(std::move(material));
        this->materials.emplace(view, index);
        if (dependency_kind == 13 && dependency_view) {
            material_techsets.emplace(index, *dependency_view);
        }
        operation_output = std::move(index);
        return true;
    }
    bool MaterialReader::model(View view,
        const asset::ModelGeometry &model,
        diagnostics::Failure &operation_failure,
        bool all_lods,
        std::uint32_t base,
        std::uint32_t levels) {
        if (model.material_keys.empty()) {
            return true;
        }
        if (model.selected_lod >= model.lods.size()) {
            operation_failure = diagnostics::Failure{
                "invalid_lod", localization::message("message.models.model_lod_index_exceeds_its_declaration")};
            return false;
        }
        const auto *profile = graph.model_layouts(view, operation_failure);
        if (!profile) {
            return false;
        }
        const auto &rows = profile->model_payloads.at("materials");
        const auto &slot_descriptor = *profile->material_slot;
        View refs;
        if (!array_view(view,
                profile->model.at("materials"),
                model.material_keys.size() * rows.stride,
                refs,
                operation_failure)) {
            return false;
        }
        const auto requested = [&](std::size_t slot) {
            if (all_lods) {
                return true;
            }
            for (std::size_t i = 0; i < model.lods.size(); ++i) {
                const auto &lod = model.lods[i];
                if ((levels ? (levels & (1u << i)) != 0 : i == model.selected_lod) && slot >= lod.surface_start &&
                    slot - lod.surface_start < lod.surface_count) {
                    return true;
                }
            }
            return false;
        };
        for (std::size_t n = 0; n < model.material_keys.size(); ++n) {
            if ((stop).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }

            asset::ModelMaterialBinding binding;
            binding.slot = base + static_cast<std::uint32_t>(n);
            if (!requested(n)) {
                binding.diagnostic = diagnostic("unselected_lod",
                    qcodex::localization::message("message.materials.the_material_belongs_to_another_lod"));
            } else {
                if (diagnostics::Failure attempt_1_failure; ![&]() -> bool {
                    std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> target;
                    diagnostics::Failure target_failure;
                    if (!graph.asset_field(refs,
                            n * rows.stride + slot_descriptor.offset,
                            slot_descriptor.kind,
                            target,
                            target_failure)) {
                        attempt_1_failure = target_failure;
                        return false;
                    }
                    if (target) {
                        std::uint32_t read_1;
                        if (!material(*target, read_1, attempt_1_failure)) {
                            return false;
                        }
                        binding.material = read_1;
                        ordinary_model_materials.insert(read_1);
                    } else {
                        binding.diagnostic = diagnostic("null_material",
                            qcodex::localization::message("message.materials.empty_material_reference"));
                    }
                    return true;
                }()) {
                    const auto &e = attempt_1_failure;
                    if (export_materials) {
                        operation_failure = e;
                        return false;
                    }
                    binding.diagnostic = asset::DataDiagnostic{e.code, e.message};
                }
            }
            this->result.model_slots.push_back(std::move(binding));
        }

        return true;
    }
    bool MaterialReader::sky_inputs(
        View view, bool sequence, std::optional<SkyInputs> &output, diagnostics::Failure &failure) {
        std::uint32_t index;
        if (!material(view, index, failure)) {
            return false;
        }
        material_evidence::MaterialSnapshot raw;
        if (!material_evidence::read(result.materials.at(index).payload, raw, failure)) {
            return false;
        }
        const MaterialLayouts *layouts;
        if (!material_layouts(graph, view, layouts, failure)) {
            return false;
        }
        const auto *material_root = layouts->for_size(view.size);
        if (!material_root) {
            failure = {"unsupported_layout", "Unrecognized FF25 material header size"};
            return false;
        }
        output.reset();
        if (!raw.gpu_layout || !raw.gpu_layout->matches_header.value_or(false)) {
            return true;
        }
        // 只由碰撞环境行调用。序列图像由时间表提供，普通图集必须有同布局的 R31。
        const auto has = [&](std::string_view kind, unsigned resource, unsigned offset) {
            return std::ranges::any_of(raw.gpu_layout->binding_offsets, [&](const auto &field) {
                return field.kind == kind && field.resource == resource && field.offset == offset;
            });
        };
        const bool distortion = !sequence && has("constant", 58, 56) && has("constant", 59, 72) &&
            has("constant", 60, 88) && has("texture", 31, 104) && has("texture", 35, 112) && has("texture", 36, 116);
        const bool masked_blend = !sequence && has("texture", 33, 64) && has("texture", 34, 68);
        if (!distortion && (!has("constant", 58, 40) || (!sequence && !has("texture", 31, 56)))) {
            return true;
        }
        SkyInputs result_program;
        result_program.sequence_inputs_verified = sequence;
        const auto constant = [&](std::uint32_t resource, std::uint32_t offset, ByteSpan &bytes) {
            const auto binding = std::ranges::find_if(raw.gpu_layout->binding_offsets, [&](const auto &value) {
                return value.kind == "constant" && value.resource == resource && value.offset == offset;
            });
            if (binding != raw.gpu_layout->binding_offsets.end() &&
                binding->binding_index < raw.constant_bindings.size()) {
                const auto value = raw.constant_bindings[binding->binding_index].value;
                if (value && *value < raw.constant_values.size()) {
                    bytes = raw.constant_values[*value].bytes.bytes;
                    return true;
                }
            }
            failure = {"missing_dependency", "FF25 sky material does not bind its native constant slot"};
            return false;
        };
        ByteSpan radiance;
        float gain;
        if (!constant(58, distortion ? 56 : 40, radiance) || !geometry::f32(radiance, 0, gain, failure)) {
            return false;
        }
        if (!std::isfinite(gain) || gain < 0) {
            failure = {"invalid_content", "FF25 sky material radiance value is negative or nonfinite"};
            return false;
        }
        result_program.radiance = gain;
        if (!sequence) {
            // 原普通天空 PS 读取辐亮度后一个字的 bit0，图像描述符由实际程序决定。
            std::uint32_t packing;
            if (!u32(radiance, 4, packing, failure)) {
                return false;
            }
            std::optional<View> images;
            if (!graph.resolve(view, material_root->at("images"), images, failure)) {
                return false;
            }
            const auto read_image = [&](std::uint32_t resource, std::uint32_t offset, std::optional<View> &image) {
                const auto binding = std::ranges::find_if(raw.gpu_layout->binding_offsets, [&](const auto &value) {
                    return value.kind == "texture" && value.resource == resource && value.offset == offset;
                });
                if (binding == raw.gpu_layout->binding_offsets.end() ||
                    binding->binding_index >= raw.texture_bindings.size()) {
                    failure = {"missing_dependency", "FF25 sky material does not bind its native image slot"};
                    return false;
                }
                const auto slot = raw.texture_bindings[binding->binding_index].image_slot;
                if (!images || images->size / layouts->image.size <= slot) {
                    failure = {"invalid_content", "FF25 sky material image slot exceeds its native array"};
                    return false;
                }
                if (!graph.asset_field(*images,
                        std::size_t(slot) * layouts->image.size + layouts->image.at("asset"),
                        14,
                        image,
                        failure,
                        true)) {
                    return false;
                }
                if (!image) {
                    failure = {"missing_dependency", "FF25 sky material has no bound image in its native slot"};
                    return false;
                }
                return true;
            };
            if (!read_image(31, distortion ? 104 : 56, result_program.image) ||
                (masked_blend &&
                    (!read_image(33, 64, result_program.blend_color) ||
                        !read_image(34, 68, result_program.blend_mask)))) {
                return false;
            }
            if (distortion) {
                // 原 PS 主层双半球分支。Vision 特殊模式与作者启用的第二层另行核验。
                ByteSpan transition, rates;
                std::uint32_t layer_flags;
                std::array<float, 4> sampling;
                if (!constant(59, 72, transition) || !constant(60, 88, rates) ||
                    !u32(transition, 0, layer_flags, failure) || !geometry::f32(transition, 4, sampling[0], failure) ||
                    !geometry::f32(transition, 8, sampling[1], failure) ||
                    !geometry::f32(rates, 0, sampling[2], failure) || !geometry::f32(rates, 4, sampling[3], failure)) {
                    return false;
                }
                if (packing != 6 || layer_flags != 0 || masked_blend) {
                    failure = {"unsupported_layout", "FF25 distorted sky uses an unverified packing or layer mode"};
                    return false;
                }
                std::optional<View> vectors, blend;
                if (!read_image(35, 112, vectors) || !read_image(36, 116, blend)) {
                    return false;
                }
                result_program.distortion = SkyInputs::Distortion{*vectors, *blend, sampling};
            }
            if ((packing & 1u) == 0) {
                result_program.projection = asset::SceneSkyProjection::packed_hemispheres;
            }
        }
        output = result_program;
        return true;
    }

    bool MaterialReader::set_instance_preview_request(std::uint32_t index, diagnostics::Failure &failure) {
        auto &payload = result.materials[index].payload;
        material_evidence::MaterialSnapshot raw;
        if (!material_evidence::read(payload, raw, failure)) {
            return false;
        }
        raw.preview_request.emplace();
        return material_evidence::retain(raw, payload, failure);
    }
    bool MaterialReader::reference_material_request(
        const std::optional<asset::ProviderPayload> &request, diagnostics::Failure &failure) {
        if (!request) {
            camo_reference_policy.reset();
            return true;
        }
        material_evidence::WeaponReferenceMaterialRequest weapon_request;
        if (!read_weapon_reference_material_request(*request, weapon_request, failure)) {
            return false;
        }
        camo_reference_policy = std::move(weapon_request.camo_reference_policy);
        return true;
    }
    bool MaterialReader::prepare_slot_input(
        std::uint32_t index, std::optional<iw_model::BasicMaterialInput> &input, MaterialError &operation_failure) {
        const auto &source = result.materials[index];
        material_evidence::MaterialSnapshot raw;
        diagnostics::Failure failure;
        if (!material_evidence::read(source.payload, raw, failure)) {
            operation_failure = failure;
            return false;
        }
        if (ordinary_model_materials.contains(index) || reference_world_materials.contains(index)) {
            if (ordinary_model_materials.contains(index)) {
                raw.preview_request.emplace().camo_reference_policy = camo_reference_policy;
            } else {
                raw.preview_request.emplace().geometry = material_evidence::PreviewGeometry::world;
            }
            diagnostics::Failure retained_failure;
            if (!material_evidence::retain(raw, this->result.materials[index].payload, retained_failure)) {
                operation_failure = retained_failure;
                return false;
            }
        }
        asset::DataDiagnostic unavailable;
        // 分布图是场景追加的图像，不扩大材质包原始槽的合法范围。
        const auto image_count = world_colors.image ? std::size_t(*world_colors.image) : result.images.size();
        input = basic_slot_input(raw,
            image_count,
            unavailable,
            ordinary_model_materials.contains(index) ? world_colors
                                                     : iw_model::BasicMaterialInput::ColorDistribution{});
        if (!input) {
            basic_preview_failures.emplace(index, std::move(unavailable));
        }
        return true;
    }

    bool MaterialReader::prepare_declarations(MaterialError &failure) {
        for (std::uint32_t i = 0; i < result.materials.size(); ++i) {
            if (stop.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            std::optional<iw_model::BasicMaterialInput> input;
            if (!prepare_slot_input(i, input, failure)) {
                return false;
            }
            if (!input) {
                continue;
            }
            auto candidate = iw_model::basic_material_preview(
                *input, result.materials[i], result.images, iw_model::BasicImageInput::declarations);
            if (candidate) {
                basic_previews.emplace(i, std::move(*candidate));
            } else {
                basic_preview_failures.emplace(i,
                    asset::DataDiagnostic{
                        "native_declaration_invalid", "Invalid declared image or material parameters"});
            }
        }
        return true;
    }

    void MaterialReader::set_world_colors(
        float value, const asset::Vec4 &mapping, std::optional<asset::MaterialImage> image) {
        world_colors = {value, mapping, {}};
        if (image) {
            world_colors.image = static_cast<std::uint32_t>(result.images.size());
            result.images.push_back(std::move(*image));
        }
    }

    bool MaterialReader::acquire_images(const StreamReader &extract,
        MaterialError &operation_failure,
        const asset::ImageReadOptions &options,
        bool all_images,
        const asset::GeometryReadProgressSink &progress,
        std::optional<std::uint32_t> base_material_texture_edge) {

        // 同一图像可能先由普通表面引用。汇总镂空表面需求后再并行读取，避免依赖遍历顺序。
        std::set<std::uint32_t> palette_images;
        std::set<std::uint32_t> masked_images;
        const auto acquire_material_image =
            [&](std::uint32_t index, asset::ImageReadOptions settings, MaterialError &failure, std::stop_token cancel) {
            auto &image = this->result.images[index].description;
            if (palette_images.contains(index)) {
                settings.mip = 0;
            }
            const bool refined = base_material_texture_edge && !settings.mip && !settings.rgba &&
                image.dimension == asset::ImageDimension::d2 && image.mip_selectable && image.mip_count > 1;
            auto base_settings = settings;
            const bool filtered = !settings.mip && !settings.native_mips &&
                image.dimension == asset::ImageDimension::d2 && image.mip_count > 1 && masked_images.contains(index);
            if (filtered) {
                base_settings.native_mips = true;
            }
            if (refined) {
                base_settings.native_max_edge = base_material_texture_edge;
                base_settings.native_mips = true;
            }
            if (!acquire_image(index, base_settings, extract, failure, cancel)) {
                return false;
            }
            const auto &issue = this->result.images[index].diagnostic;
            if ((refined || filtered) && issue && (issue->code == "missing_stream" || issue->code == "missing_cdn")) {
                return acquire_image(index, settings, extract, failure, cancel);
            }
            image.map_mip_streamable = refined && !issue && !image.native_mips().empty();
            if (image.map_mip_streamable) {
                QCODEX_MEASURE_COUNT(Ff25::MapBaseMipImages, 1);
                for (const auto &mip : image.native_mips()) {
                    QCODEX_MEASURE_COUNT(Ff25::MapBaseMipBytes, mip.bytes.size());
                }
            }
            return true;
        };
        struct BasicWork {
            std::uint32_t material;
            iw_model::BasicMaterialInput input;
        };
        std::vector<BasicWork> basic_work;
        std::vector<std::uint32_t> requested_basic_reads;
        std::set<std::uint32_t> basic_image_reads;
        for (const auto index : effect_image_indices) {
            if (result.images[index].description.native_payload().empty()) {
                basic_image_reads.insert(index);
                requested_basic_reads.push_back(index);
            }
        }
        for (std::uint32_t index = 0; index < result.materials.size(); ++index) {
            if (stop.stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }
            std::optional<iw_model::BasicMaterialInput> input;
            if (!prepare_slot_input(index, input, operation_failure)) {
                return false;
            }
            if (!input) {
                continue;
            }
            const auto request = [&](const std::optional<std::uint32_t> image) {
                if (image && result.images[*image].description.native_payload().empty() &&
                    basic_image_reads.insert(*image).second) {
                    requested_basic_reads.push_back(*image);
                }
            };
            if (!input->stencil_only) {
                request(input->color);
                request(input->transmission_filter);
            }
            if (input->atlas) {
                request(input->atlas->direction);
                request(input->atlas->reflectance);
                request(input->atlas->depth);
                request(input->atlas->contour);
                // R45.a 决定可见性，R48 校正其采样位置。三个图集沿用同一套原生 mip。
                masked_images.insert(input->color);
                masked_images.insert(input->atlas->direction);
                masked_images.insert(input->atlas->depth);
            }
            if (input->instance_color) {
                palette_images.insert(input->instance_color->palette);
                request(input->instance_color->palette);
            }
            request(input->normal);
            request(input->emission);
            request(input->tint_mask);
            request(input->coverage);
            if (input->coverage_transition) {
                request(input->coverage_transition->image);
            }
            if (input->camera_coverage && input->coverage) {
                masked_images.insert(*input->coverage);
                masked_images.insert(input->color);
                if (input->diffusion.thickness_gain > 0.f) {
                    masked_images.insert(*input->diffusion.image);
                }
                if (input->normal) {
                    masked_images.insert(*input->normal);
                }
            }
            request(input->transmission);
            request(input->diffusion.image);
            for (const auto &layer : input->layers) {
                request(layer.color);
                request(layer.normal);
                request(layer.weight);
                request(layer.transition);
                request(layer.detail_mask);
                request(layer.emission);
                request(layer.mask);
                request(layer.tint_mask);
                request(layer.diffusion.image);
            }
            basic_work.push_back({index, std::move(*input)});
        }
        if (all_images) {
            for (std::uint32_t index = 0; index < result.images.size(); ++index) {
                if (world_colors.image != index && basic_image_reads.insert(index).second) {
                    requested_basic_reads.push_back(index);
                }
            }
        }
        if (!requested_basic_reads.empty()) {
            std::atomic_size_t images_read = 0;
            diagnostics::Failure read_failure;
            ReadStage image_progress(progress, asset::GeometryReadPhase::images, requested_basic_reads.size());
            constexpr std::size_t basic_image_workers = 4;
            if (!read_parallel(requested_basic_reads.size(),
                    stop,
                    [&](std::size_t position, std::stop_token cancel, diagnostics::Failure &failure) {
                QCODEX_MEASURE_SCOPE(Ff25::AcquireBasicMaterialImage);
                MaterialError image_failure;
                if (!acquire_material_image(requested_basic_reads[position], options, image_failure, cancel)) {
                    failure = material_failure(image_failure);
                    return false;
                }
                if (progress) {
                    images_read.fetch_add(1, std::memory_order_relaxed);
                }
                return true;
            },
                    [&] {
                image_progress.update(images_read.load(std::memory_order_relaxed));
            },
                    read_failure,
                    basic_image_workers)) {
                operation_failure = read_failure;
                return false;
            }
        }
        for (const auto &[index, input] : basic_work) {
            if (stop.stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }
            if (auto basic = iw_model::basic_material_preview(input, result.materials[index], result.images)) {
                // 相机深度配对由原生通道状态决定，与世界表面是否需要额外层权重无关。
                if (ordinary_model_materials.contains(index) ||
                    (reference_world_materials.contains(index) &&
                        (input.paired_depth || input.read_vertex_inputs == read_world_layers))) {
                    vertex_requests.emplace(
                        index, VertexRequest{input.paired_depth, input.sun_depth, input.read_vertex_inputs});
                }
                basic_previews.emplace(index, std::move(*basic));
            } else {
                if (input.stencil_only || input.color >= result.images.size()) {
                    basic_preview_failures.emplace(index,
                        asset::DataDiagnostic{
                            "native_surface_payload_invalid", "Unable to prepare the declared surface"});
                    continue;
                }
                auto unavailable = input.color;
                if (input.transmission_filter && *input.transmission_filter < result.images.size() &&
                    result.images[*input.transmission_filter].diagnostic) {
                    unavailable = *input.transmission_filter;
                }
                const auto &image = result.images[unavailable];
                basic_preview_failures.emplace(index,
                    asset::DataDiagnostic{
                        image.diagnostic ? "native_color_image_unavailable" : "native_surface_payload_invalid",
                        image.diagnostic
                            ? image.diagnostic->message
                            : localization::Text{
                                  "The declared surface parameters or texture payloads could not be prepared"}});
            }
        }

        return true;
    }
    bool MaterialReader::prepare_vertices(asset::MeshView meshes, MaterialError &operation_failure) {
        QCODEX_MEASURE_SCOPE(Ff25::PrepareMaterialVertices);

        std::map<std::uint32_t, std::vector<std::size_t>> by_slot;
        for (std::size_t n = 0; n < meshes.size(); ++n) {
            by_slot[meshes.slot(n)].push_back(n);
        }
        for (const auto &binding : result.model_slots) {
            const auto selected = by_slot.find(binding.slot);
            if (!binding.material || selected == by_slot.end()) {
                continue;
            }
            const auto basic = basic_previews.find(*binding.material);
            if (basic == basic_previews.end() || !iw_model::uses_basic_normal(*basic->second.instance)) {
                continue;
            }
            if (std::ranges::any_of(selected->second, [&](std::size_t index) {
                const auto &mesh = meshes[index];
                return mesh.primary_uvs() && (!mesh.normals || !mesh.tangents);
            })) {
                iw_model::disable_basic_normal(*basic->second.instance);
                basic->second.support.issues.push_back({material::IssueSeverity::warning,
                    "geometry_inputs",
                    "native_slot_tangent_basis_unavailable",
                    "normal",
                    "The preview omits the optional NOG because the selected surfaces lack a tangent basis"});
            }
        }
        for (auto &binding : this->result.model_slots) {
            if (!binding.material) {
                continue;
            }
            const auto selected = by_slot.find(binding.slot);
            if (selected == by_slot.end()) {
                continue;
            }
            if (const auto basic = basic_previews.find(*binding.material); basic != basic_previews.end()) {
                std::string variant;
                diagnostics::Failure selection_failure;
                if (!programs.select_variant(*basic->second.instance, variant, selection_failure)) {
                    operation_failure = selection_failure;
                    return false;
                }
                for (const auto mesh_index : selected->second) {
                    const auto request = vertex_requests.find(*binding.material);
                    const auto channels = request == vertex_requests.end() ? VertexRequest{} : request->second;
                    if (auto vertex = iw_model::basic_material_vertices(meshes[mesh_index],
                            static_cast<std::uint32_t>(mesh_index),
                            *basic->second.instance,
                            channels.paired_depth,
                            channels.read,
                            channels.sun_depth)) {
                        vertex->variant = variant;
                        binding.vertex_candidates.push_back(std::move(*vertex));
                    }
                }
            }
        }
        return true;
    }
    bool MaterialReader::acquire_image(std::uint32_t index,
        const asset::ImageReadOptions &options,
        const StreamReader &extract,
        MaterialError &operation_failure,
        std::stop_token cancel) {
        if (cancel.stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        if (index >= this->result.images.size()) {
            operation_failure = diagnostics::Failure{"invalid_content",
                qcodex::localization::message("message.materials.material_image_index_exceeds_document")};
            return false;
        }
        auto &record = this->result.images[index];
        if (MaterialError attempt_material_1_failure; ![&]() -> bool {
            ImageInput input;
            diagnostics::Failure snapshot_failure;
            if (!restore_image_payload(record.payload, input, snapshot_failure)) {
                attempt_material_1_failure = snapshot_failure;
                return false;
            }
            asset::ImageData decoded;
            diagnostics::Failure decoded_failure;
            if (!read_image(input, options, extract, decoded, decoded_failure, cancel)) {
                attempt_material_1_failure = decoded_failure;
                return false;
            }
            record.description = std::move(decoded);
            record.diagnostic.reset();
            return true;
        }()) {
            if (const auto *source_failure = std::get_if<diagnostics::Failure>(&attempt_material_1_failure)) {
                const auto &e = *source_failure;
                if (e.kind == diagnostics::FailureKind::cancelled || e.code == "source_changed") {
                    operation_failure = MaterialError(e);
                    return false;
                }
                record.description.automatic_mip_upgrade = options.prefer_independent_part && !options.mip &&
                    record.description.dimension == asset::ImageDimension::d2 &&
                    (!options.native_max_edge ||
                        (std::max)(record.description.width, record.description.height) <= *options.native_max_edge) &&
                    (e.code == "missing_stream" || e.code == "missing_cdn");
                record.diagnostic = diagnostic(e.code.c_str(), e.message);
            } else {
                operation_failure = attempt_material_1_failure;
                return false;
            }
        }

        return true;
    }
    bool MaterialReader::acquire_source_images(const asset::ImageReadOptions &options,
        const StreamReader &extract,
        MaterialError &operation_failure,
        bool retain_missing_slots) {
        for (const auto &material : result.materials) {
            for (const auto &slot : material.texture_slots) {
                if (!slot.image && slot.diagnostic && slot.diagnostic->code != "null_image" &&
                    !(retain_missing_slots && asset::isolatable_content_error(slot.diagnostic->code))) {
                    operation_failure = diagnostics::Failure{slot.diagnostic->code, slot.diagnostic->message};
                    return false;
                }
            }
        }
        for (std::uint32_t index = 0; index < this->result.images.size(); ++index) {
            if (!acquire_image(index, options, extract, operation_failure, stop)) {
                return false;
            }
        }

        return true;
    }
    bool MaterialReader::take(asset::AppearanceData &operation_output, MaterialError &operation_failure, bool inspect) {
        QCODEX_MEASURE_SCOPE(Ff25::PublishMaterialAppearance);

        for (std::uint32_t n = 0; n < this->result.materials.size(); ++n) {
            if ((stop).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }

            asset::MaterialAdaptation adaptation;
            auto &selected = adaptation.candidates.emplace_back();
            if (auto basic = basic_previews.find(n); basic != basic_previews.end()) {
                selected = std::move(basic->second);
            } else if (const auto missing = basic_preview_failures.find(n); missing != basic_preview_failures.end()) {
                const auto &issue = missing->second;
                selected.diagnostic = issue;
                selected.source_preparation = asset::MaterialSourcePreparation::unavailable;
                selected.support.issues.push_back(
                    {material::IssueSeverity::error, "source", issue.code, "basic_surface", issue.message});
            }
            this->result.materials[n].adaptation = std::move(adaptation);
            if (inspect && !inspection_material(n, this->result.materials[n].inspection_json, operation_failure)) {
                return false;
            }
        }
        if (inspect) {
            if (diagnostics::Failure report_failure;
                !serialize_record(glz::obj{"schema", "qcodex.ff25-material-fields/1", "images", inspection_images()},
                    this->result.inspection_json,
                    report_failure)) {
                operation_failure = report_failure;
                return false;
            }
        }
        operation_output = std::move(this->result);
        return true;
    }
    bool MaterialReader::inspection_material(
        std::uint32_t index, std::string &output, MaterialError &failure, bool include_images) {
        if (index >= result.materials.size()) {
            failure = diagnostics::Failure{"invalid_content", "Material index exceeds document"};
            return false;
        }
        const auto &material = result.materials[index];
        material_evidence::MaterialSnapshot raw;
        if (diagnostics::Failure read_failure; !material_evidence::read(material.payload, raw, read_failure)) {
            failure = read_failure;
            return false;
        }
        PacketInspection packet_reads;
        if (!MaterialPacket(raw, result.images.size()).inspect(packet_reads, failure)) {
            return false;
        }
        ColourTechniques colour;
        if (!inspect_material_techniques(raw, colour, failure)) {
            return false;
        }
        material_evidence::Grouping grouping;
        if (raw.techset_snapshot) {
            grouping.techset = raw.techset_snapshot->key;
        }
        const auto detail = glz::merge{raw, glz::obj{"packet_reads", packet_reads, "colour_techniques", colour}};
        const auto envelope =
            glz::obj{"schema", "qcodex.ff25-material-fields/1", "material", detail, "grouping", grouping};
        diagnostics::Failure encoded_failure;
        const bool encoded = include_images
            ? serialize_record(glz::merge{envelope, glz::obj{"images", inspection_images()}}, output, encoded_failure)
            : serialize_record(envelope, output, encoded_failure);
        if (!encoded) {
            failure = encoded_failure;
            return false;
        }
        return true;
    }
    std::vector<material_evidence::ImageInspection> MaterialReader::inspection_images() const {
        std::vector<material_evidence::ImageInspection> images;
        for (std::size_t n = 0; n < result.images.size(); ++n) {
            const auto &record = result.images[n];
            const auto &d = record.description;
            images.push_back({n,
                d.logical_key,
                d.width,
                d.height,
                d.depth,
                d.array_layers,
                d.mip_count,
                d.dxgi_format,
                evidence_diagnostic(record.diagnostic)});
        }
        return images;
    }
    bool MaterialReader::inspection(std::uint32_t index, std::string &output, MaterialError &failure) {
        return inspection_material(index, output, failure, true);
    }
} // namespace qcodex::asset_readers::ff25::native
