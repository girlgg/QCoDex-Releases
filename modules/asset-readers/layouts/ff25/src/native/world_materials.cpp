#include <qcodex/serialization/binary.hpp>
#include <qcodex/localization/message.hpp>
#include "materials.hpp"
#include "geometry.hpp"
#include "world_deformation.hpp"
#include "material_packet.hpp"
#include "read_progress.hpp"
#include "shaders.hpp"
#include <format>
namespace qcodex::asset_readers::ff25::native {
    namespace world_material_records {
        struct Dependency {
            std::uint32_t kind = 0;
            std::optional<std::string> key;
            serialization::Binary bytes;
        };
        struct Shader {
            std::string stage, key;
        };
        struct Array {
            std::uint32_t offset = 0, stride = 0, count = 0;
            serialization::Binary bytes;
        };
        struct Technique {
            std::uint32_t array_index = 0;
            serialization::Binary header;
            std::vector<std::optional<Shader>> shaders;
            std::vector<Array> arrays;
        };
        struct Techset {
            std::string key;
            serialization::Binary header;
            std::vector<std::uint64_t> masks;
            std::vector<std::optional<Technique>> techniques;
        };
        struct Gpu {
            std::uint32_t texture_binding_count = 0, constant_binding_count = 0, layer_texture_binding_count = 0;
            std::uint32_t layer_constant_binding_count = 0, image_count = 0, constant_value_count = 0;
            std::uint32_t byte_count_or_runtime_index = 0, layer_count = 0;
        };
        struct Layout {
            std::uint32_t total_bytes = 0, first_layer_offset = 0, prefix_constants_offset = 0,
                          prefix_textures_offset = 0;
            std::uint32_t layer_stride = 0, layer_count = 0;
            bool matches_header = false;
            std::vector<glz::skip> binding_offsets;
        };
        /// @brief world 默认源通道核验所需的 ff25.material/2 证据视图，保留原始 byte string 和完整 mask。
        struct Snapshot {
            std::optional<std::string> techset;
            std::optional<Dependency> dependency;
            std::optional<Techset> techset_snapshot;
            Gpu gpu;
            std::optional<Layout> gpu_layout;
            std::vector<glz::skip> slots, texture_bindings, constant_bindings, constant_values;
        };
    }

    void MaterialReader::request_reference_world_surface() {
        world_surface_requested = true;
    }

    void MaterialReader::request_reference_world_spline(const asset::AssetRef &world) {
        spline_world_reference = world;
    }
    bool MaterialReader::spline_frame_requested(
        std::uint32_t slot, bool &eligible, diagnostics::Failure &failure) const {
        eligible = false;
        if (!world_surface_requested || !spline_world_reference) {
            return true;
        }
        const auto binding = std::ranges::find(result.model_slots, slot, &asset::ModelMaterialBinding::slot);
        if (binding == result.model_slots.end() || binding->diagnostic || !binding->material) {
            return true;
        }
        if (*binding->material >= result.materials.size()) {
            failure = {"invalid_content", "Spline source material binding exceeds this Appearance"};
            return false;
        }
        material_evidence::MaterialSnapshot raw;
        if (!material_evidence::read(result.materials[*binding->material].payload, raw, failure)) {
            return false;
        }
        if (!raw.techset_snapshot || raw.techset_snapshot->techniques.size() <= 4u) {
            return true;
        }
        const auto exact = [&](std::uint32_t technique, const char *ps, const char *vs) {
            const auto &pass = raw.techset_snapshot->techniques[technique];
            return pass &&
                std::ranges::any_of(pass->shaders,
                    [&](const auto &v) {
                return v && v->stage == "ps" && v->key == ps;
            }) &&
                std::ranges::any_of(pass->shaders, [&](const auto &v) {
                return v && v->stage == "vs" && v->key == vs;
            });
        };
        // 此处只选真实帧 producer；字段、技术请求与全部图像仍由独立 programme 再资格。
        eligible = exact(4u,
                       "6123ead3399c8402",
                       "35f935b23177091a") &&
            exact(0u,
                "14f0a6158fa3b8b0",
                "2298106bb6a320e1");
        return true;
    }
    bool MaterialReader::bind_spline_reference(asset::MeshData &mesh,
        const asset::AssetRef &world,
        std::vector<std::optional<std::string>> &scene_keys,
        diagnostics::Failure &failure) {
        bool requested;
        if (!spline_frame_requested(mesh.material_slot, requested, failure)) {
            return false;
        }
        if (!requested || world.asset_id.empty() || !world.native_key || !spline_world_reference ||
            world != *spline_world_reference) {
            failure = {"invalid_content", "Spline reference requires the actual World caller and full original source"};
            return false;
        }
        const auto original_slot = mesh.material_slot;
        const auto source_binding =
            std::ranges::find(result.model_slots, original_slot, &asset::ModelMaterialBinding::slot);
        const auto original_material = *source_binding->material;
        spline_source::Snapshot geometry;
        if (!spline_source::read(mesh.payload, geometry, failure)) {
            return false;
        }
        if (geometry.material_reference) {
            failure = {"invalid_content", "Spline source already has a preview material mapping"};
            return false;
        }
        const auto found = spline_slots.find(original_slot);
        const auto preview_slot =
            found != spline_slots.end() ? found->second : static_cast<std::uint32_t>(scene_keys.size());
        if (found == spline_slots.end() && (scene_keys.size() >= UINT32_MAX || result.materials.size() >= UINT32_MAX)) {
            failure = {"invalid_content", "Spline preview material/slot count exceeds uint32"};
            return false;
        }
        geometry.material_reference = spline_source::MaterialReference{
            "ff25.qcodex.file-spline-frame-reference/1", world, original_slot, preview_slot};
        asset::ProviderPayload payload;
        if (!spline_source::retain(geometry, payload, failure)) {
            return false;
        }
        if (found == spline_slots.end()) {
            auto prepared_material = spline_materials.find(original_material);
            if (prepared_material == spline_materials.end()) {
                auto material = result.materials[original_material];
                material_evidence::MaterialSnapshot raw;
                if (!material_evidence::read(material.payload, raw, failure)) {
                    return false;
                }
                raw.preview_request = reference_world_spline_draw_request();
                raw.spline_reference =
                    material_evidence::PreviewSplineReference{"ff25.qcodex.file-spline-frame-reference/1", world};
                if (!material_evidence::retain(raw, material.payload, failure)) {
                    return false;
                }
                material.adaptation.reset();
                material.inspection_json.clear();
                const auto index = static_cast<std::uint32_t>(result.materials.size());
                result.materials.push_back(std::move(material));
                reference_world_materials.insert(index);
                if (const auto original_techset = material_techsets.find(original_material);
                    original_techset != material_techsets.end()) {
                    material_techsets.emplace(index, original_techset->second);
                }
                prepared_material = spline_materials.emplace(original_material, index).first;
            }
            asset::ModelMaterialBinding binding;
            binding.slot = preview_slot;
            binding.material = prepared_material->second;
            // 图像留在同一 Appearance：不复制/重编号 image，不丢完整来源、leases 或原槽。
            result.model_slots.push_back(std::move(binding));
            scene_keys.push_back(result.materials[original_material].logical_key);
            spline_slots.emplace(original_slot, preview_slot);
        }
        mesh.material_slot = preview_slot;
        mesh.payload = std::move(payload);
        return true;
    }
    bool MaterialReader::scene_materials(std::span<const std::optional<View>> views,
        std::vector<std::optional<std::string>> &operation_output,
        diagnostics::Failure &operation_failure,
        const asset::GeometryReadProgressSink &progress) {
        std::vector<std::optional<std::string>> keys;
        keys.reserve(views.size());
        ReadStage materials(progress, asset::GeometryReadPhase::materials, views.size());
        for (const auto view : views) {
            if ((stop).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }

            asset::ModelMaterialBinding binding;
            binding.slot = static_cast<std::uint32_t>(result.model_slots.size());
            std::optional<std::string> key;
            if (diagnostics::Failure attempt_1_failure; ![&]() -> bool {
                if (view) {
                    std::uint32_t read_1;
                    if (!material(*view, read_1, attempt_1_failure)) {
                        return false;
                    }
                    binding.material = read_1;
                    key = result.materials.at(*binding.material).logical_key;
                    if (world_surface_requested) {
                        reference_world_materials.insert(read_1);
                    }
                } else {
                    binding.diagnostic = asset::DataDiagnostic{
                        "null_material", qcodex::localization::message("message.materials.empty_material_reference")};
                }
                return true;
            }()) {
                const auto &e = attempt_1_failure;
                if (e.code == "cancelled" || e.code == "source_changed") {
                    operation_failure = diagnostics::Failure(e);
                    return false;
                }
                binding.diagnostic = asset::DataDiagnostic{e.code, e.message};
            }
            keys.push_back(std::move(key));
            result.model_slots.push_back(std::move(binding));
            materials.update(keys.size());
        }
        operation_output = std::move(keys);
        return true;
    }
    bool MaterialReader::world_auxiliary_only(
        std::uint32_t slot, bool &operation_output, diagnostics::Failure &operation_failure) const {
        using namespace geometry;
        const auto binding = std::ranges::find(result.model_slots, slot, &asset::ModelMaterialBinding::slot);
        operation_output = false;
        if (binding == result.model_slots.end() || binding->diagnostic || !binding->material) {
            return true;
        }
        if (*binding->material >= result.materials.size()) {
            operation_failure = {"invalid_content", "World material index is out of range"};
            return false;
        }
        const auto &payload = result.materials[*binding->material].payload;
        if (payload.provider_id != "native" || payload.format != "ff25.material" || payload.version != 2) {
            operation_failure = {"invalid_content", "World material source payload format differs"};
            return false;
        }
        world_material_records::Snapshot raw;
        constexpr glz::opts options{.format = glz::CBOR,
            .error_on_unknown_keys = false,
            .skip_null_members = false,
            .error_on_missing_keys = true};
        const auto error = glz::read<options>(raw, payload.bytes);
        if (error || error.count != payload.bytes.size()) {
            operation_failure = {"invalid_content", "Invalid world material snapshot"};
            return false;
        }
        const auto &family = raw.techset;
        if (family != "3771eb57070703da" && family != "2a843df1c3fec9ff") {
            return true;
        }
        if (!raw.dependency || !raw.techset_snapshot) {
            return true;
        }
        const auto &dependency = *raw.dependency;
        const auto &snapshot = *raw.techset_snapshot;
        if (dependency.kind != 13 || dependency.key != family || snapshot.key != *family ||
            snapshot.techniques.size() != 1) {
            return true;
        }
        const ByteSpan h = snapshot.header.bytes, d = dependency.bytes.bytes;
        const auto source = material_techsets.find(*binding->material);
        if (source == material_techsets.end()) {
            return true;
        }
        const TechsetLayouts *layouts;
        if (!techset_layouts(graph, source->second, layouts, operation_failure)) {
            return false;
        }
        const auto *root = layouts->root_for_size(h.size());
        if (!root || d.size() != h.size()) {
            return true;
        }
        const auto technique_pointer = root->at("techniques");
        const auto &mask_field = root->fields.at("masks");
        const auto mask_count = mask_field.width / sizeof(std::uint64_t);
        if (snapshot.masks.empty() || snapshot.masks.size() != mask_count || snapshot.masks.front() != 512 ||
            !std::ranges::all_of(std::span(snapshot.masks).subspan(1), [](auto mask) {
            return mask == 0;
        })) {
            return true;
        }
        std::uint64_t key;
        if (!u64(h, root->at("registered_asset_key"), key, operation_failure)) {
            return false;
        }
        if (std::format("{:016x}", key) != *family) {
            return true;
        }
        for (std::size_t at = 0; at < h.size(); ++at) {
            if ((at < technique_pointer || at >= technique_pointer + 8) && h[at] != d[at]) {
                return true;
            }
        }
        for (std::size_t n = 0; n < mask_count; ++n) {
            std::uint64_t mask;
            if (!u64(h, mask_field.offset + n * sizeof(std::uint64_t), mask, operation_failure)) {
                return false;
            }
            if (mask != snapshot.masks[n]) {
                return true;
            }
        }
        if (!snapshot.techniques[0] || snapshot.techniques[0]->array_index != 0) {
            return true;
        }
        const auto &technique = *snapshot.techniques[0];
        const ByteSpan header = technique.header.bytes;
        const auto &wire = layouts->technique;
        constexpr std::array<std::uint8_t, 6> prefix = {0, 0, 0, 2, 6, 0};
        constexpr std::array<std::uint8_t, 5> suffix = {};
        if (header.size() != wire.size ||
            !std::ranges::equal(header.subspan(wire.at("auxiliary_signature_prefix"), prefix.size()), prefix) ||
            !std::ranges::equal(header.subspan(wire.at("auxiliary_signature_suffix_tail"), suffix.size()), suffix) ||
            header[wire.at("auxiliary_signature_suffix_head")] != 11 || header[wire.at("shader_stage_mode")] != 0 ||
            header[wire.at("color_attachment_count")] != 1 || header[wire.count_at("array_08")] != 1 ||
            header[wire.count_at("array_80")] != 8) {
            return true;
        }
        const auto &shaders = technique.shaders;
        if (shaders.size() != 5 || shaders[2] || shaders[3] || shaders[4]) {
            return true;
        }
        const auto shader = [&](std::size_t index, std::string_view stage, std::string_view key) {
            const auto &value = shaders[index];
            return !key.empty() && value && value->stage == stage && value->key == key;
        };
        // 该片段只打包水面法线和 UV，供独立水面阶段读取。MP 和 SP 的原始
        // TechSet 还使用一种顶点变体，常量和顶点绑定指令随变体变化。
        const bool water_body_vertex =
            shader(0, "vs", "4414a2b9ef3f90d7");
        if ((!water_body_vertex &&
                !shader(0, "vs", "")) ||
            !shader(1, "ps", "0eae0dbb80f18467")) {
            return true;
        }
        constexpr std::array<std::uint8_t, 64> binders = {2,
            1,
            0,
            0,
            209,
            0,
            0,
            1,
            2,
            1,
            5,
            0,
            1,
            0,
            0,
            1,
            5,
            1,
            0,
            0,
            125,
            0,
            7,
            1,
            5,
            1,
            1,
            0,
            129,
            0,
            7,
            1,
            6,
            1,
            24,
            0,
            24,
            0,
            7,
            1,
            6,
            1,
            25,
            0,
            25,
            0,
            7,
            1,
            6,
            1,
            26,
            0,
            26,
            0,
            7,
            1,
            6,
            1,
            48,
            0,
            48,
            0,
            7,
            1};
        auto water_body_mp_binders = binders;
        water_body_mp_binders[10] = 6;
        // 同一组 MP 着色器在原始表中也使用这组重编号的绑定索引。
        auto water_body_mp_reindexed_binders = water_body_mp_binders;
        water_body_mp_reindexed_binders[20] = 124;
        water_body_mp_reindexed_binders[28] = 128;
        auto water_body_sp_binders = water_body_mp_binders;
        water_body_sp_binders[20] = 126;
        water_body_sp_binders[28] = 130;
        constexpr std::array<std::uint8_t, 8> argument = {26, 1, 22, 0, 0, 0, 0, 0};
        if (technique.arrays.size() != 3) {
            return true;
        }
        bool a = false, b = false, c = false;
        for (const auto &item : technique.arrays) {
            const ByteSpan contents = item.bytes.bytes;
            if (!a && item.offset == wire.at("array_08") && item.stride == layouts->technique_arrays[0].size &&
                item.count == 1 && contents.size() == item.stride) {
                a = true;
            }
            if (!b && item.offset == wire.at("array_60") && item.stride == layouts->technique_arrays[1].size &&
                item.count == 1 && std::ranges::equal(contents, argument)) {
                b = true;
            }
            if (!c && item.offset == wire.at("array_80") && item.stride == layouts->technique_arrays[2].size &&
                item.count == 8) {
                c = water_body_vertex ? std::ranges::equal(contents, water_body_mp_binders) ||
                        std::ranges::equal(contents, water_body_mp_reindexed_binders) ||
                        std::ranges::equal(contents, water_body_sp_binders)
                                      : std::ranges::equal(contents, binders);
            }
        }
        if (!a || !b || !c || !raw.gpu_layout) {
            return true;
        }
        const auto &gpu = raw.gpu;
        const auto &layout = *raw.gpu_layout;
        if (gpu.texture_binding_count != 0 || gpu.constant_binding_count != 0 || gpu.layer_texture_binding_count != 0 ||
            gpu.layer_constant_binding_count != 0 || gpu.image_count != 0 || gpu.constant_value_count != 0 ||
            !raw.slots.empty() || !raw.texture_bindings.empty() || !raw.constant_bindings.empty() ||
            !raw.constant_values.empty()) {
            return true;
        }
        operation_output = gpu.byte_count_or_runtime_index == 40 && layout.total_bytes == 40 &&
            layout.first_layer_offset == 40 && layout.prefix_constants_offset == 40 &&
            layout.prefix_textures_offset == 40 && layout.layer_stride == 0 && layout.layer_count == gpu.layer_count &&
            layout.matches_header && layout.binding_offsets.empty();
        return true;
    }
} // namespace qcodex::asset_readers::ff25::native
