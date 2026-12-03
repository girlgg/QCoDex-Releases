#include <qcodex/serialization/binary.hpp>
#include <qcodex/localization/message.hpp>
#include "materials.hpp"
#include "geometry.hpp"
#include "world_deformation.hpp"
#include "material_packet.hpp"
#include "read_progress.hpp"
#include <format>
namespace qcodex::asset_readers::ff25::native {
    namespace world_material_records {
        struct Dependency {
            std::uint32_t kind = 0;
            std::optional<std::string> key;
            serialization::Binary bytes;
        };
        struct Shader {
            std::string stage, stream_state;
            std::optional<std::string> dxbc_sha256;
            std::uint32_t bytecode_size = 0;
            std::optional<std::uint32_t> dxbc_size;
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
                return v && v->stage == "ps" && v->dxbc_sha256 == ps;
            }) &&
                std::ranges::any_of(pass->shaders, [&](const auto &v) {
                return v && v->stage == "vs" && v->dxbc_sha256 == vs;
            });
        };
        // 此处只选真实帧 producer；字段、技术请求与全部图像仍由独立 programme 再资格。
        eligible = exact(4u,
                       "f835d7e8cd6fb47fbb7f50a717addc71a681ea6b087092f2ae87da11c965ef88",
                       "df88fc2399c03ab14751ce2ed89c0aa8485a6f2bba19c69855eee4bb11e12940") &&
            exact(0u,
                "b001c2c48ca3892f9a1eac7513c0efb3e6306de34f90d1801f9f5164f296e046",
                "309e7dc18d599d7cd3352950793b999f19057946b999a6a183aec6d3b3ae7f86");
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
        // 紧凑 TechSet 的四段 technique mask 后紧跟 +0x38 指针。
        // 扩展表有五段，指针落在 +0x40。其余字节必须与绑定来源一致。
        if ((h.size() != 0x48 && h.size() != 0x50) || d.size() != h.size()) {
            return true;
        }
        const auto technique_pointer = h.size() - 16;
        const auto mask_count = (technique_pointer - 0x18) / sizeof(std::uint64_t);
        if (snapshot.masks.size() != mask_count || snapshot.masks.front() != 512 ||
            !std::ranges::all_of(std::span(snapshot.masks).subspan(1), [](auto mask) {
            return mask == 0;
        })) {
            return true;
        }
        std::uint64_t key;
        if (!u64(h, 0, key, operation_failure)) {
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
            if (!u64(h, 0x18 + n * 8, mask, operation_failure)) {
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
        constexpr std::array<std::uint8_t, 16> tail = {0, 0, 0, 2, 6, 0, 8, 1, 1, 11, 0, 0, 0, 0, 0, 0};
        if (header.size() != 0xa8 || !std::ranges::equal(header.subspan(0x98), tail)) {
            return true;
        }
        const auto &shaders = technique.shaders;
        if (shaders.size() != 5 || shaders[2] || shaders[3] || shaders[4]) {
            return true;
        }
        const auto shader = [&](std::size_t index, const char *stage, const char *hash, std::uint32_t size) {
            const auto &value = shaders[index];
            return value && value->stage == stage && value->stream_state == "local" && value->dxbc_sha256 == hash &&
                value->bytecode_size == size && value->dxbc_size == size;
        };
        // 该片段只打包水面法线和 UV，供独立水面阶段读取。MP 和 SP 的原始
        // TechSet 还使用一种顶点变体，常量和顶点绑定指令随变体变化。
        const bool water_body_vertex =
            shader(0, "vs", "f60dcf62a1689f3bb31dae39dc6c00b9ceeced3e233013262c901556522765d3", 4864);
        if ((!water_body_vertex &&
                !shader(0, "vs", "4234bede7506f5ada84e584bc904cfa397df7a2bd1afc42c13edb538432b1540", 4708)) ||
            !shader(1, "ps", "3c44e69e48d00b6db6f06c924d90bbd7092caff734018e28698c56d32d368aee", 2444)) {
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
            if (!a && item.offset == 8 && item.stride == 16 && item.count == 1 && contents.size() == 16) {
                a = true;
            }
            if (!b && item.offset == 96 && item.stride == 8 && item.count == 1 &&
                std::ranges::equal(contents, argument)) {
                b = true;
            }
            if (!c && item.offset == 128 && item.stride == 8 && item.count == 8) {
                c = water_body_vertex ? std::ranges::equal(contents, water_body_mp_binders) ||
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
