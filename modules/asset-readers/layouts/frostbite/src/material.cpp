#include "ebx.hpp"
#include "depot.hpp"

#include <qcodex/crypto/sha256.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <algorithm>
#include <bit>
#include <cmath>
#include <format>
#include <set>

namespace qcodex::asset_readers::frostbite {
    bool DepotView::parse(View bytes, std::string_view resmeta, diagnostics::Failure &failure) {
        Bytes meta;
        if (!decode_resmeta(resmeta, meta, failure)) {
            return false;
        }
        if (meta.size() != 16 || little<std::uint32_t>(meta, 8) != 0x01190003) {
            return unavailable_content(failure, "Frostbite ShaderBlockDepot ResMeta revision is unsupported");
        }
        const auto size = little<std::uint32_t>(meta, 0);
        const auto relocation_size = little<std::uint32_t>(meta, 4);
        if (size < 16 || std::uint64_t{size} + relocation_size != bytes.size() || relocation_size % 4) {
            return invalid_content(failure, "ShaderBlockDepot body or relocation extent differs from ResMeta");
        }
        const auto table_at = little<std::uint64_t>(bytes, 0);
        const auto table_size = std::uint64_t{little<std::uint32_t>(meta, 12)} * 16;
        if (!contains(bytes.first(size), table_at, table_size)) {
            return invalid_content(failure, "ShaderBlockDepot key table exceeds the body");
        }
        body = bytes.first(size);
        table = body.subspan(table_at, table_size);
        relocations = bytes.subspan(size, relocation_size);
        return true;
    }

    bool DepotView::entry(std::size_t ordinal, DepotEntry &output, diagnostics::Failure &failure) const {
        if (ordinal >= count()) {
            return invalid_content(failure, "ShaderBlockDepot entry is outside the original key table");
        }
        const auto at = ordinal * 16;
        const auto descriptor = little<std::uint64_t>(table, at + 8);
        if (!contains(body, descriptor, 24)) {
            return invalid_content(failure, "ShaderBlockDepot descriptor exceeds the body");
        }
        const auto payload = little<std::uint64_t>(body, descriptor);
        const auto length = little<std::uint64_t>(body, descriptor + 16);
        if (length < 4 || !contains(body, payload, length)) {
            return invalid_content(failure, "ShaderBlockDepot parameter payload exceeds the body");
        }
        output = {
            little<std::uint64_t>(table, at), static_cast<std::size_t>(descriptor), body.subspan(payload, length)};
        return true;
    }

    bool depot_parameters(View bytes, std::vector<DepotParameter> &output, diagnostics::Failure &failure) {
        constexpr std::pair<std::uint32_t, unsigned> widths[]{{0x14a0b1c1, 4},
            {0x25f81af1, 12},
            {0x34791132, 4},
            {0x390bb649, 4},
            {0x39ab6941, 8},
            {0x48ecee3e, 4},
            {0x56403cba, 4},
            {0x56b8d054, 4},
            {0x65163e5c, 4},
            {0x68b06dfb, 4},
            {0x6f07e870, 4},
            {0x80f40524, 4},
            {0x8182bee2, 4},
            {0xa08d014b, 4},
            {0xa1c34f4a, 4},
            {0xbb4b3d1c, 4},
            {0xdef2e1a5, 16},
            {0xf682b971, 4}};
        if (bytes.size() < 4) {
            return invalid_content(failure, "ShaderBlockDepot parameter payload has no record count");
        }
        const auto count = little<std::uint32_t>(bytes, 0);
        if (count > (bytes.size() - 4) / 17) {
            return invalid_content(failure, "ShaderBlockDepot parameter count exceeds its payload");
        }
        std::vector<DepotParameter> result;
        result.reserve(count);
        std::size_t at = 4;
        for (std::size_t n = 0; n < count; ++n) {
            if (!contains(bytes, at, 17)) {
                return invalid_content(failure, "ShaderBlockDepot parameter header is truncated");
            }
            DepotParameter parameter;
            parameter.header = bytes.subspan(at, 16);
            const auto flags = little<std::uint16_t>(parameter.header, 12);
            at += 16;
            std::uint64_t size;
            if (parameter.type() == depot_texture_parameter) {
                const auto present = bytes[at];
                if (present > 1 || flags != 1) {
                    return invalid_content(failure, "ShaderBlockDepot Texture reference flags are inconsistent");
                }
                parameter.control = bytes.subspan(at, 1);
                ++at;
                size = present * 32u;
            } else {
                const auto width =
                    std::ranges::find(widths, parameter.type(), &std::pair<std::uint32_t, unsigned>::first);
                if (width == std::end(widths)) {
                    return unavailable_content(failure, "ShaderBlockDepot parameter type has no verified layout");
                }
                if (!contains(bytes, at, 4)) {
                    return invalid_content(failure, "ShaderBlockDepot parameter has no element count");
                }
                const auto elements = little<std::uint32_t>(bytes, at);
                if ((flags & 0x7fffu) != elements) {
                    return invalid_content(failure, "ShaderBlockDepot parameter flags differ from its element count");
                }
                parameter.control = bytes.subspan(at, 4);
                at += 4;
                size = elements ? (std::uint64_t{elements} - 1) * 16 + width->second : 0;
            }
            if (!contains(bytes, at, size)) {
                return invalid_content(failure, "ShaderBlockDepot parameter value exceeds its payload");
            }
            parameter.value = bytes.subspan(at, size);
            result.push_back(parameter);
            at += size;
        }
        if (at != bytes.size()) {
            return invalid_content(failure, "ShaderBlockDepot parameters leave undeclared trailing bytes");
        }
        output = std::move(result);
        return true;
    }

    namespace {
        // 来源证据见 docs/preview-documents.md。两个原始目录键落在同一参数块，
        // 其 TextureRef、作者 _BaseColor 和完整 FileGUID / InstanceGUID 已在同一槽交叉核对。
        constexpr std::uint64_t surface_key = 0x88096545ca02e215;
        constexpr std::uint64_t alternate_surface_key = 0x6a78ba33fe353e5e;
        constexpr std::string_view parameter_digest =
            "8773fabd32348c88d4b0beb393546384d3dc62843f198ac658c02a3c2dda7f21";
        constexpr std::array<std::uint8_t, 16> base_color_header{
            0x02, 0x6b, 0x03, 0xba, 0x9b, 0xec, 0x30, 0xcd, 0x3d, 0xd5, 0x84, 0xcc, 0x01, 0x00, 0xbb, 0x54};
        constexpr std::string_view lens_algorithm = "builtin.iridescent_lens_color";
        constexpr std::string_view masked_hair_algorithm = "builtin.masked_hair_card_color";
        constexpr std::string_view eye_algorithm = "builtin.eye_surface_color";
        constexpr std::string_view teeth_algorithm = "builtin.teeth_surface";
        constexpr std::string_view face_skin_algorithm = "builtin.face_skin_surface";
        constexpr std::string_view meniscus_algorithm = "builtin.eye_meniscus_reflection";
        constexpr std::string_view visor_algorithm = "builtin.visor_transmission";
        constexpr std::string_view angular_coat_algorithm = "builtin.angular_coat_surface";
        constexpr std::string_view optic_algorithm = "builtin.optic_transmission";
        constexpr std::string_view glass_algorithm = "builtin.palette_glass_transmission";
        constexpr std::string_view mask_glass_algorithm = "builtin.glass_mask_transmission";
        constexpr std::string_view window_algorithm = "builtin.window_mask_transmission";
        constexpr std::string_view vertex_emission_algorithm = "builtin.premultiplied_vertex_color";
        constexpr std::string_view textured_emission_algorithm = "builtin.textured_emission_coverage";
        constexpr std::string_view layered_transparent_algorithm = "builtin.layered_transparent_color";
        constexpr std::string_view inactive_surface_algorithm = "builtin.inactive_surface";
        constexpr std::string_view foliage_algorithm = "builtin.foliage_card_color";
        constexpr std::string_view foliage_surface_algorithm = "builtin.foliage_card_surface";
        constexpr std::string_view decal_algorithm = "builtin.surface_decal_color";
        constexpr std::string_view decal_surface_algorithm = "builtin.mesh_decal_surface";
        constexpr std::string_view receiver_normal_decal_algorithm = "builtin.receiver_normal_decal";
        constexpr std::string_view receiver_color_decal_algorithm = "builtin.receiver_color_decal";
        constexpr std::string_view cable_surface_algorithm = "builtin.cable_surface";
        constexpr std::string_view console_display_algorithm = "builtin.console_display_surface";
        constexpr std::string_view packed_normal_surface_algorithm = "builtin.packed_normal_smoothness_surface";
        constexpr std::string_view bark_detail_surface_algorithm = "builtin.bark_detail_surface";
        constexpr std::string_view layered_tiling_surface_algorithm = "builtin.layered_tiling_surface";
        constexpr std::string_view layered_mapped_surface_algorithm = "builtin.layered_mapped_surface";
        constexpr std::string_view face_masked_surface_algorithm = "builtin.face_masked_surface";
        constexpr std::string_view packed_tiled_surface_algorithm = "builtin.packed_tiled_surface";
        constexpr std::string_view palette_array_algorithm = "builtin.palette_array_color";
        constexpr std::string_view layered_tint_algorithm = "builtin.layered_tint_color";
        constexpr std::string_view vehicle_coat_algorithm = "builtin.vehicle_coat_color";
        constexpr std::string_view vehicle_coat_surface_algorithm = "builtin.vehicle_coat_surface";
        constexpr std::string_view vehicle_weathered_surface_algorithm = "builtin.vehicle_weathered_surface";
        constexpr std::string_view regional_detail_surface_algorithm = "builtin.regional_detail_surface";
        constexpr std::string_view character_normals_algorithm = "builtin.character_layered_normals";
        constexpr std::string_view character_region_surface_algorithm = "builtin.character_region_surface";
        constexpr std::string_view character_nonregional_surface_algorithm = "builtin.character_nonregional_surface";
        constexpr std::string_view character_tinted_surface_algorithm = "builtin.character_tinted_surface";
        constexpr std::string_view character_detail_surface_algorithm = "builtin.character_detail_surface";
        constexpr std::string_view woven_surface_algorithm = "builtin.woven_vertex_surface";
        constexpr std::string_view primary_surface_algorithm = "builtin.vehicle_primary_surface";
        constexpr std::uint64_t global_color_collection = 0x5bc5eca6194a232c;

        bool base_color_ids(std::span<const DepotParameter> fields, View &ids, diagnostics::Failure &failure) {
            for (const auto &field : fields) {
                if (!std::ranges::equal(field.header, base_color_header) || field.value.empty()) {
                    continue;
                }
                if (!ids.empty()) {
                    return invalid_content(failure, "Frostbite material repeats its verified base-color source");
                }
                ids = field.value;
            }
            return !ids.empty() ||
                unavailable_content(failure, "Frostbite material has no verified authored base-color parameter");
        }

        bool base_color_ids(View parameters, View &ids, diagnostics::Failure &failure) {
            std::vector<DepotParameter> fields;
            return depot_parameters(parameters, fields, failure) && base_color_ids(fields, ids, failure);
        }

        bool box_base_color(
            const DepotView &view, DepotEntry &output, View &ids, diagnostics::Failure &failure, std::stop_token stop) {
            std::optional<DepotEntry> selected, alternate;
            for (std::size_t n = 0; n < view.count(); ++n) {
                const auto key = little<std::uint64_t>(view.table, n * 16);
                if (key == surface_key || key == alternate_surface_key) {
                    auto &match = key == surface_key ? selected : alternate;
                    DepotEntry entry;
                    if (!view.entry(n, entry, failure)) {
                        return false;
                    }
                    if (match && match->descriptor_offset != entry.descriptor_offset) {
                        failure = {"ambiguous_dependency", "Frostbite material key has multiple descriptors"};
                        return false;
                    }
                    match = entry;
                }
            }
            if (!selected || !alternate || selected->descriptor_offset != alternate->descriptor_offset) {
                return unavailable_content(failure, "Frostbite material has no verified authored base-color selection");
            }
            const auto parameters = selected->parameters;
            std::string digest;
            if (!crypto::sha256(std::as_bytes(parameters), digest, failure, stop)) {
                return false;
            }
            if (digest != parameter_digest) {
                return unavailable_content(
                    failure, "Frostbite material parameter source differs from the verified layout");
            }
            if (!base_color_ids(parameters, ids, failure)) {
                return false;
            }
            output = *selected;
            return true;
        }

        /** @brief 未指定行号时，只选择唯一具备已核验底色输入的原始声明。 */
        bool compiled_base_color(const Body &depot,
            const DepotView &view,
            DepotEntry &entry,
            View &ids,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            if (depot.ref.native_key == "0x73d8037a42072537" || depot.ref.native_key == "0x404c8940f6bebf67") {
                return box_base_color(view, entry, ids, failure, stop);
            }
            std::set<std::size_t> descriptors;
            for (std::size_t n = 0; n < view.count(); ++n) {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                DepotEntry candidate;
                if (!view.entry(n, candidate, failure)) {
                    return false;
                }
                if (!descriptors.insert(candidate.descriptor_offset).second) {
                    continue;
                }
                View authored_image;
                diagnostics::Failure issue;
                if (!base_color_ids(candidate.parameters, authored_image, issue)) {
                    continue;
                }
                if (!ids.empty()) {
                    return unavailable_content(
                        failure, "Frostbite depot has multiple previewable material entries. Select its original row.");
                }
                entry = candidate;
                ids = authored_image;
            }
            return !ids.empty() ||
                unavailable_content(failure, "Frostbite depot declares no verified authored base-color entry");
        }

        asset::MaterialData color_material(
            std::uint64_t key, std::string name, std::string_view algorithm, std::string_view limitation) {
            asset::MaterialData data;
            data.logical_key = resource_key(key);
            data.name = std::move(name);
            data.payload = {"native", "frostbite.compiled-material", 1, {}};
            material::InstanceDesc instance;
            instance.algorithm = algorithm;
            instance.label = *data.name;
            asset::MaterialResolution resolution;
            resolution.instance = std::move(instance);
            resolution.source_preparation = asset::MaterialSourcePreparation::ready;
            resolution.support = {true, material::SupportLevel::complete, {}};
            if (!limitation.empty()) {
                resolution.support.level = material::SupportLevel::partial_previewable;
                resolution.support.issues.push_back({material::IssueSeverity::warning,
                    "algorithm",
                    "unsupported_native_program",
                    "surface",
                    std::string(limitation)});
            }
            data.adaptation = asset::MaterialAdaptation{0, {std::move(resolution)}};
            return data;
        }

        asset::MaterialData color_texture_material(
            std::uint64_t key, std::uint32_t image, std::string name, std::string_view limitation) {
            auto data = color_material(key, std::move(name), base_color_algorithm, limitation);
            data.base_color = image;
            data.texture_slots.push_back({0, image});
            data.adaptation->candidates.front().instance->textures.emplace("color", material::TextureRef{image});
            return data;
        }

        asset::MaterialData base_color_material(std::uint64_t key, std::uint32_t image, bool vista = false) {
            return color_texture_material(key,
                image,
                vista ? "Frostbite Vista base color" : "Frostbite authored base color",
                vista
                    ? "The original Vista color texture is viewable. The native normal and layer blending are unresolved."
                    : "The authored base-color texture is viewable. The native surface program has no local implementation.");
        }

        /** @brief 原始不透明镜片置换的两个纹理引用及 cb1 的首个标量。 */
        struct LensInputs {
            View mask, iridescence;
            float attenuation;
        };

        std::optional<LensInputs> lens_inputs(std::span<const DepotParameter> fields) {
            constexpr std::string_view headers[]{"24f11444531c69bf3dd584cc01000051",
                "f31c1b9e355614f13dd584cc0100eb16",
                "9de40da9d4cd8da04a4fc3a101805b1a",
                "ab4ed6446f4070a74a4fc3a1018093f3",
                "ce0e2efc50f0c0dcc1b1a014018072d3"};
            if (fields.size() != std::size(headers) || fields[0].value.size() != 32 || fields[1].value.size() != 32 ||
                fields[4].value.size() != 4) {
                return {};
            }
            for (std::size_t n = 0; n < fields.size(); ++n) {
                if (hex_bytes(fields[n].header) != headers[n]) {
                    return {};
                }
            }
            const auto attenuation = std::bit_cast<float>(little<std::uint32_t>(fields[4].value, 0));
            if (!std::isfinite(attenuation)) {
                return {};
            }
            return LensInputs{fields[0].value, fields[1].value, attenuation};
        }

        struct NativeResource {
            std::string_view type, name, sha256;
        };

        struct NativePermutation {
            std::uint64_t key;
            std::string_view sha256;
            std::span<const NativeResource> private_sources = {};
            std::optional<bool> two_sided = {};
        };

        bool verified_resource(ContentRead &read,
            const asset::AssetRef &owner,
            const NativeResource &source,
            diagnostics::Failure &failure) {
            const ShaderResource *verified;
            if (!read.shader_resource(owner, source.type, source.name, verified, failure)) {
                return false;
            }
            return verified->sha256 == source.sha256 ||
                unavailable_content(failure,
                    std::format(
                        "Frostbite material program or binding differs from its verified source: {}", source.name));
        }

        /** @brief 每条原始技术分支都须匹配同一个已移植的局部算法，并核验实际绑定与着色代码。
         *  @param[out] matches_candidate 可选。无候选终端时返回成功且写入 false，未核验的混合终端仍失败。
         *  @param[out] verified_terminals 可选。仅在全部终端及其依赖通过核验后写入原始终端键。
         */
        bool verified_program(ContentRead &read,
            const asset::AssetRef &owner,
            std::uint64_t key,
            std::uint64_t technique,
            std::span<const NativePermutation> expected,
            std::span<const NativeResource> sources,
            diagnostics::Failure &failure,
            std::uint64_t required_collection = 0,
            std::optional<bool> *two_sided = nullptr,
            bool *matches_candidate = nullptr,
            std::set<std::uint64_t> *verified_terminals = nullptr,
            std::span<const ShaderMirrorPair> mirror_pairs = {}) {
            asset::AssetRef state_owner;
            std::set<std::uint64_t> keys;
            if (!read.material_permutations(
                    owner, key, technique, keys, state_owner, failure, required_collection, mirror_pairs)) {
                return false;
            }
            if (matches_candidate) {
                *matches_candidate = std::ranges::any_of(keys, [&](auto terminal) {
                    return std::ranges::contains(expected, terminal, &NativePermutation::key);
                });
                if (!*matches_candidate) {
                    return true;
                }
            }
            auto raster_sidedness = two_sided ? *two_sided : std::nullopt;
            for (const auto terminal : keys) {
                const auto found = std::ranges::find(expected, terminal, &NativePermutation::key);
                if (found == expected.end()) {
                    return unavailable_content(failure, "Frostbite material has an unverified original program branch");
                }
                if (two_sided) {
                    if (!found->two_sided || (raster_sidedness && raster_sidedness != found->two_sided)) {
                        return unavailable_content(
                            failure, "Frostbite material has differing native face culling branches");
                    }
                    raster_sidedness = found->two_sided;
                }
                const auto name = std::format("expressionshader/permutation{}", terminal);
                if (!verified_resource(
                        read, state_owner, {"native:frostbite:res:d489facb", name, found->sha256}, failure) ||
                    !std::ranges::all_of(found->private_sources, [&](const auto &source) {
                    return verified_resource(read, state_owner, source, failure);
                })) {
                    return false;
                }
            }
            for (const auto &source : sources) {
                if (!verified_resource(read, state_owner, source, failure)) {
                    return false;
                }
            }
            if (two_sided) {
                *two_sided = raster_sidedness;
            }
            if (verified_terminals) {
                *verified_terminals = std::move(keys);
            }
            return true;
        }

        /** @brief 核对两个原始透明通道。禁用时像素输出零，渲染状态使用预乘 Alpha 且只读深度。 */
        bool inactive_light_permutations(
            ContentRead &read, const asset::AssetRef &owner, std::uint64_t key, diagnostics::Failure &failure) {
            static constexpr NativeResource transparent_state[]{
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/5403053726734139205",
                    "8020124c7bd6d3c69c4e06990ce3220179ddf82f9fb02c11a707629186d35a67"},
            };
            static constexpr NativeResource foreground_state[]{
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/5710554054518070273",
                    "713af9a26d58b7600baf59ea872467bcbff5437c19e70e4b56a533ee78813977"},
            };
            constexpr NativePermutation transparent[]{
                {0x8609cce3d5d801ac,
                    "f13ce8bbfbd59c63cb74ad7d40a6e9247f06944c912cd2015bf795d20feede25",
                    transparent_state},
            };
            constexpr NativePermutation foreground[]{
                {0x1d755a6051bf62ff,
                    "81fb94e770fc65092432f68050c03648e375a118401a5c37a7be68ddcbc3f2e3",
                    foreground_state},
            };
            constexpr NativeResource inputs[]{
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/1753574708059886856",
                    "87e38d3dce5bc699049b811b3b559a89d7228d8f9c296996743e4e076b3b6c18"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/0544de00-842a-8c93-70c0-15cc9ddb1fda",
                    "208583f4148741551956ae7f2aaf9af67e4b6fcfce45ab6c27d2a260213158e0"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/95e158a5-fc5f-3de6-5556-1583f76a3cff",
                    "f6e89bbc64d7aac497d91b779a0eee6759bf1144e055cb9f85a2f15ac33eaa88"},
            };
            return verified_program(read, owner, key, 0x0e0f76171ce3ac90, transparent, inputs, failure) &&
                verified_program(read, owner, key, 0x7ecb5fed252a067a, foreground, {}, failure);
        }

        /** @brief 1b068fb9 的两个透明技术使用相同的 t32、逐面选择值和预乘混合。 */
        bool textured_emission_permutations(ContentRead &read,
            const asset::AssetRef &owner,
            std::uint64_t key,
            diagnostics::Failure &failure,
            bool *selected = nullptr) {
            static constexpr NativeResource transparent_sources[]{
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/5813361142596607551",
                    "fe51ae4579aa139d93877269b9d4602fe08d0cb9f34f5479baef3bbdee8beebe"},
            };
            static constexpr NativeResource foreground_sources[]{
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/15485291537479619809",
                    "d9550c8a776fbde296cf3ded669df5fc94e49f7c2b7fa4666ee2d2c876e841a4"},
            };
            constexpr NativePermutation transparent[]{
                {0x766b9ec2c8780e35,
                    "9fe7b61e188b317d30041b030ae50f77c4d14043f629fe68e6a957f2776224d3",
                    transparent_sources},
            };
            constexpr NativePermutation foreground[]{
                {0xa094bc4fc158b97b,
                    "cc4c63f03dee29ea866d54b0c314be9cdd33bae252ce5b32972c97ddaded5fc5",
                    foreground_sources},
            };
            constexpr NativeResource inputs[]{
                {"native:frostbite:res:7d98f632",
                    "expressionshader/inputlayout/10790490811521236243",
                    "fdee64a49b6ed219de5a6b6603932b4a3456ec272e5e65ef494801cf10008da0"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/6095317873933890591",
                    "916c8e5de4fd01ba60dc602fd84a2ae9aa1034b4f08c837a073fc6b81aa1d540"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/6407776173336152795",
                    "1d1bd329066168146c1772c4b773c4c9b37a3c788af7a7b5f0a15d1d8ae213d6"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/1b068fb9-a0af-0b7e-13d8-e76eef8b546c",
                    "f0333220ea673aa9b1be71024abfb1dc3c6eb39e6eea5a1898085ed916f479e4"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/9f17bf81-774e-eed6-56c2-da430016e498",
                    "0160d1d390b4953ffeadd9f9b31fe7c3448efb9bfec39d010bdcc796701b199d"},
            };
            if (!verified_program(
                    read, owner, key, 0x0e0f76171ce3ac90, transparent, inputs, failure, 0, nullptr, selected)) {
                return false;
            }
            return (selected && !*selected) ||
                verified_program(read, owner, key, 0x7ecb5fed252a067a, foreground, {}, failure);
        }

        /** @brief 核对车辆透明程序的原生区段、只读深度和预乘混合状态。 */
        bool vehicle_palette_transparency_permutations(
            ContentRead &read, const asset::AssetRef &owner, std::uint64_t key, diagnostics::Failure &failure) {
            static constexpr NativeResource transparent_state[]{
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/11854979793665820545",
                    "09845a63c65574dd3c9620fb32fae1af13009d7637bc8d4bd1fd4a1d664bd77b"},
            };
            static constexpr NativeResource foreground_state[]{
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/10214222429944544532",
                    "2d505224d461a482fd71384e526c1e5c445376244cde39507c125b28c9b9fbd2"},
            };
            constexpr NativeResource rigid_vertex{"native:frostbite:res:0e2b02f7",
                "shaders/bytecode/c4edfbb2-5293-43df-084a-24302d6f4ebd",
                "358afb1adeb2f7a9e04b481032b22050e77ef802e616ff45d5874871229021b7"};
            constexpr NativeResource skinned_vertex{"native:frostbite:res:0e2b02f7",
                "shaders/bytecode/773f1c6d-bc47-4c45-cd97-0e41efc75f88",
                "2f4c147c14813a4a82f1afce5aaf11b6c557459c83e2cb9a9d60e57c61b5b96f"};
            static constexpr NativeResource rigid_transparent[]{transparent_state[0], rigid_vertex};
            static constexpr NativeResource skinned_transparent[]{transparent_state[0], skinned_vertex};
            // 静态部件的两个原始状态使用相同的片元程序、绑定、预乘混合与背面剔除。
            static constexpr NativeResource rigid_alternate_transparent[]{
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/3149085978627652149",
                    "55857f7712283c4ca8391cfc5db6be432cfed5924f9317fd83468e6e8ebad6f2"},
                rigid_vertex,
            };
            static constexpr NativeResource rigid_alternate_foreground[]{
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/8563421871537061652",
                    "a9a0811b48ddcb5ac6dc30e9f9224adc5f948d5b4ecad563ee388b9ddabca948"},
                rigid_vertex,
            };
            if (key == 0x2d04eb95cd04e64d || key == 0x2d04eb9642d7cd8b || key == 0x2a5d5c1001442f24 ||
                key == 0x126ca865d11b565e) {
                return textured_emission_permutations(read, owner, key, failure);
            }
            constexpr NativePermutation transparent[]{
                {0x728f626b34cd1393,
                    "2c2e6de4a3ae21710d9570c03f458aa9201d50583dabd7003bee076b5e05bae2",
                    rigid_transparent},
                {0x15535bc4a5b8060d,
                    "631b6ccb83fc5fc6181887b9477733255f07db43582dbb82ff7b0e2571480c10",
                    skinned_transparent},
                {0xcc421a96dee8b4ec,
                    "49584e502540b258ef0f94aa5d9e3770e8c5b93f8b75f7845e3a596ea97dbbc2",
                    rigid_alternate_transparent},
            };
            constexpr NativePermutation foreground[]{
                {0x135d9f4e311c2016,
                    "10ee58a0e8ea8634c2b2a107c54e1eb0883d2ebb0476e37929ba48a91f0f850e",
                    foreground_state},
                {0x71ee93738c032f7c,
                    "d9c68bf79be5f4de620954b4b038e448a76ac74a180844598b52c0912608ed81",
                    foreground_state},
                {0x6bdefffa532b61c3,
                    "529059b15c7552da75ea5b91880f69a8784068d0a2ff3d094f7214f007536192",
                    rigid_alternate_foreground},
            };
            constexpr NativeResource inputs[]{
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/6095317873933890591",
                    "916c8e5de4fd01ba60dc602fd84a2ae9aa1034b4f08c837a073fc6b81aa1d540"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/3935562205520664231",
                    "e7fd0738bef4f676998ecc318b84334d9725e47989c1864d9a591b62fdcced28"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/28631eb0-0470-d27c-ac43-41213560aa25",
                    "efadc03286c30ad27d2944b2c0e1a67af618c16e6f59b8144f9c5fa27899f3e7"},
            };
            return verified_program(read, owner, key, 0x0e0f76171ce3ac90, transparent, inputs, failure) &&
                verified_program(read, owner, key, 0x7ecb5fed252a067a, foreground, {}, failure);
        }

        /** @brief 同一像素程序与绑定可有多个原生置换，逐个核对其实际引用及顶点 UV 来源。 */
        struct NativeShaderProgram {
            std::string_view serialized_guid;
            NativeResource source;
        };

        bool verified_bound_program(ContentRead &read,
            const asset::AssetRef &owner,
            std::uint64_t key,
            std::uint64_t technique,
            std::uint64_t binding_key,
            std::span<const NativeShaderProgram> pixels,
            std::span<const NativeShaderProgram> vertices,
            std::span<const NativeResource> sources,
            diagnostics::Failure &failure,
            std::uint64_t required_collection = 0,
            std::span<const std::string_view> surface_vertices = {},
            bool *matches_surface_vertices = nullptr) {
            constexpr std::uint64_t root_signature = 7474415705776073301;
            std::set<std::uint64_t> terminals;
            asset::AssetRef state_owner;
            if (!read.material_permutations(
                    owner, key, technique, terminals, state_owner, failure, required_collection)) {
                return false;
            }
            if (matches_surface_vertices) {
                *matches_surface_vertices = !terminals.empty();
            }
            for (const auto terminal : terminals) {
                const ShaderResource *program;
                const auto name = std::format("expressionshader/permutation{}", terminal);
                if (!read.shader_resource(state_owner, "native:frostbite:res:d489facb", name, program, failure)) {
                    return false;
                }
                const View bytes = program->body.bytes;
                if (bytes.size() != 68) {
                    return unavailable_content(failure, "Frostbite material has an unverified original program layout");
                }
                const auto pixel_guid = hex_bytes(bytes.subspan(48, 16));
                const auto pixel =
                    std::ranges::find(pixels, std::string_view(pixel_guid), &NativeShaderProgram::serialized_guid);
                if (pixel == pixels.end()) {
                    return unavailable_content(failure, "Frostbite material has an unverified pixel program branch");
                }
                const auto vertex_guid = hex_bytes(bytes.subspan(32, 16));
                const auto vertex =
                    std::ranges::find(vertices, std::string_view(vertex_guid), &NativeShaderProgram::serialized_guid);
                if (vertex == vertices.end()) {
                    return unavailable_content(failure, "Frostbite material has an unverified vertex program branch");
                }
                if (matches_surface_vertices) {
                    *matches_surface_vertices &= std::ranges::contains(surface_vertices, vertex->serialized_guid);
                }
                const ShaderResource *shared;
                const auto shared_name =
                    std::format("expressionshader/permutationshareddata/{}", little<std::uint64_t>(bytes, 0));
                if (!read.shader_resource(
                        program->body.ref, "native:frostbite:res:250047b2", shared_name, shared, failure)) {
                    return false;
                }
                const View bindings = shared->body.bytes;
                if (bindings.size() < 64 || little<std::uint64_t>(bindings, 8) != root_signature ||
                    little<std::uint64_t>(bindings, 24) != binding_key) {
                    return unavailable_content(failure, "Frostbite material has an unverified program binding");
                }
                if (!verified_resource(read, state_owner, pixel->source, failure) ||
                    !verified_resource(read, state_owner, vertex->source, failure)) {
                    return false;
                }
            }
            const NativeResource signature{"native:frostbite:res:6a5be5db",
                "expressionshader/bindingsignature/7474415705776073301",
                "b088fc79799ae3957908f2fa053348755d1294ad7fcd92fd37ddd1b967824386"};
            return verified_resource(read, state_owner, signature, failure) &&
                std::ranges::all_of(sources, [&](const auto &source) {
                return verified_resource(read, state_owner, source, failure);
            });
        }

        bool lens_permutation(
            ContentRead &read, const asset::AssetRef &owner, std::uint64_t key, diagnostics::Failure &failure) {
            constexpr NativePermutation variants[]{
                {0x99205ce05333af7d, "0fab1e710420f85aec8b045bd34f1c0fdcec935376b7eb721665292d56b698dd"},
            };
            constexpr NativeResource shared[]{
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/18026859076668690858",
                    "7f25ed70ea8e54c374bfa17d26fbb0c5099aa72eff4207fdf03725e5bb52cb96"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/16131785000153561953",
                    "f2127d8c2bd2f0840eb68933d6c0cf383afb93daf736a52170a10fceaad92f42"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/f3c26776-ed31-8a62-a106-01fd09e4d4b3",
                    "d54789f3bf598361a22c95c7eece1e3a83ba2982dcb4288f06bffd1d2be34665"},
            };
            return verified_program(read, owner, key, 0x9aa440ed54361fc0, variants, shared, failure);
        }

        asset::MaterialData lens_material(
            std::uint64_t key, std::uint32_t mask, std::uint32_t iridescence, float attenuation) {
            auto data = color_material(key,
                "Frostbite iridescent lens color",
                lens_algorithm,
                "The original GBuffer lens color is viewable. Native deferred lighting, frame mip bias, sampler anisotropy and additional GBuffer targets remain unresolved.");
            data.texture_slots = {{32, mask}, {33, iridescence}};
            auto &instance = *data.adaptation->candidates.front().instance;
            instance.params.emplace("attenuation", std::vector<float>{attenuation});
            instance.textures.emplace("lens_mask", material::TextureRef{mask});
            instance.textures.emplace("iridescence", material::TextureRef{iridescence});
            return data;
        }

        /** @brief 透明毛发原始程序实际使用的贴图、两端染色和覆盖系数。 */
        struct HairInputs {
            View texture;
            std::vector<float> first_color, second_color, coverage, third_color, third_color_cutoff;
            std::vector<float> strand_shift;
        };

        View parameter_bytes(std::span<const DepotParameter> fields, std::string_view header, std::size_t size) {
            const auto item = std::ranges::find_if(fields, [header, size](const auto &field) {
                return field.value.size() == size && hex_bytes(field.header) == header;
            });
            return item == fields.end() ? View{} : item->value;
        }

        /** @brief 核对光照遮挡面是否由原始 Set0 的 b1 首字显式禁用。 */
        bool inactive_light_input(std::span<const DepotParameter> fields) {
            const auto enabled = parameter_bytes(fields, "86fb1aae27f75ae04a4fc3a101802567", 4);
            return fields.size() == 1 && !enabled.empty() && little<std::uint32_t>(enabled, 0) == 0;
        }

        /** @brief 原编译键的透明表面以 t0+4 的四个作者权重选择覆盖，权重为零时预乘输出也为零。 */
        bool inactive_vehicle_transparency_input(std::uint64_t key, std::span<const DepotParameter> fields) {
            // 卡车、MRAP 和高尔夫球车的已核验透明排列使用同一个 Set2 覆盖数组。
            if (key != 0x14514355cd2cacbd && key != 0x1451435654b34fa5 && key != 0x1451435654b2f1b7 &&
                key != 0x17a9536d6da69d5c && key != 0xb46d44fdf9dec906 && key != 0xb46d44fe81656bee &&
                key != 0x10f1bb4682849fcb && key != 0x2d04eb95cd04e64d && key != 0x2d04eb9642d7cd8b &&
                key != 0x2a5d5c1001442f24 && key != 0x126ca865d11b565e && key != 0x37c64bf7e7dcf86a &&
                key != 0x83bbe25de7130cd0 && key != 0x6d8cd9d21a0729b7) {
                return false;
            }
            const auto coverage = parameter_bytes(fields, "730814e98506c18aa5e1f2de0180070e", 16);
            return !coverage.empty() && std::ranges::all_of(coverage, [](auto value) {
                return value == 0;
            });
        }

        asset::MaterialData inactive_vehicle_transparency(std::uint64_t key) {
            return color_material(key,
                "Frostbite vehicle transparent reference state",
                inactive_surface_algorithm,
                "The authored instance weights yield transparent output. Runtime instance weight changes are unresolved.");
        }

        /** @brief 核对 Vista 表面中确实以第一组原始 UV 采样的 t35 颜色。 */
        bool vista_color_permutation(
            ContentRead &read, const asset::AssetRef &owner, std::uint64_t key, diagnostics::Failure &failure) {
            // 当前安装原始 DXIL 443566、同一 BindingSet0 和根签名；实读 Eastwood、Contaminated 与 Badlands。
            constexpr NativePermutation variants[]{
                {0x59e2f09796205ff9, "354810d6087ec98e9d17062a31d21da2341daba3f8c0577c8490970f14d4a44b"},
                {0x5df205d5a954b662, "e7332ad01717bafb93f596eb81c06dc3bd51c54b86890bdd53e10a45b974867f"},
                {0x8ca860b2535d6cae, "718d1050699019d03f9e5763bed49ae05be56ab9a023c0795d2d29f7294ce1dd"},
                {0x9c650624004fa836, "be2497a2653df045083a77fbad8eb64e0e65a14268a1bfdf850333581943b76f"},
                {0xa1b9806445ff06c1, "282e104c180a69f9342942f90cc99d519cb7ce6cc449b87b9d3a1e278efd23e2"}};
            constexpr NativeResource sources[]{{"native:frostbite:res:250047b2",
                                                   "expressionshader/permutationshareddata/13480133152389133850",
                                                   "49acdce65b94588fa75e65ac26757e2b6b6d63f1e68604c0d665babeb4d108a8"},
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/11731026171723218262",
                    "e15becbedbe6c2896fdf06acbda6135cd3960491c1b0abd17359d8a8b029d124"},
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/10263626221251442754",
                    "70eb10c557528edb01c078d8e3bfa20c5d9fd524607e840bfd25e7db77d71bcf"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/1812065815969628523",
                    "89ccbdd86486a0350240ebf2639ea736c024ee8c0ac830a31b6e44eb790acad6"},
                {"native:frostbite:res:6a5be5db",
                    "expressionshader/bindingsignature/7474415705776073301",
                    "b088fc79799ae3957908f2fa053348755d1294ad7fcd92fd37ddd1b967824386"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/6588fa5b-691b-1c7c-1a2c-4c55edcc4442",
                    "028d724719951d747e9c48d2b84741a48943750ff5b82b88a224fbdaef78942a"}};
            return verified_program(read, owner, key, 0x9aa440ed54361fc0, variants, sources, failure);
        }

        /** @brief Vista 与作者底色是各自独立的原始颜色槽，按已验证的活动程序优先。 */
        bool placement_base_color(ContentRead &read,
            const asset::AssetRef &owner,
            std::uint64_t key,
            std::span<const DepotParameter> fields,
            View &output,
            bool &vista,
            diagnostics::Failure &failure) {
            vista = false;
            const auto vista_color = parameter_bytes(fields, "9614023fd66422cd3dd584cc0100bb54", 32);
            if (!vista_color.empty() && !parameter_bytes(fields, "1b62cdd2885310aa3dd584cc010035ec", 32).empty()) {
                diagnostics::Failure issue;
                if (vista_color_permutation(read, owner, key, issue)) {
                    output = vista_color;
                    vista = true;
                    return true;
                }
                if (issue.code != "unsupported_content" && issue.code != "missing_dependency" &&
                    issue.code != "ambiguous_dependency") {
                    failure = std::move(issue);
                    return false;
                }
                if (base_color_ids(fields, output, failure)) {
                    return true;
                }
                if (failure.code == "unsupported_content") {
                    failure = std::move(issue);
                }
                return false;
            }
            return base_color_ids(fields, output, failure);
        }

        std::vector<float> parameter_floats(View bytes) {
            std::vector<float> values;
            for (std::size_t at = 0; at < bytes.size(); at += 4) {
                const auto value = std::bit_cast<float>(little<std::uint32_t>(bytes, at));
                if (!std::isfinite(value)) {
                    return {};
                }
                values.push_back(value);
            }
            return values;
        }

        /** @brief 静态堆叠表面原始 Set0 的四个活动贴图及 Set2 放置形变输入。 */
        struct LayeredTilingInputs {
            std::array<View, 4> textures;
            std::vector<float> origin, shape, detail_scale, detail_amounts, tint;
        };

        std::optional<LayeredTilingInputs> layered_tiling_inputs(std::span<const DepotParameter> fields) {
            constexpr std::pair<std::string_view, std::uint32_t> gates[]{
                {"7f569da23a4125124a4fc3a10180f1e4", 0}, // VS 从 Set2 读取放置系数
                {"1683f5f60ef7d5a54a4fc3a10180a585", 1}, // 反射层的局部遮蔽来自 t34.B
                {"aecc91a88f566592c1b1a01401809b3f", 0},
                {"b289950bdfc229f04a4fc3a101803a5f", 0},
                {"6928d72a7c9bd3a44a4fc3a101801587", 1}, // t66 第一列的长度用于第二组 UV
                {"7ecb367732c4005e4a4fc3a1018042c3", 0},
                {"7f8b3e00079bc9ad3211793401808767", 2},
                {"406ff3bc9313ed234a4fc3a10180e151", 0}, // 原始天气纹理分支关闭
                {"ef730470fcf63d484a4fc3a10180c868", 0}};
            for (const auto &[header, expected] : gates) {
                const auto value = parameter_bytes(fields, header, 4);
                if (value.empty() || little<std::uint32_t>(value, 0) != expected) {
                    return {};
                }
            }
            LayeredTilingInputs result;
            constexpr std::string_view texture_headers[]{"cacbb34996cff4da3dd584cc0100df02",
                "b5c6cf9be796f3903dd584cc01002d5d",
                "9ac1d6e03e85e2a93dd584cc010035ec",
                "026b03ba9bec30cd3dd584cc0100bb54"};
            for (std::size_t i = 0; i < result.textures.size(); ++i) {
                result.textures[i] = parameter_bytes(fields, texture_headers[i], 32);
                if (result.textures[i].empty()) {
                    return {};
                }
            }
            result.origin = parameter_floats(parameter_bytes(fields, "112da64e1a782060f11af8250180c127", 12));
            result.detail_scale = parameter_floats(parameter_bytes(fields, "7557ebe4e5f3a3134169ab390180c930", 8));
            result.tint = parameter_floats(parameter_bytes(fields, "0417b321e81cdabaf11af82501808335", 12));
            if (result.origin.empty() || result.detail_scale.empty() || result.tint.empty()) {
                return {};
            }
            constexpr std::string_view shape_fields[]{"dbc3314a1f90bd7fc1b1a0140180bc8b",
                "b8e834a501052fb5c1b1a01401802d25",
                "64312028d41dba24c1b1a01401802c7d",
                "32223362c86d4e96c1b1a0140180012e"};
            constexpr std::string_view detail_fields[]{"3cd1b3be170a8dd7c1b1a01401800df2",
                "9ead7d23033a797dc1b1a0140180884e",
                "fc1fb331359e23b1c1b1a01401806405"};
            for (const auto header : shape_fields) {
                const auto value = parameter_floats(parameter_bytes(fields, header, 4));
                if (value.empty()) {
                    return {};
                }
                result.shape.push_back(value.front());
            }
            if (result.shape.front() <= 0.0f || result.shape.back() != 0.0f) {
                return {};
            }
            for (const auto header : detail_fields) {
                const auto value = parameter_floats(parameter_bytes(fields, header, 4));
                if (value.empty()) {
                    return {};
                }
                result.detail_amounts.push_back(value.front());
            }
            return result;
        }

        bool layered_tiling_permutation(
            ContentRead &read, const asset::AssetRef &owner, std::uint64_t key, diagnostics::Failure &failure) {
            static constexpr NativeResource vertices[]{{"native:frostbite:res:0e2b02f7",
                "shaders/bytecode/03637ad0-5e13-25ea-c534-bb10566cebb2",
                "83b566b288b49efbac3e69779178dc9380a1e46625b2ea9effe81da8b23b9df1"}};
            constexpr NativePermutation terminals[]{
                {0xc5042f43a492325a, "667253b3c5e50e2414b20f0ce4c1f10e49ee680891c9c113a73604ad139630c8", vertices}};
            constexpr NativeResource sources[]{{"native:frostbite:res:250047b2",
                                                   "expressionshader/permutationshareddata/8909992128422076948",
                                                   "d8563c09f611f264ad4f95e6a8264ee2533f4d012f6386d05cf9dcab9eeb8bf8"},
                {"native:frostbite:res:6a5be5db",
                    "expressionshader/bindingsignature/7474415705776073301",
                    "b088fc79799ae3957908f2fa053348755d1294ad7fcd92fd37ddd1b967824386"},
                {"native:frostbite:res:7d98f632",
                    "expressionshader/inputlayout/10790490811521236243",
                    "fdee64a49b6ed219de5a6b6603932b4a3456ec272e5e65ef494801cf10008da0"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/18084893169607634468",
                    "7164560b7161e3c65483a006de2dbe85b8786753a22bfd2b9e2a8a7d7c94e30a"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/873635316803841787",
                    "7ad35c8a0b46540fcb5d21d3f72d8b030b13022b774a31629d2e14eed75b1471"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/15670333368432675129",
                    "e8e2c8fc656fcbe06c142f809f67525a2ce5e9992990db4bc9f56fe68810ed86"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/77e0e926-e657-86c4-a1f0-e131f9a8596e",
                    "2f3bcef7123ccc6d16b604f1d13d3b02e9116023380d7322a0a665811919de1e"}};
            return verified_program(read, owner, key, 0x9aa440ed54361fc0, terminals, sources, failure);
        }

        /** @brief PS 2c7548ca 原始 Set0 的逐面替换、局部遮罩和切线空间表面输入。 */
        struct FaceMaskedInputs {
            std::array<View, 4> textures;
            std::vector<float> base_tint, mask_tint, mask_controls;
            std::uint32_t replace_tint;
        };

        std::optional<FaceMaskedInputs> face_masked_inputs(std::span<const DepotParameter> fields) {
            const auto flag = [&](std::string_view header) -> std::optional<std::uint32_t> {
                const auto value = parameter_bytes(fields, header, 4);
                if (value.empty()) {
                    return {};
                }
                return little<std::uint32_t>(value, 0);
            };
            constexpr std::string_view inactive[]{"4cb0daa50f9531b0321179340180b748",
                "406ff3bc9313ed234a4fc3a10180e151",
                "2db90c04951494dd4a4fc3a101800519",
                "7f8b3e00079bc9ad3211793401808767",
                "9ad75ed9fddb69cd4a4fc3a10180f90a"};
            if (!std::ranges::all_of(inactive,
                    [&](auto header) {
                return flag(header) == 0u;
            }) ||
                flag("898ef6877cbfa6134a4fc3a101803dfb") != 1u || flag("824c4cb8a67410b84a4fc3a10180c024") != 1u) {
                return {};
            }
            const auto replace = flag("1ea29deb36ef8cca4a4fc3a10180077c");
            const auto step = parameter_floats(parameter_bytes(fields, "198e6e6c097dc751c1b1a01401804798", 4));
            const auto width = parameter_floats(parameter_bytes(fields, "a7eebf3a94de4155c1b1a014018054f1", 4));
            const auto gain = parameter_floats(parameter_bytes(fields, "ddfb00d25d000b88c1b1a014018090fa", 4));
            auto base_tint = parameter_floats(parameter_bytes(fields, "2a47af2feafe2a43f11af82501808a88", 12));
            auto mask_tint = parameter_floats(parameter_bytes(fields, "10c4c8e853f8959af11af8250180b0f4", 12));
            const std::array textures{parameter_bytes(fields, "cd99721e7e4a380b3dd584cc01001887", 32),
                parameter_bytes(fields, "76cbed7c2edee1b03dd584cc010005d4", 32),
                parameter_bytes(fields, "026b03ba9bec30cd3dd584cc0100bb54", 32),
                parameter_bytes(fields, "9ac1d6e03e85e2a93dd584cc010035ec", 32)};
            if (!replace || *replace > 1 || step.empty() || width.empty() || width.front() <= 0.f || gain.empty() ||
                base_tint.empty() || mask_tint.empty() || std::ranges::any_of(textures, &View::empty)) {
                return {};
            }
            return FaceMaskedInputs{textures,
                std::move(base_tint),
                std::move(mask_tint),
                {step.front(), width.front(), gain.front()},
                *replace};
        }

        /** @brief 核对访问三套局部 UV 及 t15 低字节的原始 GBuffer 终端、采样器与绑定表。 */
        bool face_masked_permutation(ContentRead &read,
            const asset::AssetRef &owner,
            std::uint64_t key,
            bool source_parts,
            bool &instance_parts,
            diagnostics::Failure &failure) {
            static constexpr NativeResource fixed_vertex[]{{"native:frostbite:res:0e2b02f7",
                "shaders/bytecode/9b1d5a4b-801d-3fd0-6e83-baddf40060cf",
                "c363c057e0cacaae8d22694bddad072dd9c3bcbe53a241921e78ad6cef6ce1e4"}};
            static constexpr NativeResource part_vertex[]{{"native:frostbite:res:0e2b02f7",
                "shaders/bytecode/1092b3eb-a9a7-f54b-39bd-7d836f72a030",
                "5295f68118c85f24ce69e03aacbea51b49c9e26e781e0aac13d37fd584370eb3"}};
            constexpr std::uint64_t part_terminal = 0xf93a234fd2fd289e;
            static constexpr NativePermutation terminals[]{
                {0x6c99a775302a63d0, "5c9dcdd0fa855cd1b1b50c380ce0a1c31796979312af472b9dd67f093ad52c65", fixed_vertex},
                {part_terminal, "d5c8fe437844fc1585628e1dbdacf0605557018dd384f4a98c9d419099d9f6f6", part_vertex},
            };
            static constexpr NativeResource sources[]{
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/11785234566506735172",
                    "3c8bf2d36a3d46f5d7368a856ce7653eb0534594a007131eacef49fdf90c2a98"},
                {"native:frostbite:res:6a5be5db",
                    "expressionshader/bindingsignature/7474415705776073301",
                    "b088fc79799ae3957908f2fa053348755d1294ad7fcd92fd37ddd1b967824386"},
                {"native:frostbite:res:7d98f632",
                    "expressionshader/inputlayout/10790490811521236243",
                    "fdee64a49b6ed219de5a6b6603932b4a3456ec272e5e65ef494801cf10008da0"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/17683417565367745255",
                    "bfe9588ef0d1d87ab209661022a2adac42e807bb0f0a726f237aed422ff1d97d"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/873635316803841787",
                    "7ad35c8a0b46540fcb5d21d3f72d8b030b13022b774a31629d2e14eed75b1471"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/3145314611154297880",
                    "9ee54338c915b4f9b8ce84649183bfc26ff8cd99c3c016b6c5e27c68d571dbe3"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/2c7548ca-7b6a-578a-7c7d-2223f2aefac2",
                    "963e53d3eff328f9e7a2e6e7f21c4cc23f72bf92a2bbbdf1280e163172bd2bbb"}};
            const auto allowed = std::span{terminals}.first(source_parts ? std::size(terminals) : 1);
            std::set<std::uint64_t> resolved;
            if (!verified_program(
                    read, owner, key, 0x9aa440ed54361fc0, allowed, sources, failure, 0, nullptr, nullptr, &resolved)) {
                return false;
            }
            instance_parts = resolved.contains(part_terminal);
            return true;
        }

        constexpr std::uint64_t packed_tiled_single_region_key = 0x0c20693b3cf58b77;
        constexpr std::uint64_t packed_tiled_regional_placement_key = 0x024ea5319fc30b71;
        constexpr std::uint64_t packed_tiled_concrete_receiver_key = 0x621f3ed4656fdbe5;
        constexpr std::uint64_t packed_tiled_wood_debris_key = 0x52544ce2b6ba0e95;
        constexpr std::uint64_t packed_tiled_roof_debris_key = 0x15c764abeea65dd9;
        constexpr std::uint64_t packed_tiled_curtain_key = 0xb058ad6ed2a1066a;

        bool packed_tiled_debris(std::uint64_t key) {
            return key == packed_tiled_wood_debris_key || key == packed_tiled_roof_debris_key;
        }

        /** @brief 核对可直接用逐顶点值传递的原始平面选择值。 */
        bool flat_material_selectors(const MeshSectionSource &section, const asset::MeshData &mesh) {
            const auto &selectors = section.vertex_material_selectors;
            return selectors.size() == mesh.positions.size() &&
                std::ranges::none_of(mesh.triangles, [&](const auto &triangle) {
                return selectors[triangle[0]] != selectors[triangle[1]] ||
                    selectors[triangle[0]] != selectors[triangle[2]];
            });
        }

        /** @brief 原生 t40 与 b504/b480/b512 的 UV 比例、混合权重、光滑度倍率。 */
        struct PackedTiledOverlay {
            View texture;
            std::vector<float> controls;
            /// @brief b1[10..17] 八个原始区域使用同一层时的非金属细节数组下标。
            std::uint32_t nonmetal_detail_layer = 0;
        };

        /** @brief 原 b336 路径使用的 b340 染色和 t32 局部贴花。 */
        struct PackedTiledColorDecal {
            View texture;
            std::vector<float> tint;
        };

        /** @brief 已核验的静态底层、按金属度选取的细节数组及所用 Set0 参数。 */
        struct PackedTiledInputs {
            std::array<View, 3> textures;
            std::vector<float> tint, tile_scale, gloss_and_normal;
            /// @brief 留空时由原法线贴图的 B 通道提供金属度。
            std::optional<float> constant_metalness;
            /// @brief 由原生面区域选择的染色 RGB 和归一化非金属细节数组层。
            std::vector<asset::Vec4> palette;
            std::optional<PackedTiledOverlay> overlay;
            std::optional<PackedTiledColorDecal> color_decal;
            /// @brief 原 Set0 的背面法线开关，双面原生排列需要核验此输入。
            std::optional<bool> flip_backface_normals;
            /// @brief 由原金属度模式 1 选择 t34.B 作为局部遮蔽值。
            bool packed_occlusion;
            /// @brief 原 b384 启用使用世界高度和 t37 蒙版的静态天气层。
            bool projected_weather;
            /// @brief c4e318d2 的原作者开关决定染色是否乘以 t34.A。
            std::optional<bool> tint_uses_packed_alpha;
        };

        /** @brief 核对灯具局部表面的原始延迟排列、输入绑定及光栅剔除。 */
        bool packed_tiled_fixture_permutations(ContentRead &read,
            const asset::AssetRef &owner,
            std::uint64_t key,
            std::optional<bool> &two_sided,
            bool &selected,
            diagnostics::Failure &failure) {
            static constexpr NativeResource vertex_sources[]{
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/4185950863051153076",
                    "b85a6d00ff08b683873676ec957f2887dfb65806cae417e8b2277195a3711ef3"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/1bce8c1e-3798-d699-3fcc-91df68f1aca4",
                    "753f2f4113d559bfc30ddc33e8ae31b6ee746fcd44da8cac1e5236b218c73510"},
            };
            static constexpr NativeResource alternate_vertices[]{
                vertex_sources[0],
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/f7515d01-dafd-ad35-1453-c865dd7fb512",
                    "76ae88328346950f41e829ce1c6cbd6ca4748293a513ad54e9ae880b455836b8"},
            };
            static constexpr NativeResource two_sided_vertices[]{
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/4410165161362074947",
                    "4aaa0d51000289d44a4d128001077d5f7e93a7a1cf6c39e410376ed2c959c600"},
                vertex_sources[1],
            };
            static constexpr NativePermutation variants[]{
                {0x8ffafa9f629ea9ec,
                    "60b58786276c98a2ff0c3827b788091700589a8387b250fc6902a1f61bc703de",
                    vertex_sources,
                    false},
                {0x2ca876c4bb34ead8,
                    "0aaad45e9f1dd79bcccc7955d8fa5186af57a8a2dc5ae7497b8e2d51c0560c46",
                    alternate_vertices,
                    false},
                {0x86b05ec117fee46b,
                    "fc1a8faefdff1853788baad10825601391d995c00b2925aaff6f01253b59245f",
                    two_sided_vertices,
                    true},
            };
            static constexpr NativeResource bindings[]{
                {"native:frostbite:res:7d98f632",
                    "expressionshader/inputlayout/10790490811521236243",
                    "fdee64a49b6ed219de5a6b6603932b4a3456ec272e5e65ef494801cf10008da0"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/9898519002816952343",
                    "f64c30d741547dc0aaf312c9cf442ca0f92465b389cfcf0b5e27304fbe2dc4ad"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/873635316803841787",
                    "7ad35c8a0b46540fcb5d21d3f72d8b030b13022b774a31629d2e14eed75b1471"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/1125303692174757447",
                    "68a8e16f4d1110d5f3bb2a74a131719c8a9a246a06e805f8b1ff03277fa44583"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/79046ad9-3698-c4ef-95fb-ad5f2fbc6e88",
                    "8d2daff70c31a87b911b8055b87638bdfeaef410d3676d436a9088490b352db5"},
            };
            return verified_program(
                read, owner, key, 0x9aa440ed54361fc0, variants, bindings, failure, 0, &two_sided, &selected);
        }

        std::optional<PackedTiledInputs> packed_tiled_inputs(
            std::span<const DepotParameter> fields, std::uint64_t key) {
            const auto flag = [&](std::string_view header) -> std::optional<std::uint32_t> {
                const auto value = parameter_bytes(fields, header, 4);
                if (value.empty()) {
                    return {};
                }
                return little<std::uint32_t>(value, 0);
            };
            const bool fabric = key == packed_tiled_curtain_key;
            const bool regional_placement = key == packed_tiled_regional_placement_key;
            // PS0838b722 以原 TEXCOORD7.x 分别索引 b1[0..7] 的染色和 b1[10..17] 的非金属细节层。
            const auto tint_mode = flag("c19d6930b22ab99b4a4fc3a10180d673");
            const auto detail_mode = flag("5eefb185488ca405321179340180f2d7");
            const auto overlay_mode = flag("2698ffa3513122654a4fc3a101804c69");
            const auto weather_mode = flag("406ff3bc9313ed234a4fc3a10180e151");
            const bool standard = !fabric && !regional_placement && key != packed_tiled_single_region_key &&
                key != packed_tiled_concrete_receiver_key && !packed_tiled_debris(key);
            const bool overlays_color = standard && overlay_mode == 1u;
            const bool projected_weather = standard && weather_mode == 1u;
            const bool region_detail = fabric || (standard && !overlays_color && detail_mode == 1u);
            const bool regional_tint = fabric || regional_placement || (standard && tint_mode == 1u);
            const auto metalness_mode = flag("7f8b3e00079bc9ad3211793401808767");
            // 0838b722 与 c4e318d2 的静态模式 1、2 共用各自 Set0 中的作者金属度字段。
            const bool standard_constant_metalness =
                standard && !overlays_color && (metalness_mode == 1u || metalness_mode == 2u);
            const auto expected_metalness_mode = packed_tiled_debris(key) || overlays_color ? 2u : 0u;
            const auto weather_seed = flag("4cb0daa50f9531b0321179340180b748");
            const auto color_decal_mode = flag("ca77437c64ac657b4a4fc3a101807cfe");
            const auto has_color_decal = projected_weather && color_decal_mode == 1u;
            // b304 控制额外色层，b320 控制区域染色。仅处理已验证的无旋转、无坡度 t40 覆层。
            constexpr std::string_view inactive[]{"6c4ef04a0ee203a54a4fc3a101808d41",
                "2db90c04951494dd4a4fc3a101800519",
                "44b7934d6b906bbb4a4fc3a1018067da",
                "0074f300749a1bfc4a4fc3a10180256b"};
            if (!std::ranges::all_of(inactive,
                    [&](auto header) {
                return flag(header) == 0u;
            }) ||
                tint_mode != (regional_tint ? 1u : 0u) || detail_mode != (region_detail || overlays_color ? 1u : 0u) ||
                overlay_mode != (overlays_color ? 1u : 0u) || (overlays_color && tint_mode != 0u) ||
                weather_mode != (projected_weather ? 1u : 0u) ||
                (projected_weather && (overlays_color || region_detail || regional_tint || metalness_mode != 0u)) ||
                color_decal_mode != (has_color_decal ? 1u : 0u) ||
                (has_color_decal && flag("1922dda33c59a7c84a4fc3a10180cfe3") != 0u) || !weather_seed ||
                (projected_weather ? *weather_seed > 1u : *weather_seed != (overlays_color ? 1u : 0u)) ||
                flag("38aae746110bc643321179340180b25b") != 4u || flag("6928d72a7c9bd3a44a4fc3a101801587") != 1u ||
                (!standard_constant_metalness && metalness_mode != expected_metalness_mode) ||
                (key == packed_tiled_single_region_key && flag("c58756868bcf95ea4a4fc3a10180aa2d") != 0u) ||
                (regional_placement && flag("c58756868bcf95ea4a4fc3a10180aa2d") != 1u) ||
                (key == packed_tiled_roof_debris_key && flag("ab31582a443bba774a4fc3a10180f8a5") != 1u)) {
                return {};
            }
            std::optional<float> constant_metalness;
            std::vector<asset::Vec4> palette;
            auto tint = parameter_floats(parameter_bytes(fields, "0dddf51df5687210f11af82501806a68", 12));
            if (tint.empty()) {
                return {};
            }
            if (regional_tint || region_detail) {
                if (flag("590bfad819fb58aa54d0b8560180ab8c") != 1u || flag("ef730470fcf63d484a4fc3a10180c868") != 0u) {
                    return {};
                }
                if (fabric) {
                    // PS90c0cd7c 的模式 0 从 b1[28].y 选择常量零。
                    constant_metalness = 0.f;
                }
                const auto tints = parameter_bytes(fields, "3fea9f0d00b05a29f11af8250880bbc2", 124);
                const auto layers = parameter_bytes(fields, "ea369d930227d891321179340880c532", 116);
                if ((regional_tint && tints.empty()) || (region_detail && layers.empty())) {
                    return {};
                }
                for (std::size_t region = 0; region < 8; ++region) {
                    const auto offset = region * 16;
                    const auto region_tint = regional_tint ? parameter_floats(tints.subspan(offset, 12)) : tint;
                    // PS1df1dca2 的 b1188 为零时，非金属使用第 0 层，金属使用第 1 层。
                    const auto layer = region_detail ? little<std::uint32_t>(layers, offset) : 0u;
                    if (layer > 7u || !std::ranges::all_of(region_tint, [](float value) {
                        return std::isfinite(value) && value >= 0.f && value <= 1.f;
                    })) {
                        return {};
                    }
                    palette.push_back({region_tint[0], region_tint[1], region_tint[2], float(layer) / 7.f});
                }
            }
            if (packed_tiled_debris(key) || overlays_color || standard_constant_metalness) {
                const auto value = parameter_floats(parameter_bytes(fields, "6e6027dae19bababc1b1a0140180b320", 4));
                if (value.empty() || !std::isfinite(value.front()) || value.front() < 0.f || value.front() > 1.f) {
                    return {};
                }
                constant_metalness = value.front();
            }
            std::optional<PackedTiledOverlay> overlay;
            if (overlays_color) {
                const auto layers = parameter_bytes(fields, "ea369d930227d891321179340880c532", 116);
                const auto texture = parameter_bytes(fields, "b466bf7d040c0e143dd584cc0100da39", 32);
                if (layers.empty() || texture.empty() || flag("74ef24bc0309e52c4a4fc3a10180786e") != 0u) {
                    return {};
                }
                const auto layer = little<std::uint32_t>(layers, 0);
                if (layer > 7u) {
                    return {};
                }
                for (std::size_t region = 1; region < 8; ++region) {
                    if (little<std::uint32_t>(layers, 16 * region) != layer) {
                        return {};
                    }
                }
                constexpr std::string_view overlay_fields[]{"a7e5bca55d2930e4c1b1a0140180c350",
                    "05a21dbbd4f2d1dec1b1a0140180e2bc",
                    "2b7264d227fd57c2c1b1a0140180e9c7"};
                std::vector<float> values;
                for (const auto header : overlay_fields) {
                    const auto value = parameter_floats(parameter_bytes(fields, header, 4));
                    if (value.empty() || !std::isfinite(value.front()) || value.front() < 0.f) {
                        return {};
                    }
                    values.push_back(value.front());
                }
                if (values[0] <= 0.f || values[1] > 1.f || values[2] > 1.f) {
                    return {};
                }
                overlay = PackedTiledOverlay{texture, std::move(values), layer};
            }
            std::optional<PackedTiledColorDecal> color_decal;
            if (has_color_decal) {
                const auto texture = parameter_bytes(fields, "9335168cb97f729c3dd584cc0100fb0b", 32);
                auto values = parameter_floats(parameter_bytes(fields, "5eb54af6e721b29bf11af8250180368a", 12));
                if (texture.empty() || values.empty()) {
                    return {};
                }
                values.push_back(1.0f);
                color_decal = PackedTiledColorDecal{texture, std::move(values)};
            }
            const auto offset = parameter_floats(parameter_bytes(fields, "b01185d85f103ff14169ab39018062d8", 8));
            auto scale = parameter_floats(parameter_bytes(fields, "7557ebe4e5f3a3134169ab390180c930", 8));
            constexpr std::string_view controls[]{"f629acdbdf638d22c1b1a01401805c19",
                "b8e9d8d5594b9323c1b1a01401805c19",
                "22054f100fe716bdc1b1a014018016e1",
                "ae51f81092449fd2c1b1a0140180c9a7"};
            std::vector<float> detail;
            for (const auto header : controls) {
                const auto value = parameter_floats(parameter_bytes(fields, header, 4));
                if (value.empty() && regional_placement && header == controls[0]) {
                    // 原 Set0 未写入 b1164，程序以 0.0001 为下限。
                    detail.push_back(0.f);
                    continue;
                }
                if (value.empty()) {
                    return {};
                }
                detail.push_back(value.front());
            }
            const std::array textures{parameter_bytes(fields, "9ac1d6e03e85e2a93dd584cc010035ec", 32),
                parameter_bytes(fields, "026b03ba9bec30cd3dd584cc0100bb54", 32),
                parameter_bytes(fields, "736eef00261a79d53dd584cc01002d26", 32)};
            if (scale.empty() || offset.empty() ||
                std::ranges::any_of(offset,
                    [](float value) {
                return value != 0.f;
            }) ||
                std::ranges::any_of(textures, &View::empty)) {
                return {};
            }
            const auto backface = flag("590bfad819fb58aa54d0b8560180ab8c");
            std::optional<bool> flip_backface_normals;
            if (backface && *backface <= 1u) {
                flip_backface_normals = *backface == 1u;
            }
            const auto tint_alpha = flag("ab31582a443bba774a4fc3a10180f8a5");
            std::optional<bool> tint_uses_packed_alpha;
            if (tint_alpha && *tint_alpha <= 1u) {
                tint_uses_packed_alpha = *tint_alpha == 1u;
            }
            return PackedTiledInputs{textures,
                std::move(tint),
                std::move(scale),
                std::move(detail),
                constant_metalness,
                std::move(palette),
                std::move(overlay),
                std::move(color_decal),
                flip_backface_normals,
                standard && metalness_mode == 1u,
                projected_weather,
                tint_uses_packed_alpha};
        }

        /** @brief 核对 PS1df1dca2 的静态局部表面与原始 t41 布局。 */
        bool packed_tiled_static_region_permutation(ContentRead &read,
            const asset::AssetRef &owner,
            std::uint64_t key,
            bool include_level_variants,
            diagnostics::Failure &failure) {
            static constexpr NativeResource standard[]{
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/1881252255216332000",
                    "1f963cde6b924cc44763fffdcb8796cc80bf6d0a9cf7cbc5ec7c01d10a26da16"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/4506868922802730573",
                    "d130e8b4eec6bb3b8b2c6bcd461fd3781742712b9e64d9a9f88d0ee7dbbb3dba"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/17191068649800743405",
                    "d8fe15650b307ceadc2308dc0f9a752ac96edb2a58492c2cf07e6f05b02b65d5"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/22fab32d-d2f2-5416-9eb1-42b684c91863",
                    "f05bea39463735dbd42b7cad7d106a27966edb90c2d81a924449054371550cf9"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/1df1dca2-19bd-159b-1370-a0c33063844d",
                    "02f1449e990bd88e56235f57400ef107b6393ac60fc74ba15fdea42f374a6a40"},
            };
            static constexpr NativeResource directional[]{
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/3522627628527236173",
                    "dace93c6205e41b20d2ead73abf99515d1eb39bbbd02cfb6badaefbc310188cf"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/1249576811094321778",
                    "ca63a1c7add144e932f2cd8785fbb6f7005827e92514b058c230595aea6508d4"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/6311157918212349282",
                    "46dd79bb4b166f6e519e1a7e52897d498d21c7ce950371bd975251ddf0d8ba12"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/40f537e3-6767-9c72-b3ae-087676f9b013",
                    "7017ee208fe317ce7bc5d1345f3554632fdd5816e8ae3c14ce78825b0f3ff6ee"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/075d3306-55b6-99cd-2fa0-589f7c064335",
                    "431b0e28317c9ab13b043d1cea45d43be674f4682981d5ceb68d0bdbda34b00d"},
            };
            static constexpr NativeResource regional_placement[]{
                standard[0],
                standard[1],
                standard[2],
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/baceddc6-8a72-6e45-4490-96add4e6076f",
                    "3b6bda7b5b38eecad3185865c5792698c05ea0add523a3c9a64fb93f5885f4e0"},
                standard[4],
            };
            static constexpr NativeResource mirrored[]{
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/15991276924924576922",
                    "4e741968e967e66a770c78cb42d0bf8ebea4a0010b7e05ed648fe0a1138c7f34"},
                standard[1],
                standard[2],
                standard[3],
                standard[4],
            };
            // 原 Mesh:MirroredTransform 只反转前面绕序，场景放置沿用对应的 Vulkan 绕序。
            static constexpr ShaderMirrorPair mirror_pairs[]{{0x934f2febc4723cb0, 0x29a0ce820852392e}};
            static constexpr NativePermutation terminals[]{
                {0x934f2febc4723cb0, "5177a770d2e52aa1c7f896f4b4957e72d51c0ef0b27a99e5c4d5cb42c61ec8ae", standard},
                {0x29a0ce820852392e, "e4fcfc1b37ab1c9f66d50f368852d39160e75d5d87dfeef4d381349b0c5106a6", mirrored},
                {0xe4d58074c76f8bce, "9696d602d7527eb3cd99d3948a27172d14ad2cddfc34a5b6df2ce0972017c59e", directional},
                {0x2d5a414929a69f3a,
                    "709703325577a2a771e18fb0d5de17edf8b8d84811907197ec408fb67e8d16e9",
                    regional_placement},
            };
            static constexpr NativeResource inputs[]{
                {"native:frostbite:res:7d98f632",
                    "expressionshader/inputlayout/10790490811521236243",
                    "fdee64a49b6ed219de5a6b6603932b4a3456ec272e5e65ef494801cf10008da0"},
                {"native:frostbite:res:6a5be5db",
                    "expressionshader/bindingsignature/7474415705776073301",
                    "b088fc79799ae3957908f2fa053348755d1294ad7fcd92fd37ddd1b967824386"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/13152620173523788502",
                    "6cf77213ede8e3b4baad099b1dd58860e37d3da8d4c7fed6c6f233cc0fffb41a"},
                {"native:frostbite:res:589bb36e",
                    "expressionshader/passbinding/8213971517",
                    "c46d777d2942ff40b8ed3a53ac3558e2967adab574f92395b719ce6f97f3fab3"},
            };
            const std::span<const NativePermutation> native_terminals{terminals};
            return verified_program(read,
                owner,
                key,
                0x9aa440ed54361fc0,
                include_level_variants ? native_terminals : native_terminals.first(2),
                inputs,
                failure,
                0,
                nullptr,
                nullptr,
                nullptr,
                mirror_pairs);
        }

        /** @brief 核对静态首区程序中始终不贡献混合权重的原 t36 遮罩。 */
        bool packed_tiled_reference_mask(ContentRead &read,
            const asset::AssetRef &owner,
            View reference,
            diagnostics::Failure &failure) {
            Body texture;
            std::string digest;
            if (!texture_source(read, owner, reference, texture, failure) ||
                !crypto::sha256(std::as_bytes(View(texture.bytes)), digest, failure, read.stop())) {
                return false;
            }
            // 原始 BC3 纹理的 t36.R 非负。在无实例覆盖的参考路径中，原程序加严格为正的下限再比较。
            return digest == "69caa34024739311061ece96db01607484f833c17d6196adccdf709649d3f6f0" ||
                unavailable_content(failure, "Frostbite static tiled projection mask differs from the verified source");
        }

        /** @brief 核对原程序与读取相同放置矩阵的 VS/PS，以及 Set0 数组和原物理资源布局。 */
        bool packed_tiled_permutation(ContentRead &read,
            const asset::AssetRef &owner,
            std::uint64_t key,
            bool part_primary_uv_verified,
            bool projected_weather,
            std::optional<bool> &two_sided,
            bool &has_tint_alpha_selector,
            diagnostics::Failure &failure) {
            if (key == packed_tiled_curtain_key) {
                static constexpr NativeResource sources[]{
                    {"native:frostbite:res:6a5be5db",
                        "expressionshader/bindingsignature/7474415705776073301",
                        "b088fc79799ae3957908f2fa053348755d1294ad7fcd92fd37ddd1b967824386"},
                    {"native:frostbite:res:7d98f632",
                        "expressionshader/inputlayout/10790490811521236243",
                        "fdee64a49b6ed219de5a6b6603932b4a3456ec272e5e65ef494801cf10008da0"},
                    {"native:frostbite:res:250047b2",
                        "expressionshader/permutationshareddata/349390476412405160",
                        "4f1abb492ea711f87b3801d6dae6296b6c65eed0848141bdfd63ff63166d33c9"},
                    {"native:frostbite:res:a19b025d",
                        "expressionshader/bindingset/16171113903612062209",
                        "9add65f45c921819c4ddb9cc7066a609fc15022ace73f90fa36c9f6503dd2114"},
                    {"native:frostbite:res:a19b025d",
                        "expressionshader/bindingset/873635316803841787",
                        "7ad35c8a0b46540fcb5d21d3f72d8b030b13022b774a31629d2e14eed75b1471"},
                    {"native:frostbite:res:a19b025d",
                        "expressionshader/bindingset/3145314611154297880",
                        "9ee54338c915b4f9b8ce84649183bfc26ff8cd99c3c016b6c5e27c68d571dbe3"},
                    {"native:frostbite:res:0e2b02f7",
                        "shaders/bytecode/49d44bd0-788a-d5ce-7586-a9fddd90381e",
                        "a960d877455bba0f34266e6b8c3513ffaf0bafbc8d583a477013ae113b19add5"},
                    {"native:frostbite:res:0e2b02f7",
                        "shaders/bytecode/90c0cd7c-e495-48cf-df16-2d64ae1e0ac9",
                        "53910e5faaeaa65db40ccc9d6b3ee1fdb81845b23f679b7e5d41da01d824e1f9"},
                };
                static constexpr NativePermutation terminals[]{
                    {0x739df39cc2d94812, "424a898261d7f8645d700f80aa7aaee41ce10fc6a2118f079569340b9b80a73a"}};
                return verified_program(read, owner, key, 0x9aa440ed54361fc0, terminals, sources, failure);
            }
            if (key == packed_tiled_single_region_key || key == packed_tiled_regional_placement_key) {
                return packed_tiled_static_region_permutation(read, owner, key, true, failure);
            }
            static constexpr NativeResource sources[]{
                {"native:frostbite:res:6a5be5db",
                    "expressionshader/bindingsignature/7474415705776073301",
                    "b088fc79799ae3957908f2fa053348755d1294ad7fcd92fd37ddd1b967824386"},
                {"native:frostbite:res:7d98f632",
                    "expressionshader/inputlayout/10790490811521236243",
                    "fdee64a49b6ed219de5a6b6603932b4a3456ec272e5e65ef494801cf10008da0"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/873635316803841787",
                    "7ad35c8a0b46540fcb5d21d3f72d8b030b13022b774a31629d2e14eed75b1471"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/3145314611154297880",
                    "9ee54338c915b4f9b8ce84649183bfc26ff8cd99c3c016b6c5e27c68d571dbe3"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/f2e69eb0-b3bf-d5f0-ecd3-b2a3e55c0a38",
                    "c1ac591e7f9a2e04e8578b2609265b09559717c962dc902d96bb71e89a02ac78"}};
            static constexpr NativeResource standard[]{
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/6535056110236248164",
                    "c1fdf9d92ff4d15c84b0df17a6fb57bc011aff2ad60a353d5007f0389d96bdfb"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/16066739610448982045",
                    "b1387bc99c899467fc39537f9dbdb358033c98439ff498bdd69da3b128ea3c1a"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/0838b722-67fe-f4f5-b690-323baf3d95c6",
                    "20caedbbe80c2493fd469d43d444c452faa119b4479ae3db38cf5fe9376f6f1f"}};
            static constexpr NativeResource part_vertex[]{standard[0],
                standard[1],
                standard[2],
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/49d44bd0-788a-d5ce-7586-a9fddd90381e",
                    "a960d877455bba0f34266e6b8c3513ffaf0bafbc8d583a477013ae113b19add5"}};
            // 定义相同的 VS/PS、绑定和深度状态。共享记录字节 111 中的 CullMode 从后面裁剪改为不裁剪。
            static constexpr NativeResource both_faces[]{
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/14023096807535388327",
                    "8b93780bee7800a864a0d97497148953359293d57e23dc5766dcc4807d42443a"},
                standard[1],
                standard[2],
            };
            static constexpr NativeResource part_both_faces[]{
                both_faces[0], both_faces[1], both_faces[2], part_vertex[3]};
            // Mesh:MirroredTransform 反转 FrontCounterClockwise，沿用相同的着色程序、绑定和裁剪模式。
            static constexpr NativeResource mirrored[]{
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/13246264355521270272",
                    "a3a7a9cf76f6788b433e15d799f45df29c5f4f3d317d6250e8998fb328fd1182"},
                standard[1],
                standard[2]};
            static constexpr NativeResource mirrored_part[]{mirrored[0], mirrored[1], mirrored[2], part_vertex[3]};
            static constexpr NativeResource mirrored_both_faces[]{
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/1458079010445287942",
                    "81da3fa736ce12966a67d882af07fb9471fa10cbfb8afd18537c16082a72c0d7"},
                standard[1],
                standard[2]};
            static constexpr ShaderMirrorPair mirror_pairs[]{
                {0xe57f5b94703afe90, 0x8bef27de5e6fda02},
                {0x022d9d277d796230, 0x6c7c343d3c7130f8},
                {0xc0135bb237e15199, 0xba1602d041b2f9a3},
            };
            static constexpr NativeResource selectable_tint[]{
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/1100641080489543287",
                    "2b1dca625e2c38fed4effe7024634331de61cc92fb1389760dad10f5c797bde5"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/6545283765163170042",
                    "b85600aea7befa8c96f4b65ee62e940dea4fe0b54a0ae2f370f467f173626f2d"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/c4e318d2-ec5f-4aea-d40d-9f5a9fbad448",
                    "ba7c347534a010384ef3b0cba689cbdb2f3bbf82ecacb1911ef8c91abaedf58e"}};
            static constexpr NativeResource part_selectable_tint[]{
                selectable_tint[0], selectable_tint[1], selectable_tint[2], part_vertex[3]};
            static constexpr NativeResource two_sided_selectable_tint[]{
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/8195619228606191585",
                    "96e7fb55f2c8ab6d4dbc89cb7d837328228d8a914ea97efe8145e140a5d750a7"},
                selectable_tint[1],
                selectable_tint[2],
            };
            static constexpr NativeResource part_two_sided_selectable_tint[]{
                two_sided_selectable_tint[0], selectable_tint[1], selectable_tint[2], part_vertex[3]};
            static constexpr NativePermutation roof_debris_terminal{0x49907c58fc315a05,
                "6309ca39802e43d78fedf6d7662208b8fe4b1f11da032a099faf69d238345d81",
                selectable_tint,
                false};
            static constexpr NativePermutation terminals[]{
                {0xe57f5b94703afe90,
                    "64093af41d74a5185b88918a5c87960966bac66b81d1c75818b0b00bff1369a4",
                    standard,
                    false},
                {0xc0135bb237e15199,
                    "0e4b7fcf268e98fa89d1d472433d3b948a106d0e2ab1412e55b8bc16acbd08e9",
                    both_faces,
                    true},
                roof_debris_terminal,
                {0x682d24353809b540,
                    "f25e59cc1010c55a727694039defe4f2879730adcaef4e69f77a0d909aa8cd43",
                    two_sided_selectable_tint,
                    true},
                {0x8bef27de5e6fda02,
                    "75edd3de1db601fe4052a6be5dae26a7236dc4376a108ad6a1783625479f9b59",
                    mirrored,
                    false},
                {0xba1602d041b2f9a3,
                    "ec371303716b5d30e5702e6578e25421684a1123f691b0d2281ca087f72c0f0c",
                    mirrored_both_faces,
                    true},
                {0x022d9d277d796230,
                    "fd7a00c16712b643648813f97d3c49a559877092ed9f0f8640a5abd152b25d21",
                    part_vertex,
                    false},
                {0x6b2ac0c202a031c8,
                    "884112c4ad3741b4adb3173383cac5f2eb9a80ec4c64c241ca58a5776a73529a",
                    part_both_faces,
                    true},
                {0x6c7c343d3c7130f8,
                    "94b4c4459942294a9c4c5f8deeea2fe2fc4bec41628cee9f891ee14caa8fe1d8",
                    mirrored_part,
                    false},
                {0x70d13810952aafb1,
                    "4c82edae15c957796eb5637dacf3e2edf3c118f97382d5f693258f77633d93dc",
                    part_selectable_tint,
                    false},
                {0x67cfb482327dc074,
                    "2f36513041763a8e1e95fc7a267f67583d836e435b8e48a5911985168bc9abc2",
                    part_two_sided_selectable_tint,
                    true},
            };
            if (projected_weather) {
                // e57f5b94703afe90 的原 VS 从 t7 提供天气蒙版 UV，PS 声明共用全局参数组。
                return verified_program(read,
                    owner,
                    key,
                    0x9aa440ed54361fc0,
                    std::span{terminals}.first(1),
                    sources,
                    failure,
                    global_color_collection,
                    &two_sided);
            }
            if (key == packed_tiled_roof_debris_key) {
                has_tint_alpha_selector = true;
                return verified_program(
                    read, owner, key, 0x9aa440ed54361fc0, std::span{&roof_debris_terminal, 1}, sources, failure);
            }
            if (key != packed_tiled_concrete_receiver_key) {
                // 49d44bd0 的原 t4 主 UV 用于已核验的局部表面。
                const auto variants = std::span{terminals}.first(part_primary_uv_verified ? std::size(terminals) : 6);
                std::set<std::uint64_t> verified;
                if (!verified_program(read,
                        owner,
                        key,
                        0x9aa440ed54361fc0,
                        variants,
                        sources,
                        failure,
                        0,
                        &two_sided,
                        nullptr,
                        &verified,
                        mirror_pairs)) {
                    return false;
                }
                constexpr std::uint64_t alpha_selecting_terminals[]{
                    roof_debris_terminal.key, 0x682d24353809b540, 0x70d13810952aafb1, 0x67cfb482327dc074};
                const auto selects_alpha = [&](auto terminal) {
                    return std::ranges::contains(alpha_selecting_terminals, terminal);
                };
                has_tint_alpha_selector = std::ranges::any_of(verified, selects_alpha);
                if (has_tint_alpha_selector && !std::ranges::all_of(verified, selects_alpha)) {
                    return unavailable_content(
                        failure, "Frostbite packed tiled surface has differing native tint branches");
                }
                return true;
            }

            // Contaminated ShaderState 记录 3525 的镜像 Bool 与 0／3 选择共用 t34、t35、t39 局部表面。
            static constexpr NativePermutation concrete_terminals[]{
                terminals[0],
                {0x8bef27de5e6fda02, "75edd3de1db601fe4052a6be5dae26a7236dc4376a108ad6a1783625479f9b59"},
                {0x7c98d78a24031f47, "7cd888610e1437ba4b50f77d35bc020b1795d6af7bc85cfdb66f4c90363b94d3"},
                {0xa70ab0f5d8512485, "6827063844ef3cf396c2dc9bd9c0be3722785b362c1bfa46c5121295b3a4f6a6"},
            };
            static constexpr NativeResource concrete_sources[]{
                {"native:frostbite:res:e2e6955b",
                    "game/glaciermp/levels/mp_contaminated/mp_contaminated_win32_shaderstate_db",
                    "c4cd8031f1368db9e34b4a55fc75410256c161e4b5f45b75a67b3e765e1b6a49"},
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/13246264355521270272",
                    "a3a7a9cf76f6788b433e15d799f45df29c5f4f3d317d6250e8998fb328fd1182"},
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/11470641005129011176",
                    "a7358f2aafc78e88da0c753a0f125a30ec9345f7e671667ae15732900ecf0e5e"},
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/15364496684545039272",
                    "8903e65e2324e6d5fb50231f64a2e77dc0e99db7d11c9c6f46013b2203071787"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/17196064905627430236",
                    "0caf7d5e538a90f72ddea9710baeff5cd75d92d9d117829c72aed69e92c377ad"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/5882165977357739701",
                    "d6df9daf48a5a189c4bda4470c8030fce3de231f19180dbacf5265f4817c666f"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/d4fe325a-29c4-29b6-0cb4-3a11d4bed875",
                    "2390fd84821d5673daaf30dbdd57b48fe7edc30b2f3bd7fb65f0ccc01dc69cef"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/d5b532e4-6fbf-bf01-6847-3e936bd255b2",
                    "c3759dfa8d182b763fe8c74ef14b12e679232e40ebb979ce6a61e465ee461b54"},
            };
            std::vector<NativeResource> dependencies(std::begin(sources), std::end(sources));
            dependencies.insert(dependencies.end(), std::begin(concrete_sources), std::end(concrete_sources));
            return verified_program(read, owner, key, 0x9aa440ed54361fc0, concrete_terminals, dependencies, failure);
        }

        /** @brief 固定放置树皮的主色、法线和细节数组输入。 */
        struct BarkDetailInputs {
            std::array<View, 3> textures;
            std::vector<float> tint, strength, detail_scale, base_scale;
            std::uint32_t detail_layer;
        };

        constexpr std::uint64_t wind_bark_reference_key = 0x1f21a787d192793f;

        /** @brief 解析 8063022f 的 Set0，原高度和三维投影均关闭时使用局部表面。 */
        std::optional<BarkDetailInputs> bark_detail_inputs(std::span<const DepotParameter> fields) {
            const auto height = parameter_bytes(fields, "2db90c04951494dd4a4fc3a101800519", 4);
            const auto projection = parameter_bytes(fields, "406ff3bc9313ed234a4fc3a10180e151", 4);
            const auto layer = parameter_bytes(fields, "d07fd253fa8747073211793401801010", 4);
            if (height.empty() || little<std::uint32_t>(height, 0) || projection.empty() ||
                little<std::uint32_t>(projection, 0) || layer.empty()) {
                return {};
            }
            BarkDetailInputs result;
            result.textures = {parameter_bytes(fields, "7f338d81b5f362193dd584cc01009543", 32),
                parameter_bytes(fields, "42b20e16592c89a63dd584cc010035ec", 32),
                parameter_bytes(fields, "026b03ba9bec30cd3dd584cc0100bb54", 32)};
            result.tint = parameter_floats(parameter_bytes(fields, "0417b321e81cdabaf11af82501808335", 12));
            result.strength = parameter_floats(parameter_bytes(fields, "5f6abae2a6b39a8dc1b1a01401807182", 4));
            result.detail_scale = parameter_floats(parameter_bytes(fields, "7557ebe4e5f3a3134169ab390180c930", 8));
            result.base_scale = parameter_floats(parameter_bytes(fields, "a25393345e97c4f24169ab3901800229", 8));
            if (result.tint.empty() || result.strength.empty() || result.detail_scale.empty() ||
                result.base_scale.empty() || std::ranges::any_of(result.textures, &View::empty)) {
                return {};
            }
            result.detail_layer = little<std::uint32_t>(layer, 0);
            return result;
        }

        /** @brief 按原始终端核对固定树皮放置和 t8 部件区段的树皮技术。 */
        bool bark_detail_permutation(ContentRead &read,
            const asset::AssetRef &owner,
            std::uint64_t key,
            bool source_parts,
            bool &instance_parts,
            diagnostics::Failure &failure) {
            static constexpr NativeResource sources[]{
                {"native:frostbite:res:589bb36e",
                    "expressionshader/passbinding/8213971517",
                    "c46d777d2942ff40b8ed3a53ac3558e2967adab574f92395b719ce6f97f3fab3"},
                {"native:frostbite:res:6a5be5db",
                    "expressionshader/bindingsignature/7474415705776073301",
                    "b088fc79799ae3957908f2fa053348755d1294ad7fcd92fd37ddd1b967824386"},
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/2646113608467827474",
                    "52ddbdb972bc5cd71c9236e1bae01364f429b86f1ae6a60ffb121624c9367d81"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/16659362828019563276",
                    "5b96b52a82c66516a605b485e8be8b6a32baf0def1b4d3405375e959865ffa4b"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/873635316803841787",
                    "7ad35c8a0b46540fcb5d21d3f72d8b030b13022b774a31629d2e14eed75b1471"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/3145314611154297880",
                    "9ee54338c915b4f9b8ce84649183bfc26ff8cd99c3c016b6c5e27c68d571dbe3"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/8063022f-cbd2-7cf8-bcc4-42eb1e82bf49",
                    "7635f353c62f89d3b337eb5f4577e10fc3e2bc44d6ee5f47645a2b208ad40de6"},
            };
            static constexpr NativeResource alternate_rasters[]{
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/11193905717300526631",
                    "c2ae19b68dfa0bac2cb3b905500a7f9928e35e924e0f590d03184d540a8756ea"},
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/11739182875320397697",
                    "5fce988e055d42be948aff3464e452001054e2d1d51ce745bddc1e0f6e546c17"},
            };
            // VS6b43db66 直接读取半精度位置、切线基和 UV0，黄杨篱和棕榈树干共用这条原始路径。
            static constexpr NativeResource fixed_placement_sources[]{
                {"native:frostbite:res:7d98f632",
                    "expressionshader/inputlayout/10790490812574096554",
                    "8fb90c855501003abcdc82ca8e8da0ac930b6757a9994cc2608db676c23c625b"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/6b43db66-10d1-0cb4-888a-d4e24f7c87bc",
                    "bd3069a80dbc812c61e6d624f3b204efd766d9c2ec879bb2a49c0f3e8a15050a"},
                alternate_rasters[0],
                alternate_rasters[1],
            };
            static constexpr NativeResource section_layout{"native:frostbite:res:7d98f632",
                "expressionshader/inputlayout/10790490811521236243",
                "fdee64a49b6ed219de5a6b6603932b4a3456ec272e5e65ef494801cf10008da0"};
            static constexpr NativeResource rigid_vertex[]{
                section_layout,
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/4904e1d9-c8f5-5caa-6920-8997b1113824",
                    "f3e1f00bd1a46d783e473844b62abe6c97cd559cab0682bfdee7f92552d0dda3"},
            };
            static constexpr NativeResource part_sources[]{
                section_layout,
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/1bb720f0-41d3-7940-48d4-3802badb18d0",
                    "491812231457230b3d9f42c3a824c72adc583c259f70a1c2ba2ebe4a06af4b3b"},
                alternate_rasters[0],
                alternate_rasters[1],
            };
            static constexpr NativePermutation terminals[]{
                {0xa7cc010a6357a453, "1b45631bd26ca6c06f4f78f061cf4f440f497fcf83591ecee17d5e8ca0049ddc", rigid_vertex},
                {0x35108e3b1a4e4d64,
                    "b08295ea1ff5595abcf95581e8cb3ace9fb39dba982b24a591f1058e16262fa1",
                    fixed_placement_sources},
                {0x443af95295322b72,
                    "e03887cb23dec5de72216c43b35d9ccb27243be57a65dd0953d2fea4512fc49b",
                    fixed_placement_sources},
                {0x7191c3ec69ec35c8,
                    "7c5d1f6ff1eefba1964a3c5a3fd09b0aa1049e1baa4150b313df7692e47ea3ec",
                    fixed_placement_sources},
                {0x0ab601c90b727413, "587589f904f892cb16cbfd1c2b657f3d74a16913cd2362a1f26e078326ac6a11", part_sources},
                {0xc5725eddb7954da7, "7d147209672e2821151ca3e7b8f3014ab5c4f821923c9331c723395a7ce4bba1", part_sources},
                {0x057c7fe4927f127b, "24e1628716cf75ab69c64f14f5b37068bb7c62effcd8fac94749ef53c577e052", part_sources},
            };
            const auto fixed = std::span{terminals}.first(4);
            const auto allowed = source_parts ? std::span<const NativePermutation>{terminals} : fixed;
            std::set<std::uint64_t> resolved;
            if (!verified_program(
                    read, owner, key, 0x9aa440ed54361fc0, allowed, sources, failure, 0, nullptr, nullptr, &resolved)) {
                return false;
            }
            instance_parts = std::ranges::any_of(resolved, [&](auto terminal) {
                return !std::ranges::contains(fixed, terminal, &NativePermutation::key);
            });
            return true;
        }

        /** @brief 核对原风动排列共用的树皮像素程序。参考表面沿用原初始几何，未求值风动顶点。 */
        bool wind_bark_reference_permutation(
            ContentRead &read, const asset::AssetRef &owner, std::uint64_t key, diagnostics::Failure &failure) {
            static constexpr NativeResource sources[]{
                {"native:frostbite:res:6a5be5db",
                    "expressionshader/bindingsignature/7474415705776073301",
                    "b088fc79799ae3957908f2fa053348755d1294ad7fcd92fd37ddd1b967824386"},
                {"native:frostbite:res:7d98f632",
                    "expressionshader/inputlayout/10790490812574096554",
                    "8fb90c855501003abcdc82ca8e8da0ac930b6757a9994cc2608db676c23c625b"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/16659362828019563276",
                    "5b96b52a82c66516a605b485e8be8b6a32baf0def1b4d3405375e959865ffa4b"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/6770276143561426018",
                    "ab745080326b5af80474e0285ffe4bf5466b61ccdc711d98e6af4e6e64a2c09d"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/2821546812294046773",
                    "c052370c49670867331c9bb37289878829d379bda8140a5e3e801ccae0af48c2"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/fdee5c85-943d-8b73-97b8-33ca6ea1ece3",
                    "ea4a14b907f3950707133a9d99a616c248b3e899c37e21831e7ec98866325258"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/8063022f-cbd2-7cf8-bcc4-42eb1e82bf49",
                    "7635f353c62f89d3b337eb5f4577e10fc3e2bc44d6ee5f47645a2b208ad40de6"},
            };
            static constexpr NativeResource wind_raster[]{
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/17544555420273378018",
                    "2f9f8b418135b38983ec2e62e5b9ed264c8f2984b4fbb51d9128d6c623782180"},
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/2273657560218601467",
                    "3619cfdd01249cb25cb894ee4569eecd37f6bba87643ed81ecaa0ee32798d6bb"},
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/17931542025012673249",
                    "8f7416d9361a0db53b3ab487d377ff388c630b9ad045bd88f40bf9840158304c"},
            };
            static constexpr NativePermutation terminals[]{
                {0x06041875be38816d,
                    "62666d27680f7379721129baea9b046d6dae74870ce604a84e5b36c88de2ff24",
                    std::span{wind_raster}.subspan(0, 1)},
                {0x24f977c91183142f,
                    "f71f3b0ebee12400a05b2d38547606bfde4db6aeca3e6ed42ccaf8d799882be7",
                    std::span{wind_raster}.subspan(1, 1)},
                {0xe4a14a7fb99f63dd,
                    "50d6ad8cd5a31c073552178a829e9466ac0d6e94410d4d9bd18d33f4389980c9",
                    std::span{wind_raster}.subspan(2, 1)},
            };
            return verified_program(read, owner, key, 0x9aa440ed54361fc0, terminals, sources, failure);
        }

        /** @brief 已核验的原生层、遮罩和作者着色参数。空纹理表示原分支禁用。 */
        struct LayeredMappedInputs {
            std::array<View, 10> textures;
            std::vector<float> tint, atlas_color_weight, mask_curve, secondary_alpha_curve;
            std::vector<float> auxiliary_color_controls;
            std::array<std::vector<float>, 3> trim_tints;
            std::vector<float> metalness;
            std::vector<asset::Vec4> palette;
            std::vector<std::uint32_t> layers;
            std::uint32_t replace_tint;
            /// @brief 由原 b312 控制的图集光滑度倍率，图集启用时使用。
            float atlas_smoothness_scale = 1.0f;
            /// @brief 原图集颜色混合权重使用主法线和第二层法线的混合 Alpha。
            bool atlas_normal_alpha_weight = false;
            /// @brief 原图集颜色混合权重额外乘以修边后的法线 Alpha。
            bool atlas_trim_alpha_weight = false;
            /// @brief 原主染色权重乘以第二层的实际混合遮罩。
            bool tint_uses_alternate_mask = false;
            /// @brief 原 b384 或 b1160 启用由世界位置与本地蒙版共同驱动的天气层。
            bool projected_weather = false;
        };

        constexpr std::string_view layered_mapped_textures[]{"auxiliary_color",
            "atlas_color",
            "trim_mask",
            "trim_normal",
            "trim_color",
            "alternate_mask",
            "alternate_color",
            "alternate_normal",
            "primary_color",
            "primary_normal"};

        /** @brief 解析 PS 2d1f0d9f 与 f892ace6 共用的 Set0。仅接受已解释的静态组合。 */
        std::optional<LayeredMappedInputs> layered_mapped_inputs(
            std::span<const DepotParameter> fields, std::optional<std::uint8_t> selector, bool standard_program) {
            const auto flag = [&](std::string_view header) -> std::optional<std::uint32_t> {
                const auto value = parameter_bytes(fields, header, 4);
                if (value.empty()) {
                    return {};
                }
                return little<std::uint32_t>(value, 0);
            };
            // 未接入的投影 UV、全局覆盖和高度分支必须关闭。
            constexpr std::string_view inactive[]{"9ad75ed9fddb69cd4a4fc3a10180f90a",
                "bb2ad4d748c798994a4fc3a10180fecd",
                "27a5b55d5ac9c9db4a4fc3a10180d379",
                "4cb0daa50f9531b0321179340180b748",
                "2db90c04951494dd4a4fc3a101800519"};
            if (!std::ranges::all_of(inactive, [&](auto header) {
                return flag(header) == 0u;
            })) {
                return {};
            }
            const auto tint_table = flag("6dd1496c4ba3b6194a4fc3a10180a76f");
            const auto replace = flag("1ea29deb36ef8cca4a4fc3a10180077c");
            const auto metalness_mode = flag("7f8b3e00079bc9ad3211793401808767");
            const auto atlas = flag("37d3f78f8b7cda4d4a4fc3a101809dff");
            const auto trim = flag("932b25477ce0630d4a4fc3a10180ce91");
            const auto trim_tint = flag("45dc98b4bb5ddf924a4fc3a1018071cd");
            const auto packed_tint = flag("190e3f462e4aa5144a4fc3a10180122d");
            const auto alternate = flag("263992bae725fc034a4fc3a101803b79");
            const auto remap_alternate = flag("c6ea224ece151dc84a4fc3a101806c55");
            const auto auxiliary_color = flag("54becf4c3e30ae964a4fc3a10180b372");
            const auto atlas_smoothness = flag("93f2cace1e0016264a4fc3a10180dfbe");
            const auto atlas_alpha_weight = flag("e78f1dfd5fd0b6404a4fc3a101805e19");
            const auto atlas_trim_weight = flag("68d97d17c2a3685b4a4fc3a10180c560");
            const auto alternate_tint_weight = flag("df6cf5451c176f3b4a4fc3a10180d270");
            const auto weather = flag("406ff3bc9313ed234a4fc3a10180e151");
            if (!tint_table || *tint_table > 1 || !replace || *replace > 1 || !metalness_mode || *metalness_mode > 2 ||
                !atlas || *atlas > 1 || !trim || *trim > 1 || !trim_tint || *trim_tint > 1 || !packed_tint ||
                *packed_tint > 1 || !alternate || *alternate > 1 || !remap_alternate || *remap_alternate > 1 ||
                !auxiliary_color || *auxiliary_color > 1 || !atlas_smoothness || *atlas_smoothness > 1u ||
                !atlas_alpha_weight || *atlas_alpha_weight > (standard_program ? 1u : 0u) || !atlas_trim_weight ||
                *atlas_trim_weight > 1u || !alternate_tint_weight ||
                *alternate_tint_weight > (standard_program ? 1u : 0u) || !weather || *weather > 1 ||
                (*weather && *metalness_mode != (standard_program ? 2u : 0u))) {
                return {};
            }
            LayeredMappedInputs inputs;
            inputs.projected_weather = *weather != 0;
            inputs.layers = {*atlas, *trim, *alternate, *packed_tint};
            inputs.replace_tint = *replace;
            // b312 与复杂终端的 b1088 共享 t33.A 光滑度倍率。
            inputs.atlas_smoothness_scale = *atlas_smoothness ? 2.0f : 1.0f;
            // 普通终端可用第二法线层的混合 Alpha 调制图集颜色。
            // 修边启用时，普通终端的 b340 与复杂终端的 b1116 均使用 t34.R 混合后的法线 Alpha。
            inputs.atlas_normal_alpha_weight = *atlas && *alternate && *atlas_alpha_weight;
            inputs.atlas_trim_alpha_weight = *atlas && *trim && *atlas_trim_weight;
            inputs.tint_uses_alternate_mask = *alternate && *alternate_tint_weight;
            const bool uses_alternate_normal = *alternate != 0;
            if (*auxiliary_color) {
                // b220 缩放 t32.A，b236 给同一混合权重的带符号光滑度增量。
                const auto weight = parameter_floats(parameter_bytes(fields, "ee88d6615aa0ecf8c1b1a0140180c2e0", 4));
                const auto smoothness =
                    parameter_floats(parameter_bytes(fields, "ddfb00d25d000b88c1b1a014018090fa", 4));
                if (weight.empty() || smoothness.empty()) {
                    return {};
                }
                inputs.auxiliary_color_controls = {1.0f, weight.front(), smoothness.front()};
            }
            // b284 的模式零从法线贴图的 B 通道读取金属度。模式一和二从 b300 读取金属度，模式一另由 B 提供遮蔽。
            const auto constant_metalness =
                parameter_floats(parameter_bytes(fields, "6e6027dae19bababc1b1a0140180b320", 4));
            // 普通程序的 mode 2 在原常量金属度为零时保留天气层的零金属响应。
            if (constant_metalness.empty() || (*weather && standard_program && constant_metalness.front() != 0.0f)) {
                return {};
            }
            inputs.metalness = {static_cast<float>(*metalness_mode), constant_metalness.front()};
            const auto use_trim_tint = *trim && *trim_tint;
            if (use_trim_tint) {
                constexpr std::string_view trim_tint_headers[]{"116f34d153ed8eeef11af8250180a37b",
                    "400e9cd8e3668deef11af8250180a37b",
                    "ec497df125f88ceef11af8250180a37b"};
                for (std::size_t index = 0; index < inputs.trim_tints.size(); ++index) {
                    const auto selected = selector.value_or(static_cast<std::uint8_t>(index));
                    const auto header = trim_tint_headers[selected < std::size(trim_tint_headers) ? selected : 0];
                    inputs.trim_tints[index] = parameter_floats(parameter_bytes(fields, header, 12));
                    if (inputs.trim_tints[index].empty()) {
                        return {};
                    }
                }
            }
            if (uses_alternate_normal && *remap_alternate) {
                inputs.mask_curve = parameter_floats(parameter_bytes(fields, "4b79548b3143d9afa5e1f2de0180999e", 16));
                inputs.secondary_alpha_curve =
                    parameter_floats(parameter_bytes(fields, "59c31d3b8f3f7ef9a5e1f2de01801e0c", 16));
                if (inputs.mask_curve.empty() || inputs.secondary_alpha_curve.empty()) {
                    return {};
                }
            }
            constexpr std::string_view tints[]{"2a47af2feafe2a43f11af82501808a88",
                "0f8bb30ce5dd2b43f11af82501808a88",
                "427c0b739da32843f11af82501808a88"};
            const auto table = *tint_table ? parameter_bytes(fields, "3fea9f0d00b05a29f11af8250880bbc2", 124) : View{};
            if (*tint_table && table.empty()) {
                return {};
            }
            const auto tint_value = [&](std::size_t tint_index) {
                if (*tint_table) {
                    return parameter_floats(table.subspan(std::min<std::size_t>(tint_index, 7) * 16, 12));
                }
                const auto index = tint_index < std::size(tints) ? tint_index : 0;
                return parameter_floats(parameter_bytes(fields, tints[index], 12));
            };
            inputs.tint = tint_value(selector.value_or(0));
            if (!selector) {
                // 系数表夹到第七项，三染色分支的其他原字选择第一项。
                const auto count = *tint_table ? 8 : std::size(tints) + 1;
                for (std::size_t index = 0; index < count; ++index) {
                    const auto tint = tint_value(index);
                    if (tint.empty()) {
                        return {};
                    }
                    // 色表 RGB 保留主着色，Alpha 保留修边着色所需的三种原始选择。
                    const auto trim_selector = use_trim_tint ? (index == 1 ? 0.5f : index == 2 ? 1.0f : 0.0f) : 1.0f;
                    inputs.palette.push_back({tint[0], tint[1], tint[2], trim_selector});
                }
            }
            inputs.atlas_color_weight =
                parameter_floats(parameter_bytes(fields, "dd82643978dbc0e5f11af82501809e54", 12));
            const auto atlas_strength =
                parameter_floats(parameter_bytes(fields, "407a73407a8383dac1b1a014018026c8", 4));
            if (inputs.tint.empty() || inputs.atlas_color_weight.empty() || atlas_strength.empty()) {
                return {};
            }
            inputs.atlas_color_weight.push_back(atlas_strength.front());
            constexpr std::string_view texture_headers[]{"cd99721e7e4a380b3dd584cc01001887",
                "e4b856853584e1f43dd584cc0100f321",
                "d762f527008a63d43dd584cc01005e74",
                "cb2bc27f624a35743dd584cc0100502a",
                "95895196ece0c76f3dd584cc010002ea",
                "53674a30c388fbf23dd584cc0100e2a7",
                "637fdf5c619959503dd584cc010041a4",
                "9b0f033f13b9eb473dd584cc01006b2c",
                "026b03ba9bec30cd3dd584cc0100bb54",
                "9ac1d6e03e85e2a93dd584cc010035ec"};
            const bool enabled[]{*auxiliary_color != 0,
                *atlas != 0,
                *trim != 0,
                *trim != 0,
                *trim != 0,
                uses_alternate_normal,
                *alternate != 0,
                uses_alternate_normal,
                true,
                true};
            for (std::size_t index = 0; index < inputs.textures.size(); ++index) {
                if (enabled[index]) {
                    inputs.textures[index] = parameter_bytes(fields, texture_headers[index], 32);
                    if (inputs.textures[index].empty()) {
                        return {};
                    }
                }
            }
            return inputs;
        }

        constexpr std::uint64_t layered_mapped_transformer_key = 0xbbd6554e8eff276e;
        /** @brief 核对原始活动区域的静态表面分支，并返回作者的世界投影声明。
         *  @return 投影开关。活动区域或全局门控超出已核验范围时返回空值。
         */
        std::optional<bool> layered_mapped_static_region_projection(
            std::span<const DepotParameter> fields, std::span<const std::uint8_t> selectors, bool transformer) {
            const auto projection = parameter_bytes(fields, "c58756868bcf95ea4a4fc3a10180aa2d", 4);
            if (projection.empty() || little<std::uint32_t>(projection, 0) > 1u || selectors.empty()) {
                return {};
            }
            const bool world_projection = little<std::uint32_t>(projection, 0) != 0;
            const std::pair<std::string_view, std::uint32_t> controls[]{
                {"fb80301a5119adaf4a4fc3a10180f6d5", 0}, // b1244：帧覆盖混合关闭。
                {"fc84b5bcac9fdfe771b982f601804311", 1}, // b1264：保留已核验的静态覆盖控制。
            };
            for (const auto &[header, expected] : controls) {
                const auto value = parameter_bytes(fields, header, 4);
                if (value.empty() || little<std::uint32_t>(value, 0) != expected) {
                    return {};
                }
            }
            const auto modes = parameter_bytes(fields, "e15d6e855b5625ac321179340880d04b", 116);
            if (modes.empty()) {
                return {};
            }
            if (transformer) {
                if (world_projection || little<std::uint32_t>(modes, 0) != 2u ||
                    little<std::uint32_t>(modes, 16) != 2u || std::ranges::any_of(selectors, [](std::uint8_t selector) {
                    return selector > 1u;
                })) {
                    return {};
                }
                return false;
            }
            // 原生区域的烟灰与破坏遮罩分别来自 b576 和 b832。
            const auto soot = parameter_bytes(fields, "292f6fe55fefa5554a4fc3a10880976f", 116);
            const auto destruction = parameter_bytes(fields, "0e2b4c894149d98f4a4fc3a1088098a1", 116);
            if (soot.empty() || destruction.empty()) {
                return {};
            }
            const auto verified = std::ranges::all_of(selectors, [&](std::uint8_t selector) {
                const auto offset = 16u * selector;
                return selector < 4u && little<std::uint32_t>(modes, offset) <= 5u &&
                    little<std::uint32_t>(soot, offset) == 0u && little<std::uint32_t>(destruction, offset) <= 1u;
            });
            return verified ? std::optional{world_projection} : std::nullopt;
        }

        /** @brief 核对复杂表面的两个原始终端及其各自的软件顶点读取、资源表和全局参数集合。 */
        bool layered_mapped_interpolated_permutations(ContentRead &read,
            const asset::AssetRef &owner,
            std::uint64_t key,
            bool float_position,
            bool projected_weather,
            diagnostics::Failure &failure) {
            static constexpr NativeResource ordinary[]{
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/6327092764729634785",
                    "534d9c06a776abccff7e7d2e1ba68e053c710c434ce3ace0c58d8d76d9db0cd2"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/4506868922802730573",
                    "d130e8b4eec6bb3b8b2c6bcd461fd3781742712b9e64d9a9f88d0ee7dbbb3dba"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/8659665961988822660",
                    "85668f4fe5e31bfbedd261957cae50db419c2d8e9a6164b03c8b1c6cbc19aefd"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/f2faaaf7-2107-a997-3f9b-0df7923a7756",
                    "f5b4830e2c791fa0be69cdfe1135c26fdfbcde3842fe6d83d81dacc8bec92923"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/b9acab45-b350-1145-256b-8f011255874d",
                    "92cea3afb2efa177cd4b7c06a59de174797c79dc42bcb0bfa02908deab36c369"},
            };
            static constexpr NativeResource directional[]{
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/12113262971244652444",
                    "35256d4b82c2b6ebd7d0d260f7168f9ba9c7477e7ee1ee03765f0bc0de832a86"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/1249576811094321778",
                    "ca63a1c7add144e932f2cd8785fbb6f7005827e92514b058c230595aea6508d4"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/6615460282441518247",
                    "141844382661abe8b4d4eadfa0929e5ac7fee299c5fcb24b21c18ffc12f5333e"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/e0c03c00-00a5-fad1-0565-a6dc48ff42ea",
                    "2c1aafeb45f90eb3878b6525d75f6e50246bfdaea85a6f8d9c2b2ab0e16c47fd"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/58aaf628-dfb1-051b-644e-a81449acd706",
                    "aa790113bdb3187e1b8ccec152768257cdb6283ac353d9ba158b6ae8641feeb8"},
            };
            // 同一像素程序的原始 Float3 顶点排列保留独立的顶点代码和终端摘要。
            static constexpr NativeResource float_ordinary[]{
                ordinary[0],
                ordinary[1],
                ordinary[2],
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/4eb48102-8cee-07e4-11aa-1ab9a847d058",
                    "ffe93eed6bc1bd15eab4a8291d83b66e342e5bf8b187f7e2edb7b2152f5a3691"},
                ordinary[4],
            };
            static constexpr NativeResource float_directional[]{
                directional[0],
                directional[1],
                directional[2],
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/b90597d7-bd16-d64c-2eec-1f849fb93276",
                    "63adc3715f1a9521ec0398ce7498f34e7dd26ca919b3cec188d95559f4792868"},
                directional[4],
            };
            static constexpr NativeResource common[]{
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/381484973346971662",
                    "6d648ba3aeaa9e5026695964c2faf5da497f8ae5fd8fb99e6f618ab540d3c5cf"},
                {"native:frostbite:res:6a5be5db",
                    "expressionshader/bindingsignature/7474415705776073301",
                    "b088fc79799ae3957908f2fa053348755d1294ad7fcd92fd37ddd1b967824386"},
                {"native:frostbite:res:7d98f632",
                    "expressionshader/inputlayout/10790490811521236243",
                    "fdee64a49b6ed219de5a6b6603932b4a3456ec272e5e65ef494801cf10008da0"},
                {"native:frostbite:res:589bb36e",
                    "expressionshader/passbinding/8213971517",
                    "c46d777d2942ff40b8ed3a53ac3558e2967adab574f92395b719ce6f97f3fab3"},
            };
            static constexpr NativePermutation terminals[]{
                {0xeaac3849eeff42c2, "f5cb29c0b8da653be91d2a6dcd08efe35889c1cf47bc5ebf040e65b26eeab3cc", ordinary},
                {0x4e82ac69d66c03ba, "abe1a934425aeb9e502d9d34da84e9dad19cb9a77ceda800c536ba9601bc25c9", directional},
                {0xe1d2ad2abacbbdca,
                    "b78b2ba0ae730916d8e0ef3df84fc3f99858945001bc18a5eefef951b87c8da9",
                    float_ordinary},
                {0x691935dd677feee3,
                    "81aa51ecfb105051facb86c1261144396c7228182492a78edd01d081c73f8ecd",
                    float_directional},
            };
            const auto programs = std::span{terminals};
            const auto compatible = float_position ? programs.last<2>() : programs.first<2>();
            const auto expected = std::span<const NativePermutation>{compatible};
            return verified_program(read,
                owner,
                key,
                0x9aa440ed54361fc0,
                projected_weather ? expected.first(1) : expected,
                common,
                failure,
                global_color_collection);
        }

        /** @brief 核对同一局部表面的普通与烘焙光照终端以及实际 VS、PS、绑定和输入布局。 */
        bool layered_mapped_permutations(ContentRead &read,
            const asset::AssetRef &owner,
            std::uint64_t key,
            const MeshSectionSource &section,
            bool &reference_parts,
            diagnostics::Failure &failure) {
            static constexpr NativeResource ordinary[]{
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/13768654795882399557",
                    "40bc61d59eb6326ef985874d534545f800817d05f2f367242d2bb1847cc2345d"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/873635316803841787",
                    "7ad35c8a0b46540fcb5d21d3f72d8b030b13022b774a31629d2e14eed75b1471"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/3145314611154297880",
                    "9ee54338c915b4f9b8ce84649183bfc26ff8cd99c3c016b6c5e27c68d571dbe3"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/9b1d5a4b-801d-3fd0-6e83-baddf40060cf",
                    "c363c057e0cacaae8d22694bddad072dd9c3bcbe53a241921e78ad6cef6ce1e4"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/2d1f0d9f-6dc1-7df6-926a-53f9074f43ae",
                    "3b7690be41df0cdcab2fcdd362052d273aa6108b90223f9e5b037645d9b8cdb8"}};
            // 1092b3eb 与普通 9b1d5a4b 读取相同 Half2 UV 与切线架，另从 t10 和 t66 读取部件可见性。
            static constexpr NativeResource part_reference[]{ordinary[0],
                ordinary[1],
                ordinary[2],
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/1092b3eb-a9a7-f54b-39bd-7d836f72a030",
                    "5295f68118c85f24ce69e03aacbea51b49c9e26e781e0aac13d37fd584370eb3"},
                ordinary[4]};
            // 两组镜像排列原样保留 VS、PS 和绑定，仅切换原正面绕序。
            static constexpr NativeResource mirrored_state{"native:frostbite:res:250047b2",
                "expressionshader/permutationshareddata/7547584996896203041",
                "fa3bd42b82b0921a9b3bddc4d96261c67d785e7ca5705e4ad3ba9055269eaa21"};
            static constexpr NativeResource mirrored_ordinary[]{
                mirrored_state, ordinary[1], ordinary[2], ordinary[3], ordinary[4]};
            static constexpr NativeResource mirrored_part_reference[]{
                mirrored_state, part_reference[1], part_reference[2], part_reference[3], part_reference[4]};
            static constexpr NativeResource baked[]{
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/2094329951679101440",
                    "a0c2d662ac208321f033aedcaed71e0d2fd4e201f4b0402b2e8df7e68cde13b5"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/17196064905627430236",
                    "0caf7d5e538a90f72ddea9710baeff5cd75d92d9d117829c72aed69e92c377ad"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/5882165977357739701",
                    "d6df9daf48a5a189c4bda4470c8030fce3de231f19180dbacf5265f4817c666f"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/106e8b55-16c1-adfd-8b2a-1051aea1ea84",
                    "0980178387fe3be424c1246d81681d082d568c7587da9e647d6968bef6be3d3a"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/f892ace6-cc6c-6245-839a-73696d26197d",
                    "b11b8170b9657f9375f680264b5d728245bc8911aa5494033d4b85170ce80d3c"}};
            // Float3 和 Half4 终端的原位置读法不同，解码后的 VS 输出依赖完全一致。
            static constexpr NativeResource float_ordinary[]{ordinary[0],
                ordinary[1],
                ordinary[2],
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/42658810-3b9a-8990-5ff3-6c03c7f83bc5",
                    "35e5a54730aed967dbc8b56934657a7f310e3e20670ac0fa77f785cb23986698"},
                ordinary[4]};
            static constexpr NativeResource float_baked[]{baked[0],
                baked[1],
                baked[2],
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/89ed9cc7-082d-229e-ef45-f1dd480fa0f1",
                    "734c6efdfdbe3847cbcec60f140645a2466f0d92a5ab4192b7d901ed8f1cadbc"},
                baked[4]};
            constexpr std::uint64_t ordinary_terminal = 0x8101b779a9fbcbf3;
            constexpr std::uint64_t mirrored_terminal = 0xcbc4a5fd7ef9f42e;
            constexpr std::uint64_t part_terminal = 0x5fac0a70bdc4fff3;
            constexpr std::uint64_t mirrored_part_terminal = 0x10573ce477693abe;
            constexpr ShaderMirrorPair mirror_pairs[]{
                {ordinary_terminal, mirrored_terminal}, {part_terminal, mirrored_part_terminal}};
            constexpr NativePermutation half_terminals[]{
                {ordinary_terminal, "80d0ae80a23623548b4e9d6db05d82bb22a16f2408fe9769652b8b7ef754a7ad", ordinary},
                {0xf17ad508e76d4d58, "2de12bc5bdd9beeb8b11776e9e7982ca5c5e6f41b282b71533a0f5bf8113ae7d", baked},
                {mirrored_terminal,
                    "7738ad3d54a08122d5846d6d7c4c57aea3899348cfcaeea6ba2388571360815a",
                    mirrored_ordinary},
                {part_terminal, "c19349379e3708365300806a718ae10956a20a2e0e575344aae1a470c0f0a9ed", part_reference},
                {mirrored_part_terminal,
                    "e79139d4bbcd2747bf94cc0459db55f250068bf93de8aec7847c11a007894105",
                    mirrored_part_reference},
            };
            constexpr NativePermutation float_terminals[]{
                {0x9b02b0ce06e0aa31,
                    "980e379d9438574e600722797d583536156b9d5e0531bf176fbe9999bf40b59c",
                    float_ordinary},
                {0xe14919642ae58bbf, "5c50b2f1adccf36e897480f01ca5080dcf46e3791f2a5928c7abd287c5e8de6c", float_baked}};
            constexpr NativeResource common[]{{"native:frostbite:res:a19b025d",
                                                  "expressionshader/bindingset/11376578358852154039",
                                                  "4b1dda6484389c10cebca3a45a4ba50fe97a49bc087a28bfbdb9dd2a5f7e5ffa"},
                {"native:frostbite:res:6a5be5db",
                    "expressionshader/bindingsignature/7474415705776073301",
                    "b088fc79799ae3957908f2fa053348755d1294ad7fcd92fd37ddd1b967824386"},
                {"native:frostbite:res:7d98f632",
                    "expressionshader/inputlayout/10790490811521236243",
                    "fdee64a49b6ed219de5a6b6603932b4a3456ec272e5e65ef494801cf10008da0"}};
            const auto half_programs =
                std::span{half_terminals}.first(section.software_part_streams[9] ? std::size(half_terminals) : 3);
            const auto compatible = section.software_float_position_tangent_uv0
                ? std::span<const NativePermutation>{float_terminals}
                : half_programs;
            std::set<std::uint64_t> verified;
            if (!verified_program(read,
                    owner,
                    key,
                    0x9aa440ed54361fc0,
                    compatible,
                    common,
                    failure,
                    global_color_collection,
                    nullptr,
                    nullptr,
                    &verified,
                    mirror_pairs)) {
                return false;
            }
            reference_parts = verified.contains(part_terminal) || verified.contains(mirrored_part_terminal);
            return true;
        }

        std::optional<HairInputs> hair_inputs(std::span<const DepotParameter> fields) {
            auto result = HairInputs{parameter_bytes(fields, "3a4b841c88042ce53dd584cc0100d9d6", 32),
                parameter_floats(parameter_bytes(fields, "6e1aae7c84d3c48ef11af8250180f09d", 12)),
                parameter_floats(parameter_bytes(fields, "9e94bbdadb943e4ff11af8250180c017", 12)),
                parameter_floats(parameter_bytes(fields, "b2cc352c0b8c02f0c1b1a0140180f4f5", 4)),
                {},
                {},
                {}};
            if (result.texture.empty() || result.first_color.empty() || result.second_color.empty() ||
                result.coverage.empty()) {
                return {};
            }
            return result;
        }

        /** @brief 已核验的透明毛发排列所需的软件 UV 与原始图像。 */
        struct HairPermutationBindings {
            bool float_primary_uv = false;
            bool strand_direction = false;
            bool strand_response = false;
        };

        bool hair_permutation(ContentRead &read,
            const asset::AssetRef &owner,
            std::uint64_t key,
            HairPermutationBindings &bindings,
            diagnostics::Failure &failure) {
            static constexpr NativeResource original[]{
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/1640384715978671804",
                    "ce7ea71a5f52fcfa39a93b7399d44cc616526b370154c343ec7bb70ba33e5d3a"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/3747131486832905070",
                    "f438a444b88279a279790b4cae262ad46802848400afbda0ae490695ce76230e"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/aa146d0c-6913-5f6e-43b0-6fc5ce27b06c",
                    "7bc1249624a8db862a775323a373ea81b80d34d16ee3e8706658cd9bc9314fec"},
            };
            static constexpr NativeResource original_float_uv[]{original[0],
                original[1],
                original[2],
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/a73b71c1-4133-6ce4-7ec0-a75bc7a2e32a",
                    "7f45e028bead0843d1c4f9332eda0c32c63a8df6975240afa8f2d82920cd5787"}};
            // 另一片元程序从 t33 读取相同字段，并保留同样的文件局部两端颜色及 Alpha 乘数。
            constexpr NativeResource alternate[]{
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/1834167549922280652",
                    "7c11627b7ee11c119d69282f5a775ee993919ef7cd3883280388a962a74bd5ae"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/16277885324273060704",
                    "bc0ce8e5dc6907cdc683698f08bc967780d9801ae5b70c5d72b2f634845d5c86"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/4b9114a9-076f-7478-5345-21aa5f0aedfb",
                    "e071e74f78bdb44c508aac67f10c54552284cac23b68174bd0a94ded6d653986"},
            };
            static constexpr NativeResource alternate_half_uv[]{alternate[0],
                alternate[1],
                alternate[2],
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/09c3ab4e-77be-b5b8-f841-146b72020642",
                    "696be77205ea82600542a622785ac3f05155ef4bf24f869670001d675b60890c"}};
            static constexpr NativeResource alternate_float_uv[]{alternate[0],
                alternate[1],
                alternate[2],
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/7c5098e1-38d1-503a-495b-07416a442a73",
                    "9e73325b4a170d4f38a807b32326c34306651ebe6dbbb38cb5cecfd522f54708"}};
            static constexpr NativeResource detailed_standard[]{alternate[0],
                alternate[1],
                alternate[2],
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/a080bc34-5b5f-d4e3-41b1-136924a7c091",
                    "9dbffa97df4517fb1353a038071e6024d67edec4bebb83c6c1725288ec516038"}};
            static constexpr NativeResource detailed_alternate[]{alternate[0],
                alternate[1],
                alternate[2],
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/3750c7f6-65bb-3d8b-4384-fa7816295a2e",
                    "cefcd3f836e4dbd32dd13f219c09905f3a2abcb1c987ea26d0f4868d155e47bc"}};
            static constexpr NativeResource detailed_with_direction[]{
                original[0], original[1], original[2], detailed_alternate[3]};
            constexpr NativePermutation variants[]{
                {0x41d71704a0ac1918, "0ea9f6f83459aeda4b76eb7891fe18171dc5af7ece89a399948ac03ea056cadf", original},
                {0xe49fd6012388682e, "95ba6a80d93e37b91cd8e3fb1d7495e455dccb09ce6e35ae2292069a384b7684", original},
                {0x8a0ab227b2f4713f, "3cc265b49039921cb8295f317244fb212a9ec0ef1c8aa680c9fc083a30bb9f4f", original},
                {0x95b554c5fddea44d,
                    "f06b75633652bb70f6c54e77e2bc23a5349d88f29bb88e3b66c70f538c82765a",
                    original_float_uv},
                {0x7913ecfc1239775e, "fa67adba40620199e0cd567d797182ea0481705f8ee96923b36469583f78a22d", original},
                {0x417828cc397a3d59,
                    "2613d167e18fbd7fc9f1b7e8a09d24a3235e359c4bc4a12948a1ca01cb075215",
                    alternate_half_uv},
                {0x57d7fb7ff1432f48,
                    "113a3b950441b06dc86b55e596c8aeb8b9cda4f02fdb82e69ae48dba73083b1a",
                    alternate_float_uv},
                {0xecefc78819a0407c,
                    "4d139308fb82c828dcd834c14680c9a921e32b91c84473aba43f733b6524f98b",
                    detailed_standard},
                {0xc64701a42b805e74,
                    "95536fdce2cfed1625f7108d735e7e013dfe0badfab56ffd4e664468370a5418",
                    detailed_alternate},
                {0xbc07b744d67a359a,
                    "06022cd517b82bd8a329f8f55be07c0d6a4ee1143b4b32d939aac24c0d62e47d",
                    detailed_with_direction},
            };
            constexpr NativeResource sources[]{{"native:frostbite:res:6a5be5db",
                                                   "expressionshader/bindingsignature/7474415705776073301",
                                                   "b088fc79799ae3957908f2fa053348755d1294ad7fcd92fd37ddd1b967824386"},
                {"native:frostbite:res:589bb36e",
                    "expressionshader/passbinding/12355601745",
                    "982771a37f517164e086fdb2054636c6b9d76ee10197b058fe35f5004812f5b8"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/873635316803841787",
                    "7ad35c8a0b46540fcb5d21d3f72d8b030b13022b774a31629d2e14eed75b1471"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/6037756176328689780",
                    "c4d90ad0470845f1cd8e557b177bbd9a7fd2b98c2f5ce45562c8f9b57cf5fc28"}};
            std::set<std::uint64_t> terminals;
            if (!verified_program(read,
                    owner,
                    key,
                    0x0e0f76171ce3ac90,
                    variants,
                    sources,
                    failure,
                    0,
                    nullptr,
                    nullptr,
                    &terminals)) {
                return false;
            }
            constexpr std::uint64_t float_uv[]{0xecefc78819a0407c, 0xc64701a42b805e74, 0xbc07b744d67a359a};
            const auto float_branches = std::ranges::count_if(terminals, [&](auto terminal) {
                return std::ranges::contains(float_uv, terminal);
            });
            if (float_branches != 0 && std::cmp_not_equal(float_branches, terminals.size())) {
                return unavailable_content(failure, "Frostbite hair has differing native UV routes");
            }
            constexpr std::uint64_t direction_branches[]{0x41d71704a0ac1918,
                0xe49fd6012388682e,
                0x8a0ab227b2f4713f,
                0x95b554c5fddea44d,
                0x7913ecfc1239775e,
                0xbc07b744d67a359a};
            const auto strand_branches = std::ranges::count_if(terminals, [&](auto terminal) {
                return std::ranges::contains(direction_branches, terminal);
            });
            bindings = {float_branches != 0,
                strand_branches != 0,
                strand_branches != 0 && std::cmp_equal(strand_branches, terminals.size())};
            return true;
        }

        /** @brief Set2 的实例首字由 LodIndexNode 按当前网格层级写入。 */
        bool hair_instance_tint(std::span<const DepotParameter> fields, std::uint32_t lod, HairInputs &inputs) {
            const auto enabled = parameter_bytes(fields, "7d166aaed99ffea24a4fc3a101804913", 4);
            if (enabled.empty()) {
                return false;
            }
            if (lod >= 2 || !little<std::uint32_t>(enabled, 0)) {
                return true;
            }
            inputs.third_color = parameter_floats(parameter_bytes(fields, "30757613da1ef41ff11af8250180b847", 12));
            inputs.third_color_cutoff =
                parameter_floats(parameter_bytes(fields, "423127739797e88cc1b1a0140180ca48", 4));
            if (inputs.third_color.empty() || inputs.third_color_cutoff.empty()) {
                return false;
            }
            inputs.third_color_cutoff.front() = 1.0f - inputs.third_color_cutoff.front();
            return true;
        }

        /** @brief 从原 AA146D0C 的 Set0 cb1[4].xyz 读取 t32.RG 参与的发丝方向偏移。 */
        std::vector<float> hair_strand_shift(std::span<const DepotParameter> fields) {
            constexpr std::string_view coefficients[]{"808aaf7aba0dc0f7c1b1a01401802a4e",
                "7616e7c8969b3e27c1b1a0140180c588",
                "1ccf48c3d315fa5dc1b1a0140180e805"};
            std::vector<float> shift;
            for (auto header : coefficients) {
                const auto value = parameter_floats(parameter_bytes(fields, header, 4));
                if (value.empty()) {
                    return {};
                }
                shift.push_back(value.front());
            }
            return shift;
        }

        /** @brief 核对屏蔽额外染色后的原生毛发底色，以及同一区段的深度覆盖分支。 */
        bool masked_hair_permutations(
            ContentRead &read, const asset::AssetRef &owner, std::uint64_t key, diagnostics::Failure &failure) {
            constexpr NativePermutation color_variants[]{
                {0x73a4ebacebd8d117, "ade62d106c4838ed5e08df3edb4dda7e207d559aaa771cb2978a1b79c679912a"},
                {0x50d1a315e5995e10, "221c59093fdd750c02809bf1dc9bc7c60ff6af9de2dd0213f9726381c37d99f3"}};
            constexpr NativeResource color_sources[]{
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/4693841511903422822",
                    "c568d530efc863eb2cc09b8ae2b120f1e86ccfe0e3a8e20ca15e2a10276dffe3"},
                {"native:frostbite:res:6a5be5db",
                    "expressionshader/bindingsignature/7474415705776073301",
                    "b088fc79799ae3957908f2fa053348755d1294ad7fcd92fd37ddd1b967824386"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/9242971064268272444",
                    "d3029a62c28c89a323d49e3166d5f86dba644600404098c5a5bbe28f27380ec1"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/e0110b7c-c5a1-156e-559e-ff3e44fb789a",
                    "2c254e6bb5b6f2bdd22182f9d24f23a525d2f80bef5cd0f30cd7479ce9525f69"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/31449374-679f-08ef-ecde-eb7b1d4697e9",
                    "2e6f2ef3b0edf8d73d15a6c77136f2f7791d9d18deb18cd35d5a653130472458"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/bb0067f0-51de-5a78-2a98-a19354615f57",
                    "e44060a0f7a3c5f7101b9cc7225eaedf8fc21ea06430082e15d0002e862cdfa4"}};
            constexpr NativePermutation depth_variants[]{
                {0x4ba0e4985ad34482, "52c6a777933d10d0a06de21a30e8ad30a645fc0c44fe04d5cc6f5fc345b0cfe1"},
                {0x7674512c1e770187, "d14d41ef0e533cb479d84c90c8a50a339f514a778576e5c0092da67e360ae782"}};
            constexpr NativeResource depth_sources[]{
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/5886534723760279323",
                    "acbf795bb7597e427c286d493e4fcdbddb444b05ceebfa2ddde6cf75acad6378"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/7262082589709678330",
                    "598c3caf7675aedb9062117e2134f4ef8ca3bb4fe8c401f112dca975ba63b237"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/900dad8e-8a66-94a9-7a45-55c3b92a4c97",
                    "c6999cf0dfed97c3a33eb9852ee09738f97507f12957048f45727034dc38fc0e"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/c45858ed-abcb-c9bb-c3ae-3811ad5cb687",
                    "79bb8c11255c3147361360cf92f17518a71f8eb7d6b15c582275f5ac7c1b7aed"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/86dc1524-3b2f-4338-493e-7b5568c53722",
                    "cc978f49051fe490501d9c253202047cb0440e27c7b5e101750a77cf49548f19"}};
            return verified_program(read, owner, key, 0x358a9d1d94f2824d, color_variants, color_sources, failure) &&
                verified_program(read, owner, key, 0x602e16aa6ff86201, depth_variants, depth_sources, failure);
        }

        asset::MaterialData hair_material(std::uint64_t key,
            std::uint32_t card,
            std::optional<std::uint32_t> strand_direction,
            HairInputs inputs,
            bool masked) {
            const bool strand_prepared = strand_direction && !inputs.strand_shift.empty();
            std::string_view support =
                "The authored instance LOD, tint and coverage use the verified constant SkyFadeSampler path. Native strand shading and frame mip bias remain unresolved.";
            if (masked) {
                support =
                    "The authored GBuffer color and original depth cutout are viewable. Native strand shading and frame mip bias remain unresolved.";
            } else if (strand_prepared) {
                support =
                    "The original t32 shift and both directional strand lobes use the three original skinned directions "
                    "and neutral forward-lighting constants. Active environment response, clustered lighting, "
                    "reflections, shadows and frame mip bias remain unresolved.";
            }
            auto data = color_material(key,
                masked ? "Frostbite masked hair card color" : "Frostbite hair card color and coverage",
                masked ? masked_hair_algorithm : hair_algorithm,
                support);
            if (strand_direction) {
                data.texture_slots.push_back({32, *strand_direction});
            }
            data.texture_slots.push_back({33, card});
            auto &instance = *data.adaptation->candidates.front().instance;
            instance.params.emplace("first_color", std::move(inputs.first_color));
            instance.params.emplace("second_color", std::move(inputs.second_color));
            instance.params.emplace("coverage_multiplier", std::move(inputs.coverage));
            if (!masked) {
                // 26763170: 未装配 Fog 的 SkyFadeSampler 初始曲线为零。
                instance.params.emplace("sky_fade", std::vector{1.0f});
            }
            if (!inputs.third_color.empty()) {
                instance.params.emplace("third_color", std::move(inputs.third_color));
                instance.params.emplace("third_color_cutoff", std::move(inputs.third_color_cutoff));
            }
            instance.textures.emplace("hair_card", material::TextureRef{card});
            if (strand_prepared) {
                instance.params.emplace("primary_strand_light", std::vector<std::uint32_t>{1});
                // hair_permutation 已核对带 t32 的 aa146d0c 排列及其原始前向 PassBinding。
                instance.params.emplace("neutral_secondary_strand_light", std::vector<std::uint32_t>{1});
                instance.params.emplace("strand_shift", std::move(inputs.strand_shift));
                instance.textures.emplace("strand_direction", material::TextureRef{*strand_direction});
            }
            return data;
        }

        /** @brief 眼睛原始颜色路径读取 t38、t40 及内侧法线纹理 t37 的 B 混合通道。 */
        struct EyeInputs {
            std::array<View, 3> textures;
            std::vector<float> sclera_color;
        };

        std::optional<EyeInputs> eye_inputs(std::span<const DepotParameter> fields) {
            const auto textured_iris = parameter_bytes(fields, "30614e1cfb2c4e4b4a4fc3a1018015fe", 4);
            if (textured_iris.empty() || little<std::uint32_t>(textured_iris, 0) != 1) {
                return {};
            }
            auto result = EyeInputs{{parameter_bytes(fields, "cd0c41d201834e913dd584cc01007003", 32),
                                        parameter_bytes(fields, "daa7ea9a684725f03dd584cc01001914", 32),
                                        parameter_bytes(fields, "44afe8fc27b3d0a63dd584cc01008c01", 32)},
                parameter_floats(parameter_bytes(fields, "18e6bd380aefc23af11af8250180fef4", 12))};
            if (result.sclera_color.empty() || std::ranges::any_of(result.textures, [](View view) {
                return view.empty();
            })) {
                return {};
            }
            return result;
        }

        bool eye_permutation(
            ContentRead &read, const asset::AssetRef &owner, std::uint64_t key, diagnostics::Failure &failure) {
            constexpr NativePermutation variants[]{
                {0xf8ea7d067a869603, "8460af8af90dd2d2c6574a0538326bdb9fd545ff0d52814d1700a6330ff860f7"},
                {0x82660b1c6c7252ad, "e50e42f79dbf51ffa1dc4be8c34d7a450437e9eaa783e4a4a18c42f65f9d77d8"},
            };
            constexpr NativeResource shared[]{
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/9737277142334088878",
                    "b467340bae9d99fa98fdb076d224835392a68bc62d074b2f921f6784c70e0fbf"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/7798027727957795673",
                    "c96c12abb1ae7f897a3aa0081929cacb454ca1dcddcb1a0d25b06d08d73e0fbe"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/16675664613015992706",
                    "5da0befa8546731273e5be520720baeb1e03d46e38caeaf2271432fb8de0a41f"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/5adc704f-87e2-d94a-f550-15e5c393309c",
                    "67e65b396c228be97494a4d96d4c22fa147fc70b253c890e6d1200996422a640"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/349230c4-e974-9423-2900-1947c6293949",
                    "9a279b53a640a33a24818f8e1e0e9ab9ccc1c1c8c83f9f025afc2223e9342d46"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/e4ae4e46-e206-7db6-8b26-5a392b00b61b",
                    "207f3e5542e6292a2846b4e85adcb77da1972af450f95c42ef984f3abaec7701"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/37743d80-a6d2-c2a6-b6ac-cd3df220892c",
                    "69ff6cb0d80f527d04eb7898db6010b3582be19d43a8a646c89a43aa0a8910a5"},
            };
            return verified_program(read, owner, key, 0x358a9d1d94f2824d, variants, shared, failure);
        }

        asset::MaterialData eye_material(
            std::uint64_t key, const std::array<std::uint32_t, 3> &images, std::vector<float> sclera_color) {
            auto data = color_material(key,
                "Frostbite iris and sclera color",
                eye_algorithm,
                "The original iris and sclera textures and blend channel are viewable. Native instance shading and view-dependent refraction remain unresolved.");
            auto &instance = *data.adaptation->candidates.front().instance;
            instance.params.emplace("sclera_color", std::move(sclera_color));
            constexpr std::string_view names[]{"iris", "sclera", "sclera_mask"};
            constexpr std::uint32_t registers[]{38, 40, 37};
            for (std::uint32_t i = 0; i < images.size(); ++i) {
                data.texture_slots.push_back({registers[i], images[i]});
                instance.textures.emplace(names[i], material::TextureRef{images[i]});
            }
            return data;
        }

        /** @brief ae11caf9 的三张原生图、作者染色及 t0 的原始参考亮度。 */
        struct TeethInputs {
            std::array<View, 3> textures;
            std::vector<float> tint, replacement;
            float color_scale;
            std::uint32_t replace;
        };

        std::optional<TeethInputs> teeth_inputs(std::span<const DepotParameter> fields) {
            const std::array textures{parameter_bytes(fields, "25e32bdac16553b33dd584cc010035ec", 32),
                parameter_bytes(fields, "6654b3e626fc97a63dd584cc010035ec", 32),
                parameter_bytes(fields, "026b03ba9bec30cd3dd584cc0100bb54", 32)};
            if (std::ranges::any_of(textures, [](View view) {
                return view.empty();
            })) {
                return {};
            }
            auto tint = parameter_floats(parameter_bytes(fields, "f93dc90dc41399e4f11af8250180c841", 12));
            auto replacement = parameter_floats(parameter_bytes(fields, "78a927d3e6b0ee87f11af82501803819", 12));
            const auto color_scale = parameter_floats(parameter_bytes(fields, "28a3d8eebc506710c1b1a0140180fcf3", 4));
            const auto replace = parameter_bytes(fields, "9e113b830aa63c1b4a4fc3a10180690b", 4);
            if (tint.empty() || replacement.empty() || color_scale.empty() || replace.empty()) {
                return {};
            }
            return TeethInputs{textures,
                std::move(tint),
                std::move(replacement),
                color_scale.front(),
                little<std::uint32_t>(replace, 0)};
        }

        bool teeth_permutation(
            ContentRead &read, const asset::AssetRef &owner, std::uint64_t key, diagnostics::Failure &failure) {
            constexpr NativePermutation variants[]{
                {0x681a79a036ea601b, "dfc10a9d937c1d4281f78cec0b0ee27563a0c79113bc8bb2169703bd469bb724"},
                {0xa590f6ec2e2e9ab3, "a852d478a8d5021af579bd5145072de943843dde99382fa8c97ef2fcd2e76273"},
            };
            constexpr NativeResource shared[]{
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/11025936613742298432",
                    "fe61b66eb829b20d67521cc8ee17e44446c33069b6e86b0b1bff71edd3840079"},
                {"native:frostbite:res:6a5be5db",
                    "expressionshader/bindingsignature/7474415705776073301",
                    "b088fc79799ae3957908f2fa053348755d1294ad7fcd92fd37ddd1b967824386"},
                {"native:frostbite:res:7d98f632",
                    "expressionshader/inputlayout/10790490814152037246",
                    "b5e7761cd07fe191838c1a07af25df90f047c0a9449cf37fd2a3501326d58257"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/1111151896775835550",
                    "c11a8686cd1def4a76b5578d63efe48b14b1af0358b0945898ba9b320a124454"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/873635316803841787",
                    "7ad35c8a0b46540fcb5d21d3f72d8b030b13022b774a31629d2e14eed75b1471"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/6223280912517578151",
                    "c11fb44d7313ef2586d25062efe308f91d2f169f2da200db15eb0ef6df563ed8"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/ae11caf9-90c3-d69f-af67-352f290c126e",
                    "4632d371d5f21d59a79134ffe8e983cf09e6215bb0cfc3d4c58ebb6f1a91c445"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/c3408ad9-5196-61fe-824a-c7fa5a953b64",
                    "15911643a75453e0299fb67ce33bb98ead6ce6fb4e0f4a3b76fa9f3eca1ffa50"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/45f44358-e814-2b8c-c9bf-4ef10701004e",
                    "700a9e661cb0e362a7df7554b81cd4d2d3cc84c003961db8073f228722ffa115"},
            };
            return verified_program(read, owner, key, 0x358a9d1d94f2824d, variants, shared, failure);
        }

        asset::MaterialData teeth_material(
            std::uint64_t key, TeethInputs source, const std::array<std::uint32_t, 3> &images, bool native_frame) {
            auto data = color_material(key,
                "Frostbite teeth color and normals",
                teeth_algorithm,
                "Original texture tint, normal, gloss and texture occlusion use the workbench lighting. "
                "Native subsurface transport, view-dependent specular visibility, and frame mip bias remain unresolved.");
            auto &instance = *data.adaptation->candidates.front().instance;
            instance.params.emplace("color_tint", std::move(source.tint));
            instance.params.emplace("replacement", std::move(source.replacement));
            instance.params.emplace("color_scale", std::vector<float>{source.color_scale});
            instance.params.emplace("replace_tint", std::vector<std::uint32_t>{source.replace});
            instance.params.emplace("native_frame", std::vector<std::uint32_t>{native_frame});
            constexpr std::string_view names[]{"surface_mask", "normal", "color_gloss"};
            for (std::uint32_t n = 0; n < images.size(); ++n) {
                data.texture_slots.push_back({32 + n, images[n]});
                instance.textures.emplace(names[n], material::TextureRef{images[n]});
            }
            data.base_color = images[2];
            return data;
        }

        /** @brief 参考面部姿态下 7adfbc07 的原生主表面纹理和基底法线、光泽增益。 */
        struct FaceSkinInputs {
            std::array<View, 2> textures;
            float normal_scale, gloss_scale;
        };

        std::optional<FaceSkinInputs> face_skin_inputs(std::span<const DepotParameter> fields) {
            const std::array textures{parameter_bytes(fields, "6654b3e626fc97a63dd584cc010035ec", 32),
                parameter_bytes(fields, "026b03ba9bec30cd3dd584cc0100bb54", 32)};
            const auto normal = parameter_floats(parameter_bytes(fields, "e6dd209937d95533c1b1a0140180d25e", 4));
            const auto gloss = parameter_floats(parameter_bytes(fields, "a6f308b3f99780efc1b1a0140180062c", 4));
            if (textures.front().empty() || textures.back().empty() || normal.empty() || gloss.empty()) {
                return {};
            }
            // 原始 b12 至 b171 的十组表情系数为零时，三次着色过渡保留 t46 与 t47。
            constexpr std::array<std::string_view, 10> expression_headers{"5366da110eb03422a5e1f2de01803c4f",
                "8ae8e7dd67223522a5e1f2de01803c4f",
                "eb8074c210213822a5e1f2de01803c4f",
                "948c08ac8e6e3922a5e1f2de01803c4f",
                "681a2c3e2c953a22a5e1f2de01803c4f",
                "93ed3f58ce4e3b22a5e1f2de01803c4f",
                "0b3db79d9a5b3c22a5e1f2de01803c4f",
                "5fc3903b87663d22a5e1f2de01803c4f",
                "2b567752014c3e22a5e1f2de01803c4f",
                "886992f0397e3f22a5e1f2de01803c4f"};
            if (std::ranges::any_of(expression_headers, [&](auto header) {
                const auto values = parameter_bytes(fields, header, 16);
                return values.empty() || std::ranges::any_of(values, [](auto byte) {
                    return byte != 0;
                });
            })) {
                return {};
            }
            // b240 与 b368 控制作者附加表面权重，匹配参考配置中的原始零值。
            constexpr std::array<std::string_view, 2> auxiliary{
                "6183eb464b096e69c1b1a0140180a0cb", "363ebd1b583fb7e8c1b1a014018045ea"};
            if (std::ranges::any_of(auxiliary, [&](auto header) {
                const auto value = parameter_floats(parameter_bytes(fields, header, 4));
                return value.empty() || value.front() != 0.0f;
            })) {
                return {};
            }
            return FaceSkinInputs{textures, normal.front(), gloss.front()};
        }

        bool face_skin_permutation(
            ContentRead &read, const asset::AssetRef &owner, std::uint64_t key, diagnostics::Failure &failure) {
            static constexpr NativeResource first_state[]{
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/17391040598985064167",
                    "b2cbd9154bc1477c659086320d034c24a162b0e6f08fedb2dab288391941293b"},
            };
            static constexpr NativeResource second_state[]{
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/12878272850117966593",
                    "bd25796df7bcca9aaf8f44ea90e2efdd592e1a17ab0b65cc75ec7d1002d4913d"},
            };
            constexpr NativePermutation variants[]{
                {0xcbcbea7606905f4d, "7a17ccd6e8d5a4ec9da3f57c24652f0468d107d9561784f063032b9b2a80c117", first_state},
                {0x2e3efba55d76a5c0, "1332c9fd60556fa1978d0163c6ef248dcca44a778b8407f404b8bbada6466310", first_state},
                {0xcf7958848f69b81c, "52abef8d5c0c6c5d810b3c0c5f39081885dae2650dd91ebbcd39c8b9d8a532d6", second_state},
                {0x6c791d54730a1868, "f8bdc337a1c33f710ded4503378c04e26855276b238366b532944cae2b9a92a7", second_state},
            };
            constexpr NativeResource shared[]{
                {"native:frostbite:res:6a5be5db",
                    "expressionshader/bindingsignature/7474415705776073301",
                    "b088fc79799ae3957908f2fa053348755d1294ad7fcd92fd37ddd1b967824386"},
                {"native:frostbite:res:7d98f632",
                    "expressionshader/inputlayout/10790490814152037246",
                    "b5e7761cd07fe191838c1a07af25df90f047c0a9449cf37fd2a3501326d58257"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/6693019346910511654",
                    "b136b7b030e38e964bf6e673f6557f721e4ba0043520bf0f578ff56d007d8d6e"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/873635316803841787",
                    "7ad35c8a0b46540fcb5d21d3f72d8b030b13022b774a31629d2e14eed75b1471"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/17261745283392195262",
                    "6b43a2375246f42e49208cb44129c63a973a6c8211d56cb29afc2d1c0a7f16a4"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/7adfbc07-9b19-ca1a-b1a2-13ef354af1c8",
                    "6fafff72545a39e507259d7d24366121f9388ff70188464c40a5c22fa4783d39"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/1e50b220-3426-0e3f-bd9b-e1062ead4319",
                    "dd38ad85186de141d9d9b35d0a6cb50ab3b0d922959e306b1e0708a501b966f6"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/10f6c746-8188-3a0f-086e-df563423e542",
                    "5b642fd9f2614988df2c4ae8046615d38cc2893b8177076cece8713c9a510229"},
            };
            return verified_program(read, owner, key, 0x358a9d1d94f2824d, variants, shared, failure);
        }

        asset::MaterialData face_skin_material(std::uint64_t key,
            const FaceSkinInputs &source,
            const std::array<std::uint32_t, 2> &images,
            bool native_frame) {
            auto data = color_material(key,
                "Frostbite face skin reference surface",
                face_skin_algorithm,
                "The original reference color, normals, gloss and texture occlusion use workbench lighting. "
                "Native facial animation, wetness overlays, subsurface and packed reflectance response remain unresolved.");
            auto &instance = *data.adaptation->candidates.front().instance;
            instance.params.emplace("surface_scale", std::vector<float>{source.normal_scale, source.gloss_scale});
            instance.params.emplace("native_frame", std::vector<std::uint32_t>{native_frame});
            data.texture_slots = {{46, images[0]}, {47, images[1]}};
            instance.textures.emplace("normal", material::TextureRef{images[0]});
            instance.textures.emplace("color_gloss", material::TextureRef{images[1]});
            data.base_color = images[1];
            return data;
        }

        /** @brief 84689a1a 的原始区域颜色、选择贴图、法线数组及作者光滑度。 */
        struct CharacterRegionInputs {
            std::array<View, 3> textures;
            std::vector<std::uint32_t> slices;
            std::vector<float> surface;
        };

        /** @brief 核验 84689a1a 静态参考状态的原生实例遮罩和局部偏移。 */
        bool character_region_static_masks(std::span<const DepotParameter> fields) {
            constexpr std::string_view zero_words[]{"aec4c04bd66d8d324a4fc3a101805e88",
                "2824bbaa0e31bb07c1b1a0140180db6b",
                "561bf3fcc071ee1ac1b1a0140180127a",
                "91b6fd301c1a1647c1b1a01401803720",
                "e3f93ada058d6a48c1b1a01401802854",
                "1e7b0f4d98403d4cc1b1a0140180b0e4",
                "5b28a9756558604e4a4fc3a1018029b0",
                "b3b7820f5dcc614e4a4fc3a1018029b0",
                "82a1d9e106b0624e4a4fc3a1018029b0",
                "54d510a891f0634e4a4fc3a1018029b0",
                "98927be9b09b9f55c1b1a0140180aee4",
                "244ec1e717448158c1b1a01401809a46",
                "08032a5679a7f773c1b1a0140180138e",
                "a474ef85af5c6089c1b1a0140180166f",
                "7175e837f2133999c1b1a0140180b49d",
                "2153a8ef25ab10a74a4fc3a101802ece",
                "cd9423102c0854aac1b1a0140180d4e8",
                "9df03affc78b88aac1b1a01401804503",
                "5cb80e2d2fe528adc1b1a0140180ace4",
                "526190ed7db012b2c1b1a0140180512c",
                "d011bd2fe9b49bc3c1b1a0140180b69d",
                "8fe92614d52305cdc1b1a0140180711a",
                "3f389b6d01f42cfac1b1a0140180b09d"};
            const auto zero = [&](std::string_view header, std::uint32_t size) {
                const auto value = parameter_bytes(fields, header, size);
                return !value.empty() && std::ranges::all_of(value, [](auto byte) {
                    return byte == 0;
                });
            };
            return std::ranges::all_of(zero_words,
                       [&](auto header) {
                return zero(header, 4);
            }) &&
                zero("d654b0b391125e27a5e1f2de0180826c", 16);
        }

        std::optional<CharacterRegionInputs> character_region_inputs(std::span<const DepotParameter> fields) {
            const auto use_region = parameter_bytes(fields, "8c35ecc4486a02d34a4fc3a10180cec4", 4);
            if (use_region.empty() || little<std::uint32_t>(use_region, 0) != 1 ||
                !character_region_static_masks(fields)) {
                return {};
            }
            const std::array textures{parameter_bytes(fields, "adcac1df200c91fd3dd584cc01009ce9", 32),
                parameter_bytes(fields, "65d0cd4f419359f23dd584cc0100dbe9", 32),
                parameter_bytes(fields, "09809dafdefa4b5e3dd584cc0100eb57", 32)};
            if (std::ranges::any_of(textures, [](View value) {
                return value.empty();
            })) {
                return {};
            }

            CharacterRegionInputs result{textures, {}, {}};
            for (const auto header : {"47424eade283327332117934018001c2",
                     "4b251cbe84ee337332117934018001c2",
                     "165f84dcfc62307332117934018001c2"}) {
                const auto word = parameter_bytes(fields, header, 4);
                if (word.empty()) {
                    return {};
                }
                result.slices.push_back(little<std::uint32_t>(word, 0));
            }
            result.slices.push_back(3);
            for (const auto header : {"c2ed38de10696a77c1b1a01401803590", "7784c90c6ce80a91c1b1a0140180affd"}) {
                const auto value = parameter_floats(parameter_bytes(fields, header, 4));
                if (value.empty()) {
                    return {};
                }
                result.surface.push_back(value.front());
            }
            return result;
        }

        /** @brief b1+24 和四个实例选择均为零时，原始颜色、法线输入和光滑度来源走局部常量分支。
         *  @note 同时核验环境叠加的作者遮罩。实际参考骨架和局部高度在顶点准备时核验。
         */
        bool character_nonregional_inputs(std::span<const DepotParameter> fields) {
            const auto region = parameter_bytes(fields, "8c35ecc4486a02d34a4fc3a10180cec4", 4);
            const auto overlay = parameter_bytes(fields, "fbfa138d6ff5d4a44a4fc3a101804c5d", 4);
            const auto visibility = parameter_bytes(fields, "e9dcf40827c50adc4a4fc3a10180f034", 4);
            const auto output_mode = parameter_bytes(fields, "84829305f1bc27f3321179340180e926", 4);
            return !region.empty() && little<std::uint32_t>(region, 0) == 0 && !overlay.empty() &&
                little<std::uint32_t>(overlay, 0) == 1 && !visibility.empty() &&
                little<std::uint32_t>(visibility, 0) == 0 && !output_mode.empty() &&
                little<std::uint32_t>(output_mode, 0) == 0 && character_region_static_masks(fields);
        }

        /** @brief 84689a1a 按 Color0.B 读取的四组选项。原始 Set1/Set2 与 SPO 使用相同的完整参数标识。 */
        struct CharacterPatchBinding {
            std::string_view enabled, color, normal;
            std::string_view color_texture, normal_texture;
            std::uint32_t color_slot, normal_slot;
        };
        constexpr CharacterPatchBinding character_patch_bindings[]{
            {"b3b7820f5dcc614e4a4fc3a1018029b0",
                "3feadd523507b4583dd584cc0100d385",
                "102f3160edb44b593dd584cc0100d385",
                "morale_color",
                "morale_normal",
                9,
                8},
            {"5b28a9756558604e4a4fc3a1018029b0",
                "dbc0eb37e2a955f53dd584cc0100d485",
                "582982c517f1aaf53dd584cc0100d485",
                "class_color",
                "class_normal",
                7,
                4},
            {"54d510a891f0634e4a4fc3a1018029b0",
                "81b913cf02c476713dd584cc0100d485",
                "88f5b213a1b609713dd584cc0100d485",
                "faction_color",
                "faction_normal",
                6,
                3},
            {"82a1d9e106b0624e4a4fc3a1018029b0",
                "395439f36eaa17cc3dd584cc0100d185",
                "9b0bfb6b9b0568cd3dd584cc0100d185",
                "platoon_color",
                "platoon_normal",
                5,
                2},
        };

        bool character_region_permutation(ContentRead &read,
            const asset::AssetRef &owner,
            std::uint64_t key,
            diagnostics::Failure &failure,
            bool nonregional = false) {
            constexpr NativePermutation variants[]{
                {0x26ec3fcaf99a6d9d, "e839e4de227882c6e2750add450604d7394172416e2f38cca0901c15f4a8f22c"},
                {0xb8179033d0c0c96e, "07c65fcd7b17044c8e697acd3cf8469399f2a2bb14a23ea3ede275857442238a"},
                {0x976bc7283d263477, "179883d780836a1de16445ce6f617570d467629eb6ec5c284055c1b580637f58"},
            };
            static constexpr NativeResource original_layout[]{
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/12571502029821080098",
                    "815231209e9c6351d5275bde61b248e657060aaab2fbe1a71893652660244336"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/14634799749524651370",
                    "45ca30dd5512d55356c0de74465b2dba096095fa6bbde8652dbf0855f003d1c5"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/84689a1a-2257-0c1e-d1b6-2ab72551add2",
                    "fb56ec6ddbe42f2f5b807e8e9b133774cd42c8bb0c0998b370a4e6e78a93d162"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/f4efa0c2-fdaa-691b-433e-f52114579357",
                    "17eb9516dfea4a0acf1d29ee54500f302d34c422a43fb8ceafe14e0ea000d50f"},
            };
            static constexpr NativeResource patch_vertex{"native:frostbite:res:0e2b02f7",
                "shaders/bytecode/58d52b74-b562-efd0-4c97-b304c4a827f2",
                "cc03d71051310a96ecfc1bd72f0eb4617b2912082fe24a7d2bc2b76fd707d754"};
            static constexpr NativeResource dual_uv_layout{"native:frostbite:res:7d98f632",
                "expressionshader/inputlayout/10790490811945521139",
                "cd3ac45eb4ca09bf4087e97d943472e51035dc4f379ded986e0b3cc259051876"};
            static constexpr NativeResource dual_uv_vertex{"native:frostbite:res:0e2b02f7",
                "shaders/bytecode/2ec27da3-bc3a-b659-781d-4635d57fd1b0",
                "f3aa7af0b950ef796f6b2506ac93ae5581288d3410bb5a143d2e7bf63ed69f72"};
            constexpr NativeResource shared[]{
                {"native:frostbite:res:7d98f632",
                    "expressionshader/inputlayout/10790490811521236243",
                    "fdee64a49b6ed219de5a6b6603932b4a3456ec272e5e65ef494801cf10008da0"},
                {"native:frostbite:res:6a5be5db",
                    "expressionshader/bindingsignature/7474415705776073301",
                    "b088fc79799ae3957908f2fa053348755d1294ad7fcd92fd37ddd1b967824386"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/519193403101141934",
                    "a36c657e0b6dcad6b1fe7309a858eba4074f1500d481f9bdb6711fca6891d975"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/11456225366959407416",
                    "455559e4d99b0d0331f6b85a86b107cf5d497b78758e5394bfca34bcdcd06ed1"},
                {"native:frostbite:res:f434940d",
                    "common/shaders/shaderparametercollection/character/spc_character",
                    "e3efe045899f8bb633f237a1c6b16425d92727cc0a8cee6188d949ccae398684"},
                {depot_type,
                    "shaderblockdepot_spc_e346f018-e892-4668-a81a-373e2f06f50a",
                    "a66ceb9af2183dab1697145ad6b0d305468ec0de222c02a7d89a172194a3d598"},
            };
            if (!nonregional) {
                constexpr NativeResource regional_sources[]{original_layout[0],
                    original_layout[1],
                    original_layout[2],
                    original_layout[3],
                    dual_uv_layout,
                    dual_uv_vertex,
                    patch_vertex,
                    shared[0],
                    shared[1],
                    shared[2],
                    shared[3],
                    shared[4],
                    shared[5]};
                return verified_program(read, owner, key, 0x358a9d1d94f2824d, variants, regional_sources, failure);
            }
            // 283eaec5 与 84689a1a 只在 t0 实例字段的映射偏移上不同。
            // 先按各自原始终端核验 VS、PS、Set2 和根绑定，随后复用同一个局部算法。
            static constexpr NativeResource alternate_layout[]{
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/15377493432928522675",
                    "ad328cdcf180a4fab23965862c2a253229f41cd480216f1450a1fbd238d4cb08"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/8997326853215342384",
                    "099ecd69e605b0cbd96dabf04b33a8cee115b876987358231135940afbf09057"},
                {"native:frostbite:res:a8957ed6",
                    "expressionshader/rootslotinitdata/8920211797470387916",
                    "731836ff60ac587297b571018651555d24bd438f069341caa83411b17edc0c57"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/283eaec5-8446-17a6-589e-7e99b2b7e97e",
                    "863cc339c44cb1f57313871f53c12044f0d0345992ce171726835342bbdf8fa9"},
            };
            static constexpr NativeResource four_weight_vertex[]{
                alternate_layout[0],
                alternate_layout[1],
                alternate_layout[2],
                alternate_layout[3],
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/7627a63b-a7b2-8627-cd70-9151edfeaded",
                    "7eee2cdeacc72c9da68ff953d65f01a2278a7f3f6be6c6365f3161cea97a8ed6"},
            };
            static constexpr NativeResource eight_weight_vertex[]{
                alternate_layout[0],
                alternate_layout[1],
                alternate_layout[2],
                alternate_layout[3],
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/eb439908-2441-9e1d-5d23-41acaa13fdaf",
                    "a742732478f3d142c4bf621a0493a1b11130d0e45ddf049722f7f0d4ff0613fe"},
            };
            static constexpr NativeResource nonregional_patch_layout[]{
                original_layout[0],
                original_layout[1],
                original_layout[2],
                patch_vertex,
            };
            // 此 VS 在同一实例偏移解出 t13 UV0 与 t18 Color0，非区域徽章只使用第一组 UV。
            static constexpr NativeResource nonregional_dual_uv_layout[]{
                original_layout[0], original_layout[1], original_layout[2], dual_uv_layout, dual_uv_vertex};
            constexpr NativePermutation alternate_variants[]{
                {variants[0].key, variants[0].sha256, original_layout},
                {variants[1].key, variants[1].sha256, nonregional_dual_uv_layout},
                {variants[2].key, variants[2].sha256, nonregional_patch_layout},
                {0x8ae3d17d124a70ca,
                    "37763558c38a03b87a2356cd1110d30fada9974a1a4d5eacb0de7eff72ca3b0a",
                    four_weight_vertex},
                {0x1b9f7efdcc8ea2cf,
                    "93474e5081352705ef766ff10a07a5b173d7e1cfb89d07fcedaadd2e6a6e4a3c",
                    eight_weight_vertex},
            };
            constexpr NativeResource nonregional_sources[]{shared[0],
                shared[1],
                shared[2],
                shared[3],
                shared[4],
                shared[5],
                {"native:frostbite:res:589bb36e",
                    "expressionshader/passbinding/8213971517",
                    "c46d777d2942ff40b8ed3a53ac3558e2967adab574f92395b719ce6f97f3fab3"}};
            return verified_program(
                read, owner, key, 0x358a9d1d94f2824d, alternate_variants, nonregional_sources, failure);
        }

        asset::MaterialData character_region_material(std::uint64_t key,
            CharacterRegionInputs source,
            const std::array<std::uint32_t, 3> &images,
            bool native_frame) {
            auto data = color_material(key,
                "Frostbite character region surface",
                character_region_surface_algorithm,
                "Original regional color, tangent normals, and gloss use workbench lighting. "
                "Native emissive response, directional visibility, anisotropy, sampler filtering, frame mip bias, "
                "and environmental overrides remain unresolved.");
            auto &instance = *data.adaptation->candidates.front().instance;
            instance.params.emplace("region_slices", std::move(source.slices));
            instance.params.emplace("surface_scale", std::move(source.surface));
            instance.params.emplace("native_frame", std::vector<std::uint32_t>{native_frame});
            constexpr std::string_view names[]{"color", "regions", "normal_layers"};
            for (std::uint32_t index = 0; index < images.size(); ++index) {
                data.texture_slots.push_back({33 + index, images[index]});
                instance.textures.emplace(names[index], material::TextureRef{images[index]});
            }
            data.base_color = images.front();
            return data;
        }

        /** @brief 静态作者配置关闭贴图选择时，保留原始切线空间常量与局部粗糙度。 */
        asset::MaterialData character_nonregional_material(std::uint64_t key, bool native_frame) {
            auto data = color_material(key,
                "Frostbite character non-regional surface",
                character_nonregional_surface_algorithm,
                "Original constant diffuse, tangent-space normal and smoothness use workbench lighting. "
                "Native frame-driven emission and directional visibility remain unresolved.");
            auto &instance = *data.adaptation->candidates.front().instance;
            instance.params.emplace("native_frame", std::vector<std::uint32_t>{native_frame});
            return data;
        }

        /** @brief d1c72b5e 参考姿态使用的原始染色输入和主表面图像。 */
        struct CharacterTintedInputs {
            std::array<View, 3> textures;
            std::vector<float> tint, tint_release;
            std::uint32_t uniform_mask;
        };

        std::optional<CharacterTintedInputs> character_tinted_inputs(std::span<const DepotParameter> fields) {
            const auto uniform_mask = parameter_bytes(fields, "8e44007fac08dbf94a4fc3a1018065d6", 4);
            const auto layers = parameter_bytes(fields, "fbfa138d6ff5d4a44a4fc3a101804c5d", 4);
            if (uniform_mask.empty() || layers.empty() || little<std::uint32_t>(layers, 0) != 1) {
                return {};
            }
            const std::array textures{parameter_bytes(fields, "026b03ba9bec30cd3dd584cc0100bb54", 32),
                parameter_bytes(fields, "6654b3e626fc97a63dd584cc010035ec", 32),
                parameter_bytes(fields, "25e32bdac16553b33dd584cc010035ec", 32)};
            if (std::ranges::any_of(textures, [](View value) {
                return value.empty();
            })) {
                return {};
            }

            // 参考姿态的局部高度与这些作者零值共同关闭三路覆盖及全局颜色的局部权重。
            constexpr std::string_view zero_words[]{"aec4c04bd66d8d324a4fc3a101805e88",
                "2824bbaa0e31bb07c1b1a0140180db6b",
                "561bf3fcc071ee1ac1b1a0140180127a",
                "91b6fd301c1a1647c1b1a01401803720",
                "e3f93ada058d6a48c1b1a01401802854",
                "1e7b0f4d98403d4cc1b1a0140180b0e4",
                "342f4b6f352e874f321179340180a7f7",
                "98927be9b09b9f55c1b1a0140180aee4",
                "244ec1e717448158c1b1a01401809a46",
                "08032a5679a7f773c1b1a0140180138e",
                "a474ef85af5c6089c1b1a0140180166f",
                "7175e837f2133999c1b1a0140180b49d",
                "cd9423102c0854aac1b1a0140180d4e8",
                "9df03affc78b88aac1b1a01401804503",
                "5cb80e2d2fe528adc1b1a0140180ace4",
                "526190ed7db012b2c1b1a0140180512c",
                "d011bd2fe9b49bc3c1b1a0140180b69d",
                "8fe92614d52305cdc1b1a0140180711a",
                "e9dcf40827c50adc4a4fc3a10180f034",
                "3f389b6d01f42cfac1b1a0140180b09d"};
            const auto zero = [&](std::string_view header, std::uint32_t size) {
                const auto value = parameter_bytes(fields, header, size);
                return !value.empty() && std::ranges::all_of(value, [](auto byte) {
                    return byte == 0;
                });
            };
            if (!std::ranges::all_of(zero_words,
                    [&](auto header) {
                return zero(header, 4);
            }) ||
                !zero("d654b0b391125e27a5e1f2de0180826c", 16)) {
                return {};
            }
            auto tint = parameter_floats(parameter_bytes(fields, "cfb87e0c0b9a0279f11af82501809142", 12));
            auto release = parameter_floats(parameter_bytes(fields, "59babfd57ff2956bc1b1a0140180ff94", 4));
            if (tint.empty() || release.empty() || release.front() < 0.0f || release.front() > 1.0f) {
                return {};
            }
            return CharacterTintedInputs{
                textures, std::move(tint), std::move(release), little<std::uint32_t>(uniform_mask, 0)};
        }

        bool character_tinted_permutation(
            ContentRead &read, const asset::AssetRef &owner, std::uint64_t key, diagnostics::Failure &failure) {
            constexpr NativePermutation variants[]{
                {0x232e06b036972a17, "1a73d8f390ecd0d89a3e64e520655ec6a32024e30269a3aca0b35bf6822ea8b8"},
                {0x6a236fce7213601a, "d520b1212624ea5942d7d08fba57b74b5f99eec904f736ac02624a6d6f10486d"},
                {0x5465d8332fce0848, "5446ae3be5ba14f8541d2e988e0dc610f3fd41e2d3820522464b734bc81bff40"},
            };
            constexpr NativeResource sources[]{
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/9278779971365420005",
                    "2b991d9c444ba50c9591e5c25607593a5b7b5ad567a836003e88584b7790c570"},
                {"native:frostbite:res:7d98f632",
                    "expressionshader/inputlayout/10790490811521236243",
                    "fdee64a49b6ed219de5a6b6603932b4a3456ec272e5e65ef494801cf10008da0"},
                {"native:frostbite:res:6a5be5db",
                    "expressionshader/bindingsignature/7474415705776073301",
                    "b088fc79799ae3957908f2fa053348755d1294ad7fcd92fd37ddd1b967824386"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/17283944965846873479",
                    "598631fcc07e8dafaad612a3be7901614a4ff552cc39db333e623cd4dae15be7"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/873635316803841787",
                    "7ad35c8a0b46540fcb5d21d3f72d8b030b13022b774a31629d2e14eed75b1471"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/14391435526910136916",
                    "a7e712944737c685e8440507ba2309f1f66a46abbe6863483659ab6afb1b8e1b"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/d1c72b5e-7ae6-9162-f91a-d6f7d965c15a",
                    "6e46b76289f50b32cf6e8cfc5765e4d18feb3d88c9bab658ac12281bdf7c805b"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/750257b6-2eac-3881-4b63-b4d666788a22",
                    "2f0e859d4e12337f1deb87a8bc18a83527e950409a13d18082f968f95fa42128"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/7f1af7cc-60f6-7ed9-c02b-ade2fe768235",
                    "00f1b002f174caaf0c77c3f1facd002db6feba63c94526aaa525f396bfb18cea"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/1c62b5aa-b970-08a3-ca63-c6310d561738",
                    "87c37148425f56a6ae81adb3b132a65850bbb926e156fcd053f00757870bb0d0"},
                {"native:frostbite:res:f434940d",
                    "common/shaders/shaderparametercollection/character/spc_character",
                    "e3efe045899f8bb633f237a1c6b16425d92727cc0a8cee6188d949ccae398684"},
                {depot_type,
                    "shaderblockdepot_spc_e346f018-e892-4668-a81a-373e2f06f50a",
                    "a66ceb9af2183dab1697145ad6b0d305468ec0de222c02a7d89a172194a3d598"},
            };
            return verified_program(read, owner, key, 0x9aa440ed54361fc0, variants, sources, failure);
        }

        asset::MaterialData character_tinted_material(std::uint64_t key,
            CharacterTintedInputs source,
            const std::array<std::uint32_t, 3> &images,
            bool native_frame) {
            auto data = color_material(key,
                "Frostbite character tinted surface",
                character_tinted_surface_algorithm,
                "Original authored tint, color, smoothness, tangent normals and source occlusion use the verified "
                "reference pose. Native dynamic overlays, emissive and directional visibility, anisotropy and frame "
                "mip bias remain unresolved.");
            auto &instance = *data.adaptation->candidates.front().instance;
            instance.params.emplace("tint", std::move(source.tint));
            instance.params.emplace("tint_release", std::move(source.tint_release));
            instance.params.emplace("uniform_mask", std::vector{source.uniform_mask});
            instance.params.emplace("native_frame", std::vector<std::uint32_t>{native_frame});
            constexpr std::array registers{39u, 38u, 32u};
            constexpr std::array names{"color", "normal_ao", "tint_mask"};
            for (std::size_t index = 0; index < images.size(); ++index) {
                data.texture_slots.push_back({registers[index], images[index]});
                instance.textures.emplace(names[index], material::TextureRef{images[index]});
            }
            data.base_color = images.front();
            return data;
        }

        /** @brief 原始角色主表面及其八组细节法线层号。 */
        struct CharacterDetailInputs {
            std::array<View, 4> textures;
            std::array<std::uint32_t, 8> slices{};
            std::vector<float> detail_scale;
            bool alpha_metalness = false;
        };

        std::optional<CharacterDetailInputs> character_detail_inputs(std::span<const DepotParameter> fields) {
            CharacterDetailInputs result;
            result.textures = {parameter_bytes(fields, "026b03ba9bec30cd3dd584cc0100bb54", 32),
                parameter_bytes(fields, "c4bc4a825e578ca63dd584cc010035ec", 32),
                parameter_bytes(fields, "09809dafdefa4b5e3dd584cc0100eb57", 32),
                parameter_bytes(fields, "65d0cd4f419359f23dd584cc0100dbe9", 32)};
            if (std::ranges::any_of(result.textures, [](View value) {
                return value.empty();
            })) {
                return {};
            }

            // 原始 t0 作者零值与已核验的参考局部高度共同令 %545、%713、%861、%1008 为零。
            constexpr std::string_view zero_words[]{"aec4c04bd66d8d324a4fc3a101805e88",
                "2824bbaa0e31bb07c1b1a0140180db6b",
                "561bf3fcc071ee1ac1b1a0140180127a",
                "91b6fd301c1a1647c1b1a01401803720",
                "e3f93ada058d6a48c1b1a01401802854",
                "1e7b0f4d98403d4cc1b1a0140180b0e4",
                "98927be9b09b9f55c1b1a0140180aee4",
                "244ec1e717448158c1b1a01401809a46",
                "7175e837f2133999c1b1a0140180b49d",
                "2153a8ef25ab10a74a4fc3a101802ece",
                "cd9423102c0854aac1b1a0140180d4e8",
                "9df03affc78b88aac1b1a01401804503",
                "5cb80e2d2fe528adc1b1a0140180ace4",
                "526190ed7db012b2c1b1a0140180512c",
                "d011bd2fe9b49bc3c1b1a0140180b69d",
                "8fe92614d52305cdc1b1a0140180711a",
                "e9dcf40827c50adc4a4fc3a10180f034",
                "fc68f07cb12189ed4a4fc3a101805771",
                "3f389b6d01f42cfac1b1a0140180b09d"};
            const auto zero = [&](std::string_view header, std::uint32_t size) {
                const auto value = parameter_bytes(fields, header, size);
                return !value.empty() && std::ranges::all_of(value, [](auto byte) {
                    return byte == 0;
                });
            };
            if (!std::ranges::all_of(zero_words,
                    [&](auto header) {
                return zero(header, 4);
            }) ||
                !zero("d654b0b391125e27a5e1f2de0180826c", 16)) {
                return {};
            }

            constexpr std::string_view slice_fields[]{"ff767d6f26913dd63211793401809d29",
                "9da7c226eeb33cd63211793401809d29",
                "fc23ef1709fd3fd63211793401809d29",
                "0b05e66aefdf3ed63211793401809d29",
                "dce696e7412239d63211793401809d29",
                "d1cd1956411a38d63211793401809d29",
                "4c6d3807ce2b3bd63211793401809d29",
                "79f27c20a5ce3ad63211793401809d29"};
            for (std::size_t index = 0; index < result.slices.size(); ++index) {
                const auto word = parameter_bytes(fields, slice_fields[index], 4);
                if (word.empty()) {
                    return {};
                }
                result.slices[index] = little<std::uint32_t>(word, 0);
            }
            result.detail_scale = parameter_floats(parameter_bytes(fields, "26efb6152016c534c1b1a01401801a0f", 4));
            if (result.detail_scale.empty() || !(result.detail_scale.front() > 0)) {
                return {};
            }
            return result;
        }

        bool character_detail_permutation(ContentRead &read,
            const asset::AssetRef &owner,
            std::uint64_t key,
            bool &selected,
            diagnostics::Failure &failure) {
            constexpr NativePermutation variants[]{
                {0x248f74d0e559e94d, "31eeb394a35993cf7ca9b2195fe130da0fc24e7a3b87614f27165f1e06bb0bd0"},
                {0x2107b05cfe93101d, "6a0641d0e82308dbd8e10ab43e651a386f06ec6e346c7bd7fffbbbeab855ea9f"},
                {0x69edb6b4a6a7dbd1, "65d9ec761d308fd971438937719aa4c31152a4c69fb89fb878186c08558c1447"},
            };
            constexpr NativeResource sources[]{
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/1924416294448237333",
                    "ee46764b7a6387bcb0abb06f4515cccb6ae3157d9ee68b30d15fe1bba09bf630"},
                {"native:frostbite:res:7d98f632",
                    "expressionshader/inputlayout/10790490811945521139",
                    "cd3ac45eb4ca09bf4087e97d943472e51035dc4f379ded986e0b3cc259051876"},
                {"native:frostbite:res:7d98f632",
                    "expressionshader/inputlayout/10790490811521236243",
                    "fdee64a49b6ed219de5a6b6603932b4a3456ec272e5e65ef494801cf10008da0"},
                {"native:frostbite:res:6a5be5db",
                    "expressionshader/bindingsignature/7474415705776073301",
                    "b088fc79799ae3957908f2fa053348755d1294ad7fcd92fd37ddd1b967824386"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/6618147062169185031",
                    "1fc7c3e7ad307fcaae897b54f31bd81731d2e3cd4a3678b860630ba659accfcb"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/48794438107141820",
                    "92e36306ec0ac2d09365508b834662a715adfda557efbe3aeb6372877e389c47"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/9993754126708979702",
                    "b71d2eac15252c5467f09e4254d1546f88937b5abe28c0bcaa446513fba6a486"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/9a344f41-9f6e-5088-f713-e14ca7222305",
                    "98b45a249e378dc6d79b46c6d50a6646275b9da2bb659bb336c173b588e6d916"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/ad7511ae-9de0-8fd7-2d25-767431176a5c",
                    "d0c9cd718aa5921036f1627c42e73c35d930ec6352f3050bc6981fd5f2104f0d"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/327eda5d-04fd-b9c9-44aa-6462d3574bcd",
                    "cdf1e916b29104d003cc719179827f729a9a42241174dee931b1690fa4f98c47"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/16cfbeec-663c-4061-5565-43ae1ac392c9",
                    "1145afcf33e27cb9f92cb7db49d37dffb8024f08f6d2051565eb44bdb964e453"},
                {"native:frostbite:res:f434940d",
                    "common/shaders/shaderparametercollection/character/spc_character",
                    "e3efe045899f8bb633f237a1c6b16425d92727cc0a8cee6188d949ccae398684"},
                {depot_type,
                    "shaderblockdepot_spc_e346f018-e892-4668-a81a-373e2f06f50a",
                    "a66ceb9af2183dab1697145ad6b0d305468ec0de222c02a7d89a172194a3d598"},
            };
            return verified_program(
                read, owner, key, 0x9aa440ed54361fc0, variants, sources, failure, 0, nullptr, &selected);
        }

        /** @brief 核验 5b283a8a 排列。原始延迟光照使用 t39.a 分配漫反射与镜面反射。 */
        bool character_alpha_metalness_permutation(ContentRead &read,
            const asset::AssetRef &owner,
            std::uint64_t key,
            bool &selected,
            diagnostics::Failure &failure) {
            constexpr NativeResource reference_vertices[]{
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/98ab57b7-e992-aa3b-c25a-78832b7669a4",
                    "f8d756b7b61dfc6945ee7075d185d97284d5ccf5981610daa6e27605698d6982"},
            };
            constexpr NativeResource alternate_vertices[]{
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/b3f42b96-b27c-5bed-cf36-ee49853860e0",
                    "4e49ea0fe8bc0e9d7822f1cdd90e9d52811e7f664112248dd0574f01c55b64fd"},
            };
            const NativePermutation variants[]{
                {0x3908f3d39b37f1e5,
                    "7e9445f5711a5d981f356b184c956645a289e1e7fdc8160df932082d4e6debf0",
                    reference_vertices},
                {0x971bb346e60770e1,
                    "22cbbaf5a08f2aaa428990dc61745f77f1ec71bda750406e0d962238cde08d1f",
                    alternate_vertices},
            };
            constexpr NativeResource sources[]{
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/15019299472181303092",
                    "769ecb551e4bc0fa8ad9053dbc15639ffa43ea3816ea979dd32c23a10f40faf1"},
                {"native:frostbite:res:7d98f632",
                    "expressionshader/inputlayout/10790490811945521139",
                    "cd3ac45eb4ca09bf4087e97d943472e51035dc4f379ded986e0b3cc259051876"},
                {"native:frostbite:res:6a5be5db",
                    "expressionshader/bindingsignature/7474415705776073301",
                    "b088fc79799ae3957908f2fa053348755d1294ad7fcd92fd37ddd1b967824386"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/6618147062169185031",
                    "1fc7c3e7ad307fcaae897b54f31bd81731d2e3cd4a3678b860630ba659accfcb"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/17866101826804321404",
                    "27401b25c17490c59f6d53ec653467d8f030054692743b4810987bc946d5b459"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/894551715856838116",
                    "3bc965a12af9acbe5979d49b0ef5a5277061a2e1416a7c5f9152da8102b636ff"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/5b283a8a-7f7e-c415-2c1f-06e832012c70",
                    "6b1808bc3b5451f25c05a7bf7877f7944aab2b91030edf7f71a2750c7195a4ac"},
                {"native:frostbite:res:f434940d",
                    "common/shaders/shaderparametercollection/character/spc_character",
                    "e3efe045899f8bb633f237a1c6b16425d92727cc0a8cee6188d949ccae398684"},
                {depot_type,
                    "shaderblockdepot_spc_e346f018-e892-4668-a81a-373e2f06f50a",
                    "a66ceb9af2183dab1697145ad6b0d305468ec0de222c02a7d89a172194a3d598"},
            };
            return verified_program(
                read, owner, key, 0x9aa440ed54361fc0, variants, sources, failure, 0, nullptr, &selected);
        }

        asset::MaterialData character_detail_material(std::uint64_t key,
            CharacterDetailInputs source,
            const std::array<std::uint32_t, 4> &images,
            bool native_frame) {
            auto data = color_material(key,
                "Frostbite character detail surface",
                character_detail_surface_algorithm,
                source.alpha_metalness
                    ? "Original color, main and array detail tangent normals, detail smoothness and metalness are "
                      "evaluated in the reference pose. Runtime overlays, native emissive, directional visibility, "
                      "anisotropy and frame mip bias remain unresolved."
                    : "Original color, main and array detail tangent normals, detail smoothness and source occlusion are "
                      "evaluated in the reference pose. Runtime overlays, packed deferred channels, native emissive, "
                      "directional visibility, anisotropy and frame mip bias remain unresolved.");
            auto &instance = *data.adaptation->candidates.front().instance;
            instance.params.emplace("detail_slices_low", std::vector(source.slices.begin(), source.slices.begin() + 4));
            instance.params.emplace("detail_slices_high", std::vector(source.slices.begin() + 4, source.slices.end()));
            instance.params.emplace("detail_scale", std::move(source.detail_scale));
            instance.params.emplace("native_frame", std::vector<std::uint32_t>{native_frame});
            if (source.alpha_metalness) {
                instance.params.emplace("metalness_from_alpha", std::vector{1u});
            }
            constexpr std::array registers{40u, 39u, 41u, 42u};
            constexpr std::array names{"color", "normal_ao", "detail_layers", "regions"};
            for (std::size_t index = 0; index < images.size(); ++index) {
                data.texture_slots.push_back({registers[index], images[index]});
                instance.textures.emplace(names[index], material::TextureRef{images[index]});
            }
            data.base_color = images.front();
            return data;
        }

        /** @brief 泪缘局部镜面材质所用的原始 t32、cb1 光泽和强度以及 t0 实例默认系数。 */
        struct EyeMeniscusInputs {
            View wetness;
            std::vector<float> smoothness, strength, reflectance;
        };

        std::optional<EyeMeniscusInputs> eye_meniscus_inputs(std::span<const DepotParameter> fields) {
            auto result = EyeMeniscusInputs{parameter_bytes(fields, "3b03e93afd076d373dd584cc01009480", 32),
                parameter_floats(parameter_bytes(fields, "77d2987e54b351d2c1b1a014018018da", 4)),
                parameter_floats(parameter_bytes(fields, "2e79cee13d8c2874c1b1a01401808338", 4)),
                parameter_floats(parameter_bytes(fields, "c967d9947d9375a6c1b1a0140180991b", 4))};
            const auto diffuse = parameter_bytes(fields, "912ed860f54febe7f11af82501805c8b", 12);
            if (result.wetness.empty() || result.smoothness.empty() || result.strength.empty() ||
                result.reflectance.empty() || diffuse.empty() || !std::ranges::all_of(diffuse, [](std::uint8_t lane) {
                return lane == 0;
            })) {
                return {};
            }
            return result;
        }

        /** @brief 核对 Transparent 技术中绑定原始切线列、泪缘贴图和实例参数的两个已读变体。 */
        bool eye_meniscus_permutation(
            ContentRead &read, const asset::AssetRef &owner, std::uint64_t key, diagnostics::Failure &failure) {
            constexpr NativePermutation variants[]{
                {0x22ae357c6dc4c924, "8e75edbd54a561908c06e6c98dfd9fe46ba6ff36622dae55150fdbcced047db7"},
                {0x1f84491c8fd5c7f0, "9dfac5db17a3a250b18527e1ba7877f32e3ddc75a7d95073ef8b70393882bee2"},
            };
            constexpr NativeResource sources[]{
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/6600684988765182760",
                    "3a737480bd850fef6846102cc10e3fa78e1a760819a9950cca0588b735c4f45c"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/11919115585452802848",
                    "2b0b125f49c404f34c1245c8cd33c8f6cee0a5f03c3c0ea416c6e430eabcb114"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/1794277497231628222",
                    "953162c75f6bb8463d2aa730fc4e5c20f19b068dca376f623e1be34325bf62ac"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/3a42ac9a-4825-0909-e2a0-98cebcd8e405",
                    "18697497f38fccb278ffb4cae9cd4d4b8780a922e7410b05525f048346481623"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/7c978415-e715-6e5c-f1df-ca0f7d2e4aab",
                    "c466c26e4862ecc2333208185f6b86af4d3796b13a7ce5caffba02784c94e9e6"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/d0f45552-0f65-ac7d-1f7a-14fa5e5451bc",
                    "4555fa6a72016d8aba727ebe1358b93818ae17fdfeaaf86a6f4847184970b5ca"},
            };
            return verified_program(read, owner, key, 0x0e0f76171ce3ac90, variants, sources, failure);
        }

        asset::MaterialData eye_meniscus_material(std::uint64_t key, std::uint32_t image, EyeMeniscusInputs inputs) {
            auto data = color_material(key,
                "Frostbite eye meniscus reflection",
                meniscus_algorithm,
                "The original wetness normal and reflection controls use the preview lighting. Native light lists and frame inputs are unresolved.");
            data.texture_slots.push_back({0, image});
            auto &instance = *data.adaptation->candidates.front().instance;
            instance.params.emplace("smoothness", std::move(inputs.smoothness));
            instance.params.emplace("strength", std::move(inputs.strength));
            instance.params.emplace("reflectance", std::move(inputs.reflectance));
            instance.textures.emplace("wetness", material::TextureRef{image});
            return data;
        }

        /** @brief 从实际透明护目镜常量表取得原始 UV 阈值、透射系数和灰尘贴图。 */
        struct VisorInputs {
            View smudge;
            std::vector<float> gradient, weights, transmission;
        };

        std::optional<VisorInputs> visor_inputs(std::span<const DepotParameter> fields) {
            const auto smudge = parameter_bytes(fields, "ac358895c79e45083dd584cc0100336b", 32);
            if (smudge.empty()) {
                return {};
            }
            constexpr std::string_view scalar_headers[]{"5f3fcb6169aab32cc1b1a014018087e9",
                "baa5308e223fb02cc1b1a014018087e9",
                "595f9e5e88937d22c1b1a0140180473a",
                "c1a9409de9507e22c1b1a0140180473a",
                "c1d8f40f9e47dabdc1b1a0140180a76a",
                "1080877ea219da93c1b1a014018076cc",
                "4261e9f8a3604607c1b1a014018060f6",
                "f979228ad3671831c1b1a0140180bd40"};
            std::vector<float> scalars;
            for (const auto header : scalar_headers) {
                const auto source = parameter_floats(parameter_bytes(fields, header, 4));
                if (source.empty()) {
                    return {};
                }
                scalars.push_back(source.front());
            }
            auto tint = parameter_floats(parameter_bytes(fields, "d0b2b873d793314cf11af8250180b233", 12));
            if (tint.empty()) {
                return {};
            }
            return VisorInputs{
                smudge, {scalars.begin(), scalars.begin() + 4}, {scalars.begin() + 4, scalars.end()}, std::move(tint)};
        }

        bool visor_permutation(ContentRead &read,
            const asset::AssetRef &owner,
            std::uint64_t key,
            bool &software_primary_uv,
            diagnostics::Failure &failure) {
            static constexpr NativeResource shared[]{
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/8327829044781919353",
                    "5c99f5bd42bf9858897d484b13d2e8e45f7a5fb8225e8517b4c23d61014b461c"},
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/15556596329232150589",
                    "373724108ed5c22f7ee6ff62411dc87575e1577a9741d5038d59378b0e31e79e"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/8424864803654647009",
                    "360e1f276a6029857fe207b033186d7d0cc727170c94ae68fcf14ae50993af40"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/4b82251a-8678-1fa1-7d20-266d878555bb",
                    "c7b5e8f6eb1f9a322e049b22f033bd45bb333603787d525c0181bb9f6a53f277"},
            };
            // Raze 的 Transparent 变体共享局部透射程序，并声明另一个顶点程序。
            static constexpr NativeResource raze[]{shared[0],
                shared[1],
                shared[2],
                shared[3],
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/883dee5b-d9bb-ba7f-f5c0-d59e85021c1f",
                    "a421f3a0696ebaa1852054cdbe23c96e17f332aa86ae35cfda8897b0e64c6316"}};
            // Belt 和 Bear 的两个原始顶点程序均从 Half2 UV0 提供同一透射输入。
            static constexpr NativeResource belt[]{shared[1],
                shared[2],
                shared[3],
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/5d723c71-dca6-f77e-a0b3-2e2489ff6587",
                    "20fd52bed4c229cf67e674e55f8ff6878a3450e120f7e8cfcfad7f47a073ddea"}};
            static constexpr NativeResource bear[]{shared[1],
                shared[2],
                shared[3],
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/18afc605-46b1-f773-7fc1-2a1db092b5a0",
                    "fa0f19e6ee28364caacb82c712f90fbe2e8c678b2f93a6c4f13464722a5efa79"}};
            // Grey 的原始变体在 Target1 保留相同的 cb1、t32 和透射计算。
            static constexpr NativeResource grey[]{
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/10873405307620480041",
                    "78858d0816e49ce499e6367b7e3574e77dabf26265086028e027a90fa0b5cef9"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/243470994172916681",
                    "1f879315ced8378e33962a9cfcd9dd4384c9e88dfedfb2e3e36cdb97ad3ea529"},
                {"native:frostbite:res:7d98f632",
                    "expressionshader/inputlayout/10790490811521236243",
                    "fdee64a49b6ed219de5a6b6603932b4a3456ec272e5e65ef494801cf10008da0"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/15e7f1c2-ef10-f925-a70f-56f5ec5bc73c",
                    "ac01d80a84c54b6afedde5ffc2baf85935e97bbd88e71c07a7ff3ac97c0dc480"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/7204d517-b350-eb76-d89e-9cf5a8d93dce",
                    "17dfbaaa61b991cc7304e91ca1e20eab0f827aad774c3fc9671017246ee77171"},
            };
            constexpr NativePermutation variants[]{
                {0xc8b97031a81d18e9, "24c8e5eb21cfcb5be4c4a5365096aaa85f2fd594d94459d7aade26545cd1f1db", shared},
                {0xdc135fbe5c764b83, "f2ab306f3293b3e09524edf7b504fabccac6f056c4ca96f57ee7fb355504a1cd", shared},
                {0x113f7964ce52f791, "0c64a27308bc7dcc68c8eb3ecdf95ef3916227df3aaf05d2ef93e0db890fa714", raze},
                {0x071757ce5dfa6035, "151de16b129f981e041ddb8134ad3d74df71f21060b33d532687c6ac14242dfd", grey},
                {0x4df6850bc93f5321, "5e1dc94651b7b9c70a3e74b6fe0978c5837315783acbc67aaac9f879dae4e487", belt},
                {0xcbabed6ffdd7286e, "e6662b131cfabae1c27ab352f29c556ca451512bcf2f18232f9488fe7ca3b179", bear},
            };
            diagnostics::Failure regular_issue;
            if (verified_program(read, owner, key, 0x0e0f76171ce3ac90, variants, {}, regular_issue)) {
                software_primary_uv = false;
                return true;
            }
            if (regular_issue.code != "unsupported_content") {
                failure = std::move(regular_issue);
                return false;
            }
            // 该 VS 将 t4 的 Half2 写入 TEXCOORD3.xy，PS 从此坐标取原始 t32。
            static constexpr NativeResource software[]{shared[1],
                shared[2],
                shared[3],
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/873635316803841787",
                    "7ad35c8a0b46540fcb5d21d3f72d8b030b13022b774a31629d2e14eed75b1471"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/13380142613959540992",
                    "038cc08a895cb95310d86816dc6f4e03523b9af56fbe7c4c6d88c8cd2944d31c"},
                {"native:frostbite:res:6a5be5db",
                    "expressionshader/bindingsignature/7474415705776073301",
                    "b088fc79799ae3957908f2fa053348755d1294ad7fcd92fd37ddd1b967824386"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/e7747c6f-8e06-d045-876d-3f0da232e3e0",
                    "685cde5c6aee167e37f24dd3e3fd9ba7e39f3e5d14a2ef4097dd36a51bdbe412"}};
            constexpr NativePermutation transparent[]{
                {0x91fc1f1a64ab1467, "0fd9e095a056abab02832d77048c8c8a39fbec888ae704307d1749024e944908"}};
            constexpr NativePermutation foreground[]{
                {0x3fdc9446ae96586d, "23b09bfdb32d73cbf9ff4c14c4ea59f86c5d07648cb141df9192ff5a2f73aa16"}};
            if (!verified_program(read, owner, key, 0x0e0f76171ce3ac90, transparent, software, failure) ||
                !verified_program(read, owner, key, 0x7ecb5fed252a067a, foreground, {}, failure)) {
                return false;
            }
            software_primary_uv = true;
            return true;
        }

        asset::MaterialData visor_material(std::uint64_t key, std::uint32_t image, VisorInputs inputs) {
            auto data = color_material(key,
                "Frostbite visor transmission",
                visor_algorithm,
                "The original optical transmission multiplies the current preview background. Native reflected lighting and the transparent accumulation pass are unresolved.");
            data.texture_slots.push_back({0, image});
            auto &instance = *data.adaptation->candidates.front().instance;
            instance.params.emplace("gradient", std::move(inputs.gradient));
            instance.params.emplace("weights", std::move(inputs.weights));
            instance.params.emplace("transmission", std::move(inputs.transmission));
            instance.textures.emplace("smudge", material::TextureRef{image});
            return data;
        }

        /** @brief 原始光学透射的材质常量、实例缓冲首标量与 t32 遮罩。 */
        /** @brief 原始不透明涂层的三组色值、UV 投影及微表面图像。 */
        struct AngularCoatInputs {
            std::array<View, 2> textures;
            std::array<std::vector<float>, 3> colors;
            std::vector<float> gradient;
            std::vector<float> smudge_mapping;
        };

        std::optional<AngularCoatInputs> angular_coat_inputs(std::span<const DepotParameter> fields) {
            AngularCoatInputs inputs;
            inputs.textures = {parameter_bytes(fields, "779ec5f4167626483dd584cc010012c3", 32),
                parameter_bytes(fields, "ac358895c79e45083dd584cc0100336b", 32)};
            if (std::ranges::any_of(inputs.textures, &View::empty)) {
                return {};
            }
            inputs.colors = {parameter_floats(parameter_bytes(fields, "067ca3364c607097f11af82501800b6e", 12)),
                parameter_floats(parameter_bytes(fields, "d174a5456ecdf4caf11af82501805b2a", 12)),
                parameter_floats(parameter_bytes(fields, "95e701ce69d51e5bf11af82501806389", 12))};
            if (std::ranges::any_of(inputs.colors, &std::vector<float>::empty)) {
                return {};
            }
            constexpr std::string_view scalar_headers[]{"5f3fcb6169aab32cc1b1a014018087e9",
                "baa5308e223fb02cc1b1a014018087e9",
                "595f9e5e88937d22c1b1a0140180473a",
                "c1a9409de9507e22c1b1a0140180473a",
                "1080877ea219da93c1b1a014018076cc",
                "f979228ad3671831c1b1a0140180bd40"};
            std::array<float, std::size(scalar_headers)> scalars;
            for (std::size_t n = 0; n < scalars.size(); ++n) {
                const auto value = parameter_floats(parameter_bytes(fields, scalar_headers[n], 4));
                if (value.empty()) {
                    return {};
                }
                scalars[n] = value.front();
            }
            inputs.gradient.assign(scalars.begin(), scalars.begin() + 4);
            inputs.smudge_mapping.assign(scalars.begin() + 4, scalars.end());
            return inputs;
        }

        bool angular_coat_permutation(
            ContentRead &read, const asset::AssetRef &owner, std::uint64_t key, diagnostics::Failure &failure) {
            constexpr NativePermutation variants[]{
                {0xee9446ec125bf4c7, "e0f7d44ebeeeaaebf0000b2cd13d3abc7fba569148fb9b4879f463b3e4881df4"}};
            constexpr NativeResource sources[]{{"native:frostbite:res:250047b2",
                                                   "expressionshader/permutationshareddata/13022182769950589176",
                                                   "1b93190ae1feb1812f27fa8f8743f5af4a3afb25c99159dc3eeb8ebad5082cb6"},
                {"native:frostbite:res:6a5be5db",
                    "expressionshader/bindingsignature/7474415705776073301",
                    "b088fc79799ae3957908f2fa053348755d1294ad7fcd92fd37ddd1b967824386"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/17415929903799493427",
                    "770ecb3b8a3cf9aaf9b7d72732d43e7b8906733f07c2c234f9cbd101661cf206"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/873635316803841787",
                    "7ad35c8a0b46540fcb5d21d3f72d8b030b13022b774a31629d2e14eed75b1471"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/13380142613959540992",
                    "038cc08a895cb95310d86816dc6f4e03523b9af56fbe7c4c6d88c8cd2944d31c"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/30365aa9-38ad-1908-081e-48c162490c50",
                    "b7c7830656a01416a2f04ef9b79128f0883baa2972a3e97aba3d016e3832b88a"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/2fd80b95-aeb9-7327-9a23-b2b3e3102a9e",
                    "cc0ba8ddbab20523c8454bd1e3af1751e5d68fbc5c0b4d654e6b1f2238bdcd1b"}};
            return verified_program(read, owner, key, 0x9aa440ed54361fc0, variants, sources, failure);
        }

        asset::MaterialData angular_coat_material(
            std::uint64_t key, const std::array<std::uint32_t, 2> &images, AngularCoatInputs inputs) {
            auto data = color_material(key,
                "Frostbite angular coat surface",
                angular_coat_algorithm,
                "The authored angular tint and smudge-modulated smoothness are viewable under preview lighting. Native flake response, deferred lighting and global mip bias remain unresolved.");
            data.texture_slots = {{0, images[0]}, {1, images[1]}};
            auto &instance = *data.adaptation->candidates.front().instance;
            instance.params.emplace("first_color", std::move(inputs.colors[0]));
            instance.params.emplace("second_color", std::move(inputs.colors[1]));
            instance.params.emplace("grazing_color", std::move(inputs.colors[2]));
            instance.params.emplace("gradient", std::move(inputs.gradient));
            instance.params.emplace("smudge_mapping", std::move(inputs.smudge_mapping));
            instance.textures.emplace("smudge", material::TextureRef{images[1]});
            return data;
        }

        struct OpticInputs {
            View mask;
            std::vector<float> transmission, uv_scale;
            float reflectance, mask_width;
        };

        std::optional<OpticInputs> optic_inputs(std::span<const DepotParameter> fields) {
            const auto mask = parameter_bytes(fields, "20bf1941f43f93ae3dd584cc0100ce70", 32);
            if (mask.empty()) {
                return {};
            }
            auto transmission = parameter_floats(parameter_bytes(fields, "e9a045be7f00a235f11af8250180e6e8", 12));
            auto scale = parameter_floats(parameter_bytes(fields, "a25393345e97c4f24169ab3901800229", 8));
            const auto factor = parameter_floats(parameter_bytes(fields, "8480ea6275f4668a4169ab3901800051", 8));
            const auto reflectance = parameter_floats(parameter_bytes(fields, "8879f00763432ca0c1b1a014018027b4", 4));
            const auto width = parameter_floats(parameter_bytes(fields, "08bda3ba565b4941c1b1a01401803d5b", 4));
            if (transmission.empty() || scale.empty() || factor.empty() || reflectance.empty() || width.empty() ||
                std::signbit(width.front())) {
                return {};
            }
            scale[0] *= factor[0];
            scale[1] *= factor[1];
            if (!std::isfinite(scale[0]) || !std::isfinite(scale[1])) {
                return {};
            }
            return OpticInputs{mask, std::move(transmission), std::move(scale), reflectance.front(), width.front()};
        }

        bool optic_permutation(
            ContentRead &read, const asset::AssetRef &owner, std::uint64_t key, diagnostics::Failure &failure) {
            // Build 26763170：两种透明技术共用 e985ac83、d1442689 和原始绑定，分别核验共享状态。
            constexpr NativeResource transparent_shared[]{{"native:frostbite:res:250047b2",
                "expressionshader/permutationshareddata/4920111298691165282",
                "d7cfd68b818130f60b7ba505ba98bcc25accbb9be933c6545618ce59345b8d58"}};
            constexpr NativeResource foreground_shared[]{{"native:frostbite:res:250047b2",
                "expressionshader/permutationshareddata/15513408700720250602",
                "6e851c2e0363c69cde366c78ce918b9af13f1ef18f784d571f1899ad4fe48c09"}};
            const NativePermutation transparent[]{{0x7cfd4960899255ab,
                "06b323a9d0bb9c36c8fdd1bee4ae99bb758d90043d22fa4a9803692175c420c7",
                transparent_shared}};
            const NativePermutation foreground[]{{0xbb98ac7b6dde9aa0,
                "5e46686f803c03b1ba9c4030451feece9a4422049042c7f5c9eb3605a33fd6f8",
                foreground_shared}};
            constexpr NativeResource sources[]{{"native:frostbite:res:a19b025d",
                                                   "expressionshader/bindingset/2993996916057341261",
                                                   "fcd68468f3dbeda511f80ab4ee06abc128631e24c4007e407472bf998f0e6863"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/11435872140838836193",
                    "3f1a1ae6e4279d1234b017a92b9e1749e4c0cc7c1c2f613fadfe7873c53d637d"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/7639012675827768932",
                    "a702eb29ecae0fb2376f82dce080f5fe78f7bf648a8aeaef0f6f4fce5f2b8ba5"},
                {"native:frostbite:res:6a5be5db",
                    "expressionshader/bindingsignature/7474415705776073301",
                    "b088fc79799ae3957908f2fa053348755d1294ad7fcd92fd37ddd1b967824386"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/d1442689-db99-5999-abff-3b9cd139397f",
                    "f4625602a5a7e46229b94b71f32a03acb0d123074362562377b49a46da383485"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/e985ac83-9501-9135-743b-9819cccb4921",
                    "0ffdc77239371164d2a37dbf8c48d0940b00db3d17848f36bd398a182bfa2743"}};
            return verified_program(read, owner, key, 0x0e0f76171ce3ac90, transparent, sources, failure) &&
                verified_program(read, owner, key, 0x7ecb5fed252a067a, foreground, {}, failure);
        }

        asset::MaterialData optic_material(std::uint64_t key, std::uint32_t image, OpticInputs inputs) {
            auto data = color_material(key,
                "Frostbite optic transmission",
                optic_algorithm,
                "The authored optical coefficient is composited against preview scene color. Native reflected lighting, pass depth, runtime reticle overrides and transparent accumulation are unresolved.");
            data.texture_slots.push_back({0, image});
            auto &instance = *data.adaptation->candidates.front().instance;
            instance.params.emplace("transmission", std::move(inputs.transmission));
            instance.params.emplace("uv_scale", std::move(inputs.uv_scale));
            instance.params.emplace("reflectance", std::vector<float>{inputs.reflectance});
            instance.params.emplace("mask_width", std::vector<float>{inputs.mask_width});
            instance.textures.emplace("mask", material::TextureRef{image});
            return data;
        }

        /** @brief 两个透明程序共用的原始 t0 亮度分支控制。 */
        std::optional<float> vehicle_emission_control(std::span<const DepotParameter> fields) {
            constexpr std::string_view instance_controls[]{"deeffdbff61c3c0cc1b1a0140180855e",
                "e6d7e5b1bfeccc91c1b1a01401807f5e",
                "69c9b667faedc7a3c1b1a0140180972f",
                "f119e5906dc052bdc1b1a0140180c3bf",
                "48820264808154bdc1b1a0140180c3bf",
                "014538eda7dd55bdc1b1a0140180c3bf",
                "3b652a55e9ff57bdc1b1a0140180c3bf",
                "4bdf4626b526a6ebc1b1a0140180342e"};
            float control = 0.0f;
            for (const auto header : instance_controls) {
                const auto value = parameter_floats(parameter_bytes(fields, header, 4));
                if (value.empty()) {
                    return {};
                }
                control += std::clamp(value.front() * 2.0f, 0.0f, 1.0f);
            }
            return control;
        }

        /** @brief 求值 28631eb0 的作者调色表分支，保留原始覆盖和线性预乘颜色。 */
        std::vector<asset::Vec4> vehicle_emission_palette(std::span<const DepotParameter> fields) {
            const auto selected = parameter_bytes(fields, "1e79c884406f93aa4a4fc3a101805cc7", 4);
            if (selected.empty() || little<std::uint32_t>(selected, 0) != 1) {
                return {};
            }
            const auto palette = parameter_floats(parameter_bytes(fields, "1ce326848375ef45f11af8250880addb", 124));
            const auto weights = parameter_floats(parameter_bytes(fields, "730814e98506c18aa5e1f2de0180070e", 16));
            if (palette.empty() || weights.empty() || std::ranges::none_of(weights, [](float weight) {
                return weight > 0.0f;
            })) {
                return {};
            }
            const auto control = vehicle_emission_control(fields);
            if (!control) {
                return {};
            }
            // 源选择字大于 3 时权重为零，所有剩余索引均输出零。
            std::vector<asset::Vec4> output(weights.size() + 1);
            for (std::size_t n = 0; n < weights.size(); ++n) {
                const auto weight = std::clamp(weights[n], 0.0f, 1.0f);
                const auto coverage = std::clamp(2.0f * weight, 0.0f, 1.0f);
                const auto intensity = coverage * (*control >= 5.0f ? 1.0f : weight * 111111.0f);
                output[n] = {palette[n * 4] * intensity,
                    palette[n * 4 + 1] * intensity,
                    palette[n * 4 + 2] * intensity,
                    coverage};
            }
            return output;
        }

        /** @brief 原始纹理发光分支的 t32 及从逐面选择值取得的强度和覆盖。 */
        struct TexturedEmissionInputs {
            View texture;
            std::vector<asset::Vec4> vertex_values;
        };

        std::optional<TexturedEmissionInputs> textured_emission_inputs(std::span<const DepotParameter> fields) {
            const auto source_mode = parameter_bytes(fields, "1e79c884406f93aa4a4fc3a101805cc7", 4);
            const auto texture = parameter_bytes(fields, "0dfd63c70ba412a93dd584cc010070c6", 32);
            if (source_mode.empty() || little<std::uint32_t>(source_mode, 0) != 0 || texture.empty()) {
                return {};
            }
            const auto weights = parameter_floats(parameter_bytes(fields, "730814e98506c18aa5e1f2de0180070e", 16));
            const auto control = vehicle_emission_control(fields);
            if (!control || weights.empty() || std::ranges::none_of(weights, [](float weight) {
                return weight > 0;
            })) {
                return {};
            }
            std::vector<asset::Vec4> vertex_values(weights.size() + 1);
            for (std::size_t n = 0; n < weights.size(); ++n) {
                const auto weight = std::clamp(weights[n], 0.0f, 1.0f);
                const auto intensity = *control >= 5.0f ? 1.0f : weight * 111111.0f;
                vertex_values[n] = {intensity, 0.0f, 0.0f, std::clamp(2.0f * weight, 0.0f, 1.0f)};
            }
            return TexturedEmissionInputs{texture, std::move(vertex_values)};
        }

        /** @brief 车辆玻璃原始 Target1 局部支路的纹理、涂膜参数和逐区段调色表。 */
        struct GlassInputs {
            std::array<View, 4> textures;
            std::vector<float> overlay_uv, film, film_phase, masks, edge_tint, constant_tint, vertex_alpha_tint;
            std::uint32_t local_normal_all_uvs = 0;
            std::vector<asset::Vec4> palette;
            bool uses_environment_reflectance = false;
            bool uses_deposit_response = true;
            bool uses_projected_weather = false;
        };

        std::optional<GlassInputs> glass_inputs(std::span<const DepotParameter> fields) {
            // PS 443607 b288 选择局部法线覆盖范围，b292 选择调色表或 t0 的作者常量。
            const auto local_normal = parameter_bytes(fields, "888a6de239967eb74a4fc3a101806a41", 4);
            const auto tint_source = parameter_bytes(fields, "fe005debcb8e65554a4fc3a101801eb0", 4);
            const auto use_vertex_alpha = parameter_bytes(fields, "d891698bd8aa47614a4fc3a1018091eb", 4);
            if (local_normal.empty() || tint_source.empty() || use_vertex_alpha.empty() ||
                little<std::uint32_t>(local_normal, 0) > 1 || little<std::uint32_t>(tint_source, 0) > 1 ||
                little<std::uint32_t>(use_vertex_alpha, 0) > 1) {
                return {};
            }
            // 局部透射路径要求启用涂膜，并核对独立天气及额外表面分支。
            const auto weather = parameter_bytes(fields, "406ff3bc9313ed234a4fc3a10180e151", 4);
            if (weather.empty() || little<std::uint32_t>(weather, 0) > 1) {
                return {};
            }
            constexpr std::pair<std::string_view, std::uint32_t> controls[]{
                {"2db90c04951494dd4a4fc3a101800519", 0},
                {"c0a497ccfb13edfb4a4fc3a101803d51", 1},
            };
            for (const auto &[header, value] : controls) {
                const auto raw = parameter_bytes(fields, header, 4);
                if (raw.empty() || little<std::uint32_t>(raw, 0) != value) {
                    return {};
                }
            }
            GlassInputs result;
            result.uses_projected_weather = little<std::uint32_t>(weather, 0) != 0;
            const auto environment_reflectance =
                parameter_floats(parameter_bytes(fields, "ed7d2cc57ebf8f03c1b1a0140180111c", 4));
            if (environment_reflectance.empty()) {
                return {};
            }
            result.uses_environment_reflectance = environment_reflectance.front() != 0;
            result.local_normal_all_uvs = little<std::uint32_t>(local_normal, 0);
            if (little<std::uint32_t>(use_vertex_alpha, 0)) {
                // 797113af 的 Target1 用 TEXCOORD2.w 把涂膜后的透射颜色混到 b1+160。
                result.vertex_alpha_tint =
                    parameter_floats(parameter_bytes(fields, "c86c9ccd2ec1eec8f11af825018099a7", 12));
                if (result.vertex_alpha_tint.empty()) {
                    return {};
                }
                result.vertex_alpha_tint.push_back(1.0f);
            }
            result.constant_tint = {0, 0, 0, 0};
            if (little<std::uint32_t>(tint_source, 0)) {
                const auto palette = parameter_floats(parameter_bytes(fields, "caf29bd7105c4663f11af825088010a0", 124));
                if (palette.empty()) {
                    return {};
                }
                for (std::size_t n = 0; n < 8; ++n) {
                    result.palette.push_back({palette[n * 4], palette[n * 4 + 1], palette[n * 4 + 2], 1.0f});
                }
            } else {
                auto tint = parameter_floats(parameter_bytes(fields, "f8990f83b6bf680cf11af82501804c5f", 12));
                if (tint.empty()) {
                    return {};
                }
                result.constant_tint = {tint[0], tint[1], tint[2], 1.0f};
            }
            result.textures = {parameter_bytes(fields, "65b04843d252f56d3dd584cc010082d1", 32),
                parameter_bytes(fields, "c22880c58cf71c103dd584cc010075e0", 32),
                parameter_bytes(fields, "0d73078eea7f27983dd584cc0100b15e", 32),
                parameter_bytes(fields, "f970569d25f6172a3dd584cc0100d001", 32)};
            const auto overlay_offset =
                parameter_floats(parameter_bytes(fields, "97a30be5c5d9db494169ab3901806ea9", 8));
            const auto overlay_scale = parameter_floats(parameter_bytes(fields, "6d39f78ba8fe0e7e4169ab390180740b", 8));
            result.edge_tint = parameter_floats(parameter_bytes(fields, "7bec6a1ece899e26f11af825018038b6", 12));
            result.film_phase = parameter_floats(parameter_bytes(fields, "c7a5fdba43645e97c1b1a01401806657", 4));
            const auto scalars = [&](std::span<const std::string_view> headers, std::vector<float> &output) {
                for (const auto header : headers) {
                    const auto value = parameter_floats(parameter_bytes(fields, header, 4));
                    if (value.empty()) {
                        return false;
                    }
                    output.push_back(value.front());
                }
                return true;
            };
            constexpr std::string_view film[]{"d7971346599ae69bc1b1a0140180031c",
                "523434bbbdc449fcc1b1a01401807a25",
                "f6558413e1eb5858c1b1a014018007aa",
                "718219cdd90a8ff3c1b1a01401807633"};
            constexpr std::string_view masks[]{"03ead728229d962ac1b1a0140180fe95", "f122617f6cf6ad45c1b1a01401803887"};
            if (std::ranges::any_of(std::span(result.textures).subspan(1), &View::empty) || overlay_offset.empty() ||
                overlay_scale.empty() || result.edge_tint.empty() || result.film_phase.empty() ||
                !scalars(film, result.film) || !scalars(masks, result.masks)) {
                return {};
            }
            const auto deposit_influence = parameter_bytes(fields, "8338fe2f196342d7c1b1a0140180ef08", 4);
            const auto deposit_threshold = parameter_bytes(fields, "789cc9bc2cbf9c2fc1b1a01401805edd", 4);
            result.uses_deposit_response = !deposit_influence.empty() || !deposit_threshold.empty();
            if (result.uses_deposit_response) {
                constexpr std::string_view deposit[]{
                    "8338fe2f196342d7c1b1a0140180ef08", "789cc9bc2cbf9c2fc1b1a01401805edd"};
                if (result.uses_projected_weather || result.textures.front().empty() ||
                    !scalars(deposit, result.masks)) {
                    return {};
                }
            } else {
                // PS8b08c855 的 Target1 无沉积响应。天气启用时仅接入作者关闭附加叠加及介电环境项的路径。
                const auto additional_overlay = parameter_bytes(fields, "b794734f13282f234a4fc3a10180d7b0", 4);
                if (additional_overlay.empty() || little<std::uint32_t>(additional_overlay, 0) != 0 ||
                    !result.vertex_alpha_tint.empty() ||
                    (result.uses_projected_weather && result.uses_environment_reflectance)) {
                    return {};
                }
                result.masks.resize(4);
            }
            result.overlay_uv = {overlay_offset[0], overlay_offset[1], overlay_scale[0], overlay_scale[1]};
            return result;
        }

        bool glass_permutation(ContentRead &read,
            const asset::AssetRef &owner,
            std::uint64_t key,
            const GlassInputs &inputs,
            diagnostics::Failure &failure,
            bool *selected = nullptr) {
            // 构建 26763170 的两个局部 Target1 程序共用此原始 PassBinding。中性 ForwardShadingIBL
            // 给 cb4[1].x 写入 0。仅在实际核对签名及通道绑定后才能选用该中性透射支路。
            constexpr NativeResource forward_ibl_signature{"native:frostbite:res:6a5be5db",
                "expressionshader/bindingsignature/7474415705776073301",
                "b088fc79799ae3957908f2fa053348755d1294ad7fcd92fd37ddd1b967824386"};
            constexpr NativeResource forward_ibl_binding{"native:frostbite:res:589bb36e",
                "expressionshader/passbinding/12355601745",
                "982771a37f517164e086fdb2054636c6b9d76ee10197b058fe35f5004812f5b8"};
            constexpr NativeResource rigid_glass_vertex{"native:frostbite:res:0e2b02f7",
                "shaders/bytecode/8aba98f5-6f7f-d4d1-0d28-7ac18d92bbb6",
                "de591f12cdfef5c91bb34ef26590d1d13cb67ec754a25d447e4e52f1d87b7d16"};
            const auto source_inputs = [&](std::span<const NativeResource> sources) {
                return inputs.uses_environment_reflectance ? sources : sources.first(sources.size() - 2);
            };
            if (!inputs.uses_deposit_response) {
                // PS8b08c855 共享三组绑定。刚性顶点程序在两个终端中分别核验。
                static constexpr NativeResource uncoated_vertices[]{rigid_glass_vertex};
                static constexpr NativeResource colored_vertices[]{
                    {"native:frostbite:res:0e2b02f7",
                        "shaders/bytecode/34878b2d-bf97-88a9-9d82-ecf1605ffb3b",
                        "c09e8321071f8b463908a429eafcc58429d2bc8eb2ad75aa51cf7920cd6ada93"},
                };
                constexpr NativePermutation variants[]{
                    {0xfc60835b67bc3aa5,
                        "9427a32bc4106c81c25dc7b0192fac50773554683aeece8403ba1b66e455c968",
                        uncoated_vertices},
                    {0x102a1e8ef3baeb98,
                        "f5cf6f2f55b17a1bae6a1637ac1b66fc0be1970fce4a6d57e2c3113bc8fb5066",
                        colored_vertices},
                };
                constexpr NativeResource sources[]{
                    {"native:frostbite:res:250047b2",
                        "expressionshader/permutationshareddata/16633831621221157115",
                        "1cfc5448c1fb46391c58b203482525d5f91d062b5a159cf469c497921e48ba9b"},
                    {"native:frostbite:res:0e2b02f7",
                        "shaders/bytecode/8b08c855-9483-166b-a001-7f4e4170fcf5",
                        "d781d146af8555d9d99e67e4f57349c30fd72ab59662c3cd85d95a8759abbd96"},
                    {"native:frostbite:res:a19b025d",
                        "expressionshader/bindingset/9811406867708711750",
                        "b745201892b5ca4852f87012fe4c5b0d9a954867156f956ea895843b629e29b0"},
                    {"native:frostbite:res:a19b025d",
                        "expressionshader/bindingset/873635316803841787",
                        "7ad35c8a0b46540fcb5d21d3f72d8b030b13022b774a31629d2e14eed75b1471"},
                    {"native:frostbite:res:a19b025d",
                        "expressionshader/bindingset/16202511050396597681",
                        "d9a451ef6658b55500db9d2696c5e34a98f5b055ad793fa7ba3a13762ff1e1a5"},
                    forward_ibl_signature,
                    forward_ibl_binding,
                };
                // 关闭额外叠加后，作者 b312 经 cb4[1].x 只影响 Target1 的介电反射；
                // 中性常量同时消去该分支对 t35 的依赖，透射仍从 t36 到 t38 取样。
                return verified_program(read,
                    owner,
                    key,
                    0x0e0f76171ce3ac90,
                    variants,
                    source_inputs(sources),
                    failure,
                    inputs.uses_projected_weather ? global_color_collection : 0,
                    nullptr,
                    selected);
            }

            // 443656 的背面法线反向不改变透射系数使用的 |dot(V, N)|。
            static constexpr NativeResource transmission[]{
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/6429035502294672592",
                    "d309c3da0eb4ea874128baa69aee76761d40df3fd93009cff1807d91e858eea6"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/71702999-20d4-c01f-41df-61d0e8143dbc",
                    "e72c6460395e0bbb4bf64f73a4aaecb20ec42f179e70334824dc5a63b90c2916"},
            };
            static constexpr NativeResource radiance[]{
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/17835923327311204061",
                    "59f36ebd1da54838d0bdbe1087d1d17ad881944cfe9c1675d55ae1c4c8546c29"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/a7196688-44ea-1bc8-3164-b1bcbf2805e2",
                    "ddd66a0c791bc8f3a14d9dde303e88987fc47934d488890beb083e25a552e9a6"},
            };
            static constexpr NativeResource two_sided_transmission[]{
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/15468977060409081585",
                    "6f760993294b71eaa5b114dac96b31ac0c0d4e617660d856398e941d5d0e8992"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/797113af-3a8b-f3f7-cf8e-e215f0195fe0",
                    "e5a02d8f15d68f6893d3192f3ce78211bbbdcac8fa8c30b9c10717b1936fdf04"},
            };
            static constexpr NativeResource two_sided_radiance[]{
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/14175736689151969872",
                    "77f018e59d99be15da6a61729bbe51c38869a1be569b34da9e01be1bae9d5a45"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/71827e6b-9977-8867-c7a0-1185b8d5256d",
                    "20358d744fe5526fd403d9df0821746bfc18fef98c80b073fbe7328aefe52c66"},
            };
            // 这两个终端保留同一原始像素程序和绑定集，以 8aba98f5 提供刚性实例的局部玻璃输入。
            static constexpr NativeResource rigid_transmission[]{
                two_sided_transmission[0], two_sided_transmission[1], rigid_glass_vertex};
            static constexpr NativeResource rigid_radiance[]{
                two_sided_radiance[0], two_sided_radiance[1], rigid_glass_vertex};
            // EF038B4E 重排同一组切线基、UV、颜色和实例标识，并把同一实例缓冲区移到 t3。
            // 两个排列的局部透射按同一公式准备，额外辐亮度通道仍单独报告。
            constexpr NativeResource lightmap_vertices{"native:frostbite:res:0e2b02f7",
                "shaders/bytecode/85f008d1-76f6-fe59-fb7e-aaa25aacde7c",
                "7f6be7944cf6833977957047cea42f6939f23df78e185c9ebbe790e2e2acc952"};
            constexpr NativeResource lightmap_instance_set{"native:frostbite:res:a19b025d",
                "expressionshader/bindingset/17196064905627430236",
                "0caf7d5e538a90f72ddea9710baeff5cd75d92d9d117829c72aed69e92c377ad"};
            constexpr NativeResource lightmap_parameters{"native:frostbite:res:a19b025d",
                "expressionshader/bindingset/9551073803784318856",
                "5e9da346bc744705dbc3c3bcf46e92777baf82b410e29358d88561c303d6f495"};
            static constexpr NativeResource lightmap_transmission[]{
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/9605429999370090480",
                    "a033adc204460dc44ca51f24e0acca791c7523042bdbb4621340b7eb79b41d56"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/ef038b4e-499b-1075-2178-4bc35f2f82e2",
                    "43b5842f5ce73282e55b9778e31f4d085b379ae49ed04e9e2f1b3c24ff9ceb02"},
                lightmap_vertices,
                lightmap_instance_set,
                lightmap_parameters,
            };
            static constexpr NativeResource lightmap_radiance[]{
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/9709428159706073839",
                    "aaca1246e4b5096671064e098bdc0e0934efcd938f41731d1e4eb42a865c5d31"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/09b46f4d-9f3c-8fcb-6814-fd9b0dca893b",
                    "e83886cddf313f70e08e234c861d9fa7b639eb9d1c8646611f915f4d3f01d94d"},
                lightmap_vertices,
                lightmap_instance_set,
                lightmap_parameters,
            };
            constexpr NativePermutation variants[]{
                {0xc4309902d4e463e4, "8560bf7df311f8e2d2d46480fee447043cd1f8faf14b4a54ea4167250124af7b", transmission},
                {0x1a9b618b3465af95, "26f297c812ee298c84deb80d4b1ba862f531e0aa87f3ca058d2682126b25f4a7", radiance},
                {0xb254c1ca9fd8b632,
                    "3b288f7c1763aa3f0aa9578db89b20a5a18cb722af82bc731d1d17d09a340907",
                    two_sided_transmission},
                {0x62da21d49d6344b5,
                    "cdb566dddb4b4bfe881bb69173a6c8450cdb9f0ba7bc4a75ecee779f6a779d99",
                    two_sided_radiance},
                {0x393bbbf97d01a208,
                    "d9e337fe8ee333c64f1691b94fdf3f4163db5e90e8b2d6313ea3b0091e0ff59b",
                    lightmap_transmission},
                {0xb96217636b98962e,
                    "40f28d391705c17c0e5b98be342ffe3789fc015d0af298585bf1faf5b04f761b",
                    lightmap_radiance},
                {0x4e479125f00ca9de,
                    "64f663260bbdccf68c0453c0b0278292605c7d18aed7002c737ab2b1d536aa78",
                    rigid_transmission},
                {0x23eb6710e0c68274,
                    "f544a8a646149ba3bd7591cf59bf0eb86ec7007290556e8165e4d72a5b358365",
                    rigid_radiance},
            };
            constexpr NativeResource sources[]{
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/9082025077484385973",
                    "f5745ccfe4668c0ac1d7d408f722ad4710c5f3008e7dc41961662059d792f6f9"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/223577738141013293",
                    "5ff48bd4d5928f92cef749acb2218c0520fb8a5ab8749d7b32718f0405db09cf"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/16202511050396597681",
                    "d9a451ef6658b55500db9d2696c5e34a98f5b055ad793fa7ba3a13762ff1e1a5"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/34878b2d-bf97-88a9-9d82-ecf1605ffb3b",
                    "c09e8321071f8b463908a429eafcc58429d2bc8eb2ad75aa51cf7920cd6ada93"},
                forward_ibl_signature,
                forward_ibl_binding,
            };
            // 这两个原始刚性玻璃实例关闭逐顶点叠色，局部透射无需读取替代排列的颜色权重。
            const std::span<const NativePermutation> candidates(variants);
            const auto verified_variants =
                (key == 0xb3ea0296c8d50088 || key == 0x715738fcc015e1df) && inputs.vertex_alpha_tint.empty()
                ? candidates
                : candidates.first(candidates.size() - 2);
            // 71702999 的逐顶点叠色关闭时，Target1 中作者 b324 只通过该乘数调节介电反射。
            return verified_program(
                read, owner, key, 0x0e0f76171ce3ac90, verified_variants, source_inputs(sources), failure);
        }

        asset::MaterialData glass_material(
            std::uint64_t key, const std::array<std::uint32_t, 4> &images, GlassInputs &inputs) {
            auto data = color_material(key,
                "Frostbite palette glass transmission",
                glass_algorithm,
                inputs.uses_projected_weather
                    ? "The original film and projected-weather normal contribute to glass transmission. Native reflected radiance and frame-dependent texture mip bias remain unresolved."
                    : inputs.uses_environment_reflectance
                    ? "Preview uses the original neutral environment constants for glass transmission. Active environment reflectance, native reflected radiance and the alternate transparent pass remain unresolved."
                    : "The original glass transmission coefficient is composited over the preview. Native reflected radiance and the alternate transparent pass remain unresolved.");
            auto &instance = *data.adaptation->candidates.front().instance;
            instance.params.emplace("overlay_uv", std::move(inputs.overlay_uv));
            instance.params.emplace("film", std::move(inputs.film));
            instance.params.emplace("film_phase", std::move(inputs.film_phase));
            instance.params.emplace("masks", std::move(inputs.masks));
            instance.params.emplace("edge_tint", std::move(inputs.edge_tint));
            instance.params.emplace("constant_tint", std::move(inputs.constant_tint));
            if (!inputs.vertex_alpha_tint.empty()) {
                instance.params.emplace("vertex_alpha_tint", std::move(inputs.vertex_alpha_tint));
            }
            instance.params.emplace("local_normal_all_uvs", std::vector<std::uint32_t>{inputs.local_normal_all_uvs});
            if (!inputs.uses_deposit_response) {
                instance.params.emplace("deposit_response", std::vector<std::uint32_t>{0});
            }
            constexpr std::string_view names[]{"deposit_mask", "film_map", "glass_normal", "detail_mask"};
            for (std::uint32_t i = inputs.uses_deposit_response ? 0 : 1; i < images.size(); ++i) {
                data.texture_slots.push_back({inputs.uses_projected_weather ? 35 + i : i, images[i]});
                instance.textures.emplace(names[i], material::TextureRef{images[i]});
            }
            return data;
        }

        /** @brief TransparentDepth 原始局部透射的 Set0 纹理与 Set2 作者实例数据。 */
        struct MaskGlassInputs {
            std::array<View, 4> textures;
            std::vector<float> center_tint, edge_tint, height_bias, height_offset, rain_scale, damage_scale,
                surface_scale;
            std::uint32_t damage_enabled = 0;
            std::vector<asset::Vec4> palette;
        };

        /** @brief 原生玻璃的两次蒙版取样、作者指定的反射下限和方向光法线扰动。 */
        struct WindowTransmissionInputs {
            std::array<View, 2> masks;
            float normal_strength, mask_scale, reflectance, reflectance_scale, light_bend;
            bool uses_neutral_environment;
        };

        std::optional<WindowTransmissionInputs> window_transmission_inputs(
            std::uint64_t key, std::span<const DepotParameter> fields) {
            const auto uses_independent_masks = key == 0xdb48a88bf67491eb || key == 0xca13a8ff38da6fae ||
                key == 0x568ccc4303c0d0b6 || key == 0x1bcd2ec2a8f7363d;
            const auto first_mask = parameter_bytes(fields, "aa7aeb55db3959c73dd584cc01001b22", 32);
            const auto second_mask = parameter_bytes(fields, "605e7130afff65b13dd584cc0100a700", 32);
            if (first_mask.empty() || second_mask.empty() ||
                (!uses_independent_masks && !std::ranges::equal(first_mask, second_mask))) {
                return {};
            }
            constexpr std::string_view disabled_controls[]{
                "406ff3bc9313ed234a4fc3a10180e151",
                "2db90c04951494dd4a4fc3a101800519",
                "6c4832aec023af254a4fc3a10180a84c",
            };
            for (const auto control : disabled_controls) {
                const auto word = parameter_bytes(fields, control, 4);
                if (word.empty() || little<std::uint32_t>(word, 0) != 0) {
                    return {};
                }
            }
            const auto first_tint = parameter_floats(parameter_bytes(fields, "092e2d056b1c48c3f11af8250180260c", 12));
            const auto second_tint = parameter_floats(parameter_bytes(fields, "b907f0a4d3b24474f11af8250180b96b", 12));
            const auto tint_strength = parameter_floats(parameter_bytes(fields, "aba6de5eeea69550c1b1a0140180967b", 4));
            const auto normal = parameter_floats(parameter_bytes(fields, "5139ea996fd10951c1b1a0140180a2e3", 4));
            const auto mask_scale = parameter_floats(parameter_bytes(fields, "f34ebfcd487d6c93c1b1a0140180cd88", 4));
            const auto reflectance = parameter_floats(parameter_bytes(fields, "8879f00763432ca0c1b1a014018027b4", 4));
            const auto reflectance_scale =
                parameter_floats(parameter_bytes(fields, "a220fb80fb2e7934c1b1a0140180b60a", 4));
            const auto light_bend = parameter_floats(parameter_bytes(fields, "4c526ca181e4b5b5c1b1a0140180c071", 4));
            const auto expected_tint_strength = uses_independent_masks ? 0.5f : 1.0f;
            const auto expected_light_bend = uses_independent_masks ? 0.5f : 0.0f;
            const auto bounded_tint = [](float channel) {
                return channel >= 0.0f && channel <= 0.5f;
            };
            // 覆层和附加法线关闭时，作者颜色只向斜视项的 0.5 混合。
            // 反射下限较低时使用原生中性前向常量，附加项仅剩 0.16 * saturate(0.5 - mask)^2。
            if (first_tint.empty() || second_tint.empty() || !std::ranges::all_of(first_tint, bounded_tint) ||
                !std::ranges::all_of(second_tint, bounded_tint) || tint_strength.empty() ||
                tint_strength.front() != expected_tint_strength || light_bend.empty() ||
                light_bend.front() != expected_light_bend || normal.empty() || normal.front() < 0.0f ||
                mask_scale.empty() || mask_scale.front() < 0.0f || reflectance.empty() || reflectance.front() < 0.04f ||
                reflectance.front() > 1.0f || reflectance_scale.empty() || reflectance_scale.front() < 0.0f) {
                return {};
            }
            return WindowTransmissionInputs{{first_mask, second_mask},
                normal.front(),
                mask_scale.front(),
                reflectance.front(),
                reflectance_scale.front(),
                light_bend.front(),
                reflectance.front() < 0.5f};
        }

        /** @brief 核对原始透明及前景技术选用的同一玻璃着色程序。 */
        bool window_transmission_permutations(ContentRead &read,
            const asset::AssetRef &owner,
            std::uint64_t key,
            bool &matched,
            diagnostics::Failure &failure) {
            static constexpr NativeResource foreground_state[]{
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/7158303833317093455",
                    "5bddd5ee0158758725bba15c38ed0574c3e8a3034d4e58a24c070cf6911e635b"},
            };
            static constexpr NativeResource foreground_alternate_state[]{
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/7448049438873172404",
                    "cc5f8362e7fd0066cb7ef6e9b5134db0cc8c929f0eb96ecea55c26257f9d61c3"},
            };
            static constexpr NativeResource transparent_state[]{
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/6084866142930012129",
                    "72399bc4cd2403bfae30a769d647153b3ed0c95e88fee222b26a89a13193593f"},
            };
            static constexpr NativeResource transparent_alternate_state[]{
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/5437330636003633792",
                    "8893949a65dccb22fe16c94a9f7cca66768bd85bf7f6ea27b33d7d1ccf1eea75"},
            };
            constexpr NativePermutation foreground[]{
                {0xd69e34b104f10675,
                    "877a406fefbaf5fb214ea49c9b288b67174242cacfe74c060397ed6a96de1ae8",
                    foreground_state},
                {0x62067bc115bac1c4,
                    "913d42a804e31d556c3d6e5f3827bab030863e77bf7d4e8a0be47a6b28608980",
                    foreground_alternate_state},
            };
            constexpr NativePermutation transparent[]{
                {0xff3c32cd6c1a468d,
                    "6a941db0861feb61ad4a375fd891ee4609558daaa2c003ba65d242b30ae6ee55",
                    transparent_state},
                {0x58d847c797064dea,
                    "733e84a6bcb0a917e82ceffe3ae81a5db67dec2ede2112405248b8feedd4cf34",
                    transparent_alternate_state},
            };
            constexpr NativeResource resources[]{
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/1889c7ce-f9f2-b7d0-eda9-ca555b3f7773",
                    "e3927463371a67ff3a7e530b15acd11ed7c65b3c96c362863bae39a522033772"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/62c0d9a1-7f4f-fcdd-8ff2-c61bd253475a",
                    "3d085cf7cc4e577b6c0526921a2853d7bc6ada8be56eae0504097e410f06f0ae"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/6518203747794371441",
                    "2815883c8535a51908a979e07f95c55b991203376bdbd87255d7c3cc9a64c99c"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/873635316803841787",
                    "7ad35c8a0b46540fcb5d21d3f72d8b030b13022b774a31629d2e14eed75b1471"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/3145314611154297880",
                    "9ee54338c915b4f9b8ce84649183bfc26ff8cd99c3c016b6c5e27c68d571dbe3"},
                {"native:frostbite:res:6a5be5db",
                    "expressionshader/bindingsignature/7474415705776073301",
                    "b088fc79799ae3957908f2fa053348755d1294ad7fcd92fd37ddd1b967824386"},
                {"native:frostbite:res:589bb36e",
                    "expressionshader/passbinding/12355601745",
                    "982771a37f517164e086fdb2054636c6b9d76ee10197b058fe35f5004812f5b8"},
            };
            return verified_program(
                       read, owner, key, 0x0e0f76171ce3ac90, transparent, resources, failure, 0, nullptr, &matched) &&
                (!matched || verified_program(read, owner, key, 0x7ecb5fed252a067a, foreground, resources, failure));
        }

        std::optional<MaskGlassInputs> mask_glass_inputs(std::span<const DepotParameter> fields) {
            const auto damage = parameter_bytes(fields, "510f82c35e1ec71b4a4fc3a101808f27", 4);
            const auto palette = parameter_bytes(fields, "fe005debcb8e65554a4fc3a101801eb0", 4);
            if (damage.empty() || little<std::uint32_t>(damage, 0) > 1 || palette.empty() ||
                little<std::uint32_t>(palette, 0) > 1) {
                return {};
            }
            MaskGlassInputs input{{parameter_bytes(fields, "0d73078eea7f27983dd584cc0100b15e", 32),
                                      parameter_bytes(fields, "7f912e10a62f38a23dd584cc01009fc7", 32),
                                      parameter_bytes(fields, "f970569d25f6172a3dd584cc0100d001", 32),
                                      parameter_bytes(fields, "65b04843d252f56d3dd584cc010082d1", 32)},
                parameter_floats(parameter_bytes(fields, "f8990f83b6bf680cf11af82501804c5f", 12)),
                parameter_floats(parameter_bytes(fields, "7bec6a1ece899e26f11af825018038b6", 12)),
                parameter_floats(parameter_bytes(fields, "2824bbaa0e31bb07c1b1a0140180db6b", 4)),
                parameter_floats(parameter_bytes(fields, "e9595af381b9d583c1b1a0140180bbf7", 4)),
                parameter_floats(parameter_bytes(fields, "8480ea6275f4668a4169ab3901800051", 8)),
                parameter_floats(parameter_bytes(fields, "03ead728229d962ac1b1a0140180fe95", 4)),
                parameter_floats(parameter_bytes(fields, "f122617f6cf6ad45c1b1a01401803887", 4)),
                little<std::uint32_t>(damage, 0),
                {}};
            if (std::ranges::any_of(input.textures, &View::empty) || input.center_tint.empty() ||
                input.edge_tint.empty() || input.height_bias.empty() || input.height_offset.empty() ||
                input.rain_scale.empty() || input.damage_scale.empty() || input.surface_scale.empty()) {
                return {};
            }
            if (little<std::uint32_t>(palette, 0)) {
                // PS 的 b1+180 非零时，按原始 t15 的首字节取 b1 调色板颜色。边缘色仍来自 t0+20。
                const auto colors = parameter_floats(parameter_bytes(fields, "caf29bd7105c4663f11af825088010a0", 124));
                if (colors.size() != 31) {
                    return {};
                }
                for (std::size_t at = 0; at < colors.size(); at += 4) {
                    input.palette.push_back({colors[at], colors[at + 1], colors[at + 2], 1.0f});
                }
            }
            return input;
        }

        /** @brief 核对输出局部透射的终端、软件顶点程序和作者实例绑定集。 */
        bool mask_glass_permutation(
            ContentRead &read, const asset::AssetRef &owner, std::uint64_t key, diagnostics::Failure &failure) {
            constexpr NativeResource static_shared{"native:frostbite:res:250047b2",
                "expressionshader/permutationshareddata/11606505508118534337",
                "fd4f94cea3223daf3aa4a897efc914555a36fad04ec7c079d57e3ba3b5f68916"};
            constexpr NativeResource static_constants{"native:frostbite:res:a19b025d",
                "expressionshader/bindingset/2011677781064198870",
                "c3c9bc58ed88e5cd9f139acedd7b0e72f365e0c6344620001dc6d103196b6b27"};
            constexpr NativeResource static_pixel{"native:frostbite:res:0e2b02f7",
                "shaders/bytecode/d01871cc-7ec1-cd72-d290-36a5dfd48542",
                "ecadd35f0102e97fcb349d083cbcca7d2f90297f1a3692286584fa8931e1006e"};
            static constexpr NativeResource static_sources[]{
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/ab3f2ba4-b4c6-d6ff-bfe2-a4332ed5b7bc",
                    "ce270f068b20b2ddb98902d01160caac67ca544ec94b8294c2f12e4609b3bada"},
                static_shared,
                static_constants,
                static_pixel,
            };
            static constexpr NativeResource alternate_sources[]{
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/93d79b9a-8cfa-a894-9595-b2ca65d42484",
                    "fe4c606ccdd84b5a87f9b716de9982d4f38330a725c35f49973bd76673c5d40d"},
                static_shared,
                static_constants,
                static_pixel,
            };
            // b01d08ad 在已选部件上保留相同的 Half4 高度、两组 UV、法线基和调色索引。
            constexpr NativeResource part_vertex{"native:frostbite:res:0e2b02f7",
                "shaders/bytecode/b01d08ad-1e5e-aa14-e8d1-974635a5119a",
                "d08c656b47e77c9b6f0ae039f8e1645835991bcf5fd7e01f752f4169d68b66b6"};
            static constexpr NativeResource part_sources[]{part_vertex, static_shared, static_constants, static_pixel};
            static constexpr NativeResource alternate_part_sources[]{
                part_vertex,
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/10972614984293046867",
                    "7a97c0fce75fcdba0cf79d090e643d976e52cbafc7baadc9c6e91f7302874cc7"},
                static_constants,
                static_pixel,
            };
            // bf2f111b 的光照图只进入 Target0。Target1 仍使用相同的局部表面输入和透射计算。
            static constexpr NativeResource lightmap_sources[]{
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/9e41ef57-5433-24f6-0773-e0ae7e0f17e4",
                    "43b24f624269a95e89940ad061454e963a0b42bbb7065d8a406ee5d3e4bc1e37"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/bf2f111b-6b51-a945-5c19-8150a3ea979e",
                    "8d0e6d473c97cc4592badc0edcd0bbe84bd4c892ffe91a1d81653d92f19652a5"},
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/1068074547533038987",
                    "4ed4703f5cd2c402e7c728ad941ccf79557ab2bc7bd1ebe0dfa6ca76ebf03734"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/17196064905627430236",
                    "0caf7d5e538a90f72ddea9710baeff5cd75d92d9d117829c72aed69e92c377ad"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/17790055194260760465",
                    "f5229c7a246eb8f5142e40eafe05a9da4a6e0372f6fa71b63962334d0f7cabe5"},
            };
            // d7e22df3 与 d01871cc 的 DXIL 函数体相同。皮肤变体另外输出原始调色板索引。
            static constexpr NativeResource posed_sources[]{
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/4992190040455416777",
                    "d794533064aff9a82f3ecde818cd683314bbe5a3f1af9bcfe0199b5df01d1199"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/17569784808227766859",
                    "9f760a4019579d10ca439b70b93a6f36c963de5300f61a685685af9a6690b89d"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/3717bafe-8ac8-8482-03db-80ab521c7557",
                    "acf983f9957d43ba26fa5c22d5b2a27c6133a05eb47d137a193b8ec54207e0e4"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/d7e22df3-8fef-29d7-ee58-2035af9d0a3b",
                    "3736e0e70ec30e1aae2c5a9c387d229d74351aa002cdfdc0201ddb225351acda"},
            };
            // 2bfe3fbf 的 Target1 与 d7e22df3 使用相同的透射运算。
            // 68606550 将法线、原始局部高度和两组 UV 写入对应的重排插值位置。
            static constexpr NativeResource posed_lightmap_sources[]{
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/11645081155411182856",
                    "d48d3b21b64bad4d2a9aee682626f980da02f55ca536a6279be76f8cd0a6614c"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/17196064905627430236",
                    "0caf7d5e538a90f72ddea9710baeff5cd75d92d9d117829c72aed69e92c377ad"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/4002341384905092407",
                    "495e529bc590923e1792362d5d77235da0b771873af122657de385798cf3c6de"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/68606550-27e0-d4f9-1361-038e70089454",
                    "9c7e585f153862bed0f55a39f4016e38edb6eca609cb60bbee85de6f2db1d3d0"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/2bfe3fbf-300d-a32e-ce4e-5072f2cdc8a5",
                    "c09196973cb254ddcc5c9b28c93c2fcaff498fb359d7c0cfadcc2697b051d4f4"},
            };
            constexpr NativePermutation terminals[]{
                {0x5693d9e55a69c492,
                    "62f981ed733ba57773e1b29fda2e4ca88d1ea4ca77da6dd46efbfea55f15ea70",
                    static_sources},
                {0xa267f684b3541fe6,
                    "f2087c613f4ad57fe168d55fe2d47d031e928ac1df9430af5bcb2c8973eda2f8",
                    alternate_sources},
                {0xa9c2e9d99ea7ed26, "3ada7cf41777a055b3199fb7ac14dd80e4b56404c03b6770ad632a871b621a61", part_sources},
                {0xe34bf3af269bf23f,
                    "1248472ac5e88691ccefc656a7f7a0058c09cd9785f7953e74fc2dc22e815100",
                    alternate_part_sources},
                {0x72264268954c6b18,
                    "84b5f218d7acbc94a909fa81a8d25060fa5ef943a372b457229f56d3fee75a6e",
                    lightmap_sources},
                {0x9a1c8044cddb6769, "1fca792c92772f1ddd3616be11438ccc97e6ba26d1a99ab8af28e35427db9b67", posed_sources},
                {0x64bb9b368b4df8ae,
                    "3d3fa1aba8ec4aa0cfbc8d1ca90571f10e53394bc0bd49672996718b12e1c922",
                    posed_lightmap_sources},
            };
            constexpr NativeResource sources[]{
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/13347339649971167564",
                    "3f3cfaccf2841954c36853ea7758c4b4b241f101a24c697dd2a2801871039d82"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/873635316803841787",
                    "7ad35c8a0b46540fcb5d21d3f72d8b030b13022b774a31629d2e14eed75b1471"},
            };
            return verified_program(read, owner, key, 0x703f03b38eba23a3, terminals, sources, failure);
        }

        asset::MaterialData mask_glass_material(
            std::uint64_t key, const std::array<std::uint32_t, 4> &indices, MaskGlassInputs &inputs) {
            auto data = color_material(key,
                "Frostbite glass mask transmission",
                mask_glass_algorithm,
                "Preview composites authored glass tint, normal and masks in the static transmission branch. Native reflected and baked lighting, global reflectance modulation, animated rain, distortion and alternate passes remain unresolved.");
            auto &instance = *data.adaptation->candidates.front().instance;
            instance.params.emplace("center_tint", std::move(inputs.center_tint));
            instance.params.emplace("edge_tint", std::move(inputs.edge_tint));
            instance.params.emplace("height_bias", std::move(inputs.height_bias));
            instance.params.emplace("height_offset", std::move(inputs.height_offset));
            instance.params.emplace("rain_scale", std::move(inputs.rain_scale));
            instance.params.emplace("damage_scale", std::move(inputs.damage_scale));
            instance.params.emplace("surface_scale", std::move(inputs.surface_scale));
            instance.params.emplace("damage_enabled", std::vector<std::uint32_t>{inputs.damage_enabled});
            if (!inputs.palette.empty()) {
                instance.params.emplace("use_vertex_tint", std::vector<std::uint32_t>{1});
            }
            constexpr std::string_view textures[]{"damage_normal", "rain_normal", "surface_mask", "local_mask"};
            constexpr std::array slots{33u, 34u, 36u, 37u};
            for (std::uint32_t index = 0; index < indices.size(); ++index) {
                data.texture_slots.push_back({slots[index], indices[index]});
                instance.textures.emplace(textures[index], material::TextureRef{indices[index]});
            }
            return data;
        }

        /** @brief 原生显示屏的 t1、t33、t34、画面分格和材质常量。 */
        struct ConsoleDisplayInputs {
            std::array<View, 2> textures;
            std::vector<float> uv_scale, uv_offset, grid_uv_scale, edge_emission;
            std::array<std::uint32_t, 2> atlas_grid;
            float emission_strength;
            bool uses_instance_light;
            View face_normal;
            std::vector<float> face_normal_uv_scale;
        };

        std::optional<ConsoleDisplayInputs> console_display_inputs(std::span<const DepotParameter> fields) {
            const auto display = parameter_bytes(fields, "04bfbe22df2bcdcc3dd584cc0100d62b", 32);
            const auto grid = parameter_bytes(fields, "ee0b92f2de833d2b3dd584cc0100f94a", 32);
            if (display.empty() || grid.empty()) {
                return {};
            }
            // bfb63159 选择值 0 关闭法线贴图，选择值 1 独立使用 t33。共享路径关闭宽角替换、UV 扰动和风化。
            constexpr std::string_view disabled[]{"dc23b0c452629d484a4fc3a10180e5c1",
                "1e46c28e801bd3764a4fc3a10180c5a9",
                "fa51252c94368e874a4fc3a101804502",
                "f12403ae2e3e47e94a4fc3a101803d27",
                "8cf5ecb726716c0f4a4fc3a101804132",
                "4cb0daa50f9531b0321179340180b748",
                "406ff3bc9313ed234a4fc3a10180e151",
                "ef730470fcf63d484a4fc3a10180c868",
                "2db90c04951494dd4a4fc3a101800519"};
            const auto zero_words = [&](std::string_view field, std::size_t size) {
                const auto value = parameter_bytes(fields, field, size);
                return !value.empty() && std::ranges::all_of(value, [](const auto byte) {
                    return byte == 0;
                });
            };
            const auto rows = parameter_bytes(fields, "88d90bee33922bda3211793401807bce", 4);
            const auto columns = parameter_bytes(fields, "c296c1d924bf57d3321179340180c137", 4);
            const auto instance_light = parameter_bytes(fields, "a08b17cbbc894a7a4a4fc3a10180a339", 4);
            if (rows.empty() || columns.empty() || instance_light.empty()) {
                return {};
            }
            const auto height = little<std::uint32_t>(rows, 0);
            const auto width = little<std::uint32_t>(columns, 0);
            const auto uses_instance_light = little<std::uint32_t>(instance_light, 0);
            if (!height || !width || height > 0x7fffffffu || width > 0x7fffffffu || uses_instance_light > 1) {
                return {};
            }
            if (!std::ranges::all_of(disabled,
                    [&](const auto field) {
                return zero_words(field, 4);
            }) ||
                !zero_words("27e18ed3991894844169ab3901802435", 8) ||
                !zero_words("b629bc87eaff06a74169ab390180c2cf", 8)) {
                return {};
            }
            ConsoleDisplayInputs inputs{{display, grid},
                parameter_floats(parameter_bytes(fields, "dce304a8916c25954169ab390180991b", 8)),
                parameter_floats(parameter_bytes(fields, "331fbd8eef9c90bc4169ab3901807a98", 8)),
                parameter_floats(parameter_bytes(fields, "3e042806bab0c76f4169ab3901800531", 8)),
                parameter_floats(parameter_bytes(fields, "2bed5be21caaacc0f11af82501806087", 12)),
                {width, height},
                0.0f,
                uses_instance_light != 0,
                {},
                {}};
            const auto grid_density = parameter_floats(parameter_bytes(fields, "864f665c1287ebaec1b1a0140180b828", 4));
            const auto strength = parameter_floats(parameter_bytes(fields, "e9bb4476bf1f3b06c1b1a01401803a02", 4));
            if (inputs.uv_scale.empty() || inputs.uv_offset.empty() || inputs.grid_uv_scale.empty() ||
                inputs.edge_emission.empty() || grid_density.empty() || strength.empty()) {
                return {};
            }
            for (auto &scale : inputs.grid_uv_scale) {
                scale *= grid_density.front();
            }
            inputs.emission_strength = strength.front();
            return inputs;
        }

        /** @brief 核对不透明显示屏的原生排列与材质绑定。 */
        bool console_display_permutation(ContentRead &read,
            const asset::AssetRef &owner,
            std::uint64_t key,
            bool float_position,
            bool shared_half_uv0,
            diagnostics::Failure &failure) {
            static constexpr std::array<NativeResource, 8> inputs{{
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/a0c74a18-c520-a701-3d0b-1753aced3db4",
                    "4d3ec00c91d0bd25bb78e977fa4a5c8be8861329c7d8bbe91956ded4d0b2dff1"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/bfb63159-b8f3-50d5-7b7c-e99eb135a0c3",
                    "8027f66a850de27422fb1d1a425c829c76212067da30d0c436af22cac2275297"},
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/3094754735732436987",
                    "70d11cdf236985da766b2ba02a52d427f0ebacc8fa3b41a630f28fe2418bdc9c"},
                {"native:frostbite:res:6a5be5db",
                    "expressionshader/bindingsignature/7474415705776073301",
                    "b088fc79799ae3957908f2fa053348755d1294ad7fcd92fd37ddd1b967824386"},
                {"native:frostbite:res:589bb36e",
                    "expressionshader/passbinding/8213971517",
                    "c46d777d2942ff40b8ed3a53ac3558e2967adab574f92395b719ce6f97f3fab3"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/2805956645380893739",
                    "7614f6a00530321d2d10f30d6b876e5550abb43829a18f34f4ef45f76cab6b66"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/6027722710294438541",
                    "93d6e9fc7eed19f078a9d30db9a45008615d421611c5551bda109b40933e7533"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/9856572467499652483",
                    "8dee69e0a07bafb10810ca890b87bb4ca5ecd36d90aebf9abfc4e538941861f0"},
            }};
            static constexpr auto float_position_inputs = [] {
                auto variant_inputs = inputs;
                variant_inputs.front() = {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/3ee7dbf0-5eb4-8a2a-8b72-08fe555fd060",
                    "657e766bb9df9b9e7d0450d18bd6a2fdfe30f571b5a09fb06a9a9657658387dd"};
                return variant_inputs;
            }();
            static constexpr auto static_panel_inputs = [] {
                auto variant_inputs = inputs;
                variant_inputs.front() = {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/57918b7a-2f18-4334-59ea-1dadab01ff75",
                    "58b8e0aa3acd8ba034661b0d90e3c5316478ac4c11ace6412d6944edc46a6bd3"};
                return variant_inputs;
            }();
            constexpr NativePermutation half_position_variant{
                0xcf444fbe39f04458, "d0f78e329e0f711c5f9f3907f6dba4331f23844a04d295d0e5a1d43e32edd838", inputs};
            constexpr NativePermutation float_position_variant{0x8f9df7ac58b4d15a,
                "ff00aabe2c70faaa1e0c25e40f3d04eefbe501ba174bdf9ba9b0241e55116dc3",
                float_position_inputs};
            // 57918b7a 直接变换原始 Half4 位置。t5 和 t8 分别读取同一物理 UV0，t16 仍保留原始面选择字。
            constexpr NativePermutation half_variants[]{half_position_variant,
                {0x8215b8ed2c555f84,
                    "473cd0e1d67378b2828fedd45468186aa3a00c29d2eb28c64db8ce67c195ba25",
                    static_panel_inputs}};
            const auto variants = float_position
                ? std::span<const NativePermutation>(&float_position_variant, 1)
                : std::span<const NativePermutation>(half_variants, shared_half_uv0 ? 2 : 1);
            return verified_program(read, owner, key, 0x9aa440ed54361fc0, variants, {}, failure);
        }

        asset::MaterialData console_display_material(std::uint64_t key,
            const std::array<std::uint32_t, 2> &indices,
            ConsoleDisplayInputs inputs,
            std::optional<std::uint32_t> face_normal) {
            auto data = color_material(key,
                "Frostbite console display surface",
                console_display_algorithm,
                inputs.uses_instance_light || inputs.atlas_grid != std::array{1u, 1u} || face_normal
                    ? "The original display atlas is sampled at zero cycle phase. The authored face selector routes the original normal and emission mask. Native frame timing, instance light shaping, exposure and auxiliary output remain unresolved."
                    : "The original static display, grid color, smoothness and geometric normal are used. The authored normal-map branch is disabled. Preview radiance uses workbench scaling. Native exposure, frame mip bias, specular response and auxiliary output remain unresolved.");
            auto &instance = *data.adaptation->candidates.front().instance;
            instance.params.emplace("uv_scale", std::move(inputs.uv_scale));
            instance.params.emplace("uv_offset", std::move(inputs.uv_offset));
            instance.params.emplace("grid_uv_scale", std::move(inputs.grid_uv_scale));
            if (inputs.atlas_grid != std::array{1u, 1u}) {
                // 原生 PS 用 frac(phase) 选格。初始相位用行列数缩放归一化 UV，与图像像素是否整除无关。
                instance.params.emplace("display_atlas_scale",
                    std::vector{1.0f / static_cast<float>(inputs.atlas_grid[0]),
                        1.0f / static_cast<float>(inputs.atlas_grid[1])});
            }
            instance.params.emplace("edge_emission", std::move(inputs.edge_emission));
            instance.params.emplace("emission_strength", std::vector{inputs.emission_strength});
            instance.params.emplace("preview_radiance_scale", std::vector{preview_radiance_scale});
            data.texture_slots = {{1, indices[0]}, {34, indices[1]}};
            instance.textures.emplace("display", material::TextureRef{indices[0]});
            instance.textures.emplace("grid", material::TextureRef{indices[1]});
            if (face_normal) {
                data.texture_slots.insert(data.texture_slots.begin() + 1, {33, *face_normal});
                instance.textures.emplace("face_normal", material::TextureRef{*face_normal});
                instance.params.emplace("select_face_normal", std::vector<std::uint32_t>{1});
                instance.params.emplace("face_normal_uv_scale", std::move(inputs.face_normal_uv_scale));
            }
            return data;
        }

        /** @brief 核对原始不透明排列关闭纹理层和高度过渡时的黑色表面。 */
        bool black_opaque_surface(ContentRead &read,
            const asset::AssetRef &owner,
            std::uint64_t key,
            std::span<const DepotParameter> fields,
            diagnostics::Failure &failure) {
            constexpr std::string_view disabled[]{
                "406ff3bc9313ed234a4fc3a10180e151", "2db90c04951494dd4a4fc3a101800519"};
            // PS 444bc18b 在 cb1[2].z 与 cb1[6].x 同为 0 时旁路三张作者纹理和高度过渡。
            if (!std::ranges::all_of(disabled, [&](const auto field) {
                const auto value = parameter_bytes(fields, field, 4);
                return !value.empty() && !little<std::uint32_t>(value, 0);
            })) {
                return unavailable_content(failure, "Frostbite opaque surface has active layer or height controls");
            }
            static constexpr NativeResource sources[]{
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/47199b56-5ddb-451f-4a79-207cce7ca3c5",
                    "e419b7600b5d78fea746ef35ad24f2425ad63d4429d38e4a06de1f8425fca3c7"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/444bc18b-bf19-2393-7377-1194a29015ec",
                    "b36dd90419b66eebcccb998121bf0c2e89f1498282ec1265c24ae3613f4292ed"},
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/14942501486665613812",
                    "1fc4f700eb986fcb24331d5dbfe179f0695cff5a1967756ede239b5db3c464df"},
                {"native:frostbite:res:6a5be5db",
                    "expressionshader/bindingsignature/7474415705776073301",
                    "b088fc79799ae3957908f2fa053348755d1294ad7fcd92fd37ddd1b967824386"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/8954170983259423201",
                    "f137e5ef1c8ffd1929125c5cee5161c25a067366a0a06b9347333edeaa5105b2"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/873635316803841787",
                    "7ad35c8a0b46540fcb5d21d3f72d8b030b13022b774a31629d2e14eed75b1471"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/3145314611154297880",
                    "9ee54338c915b4f9b8ce84649183bfc26ff8cd99c3c016b6c5e27c68d571dbe3"},
            };
            constexpr NativePermutation terminal[]{
                {0x46be6514145eabf8, "3058bcb180065c6f77ba0a2fcf20176f286efc1d12f7135c0010e55efe6dd7d8", sources},
            };
            return verified_program(read, owner, key, 0x9aa440ed54361fc0, terminal, {}, failure);
        }

        /** @brief 同一透明排列的作者底色、叠色、覆盖参数及三张原生遮罩。 */
        struct LayeredTransparentInputs {
            std::array<View, 3> textures;
            std::vector<float> base_tint, layer_tint, base_opacity;
            std::uint32_t extra_mask_enabled;
            std::vector<asset::Vec4> palette;
        };

        std::optional<LayeredTransparentInputs> layered_transparent_inputs(std::span<const DepotParameter> fields) {
            // 原始 b1+176 选择 Set2 实例颜色或由软件顶点选择字索引的 Set0 调色表。
            const auto selector = parameter_bytes(fields, "fe005debcb8e65554a4fc3a101801eb0", 4);
            const auto extra = parameter_bytes(fields, "6c4832aec023af254a4fc3a10180a84c", 4);
            if (selector.empty() || little<std::uint32_t>(selector, 0) > 1 || extra.empty()) {
                return {};
            }
            LayeredTransparentInputs result{{parameter_bytes(fields, "aa7aeb55db3959c73dd584cc01001b22", 32),
                                                parameter_bytes(fields, "605e7130afff65b13dd584cc0100a700", 32),
                                                parameter_bytes(fields, "237b0fe25bda90553dd584cc010024bb", 32)},
                parameter_floats(parameter_bytes(fields, "f8990f83b6bf680cf11af82501804c5f", 12)),
                parameter_floats(parameter_bytes(fields, "b907f0a4d3b24474f11af8250180b96b", 12)),
                parameter_floats(parameter_bytes(fields, "7324440d0f064c2ac1b1a0140180dc77", 4)),
                little<std::uint32_t>(extra, 0),
                {}};
            if (result.base_tint.empty() || result.layer_tint.empty() || result.base_opacity.empty() ||
                std::ranges::any_of(result.textures, &View::empty)) {
                return {};
            }
            if (little<std::uint32_t>(selector, 0)) {
                const auto palette = parameter_floats(parameter_bytes(fields, "caf29bd7105c4663f11af825088010a0", 124));
                if (palette.size() != 31) {
                    return {};
                }
                for (std::size_t at = 0; at < palette.size(); at += 4) {
                    result.palette.push_back({palette[at], palette[at + 1], palette[at + 2], 1.0f});
                }
            }
            return result;
        }

        /** @brief 核对透明和前景透明分支的原始 UV、覆盖关系、着色代码与混合状态。 */
        bool layered_transparent_permutations(ContentRead &read,
            const asset::AssetRef &owner,
            std::uint64_t key,
            bool &two_sided,
            diagnostics::Failure &failure) {
            static constexpr NativeResource transparent_state[]{
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/459585155998006592",
                    "a8be57ef2c5af35e5d4e01de34cae77ee530fa8e82e67b0c52289b44fdc293fe"},
            };
            static constexpr NativeResource alternate_state[]{
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/8332817245937340575",
                    "b267c2f862fd78f0382b89a4473d8f3c993bfadcf353c29a943fad960a70addf"},
            };
            static constexpr NativeResource foreground_state[]{
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/10080666294070820040",
                    "09f5068dc56b26a777cbbe9e2564cb7122f11a68336d2d802dc10f388c190498"},
            };
            static constexpr NativeResource alternate_foreground_state[]{
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/788070678909867343",
                    "8201d05fa3a2cc2b636b73dad6277b2ed0669fbbcbefcbdba9ae4686f4936a32"},
            };
            static constexpr NativeResource alternate_vertex{
                "native:frostbite:res:0e2b02f7",
                "shaders/bytecode/ae87f483-ed1d-252f-fc68-ec1d9c639eed",
                "df198bbb0de408a9aa98aa35c7865acab6fea2f8fa367406a554ad74031c89c1",
            };
            static constexpr NativeResource back_face_cull_transparent_state[]{
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/12474309461438184385",
                    "ea7029b0de875ea54c783ca87bb2b1cb1bb1b6098fc7865dc5db61d14dd34596"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/cf348346-ccd5-fd0e-670e-8f5e0fbdd054",
                    "c23964fcb90edf848155e88a84d49c9ee402b5e0d07055a67b1a2a88d62173f0"},
            };
            static constexpr NativeResource back_face_cull_foreground_state[]{
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/12139132628390000858",
                    "63f0daefb1b7bfc4540842118944b4d256e103674d6d46ec3d183fb517a07ccd"},
            };
            static constexpr NativeResource transparent_alternate_vertex[]{transparent_state[0], alternate_vertex};
            static constexpr NativeResource foreground_alternate_vertex[]{foreground_state[0], alternate_vertex};
            static constexpr NativeResource culled_transparent_alternate_vertex[]{
                back_face_cull_transparent_state[0], back_face_cull_transparent_state[1], alternate_vertex};
            static constexpr NativeResource culled_foreground_alternate_vertex[]{
                back_face_cull_foreground_state[0], alternate_vertex};
            // 1180a62a 从 t5[16] 的索引 3、4 读取两组 UV，9e5f715c 从对应的插值槽采样相同遮罩。
            static constexpr NativeResource transparent_instance_state[]{
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/15193384119377669042",
                    "d96d2ecbfb2427db4fb5ce9c6c1a7a76a7802f417462928ceea4cdb3516de7d6"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/17196064905627430236",
                    "0caf7d5e538a90f72ddea9710baeff5cd75d92d9d117829c72aed69e92c377ad"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/16309584194678802150",
                    "9ccd55fb3754257ad70def38a6dbbb9a0314aa614d9faa4685f5b1ec5a9a260f"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/1180a62a-54bf-4b6b-ec1d-d826a78ec0ab",
                    "2c41a54bd3bbe1b01b15e86a012cda312d6bb7998a023cc03a5c1f3473bcc859"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/9e5f715c-3153-3c22-4ddc-5ab1f706ecdb",
                    "33b59db61ce37d95610f46fccc0252361ef6bb818c08b28ece8f7efabc122420"},
            };
            static constexpr NativeResource foreground_instance_state[]{
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/4431856742879327266",
                    "f995080604d0ed88ae13fe9f636fade1c17eefebee4a9084e3436f2389f9fb6a"},
            };
            // cf348346 与同源片元程序只在光照切线翻转上有差别，两者共享局部颜色和覆盖运算。
            // SharedData +111 的 [2:1] 字段为 0 时双面绘制，2 时剔除背面。
            constexpr NativePermutation transparent[]{
                {0x47e67eb3898c4b69,
                    "9257a03a960c0c93f8f698b139e8003d55b9bb7ec6c14924ee79fd695ad58ef0",
                    transparent_state,
                    true},
                {0x63b2c3e509295c87,
                    "f9c99d4caeb147adcdd7f9dba8f7fff48b57991ae0dd235b6a763946b61ce52e",
                    transparent_state,
                    true},
                {0x04b7f8ffa8fedbd7,
                    "5b8f892eb80070851973fd1bbd09b3c74dfe9ed7c790c9dd0917e7e8d62184c5",
                    alternate_state,
                    true},
                {0x8779f4f1399d3cc5,
                    "792b937c3f9274a1306195de294de46acd36ad742ca7dc5df047d73f6e2fe758",
                    transparent_alternate_vertex,
                    true},
                {0xa9a2b543e2d75242,
                    "b04fd2680a20bb8c3b0a527d8c84af444da58aa6910cd5d07be6ecab63ca5bc0",
                    back_face_cull_transparent_state,
                    false},
                {0x1004f85941324bc0,
                    "e308936eccc7f5a3f61c869fd1a89dfcb3ae93fad1a73d8c21bbe8b24a1dc2c4",
                    culled_transparent_alternate_vertex,
                    false},
                {0x117a8ffedd1922b7,
                    "303e299daa50f1bd260e04247deb40c9a133fe5f2514a9a5518ff9bb0849fd88",
                    transparent_instance_state,
                    true},
            };
            constexpr NativePermutation foreground[]{
                {0xa9c6de48d0902d89,
                    "be1fbc36b537e3e8a2c3396145af4d7b719e11fbd2787bf7f20e98c0a274747e",
                    foreground_state,
                    true},
                {0x12cb79b718b931b2,
                    "9ad2a7e984d4bb42a09ccce6cb345be7fda77b365d2b9f4c3c798bd84411e71b",
                    foreground_state,
                    true},
                {0x0a88726a02c38022,
                    "50572b03f00f559b92aeb70820fd59dea50fdbeaae7e65639c5ae6b9cf24d74b",
                    alternate_foreground_state,
                    true},
                {0x69cabfd8f728ca09,
                    "30daf98074a096a3570e9459fdb04c1d308cc44d70f94226ff5a17420f80690a",
                    foreground_alternate_vertex,
                    true},
                {0xdb93d74a2e45671a,
                    "9ff27e979261e4a4a527d0a86c0989a753f85fcf002c398733318cfbcad1d541",
                    back_face_cull_foreground_state,
                    false},
                {0xbc45314f4bac648f,
                    "d4b3e0001ff640e2bc0e0420aa7af7e79d57459d285d424fa151bc307b5fef19",
                    culled_foreground_alternate_vertex,
                    false},
                {0x48e11a62de6e8ddf,
                    "c0ede214163df9f2f2f3e56044406dfca2ad1e7336fe353be253369767d822b4",
                    foreground_instance_state,
                    true},
            };
            constexpr NativeResource sources[]{
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/16371823672983922057",
                    "3b16ef1fa8bf0cbfd3432279fcceed102bdbd53260dfcbc2b67aa7d8454c2ad0"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/13654529728638495773",
                    "597a9705ee16facc8403b9fa06f8be5bb89bab4e81edd26ec920f5b8410bfd55"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/f7e9ff42-e1f4-e5d9-ed00-86b0c1b7cc80",
                    "cfc8106bd4ec250918dead1ac8166e927806d57549d3cc197679aa23bff82b87"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/2c806304-08fe-3f49-44af-4e740f519a0d",
                    "21651265f152a66a99c70bc21501e3dab21debcd5dac354e31e4375cf10f6e8f"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/346412bc-e47a-f1ec-7990-0e3bcde8486b",
                    "8ce824c40ade3f27d1a379c6d9af5daf02a01a3778f495905fda785fa22901d1"},
            };
            std::optional<bool> raster_sidedness;
            if (!verified_program(
                    read, owner, key, 0x0e0f76171ce3ac90, transparent, sources, failure, 0, &raster_sidedness) ||
                !verified_program(
                    read, owner, key, 0x7ecb5fed252a067a, foreground, {}, failure, 0, &raster_sidedness)) {
                return false;
            }
            two_sided = *raster_sidedness;
            return true;
        }

        asset::MaterialData layered_transparent_material(std::uint64_t key,
            const std::array<std::uint32_t, 3> &images,
            LayeredTransparentInputs &inputs,
            bool two_sided) {
            auto data = color_material(key,
                "Frostbite layered transparent color",
                layered_transparent_algorithm,
                "The authored transparent tint and opacity masks are available. Native lighting, fog, sampling bias and shadow contribution are unresolved.");
            auto &instance = *data.adaptation->candidates.front().instance;
            instance.state.two_sided = two_sided;
            instance.params.emplace("base_tint", std::move(inputs.base_tint));
            instance.params.emplace("layer_tint", std::move(inputs.layer_tint));
            instance.params.emplace("base_opacity", std::move(inputs.base_opacity));
            instance.params.emplace("extra_mask_enabled", std::vector<std::uint32_t>{inputs.extra_mask_enabled});
            if (!inputs.palette.empty()) {
                instance.params.emplace("use_vertex_tint", std::vector<std::uint32_t>{1});
            }
            constexpr std::string_view names[]{"base_mask", "layer_mask", "extra_mask"};
            for (std::uint32_t i = 0; i < images.size(); ++i) {
                data.texture_slots.push_back({i, images[i]});
                instance.textures.emplace(names[i], material::TextureRef{images[i]});
            }
            return data;
        }

        /** @brief PS 443460 的原始底漆，当前纹理分支从软件 t7 的 UV3 取 t33。 */
        struct VehiclePigment {
            std::vector<float> color;
            View texture;
        };

        std::optional<VehiclePigment> vehicle_pigment(std::span<const DepotParameter> fields) {
            const auto selector = parameter_bytes(fields, "6258265fc444394c4a4fc3a10180bb9e", 4);
            auto color = parameter_floats(parameter_bytes(fields, "91306dd312d2fa12f11af825018005dd", 12));
            if (selector.empty() || color.empty()) {
                return {};
            }
            switch (little<std::uint32_t>(selector, 0)) {
            case 0: {
                const auto uv = parameter_bytes(fields, "372f7dffede964064a4fc3a101805f4f", 4);
                const auto texture = parameter_bytes(fields, "9614023fd66422cd3dd584cc0100bb54", 32);
                if (uv.empty() || little<std::uint32_t>(uv, 0) != 0 || texture.empty()) {
                    return {};
                }
                return VehiclePigment{std::move(color), texture};
            }
            case 1: {
                return VehiclePigment{std::move(color), {}};
            }
            default: {
                return {};
            }
            }
        }

        bool pigment_permutation(ContentRead &read,
            const asset::AssetRef &owner,
            std::uint64_t key,
            diagnostics::Failure &failure,
            bool use_original_coats = false) {
            constexpr NativeResource original_vertex[]{{"native:frostbite:res:0e2b02f7",
                "shaders/bytecode/4577275c-a8d8-68b3-60a1-e1ebd1d3d559",
                "935bbf94d5d5e94d755272135fcce596834d6a1669684cfcb0f12a8d2c335a59"}};
            constexpr NativeResource placement_vertex[]{{"native:frostbite:res:0e2b02f7",
                "shaders/bytecode/a976e72b-fa1c-40ea-f3e6-e1b9d5ce9256",
                "9f28d77f4cf4422035d512a8a58f2f426a7e4b949f56629c1698c7ccfecd0dea"}};
            // 两条原始置换使用同一个 PS 443460 与材质常量表，顶点程序分别核验。
            const NativePermutation variants[]{{0xdf57940daf70aa76,
                                                   "10264f1884847c94fdf0839f82163de2bdf9247be6096680c31a9a5e09178fa5",
                                                   original_vertex},
                {0x9b6ac4745d89a699,
                    "108209c6169b5c4a25d034fc9da78b56499fb28df1f08e7ab2f2bd0da59122e1",
                    placement_vertex}};
            constexpr NativeResource sources[]{
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/7001277631654595475",
                    "0832bcdd50f5456a86b9dc68d3f1cb89665ba3c7c049978d10ac42953d9e37d2"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/969225041675328626",
                    "0b082710906f80176adc2a084581f0e81eae8f4af268d46cd223578cf8e1389e"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/080bbada-28da-1619-a0e9-9adfd8a1e193",
                    "61c22e3d80f32a35c377135f8bf989a62e1990a1a2a3e8bb17586c127f9e74c1"},
                // 共享描述表 s0 使用 Wrap，s1 使用 Clamp；实际各向异性受配置控制。
                {"native:frostbite:res:6a5be5db",
                    "expressionshader/bindingsignature/7474415705776073301",
                    "b088fc79799ae3957908f2fa053348755d1294ad7fcd92fd37ddd1b967824386"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/2526149639687541824",
                    "beeacd33f424c8a62bf0868bbbd5804b57be7f19aa350cb21b3387ff594f4e92"},
                {"native:frostbite:res:7d98f632",
                    "expressionshader/inputlayout/10790490811521236243",
                    "fdee64a49b6ed219de5a6b6603932b4a3456ec272e5e65ef494801cf10008da0"},
            };
            const auto binding_sources = use_original_coats ? std::span<const NativeResource>(sources)
                                                            : std::span<const NativeResource>(sources).first(3);
            return verified_program(read,
                owner,
                key,
                0x358a9d1d94f2824d,
                variants,
                binding_sources,
                failure,
                use_original_coats ? global_color_collection : 0);
        }

        asset::MaterialData pigment_material(std::uint64_t key,
            std::vector<float> pigment,
            std::string label = "Frostbite authored vehicle pigment",
            std::string_view limitation =
                "The original uniform pigment is viewable. Application of the original coatings, wear and surface lighting is unresolved.") {
            auto data = color_material(key, std::move(label), pigment_algorithm, limitation);
            data.adaptation->candidates.front().instance->params.emplace("pigment", std::move(pigment));
            return data;
        }

        /** @brief 读取线缆原生 GBuffer 目标 1 的均匀颜色，保持原程序的饱和处理。 */
        std::vector<float> cable_pigment(std::span<const DepotParameter> fields) {
            constexpr std::string_view color = "092e2d056b1c48c3f11af8250180260c";
            constexpr std::string_view roughness = "f9cfe489ff423cb2c1b1a01401803892";
            if (fields.size() != 2 || parameter_floats(parameter_bytes(fields, roughness, 4)).empty()) {
                return {};
            }
            auto rgb = parameter_floats(parameter_bytes(fields, color, 12));
            for (auto &channel : rgb) {
                channel = std::clamp(channel, 0.0f, 1.0f);
            }
            return rgb;
        }

        bool cable_permutation(ContentRead &read,
            const asset::AssetRef &owner,
            std::uint64_t key,
            diagnostics::Failure &failure,
            bool *matches_static_surface = nullptr) {
            // PS 449907 的 cb1[0].rgb 来自 BindingSet 449906 的首字段，原始输出为 saturate(rgb)。
            constexpr std::uint64_t binding = 5005167967634118441;
            constexpr NativeShaderProgram pixels[]{{"e32c295349516d5bd4cb5c6ea7ccf98e",
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/53292ce3-5149-5b6d-d4cb-5c6ea7ccf98e",
                    "3a6e7dc5d312b5238f291c9547af48351cead2aa900fe530a1f32e6d56d04be5"}}};
            constexpr NativeShaderProgram vertices[]{
                {"67ec5bf132178f69ad99308d39063c71",
                    {"native:frostbite:res:0e2b02f7",
                        "shaders/bytecode/f15bec67-1732-698f-ad99-308d39063c71",
                        "41d191d3eeb4fc604ba5f7626d4886aee1aaba4cfc81f51b35aa5e4f10109931"}},
                {"44f847554b00c38f3a0d5441bfad66dc",
                    {"native:frostbite:res:0e2b02f7",
                        "shaders/bytecode/5547f844-004b-8fc3-3a0d-5441bfad66dc",
                        "840ebc0cb86bd678fd189512347b4f8bed834401435239650f26eb199dc2d57c"}},
                {"53f887584976674581e0e479aac6b65b",
                    {"native:frostbite:res:0e2b02f7",
                        "shaders/bytecode/5887f853-7649-4567-81e0-e479aac6b65b",
                        "90f2b6e6bc9d8d2f935ba98d939fe702c48bd1b15a447f75c9254af5c9807912"}},
                {"5bfc1cb11b76fb0d855b36fd6c2fbe53",
                    {"native:frostbite:res:0e2b02f7",
                        "shaders/bytecode/b11cfc5b-761b-0dfb-855b-36fd6c2fbe53",
                        "ba7b9c07f94595581fa4eb5ae59029d1357c0895146592326656c54dd5453beb"}}};
            constexpr NativeResource sources[]{{"native:frostbite:res:a19b025d",
                "expressionshader/bindingset/5005167967634118441",
                "cb5b0a01c7b0dad35cf765525243f2b030163665730272ce3bfbe63b5d695ea9"}};
            // B11cfc5b 将 Float3 位置和独立 Half4 法线用于无风参考表面。
            constexpr std::string_view static_surface_vertices[]{"5bfc1cb11b76fb0d855b36fd6c2fbe53"};
            return verified_bound_program(read,
                owner,
                key,
                0x9aa440ed54361fc0,
                binding,
                pixels,
                vertices,
                sources,
                failure,
                0,
                static_surface_vertices,
                matches_static_surface);
        }

        asset::MaterialData cable_material(std::uint64_t key, std::vector<float> pigment) {
            return pigment_material(key,
                std::move(pigment),
                "Frostbite authored cable color",
                "The original GBuffer base color is viewable on the source mesh. Native wind pose, roughness, lighting, and the other targets are unresolved.");
        }

        /** @brief 准备无风参考线缆的原始均匀颜色、光滑度和静态几何法线。 */
        asset::MaterialData uniform_cable_material(std::uint64_t key, std::vector<float> pigment, float smoothness) {
            auto data = color_material(key,
                "Frostbite authored cable surface",
                "builtin.uniform_opaque_surface",
                "The original uniform color, geometric normal and smoothness are prepared. Runtime wind deformation "
                "and the original packed auxiliary GBuffer outputs remain unresolved.");
            auto &instance = *data.adaptation->candidates.front().instance;
            instance.params.emplace("color", std::move(pigment));
            instance.params.emplace("smoothness", std::vector{smoothness});
            return data;
        }

        /** @brief 游戏缆索排列使用源 t32 RG 法线和 A 染色权重、t33 底色以及原始光滑度。 */
        struct CableSurfaceInputs {
            std::array<View, 2> textures;
            std::vector<float> tint;
            float smoothness;
        };

        std::optional<CableSurfaceInputs> cable_surface_inputs(std::span<const DepotParameter> fields) {
            if (fields.size() != 5) {
                return {};
            }
            const auto enabled = parameter_bytes(fields, "52e5bcd05406d5ce4a4fc3a101807afe", 4);
            const auto smoothness = parameter_floats(parameter_bytes(fields, "f9cfe489ff423cb2c1b1a01401803892", 4));
            auto tint = parameter_floats(parameter_bytes(fields, "092e2d056b1c48c3f11af8250180260c", 12));
            const auto normal = parameter_bytes(fields, "634d38ada16e08043dd584cc01004bd1", 32);
            const auto color = parameter_bytes(fields, "d9dcb39060ec8f653dd584cc01007ea1", 32);
            if (enabled.empty() || little<std::uint32_t>(enabled, 0) != 1 || smoothness.empty() || tint.empty() ||
                normal.empty() || color.empty()) {
                return {};
            }
            return CableSurfaceInputs{{normal, color}, std::move(tint), smoothness.front()};
        }

        /** @brief 核对缆索活动排列及实际绑定的原生终端、资源和软件顶点程序。 */
        bool cable_surface_permutation(
            ContentRead &read, const asset::AssetRef &owner, std::uint64_t key, diagnostics::Failure &failure) {
            constexpr NativePermutation active[]{
                {0x0ad9e9cfee6c054d, "196253badf440996b2a18c19b9753fb95f2cbacd7c9b7511ad4c6dfc5e4f011e"}};
            constexpr NativeResource resources[]{
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/c9404ad4-166e-4a6b-aca0-99a2cd4afc84",
                    "06a52d8c8dca7be7690891f51bf8cc01b55caeb02157fb604028f0b4b6fdbcc6"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/cbf5933f-cbf2-a939-4863-5e18a77b25bd",
                    "3159b76b2a4230d38c5cefbf0027265717d8f4b0bb62ef87def01604deb0daf5"},
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/9646786191430043870",
                    "a11f3a7f1e1f8844fa2103c0f565a6bdf96ef5dc4ce238f09ef30ddb5dd91dc5"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/2893331866335057012",
                    "dbbac620fd5944d69210dae99307ac797454ac48b4eff10a2c33c659a2fc0de9"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/873635316803841787",
                    "7ad35c8a0b46540fcb5d21d3f72d8b030b13022b774a31629d2e14eed75b1471"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/3145314611154297880",
                    "9ee54338c915b4f9b8ce84649183bfc26ff8cd99c3c016b6c5e27c68d571dbe3"},
                {"native:frostbite:res:6a5be5db",
                    "expressionshader/bindingsignature/7474415705776073301",
                    "b088fc79799ae3957908f2fa053348755d1294ad7fcd92fd37ddd1b967824386"}};
            return verified_program(read, owner, key, 0x9aa440ed54361fc0, active, resources, failure);
        }

        asset::MaterialData cable_surface_material(
            std::uint64_t key, const std::array<std::uint32_t, 2> &indices, CableSurfaceInputs input) {
            auto data = color_material(key,
                "Frostbite authored cable surface",
                cable_surface_algorithm,
                "Original color, tangent normal and smoothness use the source textures. Camera depth requires the verified source technique. Original stencil updates, the separate shadow technique, remaining GBuffer outputs and source view mip bias remain unresolved.");
            auto &instance = *data.adaptation->candidates.front().instance;
            instance.textures.emplace("cable_surface", material::TextureRef{indices[0]});
            instance.textures.emplace("cable_color", material::TextureRef{indices[1]});
            data.texture_slots = {{32, indices[0]}, {33, indices[1]}};
            data.base_color = indices[1];
            instance.params.emplace("tint", std::move(input.tint));
            instance.params.emplace("smoothness", std::vector{input.smoothness});
            return data;
        }

        /** @brief 048108a2 的 t35、t36 使用同一 UV0，原始 b44 控制独立天气覆层。 */
        std::optional<std::array<View, 2>> packed_normal_surface_textures(
            std::span<const DepotParameter> fields, bool weather) {
            const std::pair<std::string_view, std::uint32_t> controls[]{
                {"107f331984f74a334a4fc3a1018026d8", 1},
                {"4cb0daa50f9531b0321179340180b748", 0},
                {"406ff3bc9313ed234a4fc3a10180e151", weather ? 1u : 0u},
                {"2db90c04951494dd4a4fc3a101800519", 0},
            };
            for (const auto &[header, expected] : controls) {
                const auto bytes = parameter_bytes(fields, header, 4);
                if (bytes.empty() || little<std::uint32_t>(bytes, 0) != expected) {
                    return {};
                }
            }
            const auto packed = parameter_bytes(fields, "1b62cdd2885310aa3dd584cc010035ec", 32);
            const auto color = parameter_bytes(fields, "9614023fd66422cd3dd584cc0100bb54", 32);
            if (packed.empty() || color.empty()) {
                return {};
            }
            return std::array{packed, color};
        }

        /** @brief 核对静态表面原始几何通道及像素分支的终端与绑定。 */
        bool packed_normal_surface_permutation(ContentRead &read,
            const asset::AssetRef &owner,
            std::uint64_t key,
            bool weather,
            diagnostics::Failure &failure) {
            static constexpr NativeResource primary[]{
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/d1241238-dfd6-1557-cec0-0a976bb9db14",
                    "221a32ac398ad5be2604500f6696b8bab9c028209b995af9d83f230805cc8615"},
            };
            static constexpr NativeResource backdrop[]{
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/669ef67d-a7a7-44ef-c2b3-13ab99b55c37",
                    "8e16a87b7e900d31f1f02dad845925571b483fbfaff72edd5fcb2bb513325682"},
            };
            constexpr NativePermutation active[]{
                {0xf54b7e0a35033c3f, "4222a8d284b95135c1600e0b32b5449d775b5070e7595cb25ceb4891ec97d8fe", primary},
                {0x96c3eab111ee48d0, "9ee9b57316a5a87d665c6506d0aef406db7655741c55bff2ddddc69ed2d3dfac", backdrop},
            };
            constexpr NativeResource sources[]{{"native:frostbite:res:0e2b02f7",
                                                   "shaders/bytecode/048108a2-8137-6383-5559-b182d7e34f62",
                                                   "d8c4410c63839095b1723464810016f9ddbd2a106a62c9127adcbe8cac83f37d"},
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/10646260819516433915",
                    "6f1a4d27c431b0be08f78e2846ce3467f12e84ccdd518b9f6d8771f4c97112a1"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/9133833274239606980",
                    "8053182109a43623ef38c36aa43896dd3acac56d801868aef2f0384a9aa908cb"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/873635316803841787",
                    "7ad35c8a0b46540fcb5d21d3f72d8b030b13022b774a31629d2e14eed75b1471"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/3145314611154297880",
                    "9ee54338c915b4f9b8ce84649183bfc26ff8cd99c3c016b6c5e27c68d571dbe3"},
                {"native:frostbite:res:6a5be5db",
                    "expressionshader/bindingsignature/7474415705776073301",
                    "b088fc79799ae3957908f2fa053348755d1294ad7fcd92fd37ddd1b967824386"}};
            return verified_program(
                read, owner, key, 0x9aa440ed54361fc0, active, sources, failure, weather ? global_color_collection : 0);
        }

        asset::MaterialData packed_normal_surface_material(
            std::uint64_t key, const std::array<std::uint32_t, 2> &indices, bool weather) {
            auto data = color_material(key,
                "Frostbite packed normal and smoothness surface",
                packed_normal_surface_algorithm,
                weather
                    ? "Original packed normal, smoothness and metalness use the authored weather textures and "
                      "verified global defaults. Runtime weather, sampling bias and native GBuffer outputs remain unresolved."
                    : "Original color, tangent normal and smoothness are rendered from the authored surface. "
                      "Native auxiliary GBuffer fields, view mip bias and lighting are unresolved.");
            auto &instance = *data.adaptation->candidates.front().instance;
            instance.state.two_sided = true;
            instance.textures.emplace("normal_smoothness", material::TextureRef{indices[0]});
            instance.textures.emplace("color", material::TextureRef{indices[1]});
            data.texture_slots = {{35, indices[0]}, {36, indices[1]}};
            data.base_color = indices[1];
            return data;
        }

        /** @brief PS d386af7c 的无覆盖局部表面。原 t32 为法线与遮蔽，t33 为基色与光滑度。 */
        struct TintedPackedSurfaceInputs {
            std::array<View, 2> textures;
            std::vector<float> tint;
            std::vector<float> uv_scale;
        };

        std::optional<TintedPackedSurfaceInputs> tinted_packed_surface_inputs(std::span<const DepotParameter> fields) {
            constexpr std::string_view disabled[]{"ad37ab1d799d55413211793401806c42",
                "406ff3bc9313ed234a4fc3a10180e151",
                "f29d8c567bb015094a4fc3a10180bfc2",
                "2db90c04951494dd4a4fc3a101800519"};
            for (const auto header : disabled) {
                const auto value = parameter_bytes(fields, header, 4);
                if (value.empty() || little<std::uint32_t>(value, 0) != 0) {
                    return {};
                }
            }
            TintedPackedSurfaceInputs inputs{
                {parameter_bytes(fields, "f1bcfe107be942a73dd584cc010035ec", 32),
                    parameter_bytes(fields, "026b03ba9bec30cd3dd584cc0100bb54", 32)},
                parameter_floats(parameter_bytes(fields, "0dddf51df5687210f11af82501806a68", 12)),
                {},
            };
            if (inputs.tint.empty() || std::ranges::any_of(inputs.textures, &View::empty)) {
                return {};
            }
            return inputs;
        }

        /** @brief PS 0f5c1059 的原始局部泥土，原 t37/t38 保留法线、遮蔽、色彩和光滑度。 */
        std::optional<TintedPackedSurfaceInputs> overlay_tinted_surface_inputs(std::span<const DepotParameter> fields) {
            constexpr std::string_view disabled[]{"1683f5f60ef7d5a54a4fc3a10180a585",
                "be744882ccee51a94a4fc3a10180951e",
                "b289950bdfc229f04a4fc3a101803a5f",
                "18064bb3bbff50e93211793401802e46",
                "2db90c04951494dd4a4fc3a101800519",
                "4cb0daa50f9531b0321179340180b748",
                "406ff3bc9313ed234a4fc3a10180e151",
                "f29d8c567bb015094a4fc3a10180bfc2",
                "b794734f13282f234a4fc3a10180d7b0"};
            for (const auto header : disabled) {
                const auto value = parameter_bytes(fields, header, 4);
                if (value.empty() || little<std::uint32_t>(value, 0) != 0) {
                    return {};
                }
            }
            // 编译程序仍读取细节贴图。当前四个作者强度为零，纹素值不改变局部表面输出。
            constexpr std::string_view detail_strengths[]{"3cd1b3be170a8dd7c1b1a01401800df2",
                "9ead7d23033a797dc1b1a0140180884e",
                "fc1fb331359e23b1c1b1a01401806405",
                "aecc91a88f566592c1b1a01401809b3f"};
            for (const auto header : detail_strengths) {
                const auto value = parameter_floats(parameter_bytes(fields, header, 4));
                if (value.empty() || value.front() != 0.f) {
                    return {};
                }
            }
            TintedPackedSurfaceInputs inputs{
                {parameter_bytes(fields, "6654b3e626fc97a63dd584cc010035ec", 32),
                    parameter_bytes(fields, "026b03ba9bec30cd3dd584cc0100bb54", 32)},
                parameter_floats(parameter_bytes(fields, "0417b321e81cdabaf11af82501808335", 12)),
                parameter_floats(parameter_bytes(fields, "a25393345e97c4f24169ab3901800229", 8)),
            };
            if (inputs.tint.empty() || inputs.uv_scale.empty() || std::ranges::any_of(inputs.textures, &View::empty)) {
                return {};
            }
            return inputs;
        }

        /** @brief 核对原双面绘制、局部半精度顶点程序及三个原始绑定集。 */
        bool tinted_packed_surface_permutation(ContentRead &read,
            const asset::AssetRef &owner,
            std::uint64_t key,
            bool &matched,
            diagnostics::Failure &failure) {
            constexpr NativeResource sources[]{
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/d1241238-dfd6-1557-cec0-0a976bb9db14",
                    "221a32ac398ad5be2604500f6696b8bab9c028209b995af9d83f230805cc8615"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/d386af7c-7c98-5acc-1a42-810f93c8d63d",
                    "da80268cdc7e95e919b685923094233f51aabb74612972c262af29b479d8f8f6"},
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/3985827816618433797",
                    "189280adb8983d55e12fb961aa6397ab88ac74e4b79270d8c0d9eee975abe4f2"},
                {"native:frostbite:res:7d98f632",
                    "expressionshader/inputlayout/10790490811521236243",
                    "fdee64a49b6ed219de5a6b6603932b4a3456ec272e5e65ef494801cf10008da0"},
                {"native:frostbite:res:589bb36e",
                    "expressionshader/passbinding/8213971517",
                    "c46d777d2942ff40b8ed3a53ac3558e2967adab574f92395b719ce6f97f3fab3"},
                {"native:frostbite:res:6a5be5db",
                    "expressionshader/bindingsignature/7474415705776073301",
                    "b088fc79799ae3957908f2fa053348755d1294ad7fcd92fd37ddd1b967824386"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/10134153318956745403",
                    "ea50271cc4fdfc5df49bf07f0b3c4affa94e9dab77ec3316fa068b2d7398c6fc"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/873635316803841787",
                    "7ad35c8a0b46540fcb5d21d3f72d8b030b13022b774a31629d2e14eed75b1471"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/3145314611154297880",
                    "9ee54338c915b4f9b8ce84649183bfc26ff8cd99c3c016b6c5e27c68d571dbe3"},
            };
            constexpr NativePermutation terminals[]{
                {0x0a325f358dd8caae, "ead547506a1595ea2b1630e160b350fc598489ed3846a61eb972a7c9b88e7907"},
            };
            return verified_program(
                read, owner, key, 0x9aa440ed54361fc0, terminals, sources, failure, 0, nullptr, &matched);
        }

        /** @brief 核对局部覆盖染色、视向修正与原始刚性顶点排列。 */
        bool overlay_tinted_surface_permutation(ContentRead &read,
            const asset::AssetRef &owner,
            std::uint64_t key,
            bool &matched,
            diagnostics::Failure &failure) {
            constexpr NativeResource sources[]{
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/5d41d1b4-71e4-caa0-8a4d-e7dd3c48fa4a",
                    "d3254750d5608b0d137191e6338449ee58c13743d3e3a76491144f1db545f807"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/0f5c1059-1797-b27e-32e2-0045132f6d61",
                    "78e34fad9173766493c0a27a6e5ec49375d8b28ae41e428f043afebb0ee7194a"},
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/12325200417661763369",
                    "276255217095c12c1a25928138337078f69fffad989acdcd0beaefa576a65357"},
                {"native:frostbite:res:7d98f632",
                    "expressionshader/inputlayout/10790490811521236243",
                    "fdee64a49b6ed219de5a6b6603932b4a3456ec272e5e65ef494801cf10008da0"},
                {"native:frostbite:res:589bb36e",
                    "expressionshader/passbinding/8213971517",
                    "c46d777d2942ff40b8ed3a53ac3558e2967adab574f92395b719ce6f97f3fab3"},
                {"native:frostbite:res:6a5be5db",
                    "expressionshader/bindingsignature/7474415705776073301",
                    "b088fc79799ae3957908f2fa053348755d1294ad7fcd92fd37ddd1b967824386"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/6698812139157728601",
                    "60b3545ddef65c549e9717a260f8fcf7cd571551e229aec5730981d20ad9fb9e"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/873635316803841787",
                    "7ad35c8a0b46540fcb5d21d3f72d8b030b13022b774a31629d2e14eed75b1471"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/3145314611154297880",
                    "9ee54338c915b4f9b8ce84649183bfc26ff8cd99c3c016b6c5e27c68d571dbe3"},
            };
            constexpr NativePermutation terminals[]{
                {0x8b5f1091e3656fa4, "eb2fb52b27838443740c26812f718d12a9e9681244ff150f92fa5b6724df098d"},
            };
            return verified_program(
                read, owner, key, 0x9aa440ed54361fc0, terminals, sources, failure, 0, nullptr, &matched);
        }

        /** @brief 核验使用原始世界坐标、已放置法线和 t32 网格贴图的静态不透明排列。 */
        bool projected_grid_permutation(
            ContentRead &read, const asset::AssetRef &owner, std::uint64_t key, diagnostics::Failure &failure) {
            constexpr NativePermutation active[]{
                {0xfd305feffe47332f, "899c144e661fe7e27c0958bb398e1b603db3a1a0d916d17e7063a76a8a1e7753"}};
            constexpr NativeResource inputs[]{{"native:frostbite:res:0e2b02f7",
                                                  "shaders/bytecode/92a73f0b-2df9-2c24-73e8-f7e7c772cb57",
                                                  "6ff02be857fd82256da5aa1d6e67cf9ee6216fed389525719cb3cb40e8274925"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/15eaf5d5-439a-a525-5706-7d42f4959a2d",
                    "c624b240ddc35340962ed50923f913fd9933d972a2a380fee3cdfa37143e56ab"},
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/11455952095015461282",
                    "8470fd791cc8f4cdce133300e1036706d4207741f936c7ecf6b7509f6a683f21"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/8137050460509453235",
                    "06d8ea7d7795438f1da7f479236c9bc8530dad3cbb4634f9587bcd5999977c09"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/873635316803841787",
                    "7ad35c8a0b46540fcb5d21d3f72d8b030b13022b774a31629d2e14eed75b1471"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/8832144768639493414",
                    "7d59ad417bce0146e01e47421cd02241ddf8d9a3437ad14cc1109b99821fef88"}};
            return verified_program(read, owner, key, 0x9aa440ed54361fc0, active, inputs, failure);
        }

        /** @brief 原始接收面关闭独立表面分支时，从 Set0 读取水平、垂直混合距离。 */
        /** @brief 核对读取四张地形图集并用原始 t32.R 覆盖的贴花排列。 */
        bool terrain_atlas_decal_permutation(
            ContentRead &read, const asset::AssetRef &owner, std::uint64_t key, diagnostics::Failure &failure) {
            static constexpr NativeResource first[]{
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/10583394579871033465",
                    "f2418a452cd2c2fae6fa627064030d3341b767af9bbe66c616f0832151f94bd7"},
            };
            static constexpr NativeResource alternate[]{
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/3796767496455064539",
                    "8101fd45629717aad2a219418282e402683c1512ba7cec05dce01843d2ac28c0"},
            };
            constexpr NativePermutation variants[]{
                {0xd27f2c8dca45fa29, "b5343fa7971cf7f79937aa9bc629a0f3fa9829050a1b2ce078f785ef0b9ebac2", first},
                {0x88ea5e6a523c2e1f, "a7ca436c66bb3873439ed90015077ca78c3683dbd8d4499739a9fbb0968ae44b", alternate},
            };
            constexpr NativeResource inputs[]{
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/e6b5f1fe-c059-394e-0d90-eea672fece00",
                    "976df8a3ef07c6d5af79fa2bdac13c91e57ebb7f5af8a32dd441496e7bc06bfc"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/747f05e8-d53d-a3f0-e5f9-93a2a7ec7af4",
                    "c146fb5af63569831284e452a438c846c47370b477d2723bc75abfd50990fceb"},
                {"native:frostbite:res:6a5be5db",
                    "expressionshader/bindingsignature/7474415705776073301",
                    "b088fc79799ae3957908f2fa053348755d1294ad7fcd92fd37ddd1b967824386"},
                {"native:frostbite:res:589bb36e",
                    "expressionshader/passbinding/8879409781",
                    "12aed90f48ba3e592e52d7ea51441afd2b38e25fb7683d585ee8184460429fa2"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/17060549506534122816",
                    "c861214e5a50653ed854d4cc95bdb2c883e071a3410836a5b3bd744a834824b7"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/873635316803841787",
                    "7ad35c8a0b46540fcb5d21d3f72d8b030b13022b774a31629d2e14eed75b1471"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/3145314611154297880",
                    "9ee54338c915b4f9b8ce84649183bfc26ff8cd99c3c016b6c5e27c68d571dbe3"},
            };
            return verified_program(read, owner, key, 0x22e9bcaf4a01760b, variants, inputs, failure);
        }

        /** @brief 原始接收面距离以源场景单位表示，天气分支来自当前作者选择。 */
        struct TerrainReceiverInputs {
            asset::Vec2 fade;
            bool weather, use_local_normal;
        };

        /** @brief 原生接收面在地形混合前读取 t35.RGB 和 t36.RGBA 的局部源。 */
        std::optional<std::array<View, 2>> terrain_receiver_local_surface(std::span<const DepotParameter> fields) {
            const auto normal = parameter_bytes(fields, "6654b3e626fc97a63dd584cc010035ec", 32);
            const auto color = parameter_bytes(fields, "026b03ba9bec30cd3dd584cc0100bb54", 32);
            const auto tint = parameter_floats(parameter_bytes(fields, "0417b321e81cdabaf11af82501808335", 12));
            constexpr std::array switches{"1683f5f60ef7d5a54a4fc3a10180a585", "be744882ccee51a94a4fc3a10180951e"};
            if (normal.empty() || color.empty() || tint.size() != 3 ||
                std::ranges::any_of(tint,
                    [](float value) {
                return value != 0.5f;
            }) ||
                std::ranges::any_of(switches, [&](std::string_view header) {
                const auto flag = parameter_bytes(fields, header, 4);
                return flag.empty() || little<std::uint32_t>(flag, 0) != 0;
            })) {
                return {};
            }
            return std::array{normal, color};
        }

        std::optional<TerrainReceiverInputs> terrain_receiver_inputs(std::span<const DepotParameter> fields) {
            constexpr std::array zero_controls{"18064bb3bbff50e93211793401802e46", "2db90c04951494dd4a4fc3a101800519"};
            for (const auto header : zero_controls) {
                const auto bytes = parameter_bytes(fields, header, 4);
                if (bytes.empty() || little<std::uint32_t>(bytes, 0)) {
                    return {};
                }
            }
            const auto disable_local_normal = parameter_bytes(fields, "ca8d5170e72bd1d24a4fc3a101809e57", 4);
            if (disable_local_normal.empty() || little<std::uint32_t>(disable_local_normal, 0) > 1) {
                return {};
            }
            const auto weather = parameter_bytes(fields, "406ff3bc9313ed234a4fc3a10180e151", 4);
            const auto mask_selector = parameter_bytes(fields, "4cb0daa50f9531b0321179340180b748", 4);
            if (mask_selector.empty() || little<std::uint32_t>(mask_selector, 0) > 1 ||
                (!weather.empty() && little<std::uint32_t>(weather, 0) > 1) ||
                (weather.empty() && little<std::uint32_t>(mask_selector, 0))) {
                return {};
            }
            const auto horizontal = parameter_bytes(fields, "20680dbbde12e868c1b1a01401804bb2", 4);
            const auto vertical = parameter_bytes(fields, "3815432083e0c447c1b1a01401808ee2", 4);
            if (horizontal.empty() || vertical.empty()) {
                return {};
            }
            const asset::Vec2 fade{std::bit_cast<float>(little<std::uint32_t>(horizontal, 0)),
                std::bit_cast<float>(little<std::uint32_t>(vertical, 0))};
            if (std::ranges::any_of(fade, [](float value) {
                return std::signbit(value) || !std::isfinite(value);
            })) {
                return {};
            }
            return TerrainReceiverInputs{fade,
                !weather.empty() && little<std::uint32_t>(weather, 0) != 0,
                little<std::uint32_t>(disable_local_normal, 0) == 0};
        }

        /** @brief PS 87390c3e 的原始局部纹理与独立颜色、光滑度、法线和遮蔽强度。 */
        struct TerrainDetailReceiverInputs {
            std::array<View, 4> textures;
            std::vector<float> tint, uv_scales, detail_strength;
        };

        std::optional<TerrainDetailReceiverInputs> terrain_detail_receiver_inputs(
            std::span<const DepotParameter> fields) {
            // 此路径使用切线空间 t37、原实例缩放的细节 UV，并且关闭天气和全局平面高度变化。
            constexpr std::pair<std::string_view, std::uint32_t> flags[]{
                {"1683f5f60ef7d5a54a4fc3a10180a585", 1},
                {"be744882ccee51a94a4fc3a10180951e", 0},
                {"b289950bdfc229f04a4fc3a101803a5f", 0},
                {"6928d72a7c9bd3a44a4fc3a101801587", 1},
                {"4cb0daa50f9531b0321179340180b748", 0},
                {"406ff3bc9313ed234a4fc3a10180e151", 0},
            };
            if (std::ranges::any_of(flags, [&](const auto &flag) {
                const auto bytes = parameter_bytes(fields, flag.first, 4);
                return bytes.empty() || little<std::uint32_t>(bytes, 0) != flag.second;
            })) {
                return {};
            }
            const auto alpha_min = parameter_floats(parameter_bytes(fields, "3d7e8a8daa931abcc1b1a01401803998", 4));
            const auto alpha_max = parameter_floats(parameter_bytes(fields, "9db0a76b38ee04bdc1b1a01401803998", 4));
            if (alpha_min.empty() || alpha_max.empty() || alpha_min.front() != 0.0f || alpha_max.front() != 1.0f) {
                return {};
            }

            constexpr std::array texture_fields{"cacbb34996cff4da3dd584cc0100df02",
                "b5c6cf9be796f3903dd584cc01002d5d",
                "6654b3e626fc97a63dd584cc010035ec",
                "026b03ba9bec30cd3dd584cc0100bb54"};
            TerrainDetailReceiverInputs input;
            for (std::size_t slot = 0; slot < texture_fields.size(); ++slot) {
                input.textures[slot] = parameter_bytes(fields, texture_fields[slot], 32);
                if (input.textures[slot].empty()) {
                    return {};
                }
            }
            input.tint = parameter_floats(parameter_bytes(fields, "0417b321e81cdabaf11af82501808335", 12));
            input.uv_scales = parameter_floats(parameter_bytes(fields, "a25393345e97c4f24169ab3901800229", 8));
            const auto detail_uv = parameter_floats(parameter_bytes(fields, "7557ebe4e5f3a3134169ab390180c930", 8));
            if (input.tint.empty() || input.uv_scales.empty() || detail_uv.empty()) {
                return {};
            }
            input.uv_scales.append_range(detail_uv);
            constexpr std::array strength_fields{"3cd1b3be170a8dd7c1b1a01401800df2",
                "9ead7d23033a797dc1b1a0140180884e",
                "fc1fb331359e23b1c1b1a01401806405",
                "aecc91a88f566592c1b1a01401809b3f"};
            for (const auto field : strength_fields) {
                const auto value = parameter_floats(parameter_bytes(fields, field, 4));
                if (value.empty()) {
                    return {};
                }
                input.detail_strength.push_back(value.front());
            }
            return input;
        }

        /** @brief 原始地形 ColorMap 混合模式及对应的亮度、坡度与作者强度。 */
        struct TerrainColorProjectionInputs {
            std::uint32_t mode;
            std::vector<float> ranges, strength;
        };

        std::optional<TerrainColorProjectionInputs> terrain_color_projection_inputs(std::span<const DepotParameter> fields) {
            const auto mode = parameter_bytes(fields, "2e8872c11c290d7532117934018074d1", 4);
            const auto coordinate_source = parameter_bytes(fields, "86bb87a241747934321179340180630d", 4);
            if (mode.empty() || coordinate_source.empty() ||
                little<std::uint32_t>(coordinate_source, 0) != 0) {
                return {};
            }
            const auto blend = little<std::uint32_t>(mode, 0);
            if (blend == 2) {
                const auto strength = parameter_floats(parameter_bytes(fields, "61d24ca73849ea58c1b1a0140180a093", 4));
                if (strength.empty()) {
                    return {};
                }
                return TerrainColorProjectionInputs{blend, {}, {strength.front(), 0.0f}};
            }
            if (blend != 1) {
                return {};
            }
            constexpr std::array headers{"a782c50d5038e53bc1b1a01401801f81",
                "95595c6f51fdfb3ac1b1a01401801f81",
                "6a320a56c7b61f8ac1b1a0140180bbd7",
                "0d1a87746110018bc1b1a0140180bbd7",
                "96121ee01cda76b6c1b1a014018068c8",
                "ef9c5fa9b4fc0c6ec1b1a0140180cf5e"};
            std::array<float, headers.size()> values;
            for (std::size_t n = 0; n < headers.size(); ++n) {
                const auto value = parameter_floats(parameter_bytes(fields, headers[n], 4));
                if (value.empty()) {
                    return {};
                }
                values[n] = value.front();
            }
            if (values[0] == values[1] || values[2] == values[3]) {
                return {};
            }
            return TerrainColorProjectionInputs{blend, {values.begin(), values.begin() + 4},
                {values.begin() + 4, values.end()}};
        }

        /** @brief 读取在原始 UV0 上直接混合地形图集的 t34.R，限制为已核验的作者分支。 */
        View terrain_receiver_mix_mask(std::span<const DepotParameter> fields) {
            constexpr std::pair<std::string_view, std::uint32_t> controls[]{
                {"18064bb3bbff50e93211793401802e46", 0},
                {"1ebdf4d61eac3ff54a4fc3a101809044", 1},
                {"2db90c04951494dd4a4fc3a101800519", 0},
                {"ca8d5170e72bd1d24a4fc3a101809e57", 0},
            };
            for (const auto &[field, expected] : controls) {
                const auto value = parameter_bytes(fields, field, 4);
                if (value.empty() || little<std::uint32_t>(value, 0) != expected) {
                    return {};
                }
            }
            return parameter_bytes(fields, "2b3c692428a5a59c3dd584cc01001009", 32);
        }

        /** @brief 核验遮罩接收面的 VS、PS、两种原始排列与共用地形绑定表。 */
        bool terrain_receiver_mask_permutations(ContentRead &read,
            const asset::AssetRef &owner,
            std::uint64_t key,
            bool &matched,
            diagnostics::Failure &failure) {
            constexpr NativeResource mirrored[]{{"native:frostbite:res:250047b2",
                "expressionshader/permutationshareddata/11005444573766831506",
                "74ca386470b76cd8c0ae2f2a6eafd5e386231cc011cb7c7154e871d0336c4414"}};
            constexpr NativeResource regular[]{{"native:frostbite:res:250047b2",
                "expressionshader/permutationshareddata/4574484956928191585",
                "32837851d9ff583de67678230c1e057dcaaf5e463c1a1769539e512e639cf6a8"}};
            const NativePermutation permutations[]{
                {0x4235b8c0ae35e47f, "34f6c57ef97b62ec303542d009a3df6f74716f2cdefaf7701bebff899fe9c006", mirrored},
                {0xdb7be5fbbeb97569, "ecca85a8401369ad1a5ac126fa0810ad683315e36acca4fda4418b41df997bbf", regular},
            };
            constexpr NativeResource sources[]{
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/5d41d1b4-71e4-caa0-8a4d-e7dd3c48fa4a",
                    "d3254750d5608b0d137191e6338449ee58c13743d3e3a76491144f1db545f807"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/36b57e13-ab6e-1cb3-0b58-349e57f20639",
                    "2529466230cddb7f84fb1faf39fe93309d37c0f95316a332de81b9eb9876edb7"},
                {"native:frostbite:res:7d98f632",
                    "expressionshader/inputlayout/10790490811521236243",
                    "fdee64a49b6ed219de5a6b6603932b4a3456ec272e5e65ef494801cf10008da0"},
                {"native:frostbite:res:6a5be5db",
                    "expressionshader/bindingsignature/7474415705776073301",
                    "b088fc79799ae3957908f2fa053348755d1294ad7fcd92fd37ddd1b967824386"},
                {"native:frostbite:res:589bb36e",
                    "expressionshader/passbinding/8213971517",
                    "c46d777d2942ff40b8ed3a53ac3558e2967adab574f92395b719ce6f97f3fab3"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/15751079717667468023",
                    "1b61301d8813241e6904a9e7e3cd908f1a93328ec6dff65931431cfd7367f98d"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/873635316803841787",
                    "7ad35c8a0b46540fcb5d21d3f72d8b030b13022b774a31629d2e14eed75b1471"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/3145314611154297880",
                    "9ee54338c915b4f9b8ce84649183bfc26ff8cd99c3c016b6c5e27c68d571dbe3"},
            };
            return verified_program(
                read, owner, key, 0x9aa440ed54361fc0, permutations, sources, failure, 0, nullptr, &matched);
        }

        /** @brief 核对同一个原生像素程序、实读顶点排列与地形 Set0–2、PassBinding。 */
        bool terrain_detail_receiver_permutations(ContentRead &read,
            const asset::AssetRef &owner,
            std::uint64_t key,
            bool &matched,
            bool &has_directional_lightmap,
            diagnostics::Failure &failure) {
            constexpr NativeResource direct_state[]{{"native:frostbite:res:250047b2",
                "expressionshader/permutationshareddata/16551497745325092183",
                "4202ccfe5c3d9cac55add5fee5d69814396dd6f3e07dd4f1856e5a3d44f44034"}};
            constexpr NativeResource alternate_state[]{{"native:frostbite:res:250047b2",
                "expressionshader/permutationshareddata/9945664664418703408",
                "1407286c1c3fd0a1f1e4d3a054b581f24f631e059131c9087d88ae45a91c7fbd"}};
            constexpr NativeResource lightmap_sources[]{
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/8909069541829822595",
                    "80b388829ac521cd67065d9544afc63aab3c83c2cdbe2b0b950fefe59dd33ed0"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/f573955a-59ff-06a9-b641-5849fa262550",
                    "1208f82ef8f4e6e3fda931fc600115ea2c95a6b65f5eccca6fef096425dbc3e1"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/68fa716e-ef65-57a2-c21d-27dd46f72d8c",
                    "60016a0a00b738101efd150e610546a0d6ba8aeec03e3cbc931d789620f8ad18"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/17196064905627430236",
                    "0caf7d5e538a90f72ddea9710baeff5cd75d92d9d117829c72aed69e92c377ad"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/5882165977357739701",
                    "d6df9daf48a5a189c4bda4470c8030fce3de231f19180dbacf5265f4817c666f"},
            };
            constexpr std::uint64_t lightmapped = 0x82db52c52cf83d74;
            const NativePermutation terminals[]{
                {0x6a083f93bf6ba60b, "aabddb28c7b4658905bb19380fe25a1e682639e0b337cbfa36589bed4bbe37ec", direct_state},
                {0x229e55ed8b8a6f6f,
                    "fcbf55082c63d5e2421d3bbd465fa14c155452cd54f429879bd16ce7327df51d",
                    alternate_state},
                {lightmapped, "cb1322238e9cf1c6d038d77257bb583d98eef30b04fa77b94980c3707287e4d8", lightmap_sources},
            };
            constexpr NativeResource sources[]{
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/35be7b45-7101-320e-bebc-2811b5d2b2d2",
                    "b3db172cc54b90fa81fecb2e92aee723ff6e7ec618fa6eb992369a382cb7b139"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/87390c3e-362d-11d0-902e-62a390209e32",
                    "e8bc61d2754d86754a4cc20e6d209f8a2fdea8cd99b9687694b4b355cc8454e1"},
                {"native:frostbite:res:7d98f632",
                    "expressionshader/inputlayout/10790490811521236243",
                    "fdee64a49b6ed219de5a6b6603932b4a3456ec272e5e65ef494801cf10008da0"},
                {"native:frostbite:res:6a5be5db",
                    "expressionshader/bindingsignature/7474415705776073301",
                    "b088fc79799ae3957908f2fa053348755d1294ad7fcd92fd37ddd1b967824386"},
                {"native:frostbite:res:589bb36e",
                    "expressionshader/passbinding/8213971517",
                    "c46d777d2942ff40b8ed3a53ac3558e2967adab574f92395b719ce6f97f3fab3"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/138151710563329260",
                    "d844beee15ce8672665a4cb3257022a776865af21e69943f4c03ba94052f8459"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/873635316803841787",
                    "7ad35c8a0b46540fcb5d21d3f72d8b030b13022b774a31629d2e14eed75b1471"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/3145314611154297880",
                    "9ee54338c915b4f9b8ce84649183bfc26ff8cd99c3c016b6c5e27c68d571dbe3"},
            };
            std::set<std::uint64_t> resolved;
            if (!verified_program(read,
                    owner,
                    key,
                    0x9aa440ed54361fc0,
                    terminals,
                    sources,
                    failure,
                    0,
                    nullptr,
                    &matched,
                    &resolved)) {
                return false;
            }
            has_directional_lightmap = resolved.contains(lightmapped);
            return true;
        }

        /** @brief 核对使用世界 ColorMap 的原生静态表面和完整来源绑定。 */
        bool terrain_color_projection_permutations(ContentRead &read,
            const asset::AssetRef &owner,
            std::uint64_t key,
            bool &matched,
            bool &has_directional_lightmap,
            diagnostics::Failure &failure) {
            constexpr NativeResource regular_state[]{{"native:frostbite:res:250047b2",
                "expressionshader/permutationshareddata/16587263704185760289",
                "66b69124061c6c7b94a8851f60bdf9ba1d826bdd27a2fbb969a2643d62d67fe7"}};
            constexpr NativeResource alternate_state[]{{"native:frostbite:res:250047b2",
                "expressionshader/permutationshareddata/4363410192962928420",
                "f8a750789ab8ca1249d77526df8d001696533f339ed890d5dc6505d570f8078f"}};
            constexpr NativeResource lightmap_sources[]{
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/8115953546794219925",
                    "a170ae181fcbcbed37fbcc7fb3542150ff2e3dc8e84d4d4e0c76f53f393902dd"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/79a56a49-35be-bc4c-c6c0-ed095b9c4131",
                    "b2b14ef0e34bc4303d81186691e68dea20f30ae02bc36fdd642fb8a4a2100f3c"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/4e814bf1-5f96-b0eb-c8f5-bb98186fad48",
                    "d90553637ce740df5b9ac21f2cbf5f71c7da1bf45630b2fc14089758e17847b9"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/f573955a-59ff-06a9-b641-5849fa262550",
                    "1208f82ef8f4e6e3fda931fc600115ea2c95a6b65f5eccca6fef096425dbc3e1"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/17196064905627430236",
                    "0caf7d5e538a90f72ddea9710baeff5cd75d92d9d117829c72aed69e92c377ad"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/5882165977357739701",
                    "d6df9daf48a5a189c4bda4470c8030fce3de231f19180dbacf5265f4817c666f"},
            };
            constexpr std::uint64_t lightmapped_terrain = 0x86f39779859554c7;
            constexpr std::uint64_t lightmapped_chart = 0xed4b476a3addd964;
            const NativePermutation terminals[]{
                {0xeeb822fff88960be,
                    "84de0520a750000b61b10af85e2c3a88e55ef85930740e5db1a22b2c27e0b602",
                    regular_state},
                {0x56a7369c59344148,
                    "2d1c1fbf9fbabf7693b678ef79882f292142a8c84cf2b90d66c6f21ac06094d9",
                    alternate_state},
                {lightmapped_terrain,
                    "c1e3842ac8f53541032fa10379da853e51b359346354910f1132302fccccb8c8",
                    lightmap_sources},
                {lightmapped_chart,
                    "9a78d3e0ff52d01b602c886f64b4d38d6bc9087c432f7a74f0e7367a2975c688",
                    lightmap_sources},
            };
            constexpr NativeResource sources[]{
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/35be7b45-7101-320e-bebc-2811b5d2b2d2",
                    "b3db172cc54b90fa81fecb2e92aee723ff6e7ec618fa6eb992369a382cb7b139"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/36f44866-fbf0-8ed2-085e-5e2f3f61567f",
                    "fdb64d941dacd67816a32f2f6a5c31a10c218e9ce4804a9127404f24bb192535"},
                {"native:frostbite:res:7d98f632",
                    "expressionshader/inputlayout/10790490811521236243",
                    "fdee64a49b6ed219de5a6b6603932b4a3456ec272e5e65ef494801cf10008da0"},
                {"native:frostbite:res:6a5be5db",
                    "expressionshader/bindingsignature/7474415705776073301",
                    "b088fc79799ae3957908f2fa053348755d1294ad7fcd92fd37ddd1b967824386"},
                {"native:frostbite:res:589bb36e",
                    "expressionshader/passbinding/8213971517",
                    "c46d777d2942ff40b8ed3a53ac3558e2967adab574f92395b719ce6f97f3fab3"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/17733001589226849057",
                    "c9df884828407c4168b792c66e5c6b8e6e13a9ade358f4bfe34ff14422995783"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/873635316803841787",
                    "7ad35c8a0b46540fcb5d21d3f72d8b030b13022b774a31629d2e14eed75b1471"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/3145314611154297880",
                    "9ee54338c915b4f9b8ce84649183bfc26ff8cd99c3c016b6c5e27c68d571dbe3"},
            };
            std::set<std::uint64_t> resolved;
            if (!verified_program(read,
                    owner,
                    key,
                    0x9aa440ed54361fc0,
                    terminals,
                    sources,
                    failure,
                    0,
                    nullptr,
                    &matched,
                    &resolved)) {
                return false;
            }
            has_directional_lightmap = resolved.contains(lightmapped_terrain) || resolved.contains(lightmapped_chart);
            return true;
        }

        /** @brief 核对接收面的原生 technique、顶点与像素代码、Set0–2 和虚拟纹理 PassBinding。 */
        bool terrain_receiver_permutation(ContentRead &read,
            const asset::AssetRef &owner,
            std::uint64_t key,
            bool weather,
            bool &has_directional_lightmap,
            bool &has_part_visibility,
            diagnostics::Failure &failure) {
            constexpr NativeResource mirrored_state[]{{"native:frostbite:res:250047b2",
                "expressionshader/permutationshareddata/17924221646933775729",
                "b64988f0e3233a69d115d142d32d2e9826779a003f00befe096edc577d7c8dac"}};
            constexpr NativeResource lightmap_sources[]{
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/7227136406258084787",
                    "268af4db982e27402a7a2eaecb93a82c5e34e459c519bcd74c15be3f555b24cf"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/2186ce41-fb47-e163-ad33-716b7a419707",
                    "41636932e88274861a0f75e6a805dba28e36e9ab8663f8cb187bca1243322ac5"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/cdbe89d3-6f62-6201-1572-ba91016212a0",
                    "3ae0d115fb42549a46880cfceaaf0aabb3f9d5f41539a4602bd1799c3aa97fda"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/17196064905627430236",
                    "0caf7d5e538a90f72ddea9710baeff5cd75d92d9d117829c72aed69e92c377ad"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/5882165977357739701",
                    "d6df9daf48a5a189c4bda4470c8030fce3de231f19180dbacf5265f4817c666f"},
                {"native:frostbite:res:7d98f632",
                    "expressionshader/inputlayout/10790490811521236243",
                    "fdee64a49b6ed219de5a6b6603932b4a3456ec272e5e65ef494801cf10008da0"},
            };
            constexpr NativeResource part_sources[]{
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/0e4bb782-88ce-baab-cb64-d7eaaddb75de",
                    "33da6e330185c58bf2c2ba34549ef00be283a2da2f125cc3f80b70afd61c9969"},
            };
            constexpr std::uint64_t directional_lightmap_terminal = 0x9b8e17c98ebc59c9;
            constexpr std::uint64_t part_visibility_terminal = 0x44d65f5d8e78df0b;
            // 原生 Mesh:MirroredTransform 只翻转前面绕序。场景规划按原实例变换选择对应 Vulkan 绕序。
            // cdbe89d3 在局部彩色贴图分支关闭时与 2164243d 使用相同地形响应。额外光照图产生 Target3 辐照度。
            const NativePermutation active[]{
                {0xfd40301fe2c6c534, "d427f0bacc4695fe304665243fccbd11a7613236856b3dbc2ec5f01d6c0afdd4"},
                {0x9cb0d65b0e96c344,
                    "ce14420099a645308c41a3f2266a67114768234e8622bc860863dd88696dd6ad",
                    mirrored_state},
                {part_visibility_terminal,
                    "676dede18178b9325f7b868eeb1146431a7878aa51ec86d9850672f566014b88",
                    part_sources},
                {directional_lightmap_terminal,
                    "4a337f0d2fe599107d7cd26fe305cdb46af3101a28d18464aaea1901411dcf8d",
                    lightmap_sources}};
            constexpr NativeResource sources[]{{"native:frostbite:res:0e2b02f7",
                                                   "shaders/bytecode/8c53dea7-b281-8b2a-bd5e-b76da851be76",
                                                   "1c8aa7a55edea7d25fce0b54aadcb226d87d38daa9e2a5ffbe118e8fc781d97b"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/2164243d-735e-b0d7-6d31-b3696881c6be",
                    "913186948c47097bb5cab4f7bcbbe77630cc66fa5016ab6f04363b9ac7d1b6b5"},
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/5559522210140492755",
                    "89a194cbed574b81bc9f454359588fa324ae19f8be2c206fbf388d04d1bd0f10"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/11242529681055207908",
                    "2abf7348886e3f6f5f1c7040a10fd7cc1ef25648a3bb36eb02f1165cc59a5657"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/873635316803841787",
                    "7ad35c8a0b46540fcb5d21d3f72d8b030b13022b774a31629d2e14eed75b1471"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/3145314611154297880",
                    "9ee54338c915b4f9b8ce84649183bfc26ff8cd99c3c016b6c5e27c68d571dbe3"},
                {"native:frostbite:res:6a5be5db",
                    "expressionshader/bindingsignature/7474415705776073301",
                    "b088fc79799ae3957908f2fa053348755d1294ad7fcd92fd37ddd1b967824386"},
                {"native:frostbite:res:589bb36e",
                    "expressionshader/passbinding/8213971517",
                    "c46d777d2942ff40b8ed3a53ac3558e2967adab574f92395b719ce6f97f3fab3"}};
            std::set<std::uint64_t> terminals;
            if (!verified_program(read,
                    owner,
                    key,
                    0x9aa440ed54361fc0,
                    active,
                    sources,
                    failure,
                    weather ? global_color_collection : 0,
                    nullptr,
                    nullptr,
                    &terminals)) {
                return false;
            }
            has_directional_lightmap = terminals.contains(directional_lightmap_terminal);
            has_part_visibility = terminals.contains(part_visibility_terminal);
            return true;
        }

        /** @brief 核验带局部彩色和切线法线的地形接收面，并保留原生光照图排列的缺口。 */
        bool terrain_local_surface_permutation(ContentRead &read,
            const asset::AssetRef &owner,
            std::uint64_t key,
            bool &has_directional_lightmap,
            diagnostics::Failure &failure) {
            constexpr NativeResource static_sources[]{
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/7217930234919418970",
                    "2d1b1b7eddacf54925a51a4a7e22ac123d617621f5c35677fb0f8a751fa177aa"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/35be7b45-7101-320e-bebc-2811b5d2b2d2",
                    "b3db172cc54b90fa81fecb2e92aee723ff6e7ec618fa6eb992369a382cb7b139"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/5bbe10b9-14a2-1686-30e5-23916637aa62",
                    "670059ca0ee2927f5126ad53e5c0bbf5c1247fb5c68923be4ce17bf4dc369ed2"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/873635316803841787",
                    "7ad35c8a0b46540fcb5d21d3f72d8b030b13022b774a31629d2e14eed75b1471"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/3145314611154297880",
                    "9ee54338c915b4f9b8ce84649183bfc26ff8cd99c3c016b6c5e27c68d571dbe3"},
            };
            constexpr NativeResource lightmap_sources[]{
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/8714724256611118566",
                    "e46af0afa887aa184b9748a7f9c30fa59703628ea968fc48f7e5bc1e4103359a"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/4e814bf1-5f96-b0eb-c8f5-bb98186fad48",
                    "d90553637ce740df5b9ac21f2cbf5f71c7da1bf45630b2fc14089758e17847b9"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/f573955a-59ff-06a9-b641-5849fa262550",
                    "1208f82ef8f4e6e3fda931fc600115ea2c95a6b65f5eccca6fef096425dbc3e1"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/50a70bcb-81b8-5d57-ff45-aa81f7795af0",
                    "968cbd1541ae317a99f9569a0a0fdfa6f05782d9d07b7d6a8a846791de1897be"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/17196064905627430236",
                    "0caf7d5e538a90f72ddea9710baeff5cd75d92d9d117829c72aed69e92c377ad"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/5882165977357739701",
                    "d6df9daf48a5a189c4bda4470c8030fce3de231f19180dbacf5265f4817c666f"},
            };
            constexpr std::uint64_t direct = 0x0570ab0021aa7be2;
            constexpr std::uint64_t lightmapped = 0x0829fe7d20cb3997;
            constexpr std::uint64_t mirrored_lightmapped = 0x49841f438b65cb95;
            const NativePermutation active[]{
                {direct, "0c95d85e0b9d36843621028f268315de4c2d2df3909765c953b897178d6e0669", static_sources},
                {lightmapped, "478bf4ef3b9925f32a890c9465d66cb2a82c20b20c711227fefbd27d10f286f0", lightmap_sources},
                {mirrored_lightmapped,
                    "b11b6197e89fbcadabd8bf346e7369c943db38a6af2be6c974992419536ddbbd",
                    lightmap_sources},
            };
            constexpr NativeResource sources[]{
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/7040084843453619507",
                    "64b08aab0efca32f87747599498e0c275a6ca7b0fd95887bfd2857094b9d18a9"},
                {"native:frostbite:res:7d98f632",
                    "expressionshader/inputlayout/10790490811521236243",
                    "fdee64a49b6ed219de5a6b6603932b4a3456ec272e5e65ef494801cf10008da0"},
            };
            std::set<std::uint64_t> terminals;
            if (!verified_program(
                    read, owner, key, 0x9aa440ed54361fc0, active, sources, failure, 0, nullptr, nullptr, &terminals)) {
                return false;
            }
            has_directional_lightmap = terminals.contains(lightmapped) || terminals.contains(mirrored_lightmapped);
            return true;
        }

        /** @brief 原生 GBuffer 调色板颜色分支所需的 cb1 字段与 t32–t35 引用。 */
        struct PaletteArrayInputs {
            std::array<View, 4> textures;
            std::vector<float> uv_scale;
            float palette_grid, primary_layers, secondary_layers, primary_minimum, palette_offset, primary_value,
                secondary_value, mip_bias;
        };

        std::optional<PaletteArrayInputs> palette_array_inputs(std::span<const DepotParameter> fields) {
            // PS 451876 的当前模式按顶点 Alpha 查调色表。所有八个原生子材质条目均选择调色组 0。
            const auto mode = parameter_bytes(fields, "997a949205c9067f4a4fc3a10180f1ad", 4);
            const auto groups = parameter_bytes(fields, "0670b4c75128d6aa321179340880abec", 116);
            if (mode.empty() || little<std::uint32_t>(mode, 0) != 1 || groups.empty()) {
                return {};
            }
            for (std::size_t offset = 0; offset < groups.size(); offset += 16) {
                if (little<std::uint32_t>(groups, offset)) {
                    return {};
                }
            }
            constexpr std::array<std::string_view, 4> texture_headers{"75561692f274a9ab3dd584cc0100eb31",
                "34ae5428c46a1ccf3dd584cc010041a1",
                "7712ac845a6b1ab23dd584cc0100df62",
                "2ff2f01570220a373dd584cc0100c9c8"};
            std::array<View, texture_headers.size()> textures;
            for (std::size_t n = 0; n < textures.size(); ++n) {
                textures[n] = parameter_bytes(fields, texture_headers[n], 32);
                if (textures[n].empty()) {
                    return {};
                }
            }
            auto grid = parameter_floats(parameter_bytes(fields, "da9552e4a6a329694169ab390180bd8b", 8));
            auto scale = parameter_floats(parameter_bytes(fields, "a25393345e97c4f24169ab3901800229", 8));
            auto minimum = parameter_floats(parameter_bytes(fields, "11f5afc29163f83ac1b1a014018060be", 4));
            const auto secondary = parameter_bytes(fields, "b78b379ae54cca8932117934018057fb", 4);
            const auto primary = parameter_bytes(fields, "c813732692ecdac63211793401803611", 4);
            auto offset = parameter_floats(parameter_bytes(fields, "58ea9ff0a7e49240c1b1a0140180b128", 4));
            auto primary_value = parameter_floats(parameter_bytes(fields, "a0ea874759fc5ae2c1b1a01401808308", 4));
            auto secondary_value = parameter_floats(parameter_bytes(fields, "8b122a1ef0074a58c1b1a014018005b4", 4));
            auto bias = parameter_floats(parameter_bytes(fields, "9d7279cbfdc40a90c1b1a01401803e3c", 4));
            if (grid.empty() || grid[1] <= 0.0f || scale.empty() || minimum.empty() || secondary.empty() ||
                primary.empty() || offset.empty() || primary_value.empty() || secondary_value.empty() || bias.empty() ||
                little<std::uint32_t>(secondary, 0) != 2 || little<std::uint32_t>(primary, 0) != 1) {
                return {};
            }
            return PaletteArrayInputs{textures,
                std::move(scale),
                grid[1],
                1.0f,
                2.0f,
                minimum[0],
                offset[0],
                primary_value[0],
                secondary_value[0],
                bias[0]};
        }

        bool palette_array_permutation(
            ContentRead &read, const asset::AssetRef &owner, std::uint64_t key, diagnostics::Failure &failure) {
            constexpr NativePermutation terminal[]{
                {0xe0af1530a069027f, "d8468b60ac409048c5da1167eb2c8152ea8378e862edc6f655a57c710f49e9aa"}};
            constexpr NativeResource sources[]{{"native:frostbite:res:250047b2",
                                                   "expressionshader/permutationshareddata/5448061237984481709",
                                                   "ee660bf6bdf1c3c2baedbc42f7fe7f0372ee2b9d787af3c52e82486b5e8ec446"},
                {"native:frostbite:res:6a5be5db",
                    "expressionshader/bindingsignature/7474415705776073301",
                    "b088fc79799ae3957908f2fa053348755d1294ad7fcd92fd37ddd1b967824386"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/15132767711579087407",
                    "7909c886cee1e2224cbf3263f3e12d691662cb024eb84b0b944e1af6190ae887"},
                {"native:frostbite:res:7d98f632",
                    "expressionshader/inputlayout/10790490811521236243",
                    "fdee64a49b6ed219de5a6b6603932b4a3456ec272e5e65ef494801cf10008da0"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/c86f0105-c4bb-425f-e160-b6f7807f0dea",
                    "5db12c9c6aa77c23d69cccb1c1cc829d680f2ff1867e91573a0bb7e61c223774"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/84ff6faa-8311-bcc2-5c3c-9fe6b7c41db6",
                    "c79c72c3f59a858c44873e2804536d639ef7da6be5bc443fa2c1925d142f8df1"}};
            return verified_program(read, owner, key, 0x9aa440ed54361fc0, terminal, sources, failure);
        }

        asset::MaterialData palette_array_material(
            std::uint64_t key, const std::array<std::uint32_t, 4> &images, PaletteArrayInputs inputs) {
            auto data = color_material(key,
                "Frostbite palette array color",
                palette_array_algorithm,
                "The original palette and texture-array color is viewable. Native lighting, remaining GBuffer targets and renderer-wide sampler settings are unresolved.");
            auto &instance = *data.adaptation->candidates.front().instance;
            instance.params.emplace("uv_scale", std::move(inputs.uv_scale));
            instance.params.emplace(
                "layers", std::vector<float>{inputs.palette_grid, inputs.primary_layers, inputs.secondary_layers});
            instance.params.emplace("tone",
                std::vector<float>{
                    inputs.primary_minimum, inputs.palette_offset, inputs.primary_value, inputs.secondary_value});
            instance.params.emplace("layer_mip_bias", std::vector<float>{inputs.mip_bias});
            constexpr std::string_view names[]{"palette", "noise", "secondary_layers", "primary_layers"};
            for (std::uint32_t n = 0; n < images.size(); ++n) {
                data.texture_slots.push_back({n, images[n]});
                instance.textures.emplace(names[n], material::TextureRef{images[n]});
            }
            return data;
        }

        /** @brief 原始 PS 450755 颜色输出所需的两个色表、贴图、覆盖系数及放置参数。 */
        struct LayeredTintInputs {
            std::array<View, 5> textures;
            std::vector<float> first_palette, second_palette, controls, regions;
        };

        std::optional<LayeredTintInputs> layered_tint_inputs(std::span<const DepotParameter> fields) {
            // b128 的八个选择均关闭 t32 颜色分支。本次只实现实例 b0 和 b16 为 0 的原生颜色路径。
            const auto color_switches = parameter_bytes(fields, "e5fbd240e14040984a4fc3a108800f46", 116);
            const auto detail_amount = parameter_bytes(fields, "eff38c82b5892c03c1b1a01401804387", 4);
            const auto seam_amount = parameter_bytes(fields, "5aaa919f455007aec1b1a0140180c2a9", 4);
            if (color_switches.empty() || detail_amount.empty() || seam_amount.empty() ||
                little<std::uint32_t>(detail_amount, 0) || little<std::uint32_t>(seam_amount, 0)) {
                return {};
            }
            for (std::size_t at = 0; at < color_switches.size(); at += 16) {
                if (little<std::uint32_t>(color_switches, at)) {
                    return {};
                }
            }

            LayeredTintInputs result;
            constexpr std::string_view texture_headers[]{"8c5e45dd59b236073dd584cc010031e0",
                "191d4355018e9eeb3dd584cc01006b09",
                "c7d0f65e3a71c8e73dd584cc0100557f",
                "92ea57f0e5c64e5c3dd584cc0100ef91",
                "834bf10c9f6507123dd584cc01001a85"};
            for (std::size_t n = 0; n < result.textures.size(); ++n) {
                result.textures[n] = parameter_bytes(fields, texture_headers[n], 32);
                if (result.textures[n].empty()) {
                    return {};
                }
            }
            result.first_palette = parameter_floats(parameter_bytes(fields, "b6a675c3a9c16ee5f11af8250880cef1", 124));
            result.second_palette = parameter_floats(parameter_bytes(fields, "3a74d08e36ec6de5f11af8250880cef1", 124));
            if (result.first_palette.empty() || result.second_palette.empty()) {
                return {};
            }
            result.first_palette.resize(32);
            result.second_palette.resize(32);

            constexpr std::string_view control_headers[]{"dc030247cbfddc3cc1b1a01401807756",
                "02ab0ca3007fe28dc1b1a0140180d198",
                "8338fe2f196342d7c1b1a0140180ef08",
                "789cc9bc2cbf9c2fc1b1a01401805edd",
                "aaa45caa763618dbc1b1a01401809efe"};
            for (const auto header : control_headers) {
                const auto value = parameter_floats(parameter_bytes(fields, header, 4));
                if (value.empty()) {
                    return {};
                }
                result.controls.push_back(value.front());
            }
            constexpr std::string_view region_headers[]{"0bf8b338e1e4980cc1b1a014018073aa",
                "0fe53b4d8b47e34fc1b1a0140180b9f8",
                "c2054f667d5abd7ac1b1a014018094cb",
                "b3fa5b25f31e26c9c1b1a0140180943e"};
            for (const auto header : region_headers) {
                const auto value = parameter_floats(parameter_bytes(fields, header, 4));
                if (value.empty() || value.front() < 0.f || value.front() > 1.f) {
                    return {};
                }
                result.regions.push_back(value.front());
            }
            return result;
        }

        bool layered_tint_permutation(
            ContentRead &read, const asset::AssetRef &owner, std::uint64_t key, diagnostics::Failure &failure) {
            constexpr NativeResource full_vertex[]{{"native:frostbite:res:0e2b02f7",
                "shaders/bytecode/feaa1766-c265-7c04-d072-00caaf412966",
                "1d1c5d16ee38590d177a916bd36d32d552234582888155f7ba5b939955907fb5"}};
            constexpr NativeResource float_vertex[]{{"native:frostbite:res:0e2b02f7",
                "shaders/bytecode/70624eb3-1560-5f0d-9845-88d2bce7241c",
                "ce0ab8933cfc8f171398d59b3bd88f26c7f4d061f8eb83b4150173d749f4816e"}};
            constexpr NativeResource half_vertex[]{{"native:frostbite:res:0e2b02f7",
                "shaders/bytecode/f0bb11d6-4ff5-0485-6715-c116115a2ecd",
                "c17d9ce8c7c002b86ee86cad20acefa402bd981521371b856a2e84eb805ddcb8"}};
            const NativePermutation terminals[]{
                {0x8c655bbf904400ba, "dcdb72d45685b5b65d9edacb2a062916eafd559faf568c984ff99e6ace8f5a05", full_vertex},
                {0xd649fc73ebbdc9ab, "fa3f34dc902a66da8b898f08bd74f9503c910a0da29112a280d5f20d8dccae89", float_vertex},
                {0xe5534dd7a13f06e2, "48f129b082ca1621b4939ecf392227338e7229c7c2d6e55c2062325c2a7e5867", half_vertex}};
            constexpr NativeResource sources[]{{"native:frostbite:res:250047b2",
                                                   "expressionshader/permutationshareddata/8171795979592763693",
                                                   "0e56f60afeadaca9be3c05801d8c74e1e2b7a1f82fbbc183ed28ccff148a20ba"},
                {"native:frostbite:res:6a5be5db",
                    "expressionshader/bindingsignature/7474415705776073301",
                    "b088fc79799ae3957908f2fa053348755d1294ad7fcd92fd37ddd1b967824386"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/8453720924248095450",
                    "ccbece111b8e8e184137debedc844290954479faadd6c264dfc6aa533ef02a2a"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/873635316803841787",
                    "7ad35c8a0b46540fcb5d21d3f72d8b030b13022b774a31629d2e14eed75b1471"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/2526149639687541824",
                    "beeacd33f424c8a62bf0868bbbd5804b57be7f19aa350cb21b3387ff594f4e92"},
                {"native:frostbite:res:7d98f632",
                    "expressionshader/inputlayout/10790490811521236243",
                    "fdee64a49b6ed219de5a6b6603932b4a3456ec272e5e65ef494801cf10008da0"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/2dc2b6cd-3055-9317-1298-b1008bb74302",
                    "12a87270b05b5c5ab0141ef5d324f2fcd9540f4647313c4c984a76c52c32edf0"}};
            return verified_program(
                read, owner, key, 0x9aa440ed54361fc0, terminals, sources, failure, global_color_collection);
        }

        /** @brief 读取已核验的全局参数集合及其默认字段，字段借用本次来源读取持有的字节。 */
        bool global_parameter_defaults(ContentRead &read,
            const asset::AssetRef &owner,
            const ShaderResource *&table,
            std::vector<DepotParameter> &fields,
            diagnostics::Failure &failure) {
            const ShaderResource *defaults;
            if (!read.shader_resource(owner,
                    "native:frostbite:res:f434940d",
                    "common/shaders/shaderparametercollection/common/spc_globalparameters",
                    table,
                    failure) ||
                !read.shader_resource(table->body.ref,
                    depot_type,
                    "shaderblockdepot_spc_4d73b8f7-0819-4093-b368-f6c3db3a0e42",
                    defaults,
                    failure)) {
                return false;
            }
            if (table->sha256 != "90f7d592db238f1957bfe533fa0e15e0c3b431d22f84acbeb2eb4e93e93a11fd" ||
                table->body.ref.native_key != "0xb1eb0722c5a767db" ||
                defaults->sha256 != "fa5eba71f141f8e3835b75d46c48b8afe49cef19c489bbdbe4ea5a6eb7c259ea" ||
                defaults->body.ref.native_key != "0x05c3f05a80ed1eef") {
                return unavailable_content(failure, "Frostbite parameter collection has unverified global defaults");
            }
            DepotView depot;
            DepotEntry entry;
            if (!depot.parse(defaults->body.bytes, defaults->body.location.metadata, failure) ||
                !depot.entry(0, entry, failure)) {
                return false;
            }
            const View bytes = table->body.bytes;
            if (entry.key != global_color_collection || little<std::uint64_t>(bytes, 0) != entry.key) {
                return invalid_content(failure, "Frostbite parameter collection does not match its source defaults");
            }
            return depot_parameters(entry.parameters, fields, failure);
        }

        /** @brief 按已核验描述符的原生寄存器字节偏移及长度读取浮点参数。 */
        std::vector<float> global_parameter_floats(const ShaderResource &table,
            std::span<const DepotParameter> fields,
            std::uint32_t offset,
            std::uint32_t size) {
            const View bytes = table.body.bytes;
            const auto header_at = little<std::uint32_t>(bytes, 16);
            const auto registers_at = little<std::uint32_t>(bytes, 24);
            for (std::size_t n = 0; n < little<std::uint16_t>(bytes, 12); ++n) {
                const auto field = registers_at + n * 8;
                if (little<std::uint32_t>(bytes, field) == offset && little<std::uint32_t>(bytes, field + 4) == size) {
                    return parameter_floats(
                        parameter_bytes(fields, hex_bytes(bytes.subspan(header_at + n * 16, 16)), size));
                }
            }
            return {};
        }

        /** @brief 原始投影天气覆层字段。贴图视图借用当前 Depot。 */
        struct ProjectedWeatherSource {
            std::array<View, 3> textures;
            std::vector<float> polynomial;
            float height;
            float height_gate;
            float mask_bias;
            float normal_strength;
            std::vector<float> coverage_range;
            bool instance_relative_height;
            bool use_mask_uv_projection;
        };

        std::optional<ProjectedWeatherSource> projected_weather_source(std::span<const DepotParameter> fields,
            std::uint32_t select_seed_at = 1,
            bool allow_relative_height = false,
            bool allow_mask_uv_projection = false) {
            // 其余投影和附加高度衰减必须按原始控制关闭。
            constexpr std::array zero_controls{"b794734f13282f234a4fc3a10180d7b0",
                "ef730470fcf63d484a4fc3a10180c868",
                "16c14c1b04543e484a4fc3a10180bf1a"};
            for (const auto header : zero_controls) {
                const auto control = parameter_bytes(fields, header, 4);
                if (control.empty() || little<std::uint32_t>(control, 0)) {
                    return {};
                }
            }
            const auto projection = parameter_bytes(fields, "f29d8c567bb015094a4fc3a10180bfc2", 4);
            const auto height_basis = parameter_bytes(fields, "040190b244f81e024a4fc3a10180489c", 4);
            if (projection.empty() || little<std::uint32_t>(projection, 0) > (allow_mask_uv_projection ? 1u : 0u) ||
                height_basis.empty() || little<std::uint32_t>(height_basis, 0) > (allow_relative_height ? 1u : 0u)) {
                return {};
            }
            const std::array textures{parameter_bytes(fields, "d6f89e10acf65afe3dd584cc01008535", 32),
                parameter_bytes(fields, "052b3906c96aa68a3dd584cc0100bb5d", 32),
                parameter_bytes(fields, "8a10063e74236b463dd584cc010098af", 32)};
            auto polynomial = parameter_floats(parameter_bytes(fields, "e273f36caf53da08a5e1f2de0180491c", 16));
            const auto seed = parameter_floats(parameter_bytes(fields, "96b36675eca020a4a5e1f2de0180e309", 16));
            const auto height = parameter_floats(parameter_bytes(fields, "d7b25e0143840c86c1b1a014018078b9", 4));
            const auto height_gate = parameter_floats(parameter_bytes(fields, "f3d9f5424980f359c1b1a0140180db81", 4));
            const auto coverage = parameter_floats(parameter_bytes(fields, "7dc90ef4fa9d3927c1b1a0140180882b", 4));
            const auto coverage_end = parameter_floats(parameter_bytes(fields, "ad97f6cd366163f9c1b1a014018087c6", 4));
            const auto offset = parameter_floats(parameter_bytes(fields, "622e5e3f852e91e0c1b1a01401807bb1", 4));
            const auto normal = parameter_floats(parameter_bytes(fields, "cb95e6b21899b7c6c1b1a0140180d0d8", 4));
            if (std::ranges::any_of(textures, &View::empty) || polynomial.empty() || seed.empty() || height.empty() ||
                height_gate.empty() || coverage.empty() || coverage_end.empty() || offset.empty() || normal.empty() ||
                height.front() < 0.0f || height_gate.front() < 0.0f || height_gate.front() > 1.0f ||
                coverage.front() <= 0.0f || coverage.front() > 1.0f || coverage_end.front() < 0.0f ||
                coverage_end.front() > 1.0f) {
                return {};
            }
            const auto selector = parameter_bytes(fields, "4cb0daa50f9531b0321179340180b748", 4);
            if (selector.empty() || little<std::uint32_t>(selector, 0) > 1) {
                return {};
            }
            // 作者二元选择的三次多项式在输入准备时求值。
            const float seed_value = little<std::uint32_t>(selector, 0) >= select_seed_at
                ? (seed[0] + seed[2]) + (seed[1] + seed[3])
                : seed[3];
            const float lower = 1.0f - coverage.front();
            const float upper = (std::max)(lower, 1.0f - coverage_end.front());
            return ProjectedWeatherSource{textures,
                std::move(polynomial),
                height.front(),
                height_gate.front(),
                offset.front() * std::clamp(seed_value, 0.0f, 1.0f),
                normal.front(),
                {lower, upper},
                little<std::uint32_t>(height_basis, 0) != 0,
                little<std::uint32_t>(projection, 0) != 0};
        }

        /** @brief 绑定天气覆层共用的原始全局尺度、染色和作者控制。 */
        bool bind_projected_weather_parameters(const ShaderResource &table,
            std::span<const DepotParameter> defaults,
            ProjectedWeatherSource &source,
            material::InstanceDesc &instance,
            diagnostics::Failure &failure) {
            auto scales = global_parameter_floats(table, defaults, 32, 4);
            const auto noise_scale = global_parameter_floats(table, defaults, 36, 4);
            auto tint = global_parameter_floats(table, defaults, 48, 12);
            const auto amount = global_parameter_floats(table, defaults, 60, 4);
            auto normal_range = global_parameter_floats(table, defaults, 64, 4);
            const auto normal_end = global_parameter_floats(table, defaults, 68, 4);
            if (scales.empty() || noise_scale.empty() || tint.empty() || amount.empty() || normal_range.empty() ||
                normal_end.empty()) {
                return unavailable_content(failure, "Frostbite projected weather lacks the original global fields");
            }
            scales.push_back(noise_scale.front());
            tint.push_back(amount.front());
            normal_range.push_back(normal_end.front());
            instance.params.emplace("weather_enabled", std::vector<std::uint32_t>{1});
            instance.params.emplace("weather_uv_scales", std::move(scales));
            instance.params.emplace("weather_tint", std::move(tint));
            instance.params.emplace("weather_normal_range", std::move(normal_range));
            instance.params.emplace("weather_polynomial", std::move(source.polynomial));
            instance.params.emplace("weather_height", std::vector{source.height, source.height_gate});
            instance.params.emplace("weather_coverage_range", std::move(source.coverage_range));
            instance.params.emplace("weather_mask_bias", std::vector{source.mask_bias});
            instance.params.emplace("weather_normal_strength", std::vector{source.normal_strength});
            return true;
        }

        /** @brief 保留 62a3d008 静态无发光分支的局部纹理、原区域和磨损参数。 */
        struct VehicleWeatheredInputs {
            std::array<View, 5> images;
            std::vector<float> texture_controls, surface_controls, regions;
            std::uint32_t use_secondary_color_uv;
        };

        std::optional<VehicleWeatheredInputs> vehicle_weathered_inputs(std::span<const DepotParameter> fields) {
            // Set2 b8/b100 关闭 t32 的原发光分支。Set0 b12 保留原软件顶点提供的切线架。
            constexpr std::array zero_flags{"a570de647ab3b60d4a4fc3a101801df1",
                "d1e8ce3f3e8cd6fa4a4fc3a10180917e",
                "302db56a2ed423394a4fc3a10180a7ee"};
            const auto flag = [&](std::string_view header) -> std::optional<std::uint32_t> {
                const auto field = parameter_bytes(fields, header, 4);
                return field.empty() ? std::nullopt : std::optional{little<std::uint32_t>(field, 0)};
            };
            const auto secondary_color = flag("4a248f377b468eba4a4fc3a1018051e5");
            if (!secondary_color || *secondary_color > 1u || flag("c08fa2a5f8e3e1d24a4fc3a1018007f0") != 1u ||
                !std::ranges::all_of(zero_flags, [&](auto name) {
                return flag(name) == 0u;
            })) {
                return {};
            }
            const auto scalar_list = [&](std::span<const std::string_view> headers, bool unit_interval) {
                std::vector<float> values;
                for (const auto header : headers) {
                    const auto value = parameter_floats(parameter_bytes(fields, header, 4));
                    if (value.empty() || value.front() < 0.0f || (unit_interval && value.front() > 1.0f)) {
                        return std::vector<float>{};
                    }
                    values.push_back(value.front());
                }
                return values;
            };
            constexpr std::string_view texture_fields[]{"2c593a24861c60ebc1b1a0140180049b",
                "02ab0ca3007fe28dc1b1a0140180d198",
                "8338fe2f196342d7c1b1a0140180ef08",
                "789cc9bc2cbf9c2fc1b1a01401805edd"};
            constexpr std::string_view surface_fields[]{"aaa45caa763618dbc1b1a01401809efe",
                "d173e8da64715906c1b1a014018006b8",
                "eff38c82b5892c03c1b1a01401804387",
                "671c6ba899987bd4c1b1a0140180f9d7"};
            constexpr std::string_view region_fields[]{"c2054f667d5abd7ac1b1a014018094cb",
                "0bf8b338e1e4980cc1b1a014018073aa",
                "b3fa5b25f31e26c9c1b1a0140180943e",
                "0fe53b4d8b47e34fc1b1a0140180b9f8"};
            const auto outer_wear = parameter_floats(parameter_bytes(fields, "5aaa919f455007aec1b1a0140180c2a9", 4));
            VehicleWeatheredInputs inputs{{},
                scalar_list(texture_fields, false),
                scalar_list(surface_fields, true),
                scalar_list(region_fields, true),
                *secondary_color};
            // 有界区域与 Set2 b20=0 时，原外层遮罩的起止均为一，t37.A 的归一化值不会使其通过。
            if (outer_wear.empty() || outer_wear.front() != 0.0f || inputs.texture_controls.empty() ||
                inputs.texture_controls[2] > 1.0f || inputs.texture_controls[3] > 1.0f ||
                inputs.surface_controls.empty() || inputs.regions.empty()) {
                return {};
            }
            constexpr std::string_view image_fields[]{"026b03ba9bec30cd3dd584cc0100bb54",
                "e2357396f9604ca73dd584cc010035ec",
                "fb8f6f0c501942f83dd584cc0100b6f0",
                "8c5e45dd59b236073dd584cc010031e0",
                "191d4355018e9eeb3dd584cc01006b09"};
            std::ranges::transform(image_fields, inputs.images.begin(), [&](auto header) {
                return parameter_bytes(fields, header, 32);
            });
            return std::ranges::any_of(inputs.images, &View::empty) ? std::nullopt : std::optional{std::move(inputs)};
        }

        /** @brief 核验 62a3d008 的局部表面与实际区段支持的普通或部件参考顶点。 */
        bool vehicle_weathered_permutations(ContentRead &read,
            const asset::AssetRef &owner,
            std::uint64_t key,
            bool section_parts,
            bool &matches,
            diagnostics::Failure &failure) {
            static constexpr NativeResource ordinary_vertex{"native:frostbite:res:0e2b02f7",
                "shaders/bytecode/c0dbc794-f6c5-72c1-caf3-4d0a00fe4211",
                "eef6e31ab60aa51e1c784e729d295b85742a64e795e878f91340cbe63d9dea76"};
            static constexpr NativeResource part_vertex{"native:frostbite:res:0e2b02f7",
                "shaders/bytecode/ca314b18-0976-ba54-ed0e-0dce347f9c2b",
                "58b7495814c07e5211f84d081f4802ab8da0265fc0c080388e90d257dbba8a20"};
            static constexpr NativeResource ordinary[]{
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/17341339965799825320",
                    "bda402a38dba73cfd81c6b8dd1ff04a99702fd4d97f7b7ebc48ccb223c2d7385"},
                ordinary_vertex,
            };
            static constexpr NativeResource alternate[]{
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/505947709002953681",
                    "76a544fe45f68993b5f2559795e322335e16e0bea133a3a513293a367ce38ccb"},
                ordinary_vertex,
            };
            static constexpr NativeResource ordinary_parts[]{ordinary[0], part_vertex};
            static constexpr NativeResource alternate_parts[]{alternate[0], part_vertex};
            // C-17 残骸的镜像分支保留部件顶点程序，仅切换原正面绕序。
            static constexpr NativeResource mirrored_parts[]{
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/12074005982340599246",
                    "51fb0475a9d88447f76f5bd5d6cb3e76021c1db1999e5af23c115cfee8da71f4"},
                part_vertex,
            };
            static constexpr NativePermutation terminals[]{
                {0xb3ac6c9511dd1afc, "a690f5431808cab68301e69d969ee978a5fcae37e57532a18b2cc49416e20e75", ordinary},
                {0xa28614450b446ff5, "6052889753dd45d74259cccd0f01def4990f38cbb6d91d7940216951f4b28968", alternate},
                {0x5f474246ef111ab0,
                    "4071f47eeae6d757ba5824bb0039dea0cc135186729ce24003b3aa88cbad3b07",
                    ordinary_parts},
                {0x9ff3c86b51cf8096,
                    "982d4f8e7961d3d32815f5851013c492855dd9b7dad9b324c0f23136420f65e0",
                    alternate_parts},
                {0x1a8810952dccffb4,
                    "37a2dab1f1fdcdde33f4cc497e7014ff3f3dc76eaffc9468e3662a07d17637d4",
                    mirrored_parts},
            };
            constexpr ShaderMirrorPair mirror_pairs[]{{0x9ff3c86b51cf8096, 0x1a8810952dccffb4}};
            static constexpr NativeResource sources[]{
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/14986290363929252004",
                    "cdb8610224a2515862e846fd42dddcfbec276be5402e5df009d9f82f93501a43"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/873635316803841787",
                    "7ad35c8a0b46540fcb5d21d3f72d8b030b13022b774a31629d2e14eed75b1471"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/8527768776126132776",
                    "af5644ab6875b0ffbe9cd30871462c1aa83d69325cf7cb3fb9f91f81e83d8a5c"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/62a3d008-3c28-47d9-2fd5-99643b9785a3",
                    "695e8b68430c795a65b150a1ea832bd69065ff4fcf8527838bba542e0a7ae93c"},
                {"native:frostbite:res:6a5be5db",
                    "expressionshader/bindingsignature/7474415705776073301",
                    "b088fc79799ae3957908f2fa053348755d1294ad7fcd92fd37ddd1b967824386"},
                {"native:frostbite:res:7d98f632",
                    "expressionshader/inputlayout/10790490811521236243",
                    "fdee64a49b6ed219de5a6b6603932b4a3456ec272e5e65ef494801cf10008da0"},
                {"native:frostbite:res:589bb36e",
                    "expressionshader/passbinding/8213971517",
                    "c46d777d2942ff40b8ed3a53ac3558e2967adab574f92395b719ce6f97f3fab3"},
            };
            const std::span<const NativePermutation> programs{terminals};
            return verified_program(read,
                owner,
                key,
                0x9aa440ed54361fc0,
                section_parts ? programs : programs.first(2),
                sources,
                failure,
                global_color_collection,
                nullptr,
                &matches,
                nullptr,
                mirror_pairs);
        }

        /** @brief ef20fd90 的局部区域输入，作者选项来自 Set0 和 Set2。 */
        struct RegionalDetailInputs {
            std::array<View, 6> images;
            std::vector<float> detail_uv_scale, detail_controls, texture_controls, surface_controls, regions;
        };

        std::optional<RegionalDetailInputs> regional_detail_inputs(std::span<const DepotParameter> fields) {
            const auto word = [&](std::string_view header, std::uint32_t expected) {
                const auto value = parameter_bytes(fields, header, 4);
                return !value.empty() && little<std::uint32_t>(value, 0) == expected;
            };
            // b124 启用实例比例，b136 为零时由 t33.B 选 t32 的层。b140 保留原参考光滑度响应。
            if (!word("6928d72a7c9bd3a44a4fc3a101801587", 1) || !word("5eefb185488ca405321179340180f2d7", 0) ||
                !word("38aae746110bc643321179340180b25b", 0)) {
                return {};
            }
            const auto scalars = [&](std::span<const std::string_view> headers) {
                std::vector<float> values;
                for (const auto header : headers) {
                    const auto value = parameter_floats(parameter_bytes(fields, header, 4));
                    if (value.empty() || value.front() < 0.0f) {
                        return std::vector<float>{};
                    }
                    values.push_back(value.front());
                }
                return values;
            };
            constexpr std::string_view detail[]{"22054f100fe716bdc1b1a014018016e1",
                "ae51f81092449fd2c1b1a0140180c9a7",
                "671c6ba899987bd4c1b1a0140180f9d7"};
            constexpr std::string_view texture[]{"2c593a24861c60ebc1b1a0140180049b",
                "02ab0ca3007fe28dc1b1a0140180d198",
                "8338fe2f196342d7c1b1a0140180ef08",
                "789cc9bc2cbf9c2fc1b1a01401805edd"};
            constexpr std::string_view surface[]{"aaa45caa763618dbc1b1a01401809efe",
                "d173e8da64715906c1b1a014018006b8",
                "eff38c82b5892c03c1b1a01401804387",
                "5aaa919f455007aec1b1a0140180c2a9"};
            constexpr std::string_view region[]{"c2054f667d5abd7ac1b1a014018094cb",
                "0bf8b338e1e4980cc1b1a014018073aa",
                "b3fa5b25f31e26c9c1b1a0140180943e",
                "0fe53b4d8b47e34fc1b1a0140180b9f8"};
            constexpr std::string_view images[]{"736eef00261a79d53dd584cc01002d26",
                "9ac1d6e03e85e2a93dd584cc010035ec",
                "026b03ba9bec30cd3dd584cc0100bb54",
                "fb8f6f0c501942f83dd584cc0100b6f0",
                "8c5e45dd59b236073dd584cc010031e0",
                "191d4355018e9eeb3dd584cc01006b09"};
            RegionalDetailInputs result{{},
                parameter_floats(parameter_bytes(fields, "7557ebe4e5f3a3134169ab390180c930", 8)),
                scalars(detail),
                scalars(texture),
                scalars(surface),
                scalars(region)};
            if (result.detail_uv_scale.empty() || result.detail_controls.empty() || result.texture_controls.empty() ||
                result.surface_controls.empty() || result.regions.empty() || result.texture_controls[2] > 1.f ||
                result.texture_controls[3] > 1.f || result.surface_controls[3] > 1.f) {
                return {};
            }
            std::ranges::transform(images, result.images.begin(), [&](auto header) {
                return parameter_bytes(fields, header, 32);
            });
            return std::ranges::any_of(result.images, &View::empty) ? std::nullopt : std::optional{std::move(result)};
        }

        /** @brief 核对 ef20fd90 的软件顶点程序、三个绑定集及原图区段是否需要 t10。 */
        bool regional_detail_permutations(ContentRead &read,
            const asset::AssetRef &owner,
            std::uint64_t key,
            bool section_parts,
            bool &matches,
            diagnostics::Failure &failure) {
            static constexpr NativeResource regular[]{
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/10565875166805417633",
                    "0c7b3a8b7e4414dd0db62824830b4f4b0617edb3aa60e51de92540974ad2047d"},
            };
            static constexpr NativeResource alternate[]{
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/5815860791929913142",
                    "eb3439f734813555907aa080d3fff2a65fd60ffeb320ddbbfa8c5358ccf5b8ae"},
            };
            static constexpr NativeResource parts_vertex{"native:frostbite:res:0e2b02f7",
                "shaders/bytecode/48c90f4b-1d97-5981-269a-c28290275ebe",
                "668519772b1b74ebf164c4d26bb9b863987cf89b53630e318ab4cddd0c3661f3"};
            // 29a82562 保留原矩阵、局部 UV 与切线架，常规区段不读取 t10。
            static constexpr NativeResource plain[]{regular[0],
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/29a82562-f53a-f3e8-3345-6fb5d2d301a7",
                    "5fb923213dbdc1369d86d128c85228886725d79916e6d72f55929e228c93386f"}};
            static constexpr NativeResource regular_parts[]{regular[0], parts_vertex};
            static constexpr NativeResource alternate_parts[]{alternate[0], parts_vertex};
            constexpr NativePermutation terminals[]{
                {0xebe2330ca938cb69, "ba8a38a6e65489525c6fc4f0a3fb1a8e162a9174e9a54bce6ee94031046d6ac8", plain},
                {0xeb3d465e50df1583, "fe662a77a6ecb4f54ce0731fb3d3c1263a61cff0191555a9fd9b159e3ea21d46", regular_parts},
                {0xa98c3b1c033dcfdd,
                    "a1e47ae854df2f32dbfb44b4fcbfb88c16a202b2bf3fc0dc87701768109014cb",
                    alternate_parts},
            };
            constexpr NativeResource sources[]{
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/16335826498117390077",
                    "24736459507bd46ed591dabfdb4bc284d14db54fa435e78ff07c534af6e5e3e6"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/873635316803841787",
                    "7ad35c8a0b46540fcb5d21d3f72d8b030b13022b774a31629d2e14eed75b1471"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/2526149639687541824",
                    "beeacd33f424c8a62bf0868bbbd5804b57be7f19aa350cb21b3387ff594f4e92"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/ef20fd90-0bd7-42b0-3aba-f6e8a764cdac",
                    "54ecc6721a0f279b9e958be2de9206590bae41b7f369b55364bfbda21037395a"},
                {"native:frostbite:res:6a5be5db",
                    "expressionshader/bindingsignature/7474415705776073301",
                    "b088fc79799ae3957908f2fa053348755d1294ad7fcd92fd37ddd1b967824386"},
                {"native:frostbite:res:7d98f632",
                    "expressionshader/inputlayout/10790490811521236243",
                    "fdee64a49b6ed219de5a6b6603932b4a3456ec272e5e65ef494801cf10008da0"},
                {"native:frostbite:res:589bb36e",
                    "expressionshader/passbinding/8213971517",
                    "c46d777d2942ff40b8ed3a53ac3558e2967adab574f92395b719ce6f97f3fab3"},
            };
            const std::span<const NativePermutation> programs{terminals};
            return verified_program(read,
                owner,
                key,
                0x9aa440ed54361fc0,
                section_parts ? programs : programs.first(1),
                sources,
                failure,
                global_color_collection,
                nullptr,
                &matches);
        }

        /** @brief 核对 52ec29e1 原始作者控制和静止参考状态的八个贴图槽。 */
        std::optional<std::array<View, 8>> stationary_track_inputs(std::span<const DepotParameter> fields) {
            constexpr std::array<std::string_view, 8> textures{"20bf1941f43f93ae3dd584cc0100ce70",
                "76cf0bff9ac0ca2e3dd584cc0100a613",
                "7f912e10a62f38a23dd584cc01009fc7",
                "63dbc386ab18f2f43dd584cc0100b56a",
                "5958706292d91a6f3dd584cc01001e89",
                "f1bcfe107be942a73dd584cc010035ec",
                "026b03ba9bec30cd3dd584cc0100bb54",
                "c70b68404c80f5483dd584cc010075b3"};
            std::array<View, textures.size()> references;
            std::ranges::transform(textures, references.begin(), [&](const auto header) {
                return parameter_bytes(fields, header, 32);
            });
            if (std::ranges::any_of(references, &View::empty)) {
                return {};
            }

            constexpr std::pair<std::string_view, std::uint32_t> controls[]{
                {"aa3f68e41f0f23f94a4fc3a1018097b0", 1}, // cb1.b12，启用原始覆盖分支。
                {"f9551a6752d571954a4fc3a101802974", 1}, // cb1.b28，覆盖强度取原始实例值。
                {"29170fb9bd065fef4a4fc3a101804482", 0}, // cb1.b44，停用流动雨滴。
                {"e9595af381b9d583c1b1a0140180bbf7", 0}, // cb1.b56，高度偏置。
                {"cc5b0c34342e5c304a4fc3a101802af2", 0}, // cb1.b60，停用发光颜色混合。
                {"f674ec6dbb157ba44a4fc3a101803239", 0},
                {"2824bbaa0e31bb07c1b1a0140180db6b", 0}, // t0.b0 至 b28，静态覆盖及热值。
                {"deeffdbff61c3c0cc1b1a0140180855e", 0},
                {"561bf3fcc071ee1ac1b1a0140180127a", 0},
                {"adebb46cb83c1d1fc1b1a01401803bc9", 0},
                {"e3f93ada058d6a48c1b1a01401802854", 0},
                {"a474ef85af5c6089c1b1a0140180166f", 0},
                {"e6d7e5b1bfeccc91c1b1a01401807f5e", 0},
                {"69c9b667faedc7a3c1b1a0140180972f", 0},
                {"9df03affc78b88aac1b1a01401804503", 0}, // t0.b36/b40，附着覆盖。
                {"533e30ac39f435b7c1b1a0140180e051", 0},
                {"59567081a1a92fc7c1b1a01401800e57", 0}, // t0.b112/b116，履带 UV 位移与原覆盖。
                {"4bdf4626b526a6ebc1b1a0140180342e", 0}};
            for (const auto &[header, word] : controls) {
                const auto original = parameter_bytes(fields, header, 4);
                if (original.empty() || little<std::uint32_t>(original, 0) != word) {
                    return {};
                }
            }
            return references;
        }

        /** @brief 校验原始 GBuffer 终端、软件顶点程序、着色代码和三个 BindingSet。 */
        bool stationary_track_permutation(
            ContentRead &read, const asset::AssetRef &owner, std::uint64_t key, diagnostics::Failure &failure) {
            constexpr NativePermutation terminals[]{
                {0x7cb881e50bb5e6ab, "518a58043b44a250546984cf6802df4731aa152e0d4287368aabb359d42c4dc1"}};
            constexpr NativeResource sources[]{{"native:frostbite:res:250047b2",
                                                   "expressionshader/permutationshareddata/10131403189981031012",
                                                   "8f79995b02a93be44c46394c6376c459ae5f5ebc8578f57ed1c01a5f3d9ea730"},
                {"native:frostbite:res:6a5be5db",
                    "expressionshader/bindingsignature/7474415705776073301",
                    "b088fc79799ae3957908f2fa053348755d1294ad7fcd92fd37ddd1b967824386"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/13355189531824806166",
                    "1b3f502cc13c628a79c84902d042445c0a430ad82db176e7465522e1e43506fe"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/873635316803841787",
                    "7ad35c8a0b46540fcb5d21d3f72d8b030b13022b774a31629d2e14eed75b1471"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/13438528981153035088",
                    "93088712a140eaaed7d4213b0c0b0afbb095375729d5df8eecfbe40e931ef96e"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/95c28951-9345-4e05-78b2-6fbd466c5564",
                    "bd5e9fa32c629b4db2f966115ee016de4d3a6584a5dd3c58682d5fe8182bb3c6"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/52ec29e1-0e97-48ed-6fb4-e06dd8cea635",
                    "94b76f4c6a7bf600495341e7187a3196a4a41f2ed7499d6424b56a871e3a752c"}};
            return verified_program(read, owner, key, 0x9aa440ed54361fc0, terminals, sources, failure);
        }

        /** @brief 干燥参考状态下按原始相位和 UV 采样主法线及颜色光滑度。 */
        asset::MaterialData stationary_track_material(
            std::uint64_t key, const std::array<std::uint32_t, 8> &images, bool posed, std::optional<float> phase) {
            auto material = color_material(key,
                "Frostbite reference track surface",
                primary_surface_algorithm,
                "The original track color, tangent-space normal and smoothness use the selected track phase. "
                "Simulation-driven scroll, dust, mud, rain, the packed GBuffer response and frame mip bias remain unresolved.");
            auto &instance = *material.adaptation->candidates.front().instance;
            instance.params.emplace("secondary_uv", std::vector<std::uint32_t>{0});
            instance.params.emplace("use_texture_occlusion", std::vector<std::uint32_t>{0});
            instance.params.emplace("geometry_roughness_aa", std::vector<std::uint32_t>{1});
            if (phase) {
                instance.params.emplace("paint_v_shift", std::vector<float>{*phase});
            }
            if (posed) {
                instance.params.emplace("use_posed_basis", std::vector<std::uint32_t>{1});
            }
            instance.textures.emplace("normal", material::TextureRef{images[5]});
            instance.textures.emplace("color_smoothness", material::TextureRef{images[6]});
            for (std::uint32_t n = 0; n < images.size(); ++n) {
                material.texture_slots.push_back({32 + n, images[n]});
            }
            material.base_color = images[6];
            return material;
        }

        /** @brief 解析地面及沉积物的两个原始静态默认色。 */
        bool global_coat_colors(ContentRead &read,
            const asset::AssetRef &owner,
            std::vector<float> &ground,
            std::vector<float> &deposit,
            diagnostics::Failure &failure) {
            const ShaderResource *table;
            std::vector<DepotParameter> fields;
            if (!global_parameter_defaults(read, owner, table, fields, failure)) {
                return false;
            }
            auto ground_value = global_parameter_floats(*table, fields, 180, 12);
            auto deposit_value = global_parameter_floats(*table, fields, 192, 12);
            if (ground_value.empty() || deposit_value.empty()) {
                return unavailable_content(failure, "Frostbite parameter collection lacks the original layered colors");
            }
            ground = std::move(ground_value);
            deposit = std::move(deposit_value);
            return true;
        }

        /** @brief 原始车辆 PS 443460 使用的 t35/t36 与各层涂装参数。 */
        struct VehicleCoatInputs {
            std::array<View, 2> textures;
            std::vector<float> controls, regions, upper_coat, wear, wear_vertex_influence;
        };

        /** @brief PS 443460 的原始两组法线输入及底漆光滑度。 */
        struct VehicleCoatSurfaceInputs {
            std::array<View, 2> textures;
            std::vector<float> normal_controls, smoothness;
        };

        std::optional<VehicleCoatSurfaceInputs> vehicle_coat_surface_inputs(std::span<const DepotParameter> fields) {
            VehicleCoatSurfaceInputs surface;
            surface.textures = {parameter_bytes(fields, "7a2262be6a1db8113dd584cc010010a1", 32),
                parameter_bytes(fields, "fb8f6f0c501942f83dd584cc0100b6f0", 32)};
            if (surface.textures[0].empty() || surface.textures[1].empty()) {
                return {};
            }
            constexpr std::string_view normal_headers[]{"fadbe13393824412c1b1a01401802832",
                "2c593a24861c60ebc1b1a0140180049b",
                "54dd5c8eb34e3fdac1b1a0140180b875",
                "671c6ba899987bd4c1b1a0140180f9d7"};
            for (const auto header : normal_headers) {
                const auto value = parameter_floats(parameter_bytes(fields, header, 4));
                if (value.empty()) {
                    return {};
                }
                surface.normal_controls.push_back(value.front());
            }
            constexpr std::string_view smoothness_headers[]{
                "da194d5bb7a244fcc1b1a01401803336", "3e5df69499590897c1b1a01401800c39"};
            for (const auto header : smoothness_headers) {
                const auto value = parameter_floats(parameter_bytes(fields, header, 4));
                if (value.empty()) {
                    return {};
                }
                surface.smoothness.push_back(value.front());
            }
            return surface;
        }

        std::optional<VehicleCoatInputs> vehicle_coat_inputs(std::span<const DepotParameter> fields) {
            VehicleCoatInputs result;
            result.wear = parameter_floats(parameter_bytes(fields, "eff38c82b5892c03c1b1a01401804387", 4));
            result.upper_coat = parameter_floats(parameter_bytes(fields, "5aaa919f455007aec1b1a0140180c2a9", 4));
            if (result.wear.empty() || result.wear.front() < 0.f || result.wear.front() > 1.f ||
                result.upper_coat.empty() || result.upper_coat.front() < 0.f || result.upper_coat.front() > 1.f) {
                return {};
            }
            if (result.wear.front() != 0.f) {
                result.wear_vertex_influence =
                    parameter_floats(parameter_bytes(fields, "d173e8da64715906c1b1a014018006b8", 4));
                if (result.wear_vertex_influence.empty()) {
                    return {};
                }
            }
            result.textures = {parameter_bytes(fields, "8c5e45dd59b236073dd584cc010031e0", 32),
                parameter_bytes(fields, "191d4355018e9eeb3dd584cc01006b09", 32)};
            if (result.textures[0].empty() || result.textures[1].empty()) {
                return {};
            }
            constexpr std::string_view control_headers[]{"02ab0ca3007fe28dc1b1a0140180d198",
                "8338fe2f196342d7c1b1a0140180ef08",
                "789cc9bc2cbf9c2fc1b1a01401805edd",
                "aaa45caa763618dbc1b1a01401809efe"};
            for (const auto header : control_headers) {
                const auto value = parameter_floats(parameter_bytes(fields, header, 4));
                if (value.empty()) {
                    return {};
                }
                result.controls.push_back(value.front());
            }
            constexpr std::string_view region_headers[]{"0bf8b338e1e4980cc1b1a014018073aa",
                "0fe53b4d8b47e34fc1b1a0140180b9f8",
                "c2054f667d5abd7ac1b1a014018094cb",
                "b3fa5b25f31e26c9c1b1a0140180943e"};
            for (const auto header : region_headers) {
                const auto value = parameter_floats(parameter_bytes(fields, header, 4));
                if (value.empty() || value.front() < 0.f || value.front() > 1.f) {
                    return {};
                }
                result.regions.push_back(value.front());
            }
            return result;
        }

        asset::MaterialData vehicle_coat_material(std::uint64_t key,
            std::span<const std::uint32_t> images,
            std::vector<float> pigment,
            VehicleCoatInputs inputs,
            std::optional<VehicleCoatSurfaceInputs> surface,
            std::vector<float> ground,
            std::vector<float> deposit) {
            auto data = color_material(key,
                surface ? "Frostbite vehicle coat surface" : "Frostbite vehicle coat color",
                surface ? vehicle_coat_surface_algorithm : vehicle_coat_algorithm,
                surface
                    ? "The original coat RGB, local normal, smoothness and vertex occlusion use their authored inputs. "
                      "The original specular occlusion, deferred lighting, runtime overrides and sampler biases are unresolved."
                    : "The original vehicle RGB uses authored coat parameters and textures. Runtime environment overrides, "
                      "sampler anisotropy and bias, and the other GBuffer targets are unresolved.");
            auto &instance = *data.adaptation->candidates.front().instance;
            instance.params.emplace("pigment", std::move(pigment));
            instance.params.emplace("controls", std::move(inputs.controls));
            instance.params.emplace("regions", std::move(inputs.regions));
            instance.params.emplace("upper_coat", std::move(inputs.upper_coat));
            instance.params.emplace("ground_color", std::move(ground));
            instance.params.emplace("deposit_color", std::move(deposit));
            if (!inputs.wear_vertex_influence.empty()) {
                instance.params.emplace("wear", std::move(inputs.wear));
                instance.params.emplace("wear_vertex_influence", std::move(inputs.wear_vertex_influence));
            }
            constexpr std::string_view names[]{"detail", "coverage"};
            for (std::uint32_t n = 0; n < std::size(names); ++n) {
                data.texture_slots.push_back({n + 3, images[n]});
                instance.textures.emplace(names[n], material::TextureRef{images[n]});
            }
            instance.params.emplace("textured_pigment", std::vector<float>{images.size() >= 3 ? 1.0f : 0.0f});
            if (images.size() >= 3) {
                data.texture_slots.push_back({1, images[2]});
                instance.textures.emplace("pigment_texture", material::TextureRef{images[2]});
            }
            if (surface) {
                instance.params.emplace("normal_controls", std::move(surface->normal_controls));
                instance.params.emplace("smoothness", std::move(surface->smoothness));
                instance.textures.emplace("flake_normal", material::TextureRef{images[3]});
                instance.textures.emplace("weather_normal", material::TextureRef{images[4]});
                data.texture_slots.push_back({0, images[3]});
                data.texture_slots.push_back({2, images[4]});
            }
            return data;
        }

        asset::MaterialData layered_tint_material(std::uint64_t key,
            const std::array<std::uint32_t, 5> &images,
            LayeredTintInputs inputs,
            std::vector<float> ground,
            std::vector<float> deposit) {
            auto data = color_material(key,
                "Frostbite layered tint color",
                layered_tint_algorithm,
                "The original layered RGB is viewable with authored defaults. Runtime environment overrides, sampling bias and other GBuffer targets are unresolved.");
            auto &instance = *data.adaptation->candidates.front().instance;
            instance.params.emplace("first_palette", std::move(inputs.first_palette));
            instance.params.emplace("second_palette", std::move(inputs.second_palette));
            instance.params.emplace("region_amount", std::vector<float>{inputs.controls.back()});
            inputs.controls.pop_back();
            instance.params.emplace("controls", std::move(inputs.controls));
            instance.params.emplace("regions", std::move(inputs.regions));
            instance.params.emplace("ground_color", std::move(ground));
            instance.params.emplace("deposit_color", std::move(deposit));
            constexpr std::string_view names[]{"detail", "deposit", "first_layer", "second_layer", "layer_mask"};
            for (std::uint32_t n = 0; n < images.size(); ++n) {
                data.texture_slots.push_back({n + 2, images[n]});
                instance.textures.emplace(names[n], material::TextureRef{images[n]});
            }
            return data;
        }

        bool layered_tint_vertex_inputs(const MeshSectionSource &section,
            const asset::MeshData &mesh,
            material::VertexMaterialInputs &inputs,
            diagnostics::Failure &failure) {
            const auto &selectors = section.vertex_material_selectors;
            if (!mesh.uvs || !mesh.normals || section.second_uv.size() != mesh.positions.size() ||
                section.additional_uv[0].size() != mesh.positions.size() ||
                section.additional_uv[1].size() != mesh.positions.size() || selectors.size() != mesh.positions.size()) {
                return unavailable_content(
                    failure, "Frostbite layered tint requires four original UVs and its selector");
            }
            if (std::ranges::any_of(mesh.triangles, [&](const auto &triangle) {
                return selectors[triangle[0]] != selectors[triangle[1]] ||
                    selectors[triangle[0]] != selectors[triangle[2]];
            })) {
                return unavailable_content(
                    failure, "Frostbite layered tint requires a single original selector per triangle");
            }
            inputs.texcoords = {*mesh.uvs, section.second_uv, section.additional_uv[0], section.additional_uv[1]};
            auto &colors = inputs.colors.emplace<std::vector<asset::Vec4>>();
            colors.reserve(selectors.size());
            for (const auto selector : selectors) {
                colors.push_back({float((std::min)(selector, std::uint8_t{7})) / 7.f, 0.f, 0.f, 1.f});
            }
            return true;
        }

        /** @brief 使用原生独立颜色与深度遮罩的静态针叶卡片。 */
        struct FoliageInputs {
            std::array<View, 2> textures;
            std::vector<float> first_tint, second_tint;
            float tint_amount;
            float angle_falloff;
            bool uniform_tint_weight;
            bool vertex_tint_position;
            View volume;
            float volume_tint_amount;
            View tangent_normal;
        };

        std::optional<FoliageInputs> foliage_inputs(std::span<const DepotParameter> fields) {
            const auto color = parameter_bytes(fields, "3edd239c325936cd3dd584cc0100bb54", 32);
            const auto mask = parameter_bytes(fields, "76cbed7c2edee1b03dd584cc010005d4", 32);
            if (color.empty() || mask.empty()) {
                return {};
            }
            // 两个原始颜色程序的 cb1 +60 控制季相，cb1 +68 控制 t32 三维色变。
            const auto season = parameter_bytes(fields, "2db90c04951494dd4a4fc3a101800519", 4);
            const auto volume_enabled = parameter_bytes(fields, "406ff3bc9313ed234a4fc3a10180e151", 4);
            if (season.empty() || little<std::uint32_t>(season, 0) || volume_enabled.empty() ||
                little<std::uint32_t>(volume_enabled, 0) > 1) {
                return {};
            }
            View volume;
            float volume_tint_amount = 0;
            if (little<std::uint32_t>(volume_enabled, 0)) {
                volume = parameter_bytes(fields, "6a6a8dc10830ee183dd584cc0100d9e3", 32);
                const auto amount = parameter_floats(parameter_bytes(fields, "7dc90ef4fa9d3927c1b1a0140180882b", 4));
                if (volume.empty() || amount.empty()) {
                    return {};
                }
                volume_tint_amount = amount.front();
            }
            const auto gate = parameter_bytes(fields, "e54189f5c2e9db1c4a4fc3a10180906f", 4);
            const auto threshold = parameter_floats(parameter_bytes(fields, "636d42f4f5668db9c1b1a01401803e32", 4));
            auto first = parameter_floats(parameter_bytes(fields, "92653b8b9eb7969af11af8250180b0f4", 12));
            auto second = parameter_floats(parameter_bytes(fields, "10c4c8e853f8959af11af8250180b0f4", 12));
            const auto tint_amount = parameter_floats(parameter_bytes(fields, "25bfcad18515fe34c1b1a01401802c3c", 4));
            const auto additional_normal =
                parameter_floats(parameter_bytes(fields, "f300ca5183dcdaedc1b1a01401802f6d", 4));
            View tangent_normal;
            // +40 只作用于第二条法线路径，+56 才是原生底色染色权重。
            if (!additional_normal.empty() && additional_normal.front() == 0.0f) {
                tangent_normal = parameter_bytes(fields, "e8147f65b84969aa3dd584cc010035ec", 32);
            }
            const auto uniform_weight = parameter_bytes(fields, "449e8d152f47b6924a4fc3a10180ebdc", 4);
            const auto vertex_position = parameter_bytes(fields, "faf98f6f1db7fac94a4fc3a101805ffc", 4);
            if (gate.empty() || threshold.empty() || first.empty() || second.empty() || tint_amount.empty() ||
                uniform_weight.empty() || vertex_position.empty() || little<std::uint32_t>(gate, 0) > 1 ||
                little<std::uint32_t>(uniform_weight, 0) > 1 || little<std::uint32_t>(vertex_position, 0) > 1 ||
                threshold.front() <= 0) {
                return {};
            }
            return FoliageInputs{{color, mask},
                std::move(first),
                std::move(second),
                tint_amount.front(),
                little<std::uint32_t>(gate, 0) ? threshold.front() : 0.0f,
                little<std::uint32_t>(uniform_weight, 0) != 0,
                little<std::uint32_t>(vertex_position, 0) != 0,
                volume,
                volume_tint_amount,
                tangent_normal};
        }

        /** @brief 核对加法烟羽的 Set0 声明及原始 b16 零强度。 */
        bool inactive_smoke_input(std::span<const DepotParameter> fields) {
            const auto strength = parameter_bytes(fields, "836c6b40bc75f56cc1b1a01401803aa2", 4);
            constexpr std::string_view textures[]{"e812dd535008159b3dd584cc0100b648",
                "623776ce424467213dd584cc010018d0",
                "bb50f5cc48e38ce73dd584cc01002701"};
            return fields.size() == 7 && !strength.empty() && little<std::uint32_t>(strength, 0) == 0 &&
                !parameter_bytes(fields, "2ce033bc136195ff4169ab390180d128", 8).empty() &&
                !parameter_bytes(fields, "75d19b6e029d37dcc1b1a01401801543", 4).empty() &&
                !parameter_bytes(fields, "f6069700ee57d699c1b1a01401806c3b", 4).empty() &&
                std::ranges::all_of(textures, [&](auto header) {
                return !parameter_bytes(fields, header, 32).empty();
            });
        }

        /** @brief 核对实际烟羽排列的原始着色代码、参数集与透明混合状态。 */
        bool smoke_flow_permutations(ContentRead &read,
            const asset::AssetRef &owner,
            std::uint64_t key,
            bool additive,
            diagnostics::Failure &failure) {
            static constexpr NativeResource foreground_first[]{{"native:frostbite:res:250047b2",
                "expressionshader/permutationshareddata/1338792482386035975",
                "f358edb28750dd5bdc18a0af7db297ceeb5046913d22fe480b4b6d71ba093ec9"}};
            static constexpr NativeResource foreground_second[]{{"native:frostbite:res:250047b2",
                "expressionshader/permutationshareddata/13609457205253849191",
                "5552001ce538f307601dea853915ffd704022e6262a9af4ca05dc72d97a81228"}};
            static constexpr NativeResource transparent_first[]{{"native:frostbite:res:250047b2",
                "expressionshader/permutationshareddata/15922290515639101896",
                "55c74f0384928cd9a976eed485745a62bf7f89a41337406bb889a869af6f0ace"}};
            static constexpr NativeResource transparent_second[]{{"native:frostbite:res:250047b2",
                "expressionshader/permutationshareddata/109714006159989209",
                "c6d904f21f19d73bf77ff39a569bf15f7c63595cd76bcc0956dfbda838caf946"}};
            constexpr NativePermutation additive_foreground[]{
                {0x22113ecf2afa5f9a,
                    "eb0b425dd0d3646bff3a1b002631dc28303569e2ac06208e759bdd4efde9a538",
                    foreground_first},
                {0x622bd29464117918,
                    "137affe840edd26235dec8152bb15b743441d6b972bb70e7c59a151f020f086f",
                    foreground_second}};
            constexpr NativePermutation additive_transparent[]{
                {0xda6556deeb8b7cde,
                    "a0c8a24c7a87737d6f8da421eaeb5906f3d8f1080d1270effdca507b00c3f67d",
                    transparent_first},
                {0xe99efa0d94c067fb,
                    "6a08362765ceea7828ec845f0f567e008c94ee9a0d54034451c54ccaaea099a7",
                    transparent_second}};
            static constexpr NativeResource flow_foreground_first[]{{"native:frostbite:res:250047b2",
                "expressionshader/permutationshareddata/12046780718994350668",
                "32c3a6d0b070537f65c34ca9ae4717d429759ef5ac9fde5edc0b282e4846f0d8"}};
            static constexpr NativeResource flow_foreground_second[]{{"native:frostbite:res:250047b2",
                "expressionshader/permutationshareddata/2179074279643236143",
                "a78aa1397b7becc7593846de58a7049a60b4efc6a7b874ee3315dcdd072aa032"}};
            static constexpr NativeResource flow_transparent_first[]{{"native:frostbite:res:250047b2",
                "expressionshader/permutationshareddata/8864931130234513142",
                "47205c54500afd868a5f0221d729d4cddd06fdaa0114926e78ac87babaa370c8"}};
            static constexpr NativeResource flow_transparent_second[]{{"native:frostbite:res:250047b2",
                "expressionshader/permutationshareddata/15888726045455582918",
                "091cd558f30ffbbf3da92d1d1ac38028697d618bdf4202cd77e294b13f1ef7c8"}};
            constexpr NativePermutation flow_foreground[]{
                {0x0bd7e932d50d84ea,
                    "918133f259f4e0b14400a60589e8363276d9106193480d35cc7a4c41f09af56f",
                    flow_foreground_first},
                {0xed7d8d7cfe2f4186,
                    "baf830792b9249a55ebc714aca44a0ae1d26fbd7b8b65aead1389531a5890c4f",
                    flow_foreground_second}};
            constexpr NativePermutation flow_transparent[]{
                {0x7a169c9c53b7d877,
                    "1259a9c3db8db00b68ca676b9c913918bc6295e9a4e80b37fedc32bd40103631",
                    flow_transparent_first},
                {0xad881957893ec99b,
                    "7e35c12e11f5dff29165972c1513fd306d11c3bdcca5d008994f795f9075ec99",
                    flow_transparent_second}};
            constexpr NativeResource additive_vertex{"native:frostbite:res:0e2b02f7",
                "shaders/bytecode/8f5d006f-a407-a659-d192-7d0e9ac306be",
                "115f4d7071d09e400b9811a1993dd28d6f4fb9d6b75ad182e3044853db06bc3d"};
            constexpr NativeResource additive_pixel{"native:frostbite:res:0e2b02f7",
                "shaders/bytecode/1118180d-93af-1365-d6ea-17e2dd1589e1",
                "d52ccca6cb08fb82e80f6883416728126f74340abd0971d4f0381164bfab29d7"};
            constexpr NativeResource additive_set{"native:frostbite:res:a19b025d",
                "expressionshader/bindingset/12716232044314563016",
                "2b1c0c0e6181b2a33d8d12128db231ac7469e2c607b71a326433cc9c35be529d"};
            constexpr NativeResource flow_vertex{"native:frostbite:res:0e2b02f7",
                "shaders/bytecode/8c26406f-cef2-ab00-ff67-57507fe4c7a1",
                "6fbadbd3dfb8221c7c6fb252c7dfc69d0cb42a7eb547062752d6d88e1240b8cc"};
            constexpr NativeResource flow_pixel{"native:frostbite:res:0e2b02f7",
                "shaders/bytecode/86053e83-31ad-b427-340b-34fa532ed838",
                "5d119b4ddfd193d42a6df8b015f17e265ab653b08ee0e64fdfacad1fed95c843"};
            constexpr NativeResource flow_set{"native:frostbite:res:a19b025d",
                "expressionshader/bindingset/1271510999645564210",
                "a6529dd5fe85629ab04a200538be364ec3c1cddf0ef3bbd13d7f6e4ac51cac0d"};
            const NativeResource common[]{additive ? additive_vertex : flow_vertex,
                additive ? additive_pixel : flow_pixel,
                additive ? additive_set : flow_set,
                {"native:frostbite:res:589bb36e",
                    "expressionshader/passbinding/12355601745",
                    "982771a37f517164e086fdb2054636c6b9d76ee10197b058fe35f5004812f5b8"},
                {"native:frostbite:res:6a5be5db",
                    "expressionshader/bindingsignature/7474415705776073301",
                    "b088fc79799ae3957908f2fa053348755d1294ad7fcd92fd37ddd1b967824386"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/873635316803841787",
                    "7ad35c8a0b46540fcb5d21d3f72d8b030b13022b774a31629d2e14eed75b1471"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/3145314611154297880",
                    "9ee54338c915b4f9b8ce84649183bfc26ff8cd99c3c016b6c5e27c68d571dbe3"}};
            const auto transparent = additive ? std::span{additive_transparent} : std::span{flow_transparent};
            const auto foreground = additive ? std::span{additive_foreground} : std::span{flow_foreground};
            return verified_program(read, owner, key, 0x0e0f76171ce3ac90, transparent, common, failure) &&
                verified_program(read, owner, key, 0x7ecb5fed252a067a, foreground, common, failure);
        }

        /** @brief 核对接头在 ForwardOpaque 与 MotionVectors 中的全部原始绑定。 */
        bool cable_connection_permutations(
            ContentRead &read, const asset::AssetRef &owner, std::uint64_t key, diagnostics::Failure &failure) {
            static constexpr NativeResource forward_sources[]{
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/7565324948030776706",
                    "c5ffa9daac3cfc95b1f0190145420991c6b244166bfa29fbbd234b40e090d5cc"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/b8079f89-0454-8069-4270-2ca6950ea30c",
                    "c2d4f01c9fe2d33b24621732bd241c7bd0b78089ba04a1d492a9a669475a55a2"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/1d7f187a-69a4-62ac-ab43-5c319839957f",
                    "bef72c9afd6bf2ac06b13aeaff1aa614895a29dae47c30e3c7cfb805af5ded11"},
                {"native:frostbite:res:589bb36e",
                    "expressionshader/passbinding/10500321745",
                    "f04dc76fa656499e84782545326967bc80a4413dc75bf46e467be7b78ca4d589"}};
            static constexpr NativeResource motion_sources[]{
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/742003596050587897",
                    "3c36020ac918b1a6eba9c80f26735527a1ad137614f0be5f28c9021b4a0a6e57"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/5fafd799-1ddc-896b-2b14-02b5c3c79112",
                    "b5738e4fa81c1b92daf806c814c4fe701f51034b256817d0f9dae893d7c27e36"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/c6d0cd31-50dc-8a64-0929-092258f2757c",
                    "f377610639d5f75f69fd09ff7b7f1117baac7b4dcf045f26f82ec5c08c3c98ea"},
                {"native:frostbite:res:589bb36e",
                    "expressionshader/passbinding/8213971517",
                    "c46d777d2942ff40b8ed3a53ac3558e2967adab574f92395b719ce6f97f3fab3"}};
            constexpr NativePermutation forward[]{{0xd95227e060f74bfa,
                "0050562485201e8793320eba43c9d1b409a5d57a92b493b4e73238f21fb91e78",
                forward_sources}};
            constexpr NativePermutation motion[]{{0x6c03e45f9bfd1c52,
                "5f0a485646596daca17fc1ad535f047e0c714e18e42bf6cc13c5e178c22b1cb2",
                motion_sources}};
            constexpr NativeResource common[]{{"native:frostbite:res:6a5be5db",
                                                  "expressionshader/bindingsignature/7474415705776073301",
                                                  "b088fc79799ae3957908f2fa053348755d1294ad7fcd92fd37ddd1b967824386"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/16140004723905394184",
                    "caa15d210adc2c5ca3c3e1bde6a73634d5bd3ef82d448bbdf76fa787263a4f99"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/873635316803841787",
                    "7ad35c8a0b46540fcb5d21d3f72d8b030b13022b774a31629d2e14eed75b1471"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/3145314611154297880",
                    "9ee54338c915b4f9b8ce84649183bfc26ff8cd99c3c016b6c5e27c68d571dbe3"}};
            return verified_program(read, owner, key, 0x034062c7b8ab49fb, forward, common, failure) &&
                verified_program(read, owner, key, 0x34707102c3ed4ba7, motion, common, failure);
        }

        /** @brief 核对透明及前景排列的原始着色程序、Set0 与帧绑定。 */
        bool contrail_permutations(
            ContentRead &read, const asset::AssetRef &owner, std::uint64_t key, diagnostics::Failure &failure) {
            static constexpr NativeResource transparent_shared[]{{"native:frostbite:res:250047b2",
                "expressionshader/permutationshareddata/11485856493858318568",
                "0f73f7227fbe54c16e1eeda80b800cb06fa0bc10936437964294628d36a3fa3f"}};
            static constexpr NativeResource foreground_shared[]{{"native:frostbite:res:250047b2",
                "expressionshader/permutationshareddata/18048411089999383227",
                "b94765da9e9a5e2d600e0fcef934d0571aa92ef99b162eee18f7996dc9f747cf"}};
            constexpr NativePermutation transparent[]{{0x9b897f85bae2d738,
                "3d79954f6c1cf10a9003613a728166afb5b48f6b02a75a5139e8f73d1d8abbde",
                transparent_shared}};
            constexpr NativePermutation foreground[]{{0x1798a9c6dd4bb317,
                "625a1e90a0d4c8b951d9e947658e89a5fb3bcc300541171832dbebced3884af4",
                foreground_shared}};
            constexpr NativeResource common[]{{"native:frostbite:res:0e2b02f7",
                                                  "shaders/bytecode/ca86cde6-8aa0-1e08-9501-20e7acde938c",
                                                  "f45bbab196ace5fbcf99863d78182174d92d9743662557ff707ecc9283821090"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/7485f577-2968-301a-48b9-d000d7e8d9a6",
                    "af1a7bc3b44a50d81af9bf5dde96bb6aef95ac53b1b423b959c491a068bb7da1"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/14996288440444301986",
                    "52f52c2d3c8db47e98f881edbf4e0c720105caa862c62267565acccd2c95c449"},
                {"native:frostbite:res:589bb36e",
                    "expressionshader/passbinding/12355601745",
                    "982771a37f517164e086fdb2054636c6b9d76ee10197b058fe35f5004812f5b8"},
                {"native:frostbite:res:6a5be5db",
                    "expressionshader/bindingsignature/7474415705776073301",
                    "b088fc79799ae3957908f2fa053348755d1294ad7fcd92fd37ddd1b967824386"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/873635316803841787",
                    "7ad35c8a0b46540fcb5d21d3f72d8b030b13022b774a31629d2e14eed75b1471"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/3145314611154297880",
                    "9ee54338c915b4f9b8ce84649183bfc26ff8cd99c3c016b6c5e27c68d571dbe3"}};
            return verified_program(read, owner, key, 0x0e0f76171ce3ac90, transparent, common, failure) &&
                verified_program(read, owner, key, 0x7ecb5fed252a067a, foreground, common, failure);
        }

        /** @brief 从原始 Set0 读取初相位所需的 UV 缩放、变形、覆盖和局部辐亮度。 */
        struct ContrailInputs {
            std::array<View, 3> textures;
            std::vector<float> uv_scale, coverage_channels;
            float edge_warp, noise_warp, exponent, local_strength;
        };

        std::optional<ContrailInputs> contrail_inputs(std::span<const DepotParameter> fields) {
            if (fields.size() != 13) {
                return {};
            }
            const std::array textures{parameter_bytes(fields, "81170764a2a72c323dd584cc01002d7b", 32),
                parameter_bytes(fields, "dce1b4ad3bba10de3dd584cc01005a18", 32),
                parameter_bytes(fields, "a3dd23bdd5d245473dd584cc01004c18", 32)};
            const auto scroll = parameter_floats(parameter_bytes(fields, "62373bbe3fc5644d4169ab39018007ac", 8));
            auto uv_scale = parameter_floats(parameter_bytes(fields, "8c7ba80277a4aa684169ab390180dc20", 8));
            const auto edge_warp = parameter_floats(parameter_bytes(fields, "8120ab9199ee7c0dc1b1a01401809972", 4));
            const auto noise_warp = parameter_floats(parameter_bytes(fields, "ea3be9facf68757cc1b1a01401807db3", 4));
            const auto exponent = parameter_floats(parameter_bytes(fields, "376e49534e3e1c39c1b1a01401804c8e", 4));
            const auto strength = parameter_floats(parameter_bytes(fields, "443ce8cef8298cb8c1b1a01401807704", 4));
            if (std::ranges::any_of(textures, &View::empty) || scroll.empty() || uv_scale.empty() ||
                edge_warp.empty() || noise_warp.empty() || exponent.empty() || exponent[0] <= 0.0f ||
                strength.empty()) {
                return {};
            }
            constexpr std::array channel_headers{"43db9066c2281aee4a4fc3a101806932",
                "5ba0c3884a9d0fee4a4fc3a101806932",
                "d0cc223443130aee4a4fc3a101806932",
                "d05f2ca254c809ee4a4fc3a101806932"};
            std::vector<float> channels;
            for (const auto header : channel_headers) {
                const auto enabled = parameter_bytes(fields, header, 4);
                if (enabled.empty()) {
                    return {};
                }
                channels.push_back(little<std::uint32_t>(enabled, 0) ? 1.0f : 0.0f);
            }
            return ContrailInputs{textures,
                std::move(uv_scale),
                std::move(channels),
                edge_warp[0],
                noise_warp[0],
                exponent[0],
                strength[0]};
        }

        /** @brief 原始远景水面 Set2 中的 t32、t33 及 cb1 的七个浮点参数。 */
        struct BackdropWaterInputs {
            std::array<View, 2> textures;
            std::vector<float> ground_sampling, ground_blend;
        };

        std::optional<BackdropWaterInputs> backdrop_water_inputs(std::span<const DepotParameter> fields) {
            constexpr std::array parameters{"29f8fa258a484908c1b1a0140180af36",
                "53c23251b03d62ddc1b1a01401806f68",
                "48bd8914b62497cdc1b1a01401800b76",
                "c75cc9ae8dd91329c1b1a0140180e085",
                "a955ebf2c2a57d2ec1b1a01401806835",
                "41dd7abf848e5d89c1b1a0140180e118",
                "d967a8bfc3fccbf1c1b1a01401809e0b"};
            if (fields.size() != parameters.size() + 2) {
                return {};
            }
            const std::array textures{parameter_bytes(fields, "93d50043d27671ed3dd584cc010065a8", 32),
                parameter_bytes(fields, "63d1f35e47f6a0223dd584cc01003af5", 32)};
            if (std::ranges::any_of(textures, &View::empty)) {
                return {};
            }
            std::array<float, parameters.size()> values;
            for (std::size_t index = 0; index < values.size(); ++index) {
                const auto value = parameter_floats(parameter_bytes(fields, parameters[index], 4));
                if (value.empty()) {
                    return {};
                }
                values[index] = value.front();
            }
            return BackdropWaterInputs{
                textures, {values.begin(), values.begin() + 4}, {values.begin() + 4, values.end()}};
        }

        /** @brief 核验源 GBuffer 置换、软件顶点输入及 s0/s1/s2 与三个绑定集。 */
        bool backdrop_water_permutation(
            ContentRead &read, const asset::AssetRef &owner, std::uint64_t key, diagnostics::Failure &failure) {
            constexpr NativePermutation variants[]{
                {0x498c66042e231b18, "c4d331cd92fffe7da6eeae4dcb310820c1a263e78333a6cbce1ad1f99d9c2d78"}};
            constexpr NativeResource sources[]{{"native:frostbite:res:250047b2",
                                                   "expressionshader/permutationshareddata/17806050537781998803",
                                                   "1687913a516ad5a167052c02987bab35d87172c00322394314d81c70579ef3fc"},
                {"native:frostbite:res:6a5be5db",
                    "expressionshader/bindingsignature/7474415705776073301",
                    "b088fc79799ae3957908f2fa053348755d1294ad7fcd92fd37ddd1b967824386"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/246364376374241546",
                    "c2dcaa0b202a4b73c3b3cb56f7c4faf9cc103767da64711edd1aed3966072eb8"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/873635316803841787",
                    "7ad35c8a0b46540fcb5d21d3f72d8b030b13022b774a31629d2e14eed75b1471"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/3145314611154297880",
                    "9ee54338c915b4f9b8ce84649183bfc26ff8cd99c3c016b6c5e27c68d571dbe3"},
                {"native:frostbite:res:7d98f632",
                    "expressionshader/inputlayout/10790490811521236243",
                    "fdee64a49b6ed219de5a6b6603932b4a3456ec272e5e65ef494801cf10008da0"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/4904e1d9-c8f5-5caa-6920-8997b1113824",
                    "f3e1f00bd1a46d783e473844b62abe6c97cd559cab0682bfdee7f92552d0dda3"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/4c1a487a-23a8-59b9-840b-bd23179ffd26",
                    "1761e90c37938156d39d017c8b0073650031c1d422cb94b15b6a17707a2d5ef2"}};
            return verified_program(read, owner, key, 0x9aa440ed54361fc0, variants, sources, failure);
        }

        /** @brief 原生加法烟羽的三张贴图及局部颜色、运动控制。 */
        struct AdditiveSmokeInputs {
            std::array<View, 3> textures;
            std::vector<float> flow_bias;
            float flow_rate, opacity, strength;
        };

        std::optional<AdditiveSmokeInputs> additive_smoke_inputs(std::span<const DepotParameter> fields) {
            const auto strength = parameter_floats(parameter_bytes(fields, "836c6b40bc75f56cc1b1a01401803aa2", 4));
            if (strength.empty() || strength.front() <= 0.0f) {
                return {};
            }
            const std::array textures{parameter_bytes(fields, "e812dd535008159b3dd584cc0100b648", 32),
                parameter_bytes(fields, "623776ce424467213dd584cc010018d0", 32),
                parameter_bytes(fields, "bb50f5cc48e38ce73dd584cc01002701", 32)};
            auto bias = parameter_floats(parameter_bytes(fields, "2ce033bc136195ff4169ab390180d128", 8));
            const auto rate = parameter_floats(parameter_bytes(fields, "75d19b6e029d37dcc1b1a01401801543", 4));
            const auto opacity = parameter_floats(parameter_bytes(fields, "f6069700ee57d699c1b1a01401806c3b", 4));
            if (std::ranges::any_of(textures, &View::empty) || bias.empty() || rate.empty() || opacity.empty()) {
                return {};
            }
            return AdditiveSmokeInputs{textures, std::move(bias), rate.front(), opacity.front(), strength.front()};
        }

        /** @brief 从原始 EffectsCommon 的默认记录读取加法程序 cb2[1]。 */
        bool additive_smoke_defaults(ContentRead &read,
            const asset::AssetRef &owner,
            std::vector<float> &effect,
            diagnostics::Failure &failure) {
            constexpr std::uint64_t collection = 0xfd81291dc4db2707;
            const ShaderResource *table;
            const ShaderResource *defaults;
            if (!read.shader_resource(owner,
                    "native:frostbite:res:f434940d",
                    "common/fx/emittergraph/_expressionshaders/sharedparams/categories/spc_effectscommon",
                    table,
                    failure) ||
                !read.shader_resource(table->body.ref,
                    depot_type,
                    "shaderblockdepot_spc_3364ce7e-46a7-4eb6-92d4-d7fe5a43ef7b",
                    defaults,
                    failure)) {
                return false;
            }
            if (table->sha256 != "f0dfa568a3015052209e4a251ca4fc5497bc1e9b42c3f666e8559a1ede836e4e" ||
                defaults->sha256 != "96c28cdfe2538b7806dabf5493173ed69d6ec0681e1378c7d790cc9d4499a1a3") {
                return unavailable_content(failure, "Frostbite additive smoke has different EffectsCommon defaults");
            }
            DepotView depot;
            DepotEntry entry;
            std::vector<DepotParameter> fields;
            if (!depot.parse(defaults->body.bytes, defaults->body.location.metadata, failure) ||
                !depot.entry(0, entry, failure) || !depot_parameters(entry.parameters, fields, failure)) {
                return false;
            }
            auto color = global_parameter_floats(*table, fields, 16, 12);
            const auto scale = global_parameter_floats(*table, fields, 28, 4);
            if (entry.key != collection || color.empty() || scale.empty()) {
                return invalid_content(
                    failure, "Frostbite additive smoke lacks the original EffectsCommon color and scale");
            }
            color.push_back(scale.front());
            effect = std::move(color);
            return true;
        }

        /** @brief 使用已核验的三张雾羽纹理和 Set0 的实际局部着色参数。 */
        struct SmokeFlowInputs {
            std::array<View, 3> textures;
            std::vector<float> detail_color, tint, horizontal_fade, vertical_fade, detail_uv, flow_bias;
            float tint_exponent, flow_rate, depth_fade, opacity;
            std::uint32_t mask_channel;
        };

        std::optional<SmokeFlowInputs> smoke_flow_inputs(std::span<const DepotParameter> fields) {
            const std::array textures{parameter_bytes(fields, "623776ce424467213dd584cc010018d0", 32),
                parameter_bytes(fields, "04f85c3625f0b9273dd584cc0100ec42", 32),
                parameter_bytes(fields, "e812dd535008159b3dd584cc0100b648", 32)};
            const auto channel = parameter_bytes(fields, "0d97c9c29b1b36de1c3d4bbb0180a11b", 4);
            if (std::ranges::any_of(textures, &View::empty) || channel.empty() ||
                little<std::uint32_t>(channel, 0) > 3) {
                return {};
            }
            auto detail_color = parameter_floats(parameter_bytes(fields, "e690d907e89ee725f11af8250180c60d", 12));
            auto tint = parameter_floats(parameter_bytes(fields, "f64b099e27617f80f11af825018021d0", 12));
            auto horizontal = parameter_floats(parameter_bytes(fields, "90e6db47f4420c9a4169ab390180c3c4", 8));
            auto vertical = parameter_floats(parameter_bytes(fields, "6ba884f2b37b0d9a4169ab390180c3c4", 8));
            auto detail_uv = parameter_floats(parameter_bytes(fields, "69d40fb0572642d24169ab3901805cd1", 8));
            auto flow_bias = parameter_floats(parameter_bytes(fields, "2ce033bc136195ff4169ab390180d128", 8));
            const auto detail_offset = parameter_floats(parameter_bytes(fields, "37eb871cf0b043784169ab3901803aee", 8));
            const auto exponent = parameter_floats(parameter_bytes(fields, "809096a69756c064c1b1a0140180b021", 4));
            const auto flow_rate = parameter_floats(parameter_bytes(fields, "75d19b6e029d37dcc1b1a01401801543", 4));
            const auto depth = parameter_floats(parameter_bytes(fields, "1d3a706ada236a7bc1b1a01401803af6", 4));
            const auto opacity = parameter_floats(parameter_bytes(fields, "f6069700ee57d699c1b1a01401806c3b", 4));
            if (detail_color.empty() || tint.empty() || horizontal.empty() || vertical.empty() ||
                horizontal[0] == horizontal[1] || vertical[0] == vertical[1] || detail_uv.empty() ||
                flow_bias.empty() || detail_offset.empty() || exponent.empty() || exponent[0] <= 0.0f ||
                flow_rate.empty() || depth.empty() || depth[0] <= 0.0f || opacity.empty()) {
                return {};
            }
            detail_uv.insert(detail_uv.end(), detail_offset.begin(), detail_offset.end());
            return SmokeFlowInputs{textures,
                std::move(detail_color),
                std::move(tint),
                std::move(horizontal),
                std::move(vertical),
                std::move(detail_uv),
                std::move(flow_bias),
                exponent[0],
                flow_rate[0],
                depth[0],
                opacity[0],
                little<std::uint32_t>(channel, 0)};
        }

        struct SmokeCardInputs {
            std::array<View, 4> textures;
            std::vector<float> rgb_exponent, tint, horizontal_fade, vertical_fade;
            float depth_fade, opacity;
            std::vector<float> distortion, flow_bias, detail_uv;
        };

        std::optional<SmokeCardInputs> smoke_card_inputs(std::span<const DepotParameter> fields) {
            std::array<View, 4> textures{parameter_bytes(fields, "e812dd535008159b3dd584cc0100b648", 32),
                parameter_bytes(fields, "8b62c5265b0e44783dd584cc01005bba", 32)};
            if (textures[0].empty()) {
                return {};
            }
            auto exponent = parameter_floats(parameter_bytes(fields, "5262a06b96d731a8f11af825018047e3", 12));
            auto tint = parameter_floats(parameter_bytes(fields, "f64b099e27617f80f11af825018021d0", 12));
            auto horizontal = parameter_floats(parameter_bytes(fields, "90e6db47f4420c9a4169ab390180c3c4", 8));
            auto vertical = parameter_floats(parameter_bytes(fields, "6ba884f2b37b0d9a4169ab390180c3c4", 8));
            const auto depth = parameter_floats(parameter_bytes(fields, "1d3a706ada236a7bc1b1a01401803af6", 4));
            const auto opacity = parameter_floats(parameter_bytes(fields, "f6069700ee57d699c1b1a01401806c3b", 4));
            if (exponent.empty() || tint.empty() || horizontal.empty() || vertical.empty() ||
                horizontal[0] == horizontal[1] || vertical[0] == vertical[1] || depth.empty() || depth[0] <= 0 ||
                opacity.empty() || std::ranges::any_of(exponent, [](float value) {
                return value <= 0;
            })) {
                return {};
            }
            std::vector<float> distortion, flow_bias, detail_uv;
            if (!textures[1].empty()) {
                distortion = parameter_floats(parameter_bytes(fields, "1579992abccce6ddc1b1a0140180fb3d", 4));
                if (distortion.empty()) {
                    return {};
                }
            } else {
                textures[1] = parameter_bytes(fields, "1da938722cdeec1e3dd584cc01009a75", 32);
                textures[2] = parameter_bytes(fields, "623776ce424467213dd584cc010018d0", 32);
                textures[3] = parameter_bytes(fields, "04f85c3625f0b9273dd584cc0100ec42", 32);
                flow_bias = parameter_floats(parameter_bytes(fields, "2ce033bc136195ff4169ab390180d128", 8));
                const auto offset = parameter_floats(parameter_bytes(fields, "37eb871cf0b043784169ab3901803aee", 8));
                detail_uv = parameter_floats(parameter_bytes(fields, "69d40fb0572642d24169ab3901805cd1", 8));
                if (std::ranges::any_of(textures, &View::empty) || flow_bias.empty() || offset.empty() ||
                    detail_uv.empty()) {
                    return {};
                }
                detail_uv.insert(detail_uv.end(), offset.begin(), offset.end());
            }
            return SmokeCardInputs{textures,
                std::move(exponent),
                std::move(tint),
                std::move(horizontal),
                std::move(vertical),
                depth[0],
                opacity[0],
                std::move(distortion),
                std::move(flow_bias),
                std::move(detail_uv)};
        }

        /** @brief 按两个原透明 technique 核对局部烟羽的实际 VS、PS、Set 和 PassBinding。 */
        bool smoke_card_permutations(ContentRead &read,
            const asset::AssetRef &owner,
            std::uint64_t key,
            bool detailed,
            diagnostics::Failure &failure) {
            static constexpr NativeResource pass0a[]{{"native:frostbite:res:250047b2",
                "expressionshader/permutationshareddata/2381530776620046012",
                "b25f1137fbecdda740b09c44db05ffa171720f6e4764da03f825ab526fa97730"}};
            static constexpr NativeResource pass0b[]{{"native:frostbite:res:250047b2",
                "expressionshader/permutationshareddata/11014463737879050247",
                "4e1ede733bd92546488e231cdfa77c58239def206e61a6b345a6b0b29ffc32e3"}};
            static constexpr NativeResource pass1a[]{{"native:frostbite:res:250047b2",
                "expressionshader/permutationshareddata/18073571497615434812",
                "6fb239b67537ccfef6cabf7ffae843e208a468c083c1162379dadf59d4e2ece6"}};
            static constexpr NativeResource pass1b[]{{"native:frostbite:res:250047b2",
                "expressionshader/permutationshareddata/2821526622124294510",
                "6b1bb16d67e716f3ab05d19be55578186a2b8911b3520c67ff111cf0f687206c"}};
            static constexpr NativeResource detailed_pass0[]{{"native:frostbite:res:250047b2",
                "expressionshader/permutationshareddata/16431483222730464470",
                "61011698cc135c26c9adeea373c6ddc2c6591282e87bfcf1893ccbb3f04ed32d"}};
            static constexpr NativeResource detailed_pass1[]{{"native:frostbite:res:250047b2",
                "expressionshader/permutationshareddata/7451230964306567372",
                "24e34c178078baeef7622b8c7d088ad788050e0d828eda21e176cd2e5f589120"}};
            constexpr NativePermutation transparent[]{
                {0x1069e85c9506f6c2, "bb679641501c45fc13ba072f5a7040cf03490612a8974ef7c0ac2ecdf1fd59b1", pass0a},
                {0x8c040edbe0683a1f, "ffdfaa02d41aa372d6d6e97037e43ef5bcf40104ce6451100750afcc9b35fe0f", pass0b}};
            constexpr NativePermutation foreground[]{
                {0x11713c5177f2efa8, "27e877d30e1a0d74d283aebbb1ae0cf6fb2c7d85fcb32fe03e0af5bac98c493b", pass1a},
                {0xeaf8b3919c734fa0, "2770610810999cb341142cfefa1ecc8530172f0a0ed35810746e8d43731b0b6f", pass1b}};
            constexpr NativePermutation detailed_transparent[]{{0x85c129722f6e5dc0,
                "677255237e82e0d7dcaba62bfb1430c515a395015398c8aff7412f08a20e1755",
                detailed_pass0}};
            constexpr NativePermutation detailed_foreground[]{{0xa390a997451b2e90,
                "36cca13b20d28b0c5e374bc4da5b93123877e6d6b16180c6c06d9fa57bed27ff",
                detailed_pass1}};
            constexpr NativeResource local_pixel{"native:frostbite:res:0e2b02f7",
                "shaders/bytecode/b878ebdf-70ab-52b1-d964-d52b9f8d7848",
                "f0870f812f1b281e34d54c51333e80be931f6d5b0f22e3d4318e00dfd0561842"};
            constexpr NativeResource local_set{"native:frostbite:res:a19b025d",
                "expressionshader/bindingset/11929341401229105212",
                "fc3bf3891b0ea08c1a271f7d8bb81c59dea6d01a79613b1bab5e49832e80a096"};
            constexpr NativeResource detailed_pixel{"native:frostbite:res:0e2b02f7",
                "shaders/bytecode/970e416e-6c6c-ca49-c9e7-ac2e83ab4ee7",
                "d076ffec2fdf7e96247a30ac4a222890d1de7b9e472f64b62780efcd24a41c2d"};
            constexpr NativeResource detailed_set{"native:frostbite:res:a19b025d",
                "expressionshader/bindingset/14714374375004971932",
                "68a7e76d19791533d44c6d88ca97859ce4d9759e09fd764cab744f58093f6740"};
            const NativeResource sources[]{{"native:frostbite:res:0e2b02f7",
                                               "shaders/bytecode/8c26406f-cef2-ab00-ff67-57507fe4c7a1",
                                               "6fbadbd3dfb8221c7c6fb252c7dfc69d0cb42a7eb547062752d6d88e1240b8cc"},
                detailed ? detailed_pixel : local_pixel,
                detailed ? detailed_set : local_set,
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/873635316803841787",
                    "7ad35c8a0b46540fcb5d21d3f72d8b030b13022b774a31629d2e14eed75b1471"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/3145314611154297880",
                    "9ee54338c915b4f9b8ce84649183bfc26ff8cd99c3c016b6c5e27c68d571dbe3"},
                {"native:frostbite:res:6a5be5db",
                    "expressionshader/bindingsignature/7474415705776073301",
                    "b088fc79799ae3957908f2fa053348755d1294ad7fcd92fd37ddd1b967824386"},
                {"native:frostbite:res:589bb36e",
                    "expressionshader/passbinding/12355601745",
                    "982771a37f517164e086fdb2054636c6b9d76ee10197b058fe35f5004812f5b8"}};
            const auto first = detailed ? std::span<const NativePermutation>{detailed_transparent}
                                        : std::span<const NativePermutation>{transparent};
            const auto second = detailed ? std::span<const NativePermutation>{detailed_foreground}
                                         : std::span<const NativePermutation>{foreground};
            return verified_program(read, owner, key, 0x0e0f76171ce3ac90, first, sources, failure) &&
                verified_program(read, owner, key, 0x7ecb5fed252a067a, second, sources, failure);
        }

        /** @brief 背景植被 GBuffer 的局部纹理和作者地形混合范围。 */
        struct BackdropFoliageInputs {
            std::array<View, 2> textures;
            std::vector<float> terrain_distance, terrain_color, terrain_normal;
            std::vector<float> leaf_tint, leaf_tint_delta, vertex_ao_bias;
        };

        std::optional<BackdropFoliageInputs> backdrop_foliage_inputs(
            std::span<const DepotParameter> fields, bool tinted, bool grass_card) {
            constexpr std::array inactive_controls{
                "7fac21c6b9d3190b4a4fc3a101806b43", "2db90c04951494dd4a4fc3a101800519"};
            for (const auto header : inactive_controls) {
                const auto control = parameter_bytes(fields, header, 4);
                if (control.empty() || little<std::uint32_t>(control, 0)) {
                    return {};
                }
            }
            const auto volume_enabled = parameter_bytes(fields, "406ff3bc9313ed234a4fc3a10180e151", 4);
            if (volume_enabled.empty() || little<std::uint32_t>(volume_enabled, 0) > std::uint32_t{grass_card}) {
                return {};
            }
            const std::array textures{parameter_bytes(fields, "e8147f65b84969aa3dd584cc010035ec", 32),
                parameter_bytes(fields, "3edd239c325936cd3dd584cc0100bb54", 32)};
            if (std::ranges::any_of(textures, &View::empty)) {
                return {};
            }
            constexpr std::array blend_controls{"f4dcadc2ef7ef130c1b1a01401806f96",
                "5c025fb94b70282fc1b1a01401801378",
                "5829f37b0fac71adc1b1a0140180e6f8",
                "ef722bb3dc54fcaac1b1a01401804017",
                "2db631bdc4211fb9c1b1a0140180bc2f",
                "bc49ce5f1d2d3217c1b1a0140180d769"};
            std::array<float, blend_controls.size()> blend;
            for (std::size_t index = 0; index < blend.size(); ++index) {
                const auto value = parameter_floats(parameter_bytes(fields, blend_controls[index], 4));
                if (value.empty()) {
                    return {};
                }
                blend[index] = value.front();
            }
            if (!(blend[1] > 0.0f) || std::ranges::any_of(std::span(blend).subspan(2), [](float weight) {
                return weight < 0.0f || weight > 1.0f;
            })) {
                return {};
            }
            const auto tint_amount = parameter_floats(parameter_bytes(fields, "25bfcad18515fe34c1b1a01401802c3c", 4));
            if (tint_amount.empty()) {
                return {};
            }
            // be046db9 和 623d23a4 各以原始相机距离插值近、远两端的世界空间地形权重。
            BackdropFoliageInputs inputs{
                textures, {blend[0], blend[1]}, {blend[2], blend[3]}, {blend[4], blend[5]}, {}, {}, {}};
            if (tinted) {
                const auto uniform = parameter_bytes(fields, "449e8d152f47b6924a4fc3a10180ebdc", 4);
                if (uniform.empty() || little<std::uint32_t>(uniform, 0) != std::uint32_t{grass_card}) {
                    return {};
                }
                auto first = parameter_floats(parameter_bytes(fields, "92653b8b9eb7969af11af8250180b0f4", 12));
                auto second = parameter_floats(parameter_bytes(fields, "10c4c8e853f8959af11af8250180b0f4", 12));
                auto ao = parameter_floats(parameter_bytes(fields, "980201d498e33271c1b1a01401809b67", 4));
                if (first.empty() || second.empty() || ao.empty()) {
                    return {};
                }
                if (tint_amount.front() && first != second) {
                    // ea4024d6 读取两阶段同一 b1 的字节 48。原始值为零时按原放置原点插值染色。
                    const auto per_vertex = parameter_bytes(fields, "faf98f6f1db7fac94a4fc3a101805ffc", 4);
                    if (per_vertex.empty() || little<std::uint32_t>(per_vertex, 0)) {
                        return {};
                    }
                    for (std::size_t i = 0; i < first.size(); ++i) {
                        second[i] -= first[i];
                    }
                    inputs.leaf_tint_delta = std::move(second);
                }
                first.push_back(tint_amount.front());
                inputs.leaf_tint = std::move(first);
                inputs.vertex_ao_bias = std::move(ao);
            } else {
                const auto enabled = parameter_bytes(fields, "9a8405ca467572824a4fc3a101802323", 4);
                if (enabled.empty() || little<std::uint32_t>(enabled, 0) || tint_amount.front()) {
                    return {};
                }
            }
            return inputs;
        }

        /** @brief 颜色和独立深度区段分别验证原始编译终端及编译绑定。 */
        bool backdrop_foliage_programs(ContentRead &read,
            const asset::AssetRef &owner,
            std::uint64_t color_key,
            std::uint64_t depth_key,
            diagnostics::Failure &failure) {
            constexpr NativePermutation color[]{
                {0x4a1d38d61d03d191, "d4ba5b98cea48a86ea5cb042578fcec69808f73fb83125896ca4524d1a473cc3"}};
            constexpr NativePermutation depth[]{
                {0xdc4bf8a0dacae4a2, "b1fe376662ef05e4a99fafcf28db1826bfe81988644aa5ab03a0c3c89d8aa1db"}};
            constexpr NativeResource color_sources[]{
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/a1956da9-8281-ac55-95f4-cfae1505508f",
                    "b9e73c0fa60f83760a53e03377d0d2040bb961c7514fae21d86163f708141a5b"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/be046db9-eb8f-f5bc-94e6-d2c672a2a799",
                    "32c95ff4ad622ac58501972673a9db58cca4135fa2c41fe2634695190864328f"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/14551257875726726816",
                    "edd1ab5dcecaa5d77aaa83cfbc598d519bcda84e3c81b590c73554a897758823"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/873635316803841787",
                    "7ad35c8a0b46540fcb5d21d3f72d8b030b13022b774a31629d2e14eed75b1471"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/3145314611154297880",
                    "9ee54338c915b4f9b8ce84649183bfc26ff8cd99c3c016b6c5e27c68d571dbe3"},
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/3450696786811013915",
                    "71ecfd21daec6de48b741e08ff44efb666b2f8d42f6979f7e8e09b49c7fb7100"},
                {"native:frostbite:res:6a5be5db",
                    "expressionshader/bindingsignature/7474415705776073301",
                    "b088fc79799ae3957908f2fa053348755d1294ad7fcd92fd37ddd1b967824386"},
                {"native:frostbite:res:589bb36e",
                    "expressionshader/passbinding/8213971517",
                    "c46d777d2942ff40b8ed3a53ac3558e2967adab574f92395b719ce6f97f3fab3"},
            };
            constexpr NativeResource depth_sources[]{
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/b4f7446b-2563-4345-f436-075f21c998ae",
                    "e5b11f03752de0c0f673fe17b503755e18e2bbe83a85603f9332942cb6481c3d"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/f1765eb5-e948-f348-3a6a-b89a5525f67c",
                    "1bc8d0beaa31c3638dd2faf3646a91bae5c14857dc9472710db2e83f5adf79ae"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/4813310393969758775",
                    "837ff3a3ad2e213d2bff5c9b8d4f86ffe28d122d062a540eb4adf2cf8b8dacfd"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/12109980160721240482",
                    "d443594b1d78c86256b234d206ef19939434b05c6e3189fd1c721c8d9f9f7588"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/3145314611154297880",
                    "9ee54338c915b4f9b8ce84649183bfc26ff8cd99c3c016b6c5e27c68d571dbe3"},
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/15924102875466517078",
                    "662ee3031c8a8f9def06e9487fa4d81b5b5d426c4e45b1cf0740759d84b4c246"},
                {"native:frostbite:res:6a5be5db",
                    "expressionshader/bindingsignature/7474415705776073301",
                    "b088fc79799ae3957908f2fa053348755d1294ad7fcd92fd37ddd1b967824386"},
                {"native:frostbite:res:589bb36e",
                    "expressionshader/passbinding/8213971517",
                    "c46d777d2942ff40b8ed3a53ac3558e2967adab574f92395b719ce6f97f3fab3"},
            };
            return verified_program(read, owner, color_key, 0x9aa440ed54361fc0, color, color_sources, failure) &&
                verified_program(read, owner, depth_key, 0x602e16aa6ff86201, depth, depth_sources, failure);
        }

        /** @brief 核验带原生顶点遮蔽和独立深度遮罩的植被程序。 */
        bool tinted_backdrop_foliage_programs(ContentRead &read,
            const asset::AssetRef &owner,
            std::uint64_t color_key,
            std::uint64_t depth_key,
            diagnostics::Failure &failure) {
            constexpr NativePermutation color[]{
                {0x518b37d077609fdc, "bd566eee56fe6718769411a985ee2cf417d199e4379e1d2cc36ac009929df569"},
                {0x754fe75726c7b7b9, "1291e9769b4c5c7a9c636ba168e73c97fc040a373c7affe1ee1ab65cef76a3d9"},
                {0xe7509114bc4e1dd2, "4e25108093b310a3a60350122a794183659a13f936278d1c150404ef419cc89e"},
            };
            constexpr NativeResource color_sources[]{
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/ea4024d6-9308-d56f-3368-4ce01ab5c743",
                    "1e8631a8db0013031f78e33ea12c03e0245a688e5a57f0648d9aa1beb7fc9898"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/623d23a4-8aa0-fb04-d3d9-1e700ac1f71d",
                    "0a3ef968a6e133daa8998965391ae48ac769d91bcc4145c12aeb7ea7a8be031f"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/11853949344754653871",
                    "5ad9b27e03a5a5ceb827b3724fd88da8df54649ee32f4e7959c046c6c33f893d"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/6770276143561426018",
                    "ab745080326b5af80474e0285ffe4bf5466b61ccdc711d98e6af4e6e64a2c09d"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/2821546812294046773",
                    "c052370c49670867331c9bb37289878829d379bda8140a5e3e801ccae0af48c2"},
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/1647626175375652131",
                    "fe5f1ae9a54434b97512efcc3e79c7a1463b06454ff313aee0f917191a1bcdb0"},
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/1980112219917565758",
                    "06d60c3ea1bbf763d221d698afef4a909be4ee6e97f63d25a5d1aaaaa42a2cad"},
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/2710855405597398912",
                    "0a806e300c12e6d90348cf92e0b94091f68c392a978a1309801f37b8a6f688bc"},
                {"native:frostbite:res:6a5be5db",
                    "expressionshader/bindingsignature/7474415705776073301",
                    "b088fc79799ae3957908f2fa053348755d1294ad7fcd92fd37ddd1b967824386"},
                {"native:frostbite:res:589bb36e",
                    "expressionshader/passbinding/8213971517",
                    "c46d777d2942ff40b8ed3a53ac3558e2967adab574f92395b719ce6f97f3fab3"},
            };
            constexpr NativePermutation depth[]{
                {0x5c2e560737c7b15e, "eb5af78a472ca1dffecc141c06fcdfaed3b5f93f0484f1be212e5b49395cde49"},
                {0x86c4cbcc29b6e3f0, "41251f83ef71bf22d4fb7ceb3d477640282480f60dfc58484507e7f00cdf7e97"},
                {0xe1b4e93542407a80, "b970a5b518a7967e4dba42fedb6df238d0af71e6fa424fd899df308228d7a79d"},
            };
            constexpr NativeResource depth_sources[]{
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/324005dd-ad36-3a6a-a034-204c097ec4d8",
                    "b933219d40d65eac2a44ca2ec8f37b6d7e855bdf7c436bf5bdb98521036f05f3"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/7ba48ff3-8190-9a30-6aa2-dfa09f1e5bda",
                    "9c67c08d3f23a3a40c90d2561c371b294f8711b908920b451b81bc131e64b448"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/5606650150682193290",
                    "8eb9a09f8e27d80ae6bd19238b73c9d8355b6987885e2ee0ba0f28e000fc2b20"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/6770276143561426018",
                    "ab745080326b5af80474e0285ffe4bf5466b61ccdc711d98e6af4e6e64a2c09d"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/2821546812294046773",
                    "c052370c49670867331c9bb37289878829d379bda8140a5e3e801ccae0af48c2"},
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/17149439532851482353",
                    "452077159340abbb57365c472c02575c356ee09a3468990b791922d2713e40d8"},
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/8509085926767427677",
                    "617c40a363064da6a20c47b2d524666cc20766327d0eed46c256aa3864e92625"},
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/3384826637943670315",
                    "d0ae6c97e7b165454887f325e8eccb1b2a6b82bf008fd83acabd3c998ae2557e"},
            };
            return verified_program(read, owner, color_key, 0x9aa440ed54361fc0, color, color_sources, failure) &&
                verified_program(read, owner, depth_key, 0x602e16aa6ff86201, depth, depth_sources, failure);
        }

        /** @brief 深度遮罩及作者控制的可选角度衰减宽度，以原始法线点积表示。 */
        struct BackdropFoliageCoverage {
            View mask;
            float angular_fade = 0.0f;
        };

        std::optional<BackdropFoliageCoverage> backdrop_foliage_coverage(
            std::span<const DepotParameter> fields, bool tinted) {
            const auto mode = parameter_bytes(
                fields, tinted ? "e54189f5c2e9db1c4a4fc3a10180906f" : "06778e7cf872beda4a4fc3a10180dc15", 4);
            const auto mask = parameter_bytes(fields, "76cbed7c2edee1b03dd584cc010005d4", 32);
            if (mode.empty() || mask.empty()) {
                return {};
            }
            const auto angular = little<std::uint32_t>(mode, 0);
            if (!angular) {
                return BackdropFoliageCoverage{mask};
            }
            if (!tinted || angular != 1) {
                return {};
            }
            // 7ba48ff3 %38–44：原始角度宽度限制遮罩在几何近平行视线处的衰减。
            const auto fade = parameter_floats(parameter_bytes(fields, "636d42f4f5668db9c1b1a01401803e32", 4));
            if (fade.empty() || fade.front() <= 0.0f) {
                return {};
            }
            return BackdropFoliageCoverage{mask, fade.front()};
        }

        /** @brief 核验草叶主表面和同形深度卡片的原始软件顶点、绑定及固定状态。 */
        bool grass_card_programs(ContentRead &read,
            const asset::AssetRef &owner,
            std::uint64_t key,
            std::uint64_t depth_key,
            diagnostics::Failure &failure) {
            static constexpr NativeResource color_inputs[]{
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/26d31447-6717-2b88-d607-e97cd27e5954",
                    "4fa152ee52eb842f158850a76a538ed13043d99f0a63c0a1c2e44a19881bcfca"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/36a81b0f-4576-d858-af49-2683a57a46ed",
                    "c6dc8975a6a52fcbd547ad5b866bda838aff0e12517531d8d99301a6fa12f838"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/12441281051328767314",
                    "f989b13bb56116ee7920c48dba1e04d5e1afcf936b8f3b52149e71813c005076"},
            };
            static constexpr NativeResource depth_inputs[]{
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/5476d31a-9e9a-3a73-e28b-d8ea8a6917ce",
                    "e565ba4ee65d08a17f9abc8415f5ca113f581a262a5a4dcdb798306f294e6d24"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/cb6d7502-c8c6-9be6-9e2f-66e09f8283a9",
                    "f1f9cfeb0ec56930d7575488379684fe17ae1b63e305eb8899bfce6976d02159"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/15555309886541958312",
                    "84317576668d670cdc7d7cdbb975ad9eb0046c7d0cf788efd8dee87a5bb67488"},
            };
            static constexpr NativeResource irradiance_inputs[]{
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/246498c6-4feb-477b-5ad7-f8b75aca8d4a",
                    "f5e35b7c350db7fc2897c0bb02bc816d0bad9a7eaf8723aa54aae4778c2d136b"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/0484aa6a-a227-50fd-be5d-cd7c501e2108",
                    "b551cfeec2ef04e403e20b4c9acf058a431925e558e78d856e647d25527f4826"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/12441281051328767314",
                    "f989b13bb56116ee7920c48dba1e04d5e1afcf936b8f3b52149e71813c005076"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/16081557930428714683",
                    "1ee4e7f031a17d49f45f409bd85b2806556ad81d2cee023982a4c82ab07341de"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/1499911174671887187",
                    "a5bede4c320527e4797c41837077d82a18bb6ef3a0a016459e71f76fc2994e5e"},
            };
            static constexpr NativeResource common_inputs[]{
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/6770276143561426018",
                    "ab745080326b5af80474e0285ffe4bf5466b61ccdc711d98e6af4e6e64a2c09d"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/2821546812294046773",
                    "c052370c49670867331c9bb37289878829d379bda8140a5e3e801ccae0af48c2"},
                {"native:frostbite:res:6a5be5db",
                    "expressionshader/bindingsignature/7474415705776073301",
                    "b088fc79799ae3957908f2fa053348755d1294ad7fcd92fd37ddd1b967824386"},
            };
            static constexpr NativeResource color_57075b5f4c91bce2[]{
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/14734726414027280458",
                    "4cf5b412bf07aef0ba6f59257e704f92f87f0758cb60af2254d840d1f1605e78"},
            };
            static constexpr NativeResource color_5cbeab03b92edbd8[]{
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/502471308593656335",
                    "1b9dbd84bc14648b5386cdd239479e361bcec7bbb1d058082a2c332912c6700e"},
            };
            static constexpr NativeResource color_8571cc33e4b58c25[]{
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/13064457065097407432",
                    "98db480a62fd328ad70c5eefa9252747e5f15a5ff7f519c43f1d55fc287edf3c"},
            };
            static constexpr NativeResource color_aa60291ccfa0d01f[]{
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/8566716224210306957",
                    "719996ea151db6a67aa8a7b174008c70cae80fdd9fdbca73522d62b90bdbc850"},
            };
            static constexpr NativeResource color_e9b65dc4880949fb[]{
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/6180471552798994045",
                    "eb7bb6d57e983662a26a6f7ce33be585e8638fa51e2b951353f7d9d340363d7a"},
            };
            static constexpr NativeResource color_eceabc60a7c6f708[]{
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/7219170188206377958",
                    "759e6e68f8a957e89ac3b2f1e2b21ecdd62b9aa882326729f77ee8e0621976f1"},
            };
            constexpr NativePermutation color[]{
                {0x57075b5f4c91bce2,
                    "da23c28c552911fec1cf62e6b99dec1afd0033500937e323ce84f6a3d5cdaa5b",
                    color_57075b5f4c91bce2},
                {0x5cbeab03b92edbd8,
                    "280f7f6521cfb574588ac969eb5d83f05af2b061cbccd902a1309c0e4c11721a",
                    color_5cbeab03b92edbd8},
                {0x8571cc33e4b58c25,
                    "c4eba6e1cd5721c45e40486ab8d70c7257ba2e290974b01428a776d28be0fe0f",
                    color_8571cc33e4b58c25},
                {0xaa60291ccfa0d01f,
                    "3795b6c3e6bc737bfde2b165db58533ca160ae5f43a28ae19bc951706ff6af10",
                    color_aa60291ccfa0d01f},
                {0xe9b65dc4880949fb,
                    "ab011d479ea5c46ad1a08eb901313176547108fd4a00fe56e18e38de01c22376",
                    color_e9b65dc4880949fb},
                {0xeceabc60a7c6f708,
                    "b7f831be8cbf3906e97868ca343382ad3b14360d7ce81937c53392829045fcb7",
                    color_eceabc60a7c6f708},
            };
            static constexpr NativeResource depth_690427852b3bbf9c[]{
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/4251213049911955288",
                    "7ab62f238a39f8439a7b2d8fa9c08df1ef228e28eb870b17fc47fab450282eb8"},
            };
            static constexpr NativeResource depth_eda911cf9628d83f[]{
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/9389438976971165417",
                    "586e4d0db1ceb2a03eb46c75e5e3034629e5ffb304e80fab262a35d40926c026"},
            };
            static constexpr NativeResource depth_fbab7d8304f309e7[]{
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/4359717658236636323",
                    "ba4ac98d0cf3e23dae6e1b5af4367f625712a2d688f6606913d61b37e33a97d6"},
            };
            constexpr NativePermutation depth[]{
                {0x690427852b3bbf9c,
                    "e138568f9b6a87619636b26db4a5860e78357417e34926119e0e1f47a01e3831",
                    depth_690427852b3bbf9c},
                {0xeda911cf9628d83f,
                    "352134cddefbd10731dd4dc897819e393056694875da449f3a1d85ec3e6f2a2f",
                    depth_eda911cf9628d83f},
                {0xfbab7d8304f309e7,
                    "2e12fbf076d7b9cc3878d573afc05ad8e30f87cce892259a7174df1aef039228",
                    depth_fbab7d8304f309e7},
            };
            std::set<std::uint64_t> terminals;
            if (!verified_program(read,
                    owner,
                    key,
                    0x9aa440ed54361fc0,
                    color,
                    color_inputs,
                    failure,
                    global_color_collection,
                    nullptr,
                    nullptr,
                    &terminals) ||
                !verified_program(read, owner, depth_key, 0x602e16aa6ff86201, depth, depth_inputs, failure) ||
                !std::ranges::all_of(common_inputs, [&](const auto &source) {
                return verified_resource(read, owner, source, failure);
            })) {
                return false;
            }
            if (terminals.contains(0x5cbeab03b92edbd8) || terminals.contains(0x8571cc33e4b58c25) ||
                terminals.contains(0xeceabc60a7c6f708)) {
                return std::ranges::all_of(irradiance_inputs, [&](const auto &source) {
                    return verified_resource(read, owner, source, failure);
                });
            }
            return true;
        }

        constexpr std::uint64_t foliage_software_card_key = 0xce3e29d0fd4be58d;
        constexpr std::uint64_t uprooted_stump_foliage_key = 0x2a8739dcc2e770e8;

        /** @brief 核对树桩枝叶的两条原始颜色终端、双面状态及配对的原始深度终端。 */
        bool uprooted_stump_foliage_programs(ContentRead &read,
            const asset::AssetRef &owner,
            std::uint64_t key,
            std::uint64_t depth_key,
            diagnostics::Failure &failure) {
            static constexpr NativeResource rigid_sources[]{
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/6318140957856843896",
                    "0f35b5fabb422581d03b27d7accb3e845dc535a924aff089365fc181a6ddea99"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/85da6386-37ed-01ee-8623-837ceeaf72c8",
                    "4401ab285b42ad94c115981588514671f21a1bc0bf415acd4db2603bf32a472f"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/1a1d7558-bf9b-929c-a239-a4ea9e46073e",
                    "dafa11eced362ab040def2c1856ed399154744cd9b51184907fde0af358efc9e"},
            };
            static constexpr NativeResource baked_sources[]{
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/14917145925831544946",
                    "c876f166010eeb796fe80679ea09536052d2210992867425a0f8e44520a8acd5"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/b0d5c1cd-977f-fd14-4c43-28b2e9d32a26",
                    "235ce62915003465eb3472e94859baa827bdd13e3ff351df25f98823f426143f"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/42c316a5-cc37-b40b-6a1e-cde617710879",
                    "a315fd97c6b7ab0ef045748f6b2eeeb98af555dbe441b0c8539449681c337bc7"},
            };
            constexpr NativePermutation color[]{
                {0x3bb0e42d83ba534b, "c4f70335099dc37a0149a737d9558c71dd53ed3a29391c4f8b526890ddebee52", rigid_sources},
                {0xaf2d16652b114f99, "1ffbe1b3872e505307900a303c93be83f78d9f4ffcc850c1673f2bf3762a38ac", baked_sources},
            };
            constexpr NativeResource color_inputs[]{{"native:frostbite:res:a19b025d",
                "expressionshader/bindingset/18175150859917343479",
                "8c5fba868487a997cf9d2fed79adb1673a30cd2738717e8445d2e97b8026d882"}};
            constexpr NativePermutation depth[]{
                {0x6021da0b1b6cf423, "ddfed106d7a50c171a37267e6da2e225818ff6b02787c5fd651f6cad57a49afd"},
            };
            constexpr NativeResource depth_inputs[]{
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/9419731163321714651",
                    "5129c5bba53cffb6063e7940a660bef97d17ae0e9394197ba499d01af5d422d1"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/5606650150682193290",
                    "8eb9a09f8e27d80ae6bd19238b73c9d8355b6987885e2ee0ba0f28e000fc2b20"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/30ed4755-3e51-2f76-008d-41f727fabd5a",
                    "9a9424788195ad568030212e9c2d94245193e02ba0bf0af70732d494759eefba"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/7ba48ff3-8190-9a30-6aa2-dfa09f1e5bda",
                    "9c67c08d3f23a3a40c90d2561c371b294f8711b908920b451b81bc131e64b448"},
            };
            return verified_program(read, owner, key, 0x9aa440ed54361fc0, color, color_inputs, failure) &&
                verified_program(read, owner, depth_key, 0x602e16aa6ff86201, depth, depth_inputs, failure);
        }

        /** @brief 核验带独立植被遮蔽法线的卡片排列及其原始深度配对。 */
        bool foliage_software_card_programs(ContentRead &read,
            const asset::AssetRef &owner,
            std::uint64_t key,
            std::uint64_t depth_key,
            diagnostics::Failure &failure) {
            constexpr NativePermutation color[]{
                {0x04ffbbcaaecc0ff6, "40b127d292ea0e60aaaea98245df6a7dfa32682027a3a95aecbe9f3ee3ecf316"},
                {0x0d0ce9c9e930fd33, "0b3ecacab2bd63a9d72dff22de7c42c077026740ac67cca9a21ccf114e0fe9e4"},
                {0x92aad9db14c422ad, "71ffff88795362ddd7f95fac719e783b5da61c984b3077d3e30741ff76a30c30"}};
            constexpr NativePermutation depth[]{
                {0x7fcbb2c8bcfc7f5e, "b670f9962d0ad5d60f037d2b8cc696942b729fbae9b4a59d1e051dde432567ab"},
                {0xcec2a777a1f0bf4f, "5e21b60d01b19b1416788ef25aba454e1b4648412e4f7b4a0a2f026d221d5836"},
                {0xfc17b92c5d3a7d64, "a818bc1f9583766dcdfd6b9495a3a6ef7c557d243f08c9f6f5c9be35f7fe5767"}};
            constexpr NativeResource color_sources[]{
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/0a9416d9-87e0-1e01-d1c9-08cded60b43b",
                    "75c1cdf7773eb0fea5b8c3834cc9f56b33f4868681d5ce581cdf11ea8944fd3d"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/fe88126b-0616-0bac-90a3-95058544109f",
                    "d9307fffa74a434996f34fcc88bf3786cecf62fa483a6cf86aef78d430f29ba2"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/18175150859917343479",
                    "8c5fba868487a997cf9d2fed79adb1673a30cd2738717e8445d2e97b8026d882"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/12656749086646513076",
                    "b2f097058cbbf1dd225487672e949ea9b01594cd69b665820ad635bbea1bc1b2"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/2821546812294046773",
                    "c052370c49670867331c9bb37289878829d379bda8140a5e3e801ccae0af48c2"},
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/2488536505919369783",
                    "862622f28880ff7d6a7b30d39b01c67912c0c92a62b65e8fb5e90c91d7ca3edf"},
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/4240026536144438086",
                    "3c12424c2d6c8d92e3c56a7a6f426369f64c255d947222e582c67ce0047fe9c0"},
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/680148304479079022",
                    "542388d86a83333f4f341a39e2557cfcab8f1ba754ecd1154225b5db05ca1eac"},
                {"native:frostbite:res:6a5be5db",
                    "expressionshader/bindingsignature/7474415705776073301",
                    "b088fc79799ae3957908f2fa053348755d1294ad7fcd92fd37ddd1b967824386"}};
            constexpr NativeResource depth_sources[]{
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/9852d5b6-d28f-8929-f6c1-d23f8935eeea",
                    "63a868234c6ee78aab9ce12fa1f7e99af7639e76137e6c99828addcd471bf7e9"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/7ba48ff3-8190-9a30-6aa2-dfa09f1e5bda",
                    "9c67c08d3f23a3a40c90d2561c371b294f8711b908920b451b81bc131e64b448"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/5606650150682193290",
                    "8eb9a09f8e27d80ae6bd19238b73c9d8355b6987885e2ee0ba0f28e000fc2b20"},
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/9585019892338085571",
                    "a92563e3775f85eaa8fb7b93a3c26eb35afabcae4a93108786398456809783a8"},
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/7557169458963380222",
                    "176180fef0f7d4aa9ccf0be9a6825b78e28dfd1dc50a369e5246860a58f2a743"},
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/243385267052413622",
                    "d990ac22da8bc47cb52e4617ff15f2ec4a78df86d8865f02fd126d98f8dedec6"}};
            return verified_program(read, owner, key, 0x9aa440ed54361fc0, color, color_sources, failure) &&
                verified_program(read, owner, depth_key, 0x602e16aa6ff86201, depth, depth_sources, failure);
        }

        bool foliage_permutations(ContentRead &read,
            const asset::AssetRef &owner,
            std::uint64_t key,
            const MeshSectionSource &section,
            diagnostics::Failure &failure,
            bool use_volume,
            bool &surface_vertices_verified) {
            if (!section.depth_key) {
                return unavailable_content(failure, "Frostbite foliage has no unique source depth section");
            }
            if (key == uprooted_stump_foliage_key) {
                if (use_volume) {
                    return unavailable_content(failure, "Frostbite stump foliage has an unverified volume tint branch");
                }
                surface_vertices_verified = true;
                return uprooted_stump_foliage_programs(
                    read, owner, key, *section.depth_key + (key - section.compiled_key), failure);
            }
            if (key == foliage_software_card_key) {
                if (use_volume) {
                    return unavailable_content(failure, "Frostbite foliage card has an unverified volume tint branch");
                }
                surface_vertices_verified = true;
                return foliage_software_card_programs(
                    read, owner, key, *section.depth_key + (key - section.compiled_key), failure);
            }
            constexpr NativeShaderProgram color_vertices[]{
                {"967a185122f771c3857b3e7336a2ce9c",
                    {"native:frostbite:res:0e2b02f7",
                        "shaders/bytecode/51187a96-f722-c371-857b-3e7336a2ce9c",
                        "d453ff6898e7eaccad75f25553d143f13c0430e03807dcc83d84362e25321541"}},
                {"5880bce72e4a9f0fb2e2bab2554e93a3",
                    {"native:frostbite:res:0e2b02f7",
                        "shaders/bytecode/e7bc8058-4a2e-0f9f-b2e2-bab2554e93a3",
                        "a1716d4db78a5052f322fa24fe4a0132b47af9746fbabb25732186a5c985ac43"}},
                {"b56530b71977972d217fcd22f264a16b",
                    {"native:frostbite:res:0e2b02f7",
                        "shaders/bytecode/b73065b5-7719-2d97-217f-cd22f264a16b",
                        "1e9556388cb7ecf04cf3137d9811f53fb1a29de6c5d566fabcbd4b05f4e80496"}},
                {"6ec7e2de688c6ad8c15a15e5c8f5c1fb",
                    {"native:frostbite:res:0e2b02f7",
                        "shaders/bytecode/dee2c76e-8c68-d86a-c15a-15e5c8f5c1fb",
                        "724c58cc706a6bb07f990e9b619d9febabe927c580e16345b8d1f04865a1c94f"}},
                {"8663da85ed37ee018623837ceeaf72c8",
                    {"native:frostbite:res:0e2b02f7",
                        "shaders/bytecode/85da6386-37ed-01ee-8623-837ceeaf72c8",
                        "4401ab285b42ad94c115981588514671f21a1bc0bf415acd4db2603bf32a472f"}}};
            constexpr NativeShaderProgram color_pixels[]{
                {"e8cfcbe567147430415d1d684cbdcef9",
                    {"native:frostbite:res:0e2b02f7",
                        "shaders/bytecode/e5cbcfe8-1467-3074-415d-1d684cbdcef9",
                        "bb4f9eabce50eaf0593cdf558f46c13962e7adab2c4117ee9bae0775c2647643"}},
                {"58751d1a9bbf9c92a239a4ea9e46073e",
                    {"native:frostbite:res:0e2b02f7",
                        "shaders/bytecode/1a1d7558-bf9b-929c-a239-a4ea9e46073e",
                        "dafa11eced362ab040def2c1856ed399154744cd9b51184907fde0af358efc9e"}}};
            constexpr NativeResource color_sources[]{{"native:frostbite:res:a19b025d",
                "expressionshader/bindingset/18175150859917343479",
                "8c5fba868487a997cf9d2fed79adb1673a30cd2738717e8445d2e97b8026d882"}};
            constexpr NativeShaderProgram depth_vertices[]{
                {"de8bdb3b86a66bffa791f05a8d2f473f",
                    {"native:frostbite:res:0e2b02f7",
                        "shaders/bytecode/3bdb8bde-a686-ff6b-a791-f05a8d2f473f",
                        "3f06eb49a33dbb5210b6e9dbfeb63a4922679406126c7665cf703dd0e7321e1c"}},
                {"68cf19a3928348362737fc2311d2e04a",
                    {"native:frostbite:res:0e2b02f7",
                        "shaders/bytecode/a319cf68-8392-3648-2737-fc2311d2e04a",
                        "0949dbcc080c25e395cb51b3f988e79e8eee511135f6f6fae97ea786bfc3bc79"}},
                {"dd05403236ad6a3aa034204c097ec4d8",
                    {"native:frostbite:res:0e2b02f7",
                        "shaders/bytecode/324005dd-ad36-3a6a-a034-204c097ec4d8",
                        "b933219d40d65eac2a44ca2ec8f37b6d7e855bdf7c436bf5bdb98521036f05f3"}},
                {"5547ed30513e762f008d41f727fabd5a",
                    {"native:frostbite:res:0e2b02f7",
                        "shaders/bytecode/30ed4755-3e51-2f76-008d-41f727fabd5a",
                        "9a9424788195ad568030212e9c2d94245193e02ba0bf0af70732d494759eefba"}}};
            constexpr NativeShaderProgram depth_pixels[]{{"f38fa47b9081309a6aa2dfa09f1e5bda",
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/7ba48ff3-8190-9a30-6aa2-dfa09f1e5bda",
                    "9c67c08d3f23a3a40c90d2561c371b294f8711b908920b451b81bc131e64b448"}}};
            constexpr NativeResource depth_sources[]{{"native:frostbite:res:a19b025d",
                "expressionshader/bindingset/5606650150682193290",
                "8eb9a09f8e27d80ae6bd19238b73c9d8355b6987885e2ee0ba0f28e000fc2b20"}};
            constexpr std::array<std::string_view, 2> surface_vertices{
                "967a185122f771c3857b3e7336a2ce9c", "6ec7e2de688c6ad8c15a15e5c8f5c1fb"};
            return verified_bound_program(read,
                       owner,
                       key,
                       0x9aa440ed54361fc0,
                       18175150859917343479ull,
                       color_pixels,
                       color_vertices,
                       color_sources,
                       failure,
                       use_volume ? global_color_collection : 0,
                       surface_vertices,
                       &surface_vertices_verified) &&
                verified_bound_program(read,
                    owner,
                    *section.depth_key + (key - section.compiled_key),
                    0x602e16aa6ff86201,
                    5606650150682193290ull,
                    depth_pixels,
                    depth_vertices,
                    depth_sources,
                    failure);
        }

        asset::MaterialData foliage_material(std::uint64_t key,
            const std::array<std::uint32_t, 2> &images,
            FoliageInputs inputs,
            std::optional<std::uint32_t> volume,
            std::vector<float> volume_color,
            std::optional<std::uint32_t> normal) {
            auto data = color_material(key,
                "Frostbite foliage card",
                normal ? foliage_surface_algorithm : foliage_algorithm,
                normal
                    ? "The original color, depth mask, primary tangent normal and smoothness can be previewed under scene lights. Original wind, deferred foliage scattering, separate normal occlusion and frame lighting remain unresolved."
                    : "The original color, placement tint, authored volume color variation and depth mask can be previewed. Native foliage lighting, wind and deferred targets remain unresolved.");
            data.base_color = images[0];
            data.texture_slots = {{0, images[0]}, {1, images[1]}};
            if (key == foliage_software_card_key || key == uprooted_stump_foliage_key) {
                data.texture_slots = {{34, images[0]}, {32, images[1]}};
            }
            auto &instance = *data.adaptation->candidates.front().instance;
            instance.params.emplace("first_tint", std::move(inputs.first_tint));
            instance.params.emplace("second_tint", std::move(inputs.second_tint));
            instance.params.emplace("tint_amount", std::vector<float>{inputs.tint_amount});
            instance.params.emplace("angle_falloff", std::vector<float>{inputs.angle_falloff});
            instance.params.emplace("uniform_tint_weight", std::vector<std::uint32_t>{inputs.uniform_tint_weight});
            instance.params.emplace("vertex_tint_position", std::vector<std::uint32_t>{inputs.vertex_tint_position});
            instance.textures.emplace("color", material::TextureRef{images[0]});
            instance.textures.emplace("coverage_mask", material::TextureRef{images[1]});
            if (normal) {
                data.texture_slots.push_back({33, *normal});
                instance.textures.emplace("leaf_normal_smoothness", material::TextureRef{*normal});
            }
            if (volume) {
                data.texture_slots.push_back({32, *volume});
                instance.textures.emplace("color_variation", material::TextureRef{*volume});
                instance.params.emplace("volume_tint_enabled", std::vector<std::uint32_t>{1});
                instance.params.emplace("volume_tint_amount", std::vector{inputs.volume_tint_amount});
                instance.params.emplace("volume_tint", std::move(volume_color));
            }
            return data;
        }

        /** @brief e8c367db 仅写接收面法线与光滑度分支使用的 t34 和作者数据。 */
        struct ReceiverNormalDecalInputs {
            View mask;
            std::vector<float> uv_transform;
            float smoothness_scale, coverage_scale;
        };

        std::optional<ReceiverNormalDecalInputs> receiver_normal_decal_inputs(std::span<const DepotParameter> fields) {
            constexpr std::pair<std::string_view, std::uint32_t> controls[]{
                {"3f2bedc2258e97024a4fc3a101804821", 0}, // 不读取 t32。
                {"a43555c8579184d74a4fc3a1018092c4", 0}, // 不对覆盖应用多项式。
                {"f1ec3cb15dfbc3464a4fc3a10180050e", 1}, // t34 的蓝色给出光滑度。
                {"22ccfdaf636f55054a4fc3a10180ee51", 0}, // 使用网格法线。
                {"dfc8bc84db218f424a4fc3a1018058e3", 1}, // 光滑度来自纹理分支。
                {"819f7ac74522df5b4a4fc3a10180702e", 1}, // t34 的 Alpha 给出覆盖。
            };
            for (const auto &[header, expected] : controls) {
                const auto bytes = parameter_bytes(fields, header, 4);
                if (bytes.empty() || little<std::uint32_t>(bytes, 0) != expected) {
                    return {};
                }
            }
            const auto mask = parameter_bytes(fields, "58dbc688c87c8a653dd584cc0100196a", 32);
            auto offset = parameter_floats(parameter_bytes(fields, "8c6c7dd6eabdda204169ab390180ebb2", 8));
            const auto scale = parameter_floats(parameter_bytes(fields, "eef86a89f8f127934169ab39018074ec", 8));
            const auto smoothness = parameter_floats(parameter_bytes(fields, "690103ce2c517cc1c1b1a0140180a747", 4));
            const auto coverage = parameter_floats(parameter_bytes(fields, "ee88d6615aa0ecf8c1b1a0140180c2e0", 4));
            if (mask.empty() || offset.empty() || scale.empty() || smoothness.empty() || coverage.empty()) {
                return {};
            }
            offset.insert(offset.end(), scale.begin(), scale.end());
            return ReceiverNormalDecalInputs{mask, std::move(offset), smoothness.front(), coverage.front()};
        }

        bool receiver_normal_decal_permutation(ContentRead &read,
            const asset::AssetRef &owner,
            std::uint64_t key,
            bool &selected,
            diagnostics::Failure &failure) {
            static constexpr NativeResource mirrored_state[]{
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/2338942338643292423",
                    "8ba6fdd77c23b9c5fd1d585e62b64dbaaa3a8dd158e68d0f100dc2cacf7188d4"},
            };
            constexpr std::uint64_t mirrored_terminal = 0x545c5031ceb33cff;
            // 两个终端只写目标 0 的 RGB，绕序选择由 Mesh:MirroredTransform 决定。
            constexpr NativePermutation variants[]{
                {0xba4ee714df75c295, "495b12959e8f5544afa4ff72bd92096a03e0666887399f8c7aaa45101f5667cc"},
                {mirrored_terminal, "e800d183bf6f0a917a8539b3aa730455dc5a10ccfa14f44a549c3d93c04d23f0", mirrored_state},
            };
            constexpr NativeResource sources[]{
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/633452318213664416",
                    "d0090442fac9a569bd11abc75d0c4d6c98b0c199532369d1278b27b14f20a6f0"},
                {"native:frostbite:res:6a5be5db",
                    "expressionshader/bindingsignature/7474415705776073301",
                    "b088fc79799ae3957908f2fa053348755d1294ad7fcd92fd37ddd1b967824386"},
                {"native:frostbite:res:589bb36e",
                    "expressionshader/passbinding/8879409781",
                    "12aed90f48ba3e592e52d7ea51441afd2b38e25fb7683d585ee8184460429fa2"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/2033947170673034056",
                    "a5927b9fa688bcc058dcad0c0ea5360c3d9e186227e5340296b52138aacda0f6"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/873635316803841787",
                    "7ad35c8a0b46540fcb5d21d3f72d8b030b13022b774a31629d2e14eed75b1471"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/3145314611154297880",
                    "9ee54338c915b4f9b8ce84649183bfc26ff8cd99c3c016b6c5e27c68d571dbe3"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/e8c367db-7e9c-c542-1674-c758d2fab789",
                    "3de6102aec640fb69e840a45a2c015e155e1dc67361ed5e0a9554bb821804573"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/bcd190c8-c405-5929-ebae-638e74f14640",
                    "ba13f5a02b40c1b5094af8e7cddb6636ec68f1aaa09e07f5f8fef26dcbd56698"},
            };
            std::set<std::uint64_t> terminals;
            if (!verified_program(read,
                    owner,
                    key,
                    0x22e9bcaf4a01760b,
                    variants,
                    sources,
                    failure,
                    0,
                    nullptr,
                    &selected,
                    &terminals)) {
                return false;
            }
            if (!terminals.contains(mirrored_terminal)) {
                return true;
            }
            if (key != 0x6cf044455bd6537d || terminals.size() != 2) {
                return unavailable_content(failure, "Frostbite receiver decal uses an unverified winding selection");
            }
            // 该原始技术记录按 Bool 的 false / true 分别选择常规和镜像绕序。
            constexpr NativeResource selector{"native:frostbite:res:e2e6955b",
                "game/glaciermp/levels/mp_contaminated/mp_contaminated_win32_shaderstate_db",
                "c4cd8031f1368db9e34b4a55fc75410256c161e4b5f45b75a67b3e765e1b6a49"};
            return verified_resource(read, owner, selector, failure);
        }

        asset::MaterialData receiver_normal_decal_material(
            std::uint64_t key, std::uint32_t index, ReceiverNormalDecalInputs input) {
            auto data = color_material(key,
                "Frostbite receiver normal and smoothness decal",
                receiver_normal_decal_algorithm,
                "The deferred raster preview blends the authored normal and smoothness onto the opaque receiver. "
                "Native attachment quantization and frame-dependent mip bias remain unresolved.");
            data.texture_slots.push_back({34, index});
            auto &instance = *data.adaptation->candidates.front().instance;
            instance.params.emplace("uv_transform", std::move(input.uv_transform));
            instance.params.emplace("smoothness_scale", std::vector{input.smoothness_scale});
            instance.params.emplace("coverage_scale", std::vector{input.coverage_scale});
            instance.textures.emplace("surface_mask", material::TextureRef{index});
            return data;
        }

        /** @brief 已核验的作者输入分支，数值对应覆层程序的 color_mode。 */
        enum class ReceiverColorMode : std::uint32_t {
            uniform,
            textured,
            warped,
            warped_color_alpha
        };

        std::optional<ReceiverColorMode> receiver_color_decal_mode(std::uint64_t key) {
            switch (key) {
            case 0xdf6ac5513f41e392:
            case 0x1bf4122626ccb571: {
                return ReceiverColorMode::uniform;
            }
            case 0x6cf044459296488a:
            case 0x3bb5c0b9f9abeb2b: {
                return ReceiverColorMode::textured;
            }
            case 0x33030096aa7717f6:
            case 0x330300965de45b81: {
                return ReceiverColorMode::warped;
            }
            case 0x6cf044453c8de66c: {
                return ReceiverColorMode::warped_color_alpha;
            }
            default: {
                return {};
            }
            }
        }

        /** @brief 校验决定采样和写入分支的原始 Set0 字段。
         *  @param[out] metalness_from_mask 核验成功时写入 b64，1 表示金属度乘 t34.B。
         */
        bool receiver_color_decal_controls(
            std::span<const DepotParameter> fields, ReceiverColorMode mode, std::uint32_t &metalness_from_mask) {
            const auto flag = [&](std::string_view header, std::uint32_t value) {
                const auto bytes = parameter_bytes(fields, header, 4);
                return !bytes.empty() && little<std::uint32_t>(bytes, 0) == value;
            };
            const bool textured = mode == ReceiverColorMode::textured;
            const bool warped_color_alpha = mode == ReceiverColorMode::warped_color_alpha;
            const auto metalness_control = parameter_bytes(fields, "280ddeefa6a6a3ff4a4fc3a10180eacb", 4);
            if (metalness_control.empty() || !flag("3f2bedc2258e97024a4fc3a101804821", 0) ||
                !flag("a43555c8579184d74a4fc3a1018092c4", 0) ||
                !flag("dfc8bc84db218f424a4fc3a1018058e3", warped_color_alpha ? 0u : 1u) ||
                !flag("819f7ac74522df5b4a4fc3a10180702e", 1) ||
                !flag("f1ec3cb15dfbc3464a4fc3a10180050e", textured ? 0u : 1u) ||
                (mode != ReceiverColorMode::warped && !warped_color_alpha &&
                    !flag("f3b1fa4258c10e4c4a4fc3a101800eb7", textured ? 1u : 0u))) {
                return false;
            }
            const auto source = little<std::uint32_t>(metalness_control, 0);
            if (source > (textured ? 1u : 0u)) {
                return false;
            }
            metalness_from_mask = source;
            return true;
        }

        /** @brief 核验原始材质只写光滑度 B、底色 RGB 和金属度 G 的终端，以及镜像选择。 */
        bool receiver_color_decal_permutation(ContentRead &read,
            const asset::AssetRef &owner,
            std::uint64_t key,
            ReceiverColorMode mode,
            diagnostics::Failure &failure) {
            static constexpr NativeResource authored[]{
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/7711914360935951557",
                    "e8a52a4ce02f539ea45ec5b9133930eb11c74fe5993f2c6fc3c2a8c652a8c1c3"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/5041170882305916083",
                    "be2a1c189514b448b65218801a7781cdf3c9fc42ea519d5f2c3fdda072cd44fe"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/bcd190c8-c405-5929-ebae-638e74f14640",
                    "ba13f5a02b40c1b5094af8e7cddb6636ec68f1aaa09e07f5f8fef26dcbd56698"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/8b67f091-568c-be78-0a4b-c572ad93048d",
                    "8fd05065e90fd2ebc9167d6d48b505281fd7e6c0975a1023ea629371743a36f6"}};
            static constexpr NativeResource mirrored[]{
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/10279308048338580388",
                    "149b39d20296fac3b022206be129de26b9b822240d122f93f61890008be35279"},
                {"native:frostbite:res:e2e6955b",
                    "game/glaciermp/levels/mp_contaminated/mp_contaminated_win32_shaderstate_db",
                    "c4cd8031f1368db9e34b4a55fc75410256c161e4b5f45b75a67b3e765e1b6a49"},
            };
            static constexpr NativeResource warped[]{
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/5693658756702100394",
                    "a7c5b300a8a369989140b8059b8d45d6bb96b94fdd25ac3d10e9d2e7dddef5e1"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/7200113847556103976",
                    "2ee71161b777fdded1d054380ee1387eac0d2a4f9232b55e314de82c2d62f588"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/e6b5f1fe-c059-394e-0d90-eea672fece00",
                    "976df8a3ef07c6d5af79fa2bdac13c91e57ebb7f5af8a32dd441496e7bc06bfc"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/967d3d87-4319-a77b-375a-f174ddc3abaa",
                    "27a877f5a845c640e2bc8e6513102264379583bfa086fe8a54d19309398aaae6"}};
            static constexpr NativeResource common[]{
                {"native:frostbite:res:7d98f632",
                    "expressionshader/inputlayout/10790490811521236243",
                    "fdee64a49b6ed219de5a6b6603932b4a3456ec272e5e65ef494801cf10008da0"},
                {"native:frostbite:res:6a5be5db",
                    "expressionshader/bindingsignature/7474415705776073301",
                    "b088fc79799ae3957908f2fa053348755d1294ad7fcd92fd37ddd1b967824386"},
                {"native:frostbite:res:589bb36e",
                    "expressionshader/passbinding/8879409781",
                    "12aed90f48ba3e592e52d7ea51441afd2b38e25fb7683d585ee8184460429fa2"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/873635316803841787",
                    "7ad35c8a0b46540fcb5d21d3f72d8b030b13022b774a31629d2e14eed75b1471"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/3145314611154297880",
                    "9ee54338c915b4f9b8ce84649183bfc26ff8cd99c3c016b6c5e27c68d571dbe3"},
            };
            static constexpr NativePermutation author_terminals[]{
                {0x3059a380a0c4f170, "cd311db77886859dfc1fa1cfa3a92a66cfd584437ffeeb3f8297311561bbdc1f", authored},
                {0x6a58c1c3433e1085, "ab6b091d24a494c1f534eb772037ea9f46881ac0a1d2b00c957c632c35b98691", mirrored},
            };
            static constexpr NativePermutation warped_terminal[]{
                {0xb6d93315b6d38b1c, "a9aa02137966130be0db5cf7598306e8877b3c9709000d8bf0603762d5cca445", warped},
            };
            static constexpr NativeResource warped_alternate_raster[]{
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/17279513009212629989",
                    "27b1fb58f89aecf183b9587062037bcc0584552b249e1a70a131a715cc43e425"},
                {"native:frostbite:res:e2e6955b",
                    "game/glaciermp/levels/mp_eastwood/mp_eastwood_win32_shaderstate_db",
                    "42aac63ed3a6c49e3719efbc56edb9c5a573734dd8335711b5275bdccc177e87"},
            };
            if (mode == ReceiverColorMode::warped_color_alpha) {
                constexpr NativePermutation terminals[]{warped_terminal[0],
                    {0xcdf647c21be3c888,
                        "af29561121fe2eaabbcba41737b8c1ea6c909cc33e543b59701d8526dd75ab90",
                        warped_alternate_raster}};
                return verified_program(read, owner, key, 0x22e9bcaf4a01760b, terminals, common, failure);
            }
            if (mode == ReceiverColorMode::warped) {
                return verified_program(read, owner, key, 0x22e9bcaf4a01760b, warped_terminal, common, failure);
            }
            const auto count = mode == ReceiverColorMode::textured ? std::size(author_terminals) : 1u;
            return verified_program(read,
                owner,
                key,
                0x22e9bcaf4a01760b,
                std::span<const NativePermutation>(author_terminals).first(count),
                common,
                failure);
        }

        /** @brief 原生贴花的局部表面输入。 */
        struct DecalSurfaceInputs {
            View texture;
            float smoothness;
            bool use_normal;
            /// @brief 光滑度来源。0 使用作者常量，1 乘 t34.A，2 乘 t34.B。
            std::uint32_t texture_smoothness;
        };

        /** @brief 原生网格贴花从 cb1 取得颜色与 UV 变换，从 t33 Alpha 取得覆盖。 */
        struct DecalInputs {
            View texture;
            std::vector<float> tint, uv_offset, uv_scale;
            float opacity;
            std::uint32_t texture_color = 0;
            std::optional<DecalSurfaceInputs> surface;
            bool constant_coverage = false;
        };

        std::optional<DecalInputs> decal_inputs(std::span<const DepotParameter> fields) {
            const auto texture = parameter_bytes(fields, "cd99721e7e4a380b3dd584cc01001887", 32);
            if (texture.empty()) {
                return {};
            }
            // 这些原始分支用 t33 Alpha 和作者倍率计算覆盖，额外覆盖来源和多项式均关闭。
            constexpr std::pair<std::string_view, std::uint32_t> switches[]{{"3f2bedc2258e97024a4fc3a101804821", 0},
                {"a43555c8579184d74a4fc3a1018092c4", 0},
                {"f1ec3cb15dfbc3464a4fc3a10180050e", 0}};
            for (const auto &[header, value] : switches) {
                const auto bytes = parameter_bytes(fields, header, 4);
                if (bytes.empty() || little<std::uint32_t>(bytes, 0) != value) {
                    return {};
                }
            }
            const auto coverage_mode = parameter_bytes(fields, "819f7ac74522df5b4a4fc3a10180702e", 4);
            if (coverage_mode.empty() || little<std::uint32_t>(coverage_mode, 0) > 1) {
                return {};
            }
            const bool authored_texture_color = little<std::uint32_t>(coverage_mode, 0) == 0;
            if (authored_texture_color) {
                // 8b67f091 的 +72 为零时保持 t33 Alpha，+80 启用 t33 RGB 与 Tint 相乘。
                const auto color_enabled = parameter_bytes(fields, "f3b1fa4258c10e4c4a4fc3a101800eb7", 4);
                if (color_enabled.empty() || little<std::uint32_t>(color_enabled, 0) != 1) {
                    return {};
                }
            }
            auto tint = parameter_floats(parameter_bytes(fields, "a0156baecd86dd20f11af8250180f0e8", 12));
            auto uv_offset = parameter_floats(parameter_bytes(fields, "8c6c7dd6eabdda204169ab390180ebb2", 8));
            auto uv_scale = parameter_floats(parameter_bytes(fields, "eef86a89f8f127934169ab39018074ec", 8));
            const auto opacity = parameter_floats(parameter_bytes(fields, "ee88d6615aa0ecf8c1b1a0140180c2e0", 4));
            if (tint.empty() || uv_offset.empty() || uv_scale.empty() || opacity.empty()) {
                return {};
            }
            return DecalInputs{texture,
                std::move(tint),
                std::move(uv_offset),
                std::move(uv_scale),
                opacity.front(),
                authored_texture_color};
        }

        bool decal_permutation(ContentRead &read,
            const asset::AssetRef &owner,
            std::uint64_t key,
            std::span<const DepotParameter> fields,
            DecalInputs &input,
            diagnostics::Failure &failure) {
            constexpr NativePermutation variants[]{
                {0x3059a380a0c4f170, "cd311db77886859dfc1fa1cfa3a92a66cfd584437ffeeb3f8297311561bbdc1f"},
                {0x6a58c1c3433e1085, "ab6b091d24a494c1f534eb772037ea9f46881ac0a1d2b00c957c632c35b98691"}};
            constexpr NativeResource sources[]{{"native:frostbite:res:250047b2",
                                                   "expressionshader/permutationshareddata/7711914360935951557",
                                                   "e8a52a4ce02f539ea45ec5b9133930eb11c74fe5993f2c6fc3c2a8c652a8c1c3"},
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/10279308048338580388",
                    "149b39d20296fac3b022206be129de26b9b822240d122f93f61890008be35279"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/5041170882305916083",
                    "be2a1c189514b448b65218801a7781cdf3c9fc42ea519d5f2c3fdda072cd44fe"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/8b67f091-568c-be78-0a4b-c572ad93048d",
                    "8fd05065e90fd2ebc9167d6d48b505281fd7e6c0975a1023ea629371743a36f6"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/bcd190c8-c405-5929-ebae-638e74f14640",
                    "ba13f5a02b40c1b5094af8e7cddb6636ec68f1aaa09e07f5f8fef26dcbd56698"}};
            diagnostics::Failure issue;
            if (verified_program(read, owner, key, 0x22e9bcaf4a01760b, variants, sources, issue)) {
                return true;
            }
            if (issue.code != "unsupported_content" || input.texture_color != 0) {
                failure = std::move(issue);
                return false;
            }
            static constexpr NativeResource constant_coverage_sources[]{
                sources[0],
                sources[2],
                sources[3],
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/9dba6cd9-de99-9890-a5eb-fdcb9a2d2735",
                    "15d8e509b536b92b818ac7cda84382f22d814f74d1cfdf1d83b7c9bc9b493279"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/873635316803841787",
                    "7ad35c8a0b46540fcb5d21d3f72d8b030b13022b774a31629d2e14eed75b1471"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/3145314611154297880",
                    "9ee54338c915b4f9b8ce84649183bfc26ff8cd99c3c016b6c5e27c68d571dbe3"},
            };
            constexpr NativePermutation constant_coverage_variants[]{
                {0xdea313965ce49d9c, "f4d8803cd4a02edefe43b82bfb7bd2e168879b6e8f6bdebdc91bf5967549ee80"},
            };
            bool constant_coverage = false;
            if (!verified_program(read,
                    owner,
                    key,
                    0x22e9bcaf4a01760b,
                    constant_coverage_variants,
                    constant_coverage_sources,
                    failure,
                    0,
                    nullptr,
                    &constant_coverage)) {
                return false;
            }
            if (constant_coverage) {
                // 8b67f091 的 b56 为零时，DBuffer 颜色覆盖直接读取 b76。
                // b72 与 b68 均为 1 时，光滑度从 b60 与 t34.B 得到。
                const auto mode = parameter_bytes(fields, "819f7ac74522df5b4a4fc3a10180702e", 4);
                const auto use_texture = parameter_bytes(fields, "dfc8bc84db218f424a4fc3a1018058e3", 4);
                const auto smoothness =
                    parameter_floats(parameter_bytes(fields, "690103ce2c517cc1c1b1a0140180a747", 4));
                const auto texture = parameter_bytes(fields, "58dbc688c87c8a653dd584cc0100196a", 32);
                if (mode.empty() || little<std::uint32_t>(mode, 0) != 1 || use_texture.empty() ||
                    little<std::uint32_t>(use_texture, 0) != 1 || smoothness.empty() || texture.empty()) {
                    return unavailable_content(failure, "Frostbite mesh decal has an unverified t34 blue branch");
                }
                input.constant_coverage = true;
                input.surface = DecalSurfaceInputs{texture, smoothness.front(), false, 2};
                return true;
            }
            static constexpr NativeResource textured_state[]{
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/14890625513714469482",
                    "1ba7cfbfbb8d246300b9b421c62815f12de62a8b9ba6742670b0a4cbc2d861b7"},
            };
            // 两个 DBuffer 排列的程序和绑定相同，两个原始状态均剔除背面。
            static constexpr NativeResource alternate_textured_state[]{
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/17671777748214256799",
                    "b3d65fa6f1ef300cc365c3faefc75902d1e0aafe29a7c1added75bc4e00ee495"},
            };
            constexpr NativePermutation textured[]{
                {0x81bfec600171bdb3,
                    "246d70a7d799af04f943be149aa53d394237b96337fa02347dd352bde899116b",
                    textured_state},
                {0x997279d2d8012657,
                    "bc734d234353452dd03987c6fa62f6d704bb52582652da1f5fe0a4654a7aa7f6",
                    alternate_textured_state},
            };
            constexpr NativeResource textured_sources[]{
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/147180550206490560",
                    "69d19c831c8857974fb5845cc7e23e417d08bc6beaa6f60345064a16a8d7da07"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/873635316803841787",
                    "7ad35c8a0b46540fcb5d21d3f72d8b030b13022b774a31629d2e14eed75b1471"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/3145314611154297880",
                    "9ee54338c915b4f9b8ce84649183bfc26ff8cd99c3c016b6c5e27c68d571dbe3"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/9dba6cd9-de99-9890-a5eb-fdcb9a2d2735",
                    "15d8e509b536b92b818ac7cda84382f22d814f74d1cfdf1d83b7c9bc9b493279"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/8289f7cd-b77d-d6e6-0a68-a1b2d0ac8ca7",
                    "8c642455dfb5033032588e241b835e9c2ca4738225c07516a7d76bf2db116ec1"},
            };
            static constexpr NativeResource rigid_surface_sources[]{
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/14890625513714469482",
                    "1ba7cfbfbb8d246300b9b421c62815f12de62a8b9ba6742670b0a4cbc2d861b7"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/3145314611154297880",
                    "9ee54338c915b4f9b8ce84649183bfc26ff8cd99c3c016b6c5e27c68d571dbe3"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/bcd190c8-c405-5929-ebae-638e74f14640",
                    "ba13f5a02b40c1b5094af8e7cddb6636ec68f1aaa09e07f5f8fef26dcbd56698"},
            };
            // 蒙皮排列的光栅状态、像素代码和材质字段不变，静态预览读取已核对的主 UV 和顶点方向。
            static constexpr NativeResource skinned_surface_sources[]{
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/620952192175190670",
                    "a6197d11d9adcfbfcc290628a116769d3ba1376cab411a7ba4ec0e950ac0ea5c"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/13380142613959540992",
                    "038cc08a895cb95310d86816dc6f4e03523b9af56fbe7c4c6d88c8cd2944d31c"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/d58b5a2a-aac7-10ed-26bb-d33a3fabc801",
                    "48118afda6beff68ebd8279e71368914374f4c751330f35dc6512939a2c3f148"},
            };
            constexpr NativePermutation local_surface[]{
                {0xbfb9157e16cd78f4,
                    "4a23d2cf6eea5accb165ac9498d56881177dcd4a0216c9ec710629d97c3d4ab5",
                    rigid_surface_sources},
                {0x4e2241d67e92ce80,
                    "2906b5e6f907fad42ef4487c8c1efd5fb2d220552f33dadd3ca309ea6dd0eca0",
                    skinned_surface_sources},
            };
            constexpr NativeResource local_surface_sources[]{
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/147180550206490560",
                    "69d19c831c8857974fb5845cc7e23e417d08bc6beaa6f60345064a16a8d7da07"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/873635316803841787",
                    "7ad35c8a0b46540fcb5d21d3f72d8b030b13022b774a31629d2e14eed75b1471"},
                {"native:frostbite:res:6a5be5db",
                    "expressionshader/bindingsignature/7474415705776073301",
                    "b088fc79799ae3957908f2fa053348755d1294ad7fcd92fd37ddd1b967824386"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/8289f7cd-b77d-d6e6-0a68-a1b2d0ac8ca7",
                    "8c642455dfb5033032588e241b835e9c2ca4738225c07516a7d76bf2db116ec1"},
            };
            const auto exposes_surface =
                verified_program(read, owner, key, 0x22e9bcaf4a01760b, local_surface, local_surface_sources, issue);
            if (!exposes_surface) {
                if (issue.code != "unsupported_content") {
                    failure = std::move(issue);
                    return false;
                }
                if (!verified_program(read, owner, key, 0x22e9bcaf4a01760b, textured, textured_sources, failure)) {
                    return false;
                }
            }
            // 该排列的 b1+120 关闭附加叠色和覆盖变换。b1+112 控制 t33 RGB，覆盖仍取 t33 Alpha。
            const auto overlay = parameter_bytes(fields, "c65b52de7610891d4a4fc3a10180241a", 4);
            const auto texture_color = parameter_bytes(fields, "f3b1fa4258c10e4c4a4fc3a101800eb7", 4);
            if (overlay.empty() || little<std::uint32_t>(overlay, 0) != 0 || texture_color.empty()) {
                return unavailable_content(
                    failure, "Frostbite mesh decal has an unverified color or coverage override");
            }
            input.texture_color = little<std::uint32_t>(texture_color, 0);
            if (exposes_surface) {
                const auto normal = parameter_bytes(fields, "22ccfdaf636f55054a4fc3a10180ee51", 4);
                const auto texture_smoothness = parameter_bytes(fields, "dfc8bc84db218f424a4fc3a1018058e3", 4);
                const auto smoothness =
                    parameter_floats(parameter_bytes(fields, "690103ce2c517cc1c1b1a0140180a747", 4));
                const auto texture = parameter_bytes(fields, "58dbc688c87c8a653dd584cc0100196a", 32);
                if (normal.empty() || texture_smoothness.empty() || smoothness.empty() || texture.empty()) {
                    return unavailable_content(failure, "Frostbite mesh decal lacks the original t34 surface bindings");
                }
                input.surface = DecalSurfaceInputs{texture,
                    smoothness.front(),
                    little<std::uint32_t>(normal, 0) != 0,
                    little<std::uint32_t>(texture_smoothness, 0) != 0};
            }
            return true;
        }

        asset::MaterialData decal_material(
            std::uint64_t key, std::uint32_t image, DecalInputs inputs, std::optional<std::uint32_t> surface_image) {
            auto data = color_material(key,
                surface_image ? "Frostbite mesh decal surface" : "Frostbite mesh decal color",
                surface_image ? decal_surface_algorithm : decal_algorithm,
                surface_image
                    ? "The authored decal color, coverage, world normal and local smoothness respond to preview lighting. Native DBuffer blending with receiver attributes remains unresolved."
                    : "The authored decal color and coverage are composited on the preview scene. Native DBuffer surface response is unresolved.");
            data.texture_slots.push_back({33, image});
            auto &instance = *data.adaptation->candidates.front().instance;
            instance.params.emplace("tint", std::move(inputs.tint));
            instance.params.emplace("uv_offset", std::move(inputs.uv_offset));
            instance.params.emplace("uv_scale", std::move(inputs.uv_scale));
            instance.params.emplace("opacity", std::vector<float>{inputs.opacity});
            instance.params.emplace("texture_color", std::vector<std::uint32_t>{inputs.texture_color});
            instance.textures.emplace("coverage_mask", material::TextureRef{image});
            if (surface_image) {
                const auto &surface = *inputs.surface;
                data.texture_slots.push_back({34, *surface_image});
                instance.textures.emplace("decal_normal_smoothness", material::TextureRef{*surface_image});
                instance.params.emplace("normal_enabled", std::vector<std::uint32_t>{surface.use_normal});
                instance.params.emplace("texture_smoothness", std::vector{surface.texture_smoothness});
                instance.params.emplace("smoothness", std::vector{surface.smoothness});
                if (inputs.constant_coverage) {
                    instance.params.emplace("coverage_from_texture", std::vector<std::uint32_t>{0});
                }
            }
            return data;
        }

        /** @brief 织物表面原始 Set0 的贴图以及 PS 9a3d3501 的局部法线控制。 */
        struct WovenSurfaceInputs {
            std::array<View, 11> textures;
            std::array<std::uint32_t, 2> detail_layers;
            float detail_scale;
        };

        constexpr std::array<std::uint32_t, 11> woven_registers{1, 32, 35, 36, 37, 38, 39, 40, 41, 42, 43};
        constexpr std::size_t woven_detail = 4;

        std::optional<WovenSurfaceInputs> woven_surface_inputs(std::span<const DepotParameter> fields) {
            constexpr std::array<std::string_view, woven_registers.size()> headers{"796537827411d04c3dd584cc0100856c",
                "251469724d88f9f83dd584cc01007efa",
                "510b8b6bc3a98baa3dd584cc0100011d",
                "a1043f8e1b14ff4e3dd584cc0100622d",
                "ca47d109e43023633dd584cc0100623d",
                "49914710007d4fd43dd584cc01001337",
                "5540ed8da1de66023dd584cc010005b7",
                "3752ae14578cc7dc3dd584cc0100e81c",
                "713eebc01c6e1f073dd584cc0100b320",
                "91e58d2371f78eeb3dd584cc01006a37",
                "0c98233718c27eac3dd584cc0100b520"};
            WovenSurfaceInputs inputs{};
            for (std::size_t n = 0; n < headers.size(); ++n) {
                inputs.textures[n] = parameter_bytes(fields, headers[n], 32);
                if (inputs.textures[n].empty()) {
                    return {};
                }
            }
            const auto first = parameter_bytes(fields, "9dbee7c59371886732117934018065e6", 4);
            const auto second = parameter_bytes(fields, "0e897d08b0b3896732117934018065e6", 4);
            const auto scale = parameter_floats(parameter_bytes(fields, "26efb6152016c534c1b1a01401801a0f", 4));
            const auto noise_overlay = parameter_floats(parameter_bytes(fields, "7d28c40c65e26543c1b1a0140180438d", 4));
            const auto face_mode = parameter_bytes(fields, "590bfad819fb58aa54d0b8560180ab8c", 4);
            if (first.empty() || second.empty() || scale.empty() || scale.front() <= 0.0f || noise_overlay.empty() ||
                noise_overlay.front() != 0.0f || face_mode.empty() || little<std::uint32_t>(face_mode, 0) != 1) {
                return {};
            }
            inputs.detail_layers = {little<std::uint32_t>(first, 0), little<std::uint32_t>(second, 0)};
            inputs.detail_scale = scale.front();
            return inputs;
        }

        bool woven_surface_permutation(
            ContentRead &read, const asset::AssetRef &owner, std::uint64_t key, diagnostics::Failure &failure) {
            static constexpr NativeResource skinned_vertices[]{
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/80ddc529-e0fa-4858-49cc-1a62c2d8c342",
                    "95b27a2ba0fac8c33adf0dc4fbed18f0eda6e51e3976305afed371ffe6f84aee"},
            };
            static constexpr NativeResource first_cloth_vertices[]{
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/21c9c727-2178-8d10-cd21-9efd3ff76964",
                    "de51f333f842705b6ba518c48a6353a92cd12412ae7020240f1ad8c3be071060"},
            };
            static constexpr NativeResource second_cloth_vertices[]{
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/72e8d76a-94df-b209-443a-82976c7f6a90",
                    "dc512f2d421e0bed844d69f646333ef759f8c85b10cf0ea4bc45d5c7df76bafa"},
            };
            static constexpr NativeResource alternate_cloth_vertices[]{
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/1fbca53b-4dc9-b90f-f1bf-3509ca6b76bc",
                    "65c476fee6793c2902988d381d8c64c7f2cf2263442d85cd526b960b5b9aff6f"},
            };
            // 顶点排列共用 t5/t6 的 Half2 UV、t16 选择值和同一个像素绑定集。
            constexpr NativePermutation candidates[]{
                {0x5c66880b4a8b9bb9,
                    "b26594287cc9888bfe2bc89b07458f9869ce9f914831d4edae35617b64bb6234",
                    skinned_vertices},
                {0x3d3c9d02ba483f53,
                    "b1a462edaf1ed51fc8b003e73df450f8e2228fae074bb524bdaa2612e48ff69f",
                    first_cloth_vertices},
                {0x7fce9a6fa5775494,
                    "88ad3a7e327d096ddf471db96b9ad15b9c5a1fcafac3fe145b59feb1610b828c",
                    second_cloth_vertices},
                {0xec3f6c3eee064a7a,
                    "90b92c8a1ac61ddb2ab3cf207d2bfe1963594d1c47fe43e51bd4f5c5031b3085",
                    alternate_cloth_vertices},
            };
            constexpr NativeResource bindings[]{
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/7621536971244618068",
                    "fb466439d453fc522efe0e2626a526cd22b965835821dceded60d8bbd93933a2"},
                {"native:frostbite:res:6a5be5db",
                    "expressionshader/bindingsignature/7474415705776073301",
                    "b088fc79799ae3957908f2fa053348755d1294ad7fcd92fd37ddd1b967824386"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/959639009675332691",
                    "d5de802bc716e9c2d93f18c12bb336dcc37e8068edfe51bf5cc376535a79b9b0"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/48794438107141820",
                    "92e36306ec0ac2d09365508b834662a715adfda557efbe3aeb6372877e389c47"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/1073444803475536245",
                    "5b1162099ab58b99dc2277db2929c27071a5126ecb69a96636f606197a2c5096"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/9a3d3501-6354-be9b-49c5-430fba093181",
                    "34b9a2047593685c12ca14dfdd1104cb1b0af8fec38a1cff4893e7bafba45ac3"},
            };
            return verified_program(read, owner, key, 0x9aa440ed54361fc0, candidates, bindings, failure);
        }

        bool woven_surface_images(const asset::AppearanceData &appearance,
            std::span<const std::uint32_t, woven_registers.size()> images,
            const WovenSurfaceInputs &source,
            diagnostics::Failure &failure) {
            const auto &detail = appearance.images[images[woven_detail]].description;
            if (!detail.array_layers || std::ranges::any_of(source.detail_layers, [&](std::uint32_t layer) {
                return layer >= detail.array_layers;
            })) {
                return unavailable_content(failure, "Frostbite woven surface has unverified detail slices");
            }
            for (std::size_t n = 0; n < images.size(); ++n) {
                const auto &description = appearance.images[images[n]].description;
                const auto native_register = woven_registers[n];
                const auto dimension = n == woven_detail ? asset::ImageDimension::d2_array : asset::ImageDimension::d2;
                const auto srgb = native_register == 1 || native_register == 32 || native_register == 39 ||
                    native_register == 40 || native_register == 41 || native_register == 43;
                // 9a3d3501 的三个保留的原始贴图槽可使用线性 BC1。
                const bool retained_bc1 = description.dxgi_format == 71u &&
                    (native_register == 1 || native_register == 39 || native_register == 40);
                if (description.dimension != dimension ||
                    (description.dxgi_format != (srgb ? 99u : 98u) && !retained_bc1)) {
                    return unavailable_content(failure,
                        std::format("Frostbite woven surface t{} has unverified original view {}",
                            native_register,
                            description.dxgi_format));
                }
            }
            return true;
        }

        asset::MaterialData woven_surface_material(std::uint64_t key,
            const WovenSurfaceInputs &source,
            std::span<const std::uint32_t, woven_registers.size()> images) {
            auto data = color_material(key,
                "Frostbite vertex-selected woven surface",
                woven_surface_algorithm,
                "The authored color, normal, detail and local smoothness are evaluated per original vertex selector. "
                "Runtime overrides, weathering, native view-dependent occlusion, other techniques and sampler bias remain unresolved.");
            auto &instance = *data.adaptation->candidates.front().instance;
            instance.params.emplace(
                "detail_layers", std::vector<std::uint32_t>{source.detail_layers[0], source.detail_layers[1]});
            instance.params.emplace("detail_uv_scale", std::vector<float>{source.detail_scale});
            constexpr std::array<std::string_view, woven_registers.size()> names{
                "", "", "", "", "detail", "first_normal", "", "", "first_color", "second_normal", "second_color"};
            for (std::size_t n = 0; n < images.size(); ++n) {
                data.texture_slots.push_back({woven_registers[n], images[n]});
                if (!names[n].empty()) {
                    instance.textures.emplace(names[n], material::TextureRef{images[n]});
                }
            }
            return data;
        }

        /** @brief 保留已核验的缺流零值或三角面平面选择值。 */
        bool woven_surface_vertex_inputs(const MeshSectionSource &section,
            const asset::MeshData &mesh,
            material::VertexMaterialInputs &inputs,
            diagnostics::Failure &failure) {
            // 原始 t16 声明无物理流时绑定零初始化的类型化默认缓冲。
            if (section.software_material_selector_default) {
                inputs.colors = asset::Vec4{0.0f, 0.0f, 0.0f, 1.0f};
                return true;
            }
            const auto &selectors = section.vertex_material_selectors;
            if (!section.software_material_selector_bound || selectors.size() != mesh.positions.size() ||
                std::ranges::any_of(mesh.triangles, [&](const auto &triangle) {
                return selectors[triangle[0]] != selectors[triangle[1]] ||
                    selectors[triangle[0]] != selectors[triangle[2]];
            })) {
                return unavailable_content(
                    failure, "Frostbite woven surface requires its original flat material selector");
            }
            auto &colors = inputs.colors.emplace<std::vector<asset::Vec4>>();
            colors.reserve(selectors.size());
            for (const auto selector : selectors) {
                colors.push_back({static_cast<float>(std::min(selector, std::uint8_t{2})) * 0.5f, 0.f, 0.f, 1.f});
            }
            return true;
        }

        /** @brief 角色不透明技术在原始 Set0 中绑定的主法线、颜色、细节数组和区域选择器。 */
        struct CharacterNormalInputs {
            std::array<View, 4> textures;
            std::array<std::uint32_t, 8> layers;
            float detail_scale;
        };

        std::optional<CharacterNormalInputs> character_normal_inputs(std::span<const DepotParameter> fields) {
            const std::array textures{parameter_bytes(fields, "c4bc4a825e578ca63dd584cc010035ec", 32),
                parameter_bytes(fields, "026b03ba9bec30cd3dd584cc0100bb54", 32),
                parameter_bytes(fields, "09809dafdefa4b5e3dd584cc0100eb57", 32),
                parameter_bytes(fields, "65d0cd4f419359f23dd584cc0100dbe9", 32)};
            const auto scale = parameter_floats(parameter_bytes(fields, "26efb6152016c534c1b1a01401801a0f", 4));
            if (scale.empty() || std::ranges::any_of(textures, &View::empty)) {
                return {};
            }
            constexpr std::string_view headers[]{"ff767d6f26913dd63211793401809d29",
                "9da7c226eeb33cd63211793401809d29",
                "fc23ef1709fd3fd63211793401809d29",
                "0b05e66aefdf3ed63211793401809d29",
                "dce696e7412239d63211793401809d29",
                "d1cd1956411a38d63211793401809d29",
                "4c6d3807ce2b3bd63211793401809d29",
                "79f27c20a5ce3ad63211793401809d29"};
            CharacterNormalInputs result{textures, {}, scale.front()};
            for (std::size_t n = 0; n < result.layers.size(); ++n) {
                const auto value = parameter_bytes(fields, headers[n], 4);
                if (value.empty()) {
                    return {};
                }
                result.layers[n] = little<std::uint32_t>(value, 0);
            }
            return result;
        }

        /** @brief 按技术终端限定 t39 至 t42 的用法和原 UV 读入，编译键可来自同程序的任意来源实例。 */
        bool character_normal_permutations(
            ContentRead &read, const asset::AssetRef &owner, std::uint64_t key, diagnostics::Failure &failure) {
            static constexpr NativeResource first[]{
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/9828746728878813082",
                    "ca842b6c4d25308a30d07016bed8eac70a3e56cc184f2781030b77fe23c7af78"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/740b352a-1ae7-27db-22df-63f43c3ae633",
                    "b0cd918952a1009625501505aab4462b260a52f5b58829eaed7dac5e7fee03d4"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/ed8db06f-e41b-b9c0-b72a-def078501cd7",
                    "138de870f8fa27ad35a4bd5cbbca9f2d02a308e0fbfef1f3650fc30e5970d4ef"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/8136471663315296244",
                    "17ca544ced1e1809ac2bc1bba98cde1015e3f9333d614e161ba44eae08b192fa"}};
            static constexpr NativeResource second[]{
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/16652170561238696341",
                    "e75ad15a2eb834935f65dc89b27fe6c8236c0d72902c2c9894f274ed54528c86"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/e618485d-fa12-f127-175c-a2204e4381a7",
                    "257d24b4caafa1f513a60dc1217d8eee3a2337d8a4bb46d2c8ae8725bf7f6770"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/3237984214865954492",
                    "08ea1dc7457c290dcc5b573389442dbb3ddcd54a05730a43c50bf3610e6d451f"}};
            static constexpr NativeResource alternate[]{second[0],
                second[1],
                second[2],
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/a9cbd0fb-7f98-8082-86c6-3cb7e416eb21",
                    "3c051e36d60ae6f039907f50a2722484ca1e3bea6ab5605e1c7a903a55f8d529"}};
            static constexpr NativeResource foreground[]{second[0],
                second[1],
                second[2],
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/f65c43b0-52dd-c0d9-15e2-ebfd5129e2c6",
                    "e77618a8633947690698cac403db170d082680bef85e1ab84384354ca7fdd045"}};
            constexpr NativePermutation terminals[]{
                {0xc235029f37fed7a6, "b3bd23a7ea9b2655b58e4962a6b991d532cbeb4baf65eca1c43d8e99170ceb07", first},
                {0x0ab7901b66008bb8, "0fcb673fed6d3b695adee1d0f3527ce620537cee269bc16ff3b13e7030843feb", alternate},
                {0x93ecca0f3f909748, "3380a9c72b9c2f82f4b115a30ee43bdc09be45f880472c22668b81306990e1e1", foreground},
            };
            constexpr NativeResource inputs[]{{"native:frostbite:res:6a5be5db",
                                                  "expressionshader/bindingsignature/7474415705776073301",
                                                  "b088fc79799ae3957908f2fa053348755d1294ad7fcd92fd37ddd1b967824386"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/6618147062169185031",
                    "1fc7c3e7ad307fcaae897b54f31bd81731d2e3cd4a3678b860630ba659accfcb"}};
            return verified_program(read, owner, key, 0x9aa440ed54361fc0, terminals, inputs, failure);
        }

        asset::MaterialData character_normal_material(
            std::uint64_t key, const CharacterNormalInputs &source, std::span<const std::uint32_t, 4> images) {
            auto data = color_material(key,
                "Frostbite character layered normals",
                character_normals_algorithm,
                "The original base color, layered normals, texture smoothness and occlusion contribute under preview lights. "
                "Native overlays, wetness, view-dependent occlusion, full material response and sampler bias remain unresolved.");
            auto &instance = *data.adaptation->candidates.front().instance;
            instance.params.emplace(
                "detail_layers_low", std::vector<std::uint32_t>{source.layers.begin(), source.layers.begin() + 4});
            instance.params.emplace(
                "detail_layers_high", std::vector<std::uint32_t>{source.layers.begin() + 4, source.layers.end()});
            instance.params.emplace("detail_uv_scale", std::vector<float>{source.detail_scale});
            instance.params.emplace("texture_surface_scalars", std::vector<std::uint32_t>{1});
            constexpr std::string_view names[]{"normal", "color", "detail", "regions"};
            for (std::uint32_t n = 0; n < images.size(); ++n) {
                data.texture_slots.push_back({39 + n, images[n]});
                instance.textures.emplace(names[n], material::TextureRef{images[n]});
            }
            data.base_color = images[1];
            return data;
        }

        /** @brief 读取原始 Set0 的 t45/t46/t47 和选择 PS TEXCOORD6.xy/zw 的作者参数。 */
        struct PrimarySurfaceInputs {
            std::array<View, 4> textures;
            std::uint32_t secondary_uv;
            float decal_smoothness = 0;
        };

        std::array<View, 3> primary_surface_textures(std::span<const DepotParameter> fields) {
            return {parameter_bytes(fields, "9146e7b0191f3c9a3dd584cc0100a2b1", 32),
                parameter_bytes(fields, "26ad3f636d4557a73dd584cc010035ec", 32),
                parameter_bytes(fields, "026b03ba9bec30cd3dd584cc0100bb54", 32)};
        }

        std::optional<PrimarySurfaceInputs> vehicle_primary_inputs(
            std::span<const DepotParameter> fields, const std::array<View, 3> &textures, bool source_geometry) {
            const auto route = parameter_bytes(fields, "249f4ea49a4900634a4fc3a10180f93f", 4);
            if (route.empty() || little<std::uint32_t>(route, 0) > 1) {
                return {};
            }
            PrimarySurfaceInputs result{{textures[0], textures[1], textures[2], {}}, little<std::uint32_t>(route, 0)};
            if (source_geometry) {
                const auto enabled = parameter_bytes(fields, "c6a37fd4c84954ce4a4fc3a101807c69", 4);
                if (enabled.empty() || little<std::uint32_t>(enabled, 0) > 1) {
                    return {};
                }
                if (little<std::uint32_t>(enabled, 0)) {
                    const auto smoothness =
                        parameter_floats(parameter_bytes(fields, "82046112f8ee6ddfc1b1a01401804c3b", 4));
                    result.textures.back() = parameter_bytes(fields, "d11c30457b31496a3dd584cc01008317", 32);
                    if (smoothness.empty() || result.textures.back().empty()) {
                        return {};
                    }
                    result.decal_smoothness = smoothness.front();
                }
            }
            return result;
        }

        /** @brief 验证 t45.A、t46.RG、t47.RGBA 的来源，以及产生 Half2 UV 和切线基的原始置换。 */
        bool vehicle_primary_permutation(
            ContentRead &read, const asset::AssetRef &owner, std::uint64_t key, diagnostics::Failure &failure) {
            static constexpr NativeResource regular_stages[]{
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/2405540077186526735",
                    "e25d911dd5945206947473d81eb0302f2a0ca16ebf174b06b6887ed613e3092a"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/5098580088512687007",
                    "ba88f88f1e9047e033d93de457bcb92efbc599f9c907992dc483e02a717174dd"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/2fce36fe-691a-5944-fe83-dab61950ae04",
                    "3ccdc8c33d14eb1aecf79f26cab24e5dfdbc84cd22fe4b3993922aa23b874b15"},
            };
            static constexpr NativeResource skinned_vertex[]{
                regular_stages[0],
                regular_stages[1],
                regular_stages[2],
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/deb74ac7-3e5f-e1dd-74c1-8bedd96531d5",
                    "edeb21d56f0c63e387316aca8c1c25bd6feec91439fcc53be0a651d895af6a35"},
            };
            static constexpr NativeResource rigid_vertex[]{
                regular_stages[0],
                regular_stages[1],
                regular_stages[2],
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/5b18604e-8a99-4fd7-dbe3-fd61d86d0df4",
                    "2b14e3a8485dab94e48947444b51787d32b8fcea76d9d743c31099f9514bf456"},
            };
            // bc1b9aa0 的 35 处 t0 调用只迁移实例字段偏移。材质图、采样和输出算法与 2fce36fe 一致。
            static constexpr NativeResource supplemental_stages[]{
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/8979474675136601174",
                    "458f66dd7cfd893b1f018b1686c00f3e7ab41a427de3497fc976f770aa4f156b"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/c85d53d9-e7df-9ac2-3412-0c72665ffbe0",
                    "dd425dc08d27befabff9680473d1f00a4b95e00fef5096c595dcea2596725271"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/bc1b9aa0-0460-2eca-6c9b-789087ef9504",
                    "9b34497551d2d6454db6a574eb8e0c4aa911ebfb0415354aba03b624fdf382ef"},
            };
            static constexpr NativeResource turret_binding[]{
                supplemental_stages[0],
                supplemental_stages[1],
                supplemental_stages[2],
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/5675107644441626058",
                    "6c12da1f7044ede8ab1c6f8b85cc6469018a75a14896cef39f0b922e63310452"},
            };
            static constexpr NativeResource body_binding[]{
                supplemental_stages[0],
                supplemental_stages[1],
                supplemental_stages[2],
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/6054142687928916427",
                    "90b7a7ba932f1c0218dc3edad908d05559486f1b16182fe8bb4f4d8fda1e4694"},
            };
            static constexpr NativeResource wire_binding[]{
                supplemental_stages[0],
                supplemental_stages[1],
                supplemental_stages[2],
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/8744353415133222239",
                    "790868f06f59390805ad3d1ac60fdd33c49d6f4999df48c3ce5adbe78c55af2a"},
            };
            constexpr NativePermutation variants[]{
                {0x68d47aa9dca660df,
                    "840dccd9a8a270fb5eac27c7988b5ddba3bbf56a0e20535d242c631d760d180f",
                    skinned_vertex},
                {0xd11797fe67fa4906, "17db36d50ee95c128f29faa88fbe5a65710f87ce7af1387d18e05f6a592d2980", rigid_vertex},
                {0xb47ccc063c4e9643,
                    "44e2572b94a24cd373d8d902ddefa503a636d0bbe1a0d1975b47b3cadf443527",
                    turret_binding},
                {0xb5ada5a04db02542, "fd81c4ff649318d30aeca38ed6c9a3983017e4caf83242b2c1e66246f6ce7d1f", body_binding},
                {0xa62f41eaf29ffb72, "a678a0b2fa7362ab1c7cf9853f5f2bd58db2dbec5c26c7fce5d46d8f3ffc4cbc", wire_binding},
            };
            constexpr NativeResource sources[]{
                {"native:frostbite:res:6a5be5db",
                    "expressionshader/bindingsignature/7474415705776073301",
                    "b088fc79799ae3957908f2fa053348755d1294ad7fcd92fd37ddd1b967824386"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/7990443446741530549",
                    "c55d6c16af7b524b20b7a59c8064e63148837be31dbbd342739b732f83ec8db7"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/4277924972285240755",
                    "cdc31b2d34575ea3a1553d0a73452f41375029cff901a1400b4fa337c580568f"},
            };
            return verified_program(read, owner, key, 0x9aa440ed54361fc0, variants, sources, failure);
        }

        /** @brief 按原始可见不透明排列核对武器的三张主表面资源、软件顶点和绑定表。 */
        bool weapon_primary_permutation(ContentRead &read,
            const asset::AssetRef &owner,
            std::uint64_t key,
            std::uint32_t &first_slot,
            diagnostics::Failure &failure) {
            constexpr NativeResource direct_standard_stages[]{
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/7639651311696075020",
                    "d16029caf31e3c0e7bd6d73d609bba95f9b730f2e5c8a3c823911dfa4a71665f"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/cac4786d-218b-73ad-47bc-a4ca63c46329",
                    "361d9f1810ae0d47ec7861caefd8e15d1ddbca31c7c4cf79116a58deb9aa2c58"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/ed5ed197-d73c-fe51-23eb-dbdf0075c458",
                    "56f5193adc48d893037495b6624a3731f6e26f66e17c7f60f258c8323db09791"},
            };
            constexpr NativeResource direct_alternate_stages[]{
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/15051231607923344285",
                    "034e4f94f02dddc9c0b471edb3a10e537d1f2af047cc5719bc5d7f9145dd33c0"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/3cc56fb2-0b9e-9d1d-c0c3-772a656a3039",
                    "d1ff3988c395d06d1a3103f237023c1a9bc65b6bb6d240469577de3588b9f7ed"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/a9a6b411-01e1-51ff-703b-f80de5383c44",
                    "f6508063c290cfa3b84a916611d61a06e2458e23bcebfe12d848b697eddc9fe6"},
            };
            static constexpr NativeResource direct_binding_1[]{
                direct_standard_stages[0],
                direct_standard_stages[1],
                direct_standard_stages[2],
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/9946718993022533599",
                    "febdf79d13ec08ac23cd6594a8b50c2d1354844e72b0d28632f5b764cfc68ba2"},
            };
            static constexpr NativeResource direct_binding_2[]{
                direct_standard_stages[0],
                direct_standard_stages[1],
                direct_standard_stages[2],
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/2282716728950800174",
                    "71a887510e10090b2a0ef5f31c7dceb3c7e2480b1f815eba129d6da60a519f5c"},
            };
            static constexpr NativeResource direct_binding_3[]{
                direct_alternate_stages[0],
                direct_alternate_stages[1],
                direct_alternate_stages[2],
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/8766268776174835189",
                    "9188e1fa3097f30a40299f2caf532eef06ab7d0695aa42019eac04f1e00b3455"},
            };
            constexpr NativePermutation direct_variants[]{
                {0xc5c8967e9a6fb0ff,
                    "3cf7ac5138f399cab051c98c204d1ae71e2a93ca3709e2f2f10a2e10a0cee826",
                    direct_binding_1},
                {0xc962e3f7dcbdb79f,
                    "5722656a98cb4d3c80fb3c8feb5265d23ae3e62f0b71e8c75a3fa41e2cc58462",
                    direct_binding_2},
                {0xda4a569dd659fa65,
                    "617b71e6595d5619962d2b0c852285d7b57a39f95a7448fc8c1bf678d410090d",
                    direct_binding_3},
            };
            constexpr NativeResource direct_inputs[]{
                {"native:frostbite:res:6a5be5db",
                    "expressionshader/bindingsignature/7474415705776073301",
                    "b088fc79799ae3957908f2fa053348755d1294ad7fcd92fd37ddd1b967824386"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/11220965160946158242",
                    "773857ce27eb7b638e2bd102069dc49e818f619137d204829cb310f7c844b6b2"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/7110672270775237288",
                    "f4f970626690363a44b071fec928c3ad36cae777ecb81c043e5270e0f931b96e"},
            };
            diagnostics::Failure direct_issue;
            if (verified_program(read, owner, key, 0x9aa440ed54361fc0, direct_variants, direct_inputs, direct_issue)) {
                first_slot = 40;
                return true;
            }
            if (direct_issue.code != "unsupported_content") {
                failure = std::move(direct_issue);
                return false;
            }
            constexpr NativeResource patterned_standard_stages[]{
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/7639651311696075020",
                    "d16029caf31e3c0e7bd6d73d609bba95f9b730f2e5c8a3c823911dfa4a71665f"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/78f7fa77-454b-4049-2416-2f57bf09330b",
                    "20685fe252a4517f8339d63735dc7a60eafb3182f66174d21addcaa787616f4b"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/1c368fc7-fc8c-f9cc-c604-66e7f06e1330",
                    "3405057c258844b8506fc8141af47f4540f84e981e0d97fc241e586018c2bd5e"},
            };
            constexpr NativeResource patterned_alternate_stages[]{
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/15051231607923344285",
                    "034e4f94f02dddc9c0b471edb3a10e537d1f2af047cc5719bc5d7f9145dd33c0"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/25b3f2a3-37df-98b4-1e4f-bd06837f687c",
                    "77d5f328c4f4dea4ae3c1f4bc21f6edd22fbe861224aac60215cd20f6a4e9e74"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/4f0a6e5d-60ac-e58f-6a05-6d28a09f72e6",
                    "e373c81a94c836816befe20b31a729a8d43229d277f7a18e4f15383b13d15cb7"},
            };
            static constexpr NativeResource patterned_binding_1[]{
                patterned_standard_stages[0],
                patterned_standard_stages[1],
                patterned_standard_stages[2],
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/12684738618886192443",
                    "36b5f77260e76f37ccab41bb98c6ac33a7c261524d00878e9967d7c114dfb62f"},
            };
            static constexpr NativeResource patterned_binding_2[]{
                patterned_alternate_stages[0],
                patterned_alternate_stages[1],
                patterned_alternate_stages[2],
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/14851095287547623996",
                    "a000b5b1fcb26f1924e8da97b5f3179dca6e82bc87d9df0cca9f8ccbefbfe51d"},
            };
            constexpr NativePermutation patterned_variants[]{
                {0x1aca71d605599042,
                    "c6f7cdda835051cfd5f81ee43f1a243604f1b71c652869ef58f48eb77bc67b62",
                    patterned_binding_1},
                {0x2cc7f9f1c68aafd4,
                    "e12f6e040237a89844e637b57db5d2789de21e5593187abef52711424f987de1",
                    patterned_binding_2},
            };
            constexpr NativeResource patterned_inputs[]{
                {"native:frostbite:res:6a5be5db",
                    "expressionshader/bindingsignature/7474415705776073301",
                    "b088fc79799ae3957908f2fa053348755d1294ad7fcd92fd37ddd1b967824386"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/14321169168606325648",
                    "6b3188a5998f990418ddf8e4134dbb17061cc4aaa88864f7597d135ab21fe4a5"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/4091288591114530455",
                    "487924ced390d7cf983299e31f386f1f3d26b4ea47127c2914f8f822b6085f28"},
            };
            if (!verified_program(
                    read, owner, key, 0x9aa440ed54361fc0, patterned_variants, patterned_inputs, failure)) {
                return false;
            }
            first_slot = 41;
            return true;
        }

        /** @brief 核对原始弹药不透明程序及其 t32 至 t34 的作者绑定。 */
        bool cartridge_permutation(
            ContentRead &read, const asset::AssetRef &owner, std::uint64_t key, diagnostics::Failure &failure) {
            // 两对原始程序只改变帧矩阵及实例基索引的 cb0 读取槽，表面计算一致。
            static constexpr NativeResource standard_stages[]{
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/13012519311747511290",
                    "842b6b45b8bc8898646cf93959e70cd52e7df2e96e54b423c0d4f25975c59fc2"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/873635316803841787",
                    "7ad35c8a0b46540fcb5d21d3f72d8b030b13022b774a31629d2e14eed75b1471"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/37cfa39f-e17a-2700-6c94-f1ca36547811",
                    "aeff59a50ea71cb748dddac399eaa40f46b027a3b9611d9c94944ab8fc4a5188"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/adea5a19-e808-c971-64b3-8e4c43856030",
                    "a84963920ba5b3a4c6bff672e4d630e3fe25e71060a8c87ceb7125f0cda2fa92"},
            };
            static constexpr NativeResource alternate_stages[]{
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/14878348449761619427",
                    "752e6628ab22338fef6deaa7c71878adab06b71e9805d1cb3d3fdea3500648b6"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/8285215613031111052",
                    "76856bbbf14cf258bdc870d1596bb866cf1653faf1e37e59788f72177284065a"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/f3c0185e-c287-ffee-a11e-eda83a394090",
                    "7795820c9dcbd2231139218968d847f3dae58c1a9b71147ee5be84b32a5e7562"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/85d021f8-782e-b040-2db1-a2a8b2627f60",
                    "324cc05953be58e838caa4d04ce6d4ec846ab0ac4f3c2c1b5aa53b227dde9562"},
            };
            constexpr NativePermutation variants[]{
                {0x219ddda50437219e,
                    "e4468b6425d340ef375115e86fcec324edb570e8485d62390781572773bfce22",
                    standard_stages},
                {0x513f14ff30a7e803,
                    "afac628fdd22c7e431caed3bc04d10af9df513477c8342da7d1224f10e383bf6",
                    alternate_stages},
            };
            constexpr NativeResource inputs[]{
                {"native:frostbite:res:6a5be5db",
                    "expressionshader/bindingsignature/7474415705776073301",
                    "b088fc79799ae3957908f2fa053348755d1294ad7fcd92fd37ddd1b967824386"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/6081064104794025378",
                    "75d1410d3ca58a8ffa7c114949d7fc77d5a26bbbf78f8fc1811806f113033e89"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/958498962875644209",
                    "7a03d73b19f043df6a2ce11c6ffdeece9bb88c0dd9870625bf82855b6def1adb"},
            };
            return verified_program(read, owner, key, 0x9aa440ed54361fc0, variants, inputs, failure);
        }

        asset::MaterialData primary_surface_material(std::uint64_t key,
            const PrimarySurfaceInputs &source,
            std::span<const std::uint32_t> images,
            const std::array<std::uint32_t, 4> &slots,
            bool use_posed_basis) {
            const bool cartridge = source.textures[0].empty();
            const bool vehicle = slots[0] == 45;
            auto data = color_material(key,
                vehicle         ? "Frostbite vehicle primary surface"
                    : cartridge ? "Frostbite cartridge surface"
                                : "Frostbite weapon primary surface",
                primary_surface_algorithm,
                cartridge
                    ? "The authored opaque branch uses its original color and normal, with geometry-filtered roughness in raster preview. Ray preview retains texture smoothness. Additional response and specular occlusion remain unresolved."
                    : !vehicle
                    ? "The original primary color, tangent-space normals, smoothness and occlusion are viewable. Native camouflage layers, wear, rain and additional lighting response remain unresolved."
                    : images.size() == 4
                    ? "The original primary color, normal, smoothness, occlusion and authored UV2 decal are viewable. Native wear, dust, rain, additional response and lighting remain unresolved."
                    : "The original primary color, normal, smoothness and occlusion are viewable. Native wear, dust, rain, additional response and lighting remain unresolved. Model decals require their original vertex inputs.");
            auto &instance = *data.adaptation->candidates.front().instance;
            instance.params.emplace("secondary_uv", std::vector{source.secondary_uv});
            if (use_posed_basis) {
                instance.params.emplace("use_posed_basis", std::vector<std::uint32_t>{1});
            }
            constexpr std::string_view names[]{"occlusion", "normal", "color_smoothness", "decal"};
            const auto first = cartridge ? 1u : 0u;
            if (cartridge) {
                instance.params.emplace("use_texture_occlusion", std::vector<std::uint32_t>{0});
                instance.params.emplace("geometry_roughness_aa", std::vector<std::uint32_t>{1});
            }
            for (std::uint32_t n = 0; n < images.size(); ++n) {
                data.texture_slots.push_back({slots[first + n], images[n]});
                instance.textures.emplace(names[first + n], material::TextureRef{images[n]});
            }
            if (images.size() == 4) {
                instance.params.emplace("decal_enabled", std::vector<std::uint32_t>{1});
                instance.params.emplace("decal_smoothness", std::vector{source.decal_smoothness});
            }
            data.base_color = images[2 - first];
            return data;
        }

        /** @brief 读取 PS09290730 的原始局部表面，并核对关闭的作者覆层。 */
        std::optional<std::array<View, 3>> plaster_reference_inputs(std::span<const DepotParameter> fields) {
            constexpr std::pair<std::string_view, std::uint32_t> controls[]{
                {"406ff3bc9313ed234a4fc3a10180e151", 0}, // b972，投影天气。
                {"2db90c04951494dd4a4fc3a101800519", 0}, // b1056，附加屏幕方向衰减。
                {"9b4373531ff8351f4a4fc3a101809421", 0}, // b1060，基底法线的作者染色权重。
                {"8b76e92fc3e201c1321179340180de60", 0}, // b1088，使用 t35.R。
                {"c58756868bcf95ea4a4fc3a10180aa2d", 1}, // b1092，原第二层遮罩路径。
                {"3e4d45c2cbc7adf84a4fc3a101803e8b", 0}, // b1124，附加表面遮罩。
                {"6e6027dae19bababc1b1a0140180b320", 0}, // b1132，常量金属度。
                {"7f8b3e00079bc9ad3211793401808767", 2}, // b1136，取常量金属度。
                {"6c4ef04a0ee203a54a4fc3a101808d41", 0}, // b1140，额外染色。
                {"c19d6930b22ab99b4a4fc3a10180d673", 0}, // b1144，取 b976 的作者染色。
            };
            for (const auto &[header, word] : controls) {
                const auto field = parameter_bytes(fields, header, 4);
                if (field.empty() || little<std::uint32_t>(field, 0) != word) {
                    return {};
                }
            }
            constexpr std::string_view regional_flags[]{"de9df1f4f8afa0714a4fc3a108802faf",
                "292f6fe55fefa5554a4fc3a10880976f",
                "cbc367dcdaddb7e44a4fc3a1088014be"};
            for (const auto header : regional_flags) {
                const auto field = parameter_bytes(fields, header, 116);
                if (field.empty() || std::ranges::any_of(field, [](std::uint8_t byte) {
                        return byte != 0;
                    })) {
                    return {};
                }
            }
            const auto tint = parameter_floats(parameter_bytes(fields, "0dddf51df5687210f11af82501806a68", 12));
            if (tint != std::vector{0.5f, 0.5f, 0.5f}) {
                return {};
            }
            const std::array inputs{parameter_bytes(fields, "713eaf1a645c18bd3dd584cc01009e95", 32),
                parameter_bytes(fields, "9ac1d6e03e85e2a93dd584cc010035ec", 32),
                parameter_bytes(fields, "026b03ba9bec30cd3dd584cc0100bb54", 32)};
            if (std::ranges::any_of(inputs, &View::empty)) {
                return {};
            }
            return inputs;
        }

        /** @brief 核对灰泥表面原始的 GBuffer 终端、软件顶点布局和三个绑定集。 */
        bool plaster_reference_permutation(
            ContentRead &read, const asset::AssetRef &owner, std::uint64_t key, diagnostics::Failure &failure) {
            constexpr NativePermutation terminal[]{
                {0x694114f8be39943f, "0ffc04afcfd44302aff0fc562d574e7f547584ab27b2b2da350167762670d8fe"}};
            constexpr NativeResource sources[]{
                {"native:frostbite:res:250047b2",
                    "expressionshader/permutationshareddata/7894563703332053332",
                    "aef92eef1b674a703e3982479d12df451d175bb1c59e45ca2ab6429bdc5670bc"},
                {"native:frostbite:res:6a5be5db",
                    "expressionshader/bindingsignature/7474415705776073301",
                    "b088fc79799ae3957908f2fa053348755d1294ad7fcd92fd37ddd1b967824386"},
                {"native:frostbite:res:7d98f632",
                    "expressionshader/inputlayout/10790490811521236243",
                    "fdee64a49b6ed219de5a6b6603932b4a3456ec272e5e65ef494801cf10008da0"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/9064291127212679874",
                    "fd51eb9fe8f4fb597e97e1106e17fdb62a121ad55e4d7cf8e2ac60319dca0114"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/4506868922802730573",
                    "d130e8b4eec6bb3b8b2c6bcd461fd3781742712b9e64d9a9f88d0ee7dbbb3dba"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/17191068649800743405",
                    "d8fe15650b307ceadc2308dc0f9a752ac96edb2a58492c2cf07e6f05b02b65d5"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/4142bac5-705a-e5d1-b6e6-821756fdb889",
                    "7b5484d6b73474c3a9bcafd4c74edd8afade328fdaabd162c9992c598cfd3a74"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/09290730-95db-ff72-98e2-441e5928b16a",
                    "c20dfb5cf0c4fc9d081355f10075d6ffb04398f93157715c27261995e37de3b7"},
            };
            return verified_program(read, owner, key, 0x9aa440ed54361fc0, terminal, sources, failure);
        }

        std::optional<std::array<View, 2>> fabric_inputs(std::span<const DepotParameter> fields) {
            // 原始 BindingSet0 将完整头绑定到 space0/t41 和 t43，像素程序按顶点整数选其一。
            const std::array textures{parameter_bytes(fields, "713eebc01c6e1f073dd584cc0100b320", 32),
                parameter_bytes(fields, "0c98233718c27eac3dd584cc0100b520", 32)};
            if (textures[0].empty() || textures[1].empty()) {
                return {};
            }
            return textures;
        }

        bool fabric_permutation(
            ContentRead &read, const asset::AssetRef &owner, std::uint64_t key, diagnostics::Failure &failure) {
            static constexpr NativeResource vertex_default[]{
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/21c9c727-2178-8d10-cd21-9efd3ff76964",
                    "de51f333f842705b6ba518c48a6353a92cd12412ae7020240f1ad8c3be071060"},
            };
            static constexpr NativeResource vertex_foreground[]{
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/1fbca53b-4dc9-b90f-f1bf-3509ca6b76bc",
                    "65c476fee6793c2902988d381d8c64c7f2cf2263442d85cd526b960b5b9aff6f"},
            };
            static constexpr NativeResource vertex_variant[]{
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/72e8d76a-94df-b209-443a-82976c7f6a90",
                    "dc512f2d421e0bed844d69f646333ef759f8c85b10cf0ea4bc45d5c7df76bafa"},
            };
            constexpr NativePermutation variants[]{
                {0x3d3c9d02ba483f53,
                    "b1a462edaf1ed51fc8b003e73df450f8e2228fae074bb524bdaa2612e48ff69f",
                    vertex_default},
                {0xec3f6c3eee064a7a,
                    "90b92c8a1ac61ddb2ab3cf207d2bfe1963594d1c47fe43e51bd4f5c5031b3085",
                    vertex_foreground},
                {0x7fce9a6fa5775494,
                    "88ad3a7e327d096ddf471db96b9ad15b9c5a1fcafac3fe145b59feb1610b828c",
                    vertex_variant}};
            constexpr NativeResource sources[]{{"native:frostbite:res:250047b2",
                                                   "expressionshader/permutationshareddata/7621536971244618068",
                                                   "fb466439d453fc522efe0e2626a526cd22b965835821dceded60d8bbd93933a2"},
                {"native:frostbite:res:a19b025d",
                    "expressionshader/bindingset/959639009675332691",
                    "d5de802bc716e9c2d93f18c12bb336dcc37e8068edfe51bf5cc376535a79b9b0"},
                {"native:frostbite:res:6a5be5db",
                    "expressionshader/bindingsignature/7474415705776073301",
                    "b088fc79799ae3957908f2fa053348755d1294ad7fcd92fd37ddd1b967824386"},
                {"native:frostbite:res:0e2b02f7",
                    "shaders/bytecode/9a3d3501-6354-be9b-49c5-430fba093181",
                    "34b9a2047593685c12ca14dfdd1104cb1b0af8fec38a1cff4893e7bafba45ac3"}};
            return verified_program(read, owner, key, 0x9aa440ed54361fc0, variants, sources, failure);
        }
    }

    bool material_depot(const asset::AssetRef &ref) {
        return ref.type_id == depot_type;
    }

    bool read_material(ContentRead &read,
        const asset::AssetRef &ref,
        const asset::MaterialReadOptions &options,
        asset::SourceMaterial &output,
        diagnostics::Failure &failure) {
        if (options.program_source &&
            (!options.preview_instance || options.native_fields || !options.entry_ordinal ||
                options.program_source->type_id != shader_state_type ||
                options.program_source->catalog_id != ref.catalog_id ||
                options.program_source->identity != ref.identity)) {
            failure = {"invalid_preview",
                "Frostbite requires an explicit Depot entry and a ShaderState from the same catalog"};
            return false;
        }
        Body depot;
        DepotView view;
        if (!read.root(ref, depot, failure) || !view.parse(depot.bytes, depot.location.metadata, failure)) {
            return false;
        }
        View ids;
        DepotEntry entry;
        asset::SourceMaterial result;
        result.asset = ref;
        const auto &shader_scope = options.program_source ? *options.program_source : depot.ref;
        if (options.entry_ordinal) {
            std::vector<DepotParameter> fields;
            if (!view.entry(*options.entry_ordinal, entry, failure) ||
                !depot_parameters(entry.parameters, fields, failure)) {
                return false;
            }
            if (options.program_source) {
                BundleMaterials programs(read, options.image_options, shader_scope);
                asset::MaterialData prepared;
                if (!programs.standalone(depot.ref, entry.key, fields, result.appearance, prepared, failure)) {
                    return false;
                }
                if (!prepared.adaptation) {
                    return unavailable_content(
                        failure, "Frostbite Depot entry has no supported program for standalone preview geometry");
                }
                result.appearance.materials.push_back(std::move(prepared));
            } else if (inactive_light_input(fields)) {
                if (!inactive_light_permutations(read, shader_scope, entry.key, failure)) {
                    return false;
                }
                result.appearance.materials.push_back(
                    color_material(entry.key, "Frostbite disabled light blocker", inactive_surface_algorithm, {}));
            } else if (inactive_vehicle_transparency_input(entry.key, fields)) {
                if (!vehicle_palette_transparency_permutations(read, shader_scope, entry.key, failure)) {
                    return false;
                }
                result.appearance.materials.push_back(inactive_vehicle_transparency(entry.key));
            } else if (auto pigment = vehicle_pigment(fields); pigment && pigment->texture.empty()) {
                if (!pigment_permutation(read, shader_scope, entry.key, failure)) {
                    return false;
                }
                result.appearance.materials.push_back(pigment_material(entry.key, std::move(pigment->color)));
            } else if (auto cable = cable_pigment(fields); !cable.empty()) {
                if (!cable_permutation(read, shader_scope, entry.key, failure)) {
                    return false;
                }
                result.appearance.materials.push_back(cable_material(entry.key, std::move(cable)));
            } else {
                BundleMaterials programs(read, options.image_options, shader_scope);
                asset::MaterialData prepared;
                if (!programs.character_normals(depot.ref, entry.key, fields, result.appearance, prepared, failure)) {
                    return false;
                }
                if (prepared.adaptation) {
                    result.appearance.materials.push_back(std::move(prepared));
                } else if (!base_color_ids(fields, ids, failure)) {
                    return false;
                }
            }
        } else if (!compiled_base_color(depot, view, entry, ids, failure, read.stop())) {
            return false;
        }
        if (!ids.empty()) {
            Body texture;
            asset::MaterialImage base_color;
            if (!texture_source(read, depot.ref, ids, texture, failure) ||
                !texture_image(read, texture, options.image_options, base_color.description, failure)) {
                return false;
            }
            base_color.source_asset_id = texture.ref.asset_id;
            result.appearance.materials.push_back(base_color_material(entry.key, 0));
            result.appearance.images.push_back(std::move(base_color));
        }
        const auto &candidate = result.appearance.materials.front().adaptation->candidates.front();
        result.inspection_json = std::format(
            R"({{"compiled_key":"{}","descriptor_offset":{},"parameter_count":{},"parameter_bytes":{},"preview_algorithm":"{}"}})",
            resource_key(entry.key),
            entry.descriptor_offset,
            little<std::uint32_t>(entry.parameters, 0),
            entry.parameters.size(),
            candidate.instance->algorithm);
        if (!read.seal(ref, result, failure)) {
            return false;
        }
        output = std::move(result);
        return true;
    }

    bool BundleMaterials::bundle(const asset::AssetRef &ref, Bundle *&output, diagnostics::Failure &failure) {
        const auto scope = std::pair{ref.source_path, ref.object_key};
        auto found = bundles.find(scope);
        if (found == bundles.end()) {
            std::vector<catalog::CatalogEntry> members;
            if (!content.bundle_members(ref, depot_type, members, failure)) {
                return false;
            }
            Bundle result;
            result.bodies.reserve(members.size());
            for (const auto &member : members) {
                Body body;
                DepotView directory;
                if (!content.occurrence(member, body, failure) ||
                    !directory.parse(body.bytes, body.location.metadata, failure)) {
                    return false;
                }
                for (std::size_t i = 0; i < directory.count(); ++i) {
                    DepotEntry entry;
                    if (!directory.entry(i, entry, failure)) {
                        return false;
                    }
                    auto [row, inserted] =
                        result.entries.try_emplace(entry.key, Source{result.bodies.size(), entry.parameters});
                    if (!inserted && !std::ranges::equal(row->second.parameters, entry.parameters)) {
                        row->second.ambiguous = true;
                    }
                }
                result.bodies.push_back(std::move(body));
            }
            found = bundles.emplace(scope, std::move(result)).first;
        }
        output = &found->second;
        return true;
    }

    bool BundleMaterials::resolve(
        const Bundle &bundle, std::uint64_t key, const Source *&output, diagnostics::Failure &failure) {
        const auto found = bundle.entries.find(key);
        if (found == bundle.entries.end()) {
            return unavailable_content(failure, "Frostbite compiled material key has no original group payload");
        }
        if (found->second.ambiguous) {
            return unavailable_content(
                failure, "Frostbite compiled material key has conflicting original group payloads");
        }
        output = &found->second;
        return true;
    }

    bool BundleMaterials::parameters(const asset::AssetRef &owner,
        std::uint64_t key,
        std::vector<DepotParameter> &output,
        diagnostics::Failure &failure) {
        Bundle *scope;
        const Source *source;
        return bundle(owner, scope, failure) && resolve(*scope, key, source, failure) &&
            depot_parameters(source->parameters, output, failure);
    }

    bool BundleMaterials::variation_table(
        const asset::AssetRef &ref, const Variations *&output, diagnostics::Failure &failure) {

        const BundleIdentity scope{ref.source_path, ref.object_key};
        if (auto found = variation_tables.find(scope); found != variation_tables.end()) {
            output = &found->second;
            return true;
        }
        std::vector<catalog::CatalogEntry> members;
        if (!content.bundle_members(ref, mesh_variation_database_type, members, failure)) {
            return false;
        }
        Variations result;
        for (const auto &member : members) {
            Body body;
            Ebx ebx;
            if (!content.occurrence(member, body, failure) || !ebx.parse(body.bytes, failure)) {
                return false;
            }
            if (ebx.objects.empty() || ebx.signature(ebx.object(0)) != "4faa0082") {
                return unavailable_content(failure, "Frostbite MeshVariationDb has an unverified source layout");
            }
            View entries;
            if (!ebx.array(ebx.object(0) + 32, 40, entries, failure)) {
                return false;
            }
            for (std::size_t at = 0; at < entries.size(); at += 40) {
                if (content.stop().stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                const auto entry = entries.subspan(at, 40);
                if (!little<std::uint64_t>(entry, 8) || little<std::uint32_t>(entry, 24) || entry[32] ||
                    entry[33] > 1 || entry[34]) {
                    continue;
                }
                const auto begin = static_cast<std::size_t>(entry.data() - ebx.bytes.data());
                View mesh, slots;
                if (!ebx.external(begin + 8, mesh, failure) || !ebx.array(begin, 40, slots, failure)) {
                    return false;
                }
                VariationKey key{{}, little<std::uint32_t>(entry, 28)};
                std::ranges::copy(mesh, key.first.begin());
                Variation row;
                row.asset_id = body.ref.asset_id;
                row.row = static_cast<std::uint32_t>(at / 40);
                // Build 26325108：14509072E 从原始 +0x21 复制标志，网格实例在 145EB368A 接受条目后再更新标志。
                row.instance_flag = entry[33];
                for (std::size_t offset = 0; offset < slots.size(); offset += 40) {
                    View material;
                    if (!little<std::uint64_t>(slots, offset)) {
                        row.slots.emplace_back();
                        continue;
                    }
                    const auto field = static_cast<std::size_t>(slots.data() - ebx.bytes.data()) + offset;
                    if (!ebx.external(field, material, failure)) {
                        return false;
                    }
                    auto &instance = row.slots.emplace_back();
                    if (std::ranges::equal(material.first(16), mesh.first(16))) {
                        std::ranges::copy(material.last(16), instance.begin());
                    }
                }
                const auto [record, inserted] = result.try_emplace(std::move(key), std::move(row));
                if (!inserted &&
                    (record->second.slots != row.slots || record->second.instance_flag != row.instance_flag)) {
                    record->second.ambiguous = true;
                }
            }
        }
        output = &variation_tables.emplace(scope, std::move(result)).first->second;
        return true;
    }

    bool BundleMaterials::bind_placement(const asset::AssetRef &group,
        std::span<const asset::AssetRef *const> ancestors,
        const Ebx &ebx,
        std::uint32_t selector,
        std::string_view selector_asset,
        const MeshSectionSource &section,
        std::uint32_t mesh_index,
        const asset::MeshData &mesh,
        asset::AppearanceData &appearance,
        diagnostics::Failure &failure) {
        if (!section.additive_variation || !ebx.exported_count) {
            return unavailable_content(failure, "Frostbite static section has no verified additive material key");
        }
        const auto object = ebx.object(0);
        const auto signature = ebx.signature(object);
        const auto type = ebx.type(object);
        // 这三个原始对象类型的材质数组均为 +48 的 MeshMaterial 指针数组。
        if (!((type == "e5e20ea976161ff2907a08019229a64d" && signature == "d25f1288") ||
                (type == "cc41fdfcd8915c98754c51b3d1f641e0" && signature == "1386638b") ||
                (type == "ece52a9517fd5861e538557f91e125b7" && signature == "2f99af0c"))) {
            return unavailable_content(failure, "Frostbite static MeshAsset has no verified material slot layout");
        }
        const asset::AssetRef *scope = &group;
        const Variations *variations;
        if (!variation_table(group, variations, failure)) {
            return false;
        }
        VariationKey key{{}, selector};
        std::ranges::copy(ebx.file_guid, key.first.begin());
        std::ranges::copy(ebx.bytes.subspan(object - 16, 16), key.first.begin() + 16);
        auto selected = variations->find(key);
        if (selector == 0) {
            for (auto parent = ancestors.rbegin(); selected == variations->end() && parent != ancestors.rend();
                ++parent) {
                if (!variation_table(**parent, variations, failure)) {
                    return false;
                }
                scope = *parent;
                selected = variations->find(key);
            }
        }
        if (selected == variations->end()) {
            return unavailable_content(
                failure, "Frostbite static placement has no original scoped MeshVariationDb entry");
        }
        if (selected->second.ambiguous) {
            return unavailable_content(
                failure, "Frostbite static placement has conflicting original variation entries");
        }
        View slots;
        if (!ebx.array(object + 48, 8, slots, failure)) {
            return false;
        }
        const auto slot = section.original_material;
        if (slot >= slots.size() / 8 || slot >= selected->second.slots.size()) {
            return unavailable_content(failure, "Frostbite static section has no matching original material slot");
        }
        std::size_t material;
        if (!ebx.internal(static_cast<std::size_t>(slots.data() - ebx.bytes.data()) + slot * 8, material, failure)) {
            return false;
        }
        if (material < 48 || !std::ranges::equal(ebx.bytes.subspan(material - 16, 16), selected->second.slots[slot])) {
            return unavailable_content(failure, "Frostbite static variation does not name the MeshAsset material slot");
        }
        const auto compiled_key = section.compiled_key + selector;
        if (bind(*scope, *scope, compiled_key, section, mesh_index, mesh, appearance, failure)) {
            appearance.model_slots.back().source = asset::MaterialBindingSource{
                selected->second.asset_id,
                group.asset_id,
                scope->asset_id,
                std::string(selector_asset),
                hex_bytes(ebx.file_guid),
                hex_bytes(ebx.bytes.subspan(object - 16, 16)),
                selected->second.row,
                slot,
                selector,
                compiled_key};
            return true;
        }
        if (failure.code == "unsupported_content" || failure.code == "missing_dependency" ||
            failure.code == "ambiguous_dependency") {
            failure.message = failure.message +
                localization::Text(std::format(" [compiled key {:016x}, variation {:08x}]", compiled_key, selector));
        }
        return false;
    }

    bool BundleMaterials::standalone(const asset::AssetRef &depot,
        std::uint64_t key,
        std::span<const DepotParameter> fields,
        asset::AppearanceData &appearance,
        asset::MaterialData &prepared,
        diagnostics::Failure &failure) {
        ProgramPreparation program;
        if (!prepare_program(depot, key, fields, nullptr, appearance, program, failure)) {
            return false;
        }
        if (program.material.adaptation) {
            prepared = std::move(program.material);
        }
        return true;
    }

    /** @brief 按编译键、原程序与真实参数准备场景区段和独立材质共用的输入。 */
    bool BundleMaterials::prepare_program(const asset::AssetRef &depot,
        std::uint64_t key,
        std::span<const DepotParameter> fields,
        const MeshContext *geometry,
        asset::AppearanceData &appearance,
        ProgramPreparation &output,
        diagnostics::Failure &failure) {
        auto &prepared = output.material;
        if (const auto mode = geometry ? receiver_color_decal_mode(key) : std::nullopt) {
            std::uint32_t metalness_from_mask = 0;
            if (!geometry->section.software_primary_tangent_uv0 ||
                !receiver_color_decal_controls(fields, *mode, metalness_from_mask)) {
                return unavailable_content(
                    failure, "Frostbite receiver color decal has an unverified geometry or author branch");
            }
            if (!receiver_color_decal_permutation(content, shader_scope, key, *mode, failure)) {
                return false;
            }
            const bool warped_color_alpha = *mode == ReceiverColorMode::warped_color_alpha;
            const bool warped = *mode == ReceiverColorMode::warped || warped_color_alpha;
            auto uv = parameter_floats(parameter_bytes(fields, "8c6c7dd6eabdda204169ab390180ebb2", 8));
            const auto scale = parameter_floats(parameter_bytes(fields, "eef86a89f8f127934169ab39018074ec", 8));
            auto tint = warped ? std::vector{1.f, 1.f, 1.f}
                               : parameter_floats(parameter_bytes(fields, "a0156baecd86dd20f11af8250180f0e8", 12));
            auto smoothness = parameter_floats(parameter_bytes(fields, "690103ce2c517cc1c1b1a0140180a747", 4));
            auto coverage = parameter_floats(parameter_bytes(fields, "ee88d6615aa0ecf8c1b1a0140180c2e0", 4));
            auto metalness = parameter_floats(parameter_bytes(fields, "135c628239d1900ec1b1a014018008d9", 4));
            if (uv.empty() || scale.empty() || tint.empty() || smoothness.empty() || coverage.empty() ||
                metalness.empty()) {
                return unavailable_content(failure, "Frostbite receiver color decal lacks its original author values");
            }
            uv.insert(uv.end(), scale.begin(), scale.end());

            struct Input {
                std::string_view field, name;
                std::uint32_t shader_register, format;
            };
            constexpr Input uniform[]{{"58dbc688c87c8a653dd584cc0100196a", "surface_mask", 34, 98}};
            constexpr Input textured[]{uniform[0], {"cd99721e7e4a380b3dd584cc01001887", "authored_color", 33, 99}};
            constexpr Input projected[]{
                {"58dbc688c87c8a653dd584cc0100196a", "surface_mask", 35, 98},
                {"cd99721e7e4a380b3dd584cc01001887", "authored_color", 34, 72},
                {"9452bd9248b9b20d3dd584cc01002b4d", "view_warp", 32, 72},
                {"4de950192e683b843dd584cc01002742", "coverage", 33, 80},
            };
            std::span<const Input> inputs = uniform;
            if (warped) {
                inputs = std::span(projected).first(warped_color_alpha ? 3 : std::size(projected));
            } else if (*mode == ReceiverColorMode::textured) {
                inputs = textured;
            }
            std::array<View, 4> references;
            std::array<std::uint32_t, 4> indices;
            for (std::size_t i = 0; i < inputs.size(); ++i) {
                references[i] = parameter_bytes(fields, inputs[i].field, 32);
                if (references[i].empty()) {
                    return unavailable_content(
                        failure, "Frostbite receiver color decal lacks an original texture binding");
                }
            }
            if (!images(depot,
                    std::span(references).first(inputs.size()),
                    appearance,
                    std::span(indices).first(inputs.size()),
                    failure)) {
                return false;
            }
            for (std::size_t i = 0; i < inputs.size(); ++i) {
                const auto &image = appearance.images[indices[i]].description;
                if (image.dimension != asset::ImageDimension::d2 || image.dxgi_format != inputs[i].format) {
                    return unavailable_content(
                        failure, "Frostbite receiver color decal has an unverified original image view");
                }
            }
            prepared = color_material(key,
                "Frostbite receiver color and smoothness decal",
                receiver_color_decal_algorithm,
                "The deferred raster preview applies the authored smoothness, base color and metalness before lighting. "
                "Color and metalness require a prepared original receiver. Native attachment quantization and frame "
                "sampling bias remain unresolved.");
            auto &instance = *prepared.adaptation->candidates.front().instance;
            instance.params.emplace("color_mode", std::vector{static_cast<std::uint32_t>(*mode)});
            instance.params.emplace("uv_transform", std::move(uv));
            instance.params.emplace("tint", std::move(tint));
            instance.params.emplace("smoothness_scale", std::move(smoothness));
            instance.params.emplace("coverage_scale", std::move(coverage));
            instance.params.emplace("metalness", std::move(metalness));
            instance.params.emplace("metalness_from_mask", std::vector{metalness_from_mask});
            for (std::size_t i = 0; i < inputs.size(); ++i) {
                prepared.texture_slots.push_back({inputs[i].shader_register, indices[i]});
                instance.textures.emplace(inputs[i].name, material::TextureRef{indices[i]});
            }
            if (*mode != ReceiverColorMode::uniform) {
                prepared.base_color = indices[1];
            }
            return true;
        }
        if (const auto grid = parameter_bytes(fields, "47291f083c2c00e73dd584cc0100e905", 32);
            geometry && !grid.empty()) {
            auto tint = parameter_floats(parameter_bytes(fields, "7a5df982976ef9dff11af82501805ced", 12));
            diagnostics::Failure issue;
            if (!tint.empty() && projected_grid_permutation(content, shader_scope, key, issue)) {
                if (!geometry->section.software_primary_tangent_uv0) {
                    return unavailable_content(
                        failure, "Frostbite projected grid requires the original Half4 geometry");
                }
                std::uint32_t image;
                if (!images(depot, std::span(&grid, 1), appearance, std::span(&image, 1), failure)) {
                    return false;
                }
                const auto &view = appearance.images[image].description;
                if (view.dimension != asset::ImageDimension::d2 || view.dxgi_format != 71) {
                    return unavailable_content(
                        failure, "Frostbite projected grid requires the original linear BC1 view");
                }
                prepared = color_material(key,
                    "Frostbite world-projected grid",
                    "builtin.world_projected_grid_surface",
                    "The original t32 projection, tint, geometric normal and saturated smoothness are prepared. "
                    "Original view mip bias and auxiliary GBuffer outputs remain unresolved.");
                prepared.texture_slots.push_back({32, image});
                prepared.base_color = image;
                auto &instance = *prepared.adaptation->candidates.front().instance;
                instance.textures.emplace("grid", material::TextureRef{image});
                instance.params.emplace("tint", std::move(tint));
                return true;
            }
            if (!issue.code.empty() && issue.code != "unsupported_content" && issue.code != "missing_dependency" &&
                issue.code != "ambiguous_dependency") {
                failure = std::move(issue);
                return false;
            }
        }
        if (auto inputs =
                geometry && geometry->section.software_primary_tangent_uv0 && geometry->section.software_uv_routes
                ? layered_tiling_inputs(fields)
                : std::nullopt) {
            diagnostics::Failure issue;
            if (layered_tiling_permutation(content, shader_scope, key, issue)) {
                std::array<std::uint32_t, 4> source_images;
                if (!images(depot, inputs->textures, appearance, source_images, failure)) {
                    return false;
                }
                constexpr std::array<std::uint32_t, 4> formats{98, 98, 98, 99};
                for (std::size_t i = 0; i < source_images.size(); ++i) {
                    const auto &image = appearance.images[source_images[i]].description;
                    // 同一原始 t33 支持线性细节色和 sRGB 作者默认图，原生采样视图决定转换。
                    const auto original_format = image.dxgi_format == formats[i] || (i == 1 && image.dxgi_format == 99);
                    if (image.dimension != asset::ImageDimension::d2 || !original_format) {
                        return unavailable_content(
                            failure, "Frostbite layered tiling surface has an unverified image view");
                    }
                }
                prepared = color_material(key,
                    "Frostbite layered tiling surface",
                    layered_tiling_surface_algorithm,
                    "The static per-placement shape, both native color and normal layers, smoothness and local occlusion "
                    "are prepared. Runtime instance visibility, other original techniques and sampler bias remain unresolved.");
                prepared.base_color = source_images.back();
                auto &instance = *prepared.adaptation->candidates.front().instance;
                instance.params.emplace("shape_origin", std::move(inputs->origin));
                instance.params.emplace("shape_controls", std::move(inputs->shape));
                instance.params.emplace("detail_scale", std::move(inputs->detail_scale));
                instance.params.emplace("detail_amounts", std::move(inputs->detail_amounts));
                instance.params.emplace("base_tint", std::move(inputs->tint));
                constexpr std::string_view names[]{"detail_normal", "detail_color", "base_normal", "base_color"};
                for (std::uint32_t i = 0; i < source_images.size(); ++i) {
                    prepared.texture_slots.push_back({32 + i, source_images[i]});
                    instance.textures.emplace(names[i], material::TextureRef{source_images[i]});
                }
                return true;
            }
            if (issue.code != "unsupported_content" && issue.code != "missing_dependency" &&
                issue.code != "ambiguous_dependency") {
                failure = std::move(issue);
                return false;
            }
        }
        if (geometry && geometry->section.software_layered_uv_routes &&
            (geometry->section.software_primary_tangent_uv0 || geometry->section.software_float_position_tangent_uv0) &&
            (geometry->section.software_material_selector_bound ||
                geometry->section.software_material_selector_default)) {
            const auto float_position = geometry->section.software_float_position_tangent_uv0;
            const auto transformer = key == layered_mapped_transformer_key;
            const auto projection =
                geometry->section.software_material_selector_bound && (!transformer || !float_position)
                ? layered_mapped_static_region_projection(
                      fields, geometry->section.vertex_material_selectors, transformer)
                : std::nullopt;
            auto inputs = projection ? layered_mapped_inputs(fields, geometry->fabric_selector, false) : std::nullopt;
            diagnostics::Failure issue;
            const bool mapped_interpolated = inputs &&
                layered_mapped_interpolated_permutations(
                    content, shader_scope, key, float_position, inputs->projected_weather, issue);
            const bool mapped_projection = mapped_interpolated && projection.value_or(false);
            if (!mapped_interpolated) {
                if (!issue.code.empty() && issue.code != "unsupported_content" && issue.code != "missing_dependency" &&
                    issue.code != "ambiguous_dependency") {
                    failure = std::move(issue);
                    return false;
                }
                issue = {};
                inputs = layered_mapped_inputs(fields, geometry->fabric_selector, true);
            }
            if (inputs) {
                bool reference_parts = false;
                const auto verified = mapped_interpolated ||
                    layered_mapped_permutations(content, shader_scope, key, geometry->section, reference_parts, issue);
                if (verified) {
                    const ShaderResource *table = nullptr;
                    std::vector<DepotParameter> defaults;
                    if ((mapped_interpolated || inputs->projected_weather) &&
                        !global_parameter_defaults(content, shader_scope, table, defaults, failure)) {
                        return false;
                    }
                    std::vector<View> references;
                    for (const auto image : inputs->textures) {
                        if (!image.empty()) {
                            references.push_back(image);
                        }
                    }
                    std::vector<std::uint32_t> indices(references.size());
                    if (!images(depot, references, appearance, indices, failure)) {
                        return false;
                    }
                    std::array<std::uint32_t, 1> projection_images;
                    if (mapped_projection) {
                        const auto source = parameter_bytes(fields, "713eaf1a645c18bd3dd584cc01009e95", 32);
                        if (source.empty()) {
                            return unavailable_content(failure, "Frostbite layered mapped surface t45 is missing");
                        }
                        if (!images(depot, std::array{source}, appearance, projection_images, failure)) {
                            return false;
                        }
                        const auto &description = appearance.images[projection_images.front()].description;
                        // 未修改实例路径中，覆盖阈值由非负 t45 与严格大于零的原始下限相加得到。
                        if (description.dimension != asset::ImageDimension::d2 || description.dxgi_format != 78u) {
                            return unavailable_content(failure,
                                "Frostbite layered mapped surface t45 is not the verified BC3 sRGB image view");
                        }
                    }
                    std::string limitation = mapped_interpolated
                        ? "The active original local layers, face tints, trim, atlas, metalness and "
                          "smoothness use the unmodified-instance branch and original global defaults. Runtime "
                          "overlays, directional irradiance, anisotropy, frame mip bias and view-dependent GBuffer normals "
                          "and specular visibility remain unresolved."
                        : "The local color and normal layers, atlas, metalness, smoothness and ambient occlusion are prepared. "
                          "Original baked lighting, packed specular visibility, runtime instance state and sampler bias remain unresolved.";
                    if (mapped_projection) {
                        limitation += " The declared t45 world projection has zero coverage in this reference branch.";
                    }
                    std::optional<ProjectedWeatherSource> weather;
                    if (inputs->projected_weather) {
                        weather = projected_weather_source(fields, 1, true, true);
                        if (!weather || weather->instance_relative_height != (weather->height > 0.0f)) {
                            return unavailable_content(
                                failure, "Frostbite layered weather requires a verified height basis and threshold");
                        }
                        limitation += " The original t42 noise, t43 mask and t44 weather surface use ";
                        limitation += weather->instance_relative_height
                            ? "height relative to each source placement."
                            : "absolute source height with a zero threshold.";
                    }
                    if (reference_parts) {
                        limitation += " The original section and its t10 part indices supply the reference geometry. "
                                      "Active per-instance part visibility remains unresolved.";
                    }
                    prepared = color_material(
                        key, "Frostbite layered mapped surface", layered_mapped_surface_algorithm, limitation);
                    auto &instance = *prepared.adaptation->candidates.front().instance;
                    instance.params.emplace("tint", std::move(inputs->tint));
                    instance.params.emplace("atlas_color_weight", std::move(inputs->atlas_color_weight));
                    if (inputs->atlas_smoothness_scale != 1.0f) {
                        instance.params.emplace("atlas_smoothness_scale", std::vector{inputs->atlas_smoothness_scale});
                    }
                    if (inputs->atlas_normal_alpha_weight) {
                        instance.params.emplace("atlas_normal_alpha_weight", std::vector{1u});
                    }
                    if (inputs->atlas_trim_alpha_weight) {
                        instance.params.emplace("atlas_trim_alpha_weight", std::vector{1u});
                    }
                    if (inputs->tint_uses_alternate_mask) {
                        instance.params.emplace("tint_uses_alternate_mask", std::vector{1u});
                    }
                    if (mapped_interpolated) {
                        instance.params.emplace("interpolated_tangent_basis", std::vector{1u});
                    }
                    instance.params.emplace("layers", std::move(inputs->layers));
                    instance.params.emplace("replace_tint", std::vector{inputs->replace_tint});
                    instance.params.emplace("metalness", std::move(inputs->metalness));
                    if (!inputs->auxiliary_color_controls.empty()) {
                        instance.params.emplace(
                            "auxiliary_color_controls", std::move(inputs->auxiliary_color_controls));
                    }
                    if (!inputs->trim_tints.front().empty()) {
                        instance.params.emplace("trim_tint_0", std::move(inputs->trim_tints[0]));
                        instance.params.emplace("trim_tint_1", std::move(inputs->trim_tints[1]));
                        instance.params.emplace("trim_tint_2", std::move(inputs->trim_tints[2]));
                    }
                    if (!inputs->palette.empty()) {
                        output.palette = std::move(inputs->palette);
                        instance.params.emplace("vertex_tint", std::vector{1u});
                    }
                    if (!inputs->mask_curve.empty()) {
                        instance.params.emplace("remap_alternate", std::vector{1u});
                        instance.params.emplace("mask_curve", std::move(inputs->mask_curve));
                        instance.params.emplace("secondary_alpha_curve", std::move(inputs->secondary_alpha_curve));
                    }
                    constexpr std::uint32_t formats[]{99, 99, 80, 98, 99, 80, 99, 98, 99, 98};
                    auto image = indices.begin();
                    for (std::uint32_t index = 0; index < inputs->textures.size(); ++index) {
                        if (inputs->textures[index].empty()) {
                            continue;
                        }
                        const auto &description = appearance.images[*image].description;
                        // t34/t37 的 R 遮罩按原生 BC4 或 BC7 视图采样。
                        const auto format = description.dxgi_format;
                        const auto original_view = format == formats[index] ||
                            ((reference_parts || mapped_interpolated) && index < 2 && format == 98) ||
                            ((reference_parts || mapped_interpolated) && index == 9 && format == 99) ||
                            ((index == 2 || index == 5) && (format == 98 || format == 99)) ||
                            (index == 4 && format == 98) || (index == 8 && format == 78);
                        if (description.dimension != asset::ImageDimension::d2 || !original_view) {
                            return unavailable_content(failure,
                                std::format("Frostbite layered mapped surface t{} uses unverified DXGI image view {}",
                                    32 + index,
                                    description.dxgi_format));
                        }
                        prepared.texture_slots.push_back({32 + index, *image});
                        material::TextureRef texture{*image};
                        if (mapped_interpolated) {
                            // 两个原生采样器的 U/V/W 寻址均为 Repeat；保留分组，过滤仍使用预览线性策略。
                            texture.sampler.address_u = material::Address::repeat;
                            texture.sampler.address_v = material::Address::repeat;
                            texture.sampler.address_w = material::Address::repeat;
                        }
                        instance.textures.emplace(layered_mapped_textures[index], std::move(texture));
                        ++image;
                    }
                    if (weather) {
                        std::array<std::uint32_t, 3> weather_images;
                        if (!images(depot, weather->textures, appearance, weather_images, failure) ||
                            !bind_projected_weather_parameters(*table, defaults, *weather, instance, failure)) {
                            return false;
                        }
                        if (weather->use_mask_uv_projection) {
                            instance.params.emplace("weather_use_mask_uv_projection", std::vector{1u});
                        }
                        if (!weather->instance_relative_height) {
                            instance.params.emplace("weather_instance_relative_height", std::vector{0u});
                        }
                        constexpr std::array weather_formats{80u, 71u, 98u};
                        constexpr std::array names{"weather_noise", "weather_mask", "weather_surface"};
                        for (std::uint32_t slot = 0; slot < weather_images.size(); ++slot) {
                            const auto weather_image = weather_images[slot];
                            const auto &description = appearance.images[weather_image].description;
                            const auto format = description.dxgi_format;
                            // 三个原像素排列均只读取 t43.R，保留已核验的 BC1、BC4 或 BC7 UNORM 视图。
                            const auto original_view =
                                format == weather_formats[slot] || (slot == 1 && (format == 80u || format == 98u));
                            if (description.dimension != asset::ImageDimension::d2 || !original_view) {
                                return unavailable_content(failure,
                                    std::format("Frostbite layered weather t{} uses unverified DXGI image view {}",
                                        42 + slot,
                                        format));
                            }
                            prepared.texture_slots.push_back({42 + slot, weather_image});
                            instance.textures.emplace(names[slot], material::TextureRef{weather_image});
                        }
                    }
                    if (mapped_projection) {
                        prepared.texture_slots.push_back({45, projection_images.front()});
                    }
                    prepared.base_color = indices[indices.size() - 2];
                    return true;
                }
                if (issue.code != "unsupported_content" && issue.code != "missing_dependency" &&
                    issue.code != "ambiguous_dependency") {
                    failure = std::move(issue);
                    return false;
                }
            }
        }
        if (auto inputs = geometry && geometry->section.software_primary_tangent_uv0 &&
                    geometry->section.software_layered_uv_routes && geometry->section.software_material_selector_bound
                ? face_masked_inputs(fields)
                : std::nullopt) {
            diagnostics::Failure issue;
            bool instance_parts = false;
            if (face_masked_permutation(
                    content, shader_scope, key, geometry->section.software_part_streams[9], instance_parts, issue)) {
                std::array<std::uint32_t, 4> source_images;
                if (!images(depot, inputs->textures, appearance, source_images, failure)) {
                    return false;
                }
                constexpr std::array<std::uint32_t, 4> formats{99, 77, 99, 98};
                for (std::size_t n = 0; n < source_images.size(); ++n) {
                    const auto &image = appearance.images[source_images[n]].description;
                    if (image.dimension != asset::ImageDimension::d2 || image.dxgi_format != formats[n]) {
                        return unavailable_content(
                            failure, "Frostbite face-masked surface has an unverified image view");
                    }
                }
                std::string coverage =
                    "The local color, smoothness, tint mask, packed metalness and tangent-space normal use the original "
                    "textures and face selector. ";
                if (instance_parts) {
                    coverage += "The original section geometry is used as a reference without the live t10 part mask. ";
                }
                coverage +=
                    "Native specular visibility, s1 anisotropy, frame mip bias, wetness and other techniques remain unresolved.";
                prepared =
                    color_material(key, "Frostbite face-masked surface", face_masked_surface_algorithm, coverage);
                prepared.base_color = source_images[2];
                auto &instance = *prepared.adaptation->candidates.front().instance;
                instance.params.emplace("base_tint", std::move(inputs->base_tint));
                instance.params.emplace("mask_tint", std::move(inputs->mask_tint));
                instance.params.emplace("mask_controls", std::move(inputs->mask_controls));
                instance.params.emplace("replace_tint", std::vector{inputs->replace_tint});
                constexpr std::string_view names[]{"face_color", "tint_mask", "base_color", "normal_metal_tint"};
                for (std::uint32_t n = 0; n < source_images.size(); ++n) {
                    prepared.texture_slots.push_back({35 + n, source_images[n]});
                    instance.textures.emplace(names[n], material::TextureRef{source_images[n]});
                }
                return true;
            }
            if (issue.code != "unsupported_content" && issue.code != "missing_dependency" &&
                issue.code != "ambiguous_dependency") {
                failure = std::move(issue);
                return false;
            }
        }
        if (const auto inputs = geometry && geometry->section.software_primary_tangent_uv0
                ? plaster_reference_inputs(fields)
                : std::nullopt) {
            diagnostics::Failure issue;
            if (plaster_reference_permutation(content, shader_scope, key, issue)) {
                std::array<std::uint32_t, 3> source_images;
                if (!images(depot, *inputs, appearance, source_images, failure)) {
                    return false;
                }
                const auto &mask = appearance.images[source_images[0]].description;
                const auto &normal = appearance.images[source_images[1]].description;
                const auto &color = appearance.images[source_images[2]].description;
                // 无实例覆盖时，原比较式左侧为零。t35.R 非负，正下限使第二层权重始终为零。
                if (mask.dimension != asset::ImageDimension::d2 || mask.dxgi_format != 78 ||
                    normal.dimension != asset::ImageDimension::d2 || normal.dxgi_format != 98 ||
                    color.dimension != asset::ImageDimension::d2 || color.dxgi_format != 99) {
                    return unavailable_content(failure, "Frostbite plaster surface has unverified original image views");
                }
                prepared = color_material(key,
                    "Frostbite plaster reference surface",
                    primary_surface_algorithm,
                    "Original t38 tangent normals and t39 color and smoothness are evaluated for the authored reference. "
                    "Instance overrides, native view-dependent specular visibility and frame sampling remain unresolved.");
                prepared.base_color = source_images[2];
                prepared.texture_slots = {{35, source_images[0]}, {38, source_images[1]}, {39, source_images[2]}};
                auto &instance = *prepared.adaptation->candidates.front().instance;
                instance.params.emplace("secondary_uv", std::vector<std::uint32_t>{0});
                instance.params.emplace("use_texture_occlusion", std::vector<std::uint32_t>{0});
                instance.textures.emplace("normal", material::TextureRef{source_images[1]});
                instance.textures.emplace("color_smoothness", material::TextureRef{source_images[2]});
                return true;
            }
            if (issue.code != "unsupported_content" && issue.code != "missing_dependency" &&
                issue.code != "ambiguous_dependency") {
                failure = std::move(issue);
                return false;
            }
        }
        if (auto inputs = geometry && geometry->section.software_primary_tangent_uv0 ? bark_detail_inputs(fields)
                                                                                     : std::nullopt) {
            diagnostics::Failure issue;
            bool instance_parts = false;
            const bool wind_reference = key == wind_bark_reference_key;
            const bool verified = wind_reference
                ? wind_bark_reference_permutation(content, shader_scope, key, issue)
                : bark_detail_permutation(
                      content, shader_scope, key, geometry->section.software_part_streams[7], instance_parts, issue);
            if (verified) {
                std::array<std::uint32_t, 3> source_images;
                if (!images(depot, inputs->textures, appearance, source_images, failure)) {
                    return false;
                }
                const auto &detail = appearance.images[source_images[0]].description;
                const auto &normal = appearance.images[source_images[1]].description;
                const auto &color = appearance.images[source_images[2]].description;
                if (detail.dimension != asset::ImageDimension::d2_array || detail.dxgi_format != 98 ||
                    inputs->detail_layer >= detail.array_layers || normal.dimension != asset::ImageDimension::d2 ||
                    normal.dxgi_format != 98 || color.dimension != asset::ImageDimension::d2 ||
                    color.dxgi_format != 99) {
                    return unavailable_content(failure, "Frostbite bark surface has unverified original image views");
                }
                prepared = color_material(key,
                    "Frostbite bark detail surface",
                    bark_detail_surface_algorithm,
                    wind_reference
                        ? "The original color, tangent normal, detail array, smoothness and texture occlusion use the "
                          "authored reference geometry. Per-instance MeshWind, WindAnimationBones, LOD fading, "
                          "view-dependent specular occlusion, frame mip bias and lighting remain unresolved."
                        : instance_parts
                        ? "The original detail array, color, tangent normal, smoothness and texture occlusion use the "
                          "authored section geometry. Native instance part visibility, LOD fading, view-dependent "
                          "specular occlusion, frame mip bias and lighting remain unresolved."
                        : "The original detail array, color, tangent normal, smoothness and texture occlusion are "
                          "prepared. Native view-dependent specular occlusion, frame mip bias and lighting remain "
                          "unresolved.");
                prepared.base_color = source_images[2];
                auto &instance = *prepared.adaptation->candidates.front().instance;
                instance.params.emplace("tint", std::move(inputs->tint));
                instance.params.emplace("detail_strength", std::move(inputs->strength));
                instance.params.emplace("detail_uv_scale", std::move(inputs->detail_scale));
                instance.params.emplace("base_uv_scale", std::move(inputs->base_scale));
                instance.params.emplace("detail_layer", std::vector{inputs->detail_layer});
                constexpr std::string_view names[]{"bark_detail", "bark_normal", "bark_color"};
                for (std::size_t i = 0; i < source_images.size(); ++i) {
                    prepared.texture_slots.push_back({33 + static_cast<std::uint32_t>(i), source_images[i]});
                    instance.textures.emplace(names[i], material::TextureRef{source_images[i]});
                }
                return true;
            }
            if (issue.code != "unsupported_content" && issue.code != "missing_dependency" &&
                issue.code != "ambiguous_dependency") {
                failure = std::move(issue);
                return false;
            }
        }
        if (geometry && geometry->section.software_primary_tangent_uv0) {
            auto inputs = tinted_packed_surface_inputs(fields);
            const bool overlay_response = !inputs;
            if (overlay_response) {
                inputs = overlay_tinted_surface_inputs(fields);
            }
            if (inputs) {
                diagnostics::Failure issue;
                bool matched = false;
                const auto verified = overlay_response
                    ? overlay_tinted_surface_permutation(content, shader_scope, key, matched, issue)
                    : tinted_packed_surface_permutation(content, shader_scope, key, matched, issue);
                if (verified && matched) {
                    std::array<std::uint32_t, 2> indices;
                    if (!images(depot, inputs->textures, appearance, indices, failure)) {
                        return false;
                    }
                    const auto &normal = appearance.images[indices[0]].description;
                    const auto &color = appearance.images[indices[1]].description;
                    if (normal.dimension != asset::ImageDimension::d2 || normal.dxgi_format != 98 ||
                        color.dimension != asset::ImageDimension::d2 || color.dxgi_format != 99) {
                        return unavailable_content(
                            failure, "Frostbite tinted surface has unverified original image views");
                    }
                    prepared = color_material(key,
                        "Frostbite tinted packed surface",
                        "builtin.tinted_packed_surface",
                        overlay_response
                            ? "The original local color overlay, tangent normal, smoothness and view-dependent "
                              "occlusion retain the authored surface. Frame mip bias and auxiliary outputs remain unresolved."
                            : "The original base color, tint, tangent normal, texture occlusion, smoothness and two-sided "
                              "normal orientation use the authored local surface. Native view-dependent specular occlusion, "
                              "frame mip bias and lighting remain unresolved.");
                    prepared.base_color = indices[1];
                    prepared.texture_slots = {
                        {overlay_response ? 37u : 32u, indices[0]}, {overlay_response ? 38u : 33u, indices[1]}};
                    auto &instance = *prepared.adaptation->candidates.front().instance;
                    instance.state.two_sided = !overlay_response;
                    instance.params.emplace("tint", std::move(inputs->tint));
                    if (overlay_response) {
                        instance.params.emplace("overlay_response", std::vector<std::uint32_t>{1});
                        instance.params.emplace("uv_scale", std::move(inputs->uv_scale));
                    }
                    instance.textures.emplace("normal_occlusion", material::TextureRef{indices[0]});
                    instance.textures.emplace("color_smoothness", material::TextureRef{indices[1]});
                    return true;
                }
                if (!issue.code.empty() && issue.code != "unsupported_content" && issue.code != "missing_dependency" &&
                    issue.code != "ambiguous_dependency") {
                    failure = std::move(issue);
                    return false;
                }
            }
        }
        bool single_region_tiled = key == packed_tiled_single_region_key;
        const bool regional_placement_tiled = key == packed_tiled_regional_placement_key;
        const bool fabric_tiled = key == packed_tiled_curtain_key;
        const bool requires_single_region = single_region_tiled || packed_tiled_debris(key);
        const auto tiled_geometry = geometry && geometry->section.software_primary_tangent_uv0 &&
            (!requires_single_region ||
                (geometry->section.software_material_selector_bound && geometry->fabric_selector == 0u));
        auto tiled_inputs = tiled_geometry ? packed_tiled_inputs(fields, key) : std::nullopt;
        // 原 b448 为零的平铺排列中，b376 的两个选择均令天气种子多项式的输入为零。
        auto tiled_weather = tiled_inputs && tiled_inputs->projected_weather &&
                geometry->section.software_layered_uv_routes &&
                geometry->section.software_layered_uv_routes->back() == 0 &&
                (!tiled_inputs->color_decal || (*geometry->section.software_layered_uv_routes)[2] == 2)
            ? projected_weather_source(fields, 2, true, true)
            : std::nullopt;
        if (auto &inputs = tiled_inputs; inputs && (!inputs->projected_weather || tiled_weather) &&
            (inputs->palette.empty() ||
                (geometry->section.software_material_selector_bound &&
                    flat_material_selectors(geometry->section, geometry->mesh)))) {
            const bool regional_tiled = !inputs->palette.empty();
            diagnostics::Failure issue;
            const auto &routes = geometry->section.software_layered_uv_routes;
            const bool shared_primary_uv = routes && (*routes)[1] == 0 && (*routes)[2] == 0;
            // b336 为零。t40 颜色覆层使用 t4，天气蒙版路径只接收与 t4 共用来源的 t7。
            const auto &original_routes = geometry->section.software_uv_routes;
            const bool primary_uv_with_secondary =
                original_routes && *original_routes == std::array<std::uint8_t, 2>{0, 1};
            std::optional<bool> tiled_two_sided;
            bool has_tint_alpha_selector = false;
            auto verified = packed_tiled_permutation(content,
                shader_scope,
                key,
                shared_primary_uv || primary_uv_with_secondary,
                inputs->projected_weather,
                tiled_two_sided,
                has_tint_alpha_selector,
                issue);
            bool fixture_tiled = false;
            if (!verified && issue.code == "unsupported_content" && !inputs->projected_weather && !regional_tiled &&
                !inputs->overlay && !inputs->constant_metalness &&
                !parameter_bytes(fields, "ea78da77a2ec9f33321179340180c430", 4).empty()) {
                // 原灯具 VS 的 TEXCOORD3.xy 是同一 t4 Half2。
                // PS79046ad9 的本地表面复用平铺算法。发光来自另一路实例缓冲。
                diagnostics::Failure fixture_issue;
                bool fixture_selected = false;
                verified = packed_tiled_fixture_permutations(
                               content, shader_scope, key, tiled_two_sided, fixture_selected, fixture_issue) &&
                    fixture_selected;
                if (verified) {
                    fixture_tiled = true;
                    has_tint_alpha_selector = false;
                    issue = {};
                } else if (!fixture_issue.code.empty()) {
                    issue = std::move(fixture_issue);
                }
            }
            const auto overlay_gate = parameter_bytes(fields, "c58756868bcf95ea4a4fc3a10180aa2d", 4);
            const auto mask_channel = parameter_bytes(fields, "8b76e92fc3e201c1321179340180de60", 4);
            const auto projection_mask = parameter_bytes(fields, "713eaf1a645c18bd3dd584cc01009e95", 32);
            const bool projection_disabled = !overlay_gate.empty() && little<std::uint32_t>(overlay_gate, 0) == 0u;
            const bool masked_static_reference = !overlay_gate.empty() && little<std::uint32_t>(overlay_gate, 0) == 1u &&
                !mask_channel.empty() && little<std::uint32_t>(mask_channel, 0) == 0u && !projection_mask.empty();
            if (!verified && issue.code == "unsupported_content" && !inputs->projected_weather &&
                !single_region_tiled && !regional_placement_tiled && !fabric_tiled && !packed_tiled_debris(key) &&
                key != packed_tiled_concrete_receiver_key && !inputs->overlay &&
                (geometry->section.software_material_selector_bound ||
                    geometry->section.software_material_selector_default) &&
                geometry->fabric_selector == 0u &&
                (projection_disabled || (!regional_tiled && !inputs->constant_metalness && masked_static_reference))) {
                // 22fab32d 从 ElementStreamBuffers[14] 读取区域低字节。
                // 原声明 33/0c/00/ff 经软件顶点提供方绑定类型化零缓冲，同样选择首区。
                // 无实例覆盖时，b1060=0 或经核验的 t36 非负输入使原第二层贡献为零。
                // b1040 只改变该层的采样和切线架，主层仍按已核验的 t34、t35、t41 执行。
                // b1060=0 的首区保留 b960 的作者染色和 b1188 指定的非金属细节层。
                // 原 PS 的 b1160 为 1 或 2 时从 b1164 取金属度，并仍按该值选择 t41 的细节层。
                issue = {};
                verified = packed_tiled_static_region_permutation(content, shader_scope, key, false, issue) &&
                    (!masked_static_reference || packed_tiled_reference_mask(content, depot, projection_mask, issue));
                single_region_tiled = verified;
            }
            if (verified) {
                if (tiled_two_sided.value_or(false) && !inputs->flip_backface_normals) {
                    return unavailable_content(
                        failure, "Frostbite packed tiled surface has an unverified back-face author control");
                }
                if (has_tint_alpha_selector && !inputs->tint_uses_packed_alpha) {
                    return unavailable_content(
                        failure, "Frostbite packed tiled surface has an unverified tint weight control");
                }
                std::array<std::uint32_t, 3> source_images;
                // PS79046ad9 通过 SampleBias 读取 t37、t38 与 t42，保留预览范围内的原生 mip 链。
                if (!images(depot, inputs->textures, appearance, source_images, failure, fixture_tiled)) {
                    return false;
                }
                std::array<std::uint32_t, 1> overlay_image;
                if (inputs->overlay &&
                    !images(depot, std::array{inputs->overlay->texture}, appearance, overlay_image, failure)) {
                    return false;
                }
                const auto &normal = appearance.images[source_images[0]].description;
                const auto &color = appearance.images[source_images[1]].description;
                const auto &detail = appearance.images[source_images[2]].description;
                // PS0838b722 的储物箱和远景卡车均使用 BC7 法线，分别搭配 BC7 和 BC3 sRGB 颜色。
                // 木栅栏使用 BC5 法线和 BC3 sRGB 颜色。
                // BC5 的原生 B=0、A=1，分别进入非金属分支和作者染色权重。
                // PS79046ad9 的隐蔽灯条在 t38 绑定原始线性 BC7 颜色与光滑度。
                const auto fixture_linear_color = fixture_tiled && color.dxgi_format == 98;
                const bool verified_base =
                    (normal.dxgi_format == 98 && (color.dxgi_format == 99 || fixture_linear_color)) ||
                    ((normal.dxgi_format == 98 || normal.dxgi_format == 83) && color.dxgi_format == 78);
                if (!verified_base || normal.dimension != asset::ImageDimension::d2 ||
                    color.dimension != asset::ImageDimension::d2 ||
                    detail.dimension != asset::ImageDimension::d2_array || detail.dxgi_format != 98 ||
                    detail.array_layers < (regional_tiled ? 8u : 2u) ||
                    (inputs->overlay && inputs->overlay->nonmetal_detail_layer >= detail.array_layers)) {
                    return unavailable_content(failure, "Frostbite tiled surface has unverified original image views");
                }
                if (inputs->overlay) {
                    const auto &overlay = appearance.images[overlay_image.front()].description;
                    if (overlay.dimension != asset::ImageDimension::d2 || overlay.dxgi_format != 99) {
                        return unavailable_content(
                            failure, "Frostbite tiled surface has an unverified original t40 view");
                    }
                }
                std::string_view limitation =
                    "The original base color, metalness, tint, tangent normal and placement-scaled detail layers are "
                    "prepared. Native anisotropy, frame mip bias, view-dependent specular visibility and other "
                    "techniques remain unresolved.";
                if (fixture_tiled) {
                    limitation = "Original t37 packed normals and metalness, t38 color and smoothness, and t42 "
                                 "detail layers are evaluated. The instance-controlled emission, native reflection "
                                 "and frame sampling remain unresolved.";
                } else if (single_region_tiled) {
                    limitation = "The original t34, t35 and t41 surface runs in the unmodified-instance reference "
                                 "branch. Dynamic instance layering and soot, frame sampling and specular visibility, "
                                 "and directional irradiance remain unresolved.";
                } else if (key == packed_tiled_concrete_receiver_key) {
                    limitation = "The concrete receiver uses its original t34, t35 and t39 local material inputs. "
                                 "Native directional lightmaps, dynamic instance overrides, sampler bias and "
                                 "specular visibility remain unresolved.";
                } else if (regional_placement_tiled) {
                    limitation = "The authored unmodified local surface uses per-face tint, mapped metalness, "
                                 "smoothness and tangent-space normals from t34, t35 and t41. Per-instance color "
                                 "and projected overrides, frame sampling and specular visibility remain unresolved.";
                } else if (fabric_tiled) {
                    limitation = "The original two-sided local normals, region tint, region detail and smoothness are "
                                 "prepared. The fabric-specific lighting and GBuffer interpretation, dynamic instance "
                                 "overrides and frame sampling remain unresolved.";
                } else if (packed_tiled_debris(key)) {
                    limitation = "The original diffuse color, tangent normal and smoothness use "
                                 "the original t34, t35 and t39 inputs and constant metalness. Native anisotropy, "
                                 "frame mip bias and specular visibility remain unresolved.";
                } else if (regional_tiled) {
                    limitation = "The original flat vertex selector chooses the authored tint and nonmetal detail "
                                 "layer. Native anisotropy, frame mip bias and specular visibility remain unresolved.";
                } else if (inputs->projected_weather) {
                    limitation = "The original t36 noise, t37 mask and t38 weather surface use the authored "
                                 "height reference and t7 UV. Original runtime overrides, anisotropy, frame "
                                 "mip bias and view-dependent specular visibility remain unresolved.";
                } else if (inputs->overlay) {
                    limitation = "The original t40 color overlay changes diffuse and smoothness over the original "
                                 "t34, t35 and t39 surface. Native anisotropy, frame mip bias and specular "
                                 "visibility remain unresolved.";
                }
                prepared =
                    color_material(key, "Frostbite packed tiled surface", packed_tiled_surface_algorithm, limitation);
                prepared.base_color = source_images[1];
                auto &instance = *prepared.adaptation->candidates.front().instance;
                instance.params.emplace("tint", std::move(inputs->tint));
                instance.params.emplace("tile_scale", std::move(inputs->tile_scale));
                instance.params.emplace("gloss_and_normal", std::move(inputs->gloss_and_normal));
                if (inputs->constant_metalness) {
                    instance.params.emplace("constant_metalness", std::vector{*inputs->constant_metalness});
                }
                if (tiled_two_sided.value_or(false)) {
                    instance.state.two_sided = true;
                    instance.params.emplace(
                        "flip_backface_normals", std::vector{*inputs->flip_backface_normals ? 1u : 0u});
                }
                if (inputs->packed_occlusion) {
                    instance.params.emplace("packed_occlusion", std::vector{1u});
                }
                if (has_tint_alpha_selector && !*inputs->tint_uses_packed_alpha) {
                    instance.params.emplace("tint_uses_packed_alpha", std::vector{0u});
                }
                if (regional_tiled) {
                    output.palette = std::move(inputs->palette);
                    instance.params.emplace("use_region_palette", std::vector{1u});
                }
                if (fabric_tiled || fixture_tiled) {
                    instance.params.emplace("receiver_source_enabled", std::vector{0u});
                }
                if (fabric_tiled) {
                    // 原共享程序的光栅状态为 D3D12_CULL_MODE_NONE。先不发布未核验的织物接收面。
                    instance.state.two_sided = true;
                    instance.params.emplace("flip_backface_normals", std::vector{1u});
                }
                const auto registers = fixture_tiled
                    ? std::array{37u, 38u, 42u}
                    : std::array{34u, 35u, (single_region_tiled || regional_placement_tiled) ? 41u : 39u};
                constexpr std::string_view names[]{"base_normal", "base_color", "detail"};
                for (std::size_t n = 0; n < source_images.size(); ++n) {
                    prepared.texture_slots.push_back({registers[n], source_images[n]});
                    instance.textures.emplace(names[n], material::TextureRef{source_images[n]});
                }
                if (inputs->overlay) {
                    instance.params.emplace("color_overlay_controls", std::move(inputs->overlay->controls));
                    instance.params.emplace(
                        "nonmetal_detail_layer", std::vector{inputs->overlay->nonmetal_detail_layer});
                    prepared.texture_slots.push_back({40u, overlay_image.front()});
                    instance.textures.emplace("color_overlay", material::TextureRef{overlay_image.front()});
                }
                if (inputs->color_decal) {
                    std::array<std::uint32_t, 1> image;
                    if (!images(depot, std::array{inputs->color_decal->texture}, appearance, image, failure)) {
                        return false;
                    }
                    const auto &source = appearance.images[image.front()].description;
                    if (source.dimension != asset::ImageDimension::d2 || source.dxgi_format != 99) {
                        return unavailable_content(failure, "Frostbite packed tiled color decal requires its sRGB BC7 view");
                    }
                    instance.params.emplace("local_color_decal_tint", std::move(inputs->color_decal->tint));
                    prepared.texture_slots.push_back({32u, image.front()});
                    instance.textures.emplace("local_color_decal", material::TextureRef{image.front()});
                }
                if (tiled_weather) {
                    const ShaderResource *table = nullptr;
                    std::vector<DepotParameter> defaults;
                    std::array<std::uint32_t, 3> weather_images;
                    if (!global_parameter_defaults(content, shader_scope, table, defaults, failure) ||
                        !images(depot, tiled_weather->textures, appearance, weather_images, failure) ||
                        !bind_projected_weather_parameters(*table, defaults, *tiled_weather, instance, failure)) {
                        return false;
                    }
                    if (tiled_weather->use_mask_uv_projection) {
                        instance.params.emplace("weather_use_mask_uv_projection", std::vector{1u});
                    }
                    if (tiled_weather->instance_relative_height) {
                        instance.params.emplace("weather_instance_relative_height", std::vector{1u});
                    }
                    constexpr std::array formats{80u, 71u, 98u};
                    constexpr std::array texture_names{"weather_noise", "weather_mask", "weather_surface"};
                    for (std::uint32_t slot = 0; slot < weather_images.size(); ++slot) {
                        const auto image = weather_images[slot];
                        const auto &description = appearance.images[image].description;
                        const auto format = description.dxgi_format;
                        // 已核验的 t37 按 BC1 或 BC4 UNORM 采样 R。
                        if (description.dimension != asset::ImageDimension::d2 ||
                            (format != formats[slot] && (slot != 1 || format != 80u))) {
                            return unavailable_content(failure,
                                std::format("Frostbite packed tiled weather t{} uses unverified DXGI image view {}",
                                    36 + slot,
                                    format));
                        }
                        prepared.texture_slots.push_back({36 + slot, image});
                        instance.textures.emplace(texture_names[slot], material::TextureRef{image});
                    }
                }
                return true;
            }
            if (issue.code != "unsupported_content" && issue.code != "missing_dependency" &&
                issue.code != "ambiguous_dependency") {
                failure = std::move(issue);
                return false;
            }
        }
        // t32 保持原始局部 UV0。其余图集要在原始放置和地形页相交后才绑定。
        if (const auto coverage = parameter_bytes(fields, "76cbed7c2edee1b03dd584cc010005d4", 32);
            geometry && !coverage.empty()) {
            diagnostics::Failure issue;
            if (terrain_atlas_decal_permutation(content, shader_scope, key, issue)) {
                const auto mode = parameter_bytes(fields, "ca8d5170e72bd1d24a4fc3a101809e57", 4);
                if (!geometry->section.software_primary_tangent_uv0 || mode.empty() ||
                    little<std::uint32_t>(mode, 0) != 0) {
                    return unavailable_content(
                        failure, "Frostbite terrain atlas decal requires its original UV0 and normal streams");
                }
                std::uint32_t image;
                if (!images(depot, std::span(&coverage, 1), appearance, std::span(&image, 1), failure)) {
                    return false;
                }
                const auto &description = appearance.images[image].description;
                if (description.dimension != asset::ImageDimension::d2 || description.dxgi_format != 98) {
                    return unavailable_content(
                        failure, "Frostbite terrain atlas decal requires the original linear BC7 mask");
                }
                prepared = color_material(key,
                    "Frostbite terrain atlas decal",
                    terrain_atlas_decal_algorithm,
                    "The original t32 red coverage and local terrain atlas color, normals, smoothness and occlusion "
                    "use complete file footprints. Runtime virtual page transitions and DBuffer composition remain unresolved.");
                prepared.texture_slots.push_back({32, image});
                auto &resolution = prepared.adaptation->candidates.front();
                resolution.instance->textures.emplace("decal_coverage", material::TextureRef{image});
                resolution.source_preparation = asset::MaterialSourcePreparation::not_requested;
                resolution.diagnostic = asset::DataDiagnostic{"terrain_receiver_source_unavailable",
                    "The original terrain atlas decal requires a complete local footprint."};
                return true;
            }
            if (issue.code != "unsupported_content" && issue.code != "missing_dependency" &&
                issue.code != "ambiguous_dependency") {
                failure = std::move(issue);
                return false;
            }
        }
        const auto receiver = geometry ? terrain_receiver_inputs(fields) : std::nullopt;
        const bool positive_receiver_fade = receiver && receiver->fade[0] > 0.0f && receiver->fade[1] > 0.0f;
        const auto terrain_mix_mask = geometry ? terrain_receiver_mix_mask(fields) : View{};
        if (receiver || !terrain_mix_mask.empty()) {
            diagnostics::Failure issue;
            if (auto detail = terrain_detail_receiver_inputs(fields)) {
                bool matched = false;
                bool lightmapped_detail = false;
                bool projected_color = false;
                bool masked_color = false;
                auto projection = terrain_color_projection_inputs(fields);
                bool verified = !positive_receiver_fade || !receiver->use_local_normal ||
                    terrain_detail_receiver_permutations(
                        content, shader_scope, key, matched, lightmapped_detail, issue);
                if (verified && !matched && receiver && projection) {
                    verified = terrain_color_projection_permutations(
                        content, shader_scope, key, projected_color, lightmapped_detail, issue);
                }
                if (verified && !matched && !projected_color && !terrain_mix_mask.empty() && projection &&
                    projection->mode == 1) {
                    verified = terrain_receiver_mask_permutations(content, shader_scope, key, masked_color, issue);
                }
                if (!verified) {
                    if (issue.code != "unsupported_content" && issue.code != "missing_dependency" &&
                        issue.code != "ambiguous_dependency") {
                        failure = std::move(issue);
                        return false;
                    }
                    matched = false;
                    projected_color = false;
                    masked_color = false;
                    issue = {};
                }
                if (matched || projected_color || masked_color) {
                    if (!geometry->section.software_primary_tangent_uv0 ||
                        !geometry->section.software_layered_uv_routes) {
                        return unavailable_content(failure,
                            "Frostbite terrain detail requires the original tangent basis and t4/t5 UV streams");
                    }
                    const std::array textures{detail->textures[0],
                        detail->textures[1],
                        detail->textures[2],
                        detail->textures[3],
                        terrain_mix_mask};
                    std::array<std::uint32_t, textures.size()> indices;
                    const auto active_images =
                        std::span(indices).first(masked_color ? indices.size() : indices.size() - 1);
                    if (!images(depot,
                            std::span(textures).first(active_images.size()),
                            appearance,
                            active_images,
                            failure,
                            true)) {
                        return false;
                    }
                    constexpr std::array formats{98u, 98u, 98u, 99u, 98u};
                    for (std::size_t slot = 0; slot < active_images.size(); ++slot) {
                        const auto &image = appearance.images[indices[slot]].description;
                        // 原始 Texture 格式 60 为 BC3，t37 的 B 和 Alpha 仍参加原响应。
                        const auto normal_bc3 = !masked_color && slot == 2 && image.dxgi_format == 77;
                        // 36f44866 的同一 t33 细节响应也接收原始线性 BC3 颜色与光滑度。
                        const auto projected_detail_bc3 = projected_color && slot == 1 && image.dxgi_format == 77;
                        const auto detail_srgb = !masked_color && slot == 1 && image.dxgi_format == 99;
                        if (image.dimension != asset::ImageDimension::d2 ||
                            (image.dxgi_format != formats[slot] && !normal_bc3 && !projected_detail_bc3 &&
                                !detail_srgb)) {
                            return unavailable_content(failure,
                                std::format("Frostbite terrain detail texture {} has an unverified original format {}",
                                    slot,
                                    image.dxgi_format));
                        }
                    }
                    std::string detail_status = projected_color
                        ? "Original detail and packed surface maps blend with the authored ColorMap and terrain height. "
                        : "Original t32/t33 detail, t37 normal and occlusion, and t38 color and smoothness blend by "
                          "the authored terrain height and slope. ";
                    if (masked_color) {
                        detail_status =
                            "Original UV0 t34.R blends the rock and terrain atlas color, normals, smoothness "
                            "and occlusion after the authored ColorMap projection. ";
                    }
                    if (lightmapped_detail) {
                        detail_status += "The native directional lightmap target is unresolved. ";
                    }
                    detail_status +=
                        "Live virtual pages, frame mip bias and auxiliary GBuffer outputs remain unresolved.";
                    prepared = color_material(key,
                        "Frostbite terrain atlas detail receiver",
                        terrain_detail_receiver_algorithm,
                        detail_status);
                    auto &resolution = prepared.adaptation->candidates.front();
                    auto &instance = *resolution.instance;
                    if (masked_color) {
                        instance.params.emplace("use_terrain_mask", std::vector<std::uint32_t>{1});
                    } else {
                        instance.params.emplace(
                            "receiver_fade", std::vector(receiver->fade.begin(), receiver->fade.end()));
                    }
                    instance.params.emplace("base_tint", std::move(detail->tint));
                    instance.params.emplace("uv_scales", std::move(detail->uv_scales));
                    instance.params.emplace("detail_strength", std::move(detail->detail_strength));
                    if (projected_color || masked_color) {
                        instance.params.emplace("project_color_map", std::vector{projection->mode});
                        instance.params.emplace("use_local_terrain_normal",
                            std::vector<std::uint32_t>{masked_color || receiver->use_local_normal});
                        if (!projection->ranges.empty()) {
                            instance.params.emplace("color_map_ranges", std::move(projection->ranges));
                        }
                        instance.params.emplace("color_map_strength", std::move(projection->strength));
                    }
                    constexpr std::array names{
                        "detail_normal", "detail_color", "base_normal", "base_color", "terrain_mix_mask"};
                    const std::array registers{32u, 33u, masked_color ? 38u : 37u, masked_color ? 39u : 38u, 34u};
                    for (std::size_t slot = 0; slot < active_images.size(); ++slot) {
                        instance.textures.emplace(names[slot], material::TextureRef{indices[slot]});
                        prepared.texture_slots.push_back({registers[slot], indices[slot]});
                    }
                    prepared.base_color = indices[3];
                    resolution.source_preparation = asset::MaterialSourcePreparation::not_requested;
                    resolution.diagnostic = asset::DataDiagnostic{"terrain_receiver_source_unavailable",
                        "The original terrain detail receiver requires a complete terrain atlas footprint."};
                    return true;
                }
            }
        }
        if (positive_receiver_fade && receiver->use_local_normal) {
            diagnostics::Failure issue;
            bool has_directional_lightmap = false;
            bool has_part_visibility = false;
            auto local_surface = !receiver->weather ? terrain_receiver_local_surface(fields) : std::nullopt;
            if (local_surface &&
                !terrain_local_surface_permutation(content, shader_scope, key, has_directional_lightmap, issue)) {
                if (issue.code != "unsupported_content" && issue.code != "missing_dependency" &&
                    issue.code != "ambiguous_dependency") {
                    failure = std::move(issue);
                    return false;
                }
                local_surface.reset();
                issue = {};
            }
            if (local_surface ||
                terrain_receiver_permutation(content,
                    shader_scope,
                    key,
                    receiver->weather,
                    has_directional_lightmap,
                    has_part_visibility,
                    issue)) {
                const auto &section = geometry->section;
                if (has_part_visibility && (!section.software_primary_tangent_uv0 || !section.software_part_streams[9])) {
                    return unavailable_content(
                        failure, "Frostbite terrain receiver requires its original t10 part stream");
                }
                if (receiver->weather &&
                    (has_directional_lightmap || !section.software_primary_tangent_uv0 ||
                        !section.software_layered_uv_routes || section.software_layered_uv_routes->back() != 0)) {
                    return unavailable_content(
                        failure, "Frostbite terrain weather has an unverified original vertex route");
                }
                if (local_surface && !section.software_primary_tangent_uv0) {
                    return unavailable_content(
                        failure, "Frostbite terrain blend requires original t2/t3 tangent data and t4 UV0");
                }
                prepared = color_material(key,
                    "Frostbite terrain atlas receiver",
                    terrain_receiver_algorithm,
                    local_surface
                        ? "Original t35 normal and occlusion and t36 color and smoothness are blended with complete "
                          "local terrain footprints. Native directional lightmaps, runtime page transitions and "
                          "other GBuffer outputs are unresolved."
                        : has_part_visibility
                        ? "Original reference part geometry and local terrain inputs can be previewed. Active part "
                          "visibility, runtime page selection and final atlas transfer remain unresolved."
                        : receiver->weather
                        ? "Original local terrain and weather textures use the authored controls and verified global "
                          "defaults. Runtime weather values, terrain page selection and sampling bias remain unresolved."
                        : has_directional_lightmap
                        ? "The receiver uses complete local file footprints. The reachable directional lightmap output, "
                          "runtime page selection and final atlas transfer remain unresolved."
                        : "The receiver uses complete local file footprints. Runtime page selection, final atlas transfer "
                          "and other original output targets are unresolved.");
                auto &resolution = prepared.adaptation->candidates.front();
                auto &instance = *resolution.instance;
                instance.params.emplace(
                    "receiver_fade", std::vector<float>(receiver->fade.begin(), receiver->fade.end()));
                if (local_surface) {
                    std::array<std::uint32_t, 2> indices;
                    if (!images(depot, *local_surface, appearance, indices, failure, true)) {
                        return false;
                    }
                    const auto &normal = appearance.images[indices[0]].description;
                    const auto &color = appearance.images[indices[1]].description;
                    if (normal.dimension != asset::ImageDimension::d2 || color.dimension != asset::ImageDimension::d2 ||
                        normal.dxgi_format != 98 || color.dxgi_format != 99) {
                        return unavailable_content(
                            failure, "Frostbite terrain blend requires its linear and sRGB BC7 views");
                    }
                    instance.params.emplace("local_surface_enabled", std::vector<std::uint32_t>{1});
                    instance.textures.emplace("local_normal_occlusion", material::TextureRef{indices[0]});
                    instance.textures.emplace("local_color_smoothness", material::TextureRef{indices[1]});
                    prepared.texture_slots = {{35, indices[0]}, {36, indices[1]}};
                    prepared.base_color = indices[1];
                }
                if (receiver->weather) {
                    // 2164243d 的 Set0 b96 启用时，像素高度减去 8c53dea7 提供的实例原点 Y。
                    auto weather =
                        projected_weather_source(fields, 1, !has_directional_lightmap && !has_part_visibility);
                    if (!weather) {
                        return unavailable_content(failure, "Frostbite terrain weather has unverified authored inputs");
                    }
                    instance.params.emplace(
                        "weather_instance_relative_height", std::vector{weather->instance_relative_height ? 1u : 0u});
                    const ShaderResource *table;
                    std::vector<DepotParameter> defaults;
                    if (!global_parameter_defaults(content, shader_scope, table, defaults, failure)) {
                        return false;
                    }
                    auto smoothness = global_parameter_floats(*table, defaults, 16, 4);
                    const auto smoothness_weight = global_parameter_floats(*table, defaults, 20, 4);
                    if (smoothness.empty() || smoothness_weight.empty()) {
                        return unavailable_content(
                            failure, "Frostbite terrain weather lacks the original global fields");
                    }
                    smoothness.push_back(smoothness_weight.front());
                    std::array<std::uint32_t, 3> indices;
                    if (!bind_projected_weather_parameters(*table, defaults, *weather, instance, failure) ||
                        !images(depot, weather->textures, appearance, indices, failure, true)) {
                        return false;
                    }
                    constexpr std::array names{"weather_noise", "weather_mask", "weather_surface"};
                    for (std::size_t i = 0; i < indices.size(); ++i) {
                        if (appearance.images[indices[i]].description.dimension != asset::ImageDimension::d2) {
                            return unavailable_content(failure, "Frostbite terrain weather requires original 2D views");
                        }
                        instance.textures.emplace(names[i], material::TextureRef{indices[i]});
                        prepared.texture_slots.push_back({static_cast<std::uint32_t>(32 + i), indices[i]});
                    }
                    instance.params.emplace("weather_smoothness", std::move(smoothness));
                }
                resolution.source_preparation = asset::MaterialSourcePreparation::not_requested;
                resolution.diagnostic = asset::DataDiagnostic{"terrain_receiver_source_unavailable",
                    "The original receiver requires a complete terrain atlas footprint."};
                return true;
            }
            if (issue.code != "unsupported_content" && issue.code != "missing_dependency" &&
                issue.code != "ambiguous_dependency") {
                failure = std::move(issue);
                return false;
            }
        }
        if (geometry && geometry->section.software_primary_tangent_uv0 &&
            geometry->section.software_layered_uv_routes &&
            geometry->section.software_coat_color.size() == geometry->mesh.positions.size() &&
            (geometry->section.software_material_selector_default ||
                (geometry->section.software_material_selector_bound &&
                    flat_material_selectors(geometry->section, geometry->mesh)))) {
            if (auto source = vehicle_weathered_inputs(fields)) {
                bool matched = false;
                diagnostics::Failure issue;
                if (!vehicle_weathered_permutations(
                        content, shader_scope, key, geometry->section.software_part_streams[9], matched, issue) &&
                    (matched ||
                        (issue.code != "unsupported_content" && issue.code != "missing_dependency" &&
                            issue.code != "ambiguous_dependency"))) {
                    failure = std::move(issue);
                    return false;
                }
                if (matched) {
                    const ShaderResource *table;
                    std::vector<DepotParameter> defaults;
                    std::array<std::uint32_t, 5> indices;
                    if (!global_parameter_defaults(content, shader_scope, table, defaults, failure) ||
                        !images(depot, source->images, appearance, indices, failure)) {
                        return false;
                    }
                    auto dust = global_parameter_floats(*table, defaults, 192, 12);
                    auto slope_dust = global_parameter_floats(*table, defaults, 180, 12);
                    if (dust.empty() || slope_dust.empty()) {
                        return unavailable_content(
                            failure, "Frostbite vehicle weathering lacks the original global colors");
                    }
                    constexpr std::array formats{99u, 98u, 98u, 98u, 77u};
                    for (std::size_t slot = 0; slot < indices.size(); ++slot) {
                        const auto &image = appearance.images[indices[slot]].description;
                        if (image.dimension != asset::ImageDimension::d2 || image.dxgi_format != formats[slot]) {
                            return unavailable_content(
                                failure, "Frostbite vehicle weathering has an unverified image view");
                        }
                    }
                    prepared = color_material(key,
                        "Frostbite weathered vehicle surface",
                        vehicle_weathered_surface_algorithm,
                        "The original static color, wear, local normal, metalness and smoothness use the authored per-instance "
                        "defaults and source section geometry. Live per-instance part masks, native specular visibility and "
                        "frame mip bias remain unresolved.");
                    prepared.base_color = indices.front();
                    auto &instance = *prepared.adaptation->candidates.front().instance;
                    instance.params.emplace("use_secondary_color_uv", std::vector{source->use_secondary_color_uv});
                    instance.params.emplace("texture_controls", std::move(source->texture_controls));
                    instance.params.emplace("surface_controls", std::move(source->surface_controls));
                    instance.params.emplace("regions", std::move(source->regions));
                    instance.params.emplace("dust_color", std::move(dust));
                    instance.params.emplace("slope_dust_color", std::move(slope_dust));
                    constexpr std::array names{
                        "color_smoothness", "normal_metal_occlusion", "detail_normal", "surface_noise", "region_mask"};
                    for (std::uint32_t slot = 0; slot < indices.size(); ++slot) {
                        prepared.texture_slots.push_back({33 + slot, indices[slot]});
                        instance.textures.emplace(names[slot], material::TextureRef{indices[slot]});
                    }
                    return true;
                }
            }
        }
        if (geometry && geometry->section.software_primary_tangent_uv0 &&
            geometry->section.software_layered_uv_routes) {
            if (auto source = regional_detail_inputs(fields)) {
                bool matched = false;
                diagnostics::Failure issue;
                if (!regional_detail_permutations(
                        content, shader_scope, key, geometry->section.software_part_streams[9], matched, issue) &&
                    (matched ||
                        (issue.code != "unsupported_content" && issue.code != "missing_dependency" &&
                            issue.code != "ambiguous_dependency"))) {
                    failure = std::move(issue);
                    return false;
                }
                if (matched) {
                    // Set2 b0 为零时，归一化原噪声使磨损权重始终为零，t9 Alpha 不影响局部表面。
                    if (source->surface_controls[2] != 0.0f &&
                        geometry->section.software_coat_color.size() != geometry->mesh.positions.size()) {
                        return unavailable_content(
                            failure, "Frostbite regional detail requires the original t9 alpha for wear");
                    }
                    const ShaderResource *table;
                    std::vector<DepotParameter> defaults;
                    std::array<std::uint32_t, 6> indices;
                    if (!global_parameter_defaults(content, shader_scope, table, defaults, failure) ||
                        !images(depot, source->images, appearance, indices, failure, true)) {
                        return false;
                    }
                    auto dust = global_parameter_floats(*table, defaults, 192, 12);
                    auto slope_dust = global_parameter_floats(*table, defaults, 180, 12);
                    if (dust.empty() || slope_dust.empty()) {
                        return unavailable_content(
                            failure, "Frostbite regional detail lacks the original global colors");
                    }
                    constexpr std::array formats{98u, 98u, 99u, 98u, 98u, 77u};
                    for (std::size_t slot = 0; slot < indices.size(); ++slot) {
                        const auto &image = appearance.images[indices[slot]].description;
                        const auto is_array = slot == 0;
                        if (image.dimension !=
                                (is_array ? asset::ImageDimension::d2_array : asset::ImageDimension::d2) ||
                            image.dxgi_format != formats[slot] || (is_array && image.array_layers < 2u)) {
                            return unavailable_content(
                                failure, "Frostbite regional detail has an unverified original image view");
                        }
                    }
                    prepared = color_material(key,
                        "Frostbite regional detail surface",
                        regional_detail_surface_algorithm,
                        "The local surface uses the original detail array, authored regions and instance transform. "
                        "Live per-instance part masks, frame mip bias and native specular visibility remain unresolved.");
                    prepared.base_color = indices[2];
                    auto &instance = *prepared.adaptation->candidates.front().instance;
                    instance.params.emplace("detail_uv_scale", std::move(source->detail_uv_scale));
                    instance.params.emplace("detail_controls", std::move(source->detail_controls));
                    instance.params.emplace("texture_controls", std::move(source->texture_controls));
                    instance.params.emplace("surface_controls", std::move(source->surface_controls));
                    instance.params.emplace("regions", std::move(source->regions));
                    instance.params.emplace("dust_color", std::move(dust));
                    instance.params.emplace("slope_dust_color", std::move(slope_dust));
                    constexpr std::array names{"detail_array",
                        "normal_metalness",
                        "color_smoothness",
                        "detail_normals",
                        "surface_noise",
                        "region_mask"};
                    for (std::uint32_t slot = 0; slot < indices.size(); ++slot) {
                        prepared.texture_slots.push_back({32 + slot, indices[slot]});
                        instance.textures.emplace(names[slot], material::TextureRef{indices[slot]});
                    }
                    return true;
                }
            }
        }
        if (const auto window = window_transmission_inputs(key, fields)) {
            bool matched = false;
            diagnostics::Failure issue;
            if (!window_transmission_permutations(content, shader_scope, key, matched, issue) &&
                (matched || issue.code != "unsupported_content")) {
                failure = std::move(issue);
                return false;
            }
            if (matched) {
                const auto distinct_masks = !std::ranges::equal(window->masks[0], window->masks[1]);
                if (geometry &&
                    (!geometry->section.software_primary_tangent_uv0 || !geometry->section.software_uv_routes ||
                        (*geometry->section.software_uv_routes)[0] != 0 ||
                        (*geometry->section.software_uv_routes)[1] > (distinct_masks ? 1 : 0))) {
                    return unavailable_content(
                        failure, "Frostbite window transmission requires the original t4 and t5 UVs and tangent basis");
                }
                const auto count = distinct_masks ? 2u : 1u;
                std::array<std::uint32_t, 2> images_by_slot{};
                const auto slots = std::span(images_by_slot).first(count);
                if (!images(depot, std::span(window->masks).first(count), appearance, slots, failure, distinct_masks)) {
                    return false;
                }
                if (std::ranges::any_of(slots, [&](auto image) {
                    const auto &description = appearance.images[image].description;
                    return description.dimension != asset::ImageDimension::d2 || description.dxgi_format != 98;
                })) {
                    return unavailable_content(
                        failure, "Frostbite window transmission requires its original linear BC7 masks");
                }
                prepared = color_material(key,
                    "Frostbite paired-mask window transmission",
                    window_algorithm,
                    window->light_bend != 0.0f
                        ? "Local transmission uses both original masks and the active preview directional light when available. Native reflected radiance, atmosphere, depth and frame mip bias remain unresolved."
                        : window->uses_neutral_environment
                        ? "Preview uses the original neutral forward-lighting constants for local transmission. "
                          "Active environment reflectance, native reflected radiance, atmosphere, depth and frame mip bias remain unresolved."
                        : "The original achromatic transmission uses the shared mask, geometric frame and authored "
                          "reflectance. Native reflected radiance, atmosphere, depth and frame mip bias remain unresolved.");
                prepared.texture_slots = {{36, slots.front()}, {37, slots.back()}};
                auto &instance = *prepared.adaptation->candidates.front().instance;
                instance.textures.emplace("pair_mask", material::TextureRef{slots.front()});
                if (distinct_masks) {
                    instance.textures.emplace("secondary_mask", material::TextureRef{slots.back()});
                    instance.params.emplace("independent_mask", std::vector<std::uint32_t>{1});
                }
                if (window->light_bend != 0.0f) {
                    instance.params.emplace("light_bend", std::vector{window->light_bend});
                }
                instance.params.emplace("normal_strength", std::vector{window->normal_strength});
                instance.params.emplace("mask_scale", std::vector{window->mask_scale});
                instance.params.emplace("reflectance", std::vector{window->reflectance});
                instance.params.emplace("reflectance_scale", std::vector{window->reflectance_scale});
                return true;
            }
        }
        if (key == 0x46b4bbfd081e55ba || key == 0x61ac265eedad8001 || key == 0x3300131084f19a46 ||
            key == 0x232b2e2f91907342) {
            const auto setting = parameter_bytes(fields, "c2945646055d5c2f4a4fc3a101808c27", 4);
            if (fields.size() != 1 || setting.empty() || little<std::uint32_t>(setting, 0) != 0) {
                return unavailable_content(failure, "Frostbite cable connector requires its original Set0 field");
            }
            if (!cable_connection_permutations(content, shader_scope, key, failure)) {
                return false;
            }
            prepared = color_material(key,
                "Frostbite cable connector forward color",
                pigment_algorithm,
                "The original ForwardOpaque color uses the product of paired HDR exposure values. The preview "
                "evaluates this at neutral exposure. The original stencil writes and motion vectors remain unresolved.");
            auto &instance = *prepared.adaptation->candidates.front().instance;
            instance.params.emplace("pigment", std::vector{1.0f, 0.0f, 0.0f});
            return true;
        }
        if (auto contrail = contrail_inputs(fields); contrail) {
            if (geometry && !geometry->section.software_half_position_uv0) {
                return unavailable_content(
                    failure, "Frostbite contrails require the original Half4 position and Half2 UV0");
            }
            std::array<std::uint32_t, 3> indices;
            if (!contrail_permutations(content, shader_scope, key, failure) ||
                !images(depot, contrail->textures, appearance, indices, failure, true)) {
                return false;
            }
            constexpr std::array formats{98u, 72u, 99u};
            for (std::size_t n = 0; n < indices.size(); ++n) {
                const auto &image = appearance.images[indices[n]].description;
                if (image.dimension != asset::ImageDimension::d2 || image.dxgi_format != formats[n]) {
                    return unavailable_content(failure, "Frostbite contrails require their original texture views");
                }
            }
            prepared = color_material(key,
                "Frostbite contrail local radiance",
                contrail_algorithm,
                "Original coverage and local radiance use the initial RenderTime and neutral exposure. Native "
                "clustered lighting, probes, atmospheric scattering, exposure, anisotropy and frame mip bias remain unresolved.");
            auto &instance = *prepared.adaptation->candidates.front().instance;
            instance.state.two_sided = true;
            constexpr std::array names{"distortion", "shape", "coverage"};
            for (std::size_t n = 0; n < indices.size(); ++n) {
                prepared.texture_slots.push_back({static_cast<std::uint32_t>(32 + n), indices[n]});
                instance.textures.emplace(names[n], material::TextureRef{indices[n]});
            }
            instance.textures.emplace("edge", material::TextureRef{indices[1]});
            instance.params.emplace("uv_scale", std::move(contrail->uv_scale));
            instance.params.emplace("coverage_channels", std::move(contrail->coverage_channels));
            instance.params.emplace("edge_warp", std::vector{contrail->edge_warp});
            instance.params.emplace("noise_warp", std::vector{contrail->noise_warp});
            instance.params.emplace("coverage_exponent", std::vector{contrail->exponent});
            instance.params.emplace("local_strength", std::vector{contrail->local_strength});
            return true;
        }
        if (auto water = backdrop_water_inputs(fields); water) {
            if (geometry && !geometry->section.software_primary_tangent_uv0) {
                return unavailable_content(
                    failure, "Frostbite backdrop water requires the original Half4 tangent basis and Half2 UV0");
            }
            std::array<std::uint32_t, 2> indices;
            if (!backdrop_water_permutation(content, shader_scope, key, failure) ||
                !images(depot, water->textures, appearance, indices, failure, true)) {
                return false;
            }
            const auto &sparkle = appearance.images[indices[0]].description;
            const auto &detail = appearance.images[indices[1]].description;
            if (sparkle.dimension != asset::ImageDimension::cube || sparkle.dxgi_format != 99 ||
                detail.dimension != asset::ImageDimension::d2 || detail.dxgi_format != 98) {
                return unavailable_content(
                    failure, "Frostbite backdrop water requires the original sRGB cube and linear BC7 detail");
            }
            prepared = color_material(key,
                "Frostbite backdrop water",
                backdrop_water_algorithm,
                "The original water normal, local color and cube sparkle are available. Native terrain color and height "
                "require a complete source footprint. Frame sampler anisotropy, mip bias and native deferred lighting and "
                "velocity remain unresolved.");
            prepared.texture_slots = {{32, indices[0]}, {33, indices[1]}};
            auto &instance = *prepared.adaptation->candidates.front().instance;
            instance.textures.emplace("sparkle", material::TextureRef{indices[0]});
            instance.textures.emplace("water_detail", material::TextureRef{indices[1]});
            instance.params.emplace("ground_sampling", std::move(water->ground_sampling));
            instance.params.emplace("ground_blend", std::move(water->ground_blend));
            return true;
        }
        if (inactive_smoke_input(fields)) {
            if (!smoke_flow_permutations(content, shader_scope, key, true, failure)) {
                return false;
            }
            prepared = color_material(key, "Frostbite inactive additive smoke", inactive_surface_algorithm, {});
            return true;
        }
        if (auto smoke = additive_smoke_inputs(fields); smoke) {
            if (geometry && !geometry->section.software_half_position_uv0) {
                return unavailable_content(
                    failure, "Frostbite additive smoke requires its original Half4 position and Half2 UV0");
            }
            std::vector<float> effect;
            std::array<std::uint32_t, 3> indices;
            if (!smoke_flow_permutations(content, shader_scope, key, true, failure) ||
                !additive_smoke_defaults(content, shader_scope, effect, failure) ||
                !images(depot, smoke->textures, appearance, indices, failure)) {
                return false;
            }
            constexpr std::array formats{99u, 77u, 99u};
            for (std::size_t n = 0; n < indices.size(); ++n) {
                const auto &image = appearance.images[indices[n]].description;
                if (image.dimension != asset::ImageDimension::d2 || image.dxgi_format != formats[n]) {
                    return unavailable_content(failure, "Frostbite additive smoke requires its original texture views");
                }
            }
            prepared = color_material(key,
                "Frostbite additive smoke local radiance",
                "builtin.additive_smoke_radiance",
                "The initial local radiance uses the original flow map, noise, palette and EffectsCommon defaults. "
                "Native atmospheric and height attenuation, exposure, runtime parameters and frame sampling remain unresolved.");
            auto &instance = *prepared.adaptation->candidates.front().instance;
            instance.state.two_sided = true;
            constexpr std::array names{"flow_map", "noise", "palette"};
            for (std::size_t n = 0; n < indices.size(); ++n) {
                prepared.texture_slots.push_back({static_cast<std::uint32_t>(32 + n), indices[n]});
                instance.textures.emplace(names[n], material::TextureRef{indices[n]});
            }
            instance.textures.emplace("phase_noise", material::TextureRef{indices[1]});
            instance.params.emplace("flow_bias", std::move(smoke->flow_bias));
            instance.params.emplace("effect", std::move(effect));
            instance.params.emplace("flow_rate", std::vector{smoke->flow_rate});
            instance.params.emplace("opacity", std::vector{smoke->opacity});
            instance.params.emplace("strength", std::vector{smoke->strength});
            instance.params.emplace("radiance_scale", std::vector{preview_radiance_scale});
            return true;
        }
        if (auto smoke = smoke_flow_inputs(fields); smoke) {
            if (!smoke_flow_permutations(content, shader_scope, key, false, failure)) {
                return false;
            }
            if (geometry && !geometry->section.software_half_position_uv0) {
                return unavailable_content(failure,
                    "Frostbite smoke flow requires its original half-precision position and primary UV streams");
            }
            std::array<std::uint32_t, 3> indices;
            if (!images(depot, smoke->textures, appearance, indices, failure)) {
                return false;
            }
            constexpr std::array formats{77u, 72u, 99u};
            for (std::size_t index = 0; index < indices.size(); ++index) {
                const auto &image = appearance.images[indices[index]].description;
                if (image.dimension != asset::ImageDimension::d2 || image.dxgi_format != formats[index]) {
                    return unavailable_content(
                        failure, "Frostbite smoke flow requires its three original texture views");
                }
            }
            prepared = color_material(key,
                "Frostbite smoke flow",
                "builtin.depth_faded_smoke_flow",
                "The initial local color and squared coverage use the original flow atlas, noise, mask and preview "
                "scene depth. Native frame animation, atmospheric scattering, vertex attenuation and exposure "
                "remain unresolved.");
            prepared.base_color = indices[2];
            auto &instance = *prepared.adaptation->candidates.front().instance;
            instance.state.two_sided = true;
            constexpr std::array texture_names{"noise", "detail_mask", "flow_atlas"};
            for (std::size_t index = 0; index < indices.size(); ++index) {
                prepared.texture_slots.push_back({static_cast<std::uint32_t>(32 + index), indices[index]});
                instance.textures.emplace(texture_names[index], material::TextureRef{indices[index]});
            }
            instance.params.emplace("detail_color", std::move(smoke->detail_color));
            instance.params.emplace("tint", std::move(smoke->tint));
            instance.params.emplace("horizontal_fade", std::move(smoke->horizontal_fade));
            instance.params.emplace("vertical_fade", std::move(smoke->vertical_fade));
            instance.params.emplace("detail_uv", std::move(smoke->detail_uv));
            instance.params.emplace("flow_bias", std::move(smoke->flow_bias));
            instance.params.emplace("tint_exponent", std::vector{smoke->tint_exponent});
            instance.params.emplace("flow_rate", std::vector{smoke->flow_rate});
            instance.params.emplace("depth_fade", std::vector{smoke->depth_fade});
            instance.params.emplace("opacity", std::vector{smoke->opacity});
            instance.params.emplace("mask_channel", std::vector{smoke->mask_channel});
            return true;
        }
        if (auto smoke = smoke_card_inputs(fields); geometry && smoke) {
            const auto detailed = !smoke->flow_bias.empty();
            if (!smoke_card_permutations(content, shader_scope, key, detailed, failure)) {
                return false;
            }
            if (!geometry->section.software_half_position_uv0) {
                return unavailable_content(failure,
                    "Frostbite smoke card requires its original half-precision position and primary UV streams");
            }
            constexpr std::array<std::uint32_t, 4> detailed_formats{78, 77, 77, 72};
            const auto count = detailed ? 4u : 2u;
            std::array<std::uint32_t, 4> indices;
            if (!images(depot,
                    std::span(smoke->textures).first(count),
                    appearance,
                    std::span(indices).first(count),
                    failure)) {
                return false;
            }
            for (auto i = 0u; i < count; ++i) {
                const auto &image = appearance.images[indices[i]].description;
                if (image.dimension != asset::ImageDimension::d2 ||
                    image.dxgi_format != (detailed ? detailed_formats[i] : 99u)) {
                    return unavailable_content(failure, "Frostbite smoke card requires its original texture views");
                }
            }
            prepared = color_material(key,
                "Frostbite smoke card",
                detailed ? "builtin.depth_faded_smoke_detail" : "builtin.depth_faded_smoke",
                "The original local color, UV fade and opacity are evaluated at the initial phase with preview scene depth. "
                "Atmospheric scattering, sky attenuation, animation and original filtering remain unresolved.");
            prepared.base_color = indices[0];
            auto &instance = *prepared.adaptation->candidates.front().instance;
            constexpr std::array texture_names{"smoke", "distortion_noise", "detail_noise", "detail_mask"};
            for (auto i = 0u; i < count; ++i) {
                prepared.texture_slots.push_back({32 + i, indices[i]});
                instance.textures.emplace(texture_names[i], material::TextureRef{indices[i]});
            }
            instance.params.emplace("rgb_exponent", std::move(smoke->rgb_exponent));
            instance.params.emplace("tint", std::move(smoke->tint));
            instance.params.emplace("horizontal_fade", std::move(smoke->horizontal_fade));
            instance.params.emplace("vertical_fade", std::move(smoke->vertical_fade));
            instance.params.emplace("depth_fade", std::vector<float>{smoke->depth_fade});
            instance.params.emplace("opacity", std::vector<float>{smoke->opacity});
            if (detailed) {
                instance.params.emplace("flow_bias", std::move(smoke->flow_bias));
                instance.params.emplace("detail_uv", std::move(smoke->detail_uv));
            } else {
                instance.params.emplace("distortion", std::move(smoke->distortion));
            }
            return true;
        }
        const bool tinted_backdrop = !parameter_bytes(fields, "980201d498e33271c1b1a01401809b67", 4).empty();
        const auto backdrop_depth_key =
            geometry && geometry->section.software_primary_tangent_uv0 && geometry->section.depth_key
            ? std::optional{*geometry->section.depth_key + (key - geometry->section.compiled_key)}
            : std::nullopt;
        const auto uniform_leaf_tint = parameter_bytes(fields, "449e8d152f47b6924a4fc3a10180ebdc", 4);
        const bool grass_card =
            tinted_backdrop && !uniform_leaf_tint.empty() && little<std::uint32_t>(uniform_leaf_tint, 0) == 1;
        auto backdrop_inputs =
            backdrop_depth_key ? backdrop_foliage_inputs(fields, tinted_backdrop, grass_card) : std::nullopt;
        if (backdrop_inputs) {
            // 多种植被程序共有作者混合字段，程序终端不匹配时继续检查其他植被算法。
            const auto verify = grass_card
                ? grass_card_programs
                : (tinted_backdrop ? tinted_backdrop_foliage_programs : backdrop_foliage_programs);
            diagnostics::Failure issue;
            if (!verify(content, shader_scope, key, *backdrop_depth_key, issue)) {
                if (issue.code != "unsupported_content") {
                    failure = std::move(issue);
                    return false;
                }
                backdrop_inputs.reset();
            }
        }
        if (backdrop_inputs) {
            auto &inputs = *backdrop_inputs;
            const Source *depth_source;
            if (!resolve(geometry->source_bundle, *backdrop_depth_key, depth_source, failure)) {
                return false;
            }
            std::vector<DepotParameter> depth_fields;
            if (!depot_parameters(depth_source->parameters, depth_fields, failure)) {
                return false;
            }
            const auto coverage = backdrop_foliage_coverage(depth_fields, tinted_backdrop);
            if (grass_card) {
                const auto vertex_mode = parameter_bytes(depth_fields, "2cab07c7ebb21f0f4a4fc3a10180db69", 4);
                if (vertex_mode.empty() || little<std::uint32_t>(vertex_mode, 0) != 0) {
                    return unavailable_content(failure, "Frostbite grass card has an unverified depth vertex branch");
                }
            }
            if (!coverage) {
                return unavailable_content(
                    failure, "Frostbite backdrop vegetation has an unverified depth mask branch");
            }
            const auto &depth_depot = geometry->source_bundle.bodies[depth_source->body].ref;
            std::array<std::uint32_t, 2> primary;
            std::uint32_t mask;
            if (!images(depot, inputs.textures, appearance, primary, failure) ||
                !images(depth_depot, std::span(&coverage->mask, 1), appearance, std::span(&mask, 1), failure)) {
                return false;
            }
            const std::array indices{primary[0], primary[1], mask};
            const auto view_format = [&](std::uint32_t index) {
                const auto &source = appearance.images[index].description;
                return source.dimension == asset::ImageDimension::d2 ? source.dxgi_format : 0u;
            };
            const std::array formats{view_format(primary[0]), view_format(primary[1]), view_format(mask)};
            // Weedpepper 的 PS623d23a4 在 t33 和 t34 使用同一个原始 sRGB 视图，
            // 独立深度程序仍从原始 BC4 遮罩读取覆盖。
            const bool verified_views = tinted_backdrop
                ? formats == std::array{98u, 99u, 80u} ||
                    (primary[0] == primary[1] && formats == std::array{99u, 99u, 80u})
                : formats == std::array{99u, 99u, 99u} || formats == std::array{98u, 78u, 80u};
            if (!verified_views) {
                return unavailable_content(
                    failure, "Frostbite backdrop vegetation requires its original color, normal and depth mask views");
            }
            prepared = color_material(key,
                grass_card ? "Frostbite grass card" : "Frostbite backdrop foliage",
                terrain_backdrop_foliage_algorithm,
                grass_card
                    ? "The original cutout, placement tint, tangent normal, local smoothness and vertex occlusion "
                      "are available. Terrain inputs require a verified local footprint. Native wind, terrain filtering, "
                      "deferred transmission and secondary normal, and optional native irradiance remain unresolved."
                    : tinted_backdrop
                    ? "The original leaf tint, tangent normal, local smoothness, vertex occlusion and cutout can be previewed. "
                      "Distance-dependent terrain inputs require a complete local footprint. Original transmission, "
                      "secondary normal, terrain filtering and seasonal globals remain unresolved."
                    : "The original color, tangent normal, local smoothness and angular depth mask can be previewed. "
                      "Distance-dependent terrain inputs require a complete local footprint. Additional normal "
                      "projection, original filtering and deferred targets remain unresolved.");
            prepared.base_color = primary[1];
            prepared.texture_slots = tinted_backdrop
                ? decltype(prepared.texture_slots){{33, primary[0]}, {34, primary[1]}, {32, mask}}
                : decltype(prepared.texture_slots){{32, primary[0]}, {33, primary[1]}, {0, mask}};
            auto &instance = *prepared.adaptation->candidates.front().instance;
            instance.textures.emplace("leaf_normal_smoothness", material::TextureRef{primary[0]});
            instance.textures.emplace("color", material::TextureRef{primary[1]});
            instance.textures.emplace("coverage_mask", material::TextureRef{mask});
            instance.params.emplace("terrain_distance", std::move(inputs.terrain_distance));
            instance.params.emplace("terrain_color", std::move(inputs.terrain_color));
            if (inputs.terrain_normal.front() || inputs.terrain_normal.back()) {
                instance.params.emplace("terrain_normal", std::move(inputs.terrain_normal));
            }
            if (grass_card) {
                instance.params.emplace("uniform_tint_weight", std::vector<std::uint32_t>{1});
                const auto enabled = parameter_bytes(fields, "406ff3bc9313ed234a4fc3a10180e151", 4);
                if (little<std::uint32_t>(enabled, 0)) {
                    const auto volume = parameter_bytes(fields, "6a6a8dc10830ee183dd584cc0100d9e3", 32);
                    auto amount = parameter_floats(parameter_bytes(fields, "7dc90ef4fa9d3927c1b1a0140180882b", 4));
                    if (volume.empty() || amount.empty()) {
                        return unavailable_content(failure, "Frostbite grass color variation lacks its original input");
                    }
                    const ShaderResource *table;
                    std::vector<DepotParameter> defaults;
                    if (!global_parameter_defaults(content, shader_scope, table, defaults, failure)) {
                        return false;
                    }
                    auto tint = global_parameter_floats(*table, defaults, 48, 12);
                    std::uint32_t image;
                    if (tint.empty()) {
                        return unavailable_content(failure, "Frostbite grass color variation lacks the original tint");
                    }
                    if (!images(depot, std::span(&volume, 1), appearance, std::span(&image, 1), failure)) {
                        return false;
                    }
                    const auto &description = appearance.images[image].description;
                    if (description.dimension != asset::ImageDimension::d3 || description.dxgi_format != 28) {
                        return unavailable_content(
                            failure, "Frostbite grass color variation requires its original UNORM volume");
                    }
                    instance.textures.emplace("color_variation", material::TextureRef{image});
                    instance.params.emplace("volume_tint_enabled", std::vector<std::uint32_t>{1});
                    instance.params.emplace("volume_tint_amount", std::move(amount));
                    instance.params.emplace("volume_tint", std::move(tint));
                }
            }
            if (tinted_backdrop) {
                instance.params.emplace("tinted_leaf", std::vector<std::uint32_t>{1});
                instance.params.emplace("leaf_tint", std::move(inputs.leaf_tint));
                if (!inputs.leaf_tint_delta.empty()) {
                    instance.params.emplace("leaf_tint_delta", std::move(inputs.leaf_tint_delta));
                }
                instance.params.emplace("vertex_ao_bias", std::move(inputs.vertex_ao_bias));
                if (coverage->angular_fade) {
                    instance.params.emplace("depth_angular_fade", std::vector<float>{coverage->angular_fade});
                }
            }
            return true;
        }
        auto mask_glass = geometry ? mask_glass_inputs(fields) : std::nullopt;
        if (mask_glass) {
            diagnostics::Failure issue;
            if (!mask_glass_permutation(content, shader_scope, key, issue)) {
                if (issue.code != "unsupported_content") {
                    failure = std::move(issue);
                    return false;
                }
                mask_glass.reset();
            }
        }
        auto receiver_normal_decal = geometry ? receiver_normal_decal_inputs(fields) : std::nullopt;
        if (receiver_normal_decal) {
            bool selected = false;
            diagnostics::Failure issue;
            if (!receiver_normal_decal_permutation(content, shader_scope, key, selected, issue) &&
                (selected || issue.code != "unsupported_content")) {
                failure = std::move(issue);
                return false;
            }
            if (!selected) {
                receiver_normal_decal.reset();
            }
        }
        auto glass = geometry ? glass_inputs(fields) : std::nullopt;
        if (glass && !glass->uses_deposit_response) {
            bool selected = false;
            diagnostics::Failure issue;
            if (!glass_permutation(content, shader_scope, key, *glass, issue, &selected) &&
                (selected || issue.code != "unsupported_content")) {
                failure = std::move(issue);
                return false;
            }
            if (!selected) {
                glass.reset();
            }
        }
        auto angular_coat = angular_coat_inputs(fields);
        if (angular_coat) {
            // 涂层和透明面罩的 Depot 参数可重叠。实际 technique 与原始程序决定使用哪种算法。
            diagnostics::Failure issue;
            if (!angular_coat_permutation(content, shader_scope, key, issue)) {
                if (issue.code != "unsupported_content") {
                    failure = std::move(issue);
                    return false;
                }
                angular_coat.reset();
            }
        }
        auto woven = geometry ? woven_surface_inputs(fields) : std::nullopt;
        if (woven) {
            // 不同原程序可以复用同一组 Depot 字段，由技术终端确认适用性。
            diagnostics::Failure issue;
            if (!woven_surface_permutation(content, shader_scope, key, issue)) {
                if (issue.code != "unsupported_content") {
                    failure = std::move(issue);
                    return false;
                }
                woven.reset();
            }
        }
        auto character_detail = character_detail_inputs(fields);
        if (character_detail) {
            // 主纹理字段可与其他角色程序共享，按原始终端确认分支后再读取贴图。
            bool selected = false;
            diagnostics::Failure issue;
            if (!character_detail_permutation(content, shader_scope, key, selected, issue) &&
                (selected || issue.code != "unsupported_content")) {
                failure = std::move(issue);
                return false;
            }
            if (!selected) {
                issue = {};
                if (!character_alpha_metalness_permutation(content, shader_scope, key, selected, issue) &&
                    (selected || issue.code != "unsupported_content")) {
                    failure = std::move(issue);
                    return false;
                }
                character_detail->alpha_metalness = selected;
            }
            if (!selected) {
                character_detail.reset();
            }
        }
        auto textured_emission = geometry ? textured_emission_inputs(fields) : std::nullopt;
        if (textured_emission) {
            bool selected = false;
            diagnostics::Failure issue;
            if (!textured_emission_permutations(content, shader_scope, key, issue, &selected) &&
                (selected || issue.code != "unsupported_content")) {
                failure = std::move(issue);
                return false;
            }
            if (!selected) {
                textured_emission.reset();
            }
        }
        const bool packed_weather = key == 0xab5e8cb26ae23c48;
        auto packed_surface = geometry ? packed_normal_surface_textures(fields, packed_weather) : std::nullopt;
        if (packed_surface) {
            // 同一 Depot 纹理字段也用于 Vista 等原始排列，保留它们的现有准备路径。
            diagnostics::Failure issue;
            if (!packed_normal_surface_permutation(content, shader_scope, key, packed_weather, issue)) {
                if (issue.code != "unsupported_content" && issue.code != "missing_dependency" &&
                    issue.code != "ambiguous_dependency") {
                    failure = std::move(issue);
                    return false;
                }
                packed_surface.reset();
            }
        }
        if (inactive_light_input(fields)) {
            if (!inactive_light_permutations(content, shader_scope, key, failure)) {
                return false;
            }
            prepared = color_material(key, "Frostbite disabled light blocker", inactive_surface_algorithm, {});
        } else if (inactive_vehicle_transparency_input(key, fields)) {
            if (!vehicle_palette_transparency_permutations(content, shader_scope, key, failure)) {
                return false;
            }
            prepared = inactive_vehicle_transparency(key);
        } else if (textured_emission) {
            const std::array references{textured_emission->texture};
            std::array<std::uint32_t, 1> indices;
            if (!images(depot, references, appearance, indices, failure)) {
                return false;
            }
            const auto image = indices.front();
            const auto &view = appearance.images[image].description;
            if (view.dimension != asset::ImageDimension::d2 || view.dxgi_format != 99) {
                return unavailable_content(
                    failure, "Frostbite textured emission requires its original sRGB coverage view");
            }
            prepared = color_material(key,
                "Frostbite textured emission coverage",
                textured_emission_algorithm,
                "Original t32 color and alpha use the authored face coverage and premultiplied blend. Native frame "
                "exposure, environment attenuation, and runtime control overrides remain unresolved.");
            prepared.base_color = image;
            prepared.texture_slots.push_back({32, image});
            prepared.adaptation->candidates.front().instance->textures.emplace(
                "emission_coverage", material::TextureRef{image});
            output.software_primary_uv = true;
            output.palette = std::move(textured_emission->vertex_values);
        } else if (auto palette = geometry ? vehicle_emission_palette(fields) : std::vector<asset::Vec4>{};
            !palette.empty()) {
            if (!vehicle_palette_transparency_permutations(content, shader_scope, key, failure)) {
                return false;
            }
            prepared = color_material(key,
                "Frostbite vehicle palette emission",
                vertex_emission_algorithm,
                "The original palette and reference instance weights are composited in the preview. Native scene attenuation and runtime instance changes are unresolved.");
            output.palette = std::move(palette);
        } else if (const auto lens = lens_inputs(fields)) {
            const std::array references{lens->mask, lens->iridescence};
            std::array<std::uint32_t, references.size()> indices;
            if (!lens_permutation(content, shader_scope, key, failure) ||
                !images(depot, references, appearance, indices, failure)) {
                return false;
            }
            prepared = lens_material(key, indices[0], indices[1], lens->attenuation);
        } else if (auto hair = hair_inputs(fields); geometry && hair) {
            HairPermutationBindings bindings;
            diagnostics::Failure transparent_issue;
            const auto transparent = hair_permutation(content, shader_scope, key, bindings, transparent_issue);
            if (transparent && !hair_instance_tint(fields, geometry->section.lod, *hair)) {
                return unavailable_content(failure, "Frostbite hair lacks its original instance tint inputs");
            }
            if (!transparent) {
                const auto additional_tint = parameter_bytes(fields, "7d166aaed99ffea24a4fc3a101804913", 4);
                // PS 444372 的 cb1+60 为 0 时只使用已核验的两端色。PS 444650 取同一贴图的 Alpha。
                if (transparent_issue.code != "unsupported_content" ||
                    geometry->section.depth_key != geometry->section.compiled_key || additional_tint.empty() ||
                    little<std::uint32_t>(additional_tint, 0) != 0) {
                    failure = std::move(transparent_issue);
                    return false;
                }
                if (!masked_hair_permutations(content, shader_scope, key, failure)) {
                    return false;
                }
            }
            output.software_float_primary_uv = bindings.float_primary_uv;
            const auto direction = bindings.strand_direction || !transparent
                ? parameter_bytes(fields, "41c861fc9efafb733dd584cc010056c6", 32)
                : View{};
            if ((bindings.strand_direction || !transparent) && direction.empty()) {
                return unavailable_content(failure, "Frostbite hair lacks its original strand texture binding");
            }
            if (transparent && bindings.strand_response && geometry->section.lod < 2 &&
                geometry->section.software_explicit_tangent_frame) {
                hair->strand_shift = hair_strand_shift(fields);
            }
            const std::array references{hair->texture, direction};
            std::array<std::uint32_t, references.size()> indices;
            const auto image_count = direction.empty() ? 1u : 2u;
            if (!images(depot,
                    std::span(references).first(image_count),
                    appearance,
                    std::span(indices).first(image_count),
                    failure)) {
                return false;
            }
            prepared = hair_material(key,
                indices[0],
                direction.empty() ? std::nullopt : std::optional{indices[1]},
                std::move(*hair),
                !transparent);
        } else if (auto eye = eye_inputs(fields); geometry && eye) {
            std::array<std::uint32_t, 3> indices;
            if (geometry->section.second_uv.empty() && !geometry->section.software_float_uv_routes) {
                return unavailable_content(
                    failure, "Frostbite iris color requires its original secondary texture coordinates");
            }
            if (!eye_permutation(content, shader_scope, key, failure) ||
                !images(depot, eye->textures, appearance, indices, failure)) {
                return false;
            }
            prepared = eye_material(key, indices, std::move(eye->sclera_color));
        } else if (auto teeth = teeth_inputs(fields)) {
            if (!teeth_permutation(content, shader_scope, key, failure)) {
                return false;
            }
            if (geometry && !geometry->section.software_explicit_tangent_frame) {
                return unavailable_content(
                    failure, "Frostbite teeth require their original UV and reference tangent frame");
            }
            std::array<std::uint32_t, 3> indices;
            if (!images(depot, teeth->textures, appearance, indices, failure)) {
                return false;
            }
            constexpr std::array formats{71u, 98u, 99u};
            for (std::size_t n = 0; n < formats.size(); ++n) {
                const auto &image = appearance.images[indices[n]].description;
                if (image.dimension != asset::ImageDimension::d2 || image.dxgi_format != formats[n]) {
                    return unavailable_content(
                        failure, "Frostbite teeth texture views differ from the original binding");
                }
            }
            prepared = teeth_material(key, std::move(*teeth), indices, geometry != nullptr);
        } else if (auto skin = face_skin_inputs(fields)) {
            if (!face_skin_permutation(content, shader_scope, key, failure)) {
                return false;
            }
            if (geometry && !geometry->section.software_explicit_tangent_frame) {
                return unavailable_content(
                    failure, "Frostbite face skin requires its original UV and reference tangent frame");
            }
            std::array<std::uint32_t, 2> indices;
            if (!images(depot, skin->textures, appearance, indices, failure)) {
                return false;
            }
            for (std::size_t n = 0; n < indices.size(); ++n) {
                const auto &image = appearance.images[indices[n]].description;
                if (image.dimension != asset::ImageDimension::d2 || image.dxgi_format != 98u + n) {
                    return unavailable_content(
                        failure, "Frostbite face skin texture views differ from the original binding");
                }
            }
            prepared = face_skin_material(key, *skin, indices, geometry != nullptr);
        } else if (auto tinted = character_tinted_inputs(fields)) {
            const ShaderResource *global_table;
            std::vector<DepotParameter> global_fields;
            if (!character_tinted_permutation(content, shader_scope, key, failure) ||
                !global_parameter_defaults(content, shader_scope, global_table, global_fields, failure)) {
                return false;
            }
            const auto color_override = global_parameter_floats(*global_table, global_fields, 4, 4);
            if (color_override.empty() || color_override.front() != 0.0f) {
                return unavailable_content(
                    failure, "Frostbite character tinted surface has a native global color override");
            }
            std::array<std::uint32_t, 3> indices;
            if (!images(depot, tinted->textures, appearance, indices, failure)) {
                return false;
            }
            const auto &color = appearance.images[indices[0]].description;
            const auto &normal = appearance.images[indices[1]].description;
            const auto &mask = appearance.images[indices[2]].description;
            if (color.dimension != asset::ImageDimension::d2 || color.dxgi_format != 99 ||
                normal.dimension != asset::ImageDimension::d2 || normal.dxgi_format != 98 ||
                mask.dimension != asset::ImageDimension::d2 || (mask.dxgi_format != 71 && mask.dxgi_format != 80)) {
                return unavailable_content(
                    failure, "Frostbite character tinted surface has unverified native texture views");
            }
            prepared = character_tinted_material(key, std::move(*tinted), indices, geometry != nullptr);
        } else if (character_detail) {
            const ShaderResource *global_table;
            std::vector<DepotParameter> global_fields;
            if (!global_parameter_defaults(content, shader_scope, global_table, global_fields, failure)) {
                return false;
            }
            const auto color_override = global_parameter_floats(*global_table, global_fields, 4, 4);
            if (color_override.empty() || color_override.front() != 0.0f) {
                return unavailable_content(failure, "Frostbite character detail surface has a global color override");
            }
            if (character_detail->alpha_metalness) {
                // cb3 byte 292 为零时，5b283a8a 的 %509 采用 Set2 byte 112 的作者零值。
                const auto weather_enabled = global_parameter_floats(*global_table, global_fields, 292, 4);
                if (weather_enabled.empty() || weather_enabled.front() != 0.0f) {
                    return unavailable_content(failure, "Frostbite character detail surface has active weather layers");
                }
            }
            std::array<std::uint32_t, 4> indices;
            if (!images(depot, character_detail->textures, appearance, indices, failure)) {
                return false;
            }
            const auto &color = appearance.images[indices[0]].description;
            const auto &normal = appearance.images[indices[1]].description;
            const auto &layers = appearance.images[indices[2]].description;
            const auto &selector = appearance.images[indices[3]].description;
            if (color.dimension != asset::ImageDimension::d2 || color.dxgi_format != 99 ||
                normal.dimension != asset::ImageDimension::d2 || normal.dxgi_format != 98 ||
                layers.dimension != asset::ImageDimension::d2_array || layers.dxgi_format != 98 ||
                selector.dimension != asset::ImageDimension::d2 || selector.dxgi_format != 71 ||
                std::ranges::any_of(character_detail->slices, [&](auto slice) {
                return slice >= layers.array_layers;
            })) {
                return unavailable_content(failure, "Frostbite character detail surface has unverified texture views");
            }
            prepared = character_detail_material(key, std::move(*character_detail), indices, geometry != nullptr);
        } else if (auto region = character_region_inputs(fields)) {
            const ShaderResource *global_table;
            std::vector<DepotParameter> global_fields;
            if (!character_region_permutation(content, shader_scope, key, failure) ||
                !global_parameter_defaults(content, shader_scope, global_table, global_fields, failure)) {
                return false;
            }
            const auto color_override = global_parameter_floats(*global_table, global_fields, 4, 4);
            if (color_override.empty() || color_override.front() != 0.0f) {
                return unavailable_content(
                    failure, "Frostbite character region surface has a native global color override");
            }
            std::array<std::uint32_t, 3> indices;
            if (!images(depot, region->textures, appearance, indices, failure)) {
                return false;
            }
            const auto &color = appearance.images[indices[0]].description;
            const auto &selector = appearance.images[indices[1]].description;
            const auto &normals = appearance.images[indices[2]].description;
            if (color.dimension != asset::ImageDimension::d2 || color.dxgi_format != 99 ||
                selector.dimension != asset::ImageDimension::d2 || selector.dxgi_format != 71 ||
                normals.dimension != asset::ImageDimension::d2_array || normals.dxgi_format != 98 ||
                std::ranges::any_of(region->slices, [&](auto slice) {
                return slice >= normals.array_layers;
            })) {
                return unavailable_content(
                    failure, "Frostbite character region surface has unverified native texture views");
            }
            prepared = character_region_material(key, std::move(*region), indices, geometry != nullptr);
        } else if (character_nonregional_inputs(fields)) {
            const ShaderResource *global_table;
            std::vector<DepotParameter> global_fields;
            const bool patch_selection = geometry && std::ranges::any_of(patches, [](const auto &patch) {
                return patch.has_value();
            });
            if (!character_region_permutation(content, shader_scope, key, failure, true) ||
                !global_parameter_defaults(content, shader_scope, global_table, global_fields, failure)) {
                return false;
            }
            if (!patch_selection) {
                prepared = character_nonregional_material(key, geometry != nullptr);
            } else {
                prepared = color_material(key,
                    "Frostbite character patch surface",
                    character_patch_surface_algorithm,
                    "Original selected patch colors, gloss and tangent normals use workbench lighting. "
                    "Native anisotropy, frame mip bias, weather, emissive response and directional visibility remain unresolved.");
                auto &instance = *prepared.adaptation->candidates.front().instance;
                std::uint32_t enabled = 0;
                for (std::size_t n = 0; n < patches.size(); ++n) {
                    const auto &patch = patches[n];
                    if (!patch) {
                        continue;
                    }
                    const std::array<View, 2> references{patch->textures[0], patch->textures[1]};
                    std::array<std::uint32_t, 2> indices;
                    if (!images(patch->source, references, appearance, indices, failure, true)) {
                        return false;
                    }
                    const auto &binding = character_patch_bindings[n];
                    const auto &color = appearance.images[indices[0]].description;
                    const auto &normal = appearance.images[indices[1]].description;
                    if (color.dimension != asset::ImageDimension::d2 || normal.dimension != asset::ImageDimension::d2 ||
                        normal.srgb || normal.array_layers != 1 || color.array_layers != 1) {
                        return unavailable_content(
                            failure, "Frostbite patch requires two original 2D images and a linear normal map");
                    }
                    instance.textures.emplace(binding.color_texture, material::TextureRef{indices[0]});
                    instance.textures.emplace(binding.normal_texture, material::TextureRef{indices[1]});
                    prepared.texture_slots.push_back({binding.color_slot, indices[0]});
                    prepared.texture_slots.push_back({binding.normal_slot, indices[1]});
                    enabled |= 1u << n;
                }
                instance.params.emplace("enabled_patches", std::vector<std::uint32_t>{enabled});
            }
        } else if (auto track = stationary_track_inputs(fields)) {
            if (!stationary_track_permutation(content, shader_scope, key, failure)) {
                return false;
            }
            if (geometry && !geometry->section.software_primary_tangent_uv0) {
                return unavailable_content(
                    failure, "Frostbite track requires its original primary UV and tangent frame");
            }
            const ShaderResource *global_table;
            std::vector<DepotParameter> global_fields;
            if (!global_parameter_defaults(content, shader_scope, global_table, global_fields, failure)) {
                return false;
            }
            const auto wetness = parameter_bytes(global_fields, "8bcb8b8cdaca07b74a4fc3a101804fd6", 4);
            if (wetness.empty() || little<std::uint32_t>(wetness, 0) != 0) {
                return unavailable_content(
                    failure, "Frostbite track requires the verified static global wetness default");
            }
            std::array<std::uint32_t, 8> indices;
            if (!images(depot, *track, appearance, indices, failure)) {
                return false;
            }
            constexpr std::array formats{80u, 98u, 98u, 80u, 98u, 98u, 99u, 71u};
            for (std::size_t n = 0; n < indices.size(); ++n) {
                const auto &image = appearance.images[indices[n]].description;
                if (image.dimension != asset::ImageDimension::d2 || image.dxgi_format != formats[n]) {
                    return unavailable_content(
                        failure, "Frostbite track texture views differ from the original binding");
                }
            }
            output.software_primary_uv = true;
            prepared = stationary_track_material(
                key, indices, geometry != nullptr, geometry ? geometry->track_phase : std::nullopt);
        } else if (auto meniscus = eye_meniscus_inputs(fields)) {
            std::uint32_t index;
            if (!eye_meniscus_permutation(content, shader_scope, key, failure) ||
                !images(depot, std::span(&meniscus->wetness, 1), appearance, std::span(&index, 1), failure)) {
                return false;
            }
            prepared = eye_meniscus_material(key, index, std::move(*meniscus));
        } else if (angular_coat) {
            std::array<std::uint32_t, 2> indices;
            if (!images(depot, angular_coat->textures, appearance, indices, failure)) {
                return false;
            }
            output.software_primary_uv = true;
            prepared = angular_coat_material(key, indices, std::move(*angular_coat));
        } else if (auto visor = visor_inputs(fields)) {
            std::uint32_t index;
            if (!visor_permutation(content, shader_scope, key, output.software_primary_uv, failure) ||
                !images(depot, std::span(&visor->smudge, 1), appearance, std::span(&index, 1), failure)) {
                return false;
            }
            prepared = visor_material(key, index, std::move(*visor));
        } else if (auto optic = optic_inputs(fields); geometry && optic) {
            std::uint32_t index;
            if (!optic_permutation(content, shader_scope, key, failure) ||
                !images(depot, std::span(&optic->mask, 1), appearance, std::span(&index, 1), failure)) {
                return false;
            }
            prepared = optic_material(key, index, std::move(*optic));
        } else if (mask_glass) {
            std::array<std::uint32_t, 4> indices;
            if (!images(depot, mask_glass->textures, appearance, indices, failure)) {
                return false;
            }
            for (std::size_t index = 0; index < indices.size(); ++index) {
                const auto &image = appearance.images[indices[index]].description;
                // 原程序只读取 t37.R。来源中车窗用 BC4，武器站玻璃也声明线性 BC7。
                if (image.dimension != asset::ImageDimension::d2 ||
                    (image.dxgi_format != 98 && (index != 3 || image.dxgi_format != 80))) {
                    return unavailable_content(failure,
                        "Frostbite glass transmission requires linear BC7 maps and a linear BC4 or BC7 local mask");
                }
            }
            prepared = mask_glass_material(key, indices, *mask_glass);
            output.palette = std::move(mask_glass->palette);
        } else if (glass) {
            std::array<std::uint32_t, 4> indices;
            const auto first_texture = glass->uses_deposit_response ? 0u : 1u;
            if ((glass->uses_deposit_response && !glass_permutation(content, shader_scope, key, *glass, failure)) ||
                !images(depot,
                    std::span(glass->textures).subspan(first_texture),
                    appearance,
                    std::span(indices).subspan(first_texture),
                    failure)) {
                return false;
            }
            prepared = glass_material(key, indices, *glass);
            if (glass->uses_projected_weather) {
                // PS8b08c855 的 b172 用无符号阈值 2 选择天气多项式输入。
                auto weather = projected_weather_source(fields, 2);
                if (!weather) {
                    return unavailable_content(failure, "Frostbite glass weather has unverified author fields");
                }
                const ShaderResource *table;
                std::vector<DepotParameter> defaults;
                std::array<std::uint32_t, 3> weather_images;
                auto &instance = *prepared.adaptation->candidates.front().instance;
                if (!global_parameter_defaults(content, shader_scope, table, defaults, failure) ||
                    !bind_projected_weather_parameters(*table, defaults, *weather, instance, failure) ||
                    !images(depot, weather->textures, appearance, weather_images, failure, true)) {
                    return false;
                }
                constexpr std::array names{"weather_noise", "weather_mask", "weather_surface"};
                constexpr std::array formats{80u, 71u, 98u};
                for (std::uint32_t n = 0; n < weather_images.size(); ++n) {
                    const auto id = weather_images[n];
                    const auto &view = appearance.images[id].description;
                    if (view.dimension != asset::ImageDimension::d2 || view.dxgi_format != formats[n]) {
                        return unavailable_content(failure, "Frostbite glass weather requires its original views");
                    }
                    instance.textures.emplace(names[n], material::TextureRef{id});
                    prepared.texture_slots.push_back({32 + n, id});
                }
            }
            output.palette = std::move(glass->palette);
        } else if (auto transparent = layered_transparent_inputs(fields); geometry && transparent) {
            std::array<std::uint32_t, 3> indices;
            bool two_sided;
            if (!layered_transparent_permutations(content, shader_scope, key, two_sided, failure) ||
                !images(depot, transparent->textures, appearance, indices, failure)) {
                return false;
            }
            prepared = layered_transparent_material(key, indices, *transparent, two_sided);
            output.palette = std::move(transparent->palette);
        } else if (auto pigment = vehicle_pigment(fields)) {
            if (auto coats = vehicle_coat_inputs(fields)) {
                diagnostics::Failure issue;
                if (pigment_permutation(content, shader_scope, key, issue, true)) {
                    std::vector<float> ground, deposit;
                    auto surface = geometry && geometry->section.software_primary_tangent_uv0 &&
                            !coats->wear_vertex_influence.empty() && !pigment->texture.empty()
                        ? vehicle_coat_surface_inputs(fields)
                        : std::nullopt;
                    const std::array textures{coats->textures[0],
                        coats->textures[1],
                        pigment->texture,
                        surface ? surface->textures[0] : View{},
                        surface ? surface->textures[1] : View{}};
                    std::array<std::uint32_t, 5> indices;
                    const auto count = surface ? 5u : 2u + !pigment->texture.empty();
                    const auto inputs = std::span(indices).first(count);
                    if (!global_coat_colors(content, shader_scope, ground, deposit, failure) ||
                        !images(depot, std::span(textures).first(count), appearance, inputs, failure)) {
                        return false;
                    }
                    const auto &detail = appearance.images[indices[0]].description;
                    const auto &coverage = appearance.images[indices[1]].description;
                    if (detail.dimension != asset::ImageDimension::d2 || detail.dxgi_format != 98 ||
                        coverage.dimension != asset::ImageDimension::d2 || coverage.dxgi_format != 77 ||
                        (count >= 3 &&
                            appearance.images[indices[2]].description.dimension != asset::ImageDimension::d2)) {
                        return unavailable_content(
                            failure, "Frostbite vehicle coats require original BC7 and BC3 textures");
                    }
                    if (surface && std::ranges::any_of(std::span(indices).subspan(3, 2), [&](const auto index) {
                        const auto &description = appearance.images[index].description;
                        return description.dimension != asset::ImageDimension::d2 || description.dxgi_format != 98;
                    })) {
                        return unavailable_content(
                            failure, "Frostbite vehicle coat requires both original BC7 normal images");
                    }
                    prepared = vehicle_coat_material(key,
                        inputs,
                        std::move(pigment->color),
                        std::move(*coats),
                        std::move(surface),
                        std::move(ground),
                        std::move(deposit));
                } else if (issue.code != "unsupported_content") {
                    failure = std::move(issue);
                    return false;
                }
            }
            if (!prepared.adaptation) {
                if (!pigment->texture.empty()) {
                    return unavailable_content(
                        failure, "Frostbite textured vehicle pigment requires its verified original coat contributors");
                }
                if (!pigment_permutation(content, shader_scope, key, failure)) {
                    return false;
                }
                prepared = pigment_material(key, std::move(pigment->color));
            }
        } else if (auto display = console_display_inputs(fields); display) {
            if (!geometry ||
                (!geometry->section.software_primary_tangent_uv0 &&
                    !geometry->section.software_float_position_tangent_uv0) ||
                (!geometry->section.software_material_selector_default &&
                    !geometry->section.software_material_selector_bound)) {
                return unavailable_content(
                    failure, "Frostbite console display requires its original UV0, tangent basis and vertex selector");
            }
            if (geometry->section.software_material_selector_bound) {
                const auto &selectors = geometry->section.vertex_material_selectors;
                if (selectors.size() != geometry->mesh.positions.size() ||
                    std::ranges::any_of(selectors, [](auto value) {
                    return value > 1;
                })) {
                    return unavailable_content(
                        failure, "Frostbite console display has an unverified original face selector");
                }
                if (std::ranges::contains(selectors, 1)) {
                    display->face_normal = parameter_bytes(fields, "76274091c0a7c6e13dd584cc0100afa6", 32);
                    display->face_normal_uv_scale =
                        parameter_floats(parameter_bytes(fields, "dd63d3aa0f2ec3ab4169ab390180b90d", 8));
                    if (display->face_normal.empty() || display->face_normal_uv_scale.empty()) {
                        return unavailable_content(
                            failure, "Frostbite console display lacks its face-selected t33 normal");
                    }
                }
            }
            std::array<std::uint32_t, 2> indices;
            const auto &section = geometry->section;
            const bool shared_half_uv0 = section.software_uv_routes == std::array<std::uint8_t, 2>{0, 0};
            if (!console_display_permutation(content,
                    shader_scope,
                    key,
                    section.software_float_position_tangent_uv0,
                    shared_half_uv0,
                    failure) ||
                !images(depot, display->textures, appearance, indices, failure)) {
                return false;
            }
            const auto &screen_image = appearance.images[indices[0]].description;
            const auto &grid_image = appearance.images[indices[1]].description;
            const auto display_format = screen_image.dxgi_format == 99 ||
                (geometry->section.software_float_position_tangent_uv0 && screen_image.dxgi_format == 71);
            if (screen_image.dimension != asset::ImageDimension::d2 || !display_format ||
                grid_image.dimension != asset::ImageDimension::d2 || grid_image.dxgi_format != 98) {
                return unavailable_content(
                    failure, "Frostbite console display requires a verified display format and its linear BC7 grid");
            }
            std::optional<std::uint32_t> face_normal;
            if (!display->face_normal.empty()) {
                auto &decoded = face_normal.emplace();
                if (!images(depot, std::span(&display->face_normal, 1), appearance, std::span(&decoded, 1), failure)) {
                    return false;
                }
                const auto &normal_image = appearance.images[decoded].description;
                // t33 直接使用原视图的 RG 法线与 A 遮罩。BC5 没有 A 通道，原视图采样返回 1。
                if (normal_image.dimension != asset::ImageDimension::d2 ||
                    (normal_image.dxgi_format != 98 && normal_image.dxgi_format != 83)) {
                    return unavailable_content(
                        failure, "Frostbite console display requires its original linear BC5 or BC7 face normal");
                }
            }
            prepared = console_display_material(key, indices, std::move(*display), face_normal);
        } else if (key == 0x382edc5b45421f1c || key == 0x353efd1e92d784d5) {
            if (!geometry || !geometry->section.software_primary_tangent_uv0) {
                return unavailable_content(failure, "Frostbite opaque surface requires its original vertex basis");
            }
            if (!black_opaque_surface(content, shader_scope, key, fields, failure)) {
                return false;
            }
            prepared = color_material(key,
                "Frostbite black opaque surface",
                "builtin.black_opaque_surface",
                "The original disabled layer and height controls leave black diffuse, middle smoothness and the geometric normal. Native deferred normal filtering and auxiliary outputs remain unresolved.");
        } else if (auto cable_surface = cable_surface_inputs(fields); geometry && cable_surface) {
            if (!geometry->section.software_float_position_normal_uv0) {
                return unavailable_content(
                    failure, "Frostbite cable surface requires the original position, normal and UV0 streams");
            }
            std::array<std::uint32_t, 2> indices;
            if (!cable_surface_permutation(content, shader_scope, key, failure) ||
                !images(depot, cable_surface->textures, appearance, indices, failure)) {
                return false;
            }
            const auto &normal = appearance.images[indices[0]].description;
            const auto &color = appearance.images[indices[1]].description;
            if (normal.dimension != asset::ImageDimension::d2 || normal.dxgi_format != 98 ||
                color.dimension != asset::ImageDimension::d2 || color.dxgi_format != 99) {
                return unavailable_content(
                    failure, "Frostbite cable surface requires original linear and sRGB BC7 textures");
            }
            prepared = cable_surface_material(key, indices, std::move(*cable_surface));
        } else if (auto cable = cable_pigment(fields); !cable.empty()) {
            bool static_surface = false;
            const bool source_layout = geometry && geometry->section.software_float_position_normal;
            if (!cable_permutation(content, shader_scope, key, failure, source_layout ? &static_surface : nullptr)) {
                return false;
            }
            if (static_surface) {
                const auto smoothness =
                    parameter_floats(parameter_bytes(fields, "f9cfe489ff423cb2c1b1a01401803892", 4));
                prepared = uniform_cable_material(key, std::move(cable), smoothness.front());
            } else {
                prepared = cable_material(key, std::move(cable));
            }
        } else if (packed_surface) {
            if (!geometry->section.software_primary_tangent_uv0) {
                return unavailable_content(
                    failure, "Frostbite packed surface requires the original tangent basis and UV0");
            }
            std::array<std::uint32_t, 2> indices;
            if (!images(depot, *packed_surface, appearance, indices, failure, packed_weather)) {
                return false;
            }
            const auto &normal = appearance.images[indices[0]].description;
            const auto &color = appearance.images[indices[1]].description;
            if (normal.dimension != asset::ImageDimension::d2 || normal.dxgi_format != 98 ||
                color.dimension != asset::ImageDimension::d2 || color.dxgi_format != 99) {
                return unavailable_content(
                    failure, "Frostbite packed surface requires original linear and sRGB BC7 images");
            }
            prepared = packed_normal_surface_material(key, indices, packed_weather);
            if (packed_weather) {
                if (!geometry->section.software_layered_uv_routes ||
                    geometry->section.software_layered_uv_routes->back() != 0) {
                    return unavailable_content(failure, "Frostbite packed surface weather requires the original t7 UV");
                }
                auto weather = projected_weather_source(fields);
                if (!weather) {
                    return unavailable_content(
                        failure, "Frostbite packed surface weather has unverified author fields");
                }
                const ShaderResource *table;
                std::vector<DepotParameter> defaults;
                std::array<std::uint32_t, 3> weather_images;
                auto &instance = *prepared.adaptation->candidates.front().instance;
                if (!global_parameter_defaults(content, shader_scope, table, defaults, failure) ||
                    !bind_projected_weather_parameters(*table, defaults, *weather, instance, failure) ||
                    !images(depot, weather->textures, appearance, weather_images, failure, true)) {
                    return false;
                }
                constexpr std::array names{"weather_noise", "weather_mask", "weather_surface"};
                constexpr std::array formats{80u, 71u, 98u};
                for (std::size_t n = 0; n < weather_images.size(); ++n) {
                    const auto id = weather_images[n];
                    const auto &view = appearance.images[id].description;
                    if (view.dimension != asset::ImageDimension::d2 || view.dxgi_format != formats[n]) {
                        return unavailable_content(
                            failure, "Frostbite packed surface weather requires its original views");
                    }
                    instance.textures.emplace(names[n], material::TextureRef{id});
                    prepared.texture_slots.push_back({static_cast<std::uint32_t>(32 + n), id});
                }
            }
        } else if (auto array = palette_array_inputs(fields); geometry && array) {
            std::array<std::uint32_t, 4> indices;
            if (geometry->section.palette_vertex_colors.size() != geometry->mesh.positions.size()) {
                return unavailable_content(
                    failure, "Frostbite palette array requires its original vertex color stream");
            }
            if (!palette_array_permutation(content, shader_scope, key, failure) ||
                !images(depot, array->textures, appearance, indices, failure)) {
                return false;
            }
            prepared = palette_array_material(key, indices, std::move(*array));
        } else if (auto foliage = foliage_inputs(fields); geometry && foliage) {
            std::array<std::uint32_t, 2> indices;
            const auto use_volume = !foliage->volume.empty();
            bool surface_vertices_verified = false;
            if (!foliage_permutations(
                    content, shader_scope, key, geometry->section, failure, use_volume, surface_vertices_verified)) {
                return false;
            }
            const bool uprooted_stump = key == uprooted_stump_foliage_key;
            const bool software_depth_mask = key == foliage_software_card_key || uprooted_stump;
            if (software_depth_mask) {
                const auto depth_key = *geometry->section.depth_key + (key - geometry->section.compiled_key);
                const Source *depth_source;
                std::vector<DepotParameter> depth_fields;
                if (!resolve(geometry->source_bundle, depth_key, depth_source, failure) ||
                    !depot_parameters(depth_source->parameters, depth_fields, failure)) {
                    return false;
                }
                const auto depth_mask = parameter_bytes(depth_fields, "76cbed7c2edee1b03dd584cc010005d4", 32);
                const auto depth_mode = parameter_bytes(depth_fields, "e54189f5c2e9db1c4a4fc3a10180906f", 4);
                if (!geometry->section.software_primary_tangent_uv0 || depth_mode.empty() ||
                    little<std::uint32_t>(depth_mode, 0) || foliage->angle_falloff != 0 ||
                    !std::ranges::equal(depth_mask, foliage->textures[1]) ||
                    (uprooted_stump && foliage->tangent_normal.empty())) {
                    return unavailable_content(
                        failure, "Frostbite foliage card has an unverified depth or vertex input");
                }
                // cb1 +40 影响独立遮蔽法线。t33 主法线和 A 光滑度在该分支仍有效。
                foliage->tangent_normal = parameter_bytes(fields, "e8147f65b84969aa3dd584cc010035ec", 32);
                if (foliage->tangent_normal.empty()) {
                    return unavailable_content(failure, "Frostbite foliage card lacks the original t33 surface");
                }
            }
            // 已核验树桩枝叶的颜色、法线与深度遮罩均使用 SampleBias。
            if (!images(depot, foliage->textures, appearance, indices, failure, uprooted_stump)) {
                return false;
            }
            if (software_depth_mask) {
                const auto &color = appearance.images[indices[0]].description;
                const auto &mask = appearance.images[indices[1]].description;
                if (color.dimension != asset::ImageDimension::d2 || color.dxgi_format != 99 ||
                    mask.dimension != asset::ImageDimension::d2 || mask.dxgi_format != 80) {
                    return unavailable_content(failure, "Frostbite foliage card has an unverified color or mask view");
                }
            }
            std::optional<std::uint32_t> volume;
            std::vector<float> volume_color;
            if (use_volume) {
                const ShaderResource *table;
                std::vector<DepotParameter> defaults;
                if (!global_parameter_defaults(content, shader_scope, table, defaults, failure)) {
                    return false;
                }
                volume_color = global_parameter_floats(*table, defaults, 48, 12);
                if (volume_color.empty()) {
                    return unavailable_content(failure, "Frostbite foliage lacks the original global volume tint");
                }
                auto &volume_image = volume.emplace();
                if (!images(depot, std::span(&foliage->volume, 1), appearance, std::span(&volume_image, 1), failure)) {
                    return false;
                }
                const auto &image = appearance.images[volume_image].description;
                if (image.dimension != asset::ImageDimension::d3 || image.dxgi_format != 28) {
                    return unavailable_content(
                        failure, "Frostbite foliage color variation requires its original UNORM volume");
                }
            }
            std::optional<std::uint32_t> normal;
            if (surface_vertices_verified && geometry->section.software_primary_tangent_uv0 &&
                !foliage->tangent_normal.empty()) {
                auto &normal_image = normal.emplace();
                if (!images(depot,
                        std::span(&foliage->tangent_normal, 1),
                        appearance,
                        std::span(&normal_image, 1),
                        failure,
                        uprooted_stump)) {
                    return false;
                }
                const auto &description = appearance.images[normal_image].description;
                if (description.dimension != asset::ImageDimension::d2 || description.dxgi_format != 98) {
                    return unavailable_content(
                        failure, "Frostbite foliage normal and smoothness require the original linear BC7 texture");
                }
            }
            prepared = foliage_material(key, indices, std::move(*foliage), volume, std::move(volume_color), normal);
        } else if (receiver_normal_decal) {
            if (!geometry->section.software_primary_tangent_uv0) {
                return unavailable_content(
                    failure, "Frostbite receiver decal requires the original software basis and t4 UV");
            }
            std::uint32_t index;
            if (!images(depot, std::span(&receiver_normal_decal->mask, 1), appearance, std::span(&index, 1), failure)) {
                return false;
            }
            const auto &description = appearance.images[index].description;
            if (description.dimension != asset::ImageDimension::d2 ||
                (description.dxgi_format != 98 && description.dxgi_format != 99)) {
                return unavailable_content(failure, "Frostbite receiver decal requires its original BC7 t34 view");
            }
            prepared = receiver_normal_decal_material(key, index, std::move(*receiver_normal_decal));
        } else if (auto decal = decal_inputs(fields)) {
            std::uint32_t index;
            if (!decal_permutation(content, shader_scope, key, fields, *decal, failure) ||
                !images(depot, std::span(&decal->texture, 1), appearance, std::span(&index, 1), failure)) {
                return false;
            }
            std::optional<std::uint32_t> surface_image;
            const bool tangent_uv0 = geometry && geometry->section.software_primary_tangent_uv0;
            if (decal->constant_coverage && geometry && !tangent_uv0) {
                return unavailable_content(failure, "Frostbite mesh decal requires its original tangent basis and UV0");
            }
            if (decal->surface && (tangent_uv0 || decal->constant_coverage)) {
                const auto &surface = *decal->surface;
                auto &decoded = surface_image.emplace();
                if (!images(depot, std::span(&surface.texture, 1), appearance, std::span(&decoded, 1), failure)) {
                    return false;
                }
                const auto &description = appearance.images[decoded].description;
                if (description.dimension != asset::ImageDimension::d2 ||
                    (description.dxgi_format != 98 && (surface.use_normal || description.dxgi_format != 99))) {
                    return unavailable_content(
                        failure, "Frostbite mesh decal has an unverified t34 surface texture view");
                }
            }
            prepared = decal_material(key, index, std::move(*decal), surface_image);
        } else if (woven) {
            std::array<std::uint32_t, woven_registers.size()> indices;
            if (!images(depot, woven->textures, appearance, indices, failure) ||
                !woven_surface_images(appearance, indices, *woven, failure)) {
                return false;
            }
            prepared = woven_surface_material(key, *woven, indices);
        } else if (auto fabric = fabric_inputs(fields); geometry && fabric) {
            std::uint32_t index;
            if (!geometry->fabric_selector || *geometry->fabric_selector >= fabric->size()) {
                return unavailable_content(
                    failure, "Frostbite fabric has no verified authored or default vertex material selection");
            }
            const auto texture = (*fabric)[*geometry->fabric_selector];
            if (!fabric_permutation(content, shader_scope, key, failure) ||
                !images(depot, std::span(&texture, 1), appearance, std::span(&index, 1), failure)) {
                return false;
            }
            prepared = color_texture_material(key,
                index,
                "Frostbite vertex-selected fabric base color",
                "The original texture selected by the vertex stream is viewable. Native fabric layers and surface lighting are unresolved.");
        } else if (auto layered = layered_tint_inputs(fields)) {
            diagnostics::Failure issue;
            if (layered_tint_permutation(content, shader_scope, key, issue)) {
                std::vector<float> ground, deposit;
                std::array<std::uint32_t, 5> indices;
                if (!global_coat_colors(content, shader_scope, ground, deposit, failure) ||
                    !images(depot, layered->textures, appearance, indices, failure)) {
                    return false;
                }
                const auto &detail = appearance.images[indices[0]].description;
                const auto &coverage = appearance.images[indices[1]].description;
                if ((detail.dxgi_format != 98 && detail.dxgi_format != 99) ||
                    (coverage.dxgi_format != 77 && coverage.dxgi_format != 78)) {
                    return unavailable_content(failure, "Frostbite layered tint requires normalized detail alpha");
                }
                prepared =
                    layered_tint_material(key, indices, std::move(*layered), std::move(ground), std::move(deposit));
            } else if (issue.code != "unsupported_content") {
                failure = std::move(issue);
                return false;
            }
        }
        if (!prepared.adaptation) {
            const auto textures = primary_surface_textures(fields);
            if (!textures[1].empty() && !textures[2].empty()) {
                diagnostics::Failure issue;
                std::optional<PrimarySurfaceInputs> primary;
                std::uint32_t first_slot = 45;
                const auto cartridge = textures[0].empty();
                if (cartridge) {
                    if (cartridge_permutation(content, shader_scope, key, issue)) {
                        // cb1 +12 决定原程序是否以热态颜色修改底色和发光输出。
                        const auto heat = parameter_bytes(fields, "cc5b0c34342e5c304a4fc3a101802af2", 4);
                        if (heat.empty() || little<std::uint32_t>(heat, 0) != 0) {
                            return unavailable_content(
                                failure, "Frostbite cartridge uses unverified emissive response");
                        }
                        primary = PrimarySurfaceInputs{{View{}, textures[1], textures[2], View{}}, 0};
                    }
                } else if (vehicle_primary_permutation(content, shader_scope, key, issue)) {
                    primary = vehicle_primary_inputs(fields, textures, geometry != nullptr);
                    if (!primary) {
                        return unavailable_content(
                            failure, "Frostbite vehicle primary surface lacks verified author controls");
                    }
                } else if (issue.code == "unsupported_content" &&
                    weapon_primary_permutation(content, shader_scope, key, first_slot, issue)) {
                    if (first_slot == 41) {
                        const auto projected = parameter_bytes(fields, "249f4ea49a4900634a4fc3a10180f93f", 4);
                        if (projected.empty() || little<std::uint32_t>(projected, 0) != 0) {
                            return unavailable_content(
                                failure, "Frostbite weapon primary surface uses an unverified projected UV branch");
                        }
                    }
                    primary = PrimarySurfaceInputs{{textures[0], textures[1], textures[2], {}}, 0};
                }
                if (!primary && issue.code != "unsupported_content") {
                    failure = std::move(issue);
                    return false;
                }
                if (primary) {
                    const auto vehicle = !cartridge && first_slot == 45;
                    const auto first = cartridge ? 1u : 0u;
                    const auto count = 3u + !primary->textures.back().empty() - first;
                    const auto slots = cartridge ? std::array{34u, 32u, 33u, 36u}
                                                 : std::array{first_slot, first_slot + 1, first_slot + 2, 36u};
                    std::array<std::uint32_t, 4> indices;
                    const auto selected = std::span(indices).subspan(first, count);
                    if (!images(
                            depot, std::span(primary->textures).subspan(first, count), appearance, selected, failure)) {
                        return false;
                    }
                    constexpr std::array bc7_views{98u, 98u, 99u, 99u};
                    constexpr std::array bc3_views{77u, 77u, 78u, 78u};
                    for (std::size_t n = first; n < first + count; ++n) {
                        const auto &image = appearance.images[indices[n]].description;
                        const auto format = image.dxgi_format;
                        const auto original_block_view = format == bc7_views[n] ||
                            (!vehicle && format == bc3_views[n]) || (cartridge && n == 1 && format == 71) ||
                            (vehicle && n == 0 && format == 80);
                        if (image.dimension != asset::ImageDimension::d2 || !original_block_view) {
                            return unavailable_content(failure,
                                std::format(
                                    "Frostbite original primary surface t{} has unverified view {}", slots[n], format));
                        }
                    }
                    prepared =
                        primary_surface_material(key, *primary, selected, slots, !vehicle && geometry != nullptr);
                }
            }
        }
        if (!prepared.adaptation && !character_normals(depot, key, fields, appearance, prepared, failure)) {
            return false;
        }
        return true;
    }

    bool record_section_material_failure(const asset::MeshData &mesh,
        std::string_view mesh_name,
        std::uint64_t base_key,
        std::optional<std::uint64_t> selected_key,
        asset::AppearanceData &appearance,
        diagnostics::Failure issue,
        diagnostics::Failure &failure) {
        if (issue.code != "unsupported_content" && issue.code != "missing_dependency" &&
            issue.code != "ambiguous_dependency") {
            failure = std::move(issue);
            return false;
        }
        auto context = std::format(" [mesh {} section {} base key {:016x}", mesh_name, mesh.surface_index, base_key);
        if (selected_key) {
            context += std::format(", selected key {:016x}", *selected_key);
        }
        context += ']';
        appearance.model_slots.push_back({mesh.material_slot,
            {},
            asset::DataDiagnostic{std::move(issue.code), issue.message + localization::Text(std::move(context))},
            {}});
        return true;
    }

    /** @brief 核对所选编译材质键的原相机深度程序和 t1 位置布局。 */
    static bool verify_camera_depth_section(ContentRead &read,
        const asset::AssetRef &shader_scope,
        const MeshSectionSource &source,
        std::uint64_t key,
        std::optional<bool> &two_sided,
        diagnostics::Failure &failure) {
        if (!source.software_half_position && !source.software_float_position) {
            return true;
        }
        static constexpr NativeResource base[]{
            {"native:frostbite:res:250047b2",
                "expressionshader/permutationshareddata/14639449295505077549",
                "4435ba930f238665ced4c8dd83cb6093847eb6e172b7468532f37ef758d8bbfa"},
            {"native:frostbite:res:7d98f632",
                "expressionshader/inputlayout/10790490814737756689",
                "b9eba8f61a0e00a64051a0c3b6c207ba36f186968a8dffe80ad92eca2485a9e2"},
            {"native:frostbite:res:0e2b02f7",
                "shaders/bytecode/b5fcac6a-938e-6975-225c-7465f1c5a309",
                "0864ca688a08653f7a1c3fa56db8abceecf6fa3370f9e8726ff2b4e7267720d0"},
        };
        static constexpr NativeResource float_position[]{
            base[0],
            base[1],
            {"native:frostbite:res:0e2b02f7",
                "shaders/bytecode/79863f52-dd9c-1cd1-8e87-e8ac132486d8",
                "cde413d036e964ada126e33ddcbab05e4598dbb0c4c8f3c7cd25d91842cf46c5"},
        };
        static constexpr NativeResource alternate_float_position[]{
            base[0],
            {"native:frostbite:res:7d98f632",
                "expressionshader/inputlayout/10790490814152037246",
                "b5e7761cd07fe191838c1a07af25df90f047c0a9449cf37fd2a3501326d58257"},
            {"native:frostbite:res:0e2b02f7",
                "shaders/bytecode/9d174d50-50da-a884-912c-0e1ee98de1de",
                "41006d11bcf2d36eafd7f192b0f6c117733fd13505da0f77601dcd5cfa52c29a"},
        };
        static constexpr NativePermutation float_terminals[]{
            {0x8858afdc178cb93c,
                "cb48c0b0b0d2cf783c9f9c37ed04436a47eff889e59038c68f3ff536e5f3c744",
                float_position,
                false},
            {0xbc9322be68df9b5a,
                "557a33e0f7a15b5ece1a3e2707c49443f8fddbe97496f083123c186025bbdc40",
                alternate_float_position,
                false},
        };
        static constexpr NativeResource alternate[]{
            base[0],
            {"native:frostbite:res:7d98f632",
                "expressionshader/inputlayout/10790490810940753572",
                "bcf4f350fb29f00d93d845f290a770d128342713c8bd59696dc14037031adf89"},
            {"native:frostbite:res:0e2b02f7",
                "shaders/bytecode/91e33fc1-e2f2-e585-dc9a-0071d4a1a603",
                "27d0e702d434b3fdc5e9a72f7f8ecada52571acf8f43b1f5ced18aa402c2b88b"},
        };
        static constexpr NativeResource double_sided[]{
            {"native:frostbite:res:250047b2",
                "expressionshader/permutationshareddata/17597144558802665544",
                "e205bc3a5c3cad855b623879c01e92f87f49e1c15115cbf34b08d702464d8b96"},
            alternate[1],
            alternate[2]};
        static constexpr NativeResource mirrored_base[]{
            {"native:frostbite:res:250047b2",
                "expressionshader/permutationshareddata/14249934573960009848",
                "255e9f8d4fb867227719ea49cb070ba7325ba58e04be7a1707111c8a03e70b05"},
            base[1],
            base[2]};
        static constexpr NativeResource mirrored_alternate[]{mirrored_base[0], alternate[1], alternate[2]};
        static constexpr NativeResource mirrored_double_sided[]{
            {"native:frostbite:res:250047b2",
                "expressionshader/permutationshareddata/12429028449146552308",
                "e6112015ae7092899d75c138f1e9cafd4436605ee71c166f9c12b03646a935df"},
            double_sided[1],
            double_sided[2]};
        static constexpr NativeResource bindings[]{
            {"native:frostbite:res:a19b025d",
                "expressionshader/bindingset/873635316803841787",
                "7ad35c8a0b46540fcb5d21d3f72d8b030b13022b774a31629d2e14eed75b1471"},
            {"native:frostbite:res:a19b025d",
                "expressionshader/bindingset/3145314611154297880",
                "9ee54338c915b4f9b8ce84649183bfc26ff8cd99c3c016b6c5e27c68d571dbe3"},
        };
        static constexpr NativePermutation variants[]{
            {0x0cbbd6d4dcbc48cb, "2cb9529d6e4fa81a8cb4b402009d0ac6b6ae896bb8ad7929a1c03ba9b8b68287", base, false},
            {0x822c14aa86da478c, "0db9f4f6600b9bb345547a094e8b4c3a3627863d123942e5f929cd56a60a8bf0", alternate, false},
            {0x228a4586491cfdb1,
                "33d4812b88355cfc822e5331a673d80cbb852a5399e3fc5973136f1fa80af332",
                double_sided,
                true},
            {0x35863579e974fc0e,
                "557640389fab871a39966a86bebb0632f710028203f010d9e987d69368ded2f5",
                mirrored_base,
                false},
            {0x2d26d3a991ffe596,
                "8554f35d7a7c3c2d9f436ebc641c08b27a5580eb857656339da701bddd64eb2e",
                mirrored_alternate,
                false},
            {0x79adba24de1706ba,
                "b9c220c19e334a47f4ae1fbaa004d0499e9e1e7ffd0812bdadb399cffcb2802e",
                mirrored_double_sided,
                true},
        };
        static constexpr ShaderMirrorPair mirror_pairs[]{
            {0x0cbbd6d4dcbc48cb, 0x35863579e974fc0e},
            {0x822c14aa86da478c, 0x2d26d3a991ffe596},
            {0x228a4586491cfdb1, 0x79adba24de1706ba},
        };
        bool matched = false;
        const auto candidates = source.software_half_position ? std::span<const NativePermutation>{variants}
                                                              : std::span<const NativePermutation>{float_terminals};
        // 原 t1 的 Half4 与 Float3 分别由已核对的 VS 读取。两者只输出 SV_Position。
        // 正负放置沿原 Mesh:MirroredTransform 的布尔分支使用相同位置程序。
        return verified_program(read,
            shader_scope,
            key,
            0x2a1db9163b2990d9,
            candidates,
            bindings,
            failure,
            0,
            &two_sided,
            &matched,
            nullptr,
            mirror_pairs);
    }

    static bool unavailable_source_program(const diagnostics::Failure &failure) {
        return failure.code == "unsupported_content" || failure.code == "missing_dependency" ||
            failure.code == "ambiguous_dependency";
    }

    bool bind_auxiliary_section(ContentRead &read,
        const asset::AssetRef &shader_scope,
        const asset::MeshData &mesh,
        const MeshSectionSource &source,
        std::uint64_t key,
        std::uint32_t mesh_index,
        asset::AppearanceData &appearance,
        diagnostics::Failure &failure,
        bool keep_inactive) {
        constexpr std::string_view depth_algorithm = "builtin.position_depth";
        std::optional<bool> two_sided;
        if (source.depth && !source.surface) {
            diagnostics::Failure issue;
            if (!verify_camera_depth_section(read, shader_scope, source, key, two_sided, issue) &&
                (!keep_inactive || !unavailable_source_program(issue))) {
                failure = std::move(issue);
                return false;
            }
        }
        if (!two_sided.has_value() && !keep_inactive) {
            return unavailable_content(failure, "Frostbite depth section has no verified original raster program");
        }
        const auto algorithm = two_sided.has_value() ? depth_algorithm : inactive_surface_algorithm;
        auto material = two_sided.has_value()
            ? color_material(key,
                  "Frostbite camera depth section",
                  algorithm,
                  "The source geometry executes the original camera depth raster settings. Original stencil updates "
                  "and the separate shadow technique remain unresolved.")
            : color_material(key, "Frostbite auxiliary mesh section", algorithm, {});
        if (two_sided.has_value()) {
            material.adaptation->candidates.front().instance->state.two_sided = *two_sided;
        }
        const auto index = static_cast<std::uint32_t>(appearance.materials.size());
        appearance.materials.push_back(std::move(material));
        asset::MaterialVertexPreparation vertex;
        vertex.mesh_index = mesh_index;
        vertex.algorithm = algorithm;
        vertex.inputs = material::default_vertex_inputs();
        vertex.selected = true;
        appearance.model_slots.push_back({mesh.material_slot, index, {}, {std::move(vertex)}});
        return true;
    }

    bool BundleMaterials::character_patches(std::span<const std::string> uris, diagnostics::Failure &failure) {
        std::array<std::optional<CharacterPatch>, 4> result;
        for (const auto &uri : uris) {
            Body source;
            Ebx ebx;
            if (!content.named_body(shader_scope, {model_bundle_type}, uri, source, failure) ||
                !ebx.parse(source.bytes, failure)) {
                return false;
            }
            if (ebx.objects.empty() || ebx.type(ebx.object(0)) != "ce02ce54721d0cac107ee516dbe1e749" ||
                ebx.signature(ebx.object(0)) != "79e3c67e") {
                return unavailable_content(failure, "Frostbite patch bundle has an unverified root layout");
            }
            std::size_t container;
            if (!ebx.internal(ebx.object(0) + 32, container, failure)) {
                return false;
            }
            if (ebx.type(container) != "f0e74e9e74d275c476f65cee1c2e547d" || ebx.signature(container) != "7301b133") {
                return unavailable_content(failure, "Frostbite patch bundle has an unverified container layout");
            }
            View members;
            if (!ebx.array(container + 104, 8, members, failure)) {
                return false;
            }
            if (members.size() != 8) {
                return unavailable_content(failure, "Frostbite patch bundle must declare one material override group");
            }
            std::size_t group;
            if (!ebx.internal(members.data() - ebx.bytes.data(), group, failure)) {
                return false;
            }
            if (ebx.type(group) != "8272b7e258d1aaf635095b3c0c183d47" || ebx.signature(group) != "5ec91bdf") {
                return unavailable_content(failure, "Frostbite patch bundle has an unverified material override group");
            }
            View records;
            if (!ebx.array(group + 24, 8, records, failure)) {
                return false;
            }
            if (records.size() != 24) {
                return unavailable_content(
                    failure, "Frostbite patch group must declare an enable field and two textures");
            }
            std::map<std::string, View, std::less<>> fields;
            std::string enabled;
            const auto data = ebx.bytes.first(ebx.data_end);
            for (std::size_t offset = 0; offset < records.size(); offset += 8) {
                std::size_t record;
                if (!ebx.internal(records.data() - ebx.bytes.data() + offset, record, failure)) {
                    return false;
                }
                if (ebx.type(record) != "88f6e246dc6343da17aa167dada0e9ea" || ebx.signature(record) != "cc563b4d" ||
                    !contains(data, record, 56) || !ebx.registered(ebx.type_offsets, record + 24)) {
                    return unavailable_content(failure, "Frostbite patch override has an unverified value layout");
                }
                const auto type = little<std::uint32_t>(data, record + 24);
                const auto relative = std::bit_cast<std::int32_t>(little<std::uint32_t>(data, record + 32));
                const auto target = static_cast<std::int64_t>(record + 32) + relative;
                constexpr std::uint32_t boolean = 0x80000140, texture = 0x12;
                if (type != boolean && type != texture) {
                    return unavailable_content(failure, "Frostbite patch group has an unverified override type");
                }
                const auto wire_type = type == boolean ? 320u : 96u;
                bool boxed = false;
                for (std::size_t at = 0; at < ebx.boxes.size(); at += 16) {
                    if (32ll + little<std::uint32_t>(ebx.boxes, at) == target &&
                        little<std::uint32_t>(ebx.boxes, at + 4) == 1 &&
                        little<std::uint32_t>(ebx.boxes, at + 8) == 0x1a2be97e &&
                        little<std::uint16_t>(ebx.boxes, at + 12) == wire_type &&
                        little<std::uint16_t>(ebx.boxes, at + 14) == 0xffff) {
                        boxed = true;
                        break;
                    }
                }
                if (target < 32 || !contains(data, target, 8) || !boxed) {
                    return invalid_content(failure, "Frostbite patch override has no matching EBXX value");
                }
                auto header = hex_bytes(data.subspan(record + 40, 16));
                if (type == boolean && enabled.empty() && data[target] == 1) {
                    enabled = std::move(header);
                } else if (type == texture) {
                    View identity;
                    if (!ebx.external(static_cast<std::size_t>(target), identity, failure)) {
                        return false;
                    }
                    if (!fields.emplace(std::move(header), identity).second) {
                        return invalid_content(failure, "Frostbite patch group repeats a texture override");
                    }
                } else {
                    return unavailable_content(failure, "Frostbite patch group has an unverified override value");
                }
            }
            const auto binding = std::ranges::find(character_patch_bindings, enabled, &CharacterPatchBinding::enabled);
            if (binding == std::end(character_patch_bindings) || !fields.contains(binding->color) ||
                !fields.contains(binding->normal)) {
                return unavailable_content(
                    failure, "Frostbite patch parameters do not match a known original category");
            }
            auto &patch = result[binding - std::begin(character_patch_bindings)];
            if (patch) {
                failure = {
                    "scene_variant_unavailable", "Only one original patch bundle may select each patch category"};
                return false;
            }
            patch.emplace();
            patch->source = std::move(source.ref);
            const std::array images{fields.find(binding->color)->second, fields.find(binding->normal)->second};
            for (std::size_t n = 0; n < images.size(); ++n) {
                // EFIX 保存文件 GUID 在前，材质图像合同保存导出 GUID 在前。
                std::ranges::copy(images[n].last(16), patch->textures[n].begin());
                std::ranges::copy(images[n].first(16), patch->textures[n].begin() + 16);
            }
        }
        patches = std::move(result);
        return true;
    }

    bool BundleMaterials::bind(const asset::AssetRef &root,
        const asset::AssetRef &owner,
        std::uint64_t key,
        const MeshSectionSource &section,
        std::uint32_t mesh_index,
        const asset::MeshData &mesh,
        asset::AppearanceData &appearance,
        diagnostics::Failure &failure,
        TrackMaterialPhase *track_phase) {
        if (section.depth && !section.surface) {
            return bind_auxiliary_section(
                content, shader_scope, mesh, section, key, mesh_index, appearance, failure, false);
        }
        if (!mesh.uvs) {
            return unavailable_content(
                failure, "Frostbite authored base color requires the source primary texture coordinates");
        }
        Bundle *source;
        if (!bundle(root, source, failure)) {
            return false;
        }
        if (!source->entries.contains(key) && !bundle(owner, source, failure)) {
            return false;
        }
        const Source *compiled;
        if (!resolve(*source, key, compiled, failure)) {
            return false;
        }
        const auto depth_key =
            section.depth_key ? std::optional{*section.depth_key + (key - section.compiled_key)} : std::nullopt;
        // 织物顶点程序读取 t16 的低八位。软件声明显式缺流时，原生提供方使用零初始化的默认缓冲。
        const auto fabric_selector =
            section.software_material_selector_default ? std::optional<std::uint8_t>{0} : section.material_selector;
        const auto phase = track_phase ? std::optional{track_phase->value} : std::nullopt;
        const auto material_key = std::tuple{key,
            fabric_selector,
            depth_key,
            section.lod,
            section.software_half_position_uv0,
            section.software_primary_tangent_uv0,
            section.software_float_position_normal_uv0,
            section.software_explicit_tangent_frame,
            section.software_float_position_tangent_uv0,
            section.software_part_streams[9],
            section.software_layered_uv_routes.has_value() &&
                (section.software_material_selector_bound || section.software_material_selector_default),
            phase};
        auto material = source->materials.find(material_key);
        if (material == source->materials.end()) {
            const auto &depot = source->bodies[compiled->body].ref;
            std::vector<DepotParameter> fields;
            if (!depot_parameters(compiled->parameters, fields, failure)) {
                return false;
            }
            ProgramPreparation program;
            const MeshContext geometry{section, *source, mesh, fabric_selector, phase};
            if (!prepare_program(depot, key, fields, &geometry, appearance, program, failure)) {
                return false;
            }
            auto &prepared = program.material;
            if (!prepared.adaptation) {
                View ids;
                bool vista;
                std::uint32_t index;
                if (!placement_base_color(content, shader_scope, key, fields, ids, vista, failure) ||
                    !images(depot, std::span(&ids, 1), appearance, std::span(&index, 1), failure)) {
                    return false;
                }
                prepared = base_color_material(key, index, vista);
            }
            material = source->materials
                           .emplace(material_key,
                               PreparedMaterial{static_cast<std::uint32_t>(appearance.materials.size()),
                                   std::move(program.palette),
                                   program.software_primary_uv,
                                   program.software_float_primary_uv})
                           .first;
            appearance.materials.push_back(std::move(prepared));
        }
        asset::MaterialVertexPreparation vertex;
        vertex.mesh_index = mesh_index;
        const auto &prepared = material->second;
        const auto &instance = *appearance.materials.at(prepared.index).adaptation->candidates.front().instance;
        const auto phase_applied = track_phase && instance.params.contains("paint_v_shift");
        vertex.algorithm = instance.algorithm;
        material::VertexMaterialInputs inputs;
        std::size_t unavailable_detail_triangles = 0;
        if (prepared.software_primary_uv && (!section.software_uv_routes || section.software_uv_routes->front() != 0)) {
            return unavailable_content(failure, "Frostbite material has an unverified original software UV0 binding");
        }
        if (prepared.software_float_primary_uv &&
            (!section.software_float_uv_routes || section.software_float_uv_routes->front() != 0)) {
            return unavailable_content(
                failure, "Frostbite detailed hair has an unverified original Float2 UV0 binding");
        }
        const auto &software_routes =
            vertex.algorithm == eye_algorithm ? section.software_float_uv_routes : section.software_uv_routes;
        const auto reference_character_surface = vertex.algorithm == character_region_surface_algorithm ||
            vertex.algorithm == character_nonregional_surface_algorithm ||
            vertex.algorithm == character_patch_surface_algorithm ||
            vertex.algorithm == character_tinted_surface_algorithm ||
            vertex.algorithm == character_detail_surface_algorithm;
        const auto character_texture_coordinates = reference_character_surface &&
            vertex.algorithm != character_nonregional_surface_algorithm &&
            vertex.algorithm != character_patch_surface_algorithm;
        const bool glass_weather = vertex.algorithm == glass_algorithm && instance.params.contains("weather_enabled");
        const bool alpha_metalness_detail =
            vertex.algorithm == character_detail_surface_algorithm && instance.params.contains("metalness_from_alpha");
        if (vertex.algorithm == character_patch_surface_algorithm) {
            // 84689a1a/283eaec5 的已核验 VS 均从 t10 数组索引 3 和 8 读取 Half2 和 Color0。
            if (!section.software_uv_routes || section.software_uv_routes->front() != 0 ||
                section.software_patch_color_blue.size() != mesh.positions.size()) {
                return unavailable_content(
                    failure, "Frostbite patch requires the original t13 UV and t18 vertex color");
            }
            auto &colors = inputs.colors.emplace<std::vector<asset::Vec4>>();
            colors.reserve(section.software_patch_color_blue.size());
            for (const auto blue : section.software_patch_color_blue) {
                colors.push_back({0.0f, 0.0f, float(blue) / 255.0f, 1.0f});
            }
        } else if (alpha_metalness_detail) {
            // 98ab57b7/b3f42b96 通过 t6 与 t7 准备 TEXCOORD3 的主图和细节坐标。
            if (!section.software_layered_uv_routes || !mesh.uvs) {
                return unavailable_content(
                    failure, "Frostbite character detail surface lacks its original t6 and t7 UVs");
            }
            const std::array sources{
                &*mesh.uvs, &section.second_uv, &section.additional_uv[0], &section.additional_uv[1]};
            const auto &routes = *section.software_layered_uv_routes;
            inputs.texcoords = {*sources[routes[2]], *sources[routes[3]]};
        } else if (glass_weather) {
            if (!section.software_primary_tangent_uv0 || !section.software_layered_uv_routes || !mesh.uvs) {
                return unavailable_content(
                    failure, "Frostbite glass weather requires the original basis and t4, t5 and t7 UVs");
            }
            const std::array sources{
                &*mesh.uvs, &section.second_uv, &section.additional_uv[0], &section.additional_uv[1]};
            const auto routes = *section.software_layered_uv_routes;
            inputs.texcoords = {*sources[routes[0]], *sources[routes[1]], *sources[routes[3]]};
        } else if (vertex.algorithm == layered_transparent_algorithm ||
            vertex.algorithm == character_normals_algorithm || character_texture_coordinates ||
            vertex.algorithm == optic_algorithm || vertex.algorithm == mask_glass_algorithm ||
            vertex.algorithm == primary_surface_algorithm || vertex.algorithm == woven_surface_algorithm ||
            vertex.algorithm == layered_tiling_surface_algorithm ||
            (vertex.algorithm == window_algorithm && instance.params.contains("independent_mask")) ||
            (vertex.algorithm == eye_algorithm && software_routes) ||
            (vertex.algorithm == glass_algorithm &&
                (software_routes || instance.params.contains("deposit_response")))) {
            // 原生 t4 与 t5 在不同区段可共享同一段 Half2 UV。
            if (!software_routes || !mesh.uvs) {
                return unavailable_content(
                    failure, "Frostbite material has unverified original software vertex UV bindings");
            }
            const std::array sources{
                &*mesh.uvs, &section.second_uv, &section.additional_uv[0], &section.additional_uv[1]};
            const auto [first, second] = *software_routes;
            inputs.texcoords = {*sources[first], *sources[second]};
        } else if (vertex.algorithm == terrain_detail_receiver_algorithm ||
            vertex.algorithm == terrain_detail_above_ground_algorithm) {
            if (!section.software_layered_uv_routes || !mesh.uvs || !mesh.normals || !mesh.tangents) {
                return unavailable_content(failure, "Frostbite terrain detail lacks original UV or tangent streams");
            }
            const std::array sources{
                &*mesh.uvs, &section.second_uv, &section.additional_uv[0], &section.additional_uv[1]};
            const auto &routes = *section.software_layered_uv_routes;
            inputs.texcoords = {*sources[routes[0]], *sources[routes[1]]};
        } else if (vertex.algorithm == layered_mapped_surface_algorithm ||
            vertex.algorithm == face_masked_surface_algorithm ||
            vertex.algorithm == vehicle_weathered_surface_algorithm ||
            vertex.algorithm == regional_detail_surface_algorithm) {
            if (!section.software_layered_uv_routes || !mesh.uvs || !mesh.normals || !mesh.tangents) {
                return unavailable_content(failure, "Frostbite material lacks its original UV or tangent streams");
            }
            const std::array sources{
                &*mesh.uvs, &section.second_uv, &section.additional_uv[0], &section.additional_uv[1]};
            for (const auto channel : *section.software_layered_uv_routes) {
                inputs.texcoords.push_back(*sources[channel]);
            }
            auto &detail_uv = inputs.texcoords[3];
            const auto unavailable_detail_uv = [](const asset::Vec2 &uv) {
                return !std::isfinite(uv[0]) || !std::isfinite(uv[1]);
            };
            if (vertex.algorithm == regional_detail_surface_algorithm &&
                std::ranges::any_of(detail_uv, unavailable_detail_uv)) {
                return unavailable_content(
                    failure, "Frostbite material has non-finite coordinates in the original t7 detail UV stream");
            }
            if (vertex.algorithm == vehicle_weathered_surface_algorithm) {
                if (detail_uv.size() != mesh.positions.size()) {
                    return unavailable_content(
                        failure, "Frostbite vehicle weathering lacks the complete original t7 detail UV stream");
                }
                if (std::ranges::any_of(detail_uv, unavailable_detail_uv)) {
                    // 只隔离三角形三个角全都不可采样的来源面，预览蓝分量在该面上为常数。
                    for (const auto &triangle : mesh.triangles) {
                        const auto missing = unavailable_detail_uv(detail_uv[triangle[0]]);
                        if (missing != unavailable_detail_uv(detail_uv[triangle[1]]) ||
                            missing != unavailable_detail_uv(detail_uv[triangle[2]])) {
                            return unavailable_content(failure,
                                "Frostbite material has non-finite coordinates on part of an original t7 triangle");
                        }
                        unavailable_detail_triangles += missing;
                    }
                    if (unavailable_detail_triangles == mesh.triangles.size()) {
                        return unavailable_content(failure,
                            "Frostbite material has non-finite coordinates in the original t7 detail UV stream");
                    }
                }
                const auto original_selector =
                    section.software_material_selector_bound && flat_material_selectors(section, mesh);
                if (section.software_coat_color.size() != mesh.positions.size() ||
                    (!original_selector && !section.software_material_selector_default)) {
                    return unavailable_content(
                        failure, "Frostbite vehicle weathering requires original t9 and t15 vertex values");
                }
                auto &colors = inputs.colors.emplace<std::vector<asset::Vec4>>();
                colors.reserve(mesh.positions.size());
                for (std::size_t index = 0; index < mesh.positions.size(); ++index) {
                    const auto [red, alpha] = section.software_coat_color[index];
                    const bool metal_face = original_selector && section.vertex_material_selectors[index] == 1u;
                    const auto missing = unavailable_detail_uv(detail_uv[index]);
                    if (missing) {
                        // 诊断分支不采样此坐标，原始资产及网格输入保留原 Half 字节。
                        detail_uv[index] = {};
                    }
                    colors.push_back(
                        {float(red) / 255.0f, metal_face ? 1.0f : 0.0f, missing ? 1.0f : 0.0f, float(alpha) / 255.0f});
                }
            } else if (vertex.algorithm == regional_detail_surface_algorithm) {
                if (std::get<std::vector<float>>(instance.params.at("surface_controls"))[2] != 0.0f) {
                    if (section.software_coat_color.size() != mesh.positions.size()) {
                        return unavailable_content(
                            failure, "Frostbite regional detail requires the original t9 alpha for wear");
                    }
                    auto &colors = inputs.colors.emplace<std::vector<asset::Vec4>>();
                    colors.reserve(mesh.positions.size());
                    for (const auto color : section.software_coat_color) {
                        colors.push_back({0.0f, 0.0f, 0.0f, float(color[1]) / 255.0f});
                    }
                }
            }
        } else if (vertex.algorithm == eye_algorithm || vertex.algorithm == glass_algorithm) {
            if (!mesh.uvs || section.second_uv.empty()) {
                return unavailable_content(
                    failure, "Frostbite material requires its original secondary texture coordinates");
            }
            inputs.texcoords = {*mesh.uvs, section.second_uv};
        }
        if (vertex.algorithm == teeth_algorithm || vertex.algorithm == face_skin_algorithm ||
            (vertex.algorithm == hair_algorithm && instance.params.contains("primary_strand_light"))) {
            if (!section.software_explicit_tangent_frame ||
                std::ranges::any_of(section.posed_surface_basis, [&](const auto &column) {
                return column.size() != mesh.positions.size();
            })) {
                return unavailable_content(
                    failure, "Frostbite material requires three verified original tangent directions");
            }
            inputs.normal_transforms.assign(section.posed_surface_basis.begin(), section.posed_surface_basis.end());
        }
        if (reference_character_surface) {
            // 原生程序在各自已核验的局部高度范围使用作者静态遮罩和参考切线方向。
            const auto minimum_height = vertex.algorithm == character_tinted_surface_algorithm ? 1.0f : 0.0f;
            if (section.software_position_y.size() != mesh.positions.size() ||
                std::ranges::any_of(section.software_position_y,
                    [minimum_height](float height) {
                return !(height >= minimum_height);
            }) ||
                std::ranges::any_of(section.posed_surface_basis, [&](const auto &column) {
                return column.size() != mesh.positions.size();
            })) {
                return unavailable_content(failure,
                    "Frostbite character surface requires its original reference tangent frame and local height");
            }
            inputs.normal_transforms.assign(section.posed_surface_basis.begin(), section.posed_surface_basis.end());
        }
        if (vertex.algorithm == primary_surface_algorithm && instance.params.contains("use_posed_basis")) {
            if (std::ranges::any_of(section.posed_surface_basis, [&](const auto &column) {
                return column.size() != mesh.positions.size();
            })) {
                return unavailable_content(failure, "Frostbite weapon material lacks its original posed tangent frame");
            }
            inputs.normal_transforms.assign(section.posed_surface_basis.begin(), section.posed_surface_basis.end());
        } else if ((vertex.algorithm == character_normals_algorithm || vertex.algorithm == primary_surface_algorithm ||
                       vertex.algorithm == woven_surface_algorithm ||
                       vertex.algorithm == packed_tiled_surface_algorithm ||
                       vertex.algorithm == layered_tiling_surface_algorithm) &&
            (!mesh.normals || !mesh.tangents)) {
            return unavailable_content(failure, "Frostbite material requires the original tangent frame");
        }
        if (vertex.algorithm == woven_surface_algorithm &&
            !woven_surface_vertex_inputs(section, mesh, inputs, failure)) {
            return false;
        }
        if (vertex.algorithm == face_masked_surface_algorithm ||
            (vertex.algorithm == console_display_algorithm && instance.textures.contains("face_normal"))) {
            // TEXCOORD15.x 来自 t15 低字节。选择值 1 的整面走原生替换路径。
            const auto &selectors = section.vertex_material_selectors;
            if (!section.software_material_selector_bound || selectors.size() != mesh.positions.size() ||
                std::ranges::any_of(mesh.triangles, [&](const auto &triangle) {
                const auto face = selectors[triangle[0]] == 1u;
                return face != (selectors[triangle[1]] == 1u) || face != (selectors[triangle[2]] == 1u);
            })) {
                return unavailable_content(
                    failure, "Frostbite material requires a single original face selector per triangle");
            }
            auto &colors = inputs.colors.emplace<std::vector<asset::Vec4>>();
            colors.reserve(selectors.size());
            for (const auto selector : selectors) {
                colors.push_back({selector == 1u ? 1.f : 0.f, 0.f, 0.f, 1.f});
            }
        }
        if (vertex.algorithm == terrain_backdrop_foliage_algorithm && instance.params.contains("vertex_ao_bias")) {
            if (section.software_primary_color_alpha.size() != mesh.positions.size()) {
                return unavailable_content(
                    failure, "Frostbite tinted vegetation requires its original t8 vertex alpha");
            }
            auto &colors = inputs.colors.emplace<std::vector<asset::Vec4>>();
            colors.reserve(section.software_primary_color_alpha.size());
            for (const auto alpha : section.software_primary_color_alpha) {
                colors.push_back({0.0f, 0.0f, 0.0f, float(alpha) / 255.0f});
            }
        }
        if (vertex.algorithm == primary_surface_algorithm && instance.textures.contains("decal")) {
            if (section.software_uv2_color_blue.size() != mesh.positions.size() ||
                section.additional_uv[0].size() != mesh.positions.size()) {
                return unavailable_content(failure, "Frostbite vehicle decal requires original t10 UV2 and t13 color");
            }
            inputs.texcoords.push_back(section.additional_uv[0]);
            auto &colors = inputs.colors.emplace<std::vector<asset::Vec4>>();
            colors.reserve(section.software_uv2_color_blue.size());
            for (const auto blue : section.software_uv2_color_blue) {
                colors.push_back({0.0f, 0.0f, float(blue) / 255.0f, 0.0f});
            }
        }
        if (vertex.algorithm == angular_coat_algorithm && !mesh.normals) {
            return unavailable_content(failure, "Frostbite angular coat requires the original normal stream");
        }
        if (vertex.algorithm == mask_glass_algorithm) {
            if (!mesh.normals || section.software_position_y.size() != mesh.positions.size()) {
                return unavailable_content(
                    failure, "Frostbite glass transmission requires the original normal and local Half4 position");
            }
            auto &height = inputs.texcoords.emplace_back();
            height.reserve(section.software_position_y.size());
            for (const auto value : section.software_position_y) {
                height.push_back({value, 0.0f});
            }
        }
        if (vertex.algorithm == glass_algorithm && (!mesh.normals || !mesh.tangents)) {
            return unavailable_content(failure, "Frostbite glass requires the original tangent frame");
        }
        // 固定排列的 t15 从声明索引 14 取低字节。负流使用原始零缓冲，绑定表保留越界零读取。
        const auto default_glass_selector =
            vertex.algorithm == mask_glass_algorithm && section.software_material_selector_default;
        if ((vertex.algorithm == vertex_emission_algorithm || vertex.algorithm == textured_emission_algorithm ||
                ((vertex.algorithm == mask_glass_algorithm || vertex.algorithm == layered_transparent_algorithm) &&
                    !prepared.palette.empty())) &&
            !section.software_material_selector_bound && !default_glass_selector) {
            return unavailable_content(failure, "Frostbite material requires its original software color selector");
        }
        if (!prepared.palette.empty()) {
            auto &colors = inputs.colors.emplace<std::vector<asset::Vec4>>();
            if (default_glass_selector) {
                colors.assign(mesh.positions.size(), prepared.palette.front());
            } else {
                const auto &selectors = section.vertex_material_selectors;
                if (!flat_material_selectors(section, mesh)) {
                    return unavailable_content(
                        failure, "Frostbite material palette requires a single original selector per triangle");
                }
                colors.reserve(selectors.size());
                for (const auto selector : selectors) {
                    colors.push_back(prepared.palette[(std::min)(std::size_t{selector}, prepared.palette.size() - 1)]);
                }
            }
        }
        if (vertex.algorithm == glass_algorithm && instance.params.contains("vertex_alpha_tint")) {
            // 34878b2d 将软件 t9 的高字节传为 TEXCOORD2.w，独立于 t15 调色表索引。
            if (section.software_coat_color.size() != mesh.positions.size()) {
                return unavailable_content(failure, "Frostbite glass requires its original t9 vertex alpha");
            }
            if (prepared.palette.empty()) {
                inputs.colors.emplace<std::vector<asset::Vec4>>(mesh.positions.size(), asset::Vec4{});
            }
            auto &colors = std::get<std::vector<asset::Vec4>>(inputs.colors);
            for (std::size_t index = 0; index < colors.size(); ++index) {
                colors[index][3] = static_cast<float>(section.software_coat_color[index][1]) / 255.0f;
            }
        }
        if (vertex.algorithm == palette_array_algorithm) {
            if (section.palette_vertex_colors.size() != mesh.positions.size()) {
                return unavailable_content(
                    failure, "Frostbite palette array requires its original vertex color stream");
            }
            auto &colors = inputs.colors.emplace<std::vector<asset::Vec4>>();
            colors.reserve(section.palette_vertex_colors.size());
            for (const auto packed : section.palette_vertex_colors) {
                colors.push_back({float(packed & 0xffu) / 255.0f,
                    float((packed >> 8) & 0xffu) / 255.0f,
                    float((packed >> 16) & 0xffu) / 255.0f,
                    float(packed >> 24) / 255.0f});
            }
        }
        if (vertex.algorithm == vehicle_coat_algorithm || vertex.algorithm == vehicle_coat_surface_algorithm) {
            if (!mesh.normals || !section.software_coat_uvs) {
                return unavailable_content(failure, "Frostbite vehicle coats require original normals and t6/t7 UVs");
            }
            inputs.texcoords = {*mesh.uvs, section.additional_uv[0], section.additional_uv[1]};
            if (instance.params.contains("wear")) {
                if (section.software_coat_color.size() != mesh.positions.size()) {
                    return unavailable_content(failure, "Frostbite vehicle wear requires the original t9 vertex color");
                }
                auto &colors = inputs.colors.emplace<std::vector<asset::Vec4>>();
                colors.reserve(section.software_coat_color.size());
                for (const auto [red, alpha] : section.software_coat_color) {
                    colors.push_back({float(red) / 255.0f, 0.0f, 0.0f, float(alpha) / 255.0f});
                }
            }
        }
        if (vertex.algorithm == layered_tint_algorithm && !layered_tint_vertex_inputs(section, mesh, inputs, failure)) {
            return false;
        }
        if (vertex.algorithm == meniscus_algorithm) {
            if (!mesh.normals || std::ranges::any_of(section.tangent_frame, [&](const auto &column) {
                return column.size() != mesh.positions.size();
            })) {
                return unavailable_content(failure, "Frostbite eye meniscus requires both original tangent directions");
            }
            inputs.normal_transforms.assign(section.tangent_frame.begin(), section.tangent_frame.end());
        }
        if (section.depth && vertex.algorithm == cable_surface_algorithm && section.software_float_position &&
            !mesh.skin) {
            // 同一原始区段属于类别 0 和 3；深度与表面顶点程序都使用 t1 的位置和静态放置。
            std::optional<bool> two_sided;
            diagnostics::Failure issue;
            if (!verify_camera_depth_section(content, shader_scope, section, key, two_sided, issue) &&
                !unavailable_source_program(issue)) {
                failure = std::move(issue);
                return false;
            }
            if (two_sided) {
                // 原光栅偏移沿当前相机反向深度。
                vertex.camera_depth_prepass = asset::CameraDepthPrepass{{-1000.0f, -1.0f}, *two_sided};
            }
        }
        vertex.selected = true;
        auto bound_material = prepared.index;
        if (unavailable_detail_triangles) {
            auto partial = appearance.materials[prepared.index];
            partial.logical_key += std::format("/UnresolvedDetailUV/{}", mesh.material_slot);
            auto &resolution = partial.adaptation->candidates.front();
            resolution.support.issues.push_back({material::IssueSeverity::warning,
                "algorithm",
                "partial_vehicle_detail_uv_unavailable",
                "surface",
                std::format("Original t7 contains non-finite coordinates on all three corners of {} of {} triangles. "
                            "These triangles show the diagnostic. The original vehicle response draws the other faces.",
                    unavailable_detail_triangles,
                    mesh.triangles.size())});
            bound_material = static_cast<std::uint32_t>(appearance.materials.size());
            appearance.materials.push_back(std::move(partial));
        }
        vertex.inputs = material::retain_vertex_inputs(std::move(inputs));
        appearance.model_slots.push_back({mesh.material_slot, bound_material, {}, {std::move(vertex)}});
        if (phase_applied) {
            track_phase->applied = true;
        }
        return true;
    }

    bool BundleMaterials::character_normals(const asset::AssetRef &depot,
        std::uint64_t key,
        std::span<const DepotParameter> fields,
        asset::AppearanceData &appearance,
        asset::MaterialData &prepared,
        diagnostics::Failure &failure) {
        const auto normal = character_normal_inputs(fields);
        if (!normal) {
            return true;
        }
        diagnostics::Failure issue;
        if (!character_normal_permutations(content, shader_scope, key, issue)) {
            if (issue.code == "unsupported_content" && shader_scope.type_id != shader_state_type) {
                return true;
            }
            failure = std::move(issue);
            return false;
        }
        std::array<std::uint32_t, 4> indices;
        if (!images(depot, normal->textures, appearance, indices, failure)) {
            return false;
        }
        const auto &primary = appearance.images[indices[0]].description;
        const auto &detail = appearance.images[indices[2]].description;
        const auto &regions = appearance.images[indices[3]].description;
        if (primary.dimension != asset::ImageDimension::d2 || primary.srgb ||
            detail.dimension != asset::ImageDimension::d2_array || detail.srgb ||
            regions.dimension != asset::ImageDimension::d2 || regions.srgb ||
            std::ranges::any_of(normal->layers, [&](auto layer) {
            return layer >= detail.array_layers;
        })) {
            return unavailable_content(
                failure, "Frostbite character normal sources have incompatible channels or array layers");
        }
        prepared = character_normal_material(key, *normal, indices);
        return true;
    }

    /** @brief 复用已核验的 Texture 发生项，在当前材质的全部图像就绪后统一加入外观。 */
    bool BundleMaterials::images(const asset::AssetRef &depot,
        std::span<const View> references,
        asset::AppearanceData &appearance,
        std::span<std::uint32_t> indices,
        diagnostics::Failure &failure,
        bool retain_native_mips) {
        struct PendingImage {
            asset::MaterialImage image;
            std::uint32_t index;
        };
        auto image_options = options;
        image_options.native_mips = options.native_mips || retain_native_mips;
        const auto cached_mips_sufficient = [&](std::uint32_t index) {
            return !image_options.native_mips || image_options.metadata_only ||
                !appearance.images[index].description.native_mips().empty();
        };
        auto next_image = static_cast<std::uint32_t>(appearance.images.size());
        std::vector<PendingImage> pending;
        std::vector<std::pair<TextureIdentity, std::uint32_t>> resolved_references;
        resolved_references.reserve(references.size());
        for (std::size_t n = 0; n < references.size(); ++n) {
            if (references[n].size() != ExportIdentity{}.size()) {
                return invalid_content(failure, "Frostbite material texture reference has an invalid original size");
            }
            TextureIdentity reference{{depot.source_path, depot.object_key}, {}};
            std::ranges::copy(references[n], reference.second.begin());
            if (const auto existing = images_by_reference.find(reference);
                existing != images_by_reference.end() && cached_mips_sufficient(existing->second)) {
                indices[n] = existing->second;
                continue;
            }
            Body texture;
            if (!texture_source(content, depot, references[n], texture, failure)) {
                return false;
            }
            const auto existing = images_by_source.find(texture.ref.asset_id);
            if (existing != images_by_source.end() && cached_mips_sufficient(existing->second)) {
                indices[n] = existing->second;
                resolved_references.emplace_back(std::move(reference), indices[n]);
                continue;
            }
            const auto staged = std::ranges::find_if(pending, [&](const auto &item) {
                return item.image.source_asset_id == texture.ref.asset_id;
            });
            if (staged != pending.end()) {
                indices[n] = staged->index;
                resolved_references.emplace_back(std::move(reference), indices[n]);
                continue;
            }
            asset::MaterialImage prepared;
            if (!texture_image(content, texture, image_options, prepared.description, failure)) {
                return false;
            }
            prepared.source_asset_id = texture.ref.asset_id;
            indices[n] = existing == images_by_source.end() ? next_image++ : existing->second;
            resolved_references.emplace_back(std::move(reference), indices[n]);
            pending.push_back({std::move(prepared), indices[n]});
        }
        for (auto &[image, index] : pending) {
            if (index < appearance.images.size()) {
                appearance.images[index] = std::move(image);
            } else {
                images_by_source.emplace(image.source_asset_id, index);
                appearance.images.push_back(std::move(image));
            }
        }
        for (auto &[reference, index] : resolved_references) {
            images_by_reference.try_emplace(std::move(reference), index);
        }
        return true;
    }
}
