#include <qcodex/measurement/scope.hpp>
#include "../parallel_read.hpp"
#include <qcodex/materials/declaration_values.hpp>
#include <qcodex/localization/message.hpp>
// Native material relationships and source fields from preview/appearance/controller.rs.
#include "materials.hpp"
#include "geometry.hpp"
#include "images.hpp"
#include "image_resource.hpp"
#include "material_packet.hpp"
#include "model_record.hpp"
#include "cod_material_system.hpp"
#include "material_images.hpp"
#include "material_vertex.hpp"
#include "material_model_source.hpp"
#include "material_instance.hpp"
#include "material_source.hpp"
#include "material_outputs.hpp"
#include "material_coordinates.hpp"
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

        /// @brief 原深度阶段的逐绘制淡入淡出依赖运行期记录，文件局部路径使用自身覆盖。
        constexpr auto entity_depth_fade_detail =
            "The native depth stage uses Source24 draw records and Source8 entity data for its dither and fade. "
            "The preview omits this frame-dependent coverage";

        /** @brief 从已校验的材质包准备首层基础色及可解释的局部输入，独立于原生程序命中。 */
        std::optional<iw_model::BasicMaterialInput> basic_slot_input(
            const material_evidence::MaterialSnapshot &raw, std::size_t image_count, asset::DataDiagnostic &failure) {
            if (!raw.gpu_layout || raw.gpu_layout->matches_header != true || raw.gpu_layout->layer_count == 0u) {
                failure = {
                    "native_slot_layout_unavailable", "The native texture slots cannot be verified in this layout"};
                return {};
            }
            MaterialError issue;
            const auto packet = MaterialPacket::program_inputs(raw, image_count);
            iw_model::BasicMaterialInput input;
            if (!packet.scoped_texture(71u, 0u, input.color, issue)) {
                const auto reason = material_failure(issue);
                failure = {"native_slot_color_unavailable", reason.message};
                return {};
            }

            const auto warning = [&](const char *code, const char *behavior, localization::Text reason) {
                input.issues.push_back(
                    {material::IssueSeverity::warning, "algorithm", code, behavior, std::move(reason)});
            };
            if (raw.gpu_layout->layer_count > 1u) {
                warning("native_slot_layers_omitted",
                    "layer_composition",
                    std::format("The preview draws layer 0 of {} authored layers", raw.gpu_layout->layer_count));
            }
            if (raw.preview_request && raw.preview_request->camo_reference_policy) {
                warning("native_slot_camo_omitted", "camo", "The preview draws the file material without runtime camo");
            }

            const material_evidence::Technique *color = nullptr;
            NativePassState state;
            if (require_material_pass(raw, 18u, color, issue) && material_pass_state(*color, state, issue)) {
                input.two_sided = *state.two_sided;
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
                    warning("native_slot_opacity_approximated",
                        "opacity",
                        "The preview retains the native blend mode with unit opacity and local lighting");
                }
            } else {
                warning("native_slot_draw_state_approximated",
                    "blend_and_depth",
                    "The native color pass state is unavailable; the preview uses opaque draw state");
            }
            const material_evidence::Technique *depth = nullptr;
            std::optional<std::string> depth_ps;
            const bool depth_program =
                require_material_pass(raw, 0u, depth, issue) && material_shader_key(depth, "ps", depth_ps, issue);
            if (depth_program && (depth_ps == "594b1e5773b8c32b" || depth_ps == "699d37ff36a14907")) {
                // 两个程序的丢弃分支一致。PS699d 额外写入输出位 4，不改变 Source24/Source8 的淡入逻辑。
                warning("native_slot_depth_coverage_omitted", "depth_coverage", entity_depth_fade_detail);
            } else {
                warning("native_slot_depth_coverage_omitted",
                    "depth_coverage",
                    "The preview omits native depth-pass coverage that is outside the local surface implementation");
            }

            std::array<std::uint32_t, 4> prefix{}, control{}, coefficients{}, tint{}, uv{};
            const auto words = [&](std::uint8_t resource, std::optional<std::uint32_t> layer, auto &output) {
                ByteSpan bytes;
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
            const bool local_controls = words(8u, {}, prefix) && words(85u, 0u, control) && words(89u, 0u, uv);
            const bool local_uv = local_controls && ((prefix[0] >> 7u) & 7u) == 1u && (prefix[2] & 0x20000u) == 0u &&
                control[1] == 0x1000u && (control[0] & 0xe0200000u) == 0u && (uv[1] >> 16u) == 0u && uv[2] == 0u &&
                uv[3] == 0x3c003c00u;
            const auto half = [](std::uint32_t word) {
                return iw_model::half_float(static_cast<std::uint16_t>(word));
            };
            if (local_uv) {
                std::array<std::uint32_t, 4> angle{};
                const bool half_scale = packet.uses_model_half_uv_scale();
                if (!half_scale || words(95u, 0u, angle)) {
                    const auto scale = material_layer_uv_scale(packet, control[2]);
                    const asset::Vec2 offset{half(control[3]), half(control[3] >> 16u)};
                    const auto rotation = half(half_scale ? angle[0] >> 16u : (control[2] >> 22u) << 5u);
                    if (std::isfinite(scale[0]) && std::isfinite(scale[1]) && scale[0] > 0.0f && scale[1] > 0.0f &&
                        std::isfinite(offset[0]) && std::isfinite(offset[1]) && std::isfinite(rotation)) {
                        input.scale = scale;
                        input.offset = offset;
                        input.angle = rotation;
                    } else {
                        warning("native_slot_uv_approximated",
                            "uv",
                            "The preview uses primary mesh UV without the invalid native transform");
                    }
                } else {
                    warning("native_slot_uv_approximated",
                        "uv",
                        "The preview uses primary mesh UV without the unavailable native transform");
                }
            } else {
                warning("native_slot_uv_approximated",
                    "uv",
                    "The preview uses primary mesh UV without unsupported native UV controls");
            }

            if (local_controls && words(86u, 0u, coefficients)) {
                if ((coefficients[0] & 0xffff0000u) == 0x01010000u) {
                    input.reflectance_word = coefficients[0];
                }
                input.normal_expected = (control[0] & 0x100u) != 0u;
                input.normal_word = coefficients[1];
                std::uint32_t image = 0;
                if (input.normal_expected && packet.scoped_texture(72u, 0u, image, issue)) {
                    input.normal = image;
                }
                // FLAGS31 使用原归一化染色系数。FLAGS29 的重映射和 EXEC23 逐实例覆盖有独立输入。
                constexpr auto nonlinear_color = 1u << 31u;
                const bool nonlinear = (control[0] & nonlinear_color) != 0u;
                const bool local_tint = (control[0] & 0x80u) != 0u && (control[0] & 0x60200000u) == 0u &&
                    (!nonlinear || (control[1] & (1u << 23u)) == 0u);
                if (local_tint && words(88u, 0u, tint)) {
                    input.nonlinear_tint = nonlinear;
                    input.tint_mask_expected = (control[0] & 0x1000u) != 0u;
                    if (input.tint_mask_expected && packet.scoped_texture(76u, 0u, image, issue)) {
                        input.tint_mask = image;
                    }
                    for (std::size_t lane = 0; lane < input.tint.size(); ++lane) {
                        const auto channel = float((tint[0] >> (8u * lane)) & 255u) / 255.0f;
                        input.tint[lane] = nonlinear ? channel : channel * channel;
                    }
                }
            }
            return input;
        }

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
        if (coordinates != material_evidence::TechniqueCoordinates{}) {
            result.source_layout = coordinates;
        }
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
            {},
            nullptr,
            nullptr,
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
        this->result.materials.push_back(std::move(material));
        this->materials.emplace(view, index);
        if (dependency_kind == 13 && dependency_view) {
            material_techsets.emplace(index, *dependency_view);
        }
        operation_output = std::move(index);
        return true;
    }
    bool MaterialReader::sky_program(
        View view, bool sequence, std::optional<SkyProgram> &output, diagnostics::Failure &failure) {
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
        // MP 原 TechSet 447cbdfe9981eb4e 与 SP 原 TechSet 02151f2c876efbe0。
        // 当前 MP 色程改读 b3[534..536]，首组仍使用同一径向投影、流通道和 R58。
        constexpr std::array sequence_motion_programs{
            std::string_view("796b37afdd9adeaf"),
            std::string_view("5c84282fbc4f7d5c"),
            std::string_view("3c2de59ffbeff9e9")};
        constexpr std::array sequence_other_programs{
            std::string_view("4c3c75ae88124e20"),
            std::string_view("3f62e48e8333cfa9"),
            std::string_view("0bda5e7e18ea1ff9")};
        constexpr std::array material_programs{
            std::string_view("30b2fa7d59219167"),
            std::string_view("571cee9cfb239e0a"),
            std::string_view("3eb1357921bac0f2"),
            std::string_view("68bd6ff7bfe0440d"),
            // MP 与 SP 原始普通背景程序的彩色图集投影一致，辅助遮罩由原显示模式控制。
            std::string_view("0e2cb13236a94e37"),
            std::string_view("60a6bee1f9082806"),
            // 原 MP TechSet 2c48e9fd1972f25a 的普通天空片段变体。
            std::string_view("73f41313aa40201d"),
            std::string_view("1b00f51d4c904879")};
        constexpr std::array distortion_programs{
            // 原 TechSet 0aba5e599aade114 的两种片段变体采样 +104、+112、+116。
            std::string_view("33151c67cec122a2"),
            std::string_view("6af3ef0f8adfd3b2")};
        SkyProgram result_program;
        bool recognized = false;
        bool masked_blend = false;
        bool distortion = false;
        if (raw.techset_snapshot) {
            for (const auto &technique : raw.techset_snapshot->techniques) {
                if (!technique) {
                    continue;
                }
                for (const auto &shader : technique->shaders) {
                    if (!shader || shader->stage != "ps" || shader->key.empty()) {
                        continue;
                    }
                    if (!sequence) {
                        // 原 TechSet 6eb2a084694858bf 的主片段用 +68 的 G 与视图阈值混合双天空。
                        masked_blend |= shader->key == "469aef6e46d99c4c";
                        distortion |= std::ranges::contains(distortion_programs, shader->key);
                        recognized |= masked_blend || distortion ||
                            std::ranges::contains(material_programs, shader->key);
                        continue;
                    }
                    const bool sequence_motion = std::ranges::contains(sequence_motion_programs, shader->key);
                    recognized |= sequence_motion || std::ranges::contains(sequence_other_programs, shader->key);
                    // 两侧原始首组程序和实际 BC5／相邻 BC6H 图像独立核验。
                    result_program.sequence_inputs_verified |= sequence_motion;
                }
            }
        }
        if (!recognized) {
            const auto issue = std::ranges::find_if(raw.dependency_issues, [&](const auto &value) {
                return value.kind == 13 && value.field == material_root->at("technique");
            });
            if (issue != raw.dependency_issues.end()) {
                failure = {issue->diagnostic.code, issue->diagnostic.message};
                return false;
            }
            output.reset();
            return true;
        }
        if (!raw.gpu_layout || !raw.gpu_layout->matches_header.value_or(false)) {
            failure = {"unsupported_layout", "FF25 sky material has no verified GPU material layout"};
            return false;
        }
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
                result_program.distortion = SkyProgram::Distortion{*vectors, *blend, sampling};
            }
            if ((packing & 1u) == 0) {
                result_program.projection = asset::SceneSkyProjection::packed_hemispheres;
            }
        }
        output = result_program;
        return true;
    }
    bool MaterialReader::model(View view,
        const asset::ModelGeometry &model,
        diagnostics::Failure &operation_failure,
        bool all_lods,
        std::uint32_t base) {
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
        const auto &selected = model.lods.at(model.selected_lod);
        for (std::size_t n = 0; n < model.material_keys.size(); ++n) {
            if ((stop).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }

            asset::ModelMaterialBinding binding;
            binding.slot = base + static_cast<std::uint32_t>(n);
            if (!all_lods &&
                (n < selected.surface_start || n >= std::size_t(selected.surface_start) + selected.surface_count)) {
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
    bool MaterialReader::set_instance_preview_request(std::uint32_t index, diagnostics::Failure &failure) {
        auto &payload = result.materials[index].payload;
        material_evidence::MaterialSnapshot raw;
        if (!material_evidence::read(payload, raw, failure)) {
            return false;
        }
        raw.preview_request = ordinary_model_draw_request();
        return material_evidence::retain(raw, payload, failure);
    }
    bool MaterialReader::reference_material_request(
        const std::optional<asset::ProviderPayload> &request, diagnostics::Failure &failure) {
        if (!request) {
            camo_reference_policy.reset();
            reference_emission.reset();
            optical_reference.reset();
            return true;
        }
        if (request->format == "ff25.model-reference-material-request") {
            material_evidence::ModelReferenceMaterialRequest model_request;
            if (!read_model_reference_material_request(*request, model_request, failure)) {
                return false;
            }
            camo_reference_policy.reset();
            reference_emission = std::move(model_request.reference_emission);
            optical_reference = std::move(model_request.optical_reference);
            return true;
        }
        material_evidence::WeaponReferenceMaterialRequest weapon_request;
        if (!read_weapon_reference_material_request(*request, weapon_request, failure)) {
            return false;
        }
        camo_reference_policy = std::move(weapon_request.camo_reference_policy);
        reference_emission = std::move(weapon_request.reference_emission);
        optical_reference = std::move(weapon_request.optical_reference);
        return true;
    }
    bool MaterialReader::evaluate(
        std::uint32_t index, MaterialProgramEvaluation *&operation_output, MaterialError &operation_failure) {
        QCODEX_MEASURE_SCOPE(Ff25::EvaluateMaterialProgram);

        if (index >= this->result.materials.size()) {
            operation_failure = diagnostics::Failure{"invalid_content", "Material index exceeds document"};
            return false;
        }
        if (const auto found = evaluations.find(index); found != evaluations.end()) {
            operation_output = &found->second;
            return true;
        }
        QCODEX_MEASURE_COUNT(Ff25::MaterialProgramEvaluations, 1);
        material_evidence::MaterialSnapshot raw;
        if (diagnostics::Failure raw_failure;
            !material_evidence::read(this->result.materials[index].payload, raw, raw_failure)) {
            operation_failure = raw_failure;
            return false;
        }
        const bool draw_bound = std::ranges::any_of(this->result.model_slots, [&](const auto &binding) {
            return binding.material == index;
        });
        if (!raw.preview_request && !draw_bound) {
            // material-data 等只读检查没有提交绘制目标；只识别完整来源程序，不启动实例/shader准备。
            MaterialProgramEvaluation inspection;
            MaterialProgramRecognition recognition;
            if (!cod_material_system().resolve_program_sources(raw, recognition, operation_failure)) {
                return false;
            }
            inspection.inspection.family_recognition = std::move(recognition.inspection);
            inspection.inspection.stage = "not_requested";
            inspection.inspection.program_inputs = "not_requested";
            MaterialSelectionReport report;
            report.state = "not_requested";
            inspection.resolutions.push_back({{}, {}, {}, std::move(report)});
            operation_output = &evaluations.emplace(index, std::move(inspection)).first->second;
            return true;
        }
        if (ordinary_model_materials.contains(index) || reference_world_materials.contains(index)) {
            if (ordinary_model_materials.contains(index)) {
                raw.preview_request = ordinary_model_draw_request();
                raw.preview_request->camo_reference_policy = camo_reference_policy;
                raw.preview_request->reference_emission = reference_emission;
                raw.preview_request->optical_reference = optical_reference;
            } else {
                raw.preview_request = raw.spline_reference ? reference_world_spline_draw_request()
                                                           : reference_world_surface_draw_request();
            }
            diagnostics::Failure retained_failure;
            if (!material_evidence::retain(raw, this->result.materials[index].payload, retained_failure)) {
                operation_failure = retained_failure;
                return false;
            }
        }
        if (!raw.dependency_issues.empty()) {
            MaterialProgramEvaluation evaluated;
            MaterialProgramRecognition recognition;
            if (!cod_material_system().resolve_program_sources(raw, recognition, operation_failure)) {
                return false;
            }
            evaluated.inspection.family_recognition = std::move(recognition.inspection);
            const auto &issue = raw.dependency_issues.front();
            MaterialSelectionReport report;
            report.state = "source_unavailable";
            report.near_misses = std::vector<MaterialGateMiss>{{"native_dependency", issue.diagnostic.message, {}, {}}};
            evaluated.resolutions.push_back({{}, {}, issue.diagnostic.code, std::move(report)});
            operation_output = &evaluations.emplace(index, std::move(evaluated)).first->second;
            return true;
        }
        std::vector<std::uint32_t> formats;
        for (const auto &image : this->result.images) {
            formats.push_back(image.description.dxgi_format);
        }
        ColourTechniques read_2;
        if (!prepare_material_draw_request(raw, read_2, operation_failure)) {
            return false;
        }
        const auto packet = MaterialPacket::program_inputs(raw, this->result.images.size());
        MaterialProgramEvaluation evaluated;
        if (!cod_material_system().prepare_program_candidates(
                raw, packet, std::move(read_2), formats, programs, evaluated, operation_failure)) {
            return false;
        }

        for (auto &candidate : evaluated.candidates) {
            material::SourceRecord read_3;
            if (!material_source_record(this->result.materials[index].payload,
                    raw,
                    packet,
                    candidate.technique,
                    read_3,
                    operation_failure)) {
                return false;
            }
            candidate.instance.source_record = std::move(read_3);
        }
        operation_output = &evaluations.emplace(index, std::move(evaluated)).first->second;
        return true;
    }
    bool MaterialReader::acquire_images(const StreamReader &extract,
        MaterialError &operation_failure,
        const asset::ImageReadOptions &options,
        bool all_images,
        const asset::GeometryReadProgressSink &progress,
        std::optional<std::uint32_t> base_material_texture_edge) {

        struct Work {
            std::uint32_t material;
            std::size_t candidate;
            NativeMaterialBindings bindings;
            materials::Declaration contract;
            material::InstanceDesc instance;
        };
        std::vector<Work> work;
        std::map<std::uint32_t, asset::ImageReadOptions> reads;
        const auto report = [](MaterialProgramEvaluation &evaluation,
                                const MaterialCandidateInputs &candidate,
                                MaterialImagePreparation *&output,
                                MaterialError &failure) {
            auto &rows = evaluation.inspection.candidates;
            if (candidate.candidate_index >= rows.size()) {
                failure = diagnostics::Failure{"invalid_content", "Material inspection candidate is out of range"};
                return false;
            }
            auto &inputs = rows[candidate.candidate_index].input_candidates;
            if (candidate.rule_index >= inputs.size()) {
                failure = diagnostics::Failure{"invalid_content", "Material input candidate is out of range"};
                return false;
            }
            auto &preparation = inputs[candidate.rule_index].image_preparation;
            if (!preparation) {
                preparation.emplace();
            }
            output = &*preparation;
            return true;
        };
        ReadStage material_inputs(progress, asset::GeometryReadPhase::material_inputs, this->result.materials.size());
        for (std::uint32_t m = 0; m < this->result.materials.size(); ++m) {
            material_inputs.update(m);
            if ((stop).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }

            MaterialProgramEvaluation *read_1;
            if (!evaluate(m, read_1, operation_failure)) {
                return false;
            }
            auto &evaluation = (*read_1);
            material_evidence::MaterialSnapshot raw;
            if (diagnostics::Failure raw_failure;
                !material_evidence::read(this->result.materials[m].payload, raw, raw_failure)) {
                operation_failure = raw_failure;
                return false;
            }
            const auto packet = MaterialPacket::program_inputs(raw, this->result.images.size());
            std::map<std::pair<std::string, std::uint32_t>, MaterialGlobalImageRequest> globals;
            for (const auto &candidate : evaluation.candidates) {
                MaterialDemand demand(raw, packet);
                if (!demand.initialize(candidate.provider_inputs, operation_failure)) {
                    return false;
                }
                std::vector<MaterialGlobalImageRequest> requests;
                if (!material_global_image_requests(raw, demand, candidate.technique, requests, operation_failure)) {
                    return false;
                }
                for (auto request : requests) {
                    globals.try_emplace(std::pair{request.owner_key, request.resource}, std::move(request));
                }
            }
            for (const auto &[identity, request] : globals) {
                if ((stop).stop_requested()) {
                    operation_failure = diagnostics::cancellation_failure();
                    return false;
                }

                material_evidence::GlobalTexture binding{request.owner_key, request.resource, {}, {}, {}, {}, {}, {}};
                if (MaterialError attempt_material_3_failure; ![&]() -> bool {
                    std::uint64_t read_1;
                    qcodex::asset_readers::ff25::native::MaterialError read_1_failure;
                    if (!material_global_image_key(request.resource, request.source_profile, read_1, read_1_failure)) {
                        attempt_material_3_failure = read_1_failure;
                        return false;
                    }
                    std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> target;
                    diagnostics::Failure target_failure;
                    if (!graph.assets_by_name(
                            14, read_1, target, target_failure, PackageGraph::NameReference::material_image)) {
                        attempt_material_3_failure = target_failure;
                        return false;
                    }
                    if (!target) {
                        binding.diagnostic = evidence_diagnostic(diagnostic("input_missing",
                            qcodex::localization::message(
                                "message.materials.global_image_lacks_an_original_source", {request.slot})));
                    } else {
                        qcodex::asset_readers::ff25::native::ImageInput read_2;
                        diagnostics::Failure read_2_failure;
                        if (!image_input(graph, *target, read_2, read_2_failure, stop)) {
                            attempt_material_3_failure = read_2_failure;
                            return false;
                        }
                        asset::ImageData read_3;
                        diagnostics::Failure read_3_failure;
                        if (!describe_image(std::move(read_2), read_3, read_3_failure)) {
                            attempt_material_3_failure = read_3_failure;
                            return false;
                        }
                        bool read_4;
                        qcodex::asset_readers::ff25::native::MaterialError read_4_failure;
                        if (!material_global_image_matches(
                                request.resource, request.source_profile, std::move(read_3), read_4, read_4_failure)) {
                            attempt_material_3_failure = read_4_failure;
                            return false;
                        }
                        if (!read_4) {
                            binding.diagnostic = evidence_diagnostic(diagnostic("invalid_image",
                                qcodex::localization::message(
                                    "message.materials.global_image_does_not_match_the_native_input_contract",
                                    {request.slot})));
                        } else {
                            const qcodex::asset_readers::ff25::native::fastfile::LoadedZone *read_5;
                            diagnostics::Failure read_5_failure;
                            if (!graph.origin(*target, read_5, read_5_failure)) {
                                attempt_material_3_failure = read_5_failure;
                                return false;
                            }
                            const auto &origin = (*read_5).source;
                            std::string read_6;
                            diagnostics::Failure read_6_failure;
                            if (!io::encode_path(origin.path, read_6, read_6_failure)) {
                                attempt_material_3_failure = read_6_failure;
                                return false;
                            }
                            binding.source_path = std::move(read_6);
                            binding.source_input_sha256 = origin.input_sha256;
                            binding.source_revision = origin.observation_key;
                            binding.source_patched = origin.patched;
                            std::uint32_t read_7;
                            diagnostics::Failure read_7_failure;
                            if (!image(*target, read_7, read_7_failure)) {
                                attempt_material_3_failure = read_7_failure;
                                return false;
                            }
                            binding.image = read_7;
                        }
                    }
                    return true;
                }()) {
                    if (const auto *source_failure = std::get_if<diagnostics::Failure>(&attempt_material_3_failure)) {
                        const auto &e = *source_failure;
                        if (e.kind == diagnostics::FailureKind::cancelled || e.code == "source_changed") {
                            operation_failure = MaterialError(e);
                            return false;
                        }
                        binding.diagnostic = evidence_diagnostic(diagnostic(e.code.c_str(), e.message));
                    } else {
                        operation_failure = attempt_material_3_failure;
                        return false;
                    }
                }

                raw.global_textures.push_back(std::move(binding));
            }
            if (diagnostics::Failure retained_failure;
                !material_evidence::retain(raw, this->result.materials[m].payload, retained_failure)) {
                operation_failure = retained_failure;
                return false;
            }
            for (std::size_t c = 0; c < evaluation.candidates.size(); ++c) {
                auto &candidate = evaluation.candidates[c];
                MaterialDemand demand(raw, packet);
                if (!demand.initialize(candidate.provider_inputs, operation_failure)) {
                    return false;
                }
                MaterialImagePreparation *read_2;
                if (!report(evaluation, candidate, read_2, operation_failure)) {
                    return false;
                }
                auto &result = (*read_2);
                if (MaterialError attempt_material_2_failure; ![&]() -> bool {
                    material::InstanceDesc instance;
                    qcodex::asset_readers::ff25::native::MaterialError instance_failure;
                    if (!prepare_material_source(this->result.materials[m],
                            candidate.technique,
                            candidate.instance,
                            candidate.selection,
                            this->result.images,
                            programs,
                            false,
                            instance,
                            instance_failure)) {
                        attempt_material_2_failure = instance_failure;
                        return false;
                    }
                    diagnostics::Failure inputs_failure;
                    if (!programs.validate_required_inputs(instance, inputs_failure)) {
                        attempt_material_2_failure = std::move(inputs_failure);
                        return false;
                    }
                    NativeMaterialBindings bindings{instance.textures, instance.params};
                    std::map<std::uint32_t, asset::ImageReadOptions> requested;
                    qcodex::asset_readers::ff25::native::MaterialError requested_failure;
                    if (!material_image_reads(demand.contract(), bindings, requested, requested_failure)) {
                        attempt_material_2_failure = requested_failure;
                        return false;
                    }
                    for (const auto &[index, options] : requested) {
                        auto &merged =
                            reads.try_emplace(index, asset::ImageReadOptions{.native_mips = false}).first->second;
                        merged.native_mips = merged.native_mips || options.native_mips;
                        if (options.mip) {
                            merged.mip = options.mip;
                        }
                        merged.rgba = merged.rgba || options.rgba;
                    }
                    work.push_back({m, c, std::move(bindings), demand.contract(), std::move(instance)});
                    result = MaterialImagesRequested{"requested", requested.size()};
                    return true;
                }()) {
                    if (const auto *source_failure = std::get_if<diagnostics::Failure>(&attempt_material_2_failure)) {
                        const auto &e = *source_failure;
                        if (e.kind == diagnostics::FailureKind::cancelled || e.code == "source_changed") {
                            operation_failure = MaterialError(e);
                            return false;
                        }
                        result = MaterialImagesUnavailable{
                            "unavailable", evidence_diagnostic(asset::DataDiagnostic{e.code, e.message})};
                        candidate.source_preparation = asset::MaterialSourcePreparation::unavailable;
                        candidate.source_diagnostic = asset::DataDiagnostic{e.code, e.message};
                    } else if (const auto *input_failure =
                                   std::get_if<MaterialInputError>(&attempt_material_2_failure)) {
                        const auto &e = *input_failure;
                        result = MaterialImagesUnavailable{"unavailable", e.report()};
                        candidate.source_preparation = asset::MaterialSourcePreparation::unavailable;
                        std::string read_3;
                        diagnostics::Failure read_3_failure;
                        if (!serialize_record(e.report(), read_3, read_3_failure)) {
                            operation_failure = read_3_failure;
                            return false;
                        }
                        candidate.source_diagnostic =
                            asset::DataDiagnostic{"material_contract_unsatisfied", std::move(read_3)};
                    } else {
                        operation_failure = attempt_material_2_failure;
                        return false;
                    }
                }
            }
        }
        material_inputs.update(this->result.materials.size());
        if (all_images) {
            for (std::uint32_t index = 0; index < this->result.images.size(); ++index) {
                reads.try_emplace(index, asset::ImageReadOptions{.native_mips = false});
            }
        }
        std::vector<std::pair<std::uint32_t, asset::ImageReadOptions>> requested_reads;
        for (auto &[index, read] : reads) {
            const bool data_pixels = read.rgba;
            // A native table/curve requirement keeps its exact mip ahead of display preferences.
            if (read.mip) {
                read.native_mips = true;
            } else {
                read.mip = options.mip;
                read.max_edge = options.max_edge;
                read.native_max_edge = options.native_max_edge;
                if (!read.native_mips) {
                    read.prefer_independent_part = options.prefer_independent_part;
                    read.native_mips = options.native_mips;
                }
            }
            read.rgba = read.rgba || options.rgba;
            read.tone_map = !data_pixels && options.tone_map;
            read.slice = data_pixels ? 0 : options.slice;
            read.layer = data_pixels ? 0 : options.layer;
            read.middle_slice = !data_pixels && options.middle_slice;
            read.triangle_filter = options.triangle_filter;
            requested_reads.emplace_back(index, read);
        }
        ReadStage image_progress(progress, asset::GeometryReadPhase::images, requested_reads.size());
        const auto acquire_material_image = [&](std::uint32_t index,
                                                asset::ImageReadOptions settings,
                                                MaterialError &failure,
                                                std::stop_token cancel) {
            auto &image = this->result.images[index].description;
            const bool refined = base_material_texture_edge && !settings.mip && !settings.rgba &&
                image.dimension == asset::ImageDimension::d2 && image.mip_selectable && image.mip_count > 1;
            auto base_settings = settings;
            if (refined) {
                base_settings.native_max_edge = base_material_texture_edge;
                base_settings.native_mips = true;
            }
            if (!acquire_image(index, base_settings, extract, failure, cancel)) {
                return false;
            }
            const auto &issue = this->result.images[index].diagnostic;
            if (refined && issue && (issue->code == "missing_stream" || issue->code == "missing_cdn")) {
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
        std::atomic_size_t images_read = 0;
        diagnostics::Failure read_failure;
        if (!read_parallel(requested_reads.size(),
                stop,
                [&](std::size_t index, std::stop_token cancel, diagnostics::Failure &failure) {
            QCODEX_MEASURE_SCOPE(Ff25::AcquireMaterialImage);
            MaterialError image_failure;
            const auto &[image, settings] = requested_reads[index];
            if (!acquire_material_image(image, settings, image_failure, cancel)) {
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
                read_failure)) {
            operation_failure = read_failure;
            return false;
        }
        for (auto &pending : work) {
            if ((stop).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }

            auto &evaluation = evaluations.find(pending.material)->second;
            auto &candidate = evaluation.candidates[pending.candidate];
            MaterialImagePreparation *read_4;
            if (!report(evaluation, candidate, read_4, operation_failure)) {
                return false;
            }
            auto &result = (*read_4);
            if (MaterialError attempt_material_1_failure; ![&]() -> bool {
                if (qcodex::asset_readers::ff25::native::MaterialError validation_failure;
                    !validate_material_image_payloads(
                        pending.contract, pending.bindings, this->result.images, validation_failure)) {
                    attempt_material_1_failure = validation_failure;
                    return false;
                }
                auto instance = std::move(pending.instance);
                instance.textures = pending.bindings.textures;
                instance.params = pending.bindings.params;

                qcodex::material::ProgramInputSelection projected_program_inputs;
                diagnostics::Failure projected_program_inputs_failure;
                if (!programs.select_provider_inputs(
                        instance, projected_program_inputs, projected_program_inputs_failure, "ff25.material")) {
                    attempt_material_1_failure = projected_program_inputs_failure;
                    return false;
                }
                if (std::move(projected_program_inputs) != candidate.selection) {
                    attempt_material_1_failure = diagnostics::Failure{"material_config_invalid",
                        qcodex::localization::message(
                            "message.materials.image_projection_changed_the_selected_material_program")};
                    return false;
                }

                result = MaterialImagesReady{"ready", material_bindings_report(pending.bindings)};
                candidate.bindings = std::move(pending.bindings);
                candidate.instance = std::move(instance);
                candidate.source_preparation = asset::MaterialSourcePreparation::ready;
                candidate.source_diagnostic.reset();
                return true;
            }()) {
                if (const auto *source_failure = std::get_if<diagnostics::Failure>(&attempt_material_1_failure)) {
                    const auto &e = *source_failure;
                    if (e.kind == diagnostics::FailureKind::cancelled || e.code == "source_changed") {
                        operation_failure = MaterialError(e);
                        return false;
                    }
                    result = MaterialImagesUnavailable{
                        "unavailable", evidence_diagnostic(asset::DataDiagnostic{e.code, e.message})};
                    candidate.source_preparation = asset::MaterialSourcePreparation::unavailable;
                    candidate.source_diagnostic = asset::DataDiagnostic{e.code, e.message};
                } else {
                    operation_failure = attempt_material_1_failure;
                    return false;
                }
            }
        }
        for (auto &[material, evaluation] : evaluations) {
            const auto rank = [&](const MaterialProgramResolution &r) {
                return r.input
                    ? (evaluation.candidates[*r.input].source_preparation == asset::MaterialSourcePreparation::ready
                              ? 0
                              : 1)
                    : r.code == "material_program_unrecognized" ? 2
                                                                : 1;
            };
            auto selected = std::size_t{0};
            for (std::size_t n = 1; n < evaluation.resolutions.size(); ++n) {
                if (rank(evaluation.resolutions[n]) < rank(evaluation.resolutions[selected])) {
                    selected = n;
                }
            }
            evaluation.source_selected = selected;
            evaluation.inspection.source_selected = selected;
        }

        struct BasicWork {
            std::uint32_t material;
            std::optional<std::uint32_t> technique;
            iw_model::BasicMaterialInput input;
        };
        std::vector<BasicWork> basic_work;
        std::vector<std::uint32_t> requested_basic_reads;
        std::set<std::uint32_t> basic_image_reads;
        for (const auto &[index, evaluation] : evaluations) {
            if (stop.stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }
            if (!ordinary_model_materials.contains(index) && !reference_world_materials.contains(index)) {
                continue;
            }
            const auto &resolution = evaluation.resolutions[evaluation.source_selected.value_or(evaluation.selected)];
            if (resolution.input &&
                evaluation.candidates[*resolution.input].source_preparation ==
                    asset::MaterialSourcePreparation::ready) {
                continue;
            }
            const auto &source = result.materials[index];
            material_evidence::MaterialSnapshot raw;
            diagnostics::Failure failure;
            if (!material_evidence::read(source.payload, raw, failure)) {
                operation_failure = failure;
                return false;
            }
            if (!raw.preview_request ||
                (!is_ordinary_model_draw_request(*raw.preview_request) &&
                    !is_reference_world_surface_draw_request(*raw.preview_request))) {
                continue;
            }
            asset::DataDiagnostic unavailable;
            auto input = basic_slot_input(raw, result.images.size(), unavailable);
            if (!input) {
                basic_preview_failures.emplace(index, std::move(unavailable));
                continue;
            }
            for (const auto image : {std::optional{input->color}, input->normal, input->tint_mask}) {
                if (image && result.images[*image].description.native_payload().empty() &&
                    basic_image_reads.insert(*image).second) {
                    requested_basic_reads.push_back(*image);
                }
            }
            basic_work.push_back({index, resolution.technique, std::move(*input)});
        }
        if (!requested_basic_reads.empty()) {
            image_progress.set_total(requested_reads.size() + requested_basic_reads.size());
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
        for (const auto &[index, technique, input] : basic_work) {
            if (stop.stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }
            asset::MaterialResolution native_resolution;
            native_resolution.technique = technique;
            if (auto basic = iw_model::basic_material_preview(
                    input, result.materials[index], result.images, native_resolution)) {
                basic_previews.emplace(index, std::move(*basic));
            } else {
                const auto &image = result.images[input.color];
                basic_preview_failures.emplace(index,
                    asset::DataDiagnostic{"native_slot_color_unavailable",
                        image.diagnostic ? image.diagnostic->message
                                         : localization::Text{"The base color has no readable 2D texture payload"}});
            }
        }

        return true;
    }
    bool MaterialReader::prepare_preview_geometry(const asset::ModelGeometry *model, MaterialError &operation_failure) {
        QCODEX_MEASURE_SCOPE(Ff25::PrepareMaterialGeometry);

        for (std::uint32_t n = 0; n < this->result.materials.size(); ++n) {
            if ((stop).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }

            MaterialProgramEvaluation *read_1;
            if (!evaluate(n, read_1, operation_failure)) {
                return false;
            }
            auto &evaluation = (*read_1);
            for (auto &candidate : evaluation.candidates) {
                if (candidate.source_preparation == asset::MaterialSourcePreparation::unavailable ||
                    candidate.instance.preview_geometry.empty()) {
                    continue;
                }
                auto instance = candidate.instance;
                if (diagnostics::Failure validation_failure; !materials::apply_preview_geometry(
                        model, this->result.model_slots, n, instance, validation_failure)) {
                    operation_failure = validation_failure;
                    return false;
                }

                qcodex::material::ProgramInputSelection calibrated_program_inputs;
                if (diagnostics::Failure calibrated_program_inputs_failure; !programs.select_provider_inputs(
                        instance, calibrated_program_inputs, calibrated_program_inputs_failure, "ff25.material")) {
                    operation_failure = calibrated_program_inputs_failure;
                    return false;
                }
                if (std::move(calibrated_program_inputs) != candidate.selection) {
                    operation_failure = diagnostics::Failure{"material_config_invalid",
                        qcodex::localization::message(
                            "message.materials.preview_calibration_changed_the_selected_material_program")};
                    return false;
                }

                candidate.bindings.params = instance.params;
                candidate.instance = std::move(instance);
            }
        }

        return true;
    }
    bool MaterialReader::prepare_vertices(std::span<const asset::MeshData> meshes,
        const asset::SceneGeometry *scene,
        bool inspect_candidates,
        MaterialError &operation_failure) {
        QCODEX_MEASURE_SCOPE(Ff25::PrepareMaterialVertices);

        std::vector<std::uint32_t> formats;
        for (const auto &image : this->result.images) {
            formats.push_back(image.description.dxgi_format);
        }
        std::map<std::uint32_t, std::vector<std::size_t>> by_slot;
        for (std::size_t n = 0; n < meshes.size(); ++n) {
            by_slot[meshes[n].material_slot].push_back(n);
        }
        for (const auto &binding : result.model_slots) {
            const auto selected = by_slot.find(binding.slot);
            if (!binding.material || selected == by_slot.end()) {
                continue;
            }
            const auto basic = basic_previews.find(*binding.material);
            if (basic == basic_previews.end() || !basic->second.instance->textures.contains("normal")) {
                continue;
            }
            if (std::ranges::any_of(selected->second, [&](std::size_t index) {
                    const auto &mesh = meshes[index];
                    return mesh.uvs && (!mesh.normals || !mesh.tangents);
                })) {
                auto &instance = *basic->second.instance;
                instance.textures.erase("normal");
                instance.params["normal_enabled"] = std::vector<std::uint32_t>{0u};
                basic->second.support.issues.push_back({material::IssueSeverity::warning,
                    "geometry_inputs",
                    "native_slot_tangent_basis_unavailable",
                    "normal",
                    "The preview omits the optional NOG because the selected surfaces lack a tangent basis"});
            }
        }
        material_model_source::ScenePoses scene_poses(scene, stop);
        std::optional<MaterialInstanceReader> instance_sources;
        std::map<std::pair<std::uint32_t, std::size_t>, std::optional<asset::DataDiagnostic>> source_checks;
        for (auto &binding : this->result.model_slots) {
            if (!binding.material) {
                continue;
            }
            const auto selected = by_slot.find(binding.slot);
            if (selected == by_slot.end()) {
                continue;
            }
            if (const auto basic = basic_previews.find(*binding.material); basic != basic_previews.end()) {
                for (const auto mesh_index : selected->second) {
                    if (auto vertex = iw_model::basic_material_vertices(
                            meshes[mesh_index], static_cast<std::uint32_t>(mesh_index), *basic->second.instance)) {
                        binding.vertex_candidates.push_back(std::move(*vertex));
                    }
                }
                continue;
            }
            material_evidence::MaterialSnapshot raw;
            if (diagnostics::Failure raw_failure;
                !material_evidence::read(this->result.materials[*binding.material].payload, raw, raw_failure)) {
                operation_failure = raw_failure;
                return false;
            }
            const auto packet = MaterialPacket::program_inputs(raw, this->result.images.size());
            MaterialProgramEvaluation *read_1;
            if (!evaluate(*binding.material, read_1, operation_failure)) {
                return false;
            }
            auto &evaluated = (*read_1);
            const auto selected_input =
                evaluated.resolutions[evaluated.source_selected.value_or(evaluated.selected)].input;
            const auto candidate_count = evaluated.candidates.size();
            std::size_t first_candidate = 0;
            std::size_t end_candidate = candidate_count;
            if (!inspect_candidates) {
                first_candidate = std::min(selected_input.value_or(candidate_count), candidate_count);
                end_candidate = first_candidate < candidate_count ? first_candidate + 1 : candidate_count;
                const auto skipped = candidate_count - (end_candidate - first_candidate);
                if (skipped) {
                    QCODEX_MEASURE_COUNT(Ff25::MaterialVertexCandidatesSkipped, skipped * selected->second.size());
                }
            }
            if (first_candidate == end_candidate) {
                continue;
            }
            for (std::size_t c = first_candidate; c < end_candidate; ++c) {
                const auto key = std::pair{*binding.material, c};
                if (source_checks.contains(key)) {
                    continue;
                }
                const auto &candidate = evaluated.candidates[c];
                std::optional<asset::DataDiagnostic> error;
                if (candidate.source_preparation != asset::MaterialSourcePreparation::ready) {
                    error = candidate.source_diagnostic.value_or(diagnostic("required_input_missing",
                        qcodex::localization::message(
                            "message.materials.selected_material_source_preparation_is_incomplete")));
                } else {
                    if (MaterialError attempt_material_2_failure; ![&]() -> bool {
                        material::InstanceDesc expected;
                        qcodex::asset_readers::ff25::native::MaterialError expected_failure;
                        if (!prepare_material_source(this->result.materials[*binding.material],
                                candidate.technique,
                                candidate.instance,
                                candidate.selection,
                                this->result.images,
                                programs,
                                true,
                                expected,
                                expected_failure)) {
                            attempt_material_2_failure = expected_failure;
                            return false;
                        }
                        if (expected.textures != candidate.instance.textures ||
                            expected.params != candidate.instance.params) {
                            attempt_material_2_failure = diagnostics::Failure{"invalid_content",
                                qcodex::localization::message(
                                    "message.materials.selected_source_bindings_differ_from_the_effective_material_instance")};
                            return false;
                        }
                        if (candidate.bindings.textures != candidate.instance.textures ||
                            candidate.bindings.params != candidate.instance.params) {
                            attempt_material_2_failure = diagnostics::Failure{"invalid_content",
                                qcodex::localization::message(
                                    "message.materials.geometry_input_bindings_differ_from_the_effective_material_instance")};
                            return false;
                        }
                        return true;
                    }()) {
                        if (const auto *source_failure =
                                std::get_if<diagnostics::Failure>(&attempt_material_2_failure)) {
                            const auto &e = *source_failure;
                            if (e.kind == diagnostics::FailureKind::cancelled || e.code == "source_changed") {
                                operation_failure = MaterialError(e);
                                return false;
                            }
                            error = diagnostic(e.code.c_str(), e.message);
                        } else if (const auto *input_failure =
                                       std::get_if<MaterialInputError>(&attempt_material_2_failure)) {
                            const auto &e = *input_failure;
                            std::string read_2;
                            diagnostics::Failure read_2_failure;
                            if (!serialize_record(e.report(), read_2, read_2_failure)) {
                                operation_failure = read_2_failure;
                                return false;
                            }
                            error = diagnostic("material_contract_unsatisfied", std::move(read_2));
                        } else {
                            operation_failure = attempt_material_2_failure;
                            return false;
                        }
                    }
                }
                source_checks.emplace(key, std::move(error));
            }
            // 同一材质槽的网格共享已验证的输入声明和原图像表。顶点与实例数据仍逐网格验证。
            std::vector<std::optional<MaterialDemand>> vertex_demands(evaluated.candidates.size());
            for (const auto mesh_index : selected->second) {
                const auto mesh = meshes.begin() + mesh_index;
                if ((stop).stop_requested()) {
                    operation_failure = diagnostics::cancellation_failure();
                    return false;
                }

                MaterialGeometrySource snapshot;
                std::optional<asset::DataDiagnostic> geometry_error;
                if (diagnostics::Failure snapshot_failure;
                    !read_material_geometry_source(mesh->payload, snapshot, snapshot_failure)) {
                    const auto &payload = mesh->payload;
                    const bool reference_curve = payload.provider_id == "native" && payload.version == 1 &&
                        (payload.format == "ff25.spline_mesh" || payload.format == "ff25.procedural_rest_mesh");
                    if (!reference_curve || snapshot_failure.code != "semantic_unknown") {
                        operation_failure = snapshot_failure;
                        return false;
                    }
                    // 已有曲线来源门仅阻断本 mesh 的候选；不把原始网格当作变形后的材质帧。
                    geometry_error = diagnostic(snapshot_failure.code.c_str(), snapshot_failure.message);
                }
                for (std::size_t c = first_candidate; c < end_candidate; ++c) {
                    auto &candidate = evaluated.candidates[c];
                    if ((stop).stop_requested()) {
                        operation_failure = diagnostics::cancellation_failure();
                        return false;
                    }

                    if (candidate.candidate_index >= evaluated.inspection.candidates.size() ||
                        candidate.rule_index >=
                            evaluated.inspection.candidates[candidate.candidate_index].input_candidates.size()) {
                        operation_failure =
                            diagnostics::Failure{"invalid_content", "Material inspection candidate is out of range"};
                        return false;
                    }
                    const auto &entry = evaluated.inspection.candidates[candidate.candidate_index]
                                            .input_candidates[candidate.rule_index];
                    asset::MaterialVertexPreparation prepared;
                    prepared.mesh_index = static_cast<std::uint32_t>(mesh_index);
                    prepared.rule_id = entry.rule_id;
                    prepared.algorithm = entry.algorithm;
                    prepared.program = entry.program.value_or(std::string{});
                    prepared.variant = entry.variant;
                    prepared.instance_channels = candidate.instance_channels;
                    prepared.selected = selected_input && *selected_input == c;

                    const auto &cached_source_error = source_checks.find({*binding.material, c})->second;
                    if (cached_source_error) {
                        prepared.diagnostic = cached_source_error;
                        binding.vertex_candidates.push_back(std::move(prepared));
                        continue;
                    }

                    if (geometry_error) {
                        prepared.diagnostic = geometry_error;
                        binding.vertex_candidates.push_back(std::move(prepared));
                        continue;
                    }

                    if (MaterialError attempt_material_1_failure; ![&]() -> bool {
                        auto &cached_demand = vertex_demands[c];
                        if (!cached_demand) {
                            MaterialDemand demand(raw, packet);
                            if (!demand.initialize(candidate.provider_inputs, attempt_material_1_failure) ||
                                !validate_material_data_tables(demand.contract(),
                                    candidate.bindings,
                                    this->result.images,
                                    attempt_material_1_failure)) {
                                return false;
                            }
                            cached_demand.emplace(std::move(demand));
                        }
                        const auto &demand = *cached_demand;
                        material::VertexMaterialInputs inputs;
                        qcodex::asset_readers::ff25::native::MaterialError inputs_failure;
                        if (!material_model_vertices(raw,
                                packet,
                                demand,
                                prepared.rule_id,
                                snapshot,
                                *mesh,
                                formats,
                                candidate.vertex_channels,
                                inputs,
                                inputs_failure,
                                scene,
                                static_cast<std::uint32_t>(mesh_index),
                                scene_poses)) {
                            attempt_material_1_failure = inputs_failure;
                            return false;
                        }
                        std::string mode;
                        diagnostics::Failure mode_failure;
                        if (!materials::declarations::optional(
                                demand.contract(), "geometry", std::string{}, mode, mode_failure)) {
                            attempt_material_1_failure = mode_failure;
                            return false;
                        }
                        if (!mode.empty() && mode != "primary" && mode != "decoded_primary" && mode != "packed_card") {
                            if (!entry.image_preparation) {
                                attempt_material_1_failure = diagnostics::Failure{
                                    "invalid_content", "Missing material image preparation report"};
                                return false;
                            }
                            if (!std::holds_alternative<MaterialImagesReady>(*entry.image_preparation)) {
                                attempt_material_1_failure = diagnostics::Failure{"required_input_missing",
                                    qcodex::localization::message(
                                        "message.material-preview.source_bound_material_images_are_unavailable")};
                                return false;
                            }
                        }
                        prepared.inputs = material::retain_vertex_inputs(std::move(inputs));
                        if (candidate.instance_channels) {
                            if (!instance_sources) {
                                MaterialInstanceReader reader(meshes, scene, stop);
                                diagnostics::Failure reader_failure;
                                if (!reader.initialize(reader_failure)) {
                                    attempt_material_1_failure = reader_failure;
                                    return false;
                                }
                                instance_sources.emplace(std::move(reader));
                            }
                            diagnostics::Failure candidates_field_failure;
                            if (!instance_sources->prepare(raw,
                                    demand.contract(),
                                    static_cast<std::uint32_t>(mesh_index),
                                    candidate.instance_channels,
                                    prepared.instances,
                                    candidates_field_failure)) {
                                attempt_material_1_failure = candidates_field_failure;
                                return false;
                            }
                        }
                        return true;
                    }()) {
                        if (const auto *source_failure =
                                std::get_if<diagnostics::Failure>(&attempt_material_1_failure)) {
                            const auto &e = *source_failure;
                            if (e.kind == diagnostics::FailureKind::cancelled || e.code == "source_changed") {
                                operation_failure = MaterialError(e);
                                return false;
                            }
                            prepared.inputs.reset();
                            prepared.instances.reset();
                            prepared.diagnostic = diagnostic(e.code.c_str(), e.message);
                        } else if (const auto *input_failure =
                                       std::get_if<MaterialInputError>(&attempt_material_1_failure)) {
                            const auto &e = *input_failure;
                            prepared.inputs.reset();
                            prepared.instances.reset();
                            if (e.operation == "native_frame.da2f_source27_weights") {
                                // 此必需 float4 producer 失败后只保留程序描述；
                                // common 层必须在 instantiate 之前看到来源不可用。
                                std::string source_report;
                                diagnostics::Failure report_failure;
                                if (!serialize_record(e.report(), source_report, report_failure)) {
                                    operation_failure = report_failure;
                                    return false;
                                }
                                prepared.diagnostic = diagnostic("material_contract_unsatisfied", source_report);
                                candidate.source_preparation = asset::MaterialSourcePreparation::unavailable;
                                candidate.source_diagnostic = prepared.diagnostic;
                            } else {
                                prepared.diagnostic = diagnostic("semantic_unknown", e.operation + ": " + e.detail);
                            }
                        } else {
                            operation_failure = attempt_material_1_failure;
                            return false;
                        }
                    }

                    binding.vertex_candidates.push_back(std::move(prepared));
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
    bool MaterialReader::acquire_source_images(
        const asset::ImageReadOptions &options, const StreamReader &extract, MaterialError &operation_failure) {
        for (const auto &material : result.materials) {
            for (const auto &slot : material.texture_slots) {
                if (!slot.image && slot.diagnostic && slot.diagnostic->code != "null_image") {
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

            MaterialProgramEvaluation *read_1;
            if (!evaluate(n, read_1, operation_failure)) {
                return false;
            }
            const auto &evaluated = (*read_1);
            material_evidence::MaterialSnapshot support_source;
            diagnostics::Failure support_source_failure;
            if (!material_evidence::read(this->result.materials[n].payload, support_source, support_source_failure)) {
                operation_failure = support_source_failure;
                return false;
            }
            asset::MaterialAdaptation adaptation;
            adaptation.selected = evaluated.source_selected.value_or(evaluated.selected);
            for (const auto &resolution : evaluated.resolutions) {
                asset::MaterialResolution result;
                result.technique = resolution.technique;
                if (resolution.diagnostic.state == "not_requested") {
                    // 未请求准备不等同于算法未解决或真实来源失败；不创建可执行 instance。
                    result.support.checked = false;
                    result.source_preparation = asset::MaterialSourcePreparation::not_requested;
                    adaptation.candidates.push_back(std::move(result));
                    continue;
                }
                result.support.checked = true;
                if (resolution.input) {
                    const auto &candidate = evaluated.candidates[*resolution.input];
                    result.source_preparation = candidate.source_preparation;
                    // 支持判定来自启用行为与程序声明，不从后续编译或上传结果推断。
                    const auto support_packet = MaterialPacket::program_inputs(support_source, this->result.images.size());
                    MaterialDemand support_demand(support_source, support_packet);
                    if (!support_demand.initialize(candidate.provider_inputs, operation_failure) ||
                        !collect_unimplemented_material_outputs(support_demand,
                            candidate.instance.algorithm == "material.surface_local_channels" &&
                                candidate.instance.program == "local",
                            result.support.issues,
                            operation_failure)) {
                        return false;
                    }
                    collect_cod_program_support(candidate.instance, result.support.issues);
                    const std::string_view rule_id = candidate.instance.matched ? candidate.instance.matched->rule_id : "";
                    const bool layered_side = rule_id == "ff25.local_layers.model_local_side_reference" &&
                        support_source.gpu.layer_count > 1u;
                    const bool local_emission = rule_id == "ff25.local_layers.model_local_emission_reference";
                    const bool model_local_response = rule_id == "ff25.local_layers.model_local_side_reference" ||
                        rule_id == "ff25.local_layers.model_local_mfp_reference" || local_emission;
                    const bool short_prefix_response = model_local_response && support_source.gpu_layout &&
                        support_source.gpu_layout->first_layer_offset == 124u;
                    const bool short_prefix_layered = short_prefix_response && support_source.gpu.layer_count == 2u;
                    const bool object_frame_atlas = rule_id == "ff25.local_layers.model_local_mfp_reference" &&
                        support_source.gpu_layout && support_source.gpu_layout->first_layer_offset == 164u;
                    const bool layered_emission = local_emission && support_source.gpu.layer_count == 2u;
                    const bool directional_emission = rule_id == "ff25.local_layers.model_local_directional_emission_reference";
                    const bool displaced_emission = rule_id == "ff25.local_layers.model_displaced_emission_reference";
                    const bool atlas_emission = rule_id == "ff25.local_layers.model_atlas_emission_reference";
                    const bool view_emission = rule_id == "ff25.local_layers.model_view_emission_reference";
                    const bool model_transmission_film = rule_id == "ff25.local_layers.model_transmission_film_reference";
                    const bool sampled_mfp = rule_id == "ff25.local_layers.sampled_side_one_relocated_scene" ||
                        rule_id == "ff25.local_layers.sampled_side_two_relocated_scene";
                    if (rule_id == "ff25.character.optical.front_reference") {
                        const material_evidence::Technique *color = nullptr;
                        std::optional<std::string> ps;
                        MaterialError optical_issue;
                        if (require_material_pass(support_source, 18u, color, optical_issue) &&
                            material_shader_key(color, "ps", ps, optical_issue) &&
                            (ps == "3ec188f5e9ad4024" || ps == "1bbe0a06e5cec2b9" || ps == "62fc76e00fca120b")) {
                            result.support.issues.push_back({material::IssueSeverity::warning,
                                "input",
                                "native_optical_volume_inputs_omitted",
                                "optical_volume_and_frame_accumulation",
                                "The native optical passes select volume data using C8.Z7-9, Source82/83 and "
                                "cb3[652].w, and encode accumulation depth using cb3[465].w. This preview uses the "
                                "workbench camera and optical buffer with the original file coverage and transmission"});
                            result.support.issues.push_back({material::IssueSeverity::warning,
                                "input",
                                "native_optical_draw_inputs_omitted",
                                "draw_coverage_and_scene_composition",
                                "Native Source24 supplies draw-dependent coverage and the C8.Y5 scene selector. "
                                "The workbench evaluates source-local layers and the original coverage inputs"});
                            if (candidate.instance.textures.contains("emission")) {
                                result.support.issues.push_back({material::IssueSeverity::warning,
                                    "input",
                                    "native_optical_emission_frame_inputs_omitted",
                                    "emission_frame_gains",
                                    "Native PS3ec1 can replace or adjust R87.y with Source8 and draw inputs and "
                                    "applies cb3[5].w, cb3[32].x and frame display selection. The file reference "
                                    "uses the original R73 and R87.y with explicit workbench gains"});
                            }
                        }
                    }
                    if (layered_side || short_prefix_layered || layered_emission || directional_emission || view_emission ||
                        (object_frame_atlas && support_source.gpu.layer_count > 1u) ||
                        rule_id == "ff25.local_layers.directional_mfp_ready_layers") {
                        result.support.issues.push_back({material::IssueSeverity::warning,
                            "input",
                            "native_layer_entity_overrides_omitted",
                            "per_entity_layer_overrides",
                            "Native execution bits 22–24 permit Source8 to replace layer UV, tint and coefficients. "
                            "This ordinary model reference evaluates the authored file values"});
                    }
                    if (short_prefix_layered) {
                        result.support.issues.push_back({material::IssueSeverity::warning,
                            "input",
                            "native_short_prefix_output_composition_omitted",
                            "post_layer_colour_composition",
                            "Native PS1baed C8.Y2 selects the authored R36.x output term. The original colour "
                            "composition also uses cb3[25] and cb3[26] and remains outside the file-local response"});
                    }
                    const bool compact_ps23 = model_local_response && support_source.techset == "73fde55c9b7e0409";
                    if (object_frame_atlas) {
                        result.support.issues.push_back({material::IssueSeverity::warning,
                            "input",
                            "native_object_frame_atlas_inputs_omitted",
                            "object_frame.normal_atlas",
                            "Native C8.Z16 and Z17 enable R11 colour and R12 normal/AO overlays. "
                            "VS Source27 supplies their evaluated float4 weights. Those frame values are unavailable. "
                            "The reference evaluates the authored local layers and MFP with the atlas overlay omitted"});
                    }
                    if (layered_side || compact_ps23 || local_emission || atlas_emission || directional_emission ||
                        object_frame_atlas || sampled_mfp ||
                        (short_prefix_response && support_source.gpu.layer_count == 1u)) {
                        result.support.issues.push_back({material::IssueSeverity::warning,
                            "input",
                            "native_directional_draw_scene_inputs_omitted",
                            "colour_scene_composition",
                            "Native C8.Y5 permits colour scene composition from Source24 draw records and Source20 "
                            "projection inputs. The file-local response uses the authored surface layers"});
                    }
                    if (local_emission || atlas_emission) {
                        result.support.issues.push_back({material::IssueSeverity::warning,
                            "input",
                            "native_emission_frame_gains_omitted",
                            "emission_frame_gains",
                            "Native emission multiplies R73 by cb3[32].x and, when FLAGS20 is set, cb3[5].w. "
                            "The workbench evaluates the authored R73 and R87.y with its explicit emission gains"});
                    }
                    if (atlas_emission) {
                        result.support.issues.push_back({material::IssueSeverity::warning,
                            "input",
                            "native_atlas_entity_frame_omitted",
                            "atlas_cell_selection",
                            "Native Source8 can supply the entity's atlas cell. The workbench uses the native "
                            "clock-driven branch with the authored grid, rate and phase and the workbench timeline."});
                    }
                    if (view_emission) {
                        result.support.issues.push_back({material::IssueSeverity::warning,
                            "input",
                            "native_view_emission_frame_inputs_omitted",
                            "emission_and_scene_composition",
                            "The authored R103.x offset uses the workbench camera. Native cb3[5].w and cb3[32].x "
                            "emission gains and the Source24/20 scene inputs remain unavailable."});
                    }
                    if (directional_emission) {
                        result.support.issues.push_back({material::IssueSeverity::warning,
                            "input",
                            "native_post_layer_scene_output_omitted",
                            "post_layer_colour_composition",
                            "Native PS0612 C8.Y2/Y1 read R36 and R5 with cb3[25] and Source24 controls. "
                            "This frame-dependent output composition remains outside the local material response"});
                        result.support.issues.push_back({material::IssueSeverity::warning,
                            "input",
                            "native_emission_frame_gains_omitted",
                            "emission_frame_gains",
                            "Native PS0612 applies cb3[32].x to its R73 emission. The workbench evaluates "
                            "the authored R73 and R87.y with its explicit reference gain"});
                    }
                    if (displaced_emission && support_source.gpu.layer_count == 3u) {
                        result.support.issues.push_back({material::IssueSeverity::warning,
                            "input",
                            "native_layer_height_frame_input_omitted",
                            "emission_layer_height",
                            "Native Source8 supplies the per-draw height. The workbench uses the authored R114 red "
                            "channel, the file's height ramp and the explicit third-layer height reference."});
                    }
                    if (displaced_emission) {
                        result.support.issues.push_back({material::IssueSeverity::warning,
                            "input",
                            "native_displaced_emission_frame_inputs_omitted",
                            "post_layer_colour_composition",
                            "The workbench timeline drives the authored R25/R0 displacement on the second layer. "
                            "Native Source24/Source8 controls and cb3[25] still feed R5/R36 post-layer composition. "
                            "The game clock, entity overrides and native emission gains are unavailable."});
                    }
                    if (model_transmission_film) {
                        result.support.issues.push_back({material::IssueSeverity::warning,
                            "input",
                            "native_transmission_volume_inputs_omitted",
                            "transmission_scene_composition",
                            "The file-local surface evaluates Ready transmission, thickness and enabled film. "
                            "The original additive scene pass obtains its volume index from Source24 and volume "
                            "data from Source82/83 and cb3[652].w. Optical accumulation and attachment composition "
                            "also read the native depth and flags in cb3[465].w and cb3[465].x."});
                    }
                    if (layered_side || compact_ps23 || short_prefix_response || local_emission || displaced_emission ||
                        directional_emission || object_frame_atlas || atlas_emission || view_emission ||
                        model_transmission_film || sampled_mfp ||
                        rule_id == "ff25.local_layers.directional_one_mfp_ready_entity_depth" ||
                        rule_id == "ff25.local_layers.opaque_film_short_prefix") {
                        const material_evidence::Technique *depth = nullptr;
                        std::optional<std::string> depth_ps;
                        MaterialError depth_issue;
                        if (require_material_pass(support_source, 0u, depth, depth_issue) &&
                            material_shader_key(depth, "ps", depth_ps, depth_issue) &&
                            (depth_ps == "594b1e5773b8c32b" || depth_ps == "699d37ff36a14907" ||
                                (displaced_emission && depth_ps == "32ea4904ebe5d59d"))) {
                            result.support.issues.push_back({material::IssueSeverity::warning,
                                "algorithm",
                                "native_depth_coverage_frame_inputs_omitted",
                                "depth_coverage",
                                entity_depth_fade_detail});
                        }
                    }
                    if (result.support.issues.empty()) {
                        result.support.level = material::SupportLevel::complete;
                    } else if (std::ranges::any_of(result.support.issues, [](const material::SupportIssue &issue) {
                        return issue.severity == material::IssueSeverity::error;
                    })) {
                        result.support.level = material::SupportLevel::partial_blocked;
                    } else {
                        result.support.level = material::SupportLevel::partial_previewable;
                    }
                    if (candidate.source_preparation == asset::MaterialSourcePreparation::unavailable) {
                        result.diagnostic = candidate.source_diagnostic;
                        const auto &contract = support_demand.contract();
                        if (contract.contains("geometry") && contract.at("geometry").is_string() &&
                            contract.at("geometry").get_string() == "ordinary_da2f_mayhem") {
                            // 此已选程序有必需的原生四 float producer。来源失败
                            // 不改变已实现数学，但四类结果必须保留无法预览状态。
                            result.support.level = material::SupportLevel::partial_blocked;
                            result.support.issues.push_back({material::IssueSeverity::error,
                                "input",
                                candidate.source_diagnostic ? candidate.source_diagnostic->code
                                                            : "required_input_missing",
                                "source_preparation",
                                candidate.source_diagnostic
                                    ? candidate.source_diagnostic->message
                                    : "The own da2f programme's required native source inputs are unavailable"});
                        }
                    }
                    result.instance = candidate.instance;
                } else {
                    auto failure_report = resolution.diagnostic;
                    if (resolution.technique && support_source.techset && support_source.techset_snapshot &&
                        support_source.techset_snapshot->key == *support_source.techset) {
                        // resolution 来自明确的提供方 draw 请求；保留实际技术和重建资格，不声称 observed。
                        // 不从其它技术或来源借用缺失的 VS、PS 或摘要。
                        MaterialNativeCandidateIdentity identity;
                        identity.technique = *resolution.technique;
                        if (evaluated.inspection.draw_request) {
                            identity.native_selection = evaluated.inspection.draw_request->native_selection;
                        }
                        const auto &techniques = support_source.techset_snapshot->techniques;
                        if (*resolution.technique < techniques.size() && techniques[*resolution.technique]) {
                            identity.technique_present = true;
                            const auto &native_technique = *techniques[*resolution.technique];
                            for (const auto stage : {"vs", "ps"}) {
                                bool present = false;
                                for (const auto &shader : native_technique.shaders) {
                                    if (shader && shader->stage == stage) {
                                        identity.shaders.push_back({shader->stage,
                                            shader->stream_state,
                                            shader->key,
                                            shader->dxbc_sha256,
                                            shader->diagnostic});
                                        present = true;
                                    }
                                }
                                if (!present) {
                                    identity.shaders.push_back({stage, "not_declared", {}, {}, {}});
                                }
                            }
                        }
                        failure_report.native_candidate_identity = std::move(identity);
                    }
                    std::string read_2;
                    if (diagnostics::Failure read_2_failure;
                        !serialize_record(failure_report, read_2, read_2_failure)) {
                        operation_failure = read_2_failure;
                        return false;
                    }
                    result.diagnostic = asset::DataDiagnostic{resolution.code, read_2};
                    if (resolution.code == "native_draw_request_unavailable") {
                        result.source_preparation = asset::MaterialSourcePreparation::unavailable;
                        result.support.checked = false;
                        result.support.issues.push_back({material::IssueSeverity::error,
                            "input",
                            resolution.code,
                            "native_draw_request",
                            result.diagnostic->message});
                        adaptation.candidates.push_back(std::move(result));
                        continue;
                    }
                    const bool program_known = std::ranges::any_of(
                        evaluated.inspection.family_recognition.candidates, [&](const auto &candidate) {
                        return candidate.technique == resolution.technique && !candidate.programs.empty();
                    });
                    const bool native_inputs_blocked = resolution.diagnostic.state == "native_inputs_unavailable";
                    result.support.level = program_known || native_inputs_blocked
                        ? material::SupportLevel::partial_blocked
                        : material::SupportLevel::unresolved;
                    if (native_inputs_blocked) {
                        // 只有来源身份和缺口已核验，未准备任何算法或 instance；后续原来源错误仍可覆盖此报告。
                        result.support.checked = false;
                        result.source_preparation = asset::MaterialSourcePreparation::unavailable;
                    }
                    result.support.issues.push_back({material::IssueSeverity::error,
                        native_inputs_blocked ? "input" : "interpretation",
                        resolution.code,
                        "native_program_inputs",
                        result.diagnostic->message});
                    // 未取得原始 shader 身份时，不能把未检查的输入误归入未知算法。
                    bool identity_unavailable = support_source.techset && !support_source.techset_snapshot;
                    if (resolution.technique && support_source.techset_snapshot) {
                        const auto &techniques = support_source.techset_snapshot->techniques;
                        if (*resolution.technique >= techniques.size() || !techniques[*resolution.technique]) {
                            identity_unavailable = true;
                        } else {
                            for (const auto &shader : techniques[*resolution.technique]->shaders) {
                                if (shader && (shader->stage == "vs" || shader->stage == "ps") &&
                                    (shader->key.empty() || shader->key == "0000000000000000")) {
                                    identity_unavailable = true;
                                }
                            }
                        }
                    }
                    if (identity_unavailable) {
                        result.support.checked = false;
                        result.source_preparation = asset::MaterialSourcePreparation::unavailable;
                        result.diagnostic = asset::DataDiagnostic{"shader_identity_unavailable",
                            failure_report.native_candidate_identity
                                ? "The original shader identity is unavailable; native program support was not checked; offline candidate: " +
                                    read_2
                                : "The original shader identity is unavailable; native program support was not checked"};
                        result.support.issues = {{material::IssueSeverity::error,
                            "source",
                            "shader_identity_unavailable",
                            "native_program_identity",
                            result.diagnostic->message}};
                    }
                    if (!support_source.dependency_issues.empty()) {
                        const auto &issue = support_source.dependency_issues.front();
                        result.support.checked = false;
                        result.source_preparation = asset::MaterialSourcePreparation::unavailable;
                        result.diagnostic = asset::DataDiagnostic{issue.diagnostic.code, issue.diagnostic.message};
                        result.support.issues.clear();
                        for (const auto &dependency_issue : support_source.dependency_issues) {
                            result.support.issues.push_back({material::IssueSeverity::error,
                                "source",
                                dependency_issue.diagnostic.code,
                                std::format("kind_{}_field_0x{:x}", dependency_issue.kind, dependency_issue.field),
                                dependency_issue.diagnostic.message});
                        }
                    }
                }
                // 来源问题属于实际消费的技术，不能把其他技术的未加载描述符升级为本路径失败。
                if (resolution.technique && support_source.techset_snapshot) {
                    const auto &techniques = support_source.techset_snapshot->techniques;
                    if (*resolution.technique < techniques.size() && techniques[*resolution.technique]) {
                        for (const auto &shader : techniques[*resolution.technique]->shaders) {
                            if (!shader || (shader->stage != "vs" && shader->stage != "ps") || !shader->diagnostic) {
                                continue;
                            }
                            const auto &issue = *shader->diagnostic;
                            result.support.issues.push_back({material::IssueSeverity::warning,
                                "source",
                                issue.code,
                                "native_program_identity",
                                std::format("technique {} {} shader {}: {}",
                                    *resolution.technique,
                                    shader->stage,
                                    shader->key,
                                    issue.message)});
                        }
                    }
                }
                adaptation.candidates.push_back(std::move(result));
            }
            auto &selected = adaptation.candidates[adaptation.selected];
            if (auto basic = basic_previews.find(n); basic != basic_previews.end()) {
                if (selected.diagnostic) {
                    const auto &issue = *selected.diagnostic;
                    basic->second.support.issues.push_back({material::IssueSeverity::warning,
                        "interpretation",
                        issue.code,
                        "native_program_inputs",
                        issue.message});
                }
                adaptation.selected = adaptation.candidates.size();
                adaptation.candidates.push_back(std::move(basic->second));
            } else if (const auto missing = basic_preview_failures.find(n); missing != basic_preview_failures.end()) {
                const auto &issue = missing->second;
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
        MaterialProgramEvaluation *evaluation;
        if (!evaluate(index, evaluation, failure)) {
            return false;
        }
        material_evidence::Grouping grouping;
        if (raw.techset_snapshot) {
            grouping.techset = raw.techset_snapshot->key;
        }
        const auto detail = glz::merge{raw,
            glz::obj{
                "packet_reads", packet_reads, "colour_techniques", colour, "rule_admission", evaluation->inspection}};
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
