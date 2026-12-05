#include "material_bindings.hpp"
#include "cod_scope_optical.hpp"
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>

namespace qcodex::asset_readers::ff25::native {
    namespace {
        bool file_word(const MaterialPacket &packet,
            std::uint8_t resource,
            std::optional<std::uint32_t> offset,
            std::size_t word,
            std::uint32_t &output,
            MaterialError &failure) {
            fastfile::ByteSpan bytes;
            if (offset) {
                if (!packet.file_constant(resource, bytes, failure, *offset)) {
                    return false;
                }
            } else if (!packet.file_constant(resource, bytes, failure)) {
                return false;
            }
            diagnostics::Failure decode_failure;
            if (!fastfile::u32(bytes, word * 4, output, decode_failure)) {
                failure = decode_failure;
                return false;
            }
            return true;
        }
        bool runtime_word(const MaterialPacket &packet,
            std::uint8_t resource,
            std::optional<std::uint32_t> offset,
            std::size_t word,
            std::uint32_t &output,
            MaterialError &failure) {
            fastfile::ByteSpan bytes;
            if (!offset || !packet.runtime_constant(resource, *offset, bytes, failure)) {
                return false;
            }
            diagnostics::Failure decode_failure;
            if (!fastfile::u32(bytes, word * 4, output, decode_failure)) {
                failure = decode_failure;
                return false;
            }
            return true;
        }
        bool image(const MaterialPacket &packet,
            std::string_view slot,
            std::uint8_t resource,
            std::optional<std::uint32_t> offset,
            bool required,
            std::optional<material::TextureView> view,
            const material::SamplerOverride &sampler,
            NativeMaterialBindings &output,
            MaterialError &failure) {
            std::optional<std::uint32_t> selected;
            if (required) {
                std::uint32_t found = 0;
                if (!packet.texture(resource, found, failure, offset)) {
                    return false;
                }
                selected = found;
            } else if (!packet.find_texture(resource, selected, failure, offset)) {
                return false;
            }
            if (selected) {
                output.textures.emplace(std::string(slot), material::TextureRef{*selected, view, sampler});
            }
            return true;
        }
        bool write_bank(NativeMaterialBindings &output,
            std::string_view param,
            std::size_t lane,
            std::span<const std::uint32_t> indices,
            std::optional<std::uint32_t> bits,
            MaterialError &failure) {
            const auto found = output.params.find(param);
            auto *value =
                found == output.params.end() ? nullptr : std::get_if<std::vector<std::uint32_t>>(&found->second);
            if (!value) {
                failure = diagnostics::Failure{
                    "material_config_invalid", "Native image bank requires an initialized u32 parameter"};
                return false;
            }
            if (bits) {
                if (!*bits || *bits > 32 || indices.size() > 32 / *bits || lane >= value->size()) {
                    failure =
                        diagnostics::Failure{"material_config_invalid", "Native image bank exceeds its packed output"};
                    return false;
                }
                std::uint32_t packed = 0;
                for (std::size_t n = 0; n < indices.size(); ++n) {
                    if (*bits < 32 && indices[n] >= (std::uint64_t{1} << *bits)) {
                        failure = diagnostics::Failure{
                            "material_config_invalid", "Native image alias exceeds its packed width"};
                        return false;
                    }
                    packed |= indices[n] << (n * *bits);
                }
                (*value)[lane] = packed;
            } else {
                if (lane > value->size() || indices.size() > value->size() - lane) {
                    failure =
                        diagnostics::Failure{"material_config_invalid", "Native image bank exceeds its output lanes"};
                    return false;
                }
                std::copy(indices.begin(), indices.end(), value->begin() + lane);
            }
            return true;
        }

        bool textures_0(const material_evidence::MaterialSnapshot &,
            const MaterialPacket &,
            const MaterialDemand &,
            bool,
            NativeMaterialBindings &,
            MaterialError &) {
            return true;
        }
        /** @brief 原 World 位移 VS 从材质 R7 的红色通道取样。 */
        bool world_displacement_texture(const material_evidence::MaterialSnapshot &,
            const MaterialPacket &packet,
            const MaterialDemand &,
            bool,
            NativeMaterialBindings &output,
            MaterialError &failure) {
            return image(packet, "world_displacement", 7u, 116u, true, material::TextureView::native, {}, output, failure);
        }
        bool textures_1(const material_evidence::MaterialSnapshot &raw,
            const MaterialPacket &packet,
            const MaterialDemand &,
            bool,
            NativeMaterialBindings &output,
            MaterialError &failure) {
            const auto bind_0 = [&]() -> bool {
                return image(packet,
                    "color",
                    71u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_0()) {
                return false;
            }
            const auto bind_1 = [&]() -> bool {
                return image(packet,
                    "normal",
                    72u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_1()) {
                return false;
            }
            const auto bind_2 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_2 = 0;
                if (!file_word(packet, 85u, {}, 0u, word_2, failure)) {
                    return false;
                }
                if (!((word_2 & 0x1000u) == 0x1000u)) {
                    return true;
                }
                return image(packet,
                    "tint_mask",
                    76u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_2()) {
                return false;
            }
            return true;
        }
        /** @brief F74 参考域保留原生前置读取的各自来源；不制造零样本或未实现消费者。 */
        bool textures_weapon_f74_reference(const material_evidence::MaterialSnapshot &raw,
            const MaterialPacket &packet,
            const MaterialDemand &demand,
            bool enabled,
            NativeMaterialBindings &output,
            MaterialError &failure) {
            if (!textures_1(raw, packet, demand, enabled, output, failure)) {
                return false;
            }
            for (const auto &[slot, resource] : std::array<std::pair<std::string_view, std::uint8_t>, 3>{
                     {{"l0_auxiliary", 78u}, {"l1_camo_coverage", 97u}, {"l2_camo_coverage", 113u}}}) {
                if (!image(packet, slot, resource, {}, true, material::TextureView::native, {}, output, failure)) {
                    return false;
                }
            }
            return true;
        }
        /** @brief 原生启用的 R73 发光独立要求真图，基础预载来源继续各自保留。 */
        bool textures_weapon_f74_emission(const material_evidence::MaterialSnapshot &raw,
            const MaterialPacket &packet,
            const MaterialDemand &demand,
            bool enabled,
            NativeMaterialBindings &output,
            MaterialError &failure) {
            return textures_weapon_f74_reference(raw, packet, demand, enabled, output, failure) &&
                image(packet, "emission", 73u, {}, true, material::TextureView::native, {}, output, failure);
        }
        bool textures_sp_unscoped_retro(const material_evidence::MaterialSnapshot &raw,
            const MaterialPacket &packet,
            const MaterialDemand &demand,
            bool enabled,
            NativeMaterialBindings &output,
            MaterialError &failure) {
            if (!textures_1(raw, packet, demand, enabled, output, failure)) {
                return false;
            }
            return image(packet,
                       "retro_side",
                       78u,
                       {},
                       true,
                       material::TextureView::native,
                       material::SamplerOverride{},
                       output,
                       failure) &&
                image(packet,
                    "retro_projection",
                    3u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
        }
        bool textures_2(const material_evidence::MaterialSnapshot &raw,
            const MaterialPacket &packet,
            const MaterialDemand &,
            bool,
            NativeMaterialBindings &output,
            MaterialError &failure) {
            const auto bind_0 = [&]() -> bool {
                return image(packet,
                    "color",
                    71u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_0()) {
                return false;
            }
            const auto bind_1 = [&]() -> bool {
                return image(packet,
                    "emission",
                    73u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_1()) {
                return false;
            }
            const auto bind_2 = [&]() -> bool {
                return image(packet,
                    "normal",
                    72u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_2()) {
                return false;
            }
            const auto bind_3 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_3 = 0;
                if (!file_word(packet, 85u, {}, 0u, word_3, failure)) {
                    return false;
                }
                if (!((word_3 & 0x1000u) == 0x1000u)) {
                    return true;
                }
                return image(packet,
                    "tint_mask",
                    76u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_3()) {
                return false;
            }
            return true;
        }
        bool textures_3(const material_evidence::MaterialSnapshot &raw,
            const MaterialPacket &packet,
            const MaterialDemand &demand,
            bool,
            NativeMaterialBindings &output,
            MaterialError &failure) {
            const auto bind_0 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(0u, "color", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l0_color",
                    71u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_0()) {
                return false;
            }
            const auto bind_1 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(0u, "emission", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l0_emissive",
                    73u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_1()) {
                return false;
            }
            const auto bind_2 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(0u, "normal", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l0_normal",
                    72u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_2()) {
                return false;
            }
            const auto bind_3 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(0u, "tint_mask", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l0_tint_mask",
                    76u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_3()) {
                return false;
            }
            const auto bind_4 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(1u, "color", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l1_color",
                    87u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_4()) {
                return false;
            }
            const auto bind_5 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(1u, "gate", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l1_gate",
                    97u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_5()) {
                return false;
            }
            const auto bind_6 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(1u, "mask", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l1_mask",
                    90u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_6()) {
                return false;
            }
            const auto bind_7 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(1u, "normal", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l1_normal",
                    88u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_7()) {
                return false;
            }
            const auto bind_8 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(1u, "tint_mask", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l1_tint_mask",
                    92u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_8()) {
                return false;
            }
            const auto bind_9 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 2u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(2u, "color", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l2_color",
                    103u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_9()) {
                return false;
            }
            const auto bind_10 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 2u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(2u, "gate", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l2_gate",
                    113u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_10()) {
                return false;
            }
            const auto bind_11 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 2u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(2u, "mask", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l2_mask",
                    106u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_11()) {
                return false;
            }
            const auto bind_12 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 2u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(2u, "normal", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l2_normal",
                    104u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_12()) {
                return false;
            }
            const auto bind_13 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 2u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(2u, "tint_mask", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l2_tint_mask",
                    108u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_13()) {
                return false;
            }
            const auto bind_14 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 3u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(3u, "color", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l3_color",
                    119u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_14()) {
                return false;
            }
            const auto bind_15 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 3u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(3u, "gate", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l3_gate",
                    129u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_15()) {
                return false;
            }
            const auto bind_16 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 3u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(3u, "mask", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l3_mask",
                    122u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_16()) {
                return false;
            }
            const auto bind_17 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 3u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(3u, "normal", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l3_normal",
                    120u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_17()) {
                return false;
            }
            const auto bind_18 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 3u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(3u, "tint_mask", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l3_tint_mask",
                    124u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_18()) {
                return false;
            }
            return true;
        }
        bool textures_4(const material_evidence::MaterialSnapshot &raw,
            const MaterialPacket &packet,
            const MaterialDemand &demand,
            bool,
            NativeMaterialBindings &output,
            MaterialError &failure) {
            const auto bind_0 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(0u, "color", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l0_color",
                    71u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_0()) {
                return false;
            }
            const auto bind_1 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(0u, "emission", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l0_emissive",
                    73u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_1()) {
                return false;
            }
            const auto bind_2 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(0u, "normal", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l0_normal",
                    72u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_2()) {
                return false;
            }
            const auto bind_3 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(0u, "tint_mask", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l0_tint_mask",
                    76u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_3()) {
                return false;
            }
            const auto bind_4 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(1u, "color", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l1_color",
                    87u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_4()) {
                return false;
            }
            const auto bind_5 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(1u, "emission", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l1_emissive",
                    89u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_5()) {
                return false;
            }
            const auto bind_6 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(1u, "gate", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l1_gate",
                    97u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_6()) {
                return false;
            }
            const auto bind_7 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(1u, "height", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l1_height",
                    91u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_7()) {
                return false;
            }
            const auto bind_8 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(1u, "mask", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l1_mask",
                    90u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_8()) {
                return false;
            }
            const auto bind_9 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(1u, "normal", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l1_normal",
                    88u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_9()) {
                return false;
            }
            const auto bind_10 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(1u, "tint_mask", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l1_tint_mask",
                    92u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_10()) {
                return false;
            }
            const auto bind_11 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 2u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(2u, "color", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l2_color",
                    103u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_11()) {
                return false;
            }
            const auto bind_12 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 2u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(2u, "emission", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l2_emissive",
                    105u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_12()) {
                return false;
            }
            const auto bind_13 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 2u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(2u, "gate", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l2_gate",
                    113u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_13()) {
                return false;
            }
            const auto bind_14 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 2u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(2u, "height", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l2_height",
                    107u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_14()) {
                return false;
            }
            const auto bind_15 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 2u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(2u, "mask", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l2_mask",
                    106u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_15()) {
                return false;
            }
            const auto bind_16 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 2u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(2u, "normal", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l2_normal",
                    104u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_16()) {
                return false;
            }
            const auto bind_17 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 2u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(2u, "tint_mask", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l2_tint_mask",
                    108u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_17()) {
                return false;
            }
            const auto bind_18 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 3u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(3u, "color", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l3_color",
                    119u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_18()) {
                return false;
            }
            const auto bind_19 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 3u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(3u, "emission", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l3_emissive",
                    121u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_19()) {
                return false;
            }
            const auto bind_20 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 3u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(3u, "gate", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l3_gate",
                    129u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_20()) {
                return false;
            }
            const auto bind_21 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 3u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(3u, "height", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l3_height",
                    123u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_21()) {
                return false;
            }
            const auto bind_22 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 3u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(3u, "mask", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l3_mask",
                    122u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_22()) {
                return false;
            }
            const auto bind_23 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 3u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(3u, "normal", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l3_normal",
                    120u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_23()) {
                return false;
            }
            const auto bind_24 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 3u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(3u, "tint_mask", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l3_tint_mask",
                    124u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_24()) {
                return false;
            }
            return true;
        }
        bool textures_5(const material_evidence::MaterialSnapshot &,
            const MaterialPacket &packet,
            const MaterialDemand &,
            bool coverage,
            NativeMaterialBindings &output,
            MaterialError &failure) {
            const auto bind_0 = [&]() -> bool {
                if (!(coverage)) {
                    return true;
                }
                return image(
                    packet, "l0_opacity_mask", 74u, {}, true, {}, material::SamplerOverride{}, output, failure);
            };
            if (!bind_0()) {
                return false;
            }
            return true;
        }
        bool textures_6(const material_evidence::MaterialSnapshot &raw,
            const MaterialPacket &packet,
            const MaterialDemand &,
            bool coverage,
            NativeMaterialBindings &output,
            MaterialError &failure) {
            const auto bind_0 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_0 = 0;
                if (!file_word(packet, 85u, {}, 0u, word_0, failure)) {
                    return false;
                }
                if (!((word_0 & 0x80u) == 0x80u)) {
                    return true;
                }
                return image(packet, "l0_color", 71u, {}, true, {}, material::SamplerOverride{}, output, failure);
            };
            if (!bind_0()) {
                return false;
            }
            const auto bind_1 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_1 = 0;
                if (!file_word(packet, 85u, {}, 0u, word_1, failure)) {
                    return false;
                }
                if (!((word_1 & 0x200u) == 0x200u)) {
                    return true;
                }
                return image(packet, "l0_emissive", 73u, {}, true, {}, material::SamplerOverride{}, output, failure);
            };
            if (!bind_1()) {
                return false;
            }
            const auto bind_2 = [&]() -> bool {
                std::uint32_t word_2 = 0;
                if (!file_word(packet, 8u, {}, 1u, word_2, failure)) {
                    return false;
                }
                if (!((word_2 & 0x400000u) == 0x400000u)) {
                    return true;
                }
                return image(packet, "l0_gate", 81u, {}, true, {}, material::SamplerOverride{}, output, failure);
            };
            if (!bind_2()) {
                return false;
            }
            const auto bind_3 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_3 = 0;
                if (!file_word(packet, 85u, {}, 0u, word_3, failure)) {
                    return false;
                }
                if (!((word_3 & 0x100u) == 0x100u)) {
                    return true;
                }
                return image(packet, "l0_normal", 72u, {}, true, {}, material::SamplerOverride{}, output, failure);
            };
            if (!bind_3()) {
                return false;
            }
            const auto bind_4 = [&]() -> bool {
                if (!(coverage)) {
                    return true;
                }
                return image(
                    packet, "l0_opacity_mask", 74u, {}, true, {}, material::SamplerOverride{}, output, failure);
            };
            if (!bind_4()) {
                return false;
            }
            const auto bind_5 = [&]() -> bool {
                std::uint32_t word_5 = 0;
                if (!file_word(packet, 8u, {}, 1u, word_5, failure)) {
                    return false;
                }
                if (!((word_5 & 0x400000u) == 0x400000u)) {
                    return true;
                }
                return image(packet, "l0_side", 78u, {}, true, {}, material::SamplerOverride{}, output, failure);
            };
            if (!bind_5()) {
                return false;
            }
            const auto bind_6 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_6 = 0;
                if (!file_word(packet, 85u, {}, 0u, word_6, failure)) {
                    return false;
                }
                if (!((word_6 & 0x1000u) == 0x1000u)) {
                    return true;
                }
                return image(packet, "l0_tint_mask", 76u, {}, true, {}, material::SamplerOverride{}, output, failure);
            };
            if (!bind_6()) {
                return false;
            }
            const auto bind_7 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_7 = 0;
                if (!file_word(packet, 85u, {}, 0u, word_7, failure)) {
                    return false;
                }
                if (!((word_7 & 0x2000u) == 0x2000u)) {
                    return true;
                }
                return image(
                    packet, "l0_transmission", 77u, {}, true, {}, material::SamplerOverride{}, output, failure);
            };
            if (!bind_7()) {
                return false;
            }
            const auto bind_8 = [&]() -> bool {
                std::uint32_t word_8 = 0;
                if (!file_word(packet, 8u, {}, 1u, word_8, failure)) {
                    return false;
                }
                if (!((word_8 & 0x400000u) == 0x400000u)) {
                    return true;
                }
                return image(packet, "l0_weight_mask", 74u, {}, true, {}, material::SamplerOverride{}, output, failure);
            };
            if (!bind_8()) {
                return false;
            }
            return true;
        }
        bool textures_7(const material_evidence::MaterialSnapshot &raw,
            const MaterialPacket &packet,
            const MaterialDemand &,
            bool coverage,
            NativeMaterialBindings &output,
            MaterialError &failure) {
            const auto bind_0 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_0 = 0;
                if (!file_word(packet, 85u, {}, 0u, word_0, failure)) {
                    return false;
                }
                if (!((word_0 & 0x80u) == 0x80u)) {
                    return true;
                }
                return image(packet, "l0_color", 71u, {}, true, {}, material::SamplerOverride{}, output, failure);
            };
            if (!bind_0()) {
                return false;
            }
            const auto bind_1 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_1 = 0;
                if (!file_word(packet, 85u, {}, 0u, word_1, failure)) {
                    return false;
                }
                if (!((word_1 & 0x200u) == 0x200u)) {
                    return true;
                }
                return image(packet, "l0_emissive", 73u, {}, true, {}, material::SamplerOverride{}, output, failure);
            };
            if (!bind_1()) {
                return false;
            }
            const auto bind_2 = [&]() -> bool {
                std::uint32_t word_2 = 0;
                if (!file_word(packet, 8u, {}, 1u, word_2, failure)) {
                    return false;
                }
                if (!((word_2 & 0x400000u) == 0x400000u)) {
                    return true;
                }
                return image(packet, "l0_gate", 81u, {}, true, {}, material::SamplerOverride{}, output, failure);
            };
            if (!bind_2()) {
                return false;
            }
            const auto bind_3 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_3 = 0;
                if (!file_word(packet, 85u, {}, 0u, word_3, failure)) {
                    return false;
                }
                if (!((word_3 & 0x100u) == 0x100u)) {
                    return true;
                }
                return image(packet, "l0_normal", 72u, {}, true, {}, material::SamplerOverride{}, output, failure);
            };
            if (!bind_3()) {
                return false;
            }
            const auto bind_4 = [&]() -> bool {
                if (!(coverage)) {
                    return true;
                }
                return image(
                    packet, "l0_opacity_mask", 74u, {}, true, {}, material::SamplerOverride{}, output, failure);
            };
            if (!bind_4()) {
                return false;
            }
            const auto bind_5 = [&]() -> bool {
                std::uint32_t word_5 = 0;
                if (!file_word(packet, 8u, {}, 1u, word_5, failure)) {
                    return false;
                }
                if (!((word_5 & 0x400000u) == 0x400000u)) {
                    return true;
                }
                return image(packet, "l0_side", 78u, {}, true, {}, material::SamplerOverride{}, output, failure);
            };
            if (!bind_5()) {
                return false;
            }
            const auto bind_6 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_6 = 0;
                if (!file_word(packet, 85u, {}, 0u, word_6, failure)) {
                    return false;
                }
                if (!((word_6 & 0x1000u) == 0x1000u)) {
                    return true;
                }
                return image(packet, "l0_tint_mask", 76u, {}, true, {}, material::SamplerOverride{}, output, failure);
            };
            if (!bind_6()) {
                return false;
            }
            const auto bind_7 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_7 = 0;
                if (!file_word(packet, 85u, {}, 0u, word_7, failure)) {
                    return false;
                }
                if (!((word_7 & 0x2000u) == 0x2000u)) {
                    return true;
                }
                return image(
                    packet, "l0_transmission", 77u, {}, true, {}, material::SamplerOverride{}, output, failure);
            };
            if (!bind_7()) {
                return false;
            }
            const auto bind_8 = [&]() -> bool {
                std::uint32_t word_8 = 0;
                if (!file_word(packet, 8u, {}, 1u, word_8, failure)) {
                    return false;
                }
                if (!((word_8 & 0x400000u) == 0x400000u)) {
                    return true;
                }
                return image(packet, "l0_weight_mask", 74u, {}, true, {}, material::SamplerOverride{}, output, failure);
            };
            if (!bind_8()) {
                return false;
            }
            const auto bind_9 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                std::uint32_t word_9 = 0;
                if (!file_word(packet, 96u, {}, 0u, word_9, failure)) {
                    return false;
                }
                if (!((word_9 & 0x80u) == 0x80u)) {
                    return true;
                }
                return image(packet, "l1_color", 87u, {}, true, {}, material::SamplerOverride{}, output, failure);
            };
            if (!bind_9()) {
                return false;
            }
            const auto bind_10 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                std::uint32_t word_10 = 0;
                if (!file_word(packet, 96u, {}, 1u, word_10, failure)) {
                    return false;
                }
                if (!((word_10 & 0x2000u) == 0x2000u)) {
                    return true;
                }
                return image(packet, "l1_gate", 97u, {}, true, {}, material::SamplerOverride{}, output, failure);
            };
            if (!bind_10()) {
                return false;
            }
            const auto bind_11 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                std::uint32_t word_11 = 0;
                if (!file_word(packet, 96u, {}, 0u, word_11, failure)) {
                    return false;
                }
                if (!((word_11 & 0x400u) == 0x400u)) {
                    return true;
                }
                return image(packet, "l1_mask", 90u, {}, true, {}, material::SamplerOverride{}, output, failure);
            };
            if (!bind_11()) {
                return false;
            }
            const auto bind_12 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                std::uint32_t word_12 = 0;
                if (!file_word(packet, 96u, {}, 0u, word_12, failure)) {
                    return false;
                }
                if (!((word_12 & 0x100u) == 0x100u)) {
                    return true;
                }
                return image(packet, "l1_normal", 88u, {}, true, {}, material::SamplerOverride{}, output, failure);
            };
            if (!bind_12()) {
                return false;
            }
            const auto bind_13 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                std::uint32_t word_13 = 0;
                if (!file_word(packet, 96u, {}, 0u, word_13, failure)) {
                    return false;
                }
                if (!((word_13 & 0x1000u) == 0x1000u)) {
                    return true;
                }
                return image(packet, "l1_tint_mask", 92u, {}, true, {}, material::SamplerOverride{}, output, failure);
            };
            if (!bind_13()) {
                return false;
            }
            return true;
        }
        bool textures_8(const material_evidence::MaterialSnapshot &raw,
            const MaterialPacket &packet,
            const MaterialDemand &,
            bool coverage,
            NativeMaterialBindings &output,
            MaterialError &failure) {
            const auto bind_0 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_0 = 0;
                if (!file_word(packet, 85u, {}, 0u, word_0, failure)) {
                    return false;
                }
                if (!((word_0 & 0x80u) == 0x80u)) {
                    return true;
                }
                return image(packet,
                    "l0_color",
                    71u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_0()) {
                return false;
            }
            const auto bind_1 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_1 = 0;
                if (!file_word(packet, 85u, {}, 0u, word_1, failure)) {
                    return false;
                }
                if (!((word_1 & 0x200u) == 0x200u)) {
                    return true;
                }
                return image(packet, "l0_emissive", 73u, {}, true, {}, material::SamplerOverride{}, output, failure);
            };
            if (!bind_1()) {
                return false;
            }
            const auto bind_2 = [&]() -> bool {
                std::uint32_t word_2 = 0;
                if (!file_word(packet, 8u, {}, 1u, word_2, failure)) {
                    return false;
                }
                if (!((word_2 & 0x400000u) == 0x400000u)) {
                    return true;
                }
                return image(packet, "l0_gate", 81u, {}, true, {}, material::SamplerOverride{}, output, failure);
            };
            if (!bind_2()) {
                return false;
            }
            const auto bind_3 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_3 = 0;
                if (!file_word(packet, 85u, {}, 0u, word_3, failure)) {
                    return false;
                }
                if (!((word_3 & 0x100u) == 0x100u)) {
                    return true;
                }
                return image(packet,
                    "l0_normal",
                    72u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_3()) {
                return false;
            }
            const auto bind_4 = [&]() -> bool {
                if (!(coverage)) {
                    return true;
                }
                return image(
                    packet, "l0_opacity_mask", 74u, {}, true, {}, material::SamplerOverride{}, output, failure);
            };
            if (!bind_4()) {
                return false;
            }
            const auto bind_5 = [&]() -> bool {
                std::uint32_t word_5 = 0;
                if (!file_word(packet, 8u, {}, 1u, word_5, failure)) {
                    return false;
                }
                if (!((word_5 & 0x400000u) == 0x400000u)) {
                    return true;
                }
                return image(packet, "l0_side", 78u, {}, true, {}, material::SamplerOverride{}, output, failure);
            };
            if (!bind_5()) {
                return false;
            }
            const auto bind_6 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_6 = 0;
                if (!file_word(packet, 85u, {}, 0u, word_6, failure)) {
                    return false;
                }
                if (!((word_6 & 0x1000u) == 0x1000u)) {
                    return true;
                }
                return image(packet, "l0_tint_mask", 76u, {}, true, {}, material::SamplerOverride{}, output, failure);
            };
            if (!bind_6()) {
                return false;
            }
            const auto bind_7 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_7 = 0;
                if (!file_word(packet, 85u, {}, 0u, word_7, failure)) {
                    return false;
                }
                if (!((word_7 & 0x2000u) == 0x2000u)) {
                    return true;
                }
                return image(
                    packet, "l0_transmission", 77u, {}, true, {}, material::SamplerOverride{}, output, failure);
            };
            if (!bind_7()) {
                return false;
            }
            const auto bind_8 = [&]() -> bool {
                std::uint32_t word_8 = 0;
                if (!file_word(packet, 8u, {}, 1u, word_8, failure)) {
                    return false;
                }
                if (!((word_8 & 0x400000u) == 0x400000u)) {
                    return true;
                }
                return image(packet, "l0_weight_mask", 74u, {}, true, {}, material::SamplerOverride{}, output, failure);
            };
            if (!bind_8()) {
                return false;
            }
            return true;
        }
        bool textures_9(const material_evidence::MaterialSnapshot &raw,
            const MaterialPacket &packet,
            const MaterialDemand &,
            bool coverage,
            NativeMaterialBindings &output,
            MaterialError &failure) {
            const auto bind_0 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_0 = 0;
                if (!file_word(packet, 85u, {}, 0u, word_0, failure)) {
                    return false;
                }
                if (!((word_0 & 0x80u) == 0x80u)) {
                    return true;
                }
                return image(packet, "l0_color", 71u, {}, true, {}, material::SamplerOverride{}, output, failure);
            };
            if (!bind_0()) {
                return false;
            }
            const auto bind_1 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_1 = 0;
                if (!file_word(packet, 85u, {}, 0u, word_1, failure)) {
                    return false;
                }
                if (!((word_1 & 0x200u) == 0x200u)) {
                    return true;
                }
                return image(packet, "l0_emissive", 73u, {}, true, {}, material::SamplerOverride{}, output, failure);
            };
            if (!bind_1()) {
                return false;
            }
            const auto bind_2 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_2 = 0;
                if (!file_word(packet, 85u, {}, 0u, word_2, failure)) {
                    return false;
                }
                if (!((word_2 & 0x100u) == 0x100u)) {
                    return true;
                }
                return image(packet, "l0_normal", 72u, {}, true, {}, material::SamplerOverride{}, output, failure);
            };
            if (!bind_2()) {
                return false;
            }
            const auto bind_3 = [&]() -> bool {
                if (!(coverage)) {
                    return true;
                }
                return image(
                    packet, "l0_opacity_mask", 74u, {}, true, {}, material::SamplerOverride{}, output, failure);
            };
            if (!bind_3()) {
                return false;
            }
            const auto bind_4 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_4 = 0;
                if (!file_word(packet, 85u, {}, 0u, word_4, failure)) {
                    return false;
                }
                if (!((word_4 & 0x1000u) == 0x1000u)) {
                    return true;
                }
                return image(packet, "l0_tint_mask", 76u, {}, true, {}, material::SamplerOverride{}, output, failure);
            };
            if (!bind_4()) {
                return false;
            }
            return true;
        }
        bool textures_10(const material_evidence::MaterialSnapshot &raw,
            const MaterialPacket &packet,
            const MaterialDemand &demand,
            bool coverage,
            NativeMaterialBindings &output,
            MaterialError &failure) {
            const auto bind_0 = [&]() -> bool {
                return image(packet,
                    "color",
                    71u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_0()) {
                return false;
            }
            const auto bind_1 = [&]() -> bool {
                if (!(coverage)) {
                    return true;
                }
                return image(packet,
                    "mask",
                    74u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_1()) {
                return false;
            }
            const auto bind_2 = [&]() -> bool {
                return image(packet,
                    "normal",
                    72u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_2()) {
                return false;
            }
            const auto bind_3 = [&]() -> bool {
                return image(packet,
                    "primary_color",
                    71u,
                    {},
                    true,
                    material::TextureView::linear,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_3()) {
                return false;
            }
            const auto bind_4 = [&]() -> bool {
                if (!(coverage)) {
                    return true;
                }
                return image(packet,
                    "primary_mask",
                    74u,
                    {},
                    true,
                    material::TextureView::linear,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_4()) {
                return false;
            }
            const auto bind_5 = [&]() -> bool {
                return image(packet,
                    "primary_normal",
                    72u,
                    {},
                    true,
                    material::TextureView::linear,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_5()) {
                return false;
            }
            const auto bind_6 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(0u, "side", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "side",
                    78u,
                    {},
                    false,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_6()) {
                return false;
            }
            return true;
        }
        bool textures_11(const material_evidence::MaterialSnapshot &raw,
            const MaterialPacket &packet,
            const MaterialDemand &demand,
            bool coverage,
            NativeMaterialBindings &output,
            MaterialError &failure) {
            const auto bind_0 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(0u, "color", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l0_color",
                    71u,
                    {},
                    true,
                    material::TextureView::linear,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_0()) {
                return false;
            }
            const auto bind_1 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(0u, "emission", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l0_emissive",
                    73u,
                    {},
                    true,
                    material::TextureView::linear,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_1()) {
                return false;
            }
            const auto bind_2 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(0u, "gate", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l0_gate",
                    81u,
                    {},
                    false,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_2()) {
                return false;
            }
            const auto bind_3 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(0u, "normal", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l0_normal",
                    72u,
                    {},
                    true,
                    material::TextureView::linear,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_3()) {
                return false;
            }
            const auto bind_4 = [&]() -> bool {
                if (!(coverage)) {
                    return true;
                }
                return image(packet,
                    "l0_opacity_mask",
                    74u,
                    {},
                    true,
                    material::TextureView::linear,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_4()) {
                return false;
            }
            const auto bind_5 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(0u, "side", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l0_side",
                    78u,
                    {},
                    false,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_5()) {
                return false;
            }
            const auto bind_6 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(0u, "tint_mask", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l0_tint_mask",
                    76u,
                    {},
                    true,
                    material::TextureView::linear,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_6()) {
                return false;
            }
            const auto bind_7 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(1u, "color", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l1_color",
                    87u,
                    {},
                    true,
                    material::TextureView::linear,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_7()) {
                return false;
            }
            const auto bind_8 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(1u, "gate", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l1_gate",
                    97u,
                    {},
                    true,
                    material::TextureView::linear,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_8()) {
                return false;
            }
            const auto bind_9 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(1u, "mask", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l1_mask",
                    90u,
                    {},
                    true,
                    material::TextureView::linear,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_9()) {
                return false;
            }
            const auto bind_10 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(1u, "normal", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l1_normal",
                    88u,
                    {},
                    true,
                    material::TextureView::linear,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_10()) {
                return false;
            }
            const auto bind_11 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(1u, "side", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l1_side",
                    94u,
                    {},
                    false,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_11()) {
                return false;
            }
            const auto bind_12 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(1u, "tint_mask", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l1_tint_mask",
                    92u,
                    {},
                    true,
                    material::TextureView::linear,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_12()) {
                return false;
            }
            const auto bind_13 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 2u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(2u, "color", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l2_color",
                    103u,
                    {},
                    true,
                    material::TextureView::linear,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_13()) {
                return false;
            }
            const auto bind_14 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 2u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(2u, "gate", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l2_gate",
                    113u,
                    {},
                    true,
                    material::TextureView::linear,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_14()) {
                return false;
            }
            const auto bind_15 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 2u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(2u, "mask", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l2_mask",
                    106u,
                    {},
                    true,
                    material::TextureView::linear,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_15()) {
                return false;
            }
            const auto bind_16 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 2u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(2u, "normal", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l2_normal",
                    104u,
                    {},
                    true,
                    material::TextureView::linear,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_16()) {
                return false;
            }
            const auto bind_17 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 2u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(2u, "side", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l2_side",
                    110u,
                    {},
                    false,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_17()) {
                return false;
            }
            const auto bind_18 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 2u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(2u, "tint_mask", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l2_tint_mask",
                    108u,
                    {},
                    true,
                    material::TextureView::linear,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_18()) {
                return false;
            }
            const auto bind_19 = [&]() -> bool {
                std::uint32_t word_19 = 0;
                if (!file_word(packet, 8u, {}, 0u, word_19, failure)) {
                    return false;
                }
                if (!((word_19 & 0x80000000u) == 0x80000000u)) {
                    return true;
                }
                return image(packet,
                    "post_prefix104",
                    3u,
                    {},
                    false,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_19()) {
                return false;
            }
            const auto bind_20 = [&]() -> bool {
                std::uint32_t word_20 = 0;
                if (!file_word(packet, 8u, {}, 1u, word_20, failure)) {
                    return false;
                }
                if (!((word_20 & 0x1u) == 0x1u)) {
                    return true;
                }
                return image(packet,
                    "post_prefix108",
                    4u,
                    {},
                    false,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_20()) {
                return false;
            }
            const auto bind_21 = [&]() -> bool {
                std::uint32_t word_21 = 0;
                if (!file_word(packet, 8u, {}, 1u, word_21, failure)) {
                    return false;
                }
                if (!((word_21 & 0x6u) == 0x6u)) {
                    return true;
                }
                return image(packet,
                    "post_prefix112",
                    5u,
                    {},
                    false,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_21()) {
                return false;
            }
            const auto bind_22 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(0u, "emission", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "source_emission_sample",
                    73u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_22()) {
                return false;
            }
            return true;
        }
        bool textures_12(const material_evidence::MaterialSnapshot &raw,
            const MaterialPacket &packet,
            const MaterialDemand &demand,
            bool coverage,
            NativeMaterialBindings &output,
            MaterialError &failure) {
            const auto bind_0 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(0u, "color", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l0_color",
                    71u,
                    {},
                    true,
                    material::TextureView::linear,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_0()) {
                return false;
            }
            const auto bind_1 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(0u, "emission", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l0_emissive",
                    73u,
                    {},
                    true,
                    material::TextureView::linear,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_1()) {
                return false;
            }
            const auto bind_2 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(0u, "normal", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l0_normal",
                    72u,
                    {},
                    true,
                    material::TextureView::linear,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_2()) {
                return false;
            }
            const auto bind_3 = [&]() -> bool {
                if (!(coverage)) {
                    return true;
                }
                return image(packet,
                    "l0_opacity_mask",
                    74u,
                    {},
                    true,
                    material::TextureView::linear,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_3()) {
                return false;
            }
            const auto bind_4 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(0u, "tint_mask", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l0_tint_mask",
                    76u,
                    {},
                    true,
                    material::TextureView::linear,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_4()) {
                return false;
            }
            const auto bind_5 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(1u, "color", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l1_color",
                    87u,
                    {},
                    true,
                    material::TextureView::linear,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_5()) {
                return false;
            }
            const auto bind_6 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(1u, "gate", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l1_gate",
                    97u,
                    {},
                    true,
                    material::TextureView::linear,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_6()) {
                return false;
            }
            const auto bind_7 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(1u, "mask", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l1_mask",
                    90u,
                    {},
                    true,
                    material::TextureView::linear,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_7()) {
                return false;
            }
            const auto bind_8 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(1u, "normal", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l1_normal",
                    88u,
                    {},
                    true,
                    material::TextureView::linear,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_8()) {
                return false;
            }
            const auto bind_9 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(1u, "tint_mask", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l1_tint_mask",
                    92u,
                    {},
                    true,
                    material::TextureView::linear,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_9()) {
                return false;
            }
            const auto bind_10 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 2u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(2u, "color", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l2_color",
                    103u,
                    {},
                    true,
                    material::TextureView::linear,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_10()) {
                return false;
            }
            const auto bind_11 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 2u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(2u, "gate", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l2_gate",
                    113u,
                    {},
                    true,
                    material::TextureView::linear,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_11()) {
                return false;
            }
            const auto bind_12 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 2u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(2u, "mask", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l2_mask",
                    106u,
                    {},
                    true,
                    material::TextureView::linear,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_12()) {
                return false;
            }
            const auto bind_13 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 2u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(2u, "normal", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l2_normal",
                    104u,
                    {},
                    true,
                    material::TextureView::linear,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_13()) {
                return false;
            }
            const auto bind_14 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 2u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(2u, "tint_mask", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l2_tint_mask",
                    108u,
                    {},
                    true,
                    material::TextureView::linear,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_14()) {
                return false;
            }
            const auto bind_15 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 3u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(3u, "color", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l3_color",
                    119u,
                    {},
                    true,
                    material::TextureView::linear,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_15()) {
                return false;
            }
            const auto bind_16 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 3u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(3u, "gate", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l3_gate",
                    129u,
                    {},
                    true,
                    material::TextureView::linear,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_16()) {
                return false;
            }
            const auto bind_17 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 3u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(3u, "mask", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l3_mask",
                    122u,
                    {},
                    true,
                    material::TextureView::linear,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_17()) {
                return false;
            }
            const auto bind_18 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 3u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(3u, "normal", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l3_normal",
                    120u,
                    {},
                    true,
                    material::TextureView::linear,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_18()) {
                return false;
            }
            const auto bind_19 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 3u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(3u, "tint_mask", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l3_tint_mask",
                    124u,
                    {},
                    true,
                    material::TextureView::linear,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_19()) {
                return false;
            }
            return true;
        }
        bool textures_13(const material_evidence::MaterialSnapshot &raw,
            const MaterialPacket &packet,
            const MaterialDemand &,
            bool,
            NativeMaterialBindings &output,
            MaterialError &failure) {
            const auto bind_0 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                return image(packet,
                    "color",
                    71u,
                    {},
                    true,
                    material::TextureView::linear,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_0()) {
                return false;
            }
            return true;
        }
        bool textures_14(const material_evidence::MaterialSnapshot &,
            const MaterialPacket &packet,
            const MaterialDemand &,
            bool,
            NativeMaterialBindings &output,
            MaterialError &failure) {
            const auto bind_0 = [&]() -> bool {
                return image(packet, "color", 71u, {}, true, {}, material::SamplerOverride{}, output, failure);
            };
            if (!bind_0()) {
                return false;
            }
            const auto bind_1 = [&]() -> bool {
                return image(packet, "emissive", 73u, {}, true, {}, material::SamplerOverride{}, output, failure);
            };
            if (!bind_1()) {
                return false;
            }
            const auto bind_2 = [&]() -> bool {
                return image(packet, "normal", 72u, {}, true, {}, material::SamplerOverride{}, output, failure);
            };
            if (!bind_2()) {
                return false;
            }
            return true;
        }
        bool textures_15(const material_evidence::MaterialSnapshot &,
            const MaterialPacket &packet,
            const MaterialDemand &,
            bool,
            NativeMaterialBindings &output,
            MaterialError &failure) {
            const auto bind_0 = [&]() -> bool {
                return image(packet,
                    "color",
                    42u,
                    56u,
                    true,
                    material::TextureView::srgb,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_0()) {
                return false;
            }
            return true;
        }
        bool textures_16(const material_evidence::MaterialSnapshot &raw,
            const MaterialPacket &packet,
            const MaterialDemand &,
            bool coverage,
            NativeMaterialBindings &output,
            MaterialError &failure) {
            const auto bind_0 = [&]() -> bool {
                return image(packet,
                    "face208_colour",
                    11u,
                    {},
                    false,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_0()) {
                return false;
            }
            const auto bind_1 = [&]() -> bool {
                return image(packet,
                    "face208_normal",
                    12u,
                    {},
                    false,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_1()) {
                return false;
            }
            const auto bind_2 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_2 = 0;
                if (!file_word(packet, 85u, {}, 0u, word_2, failure)) {
                    return false;
                }
                if (!((word_2 & 0x80u) == 0x80u)) {
                    return true;
                }
                return image(packet, "l0_color", 71u, {}, true, {}, material::SamplerOverride{}, output, failure);
            };
            if (!bind_2()) {
                return false;
            }
            const auto bind_3 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_3 = 0;
                if (!file_word(packet, 85u, {}, 0u, word_3, failure)) {
                    return false;
                }
                if (!((word_3 & 0x200u) == 0x200u)) {
                    return true;
                }
                return image(packet, "l0_emissive", 73u, {}, true, {}, material::SamplerOverride{}, output, failure);
            };
            if (!bind_3()) {
                return false;
            }
            const auto bind_4 = [&]() -> bool {
                std::uint32_t word_4 = 0;
                if (!file_word(packet, 8u, {}, 1u, word_4, failure)) {
                    return false;
                }
                if (!((word_4 & 0x400000u) == 0x400000u)) {
                    return true;
                }
                return image(packet, "l0_gate", 81u, {}, true, {}, material::SamplerOverride{}, output, failure);
            };
            if (!bind_4()) {
                return false;
            }
            const auto bind_5 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_5 = 0;
                if (!file_word(packet, 85u, {}, 0u, word_5, failure)) {
                    return false;
                }
                if (!((word_5 & 0x100u) == 0x100u)) {
                    return true;
                }
                return image(packet, "l0_normal", 72u, {}, true, {}, material::SamplerOverride{}, output, failure);
            };
            if (!bind_5()) {
                return false;
            }
            const auto bind_6 = [&]() -> bool {
                if (!(coverage)) {
                    return true;
                }
                return image(
                    packet, "l0_opacity_mask", 74u, {}, true, {}, material::SamplerOverride{}, output, failure);
            };
            if (!bind_6()) {
                return false;
            }
            const auto bind_7 = [&]() -> bool {
                std::uint32_t word_7 = 0;
                if (!file_word(packet, 8u, {}, 1u, word_7, failure)) {
                    return false;
                }
                if (!((word_7 & 0x400000u) == 0x400000u)) {
                    return true;
                }
                return image(packet, "l0_side", 78u, {}, true, {}, material::SamplerOverride{}, output, failure);
            };
            if (!bind_7()) {
                return false;
            }
            const auto bind_8 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_8 = 0;
                if (!file_word(packet, 85u, {}, 0u, word_8, failure)) {
                    return false;
                }
                if (!((word_8 & 0x1000u) == 0x1000u)) {
                    return true;
                }
                return image(packet, "l0_tint_mask", 76u, {}, true, {}, material::SamplerOverride{}, output, failure);
            };
            if (!bind_8()) {
                return false;
            }
            const auto bind_9 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_9 = 0;
                if (!file_word(packet, 85u, {}, 0u, word_9, failure)) {
                    return false;
                }
                if (!((word_9 & 0x2000u) == 0x2000u)) {
                    return true;
                }
                return image(
                    packet, "l0_transmission", 77u, {}, true, {}, material::SamplerOverride{}, output, failure);
            };
            if (!bind_9()) {
                return false;
            }
            const auto bind_10 = [&]() -> bool {
                std::uint32_t word_10 = 0;
                if (!file_word(packet, 8u, {}, 1u, word_10, failure)) {
                    return false;
                }
                if (!((word_10 & 0x400000u) == 0x400000u)) {
                    return true;
                }
                return image(packet, "l0_weight_mask", 74u, {}, true, {}, material::SamplerOverride{}, output, failure);
            };
            if (!bind_10()) {
                return false;
            }
            return true;
        }
        bool textures_17(const material_evidence::MaterialSnapshot &raw,
            const MaterialPacket &packet,
            const MaterialDemand &,
            bool coverage,
            NativeMaterialBindings &output,
            MaterialError &failure) {
            const auto bind_0 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_0 = 0;
                if (!file_word(packet, 85u, {}, 0u, word_0, failure)) {
                    return false;
                }
                if (!((word_0 & 0x80u) == 0x80u)) {
                    return true;
                }
                return image(packet,
                    "l0_color",
                    71u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_0()) {
                return false;
            }
            const auto bind_1 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_1 = 0;
                if (!file_word(packet, 85u, {}, 0u, word_1, failure)) {
                    return false;
                }
                if (!((word_1 & 0x200u) == 0x200u)) {
                    return true;
                }
                return image(packet,
                    "l0_emissive",
                    73u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_1()) {
                return false;
            }
            const auto bind_2 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_2 = 0;
                if (!file_word(packet, 85u, {}, 0u, word_2, failure)) {
                    return false;
                }
                if (!((word_2 & 0x100u) == 0x100u)) {
                    return true;
                }
                return image(packet, "l0_normal", 72u, {}, true, {}, material::SamplerOverride{}, output, failure);
            };
            if (!bind_2()) {
                return false;
            }
            const auto bind_3 = [&]() -> bool {
                if (!(coverage)) {
                    return true;
                }
                return image(
                    packet, "l0_opacity_mask", 74u, {}, true, {}, material::SamplerOverride{}, output, failure);
            };
            if (!bind_3()) {
                return false;
            }
            const auto bind_4 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_4 = 0;
                if (!file_word(packet, 85u, {}, 0u, word_4, failure)) {
                    return false;
                }
                if (!((word_4 & 0x1000u) == 0x1000u)) {
                    return true;
                }
                return image(packet, "l0_tint_mask", 76u, {}, true, {}, material::SamplerOverride{}, output, failure);
            };
            if (!bind_4()) {
                return false;
            }
            return true;
        }
        bool textures_18(const material_evidence::MaterialSnapshot &raw,
            const MaterialPacket &packet,
            const MaterialDemand &,
            bool coverage,
            NativeMaterialBindings &output,
            MaterialError &failure) {
            const auto bind_0 = [&]() -> bool {
                return image(packet,
                    "fc_gate",
                    81u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_0()) {
                return false;
            }
            const auto bind_1 = [&]() -> bool {
                return image(packet,
                    "fc_prefix",
                    5u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_1()) {
                return false;
            }
            const auto bind_2 = [&]() -> bool {
                return image(packet,
                    "fc_side",
                    78u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_2()) {
                return false;
            }
            const auto bind_3 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_3 = 0;
                if (!file_word(packet, 85u, {}, 0u, word_3, failure)) {
                    return false;
                }
                if (!((word_3 & 0x2000u) == 0x2000u)) {
                    return true;
                }
                return image(packet,
                    "fc_tx",
                    77u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_3()) {
                return false;
            }
            const auto bind_4 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_4 = 0;
                if (!file_word(packet, 85u, {}, 0u, word_4, failure)) {
                    return false;
                }
                if (!((word_4 & 0x80u) == 0x80u)) {
                    return true;
                }
                return image(packet,
                    "l0_color",
                    71u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_4()) {
                return false;
            }
            const auto bind_5 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_5 = 0;
                if (!file_word(packet, 85u, {}, 0u, word_5, failure)) {
                    return false;
                }
                if (!((word_5 & 0x200u) == 0x200u)) {
                    return true;
                }
                return image(packet, "l0_emissive", 73u, {}, true, {}, material::SamplerOverride{}, output, failure);
            };
            if (!bind_5()) {
                return false;
            }
            const auto bind_6 = [&]() -> bool {
                std::uint32_t word_6 = 0;
                if (!file_word(packet, 8u, {}, 1u, word_6, failure)) {
                    return false;
                }
                if (!((word_6 & 0x400000u) == 0x400000u)) {
                    return true;
                }
                return image(packet, "l0_gate", 81u, {}, true, {}, material::SamplerOverride{}, output, failure);
            };
            if (!bind_6()) {
                return false;
            }
            const auto bind_7 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_7 = 0;
                if (!file_word(packet, 85u, {}, 0u, word_7, failure)) {
                    return false;
                }
                if (!((word_7 & 0x100u) == 0x100u)) {
                    return true;
                }
                return image(packet,
                    "l0_normal",
                    72u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_7()) {
                return false;
            }
            const auto bind_8 = [&]() -> bool {
                if (!(coverage)) {
                    return true;
                }
                return image(
                    packet, "l0_opacity_mask", 74u, {}, true, {}, material::SamplerOverride{}, output, failure);
            };
            if (!bind_8()) {
                return false;
            }
            const auto bind_9 = [&]() -> bool {
                std::uint32_t word_9 = 0;
                if (!file_word(packet, 8u, {}, 1u, word_9, failure)) {
                    return false;
                }
                if (!((word_9 & 0x400000u) == 0x400000u)) {
                    return true;
                }
                return image(packet, "l0_side", 78u, {}, true, {}, material::SamplerOverride{}, output, failure);
            };
            if (!bind_9()) {
                return false;
            }
            const auto bind_10 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_10 = 0;
                if (!file_word(packet, 85u, {}, 0u, word_10, failure)) {
                    return false;
                }
                if (!((word_10 & 0x1000u) == 0x1000u)) {
                    return true;
                }
                return image(packet, "l0_tint_mask", 76u, {}, true, {}, material::SamplerOverride{}, output, failure);
            };
            if (!bind_10()) {
                return false;
            }
            const auto bind_11 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_11 = 0;
                if (!file_word(packet, 85u, {}, 0u, word_11, failure)) {
                    return false;
                }
                if (!((word_11 & 0x2000u) == 0x2000u)) {
                    return true;
                }
                return image(
                    packet, "l0_transmission", 77u, {}, true, {}, material::SamplerOverride{}, output, failure);
            };
            if (!bind_11()) {
                return false;
            }
            const auto bind_12 = [&]() -> bool {
                std::uint32_t word_12 = 0;
                if (!file_word(packet, 8u, {}, 1u, word_12, failure)) {
                    return false;
                }
                if (!((word_12 & 0x400000u) == 0x400000u)) {
                    return true;
                }
                return image(packet, "l0_weight_mask", 74u, {}, true, {}, material::SamplerOverride{}, output, failure);
            };
            if (!bind_12()) {
                return false;
            }
            return true;
        }
        bool textures_19(const material_evidence::MaterialSnapshot &raw,
            const MaterialPacket &packet,
            const MaterialDemand &,
            bool coverage,
            NativeMaterialBindings &output,
            MaterialError &failure) {
            const auto bind_0 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u && raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_0 = 0;
                if (!file_word(packet, 85u, {}, 0u, word_0, failure)) {
                    return false;
                }
                if (!((word_0 & 0x80u) == 0x80u)) {
                    return true;
                }
                return image(packet,
                    "af43_l0_color",
                    71u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_0()) {
                return false;
            }
            const auto bind_1 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                return image(packet,
                    "af43_l0_gate",
                    81u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_1()) {
                return false;
            }
            const auto bind_2 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u && raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_2 = 0;
                if (!file_word(packet, 85u, {}, 0u, word_2, failure)) {
                    return false;
                }
                if (!((word_2 & 0x100u) == 0x100u)) {
                    return true;
                }
                return image(packet,
                    "af43_l0_normal",
                    72u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_2()) {
                return false;
            }
            const auto bind_3 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                return image(packet,
                    "af43_l0_side",
                    78u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_3()) {
                return false;
            }
            const auto bind_4 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u && raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_4 = 0;
                if (!file_word(packet, 85u, {}, 0u, word_4, failure)) {
                    return false;
                }
                if (!((word_4 & 0x1000u) == 0x1000u)) {
                    return true;
                }
                return image(packet,
                    "af43_l0_tint",
                    76u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_4()) {
                return false;
            }
            const auto bind_5 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u && raw.gpu.layer_count > 1u)) {
                    return true;
                }
                std::uint32_t word_5 = 0;
                if (!file_word(packet, 96u, {}, 0u, word_5, failure)) {
                    return false;
                }
                if (!((word_5 & 0x80u) == 0x80u)) {
                    return true;
                }
                return image(packet,
                    "af43_l1_color",
                    87u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_5()) {
                return false;
            }
            const auto bind_6 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                return image(packet,
                    "af43_l1_gate",
                    97u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_6()) {
                return false;
            }
            const auto bind_7 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u && raw.gpu.layer_count > 1u)) {
                    return true;
                }
                std::uint32_t word_7 = 0;
                if (!file_word(packet, 96u, {}, 0u, word_7, failure)) {
                    return false;
                }
                if (!((word_7 & 0x400u) == 0x400u)) {
                    return true;
                }
                return image(packet,
                    "af43_l1_mask",
                    90u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_7()) {
                return false;
            }
            const auto bind_8 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u && raw.gpu.layer_count > 1u)) {
                    return true;
                }
                std::uint32_t word_8 = 0;
                if (!file_word(packet, 96u, {}, 0u, word_8, failure)) {
                    return false;
                }
                if (!((word_8 & 0x100u) == 0x100u)) {
                    return true;
                }
                return image(packet,
                    "af43_l1_normal",
                    88u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_8()) {
                return false;
            }
            const auto bind_9 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                return image(packet,
                    "af43_l1_side",
                    94u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_9()) {
                return false;
            }
            const auto bind_10 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u && raw.gpu.layer_count > 1u)) {
                    return true;
                }
                std::uint32_t word_10 = 0;
                if (!file_word(packet, 96u, {}, 0u, word_10, failure)) {
                    return false;
                }
                if (!((word_10 & 0x1000u) == 0x1000u)) {
                    return true;
                }
                return image(packet,
                    "af43_l1_tint",
                    92u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_10()) {
                return false;
            }
            const auto bind_11 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 2u && raw.gpu.layer_count > 2u)) {
                    return true;
                }
                std::uint32_t word_11 = 0;
                if (!file_word(packet, 107u, {}, 0u, word_11, failure)) {
                    return false;
                }
                if (!((word_11 & 0x80u) == 0x80u)) {
                    return true;
                }
                return image(packet,
                    "af43_l2_color",
                    103u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_11()) {
                return false;
            }
            const auto bind_12 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 2u)) {
                    return true;
                }
                return image(packet,
                    "af43_l2_gate",
                    113u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_12()) {
                return false;
            }
            const auto bind_13 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 2u && raw.gpu.layer_count > 2u)) {
                    return true;
                }
                std::uint32_t word_13 = 0;
                if (!file_word(packet, 107u, {}, 0u, word_13, failure)) {
                    return false;
                }
                if (!((word_13 & 0x400u) == 0x400u)) {
                    return true;
                }
                return image(packet,
                    "af43_l2_mask",
                    106u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_13()) {
                return false;
            }
            const auto bind_14 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 2u && raw.gpu.layer_count > 2u)) {
                    return true;
                }
                std::uint32_t word_14 = 0;
                if (!file_word(packet, 107u, {}, 0u, word_14, failure)) {
                    return false;
                }
                if (!((word_14 & 0x100u) == 0x100u)) {
                    return true;
                }
                return image(packet,
                    "af43_l2_normal",
                    104u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_14()) {
                return false;
            }
            const auto bind_15 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 2u)) {
                    return true;
                }
                return image(packet,
                    "af43_l2_side",
                    110u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_15()) {
                return false;
            }
            const auto bind_16 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 2u && raw.gpu.layer_count > 2u)) {
                    return true;
                }
                std::uint32_t word_16 = 0;
                if (!file_word(packet, 107u, {}, 0u, word_16, failure)) {
                    return false;
                }
                if (!((word_16 & 0x1000u) == 0x1000u)) {
                    return true;
                }
                return image(packet,
                    "af43_l2_tint",
                    108u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_16()) {
                return false;
            }
            const auto bind_17 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u && raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_17 = 0;
                if (!file_word(packet, 85u, {}, 0u, word_17, failure)) {
                    return false;
                }
                if (!((word_17 & 0x80u) == 0x80u)) {
                    return true;
                }
                return image(packet, "l0_color", 71u, {}, true, {}, material::SamplerOverride{}, output, failure);
            };
            if (!bind_17()) {
                return false;
            }
            const auto bind_18 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u && raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_18 = 0;
                if (!file_word(packet, 85u, {}, 0u, word_18, failure)) {
                    return false;
                }
                if (!((word_18 & 0x200u) == 0x200u)) {
                    return true;
                }
                return image(packet, "l0_emissive", 73u, {}, true, {}, material::SamplerOverride{}, output, failure);
            };
            if (!bind_18()) {
                return false;
            }
            const auto bind_19 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u && raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_19 = 0;
                if (!file_word(packet, 85u, {}, 0u, word_19, failure)) {
                    return false;
                }
                if (!((word_19 & 0x100u) == 0x100u)) {
                    return true;
                }
                return image(packet, "l0_normal", 72u, {}, true, {}, material::SamplerOverride{}, output, failure);
            };
            if (!bind_19()) {
                return false;
            }
            const auto bind_20 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u && coverage)) {
                    return true;
                }
                return image(
                    packet, "l0_opacity_mask", 74u, {}, true, {}, material::SamplerOverride{}, output, failure);
            };
            if (!bind_20()) {
                return false;
            }
            const auto bind_21 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u && raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_21 = 0;
                if (!file_word(packet, 85u, {}, 0u, word_21, failure)) {
                    return false;
                }
                if (!((word_21 & 0x1000u) == 0x1000u)) {
                    return true;
                }
                return image(packet, "l0_tint_mask", 76u, {}, true, {}, material::SamplerOverride{}, output, failure);
            };
            if (!bind_21()) {
                return false;
            }
            const auto bind_22 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u && raw.gpu.layer_count > 1u)) {
                    return true;
                }
                std::uint32_t word_22 = 0;
                if (!file_word(packet, 96u, {}, 0u, word_22, failure)) {
                    return false;
                }
                if (!((word_22 & 0x80u) == 0x80u)) {
                    return true;
                }
                return image(packet, "l1_color", 87u, {}, true, {}, material::SamplerOverride{}, output, failure);
            };
            if (!bind_22()) {
                return false;
            }
            const auto bind_23 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u && raw.gpu.layer_count > 1u)) {
                    return true;
                }
                std::uint32_t word_23 = 0;
                if (!file_word(packet, 96u, {}, 1u, word_23, failure)) {
                    return false;
                }
                if (!((word_23 & 0x2000u) == 0x2000u)) {
                    return true;
                }
                return image(packet, "l1_gate", 97u, {}, true, {}, material::SamplerOverride{}, output, failure);
            };
            if (!bind_23()) {
                return false;
            }
            const auto bind_24 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u && raw.gpu.layer_count > 1u)) {
                    return true;
                }
                std::uint32_t word_24 = 0;
                if (!file_word(packet, 96u, {}, 0u, word_24, failure)) {
                    return false;
                }
                if (!((word_24 & 0x400u) == 0x400u)) {
                    return true;
                }
                return image(packet, "l1_mask", 90u, {}, true, {}, material::SamplerOverride{}, output, failure);
            };
            if (!bind_24()) {
                return false;
            }
            const auto bind_25 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u && raw.gpu.layer_count > 1u)) {
                    return true;
                }
                std::uint32_t word_25 = 0;
                if (!file_word(packet, 96u, {}, 0u, word_25, failure)) {
                    return false;
                }
                if (!((word_25 & 0x100u) == 0x100u)) {
                    return true;
                }
                return image(packet, "l1_normal", 88u, {}, true, {}, material::SamplerOverride{}, output, failure);
            };
            if (!bind_25()) {
                return false;
            }
            const auto bind_26 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u && raw.gpu.layer_count > 1u)) {
                    return true;
                }
                std::uint32_t word_26 = 0;
                if (!file_word(packet, 96u, {}, 0u, word_26, failure)) {
                    return false;
                }
                if (!((word_26 & 0x1000u) == 0x1000u)) {
                    return true;
                }
                return image(packet, "l1_tint_mask", 92u, {}, true, {}, material::SamplerOverride{}, output, failure);
            };
            if (!bind_26()) {
                return false;
            }
            const auto bind_27 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 2u && raw.gpu.layer_count > 2u)) {
                    return true;
                }
                std::uint32_t word_27 = 0;
                if (!file_word(packet, 107u, {}, 0u, word_27, failure)) {
                    return false;
                }
                if (!((word_27 & 0x80u) == 0x80u)) {
                    return true;
                }
                return image(packet, "l2_color", 103u, {}, true, {}, material::SamplerOverride{}, output, failure);
            };
            if (!bind_27()) {
                return false;
            }
            const auto bind_28 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 2u && raw.gpu.layer_count > 2u)) {
                    return true;
                }
                std::uint32_t word_28 = 0;
                if (!file_word(packet, 107u, {}, 1u, word_28, failure)) {
                    return false;
                }
                if (!((word_28 & 0x2000u) == 0x2000u)) {
                    return true;
                }
                return image(packet, "l2_gate", 113u, {}, true, {}, material::SamplerOverride{}, output, failure);
            };
            if (!bind_28()) {
                return false;
            }
            const auto bind_29 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 2u && raw.gpu.layer_count > 2u)) {
                    return true;
                }
                std::uint32_t word_29 = 0;
                if (!file_word(packet, 107u, {}, 0u, word_29, failure)) {
                    return false;
                }
                if (!((word_29 & 0x400u) == 0x400u)) {
                    return true;
                }
                return image(packet, "l2_mask", 106u, {}, true, {}, material::SamplerOverride{}, output, failure);
            };
            if (!bind_29()) {
                return false;
            }
            const auto bind_30 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 2u && raw.gpu.layer_count > 2u)) {
                    return true;
                }
                std::uint32_t word_30 = 0;
                if (!file_word(packet, 107u, {}, 0u, word_30, failure)) {
                    return false;
                }
                if (!((word_30 & 0x100u) == 0x100u)) {
                    return true;
                }
                return image(packet, "l2_normal", 104u, {}, true, {}, material::SamplerOverride{}, output, failure);
            };
            if (!bind_30()) {
                return false;
            }
            const auto bind_31 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 2u && raw.gpu.layer_count > 2u)) {
                    return true;
                }
                std::uint32_t word_31 = 0;
                if (!file_word(packet, 107u, {}, 0u, word_31, failure)) {
                    return false;
                }
                if (!((word_31 & 0x1000u) == 0x1000u)) {
                    return true;
                }
                return image(packet, "l2_tint_mask", 108u, {}, true, {}, material::SamplerOverride{}, output, failure);
            };
            if (!bind_31()) {
                return false;
            }
            return true;
        }
        bool textures_20(const material_evidence::MaterialSnapshot &,
            const MaterialPacket &packet,
            const MaterialDemand &,
            bool,
            NativeMaterialBindings &output,
            MaterialError &failure) {
            const auto bind_0 = [&]() -> bool {
                return image(packet,
                    "color",
                    71u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_0()) {
                return false;
            }
            const auto bind_1 = [&]() -> bool {
                return image(packet,
                    "mask",
                    74u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_1()) {
                return false;
            }
            const auto bind_2 = [&]() -> bool {
                return image(packet,
                    "normal",
                    72u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_2()) {
                return false;
            }
            const auto bind_3 = [&]() -> bool {
                return image(packet,
                    "primary_color",
                    71u,
                    {},
                    true,
                    material::TextureView::linear,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_3()) {
                return false;
            }
            const auto bind_4 = [&]() -> bool {
                return image(packet,
                    "side",
                    78u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_4()) {
                return false;
            }
            return true;
        }
        bool textures_21(const material_evidence::MaterialSnapshot &,
            const MaterialPacket &packet,
            const MaterialDemand &,
            bool,
            NativeMaterialBindings &output,
            MaterialError &failure) {
            const auto bind_0 = [&]() -> bool {
                return image(packet,
                    "color",
                    71u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_0()) {
                return false;
            }
            const auto bind_1 = [&]() -> bool {
                return image(packet,
                    "l0_color",
                    71u,
                    {},
                    true,
                    material::TextureView::linear,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_1()) {
                return false;
            }
            const auto bind_2 = [&]() -> bool {
                return image(packet,
                    "l0_normal",
                    72u,
                    {},
                    true,
                    material::TextureView::linear,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_2()) {
                return false;
            }
            const auto bind_3 = [&]() -> bool {
                return image(packet,
                    "l0_opacity_mask",
                    74u,
                    {},
                    true,
                    material::TextureView::linear,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_3()) {
                return false;
            }
            const auto bind_4 = [&]() -> bool {
                return image(packet,
                    "mask",
                    74u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_4()) {
                return false;
            }
            const auto bind_5 = [&]() -> bool {
                return image(packet,
                    "normal",
                    72u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_5()) {
                return false;
            }
            const auto bind_6 = [&]() -> bool {
                return image(packet,
                    "side",
                    78u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_6()) {
                return false;
            }
            return true;
        }
        bool textures_22(const material_evidence::MaterialSnapshot &,
            const MaterialPacket &packet,
            const MaterialDemand &,
            bool,
            NativeMaterialBindings &output,
            MaterialError &failure) {
            const auto bind_0 = [&]() -> bool {
                return image(packet,
                    "color",
                    71u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_0()) {
                return false;
            }
            const auto bind_1 = [&]() -> bool {
                return image(packet,
                    "layer_mask",
                    74u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_1()) {
                return false;
            }
            const auto bind_2 = [&]() -> bool {
                return image(packet,
                    "normal",
                    72u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_2()) {
                return false;
            }
            const auto bind_3 = [&]() -> bool {
                return image(packet,
                    "weight",
                    81u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_3()) {
                return false;
            }
            return true;
        }
        bool textures_23(const material_evidence::MaterialSnapshot &,
            const MaterialPacket &packet,
            const MaterialDemand &,
            bool,
            NativeMaterialBindings &output,
            MaterialError &failure) {
            const auto bind_0 = [&]() -> bool {
                return image(packet,
                    "prefix_mask",
                    5u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_0()) {
                return false;
            }
            const auto bind_1 = [&]() -> bool {
                return image(packet,
                    "side",
                    78u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_1()) {
                return false;
            }
            const auto bind_2 = [&]() -> bool {
                return image(packet,
                    "weight",
                    81u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_2()) {
                return false;
            }
            return true;
        }
        bool textures_24(const material_evidence::MaterialSnapshot &raw,
            const MaterialPacket &packet,
            const MaterialDemand &,
            bool coverage,
            NativeMaterialBindings &output,
            MaterialError &failure) {
            const auto bind_0 = [&]() -> bool {
                return image(packet,
                    "e662_color",
                    71u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_0()) {
                return false;
            }
            const auto bind_1 = [&]() -> bool {
                std::uint32_t word_1 = 0;
                if (!file_word(packet, 8u, {}, 0u, word_1, failure)) {
                    return false;
                }
                if (!((word_1 & 0x40000000u) == 0x40000000u)) {
                    return true;
                }
                return image(packet,
                    "e662_global_mask",
                    18u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_1()) {
                return false;
            }
            const auto bind_2 = [&]() -> bool {
                return image(packet,
                    "e662_mask",
                    5u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_2()) {
                return false;
            }
            const auto bind_3 = [&]() -> bool {
                return image(packet,
                    "e662_normal",
                    72u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_3()) {
                return false;
            }
            const auto bind_4 = [&]() -> bool {
                return image(packet,
                    "e662_side",
                    78u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_4()) {
                return false;
            }
            const auto bind_5 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_5 = 0;
                if (!file_word(packet, 85u, {}, 0u, word_5, failure)) {
                    return false;
                }
                if (!((word_5 & 0x80u) == 0x80u)) {
                    return true;
                }
                return image(packet, "l0_color", 71u, {}, true, {}, material::SamplerOverride{}, output, failure);
            };
            if (!bind_5()) {
                return false;
            }
            const auto bind_6 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_6 = 0;
                if (!file_word(packet, 85u, {}, 0u, word_6, failure)) {
                    return false;
                }
                if (!((word_6 & 0x200u) == 0x200u)) {
                    return true;
                }
                return image(packet, "l0_emissive", 73u, {}, true, {}, material::SamplerOverride{}, output, failure);
            };
            if (!bind_6()) {
                return false;
            }
            const auto bind_7 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_7 = 0;
                if (!file_word(packet, 85u, {}, 0u, word_7, failure)) {
                    return false;
                }
                if (!((word_7 & 0x100u) == 0x100u)) {
                    return true;
                }
                return image(packet, "l0_normal", 72u, {}, true, {}, material::SamplerOverride{}, output, failure);
            };
            if (!bind_7()) {
                return false;
            }
            const auto bind_8 = [&]() -> bool {
                if (!(coverage)) {
                    return true;
                }
                return image(
                    packet, "l0_opacity_mask", 74u, {}, true, {}, material::SamplerOverride{}, output, failure);
            };
            if (!bind_8()) {
                return false;
            }
            const auto bind_9 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_9 = 0;
                if (!file_word(packet, 85u, {}, 0u, word_9, failure)) {
                    return false;
                }
                if (!((word_9 & 0x1000u) == 0x1000u)) {
                    return true;
                }
                return image(packet, "l0_tint_mask", 76u, {}, true, {}, material::SamplerOverride{}, output, failure);
            };
            if (!bind_9()) {
                return false;
            }
            return true;
        }
        bool textures_25(const material_evidence::MaterialSnapshot &raw,
            const MaterialPacket &packet,
            const MaterialDemand &,
            bool coverage,
            NativeMaterialBindings &output,
            MaterialError &failure) {
            const auto bind_0 = [&]() -> bool {
                return image(packet,
                    "f586c_side",
                    78u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_0()) {
                return false;
            }
            const auto bind_1 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_1 = 0;
                if (!file_word(packet, 85u, {}, 0u, word_1, failure)) {
                    return false;
                }
                if (!((word_1 & 0x80u) == 0x80u)) {
                    return true;
                }
                return image(packet,
                    "l0_color",
                    71u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_1()) {
                return false;
            }
            const auto bind_2 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_2 = 0;
                if (!file_word(packet, 85u, {}, 0u, word_2, failure)) {
                    return false;
                }
                if (!((word_2 & 0x200u) == 0x200u)) {
                    return true;
                }
                return image(packet, "l0_emissive", 73u, {}, true, {}, material::SamplerOverride{}, output, failure);
            };
            if (!bind_2()) {
                return false;
            }
            const auto bind_3 = [&]() -> bool {
                std::uint32_t word_3 = 0;
                if (!file_word(packet, 8u, {}, 1u, word_3, failure)) {
                    return false;
                }
                if (!((word_3 & 0x400000u) == 0x400000u)) {
                    return true;
                }
                return image(packet, "l0_gate", 81u, {}, true, {}, material::SamplerOverride{}, output, failure);
            };
            if (!bind_3()) {
                return false;
            }
            const auto bind_4 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_4 = 0;
                if (!file_word(packet, 85u, {}, 0u, word_4, failure)) {
                    return false;
                }
                if (!((word_4 & 0x100u) == 0x100u)) {
                    return true;
                }
                return image(packet,
                    "l0_normal",
                    72u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_4()) {
                return false;
            }
            const auto bind_5 = [&]() -> bool {
                if (!(coverage)) {
                    return true;
                }
                return image(
                    packet, "l0_opacity_mask", 74u, {}, true, {}, material::SamplerOverride{}, output, failure);
            };
            if (!bind_5()) {
                return false;
            }
            const auto bind_6 = [&]() -> bool {
                std::uint32_t word_6 = 0;
                if (!file_word(packet, 8u, {}, 1u, word_6, failure)) {
                    return false;
                }
                if (!((word_6 & 0x400000u) == 0x400000u)) {
                    return true;
                }
                return image(packet, "l0_side", 78u, {}, true, {}, material::SamplerOverride{}, output, failure);
            };
            if (!bind_6()) {
                return false;
            }
            const auto bind_7 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_7 = 0;
                if (!file_word(packet, 85u, {}, 0u, word_7, failure)) {
                    return false;
                }
                if (!((word_7 & 0x1000u) == 0x1000u)) {
                    return true;
                }
                return image(packet, "l0_tint_mask", 76u, {}, true, {}, material::SamplerOverride{}, output, failure);
            };
            if (!bind_7()) {
                return false;
            }
            const auto bind_8 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_8 = 0;
                if (!file_word(packet, 85u, {}, 0u, word_8, failure)) {
                    return false;
                }
                if (!((word_8 & 0x2000u) == 0x2000u)) {
                    return true;
                }
                return image(
                    packet, "l0_transmission", 77u, {}, true, {}, material::SamplerOverride{}, output, failure);
            };
            if (!bind_8()) {
                return false;
            }
            const auto bind_9 = [&]() -> bool {
                std::uint32_t word_9 = 0;
                if (!file_word(packet, 8u, {}, 1u, word_9, failure)) {
                    return false;
                }
                if (!((word_9 & 0x400000u) == 0x400000u)) {
                    return true;
                }
                return image(packet, "l0_weight_mask", 74u, {}, true, {}, material::SamplerOverride{}, output, failure);
            };
            if (!bind_9()) {
                return false;
            }
            return true;
        }
        bool textures_26(const material_evidence::MaterialSnapshot &raw,
            const MaterialPacket &packet,
            const MaterialDemand &demand,
            bool,
            NativeMaterialBindings &output,
            MaterialError &failure) {
            const auto bind_0 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(0u, "color", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l0_color",
                    71u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_0()) {
                return false;
            }
            const auto bind_1 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(0u, "emission", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l0_emissive",
                    73u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_1()) {
                return false;
            }
            const auto bind_2 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(0u, "normal", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l0_normal",
                    72u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_2()) {
                return false;
            }
            const auto bind_3 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(0u, "tint_mask", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l0_tint_mask",
                    76u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_3()) {
                return false;
            }
            return true;
        }
        bool textures_27(const material_evidence::MaterialSnapshot &raw,
            const MaterialPacket &packet,
            const MaterialDemand &demand,
            bool,
            NativeMaterialBindings &output,
            MaterialError &failure) {
            const auto bind_0 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(0u, "color", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l0_color",
                    71u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_0()) {
                return false;
            }
            const auto bind_1 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(0u, "emission", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l0_emissive",
                    73u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_1()) {
                return false;
            }
            const auto bind_2 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(0u, "normal", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l0_normal",
                    72u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_2()) {
                return false;
            }
            const auto bind_3 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(0u, "ready_transport", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l0_side",
                    78u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_3()) {
                return false;
            }
            const auto bind_4 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(0u, "ready", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l0_thin",
                    77u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_4()) {
                return false;
            }
            const auto bind_5 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(0u, "tint_mask", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l0_tint_mask",
                    76u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_5()) {
                return false;
            }
            return true;
        }
        bool textures_28(const material_evidence::MaterialSnapshot &raw,
            const MaterialPacket &packet,
            const MaterialDemand &demand,
            bool,
            NativeMaterialBindings &output,
            MaterialError &failure) {
            const auto bind_0 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(0u, "color", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l0_color",
                    71u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_0()) {
                return false;
            }
            const auto bind_1 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(0u, "emission", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l0_emissive",
                    73u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_1()) {
                return false;
            }
            const auto bind_2 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(0u, "normal", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l0_normal",
                    72u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_2()) {
                return false;
            }
            const auto bind_3 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(0u, "ready_thickness", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l0_side",
                    78u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_3()) {
                return false;
            }
            const auto bind_4 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(0u, "ready", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l0_thin",
                    77u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_4()) {
                return false;
            }
            const auto bind_5 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(0u, "tint_mask", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l0_tint_mask",
                    76u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_5()) {
                return false;
            }
            return true;
        }
        bool textures_29(const material_evidence::MaterialSnapshot &raw,
            const MaterialPacket &packet,
            const MaterialDemand &demand,
            bool,
            NativeMaterialBindings &output,
            MaterialError &failure) {
            const auto bind_0 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(0u, "color", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l0_color",
                    71u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_0()) {
                return false;
            }
            const auto bind_1 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(0u, "emission", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l0_emissive",
                    73u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_1()) {
                return false;
            }
            const auto bind_2 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(0u, "normal", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l0_normal",
                    72u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_2()) {
                return false;
            }
            const auto bind_3 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(0u, "ready_transport", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l0_side",
                    78u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_3()) {
                return false;
            }
            const auto bind_4 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(0u, "ready", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l0_thin",
                    77u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_4()) {
                return false;
            }
            const auto bind_5 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(0u, "tint_mask", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l0_tint_mask",
                    76u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_5()) {
                return false;
            }
            const auto bind_6 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(1u, "color", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l1_color",
                    87u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_6()) {
                return false;
            }
            const auto bind_7 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(1u, "gate", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l1_gate",
                    97u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_7()) {
                return false;
            }
            const auto bind_8 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(1u, "height", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l1_height",
                    91u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_8()) {
                return false;
            }
            const auto bind_9 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(1u, "mask", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l1_mask",
                    90u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_9()) {
                return false;
            }
            const auto bind_10 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(1u, "normal", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l1_normal",
                    88u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_10()) {
                return false;
            }
            const auto bind_11 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(1u, "ready_transport", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l1_side",
                    94u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_11()) {
                return false;
            }
            const auto bind_12 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(1u, "ready", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l1_thin",
                    93u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_12()) {
                return false;
            }
            const auto bind_13 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(1u, "tint_mask", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l1_tint_mask",
                    92u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_13()) {
                return false;
            }
            return true;
        }
        bool textures_30(const material_evidence::MaterialSnapshot &raw,
            const MaterialPacket &packet,
            const MaterialDemand &demand,
            bool,
            NativeMaterialBindings &output,
            MaterialError &failure) {
            const auto bind_0 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(0u, "color", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l0_color",
                    71u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_0()) {
                return false;
            }
            const auto bind_1 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(0u, "emission", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l0_emissive",
                    73u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_1()) {
                return false;
            }
            const auto bind_2 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(0u, "normal", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l0_normal",
                    72u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_2()) {
                return false;
            }
            const auto bind_3 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(0u, "ready_transport", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l0_side",
                    78u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_3()) {
                return false;
            }
            const auto bind_4 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(0u, "ready", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l0_thin",
                    77u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_4()) {
                return false;
            }
            const auto bind_5 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(0u, "tint_mask", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l0_tint_mask",
                    76u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_5()) {
                return false;
            }
            const auto bind_6 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(1u, "color", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l1_color",
                    87u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_6()) {
                return false;
            }
            const auto bind_7 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(1u, "gate", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l1_gate",
                    97u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_7()) {
                return false;
            }
            const auto bind_8 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(1u, "height", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l1_height",
                    91u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_8()) {
                return false;
            }
            const auto bind_9 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(1u, "mask", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l1_mask",
                    90u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_9()) {
                return false;
            }
            const auto bind_10 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(1u, "normal", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l1_normal",
                    88u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_10()) {
                return false;
            }
            const auto bind_11 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(1u, "ready_transport", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l1_side",
                    94u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_11()) {
                return false;
            }
            const auto bind_12 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(1u, "ready", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l1_thin",
                    93u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_12()) {
                return false;
            }
            const auto bind_13 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(1u, "tint_mask", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l1_tint_mask",
                    92u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_13()) {
                return false;
            }
            const auto bind_14 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 2u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(2u, "color", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l2_color",
                    103u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_14()) {
                return false;
            }
            const auto bind_15 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 2u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(2u, "gate", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l2_gate",
                    113u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_15()) {
                return false;
            }
            const auto bind_16 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 2u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(2u, "height", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l2_height",
                    107u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_16()) {
                return false;
            }
            const auto bind_17 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 2u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(2u, "mask", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l2_mask",
                    106u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_17()) {
                return false;
            }
            const auto bind_18 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 2u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(2u, "normal", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l2_normal",
                    104u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_18()) {
                return false;
            }
            const auto bind_19 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 2u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(2u, "ready_transport", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l2_side",
                    110u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_19()) {
                return false;
            }
            const auto bind_20 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 2u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(2u, "ready", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l2_thin",
                    109u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_20()) {
                return false;
            }
            const auto bind_21 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 2u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(2u, "tint_mask", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l2_tint_mask",
                    108u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_21()) {
                return false;
            }
            return true;
        }
        bool textures_31(const material_evidence::MaterialSnapshot &raw,
            const MaterialPacket &packet,
            const MaterialDemand &,
            bool,
            NativeMaterialBindings &output,
            MaterialError &failure) {
            const auto bind_0 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_0 = 0;
                if (!file_word(packet, 85u, {}, 0u, word_0, failure)) {
                    return false;
                }
                if (!((word_0 & 0x80u) == 0x80u)) {
                    return true;
                }
                return image(packet,
                    "l0_color",
                    71u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_0()) {
                return false;
            }
            const auto bind_1 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_1 = 0;
                if (!file_word(packet, 85u, {}, 0u, word_1, failure)) {
                    return false;
                }
                if (!((word_1 & 0x100u) == 0x100u)) {
                    return true;
                }
                return image(packet,
                    "l0_normal",
                    72u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_1()) {
                return false;
            }
            const auto bind_2 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_2 = 0;
                if (!file_word(packet, 85u, {}, 0u, word_2, failure)) {
                    return false;
                }
                if (!((word_2 & 0x1000u) == 0x1000u)) {
                    return true;
                }
                return image(packet,
                    "l0_tint_mask",
                    76u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_2()) {
                return false;
            }
            const auto bind_3 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                std::uint32_t word_3 = 0;
                if (!file_word(packet, 96u, {}, 0u, word_3, failure)) {
                    return false;
                }
                if (!((word_3 & 0x80u) == 0x80u)) {
                    return true;
                }
                return image(packet,
                    "l1_color",
                    87u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_3()) {
                return false;
            }
            const auto bind_4 = [&]() -> bool {
                return image(packet,
                    "l1_gate",
                    97u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_4()) {
                return false;
            }
            const auto bind_5 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                std::uint32_t word_5 = 0;
                if (!file_word(packet, 96u, {}, 0u, word_5, failure)) {
                    return false;
                }
                if (!((word_5 & 0x400u) == 0x400u)) {
                    return true;
                }
                return image(packet,
                    "l1_mask",
                    90u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_5()) {
                return false;
            }
            const auto bind_6 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                std::uint32_t word_6 = 0;
                if (!file_word(packet, 96u, {}, 0u, word_6, failure)) {
                    return false;
                }
                if (!((word_6 & 0x100u) == 0x100u)) {
                    return true;
                }
                return image(packet,
                    "l1_normal",
                    88u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_6()) {
                return false;
            }
            const auto bind_7 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                std::uint32_t word_7 = 0;
                if (!file_word(packet, 96u, {}, 0u, word_7, failure)) {
                    return false;
                }
                if (!((word_7 & 0x1000u) == 0x1000u)) {
                    return true;
                }
                return image(packet,
                    "l1_tint_mask",
                    92u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_7()) {
                return false;
            }
            return true;
        }
        bool textures_32(const material_evidence::MaterialSnapshot &raw,
            const MaterialPacket &packet,
            const MaterialDemand &demand,
            bool,
            NativeMaterialBindings &output,
            MaterialError &failure) {
            const auto bind_0 = [&]() -> bool {
                return image(packet,
                    "interior_array",
                    21u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_0()) {
                return false;
            }
            const auto bind_1 = [&]() -> bool {
                return image(packet,
                    "interior_mask",
                    22u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_1()) {
                return false;
            }
            const auto bind_2 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(0u, "color", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l0_color",
                    71u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_2()) {
                return false;
            }
            const auto bind_3 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(0u, "normal", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l0_normal",
                    72u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_3()) {
                return false;
            }
            const auto bind_4 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(0u, "tint_mask", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l0_tint_mask",
                    76u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_4()) {
                return false;
            }
            return true;
        }
        bool textures_33(const material_evidence::MaterialSnapshot &raw,
            const MaterialPacket &packet,
            const MaterialDemand &,
            bool,
            NativeMaterialBindings &output,
            MaterialError &failure) {
            const auto bind_0 = [&]() -> bool {
                return image(packet,
                    "interior",
                    21u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_0()) {
                return false;
            }
            const auto bind_1 = [&]() -> bool {
                return image(packet,
                    "interior_mask",
                    22u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_1()) {
                return false;
            }
            const auto bind_2 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_2 = 0;
                if (!file_word(packet, 85u, {}, 0u, word_2, failure)) {
                    return false;
                }
                if (!((word_2 & 0x80u) == 0x80u)) {
                    return true;
                }
                return image(packet,
                    "l0_color",
                    71u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_2()) {
                return false;
            }
            const auto bind_3 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_3 = 0;
                if (!file_word(packet, 85u, {}, 0u, word_3, failure)) {
                    return false;
                }
                if (!((word_3 & 0x100u) == 0x100u)) {
                    return true;
                }
                return image(packet,
                    "l0_normal",
                    72u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_3()) {
                return false;
            }
            const auto bind_4 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_4 = 0;
                if (!file_word(packet, 85u, {}, 0u, word_4, failure)) {
                    return false;
                }
                if (!((word_4 & 0x1000u) == 0x1000u)) {
                    return true;
                }
                return image(packet,
                    "l0_tint_mask",
                    76u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_4()) {
                return false;
            }
            return true;
        }
        bool textures_34(const material_evidence::MaterialSnapshot &raw,
            const MaterialPacket &packet,
            const MaterialDemand &,
            bool,
            NativeMaterialBindings &output,
            MaterialError &failure) {
            const auto bind_0 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_0 = 0;
                if (!file_word(packet, 85u, {}, 0u, word_0, failure)) {
                    return false;
                }
                if (!((word_0 & 0x80u) == 0x80u)) {
                    return true;
                }
                return image(packet,
                    "l0_color",
                    71u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_0()) {
                return false;
            }
            const auto bind_1 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_1 = 0;
                if (!file_word(packet, 85u, {}, 0u, word_1, failure)) {
                    return false;
                }
                if (!((word_1 & 0x200u) == 0x200u)) {
                    return true;
                }
                return image(packet,
                    "l0_emission",
                    73u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_1()) {
                return false;
            }
            const auto bind_2 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_2 = 0;
                if (!file_word(packet, 85u, {}, 0u, word_2, failure)) {
                    return false;
                }
                if (!((word_2 & 0x1000u) == 0x1000u)) {
                    return true;
                }
                return image(packet,
                    "l0_grade",
                    76u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_2()) {
                return false;
            }
            const auto bind_3 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_3 = 0;
                if (!file_word(packet, 85u, {}, 0u, word_3, failure)) {
                    return false;
                }
                if (!((word_3 & 0x74000u) != 0u)) {
                    return true;
                }
                return image(packet,
                    "l0_medium",
                    78u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_3()) {
                return false;
            }
            const auto bind_4 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_4 = 0;
                if (!file_word(packet, 85u, {}, 0u, word_4, failure)) {
                    return false;
                }
                if (!((word_4 & 0x100u) == 0x100u)) {
                    return true;
                }
                return image(packet,
                    "l0_normal",
                    72u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_4()) {
                return false;
            }
            const auto bind_5 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                std::uint32_t word_5 = 0;
                if (!file_word(packet, 96u, {}, 0u, word_5, failure)) {
                    return false;
                }
                if (!((word_5 & 0x80u) == 0x80u)) {
                    return true;
                }
                return image(packet,
                    "l1_color",
                    87u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_5()) {
                return false;
            }
            const auto bind_6 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                std::uint32_t word_6 = 0;
                if (!file_word(packet, 96u, {}, 0u, word_6, failure)) {
                    return false;
                }
                if (!((word_6 & 0x200u) == 0x200u)) {
                    return true;
                }
                return image(packet,
                    "l1_emission",
                    89u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_6()) {
                return false;
            }
            const auto bind_7 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                return image(packet,
                    "l1_gate",
                    97u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_7()) {
                return false;
            }
            const auto bind_8 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                std::uint32_t word_8 = 0;
                if (!file_word(packet, 96u, {}, 0u, word_8, failure)) {
                    return false;
                }
                if (!((word_8 & 0x1000u) == 0x1000u)) {
                    return true;
                }
                return image(packet,
                    "l1_grade",
                    92u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_8()) {
                return false;
            }
            const auto bind_9 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                std::uint32_t word_9 = 0;
                if (!file_word(packet, 96u, {}, 0u, word_9, failure)) {
                    return false;
                }
                if (!((word_9 & 0x800u) == 0x800u)) {
                    return true;
                }
                return image(packet,
                    "l1_height",
                    91u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_9()) {
                return false;
            }
            const auto bind_10 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                std::uint32_t word_10 = 0;
                if (!file_word(packet, 96u, {}, 0u, word_10, failure)) {
                    return false;
                }
                if (!((word_10 & 0x400u) == 0x400u)) {
                    return true;
                }
                return image(packet,
                    "l1_mask",
                    90u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_10()) {
                return false;
            }
            const auto bind_11 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                std::uint32_t word_11 = 0;
                if (!file_word(packet, 96u, {}, 0u, word_11, failure)) {
                    return false;
                }
                if (!((word_11 & 0x74000u) != 0u)) {
                    return true;
                }
                return image(packet,
                    "l1_medium",
                    94u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_11()) {
                return false;
            }
            const auto bind_12 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                std::uint32_t word_12 = 0;
                if (!file_word(packet, 96u, {}, 0u, word_12, failure)) {
                    return false;
                }
                if (!((word_12 & 0x100u) == 0x100u)) {
                    return true;
                }
                return image(packet,
                    "l1_normal",
                    88u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_12()) {
                return false;
            }
            return true;
        }
        bool textures_35(const material_evidence::MaterialSnapshot &raw,
            const MaterialPacket &packet,
            const MaterialDemand &demand,
            bool,
            NativeMaterialBindings &output,
            MaterialError &failure) {
            const auto bind_0 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(0u, "color", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l0_color",
                    71u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_0()) {
                return false;
            }
            const auto bind_1 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(0u, "emission", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l0_emissive",
                    73u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_1()) {
                return false;
            }
            const auto bind_2 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(0u, "normal", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l0_normal",
                    72u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_2()) {
                return false;
            }
            const auto bind_3 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(0u, "ready_thickness", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l0_side",
                    78u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_3()) {
                return false;
            }
            const auto bind_4 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(0u, "ready", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l0_thin",
                    77u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_4()) {
                return false;
            }
            const auto bind_5 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(0u, "tint_mask", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l0_tint_mask",
                    76u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_5()) {
                return false;
            }
            const auto bind_6 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(1u, "color", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l1_color",
                    87u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_6()) {
                return false;
            }
            const auto bind_7 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(1u, "emission", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l1_emissive",
                    89u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_7()) {
                return false;
            }
            const auto bind_8 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(1u, "gate", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l1_gate",
                    97u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_8()) {
                return false;
            }
            const auto bind_9 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(1u, "height", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l1_height",
                    91u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_9()) {
                return false;
            }
            const auto bind_10 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(1u, "mask", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l1_mask",
                    90u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_10()) {
                return false;
            }
            const auto bind_11 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(1u, "normal", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l1_normal",
                    88u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_11()) {
                return false;
            }
            const auto bind_12 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(1u, "tint_mask", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l1_tint_mask",
                    92u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_12()) {
                return false;
            }
            return true;
        }
        bool textures_36(const material_evidence::MaterialSnapshot &raw,
            const MaterialPacket &packet,
            const MaterialDemand &demand,
            bool,
            NativeMaterialBindings &output,
            MaterialError &failure) {
            const auto bind_0 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(0u, "color", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l0_color",
                    71u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_0()) {
                return false;
            }
            const auto bind_1 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(0u, "emission", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l0_emissive",
                    73u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_1()) {
                return false;
            }
            const auto bind_2 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(0u, "normal", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l0_normal",
                    72u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_2()) {
                return false;
            }
            const auto bind_3 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(0u, "side_response", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l0_side",
                    78u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_3()) {
                return false;
            }
            const auto bind_4 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(0u, "tint_mask", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l0_tint_mask",
                    76u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_4()) {
                return false;
            }
            const auto bind_5 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(1u, "color", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l1_color",
                    87u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_5()) {
                return false;
            }
            const auto bind_6 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(1u, "emission", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l1_emissive",
                    89u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_6()) {
                return false;
            }
            const auto bind_7 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(1u, "gate", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l1_gate",
                    97u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_7()) {
                return false;
            }
            const auto bind_8 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(1u, "height", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l1_height",
                    91u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_8()) {
                return false;
            }
            const auto bind_9 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(1u, "mask", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l1_mask",
                    90u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_9()) {
                return false;
            }
            const auto bind_10 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(1u, "normal", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l1_normal",
                    88u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_10()) {
                return false;
            }
            const auto bind_11 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(1u, "side_response", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l1_side",
                    94u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_11()) {
                return false;
            }
            const auto bind_12 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(1u, "tint_mask", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l1_tint_mask",
                    92u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_12()) {
                return false;
            }
            const auto bind_13 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 2u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(2u, "color", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l2_color",
                    103u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_13()) {
                return false;
            }
            const auto bind_14 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 2u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(2u, "emission", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l2_emissive",
                    105u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_14()) {
                return false;
            }
            const auto bind_15 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 2u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(2u, "gate", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l2_gate",
                    113u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_15()) {
                return false;
            }
            const auto bind_16 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 2u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(2u, "height", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l2_height",
                    107u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_16()) {
                return false;
            }
            const auto bind_17 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 2u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(2u, "mask", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l2_mask",
                    106u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_17()) {
                return false;
            }
            const auto bind_18 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 2u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(2u, "normal", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l2_normal",
                    104u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_18()) {
                return false;
            }
            const auto bind_19 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 2u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(2u, "side_response", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l2_side",
                    110u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_19()) {
                return false;
            }
            const auto bind_20 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 2u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(2u, "tint_mask", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l2_tint_mask",
                    108u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_20()) {
                return false;
            }
            const auto bind_21 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 3u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(3u, "color", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l3_color",
                    119u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_21()) {
                return false;
            }
            const auto bind_22 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 3u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(3u, "emission", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l3_emissive",
                    121u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_22()) {
                return false;
            }
            const auto bind_23 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 3u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(3u, "gate", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l3_gate",
                    129u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_23()) {
                return false;
            }
            const auto bind_24 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 3u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(3u, "height", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l3_height",
                    123u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_24()) {
                return false;
            }
            const auto bind_25 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 3u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(3u, "mask", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l3_mask",
                    122u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_25()) {
                return false;
            }
            const auto bind_26 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 3u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(3u, "normal", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l3_normal",
                    120u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_26()) {
                return false;
            }
            const auto bind_27 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 3u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(3u, "side_response", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l3_side",
                    126u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_27()) {
                return false;
            }
            const auto bind_28 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 3u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(3u, "tint_mask", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l3_tint_mask",
                    124u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_28()) {
                return false;
            }
            return true;
        }
        bool textures_37(const material_evidence::MaterialSnapshot &raw,
            const MaterialPacket &packet,
            const MaterialDemand &,
            bool,
            NativeMaterialBindings &output,
            MaterialError &failure) {
            const auto bind_0 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                return image(packet,
                    "l0_color",
                    71u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_0()) {
                return false;
            }
            const auto bind_1 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                return image(packet,
                    "l0_normal",
                    72u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_1()) {
                return false;
            }
            const auto bind_2 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                return image(packet,
                    "l0_side",
                    78u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_2()) {
                return false;
            }
            const auto bind_3 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u && raw.gpu.layer_count > 1u)) {
                    return true;
                }
                std::uint32_t word_3 = 0;
                if (!file_word(packet, 96u, {}, 0u, word_3, failure)) {
                    return false;
                }
                if (!((word_3 & 0x80u) == 0x80u)) {
                    return true;
                }
                return image(packet,
                    "l1_color",
                    87u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_3()) {
                return false;
            }
            const auto bind_4 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                return image(packet,
                    "l1_gate",
                    97u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_4()) {
                return false;
            }
            const auto bind_5 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u && raw.gpu.layer_count > 1u)) {
                    return true;
                }
                std::uint32_t word_5 = 0;
                if (!file_word(packet, 96u, {}, 0u, word_5, failure)) {
                    return false;
                }
                if (!((word_5 & 0x800u) == 0x800u)) {
                    return true;
                }
                return image(packet,
                    "l1_height",
                    91u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_5()) {
                return false;
            }
            const auto bind_6 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                return image(packet,
                    "l1_normal",
                    88u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_6()) {
                return false;
            }
            return true;
        }
        bool textures_38(const material_evidence::MaterialSnapshot &raw,
            const MaterialPacket &packet,
            const MaterialDemand &,
            bool,
            NativeMaterialBindings &output,
            MaterialError &failure) {
            const auto bind_0 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                return image(packet,
                    "l0_color",
                    71u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_0()) {
                return false;
            }
            const auto bind_1 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                return image(packet,
                    "l0_normal",
                    72u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_1()) {
                return false;
            }
            const auto bind_2 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                return image(packet,
                    "l0_side",
                    78u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_2()) {
                return false;
            }
            return true;
        }
        bool textures_39(const material_evidence::MaterialSnapshot &raw,
            const MaterialPacket &packet,
            const MaterialDemand &,
            bool,
            NativeMaterialBindings &output,
            MaterialError &failure) {
            const auto bind_0 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_0 = 0;
                if (!file_word(packet, 85u, {}, 0u, word_0, failure)) {
                    return false;
                }
                if (!((word_0 & 0x80u) == 0x80u)) {
                    return true;
                }
                return image(packet,
                    "l0_color",
                    71u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_0()) {
                return false;
            }
            const auto bind_1 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_1 = 0;
                if (!file_word(packet, 85u, {}, 0u, word_1, failure)) {
                    return false;
                }
                if (!((word_1 & 0x100u) == 0x100u)) {
                    return true;
                }
                return image(packet,
                    "l0_normal",
                    72u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_1()) {
                return false;
            }
            const auto bind_2 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_2 = 0;
                if (!file_word(packet, 85u, {}, 0u, word_2, failure)) {
                    return false;
                }
                if (!((word_2 & 0x1000u) == 0x1000u)) {
                    return true;
                }
                return image(packet,
                    "l0_tint",
                    76u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_2()) {
                return false;
            }
            const auto bind_3 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                std::uint32_t word_3 = 0;
                if (!file_word(packet, 96u, {}, 0u, word_3, failure)) {
                    return false;
                }
                if (!((word_3 & 0x80u) == 0x80u)) {
                    return true;
                }
                return image(packet,
                    "l1_color",
                    87u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_3()) {
                return false;
            }
            const auto bind_4 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                std::uint32_t word_4 = 0;
                if (!file_word(packet, 96u, {}, 1u, word_4, failure)) {
                    return false;
                }
                if (!((word_4 & 0x2000u) == 0x2000u)) {
                    return true;
                }
                return image(packet,
                    "l1_gate",
                    97u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_4()) {
                return false;
            }
            const auto bind_5 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                std::uint32_t word_5 = 0;
                if (!file_word(packet, 96u, {}, 0u, word_5, failure)) {
                    return false;
                }
                if (!((word_5 & 0x100u) == 0x100u)) {
                    return true;
                }
                return image(packet,
                    "l1_normal",
                    88u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_5()) {
                return false;
            }
            const auto bind_6 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                std::uint32_t word_6 = 0;
                if (!file_word(packet, 96u, {}, 0u, word_6, failure)) {
                    return false;
                }
                if (!((word_6 & 0x1000u) == 0x1000u)) {
                    return true;
                }
                return image(packet,
                    "l1_tint",
                    92u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_6()) {
                return false;
            }
            const auto bind_7 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 2u)) {
                    return true;
                }
                std::uint32_t word_7 = 0;
                if (!file_word(packet, 107u, {}, 0u, word_7, failure)) {
                    return false;
                }
                if (!((word_7 & 0x80u) == 0x80u)) {
                    return true;
                }
                return image(packet,
                    "l2_color",
                    103u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_7()) {
                return false;
            }
            const auto bind_8 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 2u)) {
                    return true;
                }
                std::uint32_t word_8 = 0;
                if (!file_word(packet, 107u, {}, 1u, word_8, failure)) {
                    return false;
                }
                if (!((word_8 & 0x2000u) == 0x2000u)) {
                    return true;
                }
                return image(packet,
                    "l2_gate",
                    113u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_8()) {
                return false;
            }
            const auto bind_9 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 2u)) {
                    return true;
                }
                std::uint32_t word_9 = 0;
                if (!file_word(packet, 107u, {}, 0u, word_9, failure)) {
                    return false;
                }
                if (!((word_9 & 0x100u) == 0x100u)) {
                    return true;
                }
                return image(packet,
                    "l2_normal",
                    104u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_9()) {
                return false;
            }
            const auto bind_10 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 2u)) {
                    return true;
                }
                std::uint32_t word_10 = 0;
                if (!file_word(packet, 107u, {}, 0u, word_10, failure)) {
                    return false;
                }
                if (!((word_10 & 0x1000u) == 0x1000u)) {
                    return true;
                }
                return image(packet,
                    "l2_tint",
                    108u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_10()) {
                return false;
            }
            return true;
        }
        bool textures_40(const material_evidence::MaterialSnapshot &raw,
            const MaterialPacket &packet,
            const MaterialDemand &,
            bool,
            NativeMaterialBindings &output,
            MaterialError &failure) {
            const auto bind_0 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_0 = 0;
                if (!file_word(packet, 85u, {}, 0u, word_0, failure)) {
                    return false;
                }
                if (!((word_0 & 0x80u) == 0x80u)) {
                    return true;
                }
                return image(packet,
                    "l0_color",
                    71u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_0()) {
                return false;
            }
            const auto bind_1 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_1 = 0;
                if (!file_word(packet, 85u, {}, 0u, word_1, failure)) {
                    return false;
                }
                if (!((word_1 & 0x200u) == 0x200u)) {
                    return true;
                }
                return image(packet,
                    "l0_emissive",
                    73u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_1()) {
                return false;
            }
            const auto bind_2 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_2 = 0;
                if (!file_word(packet, 85u, {}, 0u, word_2, failure)) {
                    return false;
                }
                if (!((word_2 & 0x100u) == 0x100u)) {
                    return true;
                }
                return image(packet,
                    "l0_normal",
                    72u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_2()) {
                return false;
            }
            const auto bind_3 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_3 = 0;
                if (!file_word(packet, 85u, {}, 0u, word_3, failure)) {
                    return false;
                }
                if (!((word_3 & 0x4000u) == 0x4000u)) {
                    return true;
                }
                return image(packet,
                    "l0_side",
                    78u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_3()) {
                return false;
            }
            const auto bind_4 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_4 = 0;
                if (!file_word(packet, 85u, {}, 0u, word_4, failure)) {
                    return false;
                }
                if (!((word_4 & 0x2000u) == 0x2000u)) {
                    return true;
                }
                return image(packet,
                    "l0_thin",
                    77u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_4()) {
                return false;
            }
            const auto bind_5 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_5 = 0;
                if (!file_word(packet, 85u, {}, 0u, word_5, failure)) {
                    return false;
                }
                if (!((word_5 & 0x1000u) == 0x1000u)) {
                    return true;
                }
                return image(packet,
                    "l0_tint_mask",
                    76u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_5()) {
                return false;
            }
            const auto bind_6 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                std::uint32_t word_6 = 0;
                if (!file_word(packet, 96u, {}, 0u, word_6, failure)) {
                    return false;
                }
                if (!((word_6 & 0x80u) == 0x80u)) {
                    return true;
                }
                return image(packet,
                    "l1_color",
                    87u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_6()) {
                return false;
            }
            const auto bind_7 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                std::uint32_t word_7 = 0;
                if (!file_word(packet, 96u, {}, 0u, word_7, failure)) {
                    return false;
                }
                if (!((word_7 & 0x200u) == 0x200u)) {
                    return true;
                }
                return image(packet,
                    "l1_emissive",
                    89u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_7()) {
                return false;
            }
            const auto bind_8 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                std::uint32_t word_8 = 0;
                if (!file_word(packet, 96u, {}, 1u, word_8, failure)) {
                    return false;
                }
                if (!((word_8 & 0x2000u) == 0x2000u)) {
                    return true;
                }
                return image(packet,
                    "l1_gate",
                    97u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_8()) {
                return false;
            }
            const auto bind_9 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                std::uint32_t word_9 = 0;
                if (!file_word(packet, 96u, {}, 0u, word_9, failure)) {
                    return false;
                }
                if (!((word_9 & 0x400u) == 0x400u)) {
                    return true;
                }
                return image(packet,
                    "l1_height",
                    90u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_9()) {
                return false;
            }
            const auto bind_10 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                std::uint32_t word_10 = 0;
                if (!file_word(packet, 96u, {}, 0u, word_10, failure)) {
                    return false;
                }
                if (!((word_10 & 0x100u) == 0x100u)) {
                    return true;
                }
                return image(packet,
                    "l1_normal",
                    88u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_10()) {
                return false;
            }
            const auto bind_11 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                std::uint32_t word_11 = 0;
                if (!file_word(packet, 96u, {}, 0u, word_11, failure)) {
                    return false;
                }
                if (!((word_11 & 0x4000u) == 0x4000u)) {
                    return true;
                }
                return image(packet,
                    "l1_side",
                    94u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_11()) {
                return false;
            }
            const auto bind_12 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                std::uint32_t word_12 = 0;
                if (!file_word(packet, 96u, {}, 0u, word_12, failure)) {
                    return false;
                }
                if (!((word_12 & 0x2000u) == 0x2000u)) {
                    return true;
                }
                return image(packet,
                    "l1_thin",
                    93u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_12()) {
                return false;
            }
            const auto bind_13 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                std::uint32_t word_13 = 0;
                if (!file_word(packet, 96u, {}, 0u, word_13, failure)) {
                    return false;
                }
                if (!((word_13 & 0x1000u) == 0x1000u)) {
                    return true;
                }
                return image(packet,
                    "l1_tint_mask",
                    92u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_13()) {
                return false;
            }
            const auto bind_14 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                std::uint32_t word_14 = 0;
                if (!file_word(packet, 96u, {}, 0u, word_14, failure)) {
                    return false;
                }
                if (!((word_14 & 0x800u) == 0x800u)) {
                    return true;
                }
                return image(packet,
                    "l1_weight_height",
                    91u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_14()) {
                return false;
            }
            return true;
        }
        bool textures_41(const material_evidence::MaterialSnapshot &raw,
            const MaterialPacket &packet,
            const MaterialDemand &,
            bool coverage,
            NativeMaterialBindings &output,
            MaterialError &failure) {
            const auto bind_0 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_0 = 0;
                if (!file_word(packet, 85u, {}, 0u, word_0, failure)) {
                    return false;
                }
                if (!((word_0 & 0x80u) == 0x80u)) {
                    return true;
                }
                return image(packet,
                    "l0_color",
                    71u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_0()) {
                return false;
            }
            const auto bind_1 = [&]() -> bool {
                if (!(coverage)) {
                    return true;
                }
                return image(packet,
                    "l0_coverage_mask",
                    74u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_1()) {
                return false;
            }
            const auto bind_2 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_2 = 0;
                if (!file_word(packet, 85u, {}, 0u, word_2, failure)) {
                    return false;
                }
                if (!((word_2 & 0x100u) == 0x100u)) {
                    return true;
                }
                return image(packet,
                    "l0_normal",
                    72u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_2()) {
                return false;
            }
            const auto bind_3 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_3 = 0;
                if (!file_word(packet, 85u, {}, 0u, word_3, failure)) {
                    return false;
                }
                if (!((word_3 & 0x74000u) != 0u)) {
                    return true;
                }
                return image(packet,
                    "l0_side",
                    78u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_3()) {
                return false;
            }
            const auto bind_4 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_4 = 0;
                if (!file_word(packet, 85u, {}, 0u, word_4, failure)) {
                    return false;
                }
                if (!((word_4 & 0x2000u) == 0x2000u)) {
                    return true;
                }
                return image(packet,
                    "l0_thin",
                    77u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_4()) {
                return false;
            }
            const auto bind_5 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_5 = 0;
                if (!file_word(packet, 85u, {}, 0u, word_5, failure)) {
                    return false;
                }
                if (!((word_5 & 0x1000u) == 0x1000u)) {
                    return true;
                }
                return image(packet,
                    "l0_tint_mask",
                    76u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_5()) {
                return false;
            }
            const auto bind_6 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                std::uint32_t word_6 = 0;
                if (!file_word(packet, 96u, {}, 0u, word_6, failure)) {
                    return false;
                }
                if (!((word_6 & 0x80u) == 0x80u)) {
                    return true;
                }
                return image(packet,
                    "l1_color",
                    87u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_6()) {
                return false;
            }
            const auto bind_7 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                std::uint32_t word_7 = 0;
                if (!file_word(packet, 96u, {}, 1u, word_7, failure)) {
                    return false;
                }
                if (!((word_7 & 0x2000u) == 0x2000u)) {
                    return true;
                }
                return image(packet,
                    "l1_gate",
                    97u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_7()) {
                return false;
            }
            const auto bind_8 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                std::uint32_t word_8 = 0;
                if (!file_word(packet, 96u, {}, 0u, word_8, failure)) {
                    return false;
                }
                if (!((word_8 & 0x800u) == 0x800u)) {
                    return true;
                }
                return image(packet,
                    "l1_height",
                    91u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_8()) {
                return false;
            }
            const auto bind_9 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                std::uint32_t word_9 = 0;
                if (!file_word(packet, 96u, {}, 0u, word_9, failure)) {
                    return false;
                }
                if (!((word_9 & 0x100u) == 0x100u)) {
                    return true;
                }
                return image(packet,
                    "l1_normal",
                    88u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_9()) {
                return false;
            }
            const auto bind_10 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                std::uint32_t word_10 = 0;
                if (!file_word(packet, 96u, {}, 0u, word_10, failure)) {
                    return false;
                }
                if (!((word_10 & 0x74000u) != 0u)) {
                    return true;
                }
                return image(packet,
                    "l1_side",
                    94u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_10()) {
                return false;
            }
            const auto bind_11 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                std::uint32_t word_11 = 0;
                if (!file_word(packet, 96u, {}, 0u, word_11, failure)) {
                    return false;
                }
                if (!((word_11 & 0x2000u) == 0x2000u)) {
                    return true;
                }
                return image(packet,
                    "l1_thin",
                    93u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_11()) {
                return false;
            }
            const auto bind_12 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                std::uint32_t word_12 = 0;
                if (!file_word(packet, 96u, {}, 0u, word_12, failure)) {
                    return false;
                }
                if (!((word_12 & 0x1000u) == 0x1000u)) {
                    return true;
                }
                return image(packet,
                    "l1_tint_mask",
                    92u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_12()) {
                return false;
            }
            const auto bind_13 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                std::uint32_t word_13 = 0;
                if (!file_word(packet, 96u, {}, 0u, word_13, failure)) {
                    return false;
                }
                if (!((word_13 & 0x400u) == 0x400u)) {
                    return true;
                }
                return image(packet,
                    "l1_weight_mask",
                    90u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_13()) {
                return false;
            }
            const auto bind_14 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 2u)) {
                    return true;
                }
                std::uint32_t word_14 = 0;
                if (!file_word(packet, 107u, {}, 0u, word_14, failure)) {
                    return false;
                }
                if (!((word_14 & 0x80u) == 0x80u)) {
                    return true;
                }
                return image(packet,
                    "l2_color",
                    103u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_14()) {
                return false;
            }
            const auto bind_15 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 2u)) {
                    return true;
                }
                std::uint32_t word_15 = 0;
                if (!file_word(packet, 107u, {}, 1u, word_15, failure)) {
                    return false;
                }
                if (!((word_15 & 0x2000u) == 0x2000u)) {
                    return true;
                }
                return image(packet,
                    "l2_gate",
                    113u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_15()) {
                return false;
            }
            const auto bind_16 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 2u)) {
                    return true;
                }
                std::uint32_t word_16 = 0;
                if (!file_word(packet, 107u, {}, 0u, word_16, failure)) {
                    return false;
                }
                if (!((word_16 & 0x800u) == 0x800u)) {
                    return true;
                }
                return image(packet,
                    "l2_height",
                    107u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_16()) {
                return false;
            }
            const auto bind_17 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 2u)) {
                    return true;
                }
                std::uint32_t word_17 = 0;
                if (!file_word(packet, 107u, {}, 0u, word_17, failure)) {
                    return false;
                }
                if (!((word_17 & 0x100u) == 0x100u)) {
                    return true;
                }
                return image(packet,
                    "l2_normal",
                    104u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_17()) {
                return false;
            }
            const auto bind_18 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 2u)) {
                    return true;
                }
                std::uint32_t word_18 = 0;
                if (!file_word(packet, 107u, {}, 0u, word_18, failure)) {
                    return false;
                }
                if (!((word_18 & 0x74000u) != 0u)) {
                    return true;
                }
                return image(packet,
                    "l2_side",
                    110u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_18()) {
                return false;
            }
            const auto bind_19 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 2u)) {
                    return true;
                }
                std::uint32_t word_19 = 0;
                if (!file_word(packet, 107u, {}, 0u, word_19, failure)) {
                    return false;
                }
                if (!((word_19 & 0x2000u) == 0x2000u)) {
                    return true;
                }
                return image(packet,
                    "l2_thin",
                    109u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_19()) {
                return false;
            }
            const auto bind_20 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 2u)) {
                    return true;
                }
                std::uint32_t word_20 = 0;
                if (!file_word(packet, 107u, {}, 0u, word_20, failure)) {
                    return false;
                }
                if (!((word_20 & 0x1000u) == 0x1000u)) {
                    return true;
                }
                return image(packet,
                    "l2_tint_mask",
                    108u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_20()) {
                return false;
            }
            const auto bind_21 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 2u)) {
                    return true;
                }
                std::uint32_t word_21 = 0;
                if (!file_word(packet, 107u, {}, 0u, word_21, failure)) {
                    return false;
                }
                if (!((word_21 & 0x400u) == 0x400u)) {
                    return true;
                }
                return image(packet,
                    "l2_weight_mask",
                    106u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_21()) {
                return false;
            }
            const auto bind_22 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 3u)) {
                    return true;
                }
                std::uint32_t word_22 = 0;
                if (!file_word(packet, 118u, {}, 0u, word_22, failure)) {
                    return false;
                }
                if (!((word_22 & 0x80u) == 0x80u)) {
                    return true;
                }
                return image(packet,
                    "l3_color",
                    119u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_22()) {
                return false;
            }
            const auto bind_23 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 3u)) {
                    return true;
                }
                std::uint32_t word_23 = 0;
                if (!file_word(packet, 118u, {}, 1u, word_23, failure)) {
                    return false;
                }
                if (!((word_23 & 0x2000u) == 0x2000u)) {
                    return true;
                }
                return image(packet,
                    "l3_gate",
                    129u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_23()) {
                return false;
            }
            const auto bind_24 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 3u)) {
                    return true;
                }
                std::uint32_t word_24 = 0;
                if (!file_word(packet, 118u, {}, 0u, word_24, failure)) {
                    return false;
                }
                if (!((word_24 & 0x800u) == 0x800u)) {
                    return true;
                }
                return image(packet,
                    "l3_height",
                    123u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_24()) {
                return false;
            }
            const auto bind_25 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 3u)) {
                    return true;
                }
                std::uint32_t word_25 = 0;
                if (!file_word(packet, 118u, {}, 0u, word_25, failure)) {
                    return false;
                }
                if (!((word_25 & 0x100u) == 0x100u)) {
                    return true;
                }
                return image(packet,
                    "l3_normal",
                    120u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_25()) {
                return false;
            }
            const auto bind_26 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 3u)) {
                    return true;
                }
                std::uint32_t word_26 = 0;
                if (!file_word(packet, 118u, {}, 0u, word_26, failure)) {
                    return false;
                }
                if (!((word_26 & 0x74000u) != 0u)) {
                    return true;
                }
                return image(packet,
                    "l3_side",
                    126u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_26()) {
                return false;
            }
            const auto bind_27 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 3u)) {
                    return true;
                }
                std::uint32_t word_27 = 0;
                if (!file_word(packet, 118u, {}, 0u, word_27, failure)) {
                    return false;
                }
                if (!((word_27 & 0x2000u) == 0x2000u)) {
                    return true;
                }
                return image(packet,
                    "l3_thin",
                    125u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_27()) {
                return false;
            }
            const auto bind_28 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 3u)) {
                    return true;
                }
                std::uint32_t word_28 = 0;
                if (!file_word(packet, 118u, {}, 0u, word_28, failure)) {
                    return false;
                }
                if (!((word_28 & 0x1000u) == 0x1000u)) {
                    return true;
                }
                return image(packet,
                    "l3_tint_mask",
                    124u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_28()) {
                return false;
            }
            const auto bind_29 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 3u)) {
                    return true;
                }
                std::uint32_t word_29 = 0;
                if (!file_word(packet, 118u, {}, 0u, word_29, failure)) {
                    return false;
                }
                if (!((word_29 & 0x400u) == 0x400u)) {
                    return true;
                }
                return image(packet,
                    "l3_weight_mask",
                    122u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_29()) {
                return false;
            }
            return true;
        }
        bool textures_42(const material_evidence::MaterialSnapshot &raw,
            const MaterialPacket &packet,
            const MaterialDemand &,
            bool,
            NativeMaterialBindings &output,
            MaterialError &failure) {
            const auto bind_0 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u && raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_0 = 0;
                if (!file_word(packet, 85u, {}, 0u, word_0, failure)) {
                    return false;
                }
                if (!((word_0 & 0x80u) == 0x80u)) {
                    return true;
                }
                return image(packet,
                    "l0_color",
                    71u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_0()) {
                return false;
            }
            const auto bind_1 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u && raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_1 = 0;
                if (!file_word(packet, 85u, {}, 0u, word_1, failure)) {
                    return false;
                }
                if (!((word_1 & 0x200u) == 0x200u)) {
                    return true;
                }
                return image(packet,
                    "l0_emissive",
                    73u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_1()) {
                return false;
            }
            const auto bind_2 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                return image(packet,
                    "l0_gate",
                    81u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_2()) {
                return false;
            }
            const auto bind_3 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u && raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_3 = 0;
                if (!file_word(packet, 85u, {}, 0u, word_3, failure)) {
                    return false;
                }
                if (!((word_3 & 0x400u) == 0x400u)) {
                    return true;
                }
                return image(packet,
                    "l0_mask",
                    74u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_3()) {
                return false;
            }
            const auto bind_4 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u && raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_4 = 0;
                if (!file_word(packet, 85u, {}, 0u, word_4, failure)) {
                    return false;
                }
                if (!((word_4 & 0x100u) == 0x100u)) {
                    return true;
                }
                return image(packet,
                    "l0_normal",
                    72u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_4()) {
                return false;
            }
            const auto bind_5 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u && raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_5 = 0;
                if (!file_word(packet, 85u, {}, 0u, word_5, failure)) {
                    return false;
                }
                if (!((word_5 & 0x4000u) == 0x4000u)) {
                    return true;
                }
                return image(packet,
                    "l0_packed",
                    78u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_5()) {
                return false;
            }
            const auto bind_6 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u && raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_6 = 0;
                if (!file_word(packet, 85u, {}, 0u, word_6, failure)) {
                    return false;
                }
                if (!((word_6 & 0x2000u) == 0x2000u)) {
                    return true;
                }
                return image(packet,
                    "l0_ready",
                    77u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_6()) {
                return false;
            }
            const auto bind_7 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u && raw.gpu.layer_count > 1u)) {
                    return true;
                }
                std::uint32_t word_7 = 0;
                if (!file_word(packet, 96u, {}, 0u, word_7, failure)) {
                    return false;
                }
                if (!((word_7 & 0x80u) == 0x80u)) {
                    return true;
                }
                return image(packet,
                    "l1_color",
                    87u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_7()) {
                return false;
            }
            const auto bind_8 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u && raw.gpu.layer_count > 1u)) {
                    return true;
                }
                std::uint32_t word_8 = 0;
                if (!file_word(packet, 96u, {}, 0u, word_8, failure)) {
                    return false;
                }
                if (!((word_8 & 0x200u) == 0x200u)) {
                    return true;
                }
                return image(packet,
                    "l1_emissive",
                    89u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_8()) {
                return false;
            }
            const auto bind_9 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                return image(packet,
                    "l1_gate",
                    97u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_9()) {
                return false;
            }
            const auto bind_10 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u && raw.gpu.layer_count > 1u)) {
                    return true;
                }
                std::uint32_t word_10 = 0;
                if (!file_word(packet, 96u, {}, 0u, word_10, failure)) {
                    return false;
                }
                if (!((word_10 & 0x100u) == 0x100u)) {
                    return true;
                }
                return image(packet,
                    "l1_normal",
                    88u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_10()) {
                return false;
            }
            const auto bind_11 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u && raw.gpu.layer_count > 1u)) {
                    return true;
                }
                std::uint32_t word_11 = 0;
                if (!file_word(packet, 96u, {}, 0u, word_11, failure)) {
                    return false;
                }
                if (!((word_11 & 0x4000u) == 0x4000u)) {
                    return true;
                }
                return image(packet,
                    "l1_packed",
                    94u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_11()) {
                return false;
            }
            const auto bind_12 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u && raw.gpu.layer_count > 1u)) {
                    return true;
                }
                std::uint32_t word_12 = 0;
                if (!file_word(packet, 96u, {}, 0u, word_12, failure)) {
                    return false;
                }
                if (!((word_12 & 0x2000u) == 0x2000u)) {
                    return true;
                }
                return image(packet,
                    "l1_ready",
                    93u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_12()) {
                return false;
            }
            const auto bind_13 = [&]() -> bool {
                std::uint32_t word_13 = 0;
                if (!file_word(packet, 8u, {}, 1u, word_13, failure)) {
                    return false;
                }
                if (!((word_13 & 0x6u) == 0x6u)) {
                    return true;
                }
                return image(packet,
                    "weather_mask",
                    5u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_13()) {
                return false;
            }
            return true;
        }
        bool textures_43(const material_evidence::MaterialSnapshot &raw,
            const MaterialPacket &packet,
            const MaterialDemand &,
            bool,
            NativeMaterialBindings &output,
            MaterialError &failure) {
            const auto bind_0 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_0 = 0;
                if (!file_word(packet, 85u, {}, 0u, word_0, failure)) {
                    return false;
                }
                if (!((word_0 & 0x80u) == 0x80u)) {
                    return true;
                }
                return image(packet,
                    "l0_color",
                    71u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_0()) {
                return false;
            }
            const auto bind_1 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_1 = 0;
                if (!file_word(packet, 85u, {}, 0u, word_1, failure)) {
                    return false;
                }
                if (!((word_1 & 0x100u) == 0x100u)) {
                    return true;
                }
                return image(packet,
                    "l0_normal",
                    72u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_1()) {
                return false;
            }
            const auto bind_2 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_2 = 0;
                if (!file_word(packet, 85u, {}, 0u, word_2, failure)) {
                    return false;
                }
                if (!((word_2 & 0x74000u) != 0u)) {
                    return true;
                }
                return image(packet,
                    "l0_side",
                    78u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_2()) {
                return false;
            }
            const auto bind_3 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_3 = 0;
                if (!file_word(packet, 85u, {}, 0u, word_3, failure)) {
                    return false;
                }
                if (!((word_3 & 0x2000u) == 0x2000u)) {
                    return true;
                }
                return image(packet,
                    "l0_thin",
                    77u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_3()) {
                return false;
            }
            const auto bind_4 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_4 = 0;
                if (!file_word(packet, 85u, {}, 0u, word_4, failure)) {
                    return false;
                }
                if (!((word_4 & 0x1000u) == 0x1000u)) {
                    return true;
                }
                return image(packet,
                    "l0_tint_mask",
                    76u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_4()) {
                return false;
            }
            const auto bind_5 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                std::uint32_t word_5 = 0;
                if (!file_word(packet, 96u, {}, 0u, word_5, failure)) {
                    return false;
                }
                if (!((word_5 & 0x80u) == 0x80u)) {
                    return true;
                }
                return image(packet,
                    "l1_color",
                    87u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_5()) {
                return false;
            }
            const auto bind_6 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                std::uint32_t word_6 = 0;
                if (!file_word(packet, 96u, {}, 1u, word_6, failure)) {
                    return false;
                }
                if (!((word_6 & 0x2000u) == 0x2000u)) {
                    return true;
                }
                return image(packet,
                    "l1_gate",
                    97u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_6()) {
                return false;
            }
            const auto bind_7 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                std::uint32_t word_7 = 0;
                if (!file_word(packet, 96u, {}, 0u, word_7, failure)) {
                    return false;
                }
                if (!((word_7 & 0x800u) == 0x800u)) {
                    return true;
                }
                return image(packet,
                    "l1_height",
                    91u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_7()) {
                return false;
            }
            const auto bind_8 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                std::uint32_t word_8 = 0;
                if (!file_word(packet, 96u, {}, 0u, word_8, failure)) {
                    return false;
                }
                if (!((word_8 & 0x100u) == 0x100u)) {
                    return true;
                }
                return image(packet,
                    "l1_normal",
                    88u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_8()) {
                return false;
            }
            const auto bind_9 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                std::uint32_t word_9 = 0;
                if (!file_word(packet, 96u, {}, 0u, word_9, failure)) {
                    return false;
                }
                if (!((word_9 & 0x74000u) != 0u)) {
                    return true;
                }
                return image(packet,
                    "l1_side",
                    94u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_9()) {
                return false;
            }
            const auto bind_10 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                std::uint32_t word_10 = 0;
                if (!file_word(packet, 96u, {}, 0u, word_10, failure)) {
                    return false;
                }
                if (!((word_10 & 0x2000u) == 0x2000u)) {
                    return true;
                }
                return image(packet,
                    "l1_thin",
                    93u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_10()) {
                return false;
            }
            const auto bind_11 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                std::uint32_t word_11 = 0;
                if (!file_word(packet, 96u, {}, 0u, word_11, failure)) {
                    return false;
                }
                if (!((word_11 & 0x1000u) == 0x1000u)) {
                    return true;
                }
                return image(packet,
                    "l1_tint_mask",
                    92u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_11()) {
                return false;
            }
            const auto bind_12 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                std::uint32_t word_12 = 0;
                if (!file_word(packet, 96u, {}, 0u, word_12, failure)) {
                    return false;
                }
                if (!((word_12 & 0x400u) == 0x400u)) {
                    return true;
                }
                return image(packet,
                    "l1_weight_mask",
                    90u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_12()) {
                return false;
            }
            const auto bind_13 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 2u)) {
                    return true;
                }
                std::uint32_t word_13 = 0;
                if (!file_word(packet, 107u, {}, 0u, word_13, failure)) {
                    return false;
                }
                if (!((word_13 & 0x80u) == 0x80u)) {
                    return true;
                }
                return image(packet,
                    "l2_color",
                    103u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_13()) {
                return false;
            }
            const auto bind_14 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 2u)) {
                    return true;
                }
                std::uint32_t word_14 = 0;
                if (!file_word(packet, 107u, {}, 1u, word_14, failure)) {
                    return false;
                }
                if (!((word_14 & 0x2000u) == 0x2000u)) {
                    return true;
                }
                return image(packet,
                    "l2_gate",
                    113u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_14()) {
                return false;
            }
            const auto bind_15 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 2u)) {
                    return true;
                }
                std::uint32_t word_15 = 0;
                if (!file_word(packet, 107u, {}, 0u, word_15, failure)) {
                    return false;
                }
                if (!((word_15 & 0x800u) == 0x800u)) {
                    return true;
                }
                return image(packet,
                    "l2_height",
                    107u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_15()) {
                return false;
            }
            const auto bind_16 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 2u)) {
                    return true;
                }
                std::uint32_t word_16 = 0;
                if (!file_word(packet, 107u, {}, 0u, word_16, failure)) {
                    return false;
                }
                if (!((word_16 & 0x100u) == 0x100u)) {
                    return true;
                }
                return image(packet,
                    "l2_normal",
                    104u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_16()) {
                return false;
            }
            const auto bind_17 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 2u)) {
                    return true;
                }
                std::uint32_t word_17 = 0;
                if (!file_word(packet, 107u, {}, 0u, word_17, failure)) {
                    return false;
                }
                if (!((word_17 & 0x74000u) != 0u)) {
                    return true;
                }
                return image(packet,
                    "l2_side",
                    110u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_17()) {
                return false;
            }
            const auto bind_18 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 2u)) {
                    return true;
                }
                std::uint32_t word_18 = 0;
                if (!file_word(packet, 107u, {}, 0u, word_18, failure)) {
                    return false;
                }
                if (!((word_18 & 0x2000u) == 0x2000u)) {
                    return true;
                }
                return image(packet,
                    "l2_thin",
                    109u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_18()) {
                return false;
            }
            const auto bind_19 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 2u)) {
                    return true;
                }
                std::uint32_t word_19 = 0;
                if (!file_word(packet, 107u, {}, 0u, word_19, failure)) {
                    return false;
                }
                if (!((word_19 & 0x1000u) == 0x1000u)) {
                    return true;
                }
                return image(packet,
                    "l2_tint_mask",
                    108u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_19()) {
                return false;
            }
            const auto bind_20 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 2u)) {
                    return true;
                }
                std::uint32_t word_20 = 0;
                if (!file_word(packet, 107u, {}, 0u, word_20, failure)) {
                    return false;
                }
                if (!((word_20 & 0x400u) == 0x400u)) {
                    return true;
                }
                return image(packet,
                    "l2_weight_mask",
                    106u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_20()) {
                return false;
            }
            const auto bind_21 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 3u)) {
                    return true;
                }
                std::uint32_t word_21 = 0;
                if (!file_word(packet, 118u, {}, 0u, word_21, failure)) {
                    return false;
                }
                if (!((word_21 & 0x80u) == 0x80u)) {
                    return true;
                }
                return image(packet,
                    "l3_color",
                    119u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_21()) {
                return false;
            }
            const auto bind_22 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 3u)) {
                    return true;
                }
                std::uint32_t word_22 = 0;
                if (!file_word(packet, 118u, {}, 1u, word_22, failure)) {
                    return false;
                }
                if (!((word_22 & 0x2000u) == 0x2000u)) {
                    return true;
                }
                return image(packet,
                    "l3_gate",
                    129u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_22()) {
                return false;
            }
            const auto bind_23 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 3u)) {
                    return true;
                }
                std::uint32_t word_23 = 0;
                if (!file_word(packet, 118u, {}, 0u, word_23, failure)) {
                    return false;
                }
                if (!((word_23 & 0x800u) == 0x800u)) {
                    return true;
                }
                return image(packet,
                    "l3_height",
                    123u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_23()) {
                return false;
            }
            const auto bind_24 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 3u)) {
                    return true;
                }
                std::uint32_t word_24 = 0;
                if (!file_word(packet, 118u, {}, 0u, word_24, failure)) {
                    return false;
                }
                if (!((word_24 & 0x100u) == 0x100u)) {
                    return true;
                }
                return image(packet,
                    "l3_normal",
                    120u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_24()) {
                return false;
            }
            const auto bind_25 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 3u)) {
                    return true;
                }
                std::uint32_t word_25 = 0;
                if (!file_word(packet, 118u, {}, 0u, word_25, failure)) {
                    return false;
                }
                if (!((word_25 & 0x74000u) != 0u)) {
                    return true;
                }
                return image(packet,
                    "l3_side",
                    126u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_25()) {
                return false;
            }
            const auto bind_26 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 3u)) {
                    return true;
                }
                std::uint32_t word_26 = 0;
                if (!file_word(packet, 118u, {}, 0u, word_26, failure)) {
                    return false;
                }
                if (!((word_26 & 0x2000u) == 0x2000u)) {
                    return true;
                }
                return image(packet,
                    "l3_thin",
                    125u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_26()) {
                return false;
            }
            const auto bind_27 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 3u)) {
                    return true;
                }
                std::uint32_t word_27 = 0;
                if (!file_word(packet, 118u, {}, 0u, word_27, failure)) {
                    return false;
                }
                if (!((word_27 & 0x1000u) == 0x1000u)) {
                    return true;
                }
                return image(packet,
                    "l3_tint_mask",
                    124u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_27()) {
                return false;
            }
            const auto bind_28 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 3u)) {
                    return true;
                }
                std::uint32_t word_28 = 0;
                if (!file_word(packet, 118u, {}, 0u, word_28, failure)) {
                    return false;
                }
                if (!((word_28 & 0x400u) == 0x400u)) {
                    return true;
                }
                return image(packet,
                    "l3_weight_mask",
                    122u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_28()) {
                return false;
            }
            return true;
        }
        bool textures_44(const material_evidence::MaterialSnapshot &raw,
            const MaterialPacket &packet,
            const MaterialDemand &,
            bool,
            NativeMaterialBindings &output,
            MaterialError &failure) {
            const auto bind_0 = [&]() -> bool {
                return image(packet,
                    "base_media",
                    67u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_0()) {
                return false;
            }
            const auto bind_1 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u && raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_1 = 0;
                if (!file_word(packet, 85u, {}, 0u, word_1, failure)) {
                    return false;
                }
                if (!((word_1 & 0x80u) == 0x80u)) {
                    return true;
                }
                return image(packet,
                    "l0_color",
                    71u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_1()) {
                return false;
            }
            const auto bind_2 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u && raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_2 = 0;
                if (!file_word(packet, 85u, {}, 0u, word_2, failure)) {
                    return false;
                }
                if (!((word_2 & 0x74000u) != 0u)) {
                    return true;
                }
                return image(packet,
                    "l0_latent_side",
                    78u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_2()) {
                return false;
            }
            const auto bind_3 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u && raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_3 = 0;
                if (!file_word(packet, 85u, {}, 0u, word_3, failure)) {
                    return false;
                }
                if (!((word_3 & 0x100u) == 0x100u)) {
                    return true;
                }
                return image(packet,
                    "l0_normal",
                    72u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_3()) {
                return false;
            }
            const auto bind_4 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                return image(packet,
                    "l0_weight_gate",
                    81u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_4()) {
                return false;
            }
            const auto bind_5 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u && raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_5 = 0;
                if (!file_word(packet, 85u, {}, 0u, word_5, failure)) {
                    return false;
                }
                if (!((word_5 & 0x400u) == 0x400u)) {
                    return true;
                }
                return image(packet,
                    "l0_weight_mask",
                    74u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_5()) {
                return false;
            }
            const auto bind_6 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u && raw.gpu.layer_count > 1u)) {
                    return true;
                }
                std::uint32_t word_6 = 0;
                if (!file_word(packet, 96u, {}, 0u, word_6, failure)) {
                    return false;
                }
                if (!((word_6 & 0x80u) == 0x80u)) {
                    return true;
                }
                return image(packet,
                    "l1_color",
                    87u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_6()) {
                return false;
            }
            const auto bind_7 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u && raw.gpu.layer_count > 1u)) {
                    return true;
                }
                std::uint32_t word_7 = 0;
                if (!file_word(packet, 96u, {}, 0u, word_7, failure)) {
                    return false;
                }
                if (!((word_7 & 0x200u) == 0x200u)) {
                    return true;
                }
                return image(packet,
                    "l1_emissive",
                    89u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_7()) {
                return false;
            }
            const auto bind_8 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u && raw.gpu.layer_count > 1u)) {
                    return true;
                }
                std::uint32_t word_8 = 0;
                if (!file_word(packet, 96u, {}, 0u, word_8, failure)) {
                    return false;
                }
                if (!((word_8 & 0x74000u) != 0u)) {
                    return true;
                }
                return image(packet,
                    "l1_latent_side",
                    94u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_8()) {
                return false;
            }
            const auto bind_9 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u && raw.gpu.layer_count > 1u)) {
                    return true;
                }
                std::uint32_t word_9 = 0;
                if (!file_word(packet, 96u, {}, 0u, word_9, failure)) {
                    return false;
                }
                if (!((word_9 & 0x100u) == 0x100u)) {
                    return true;
                }
                return image(packet,
                    "l1_normal",
                    88u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_9()) {
                return false;
            }
            const auto bind_10 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                return image(packet,
                    "l1_weight_gate",
                    97u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_10()) {
                return false;
            }
            const auto bind_11 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u && raw.gpu.layer_count > 1u)) {
                    return true;
                }
                std::uint32_t word_11 = 0;
                if (!file_word(packet, 96u, {}, 0u, word_11, failure)) {
                    return false;
                }
                if (!((word_11 & 0x400u) == 0x400u)) {
                    return true;
                }
                return image(packet,
                    "l1_weight_mask",
                    90u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_11()) {
                return false;
            }
            const auto bind_12 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 2u && raw.gpu.layer_count > 2u)) {
                    return true;
                }
                std::uint32_t word_12 = 0;
                if (!file_word(packet, 107u, {}, 0u, word_12, failure)) {
                    return false;
                }
                if (!((word_12 & 0x80u) == 0x80u)) {
                    return true;
                }
                return image(packet,
                    "l2_color",
                    103u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_12()) {
                return false;
            }
            const auto bind_13 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 2u && raw.gpu.layer_count > 2u)) {
                    return true;
                }
                std::uint32_t word_13 = 0;
                if (!file_word(packet, 107u, {}, 0u, word_13, failure)) {
                    return false;
                }
                if (!((word_13 & 0x200u) == 0x200u)) {
                    return true;
                }
                return image(packet,
                    "l2_emissive",
                    105u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_13()) {
                return false;
            }
            const auto bind_14 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 2u && raw.gpu.layer_count > 2u)) {
                    return true;
                }
                std::uint32_t word_14 = 0;
                if (!file_word(packet, 107u, {}, 0u, word_14, failure)) {
                    return false;
                }
                if (!((word_14 & 0x74000u) != 0u)) {
                    return true;
                }
                return image(packet,
                    "l2_latent_side",
                    110u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_14()) {
                return false;
            }
            const auto bind_15 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 2u && raw.gpu.layer_count > 2u)) {
                    return true;
                }
                std::uint32_t word_15 = 0;
                if (!file_word(packet, 107u, {}, 0u, word_15, failure)) {
                    return false;
                }
                if (!((word_15 & 0x100u) == 0x100u)) {
                    return true;
                }
                return image(packet,
                    "l2_normal",
                    104u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_15()) {
                return false;
            }
            const auto bind_16 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 2u)) {
                    return true;
                }
                return image(packet,
                    "l2_weight_gate",
                    113u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_16()) {
                return false;
            }
            const auto bind_17 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 2u && raw.gpu.layer_count > 2u)) {
                    return true;
                }
                std::uint32_t word_17 = 0;
                if (!file_word(packet, 107u, {}, 0u, word_17, failure)) {
                    return false;
                }
                if (!((word_17 & 0x400u) == 0x400u)) {
                    return true;
                }
                return image(packet,
                    "l2_weight_mask",
                    106u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_17()) {
                return false;
            }
            const auto bind_18 = [&]() -> bool {
                std::uint32_t word_18 = 0;
                if (!file_word(packet, 8u, {}, 1u, word_18, failure)) {
                    return false;
                }
                if (!((word_18 & 0x6u) == 0x6u)) {
                    return true;
                }
                return image(packet,
                    "prefix_t5",
                    5u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_18()) {
                return false;
            }
            return true;
        }
        bool textures_45(const material_evidence::MaterialSnapshot &raw,
            const MaterialPacket &packet,
            const MaterialDemand &,
            bool,
            NativeMaterialBindings &output,
            MaterialError &failure) {
            const auto bind_0 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_0 = 0;
                if (!file_word(packet, 85u, {}, 0u, word_0, failure)) {
                    return false;
                }
                if (!((word_0 & 0x80u) == 0x80u)) {
                    return true;
                }
                return image(packet,
                    "l0_color",
                    71u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_0()) {
                return false;
            }
            const auto bind_1 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_1 = 0;
                if (!file_word(packet, 85u, {}, 0u, word_1, failure)) {
                    return false;
                }
                if (!((word_1 & 0x100u) == 0x100u)) {
                    return true;
                }
                return image(packet,
                    "l0_normal",
                    72u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_1()) {
                return false;
            }
            const auto bind_2 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_2 = 0;
                if (!file_word(packet, 85u, {}, 0u, word_2, failure)) {
                    return false;
                }
                if (!((word_2 & 0x74000u) != 0u)) {
                    return true;
                }
                return image(packet,
                    "l0_side",
                    78u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_2()) {
                return false;
            }
            const auto bind_3 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_3 = 0;
                if (!file_word(packet, 85u, {}, 0u, word_3, failure)) {
                    return false;
                }
                if (!((word_3 & 0x1000u) == 0x1000u)) {
                    return true;
                }
                return image(packet,
                    "l0_tint_mask",
                    76u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_3()) {
                return false;
            }
            const auto bind_4 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                std::uint32_t word_4 = 0;
                if (!file_word(packet, 96u, {}, 0u, word_4, failure)) {
                    return false;
                }
                if (!((word_4 & 0x80u) == 0x80u)) {
                    return true;
                }
                return image(packet,
                    "l1_color",
                    87u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_4()) {
                return false;
            }
            const auto bind_5 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                std::uint32_t word_5 = 0;
                if (!file_word(packet, 96u, {}, 1u, word_5, failure)) {
                    return false;
                }
                if (!((word_5 & 0x2000u) == 0x2000u)) {
                    return true;
                }
                return image(packet,
                    "l1_gate",
                    97u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_5()) {
                return false;
            }
            const auto bind_6 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                std::uint32_t word_6 = 0;
                if (!file_word(packet, 96u, {}, 0u, word_6, failure)) {
                    return false;
                }
                if (!((word_6 & 0x800u) == 0x800u)) {
                    return true;
                }
                return image(packet,
                    "l1_height",
                    91u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_6()) {
                return false;
            }
            const auto bind_7 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                std::uint32_t word_7 = 0;
                if (!file_word(packet, 96u, {}, 0u, word_7, failure)) {
                    return false;
                }
                if (!((word_7 & 0x100u) == 0x100u)) {
                    return true;
                }
                return image(packet,
                    "l1_normal",
                    88u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_7()) {
                return false;
            }
            const auto bind_8 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                std::uint32_t word_8 = 0;
                if (!file_word(packet, 96u, {}, 0u, word_8, failure)) {
                    return false;
                }
                if (!((word_8 & 0x74000u) != 0u)) {
                    return true;
                }
                return image(packet,
                    "l1_side",
                    94u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_8()) {
                return false;
            }
            const auto bind_9 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                std::uint32_t word_9 = 0;
                if (!file_word(packet, 96u, {}, 0u, word_9, failure)) {
                    return false;
                }
                if (!((word_9 & 0x1000u) == 0x1000u)) {
                    return true;
                }
                return image(packet,
                    "l1_tint_mask",
                    92u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_9()) {
                return false;
            }
            const auto bind_10 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                std::uint32_t word_10 = 0;
                if (!file_word(packet, 96u, {}, 0u, word_10, failure)) {
                    return false;
                }
                if (!((word_10 & 0x400u) == 0x400u)) {
                    return true;
                }
                return image(packet,
                    "l1_weight_mask",
                    90u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_10()) {
                return false;
            }
            const auto bind_11 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 2u)) {
                    return true;
                }
                std::uint32_t word_11 = 0;
                if (!file_word(packet, 107u, {}, 0u, word_11, failure)) {
                    return false;
                }
                if (!((word_11 & 0x80u) == 0x80u)) {
                    return true;
                }
                return image(packet,
                    "l2_color",
                    103u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_11()) {
                return false;
            }
            const auto bind_12 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 2u)) {
                    return true;
                }
                std::uint32_t word_12 = 0;
                if (!file_word(packet, 107u, {}, 1u, word_12, failure)) {
                    return false;
                }
                if (!((word_12 & 0x2000u) == 0x2000u)) {
                    return true;
                }
                return image(packet,
                    "l2_gate",
                    113u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_12()) {
                return false;
            }
            const auto bind_13 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 2u)) {
                    return true;
                }
                std::uint32_t word_13 = 0;
                if (!file_word(packet, 107u, {}, 0u, word_13, failure)) {
                    return false;
                }
                if (!((word_13 & 0x800u) == 0x800u)) {
                    return true;
                }
                return image(packet,
                    "l2_height",
                    107u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_13()) {
                return false;
            }
            const auto bind_14 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 2u)) {
                    return true;
                }
                std::uint32_t word_14 = 0;
                if (!file_word(packet, 107u, {}, 0u, word_14, failure)) {
                    return false;
                }
                if (!((word_14 & 0x100u) == 0x100u)) {
                    return true;
                }
                return image(packet,
                    "l2_normal",
                    104u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_14()) {
                return false;
            }
            const auto bind_15 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 2u)) {
                    return true;
                }
                std::uint32_t word_15 = 0;
                if (!file_word(packet, 107u, {}, 0u, word_15, failure)) {
                    return false;
                }
                if (!((word_15 & 0x74000u) != 0u)) {
                    return true;
                }
                return image(packet,
                    "l2_side",
                    110u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_15()) {
                return false;
            }
            const auto bind_16 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 2u)) {
                    return true;
                }
                std::uint32_t word_16 = 0;
                if (!file_word(packet, 107u, {}, 0u, word_16, failure)) {
                    return false;
                }
                if (!((word_16 & 0x1000u) == 0x1000u)) {
                    return true;
                }
                return image(packet,
                    "l2_tint_mask",
                    108u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_16()) {
                return false;
            }
            const auto bind_17 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 2u)) {
                    return true;
                }
                std::uint32_t word_17 = 0;
                if (!file_word(packet, 107u, {}, 0u, word_17, failure)) {
                    return false;
                }
                if (!((word_17 & 0x400u) == 0x400u)) {
                    return true;
                }
                return image(packet,
                    "l2_weight_mask",
                    106u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_17()) {
                return false;
            }
            const auto bind_18 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 3u)) {
                    return true;
                }
                std::uint32_t word_18 = 0;
                if (!file_word(packet, 118u, {}, 0u, word_18, failure)) {
                    return false;
                }
                if (!((word_18 & 0x80u) == 0x80u)) {
                    return true;
                }
                return image(packet,
                    "l3_color",
                    119u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_18()) {
                return false;
            }
            const auto bind_19 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 3u)) {
                    return true;
                }
                std::uint32_t word_19 = 0;
                if (!file_word(packet, 118u, {}, 1u, word_19, failure)) {
                    return false;
                }
                if (!((word_19 & 0x2000u) == 0x2000u)) {
                    return true;
                }
                return image(packet,
                    "l3_gate",
                    129u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_19()) {
                return false;
            }
            const auto bind_20 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 3u)) {
                    return true;
                }
                std::uint32_t word_20 = 0;
                if (!file_word(packet, 118u, {}, 0u, word_20, failure)) {
                    return false;
                }
                if (!((word_20 & 0x800u) == 0x800u)) {
                    return true;
                }
                return image(packet,
                    "l3_height",
                    123u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_20()) {
                return false;
            }
            const auto bind_21 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 3u)) {
                    return true;
                }
                std::uint32_t word_21 = 0;
                if (!file_word(packet, 118u, {}, 0u, word_21, failure)) {
                    return false;
                }
                if (!((word_21 & 0x100u) == 0x100u)) {
                    return true;
                }
                return image(packet,
                    "l3_normal",
                    120u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_21()) {
                return false;
            }
            const auto bind_22 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 3u)) {
                    return true;
                }
                std::uint32_t word_22 = 0;
                if (!file_word(packet, 118u, {}, 0u, word_22, failure)) {
                    return false;
                }
                if (!((word_22 & 0x74000u) != 0u)) {
                    return true;
                }
                return image(packet,
                    "l3_side",
                    126u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_22()) {
                return false;
            }
            const auto bind_23 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 3u)) {
                    return true;
                }
                std::uint32_t word_23 = 0;
                if (!file_word(packet, 118u, {}, 0u, word_23, failure)) {
                    return false;
                }
                if (!((word_23 & 0x1000u) == 0x1000u)) {
                    return true;
                }
                return image(packet,
                    "l3_tint_mask",
                    124u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_23()) {
                return false;
            }
            const auto bind_24 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 3u)) {
                    return true;
                }
                std::uint32_t word_24 = 0;
                if (!file_word(packet, 118u, {}, 0u, word_24, failure)) {
                    return false;
                }
                if (!((word_24 & 0x400u) == 0x400u)) {
                    return true;
                }
                return image(packet,
                    "l3_weight_mask",
                    122u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_24()) {
                return false;
            }
            return true;
        }
        bool textures_46(const material_evidence::MaterialSnapshot &raw,
            const MaterialPacket &packet,
            const MaterialDemand &,
            bool,
            NativeMaterialBindings &output,
            MaterialError &failure) {
            const auto bind_0 = [&]() -> bool {
                return image(packet,
                    "l0_color",
                    71u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_0()) {
                return false;
            }
            const auto bind_1 = [&]() -> bool {
                return image(packet,
                    "l0_coverage",
                    74u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_1()) {
                return false;
            }
            const auto bind_2 = [&]() -> bool {
                return image(packet,
                    "l0_gate",
                    81u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_2()) {
                return false;
            }
            const auto bind_3 = [&]() -> bool {
                return image(packet,
                    "l0_mfp_side",
                    78u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_3()) {
                return false;
            }
            const auto bind_4 = [&]() -> bool {
                return image(packet,
                    "l0_normal",
                    72u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_4()) {
                return false;
            }
            const auto bind_5 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_5 = 0;
                if (!file_word(packet, 85u, {}, 0u, word_5, failure)) {
                    return false;
                }
                if (!((word_5 & 0x1000u) == 0x1000u)) {
                    return true;
                }
                return image(packet,
                    "l0_tint_mask",
                    76u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_5()) {
                return false;
            }
            return true;
        }
        bool textures_47(const material_evidence::MaterialSnapshot &raw,
            const MaterialPacket &packet,
            const MaterialDemand &,
            bool,
            NativeMaterialBindings &output,
            MaterialError &failure) {
            const auto bind_0 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_0 = 0;
                if (!file_word(packet, 85u, {}, 0u, word_0, failure)) {
                    return false;
                }
                if (!((word_0 & 0x80u) == 0x80u)) {
                    return true;
                }
                return image(packet,
                    "l0_color",
                    71u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_0()) {
                return false;
            }
            const auto bind_1 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_1 = 0;
                if (!file_word(packet, 85u, {}, 1u, word_1, failure)) {
                    return false;
                }
                if (!((word_1 & 0x2000u) == 0x2000u)) {
                    return true;
                }
                return image(packet,
                    "l0_gate",
                    81u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_1()) {
                return false;
            }
            const auto bind_2 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_2 = 0;
                if (!file_word(packet, 85u, {}, 0u, word_2, failure)) {
                    return false;
                }
                if (!((word_2 & 0x100u) == 0x100u)) {
                    return true;
                }
                return image(packet,
                    "l0_normal",
                    72u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_2()) {
                return false;
            }
            const auto bind_3 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_3 = 0;
                if (!file_word(packet, 85u, {}, 0u, word_3, failure)) {
                    return false;
                }
                if (!((word_3 & 0x2000u) == 0x2000u)) {
                    return true;
                }
                return image(packet,
                    "l0_ready",
                    77u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_3()) {
                return false;
            }
            const auto bind_4 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_4 = 0;
                if (!file_word(packet, 85u, {}, 0u, word_4, failure)) {
                    return false;
                }
                if (!((word_4 & 0x4000u) == 0x4000u)) {
                    return true;
                }
                return image(packet,
                    "l0_thickness",
                    78u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_4()) {
                return false;
            }
            const auto bind_5 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_5 = 0;
                if (!file_word(packet, 85u, {}, 0u, word_5, failure)) {
                    return false;
                }
                if (!((word_5 & 0x1000u) == 0x1000u)) {
                    return true;
                }
                return image(packet,
                    "l0_tint_mask",
                    76u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_5()) {
                return false;
            }
            const auto bind_6 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                std::uint32_t word_6 = 0;
                if (!file_word(packet, 96u, {}, 0u, word_6, failure)) {
                    return false;
                }
                if (!((word_6 & 0x80u) == 0x80u)) {
                    return true;
                }
                return image(packet,
                    "l1_color",
                    87u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_6()) {
                return false;
            }
            const auto bind_7 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                std::uint32_t word_7 = 0;
                if (!file_word(packet, 96u, {}, 1u, word_7, failure)) {
                    return false;
                }
                if (!((word_7 & 0x2000u) == 0x2000u)) {
                    return true;
                }
                return image(packet,
                    "l1_gate",
                    97u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_7()) {
                return false;
            }
            const auto bind_8 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                std::uint32_t word_8 = 0;
                if (!file_word(packet, 96u, {}, 0u, word_8, failure)) {
                    return false;
                }
                if (!((word_8 & 0x800u) == 0x800u)) {
                    return true;
                }
                return image(packet,
                    "l1_height",
                    91u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_8()) {
                return false;
            }
            const auto bind_9 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                std::uint32_t word_9 = 0;
                if (!file_word(packet, 96u, {}, 0u, word_9, failure)) {
                    return false;
                }
                if (!((word_9 & 0x100u) == 0x100u)) {
                    return true;
                }
                return image(packet,
                    "l1_normal",
                    88u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_9()) {
                return false;
            }
            const auto bind_10 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                std::uint32_t word_10 = 0;
                if (!file_word(packet, 96u, {}, 0u, word_10, failure)) {
                    return false;
                }
                if (!((word_10 & 0x2000u) == 0x2000u)) {
                    return true;
                }
                return image(packet,
                    "l1_ready",
                    93u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_10()) {
                return false;
            }
            const auto bind_11 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                std::uint32_t word_11 = 0;
                if (!file_word(packet, 96u, {}, 0u, word_11, failure)) {
                    return false;
                }
                if (!((word_11 & 0x4000u) == 0x4000u)) {
                    return true;
                }
                return image(packet,
                    "l1_thickness",
                    94u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_11()) {
                return false;
            }
            const auto bind_12 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                std::uint32_t word_12 = 0;
                if (!file_word(packet, 96u, {}, 0u, word_12, failure)) {
                    return false;
                }
                if (!((word_12 & 0x1000u) == 0x1000u)) {
                    return true;
                }
                return image(packet,
                    "l1_tint_mask",
                    92u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_12()) {
                return false;
            }
            const auto bind_13 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                std::uint32_t word_13 = 0;
                if (!file_word(packet, 96u, {}, 0u, word_13, failure)) {
                    return false;
                }
                if (!((word_13 & 0x400u) == 0x400u)) {
                    return true;
                }
                return image(packet,
                    "l1_weight_mask",
                    90u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_13()) {
                return false;
            }
            return true;
        }
        bool textures_48(const material_evidence::MaterialSnapshot &raw,
            const MaterialPacket &packet,
            const MaterialDemand &,
            bool,
            NativeMaterialBindings &output,
            MaterialError &failure) {
            const auto bind_0 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_0 = 0;
                if (!file_word(packet, 85u, {}, 0u, word_0, failure)) {
                    return false;
                }
                if (!((word_0 & 0x80u) == 0x80u)) {
                    return true;
                }
                return image(packet,
                    "l0_color",
                    71u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_0()) {
                return false;
            }
            const auto bind_1 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_1 = 0;
                if (!file_word(packet, 85u, {}, 0u, word_1, failure)) {
                    return false;
                }
                if (!((word_1 & 0x200u) == 0x200u)) {
                    return true;
                }
                return image(packet,
                    "l0_emissive",
                    73u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_1()) {
                return false;
            }
            const auto bind_2 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_2 = 0;
                if (!file_word(packet, 85u, {}, 0u, word_2, failure)) {
                    return false;
                }
                if (!((word_2 & 0x100u) == 0x100u)) {
                    return true;
                }
                return image(packet,
                    "l0_normal",
                    72u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_2()) {
                return false;
            }
            const auto bind_3 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_3 = 0;
                if (!file_word(packet, 85u, {}, 0u, word_3, failure)) {
                    return false;
                }
                if (!((word_3 & 0x74000u) != 0u)) {
                    return true;
                }
                return image(packet,
                    "l0_thickness",
                    78u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_3()) {
                return false;
            }
            const auto bind_4 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_4 = 0;
                if (!file_word(packet, 85u, {}, 0u, word_4, failure)) {
                    return false;
                }
                if (!((word_4 & 0x1000u) == 0x1000u)) {
                    return true;
                }
                return image(packet,
                    "l0_tint",
                    76u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_4()) {
                return false;
            }
            const auto bind_5 = [&]() -> bool {
                return image(packet,
                    "l0_weight_gate",
                    81u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_5()) {
                return false;
            }
            const auto bind_6 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_6 = 0;
                if (!file_word(packet, 85u, {}, 0u, word_6, failure)) {
                    return false;
                }
                if (!((word_6 & 0x400u) == 0x400u)) {
                    return true;
                }
                return image(packet,
                    "l0_weight_mask",
                    74u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_6()) {
                return false;
            }
            return true;
        }
        bool textures_49(const material_evidence::MaterialSnapshot &raw,
            const MaterialPacket &packet,
            const MaterialDemand &,
            bool,
            NativeMaterialBindings &output,
            MaterialError &failure) {
            const auto bind_0 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_0 = 0;
                if (!file_word(packet, 85u, {}, 0u, word_0, failure)) {
                    return false;
                }
                if (!((word_0 & 0x80u) == 0x80u)) {
                    return true;
                }
                return image(packet,
                    "l0_color",
                    71u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_0()) {
                return false;
            }
            const auto bind_1 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_1 = 0;
                if (!file_word(packet, 85u, {}, 0u, word_1, failure)) {
                    return false;
                }
                if (!((word_1 & 0x200u) == 0x200u)) {
                    return true;
                }
                return image(packet,
                    "l0_emissive",
                    73u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_1()) {
                return false;
            }
            const auto bind_2 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_2 = 0;
                if (!file_word(packet, 85u, {}, 0u, word_2, failure)) {
                    return false;
                }
                if (!((word_2 & 0x800u) == 0x800u)) {
                    return true;
                }
                return image(packet,
                    "l0_height",
                    75u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_2()) {
                return false;
            }
            const auto bind_3 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_3 = 0;
                if (!file_word(packet, 85u, {}, 0u, word_3, failure)) {
                    return false;
                }
                if (!((word_3 & 0x100u) == 0x100u)) {
                    return true;
                }
                return image(packet,
                    "l0_normal",
                    72u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_3()) {
                return false;
            }
            const auto bind_4 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_4 = 0;
                if (!file_word(packet, 85u, {}, 0u, word_4, failure)) {
                    return false;
                }
                if (!((word_4 & 0x2000u) == 0x2000u)) {
                    return true;
                }
                return image(packet,
                    "l0_ready",
                    77u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_4()) {
                return false;
            }
            const auto bind_5 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_5 = 0;
                if (!file_word(packet, 85u, {}, 0u, word_5, failure)) {
                    return false;
                }
                if (!((word_5 & 0x74000u) != 0u)) {
                    return true;
                }
                return image(packet,
                    "l0_thickness",
                    78u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_5()) {
                return false;
            }
            const auto bind_6 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_6 = 0;
                if (!file_word(packet, 85u, {}, 0u, word_6, failure)) {
                    return false;
                }
                if (!((word_6 & 0x1000u) == 0x1000u)) {
                    return true;
                }
                return image(packet,
                    "l0_tint_mask",
                    76u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_6()) {
                return false;
            }
            const auto bind_7 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_7 = 0;
                if (!file_word(packet, 85u, {}, 1u, word_7, failure)) {
                    return false;
                }
                if (!((word_7 & 0x2000u) == 0x2000u)) {
                    return true;
                }
                return image(packet,
                    "l0_weight_gate",
                    81u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_7()) {
                return false;
            }
            const auto bind_8 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_8 = 0;
                if (!file_word(packet, 85u, {}, 0u, word_8, failure)) {
                    return false;
                }
                if (!((word_8 & 0x400u) == 0x400u)) {
                    return true;
                }
                return image(packet,
                    "l0_weight_mask",
                    74u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_8()) {
                return false;
            }
            const auto bind_9 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                std::uint32_t word_9 = 0;
                if (!file_word(packet, 96u, {}, 0u, word_9, failure)) {
                    return false;
                }
                if (!((word_9 & 0x80u) == 0x80u)) {
                    return true;
                }
                return image(packet,
                    "l1_color",
                    87u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_9()) {
                return false;
            }
            const auto bind_10 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                std::uint32_t word_10 = 0;
                if (!file_word(packet, 96u, {}, 0u, word_10, failure)) {
                    return false;
                }
                if (!((word_10 & 0x200u) == 0x200u)) {
                    return true;
                }
                return image(packet,
                    "l1_emissive",
                    89u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_10()) {
                return false;
            }
            const auto bind_11 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                std::uint32_t word_11 = 0;
                if (!file_word(packet, 96u, {}, 0u, word_11, failure)) {
                    return false;
                }
                if (!((word_11 & 0x800u) == 0x800u)) {
                    return true;
                }
                return image(packet,
                    "l1_height",
                    91u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_11()) {
                return false;
            }
            const auto bind_12 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                std::uint32_t word_12 = 0;
                if (!file_word(packet, 96u, {}, 0u, word_12, failure)) {
                    return false;
                }
                if (!((word_12 & 0x100u) == 0x100u)) {
                    return true;
                }
                return image(packet,
                    "l1_normal",
                    88u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_12()) {
                return false;
            }
            const auto bind_13 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                std::uint32_t word_13 = 0;
                if (!file_word(packet, 96u, {}, 0u, word_13, failure)) {
                    return false;
                }
                if (!((word_13 & 0x2000u) == 0x2000u)) {
                    return true;
                }
                return image(packet,
                    "l1_ready",
                    93u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_13()) {
                return false;
            }
            const auto bind_14 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                std::uint32_t word_14 = 0;
                if (!file_word(packet, 96u, {}, 0u, word_14, failure)) {
                    return false;
                }
                if (!((word_14 & 0x74000u) != 0u)) {
                    return true;
                }
                return image(packet,
                    "l1_thickness",
                    94u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_14()) {
                return false;
            }
            const auto bind_15 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                std::uint32_t word_15 = 0;
                if (!file_word(packet, 96u, {}, 0u, word_15, failure)) {
                    return false;
                }
                if (!((word_15 & 0x1000u) == 0x1000u)) {
                    return true;
                }
                return image(packet,
                    "l1_tint_mask",
                    92u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_15()) {
                return false;
            }
            const auto bind_16 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                std::uint32_t word_16 = 0;
                if (!file_word(packet, 96u, {}, 1u, word_16, failure)) {
                    return false;
                }
                if (!((word_16 & 0x2000u) == 0x2000u)) {
                    return true;
                }
                return image(packet,
                    "l1_weight_gate",
                    97u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_16()) {
                return false;
            }
            const auto bind_17 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                std::uint32_t word_17 = 0;
                if (!file_word(packet, 96u, {}, 0u, word_17, failure)) {
                    return false;
                }
                if (!((word_17 & 0x400u) == 0x400u)) {
                    return true;
                }
                return image(packet,
                    "l1_weight_mask",
                    90u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_17()) {
                return false;
            }
            const auto bind_18 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 2u)) {
                    return true;
                }
                std::uint32_t word_18 = 0;
                if (!file_word(packet, 107u, {}, 0u, word_18, failure)) {
                    return false;
                }
                if (!((word_18 & 0x80u) == 0x80u)) {
                    return true;
                }
                return image(packet,
                    "l2_color",
                    103u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_18()) {
                return false;
            }
            const auto bind_19 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 2u)) {
                    return true;
                }
                std::uint32_t word_19 = 0;
                if (!file_word(packet, 107u, {}, 0u, word_19, failure)) {
                    return false;
                }
                if (!((word_19 & 0x200u) == 0x200u)) {
                    return true;
                }
                return image(packet,
                    "l2_emissive",
                    105u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_19()) {
                return false;
            }
            const auto bind_20 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 2u)) {
                    return true;
                }
                std::uint32_t word_20 = 0;
                if (!file_word(packet, 107u, {}, 0u, word_20, failure)) {
                    return false;
                }
                if (!((word_20 & 0x800u) == 0x800u)) {
                    return true;
                }
                return image(packet,
                    "l2_height",
                    107u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_20()) {
                return false;
            }
            const auto bind_21 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 2u)) {
                    return true;
                }
                std::uint32_t word_21 = 0;
                if (!file_word(packet, 107u, {}, 0u, word_21, failure)) {
                    return false;
                }
                if (!((word_21 & 0x100u) == 0x100u)) {
                    return true;
                }
                return image(packet,
                    "l2_normal",
                    104u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_21()) {
                return false;
            }
            const auto bind_22 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 2u)) {
                    return true;
                }
                std::uint32_t word_22 = 0;
                if (!file_word(packet, 107u, {}, 0u, word_22, failure)) {
                    return false;
                }
                if (!((word_22 & 0x2000u) == 0x2000u)) {
                    return true;
                }
                return image(packet,
                    "l2_ready",
                    109u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_22()) {
                return false;
            }
            const auto bind_23 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 2u)) {
                    return true;
                }
                std::uint32_t word_23 = 0;
                if (!file_word(packet, 107u, {}, 0u, word_23, failure)) {
                    return false;
                }
                if (!((word_23 & 0x74000u) != 0u)) {
                    return true;
                }
                return image(packet,
                    "l2_thickness",
                    110u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_23()) {
                return false;
            }
            const auto bind_24 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 2u)) {
                    return true;
                }
                std::uint32_t word_24 = 0;
                if (!file_word(packet, 107u, {}, 0u, word_24, failure)) {
                    return false;
                }
                if (!((word_24 & 0x1000u) == 0x1000u)) {
                    return true;
                }
                return image(packet,
                    "l2_tint_mask",
                    108u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_24()) {
                return false;
            }
            const auto bind_25 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 2u)) {
                    return true;
                }
                std::uint32_t word_25 = 0;
                if (!file_word(packet, 107u, {}, 1u, word_25, failure)) {
                    return false;
                }
                if (!((word_25 & 0x2000u) == 0x2000u)) {
                    return true;
                }
                return image(packet,
                    "l2_weight_gate",
                    113u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_25()) {
                return false;
            }
            const auto bind_26 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 2u)) {
                    return true;
                }
                std::uint32_t word_26 = 0;
                if (!file_word(packet, 107u, {}, 0u, word_26, failure)) {
                    return false;
                }
                if (!((word_26 & 0x400u) == 0x400u)) {
                    return true;
                }
                return image(packet,
                    "l2_weight_mask",
                    106u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_26()) {
                return false;
            }
            return true;
        }
        bool textures_50(const material_evidence::MaterialSnapshot &raw,
            const MaterialPacket &packet,
            const MaterialDemand &,
            bool,
            NativeMaterialBindings &output,
            MaterialError &failure) {
            const auto bind_0 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_0 = 0;
                if (!file_word(packet, 85u, {}, 0u, word_0, failure)) {
                    return false;
                }
                if (!((word_0 & 0x80u) == 0x80u)) {
                    return true;
                }
                return image(packet,
                    "l0_color",
                    71u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_0()) {
                return false;
            }
            const auto bind_1 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_1 = 0;
                if (!file_word(packet, 85u, {}, 0u, word_1, failure)) {
                    return false;
                }
                if (!((word_1 & 0x200u) == 0x200u)) {
                    return true;
                }
                return image(packet,
                    "l0_emissive",
                    73u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_1()) {
                return false;
            }
            const auto bind_2 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_2 = 0;
                if (!file_word(packet, 85u, {}, 0u, word_2, failure)) {
                    return false;
                }
                if (!((word_2 & 0x100u) == 0x100u)) {
                    return true;
                }
                return image(packet,
                    "l0_normal",
                    72u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_2()) {
                return false;
            }
            const auto bind_3 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_3 = 0;
                if (!file_word(packet, 85u, {}, 0u, word_3, failure)) {
                    return false;
                }
                if (!((word_3 & 0x1000u) == 0x1000u)) {
                    return true;
                }
                return image(packet,
                    "l0_tint_mask",
                    76u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_3()) {
                return false;
            }
            const auto bind_4 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                std::uint32_t word_4 = 0;
                if (!file_word(packet, 96u, {}, 0u, word_4, failure)) {
                    return false;
                }
                if (!((word_4 & 0x80u) == 0x80u)) {
                    return true;
                }
                return image(packet,
                    "l1_color",
                    87u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_4()) {
                return false;
            }
            const auto bind_5 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                std::uint32_t word_5 = 0;
                if (!file_word(packet, 96u, {}, 0u, word_5, failure)) {
                    return false;
                }
                if (!((word_5 & 0x200u) == 0x200u)) {
                    return true;
                }
                return image(packet,
                    "l1_emissive",
                    89u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_5()) {
                return false;
            }
            const auto bind_6 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                std::uint32_t word_6 = 0;
                if (!file_word(packet, 96u, {}, 1u, word_6, failure)) {
                    return false;
                }
                if (!((word_6 & 0x2000u) == 0x2000u)) {
                    return true;
                }
                return image(packet,
                    "l1_gate",
                    97u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_6()) {
                return false;
            }
            const auto bind_7 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                std::uint32_t word_7 = 0;
                if (!file_word(packet, 96u, {}, 0u, word_7, failure)) {
                    return false;
                }
                if (!((word_7 & 0x800u) == 0x800u)) {
                    return true;
                }
                return image(packet,
                    "l1_height",
                    91u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_7()) {
                return false;
            }
            const auto bind_8 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                std::uint32_t word_8 = 0;
                if (!file_word(packet, 96u, {}, 0u, word_8, failure)) {
                    return false;
                }
                if (!((word_8 & 0x400u) == 0x400u)) {
                    return true;
                }
                return image(packet,
                    "l1_mask",
                    90u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_8()) {
                return false;
            }
            const auto bind_9 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                std::uint32_t word_9 = 0;
                if (!file_word(packet, 96u, {}, 0u, word_9, failure)) {
                    return false;
                }
                if (!((word_9 & 0x100u) == 0x100u)) {
                    return true;
                }
                return image(packet,
                    "l1_normal",
                    88u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_9()) {
                return false;
            }
            const auto bind_10 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                std::uint32_t word_10 = 0;
                if (!file_word(packet, 96u, {}, 0u, word_10, failure)) {
                    return false;
                }
                if (!((word_10 & 0x1000u) == 0x1000u)) {
                    return true;
                }
                return image(packet,
                    "l1_tint_mask",
                    92u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_10()) {
                return false;
            }
            return true;
        }
        bool textures_51(const material_evidence::MaterialSnapshot &raw,
            const MaterialPacket &packet,
            const MaterialDemand &demand,
            bool,
            NativeMaterialBindings &output,
            MaterialError &failure) {
            const auto bind_0 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(0u, "color", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l0_color",
                    71u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_0()) {
                return false;
            }
            const auto bind_1 = [&]() -> bool {
                return image(packet,
                    "l0_coverage_mask",
                    74u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_1()) {
                return false;
            }
            const auto bind_2 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(0u, "emission", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l0_emissive",
                    73u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_2()) {
                return false;
            }
            const auto bind_3 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(0u, "normal", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l0_normal",
                    72u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_3()) {
                return false;
            }
            const auto bind_4 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(0u, "diffuse_transport", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l0_side",
                    78u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_4()) {
                return false;
            }
            const auto bind_5 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(0u, "tint_mask", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l0_tint_mask",
                    76u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_5()) {
                return false;
            }
            return true;
        }
        bool textures_52(const material_evidence::MaterialSnapshot &raw,
            const MaterialPacket &packet,
            const MaterialDemand &demand,
            bool,
            NativeMaterialBindings &output,
            MaterialError &failure) {
            const auto bind_0 = [&]() -> bool {
                return image(packet,
                    "l0_color",
                    71u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_0()) {
                return false;
            }
            const auto bind_1 = [&]() -> bool {
                return image(packet,
                    "l0_coverage_mask",
                    74u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_1()) {
                return false;
            }
            const auto bind_2 = [&]() -> bool {
                return image(packet,
                    "l0_normal",
                    72u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_2()) {
                return false;
            }
            const auto bind_3 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(0u, "tint_mask", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l0_tint_mask",
                    76u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_3()) {
                return false;
            }
            return true;
        }
        bool textures_53(const material_evidence::MaterialSnapshot &raw,
            const MaterialPacket &packet,
            const MaterialDemand &demand,
            bool,
            NativeMaterialBindings &output,
            MaterialError &failure) {
            const auto bind_0 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(0u, "color", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l0_color",
                    71u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_0()) {
                return false;
            }
            const auto bind_1 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(0u, "normal", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l0_normal",
                    72u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_1()) {
                return false;
            }
            const auto bind_2 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(0u, "side_response", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l0_side",
                    78u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_2()) {
                return false;
            }
            const auto bind_3 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(0u, "tint_mask", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l0_tint_mask",
                    76u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_3()) {
                return false;
            }
            const auto bind_4 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(1u, "color", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l1_color",
                    87u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_4()) {
                return false;
            }
            const auto bind_5 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(1u, "gate", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l1_gate",
                    97u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_5()) {
                return false;
            }
            const auto bind_6 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(1u, "mask", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l1_mask",
                    90u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_6()) {
                return false;
            }
            const auto bind_7 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(1u, "normal", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l1_normal",
                    88u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_7()) {
                return false;
            }
            const auto bind_8 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(1u, "side_response", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l1_side",
                    94u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_8()) {
                return false;
            }
            const auto bind_9 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(1u, "tint_mask", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l1_tint_mask",
                    92u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_9()) {
                return false;
            }
            const auto bind_10 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 2u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(2u, "color", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l2_color",
                    103u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_10()) {
                return false;
            }
            const auto bind_11 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 2u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(2u, "gate", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l2_gate",
                    113u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_11()) {
                return false;
            }
            const auto bind_12 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 2u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(2u, "mask", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l2_mask",
                    106u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_12()) {
                return false;
            }
            const auto bind_13 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 2u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(2u, "normal", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l2_normal",
                    104u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_13()) {
                return false;
            }
            const auto bind_14 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 2u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(2u, "side_response", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l2_side",
                    110u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_14()) {
                return false;
            }
            const auto bind_15 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 2u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(2u, "tint_mask", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l2_tint_mask",
                    108u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_15()) {
                return false;
            }
            const auto bind_16 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 3u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(3u, "color", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l3_color",
                    119u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_16()) {
                return false;
            }
            const auto bind_17 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 3u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(3u, "gate", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l3_gate",
                    129u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_17()) {
                return false;
            }
            const auto bind_18 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 3u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(3u, "mask", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l3_mask",
                    122u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_18()) {
                return false;
            }
            const auto bind_19 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 3u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(3u, "normal", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l3_normal",
                    120u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_19()) {
                return false;
            }
            const auto bind_20 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 3u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(3u, "side_response", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l3_side",
                    126u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_20()) {
                return false;
            }
            const auto bind_21 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 3u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(3u, "tint_mask", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l3_tint_mask",
                    124u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_21()) {
                return false;
            }
            return true;
        }
        bool textures_54(const material_evidence::MaterialSnapshot &raw,
            const MaterialPacket &packet,
            const MaterialDemand &demand,
            bool,
            NativeMaterialBindings &output,
            MaterialError &failure) {
            const auto bind_0 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(0u, "color", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l0_color",
                    71u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_0()) {
                return false;
            }
            const auto bind_1 = [&]() -> bool {
                return image(packet,
                    "l0_coverage_mask",
                    74u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_1()) {
                return false;
            }
            const auto bind_2 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(0u, "normal", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l0_normal",
                    72u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_2()) {
                return false;
            }
            const auto bind_3 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(0u, "side_response", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l0_side",
                    78u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_3()) {
                return false;
            }
            const auto bind_4 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(0u, "tint_mask", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l0_tint_mask",
                    76u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_4()) {
                return false;
            }
            const auto bind_5 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(1u, "color", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l1_color",
                    87u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_5()) {
                return false;
            }
            const auto bind_6 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(1u, "gate", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l1_gate",
                    97u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_6()) {
                return false;
            }
            const auto bind_7 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(1u, "mask", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l1_mask",
                    90u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_7()) {
                return false;
            }
            const auto bind_8 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(1u, "normal", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l1_normal",
                    88u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_8()) {
                return false;
            }
            const auto bind_9 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(1u, "side_response", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l1_side",
                    94u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_9()) {
                return false;
            }
            const auto bind_10 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(1u, "tint_mask", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l1_tint_mask",
                    92u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_10()) {
                return false;
            }
            const auto bind_11 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 2u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(2u, "color", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l2_color",
                    103u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_11()) {
                return false;
            }
            const auto bind_12 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 2u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(2u, "gate", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l2_gate",
                    113u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_12()) {
                return false;
            }
            const auto bind_13 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 2u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(2u, "mask", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l2_mask",
                    106u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_13()) {
                return false;
            }
            const auto bind_14 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 2u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(2u, "normal", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l2_normal",
                    104u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_14()) {
                return false;
            }
            const auto bind_15 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 2u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(2u, "side_response", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l2_side",
                    110u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_15()) {
                return false;
            }
            const auto bind_16 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 2u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(2u, "tint_mask", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l2_tint_mask",
                    108u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_16()) {
                return false;
            }
            const auto bind_17 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 3u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(3u, "color", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l3_color",
                    119u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_17()) {
                return false;
            }
            const auto bind_18 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 3u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(3u, "gate", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l3_gate",
                    129u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_18()) {
                return false;
            }
            const auto bind_19 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 3u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(3u, "mask", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l3_mask",
                    122u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_19()) {
                return false;
            }
            const auto bind_20 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 3u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(3u, "normal", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l3_normal",
                    120u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_20()) {
                return false;
            }
            const auto bind_21 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 3u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(3u, "side_response", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l3_side",
                    126u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_21()) {
                return false;
            }
            const auto bind_22 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 3u)) {
                    return true;
                }
                bool active = false;
                if (!demand.texture_active(3u, "tint_mask", active, failure)) {
                    return false;
                }
                if (!active) {
                    return true;
                }
                return image(packet,
                    "l3_tint_mask",
                    124u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_22()) {
                return false;
            }
            return true;
        }
        bool textures_55(const material_evidence::MaterialSnapshot &,
            const MaterialPacket &packet,
            const MaterialDemand &,
            bool,
            NativeMaterialBindings &output,
            MaterialError &failure) {
            const auto bind_0 = [&]() -> bool {
                return image(packet,
                    "card_t44",
                    44u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_0()) {
                return false;
            }
            const auto bind_1 = [&]() -> bool {
                return image(packet,
                    "card_t45",
                    45u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_1()) {
                return false;
            }
            const auto bind_2 = [&]() -> bool {
                return image(packet,
                    "card_t46",
                    46u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_2()) {
                return false;
            }
            const auto bind_3 = [&]() -> bool {
                return image(packet,
                    "card_t47",
                    47u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_3()) {
                return false;
            }
            const auto bind_4 = [&]() -> bool {
                return image(packet,
                    "card_t48",
                    48u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_4()) {
                return false;
            }
            const auto bind_5 = [&]() -> bool {
                return image(packet,
                    "card_t49",
                    49u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_5()) {
                return false;
            }
            const auto bind_6 = [&]() -> bool {
                return image(packet,
                    "card_t69",
                    69u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_6()) {
                return false;
            }
            const auto bind_7 = [&]() -> bool {
                return image(packet,
                    "card_t76",
                    76u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_7()) {
                return false;
            }
            return true;
        }
        bool textures_56(const material_evidence::MaterialSnapshot &,
            const MaterialPacket &packet,
            const MaterialDemand &,
            bool,
            NativeMaterialBindings &output,
            MaterialError &failure) {
            const auto bind_0 = [&]() -> bool {
                return image(packet,
                    "card_t44",
                    44u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_0()) {
                return false;
            }
            const auto bind_1 = [&]() -> bool {
                return image(packet,
                    "card_t45",
                    45u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_1()) {
                return false;
            }
            const auto bind_2 = [&]() -> bool {
                return image(packet,
                    "card_t46",
                    46u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_2()) {
                return false;
            }
            const auto bind_3 = [&]() -> bool {
                return image(packet,
                    "card_t47",
                    47u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_3()) {
                return false;
            }
            const auto bind_4 = [&]() -> bool {
                return image(packet,
                    "card_t48",
                    48u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_4()) {
                return false;
            }
            const auto bind_5 = [&]() -> bool {
                return image(packet,
                    "card_t49",
                    49u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_5()) {
                return false;
            }
            return true;
        }
        bool textures_57(const material_evidence::MaterialSnapshot &,
            const MaterialPacket &packet,
            const MaterialDemand &,
            bool,
            NativeMaterialBindings &output,
            MaterialError &failure) {
            const auto bind_0 = [&]() -> bool {
                return image(packet,
                    "card_t44",
                    44u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_0()) {
                return false;
            }
            const auto bind_1 = [&]() -> bool {
                return image(packet,
                    "card_t45",
                    45u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_1()) {
                return false;
            }
            const auto bind_2 = [&]() -> bool {
                return image(packet,
                    "card_t47",
                    47u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_2()) {
                return false;
            }
            const auto bind_3 = [&]() -> bool {
                return image(packet,
                    "card_t48",
                    48u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_3()) {
                return false;
            }
            const auto bind_4 = [&]() -> bool {
                return image(packet,
                    "card_t49",
                    49u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_4()) {
                return false;
            }
            return true;
        }
        bool textures_58(const material_evidence::MaterialSnapshot &,
            const MaterialPacket &packet,
            const MaterialDemand &,
            bool,
            NativeMaterialBindings &output,
            MaterialError &failure) {
            const auto bind_0 = [&]() -> bool {
                return image(packet,
                    "card_t44",
                    44u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_0()) {
                return false;
            }
            const auto bind_1 = [&]() -> bool {
                return image(packet,
                    "card_t45",
                    45u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_1()) {
                return false;
            }
            const auto bind_2 = [&]() -> bool {
                return image(packet,
                    "card_t47",
                    47u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_2()) {
                return false;
            }
            const auto bind_3 = [&]() -> bool {
                return image(packet,
                    "card_t48",
                    48u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_3()) {
                return false;
            }
            return true;
        }
        bool textures_59(const material_evidence::MaterialSnapshot &,
            const MaterialPacket &packet,
            const MaterialDemand &,
            bool,
            NativeMaterialBindings &output,
            MaterialError &failure) {
            const auto bind_0 = [&]() -> bool {
                return image(packet,
                    "card_t44",
                    44u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_0()) {
                return false;
            }
            const auto bind_1 = [&]() -> bool {
                return image(packet,
                    "card_t45",
                    45u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_1()) {
                return false;
            }
            const auto bind_2 = [&]() -> bool {
                return image(packet,
                    "card_t46",
                    46u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_2()) {
                return false;
            }
            const auto bind_3 = [&]() -> bool {
                return image(packet,
                    "card_t47",
                    47u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_3()) {
                return false;
            }
            const auto bind_4 = [&]() -> bool {
                return image(packet,
                    "card_t48",
                    48u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_4()) {
                return false;
            }
            const auto bind_5 = [&]() -> bool {
                return image(packet,
                    "card_t49",
                    49u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_5()) {
                return false;
            }
            const auto bind_6 = [&]() -> bool {
                return image(packet,
                    "card_t76",
                    76u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_6()) {
                return false;
            }
            return true;
        }
        bool textures_60(const material_evidence::MaterialSnapshot &,
            const MaterialPacket &packet,
            const MaterialDemand &,
            bool coverage,
            NativeMaterialBindings &output,
            MaterialError &failure) {
            const auto bind_0 = [&]() -> bool {
                return image(packet,
                    "l0_color",
                    71u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_0()) {
                return false;
            }
            const auto bind_1 = [&]() -> bool {
                if (!(coverage)) {
                    return true;
                }
                return image(packet,
                    "l0_coverage",
                    74u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_1()) {
                return false;
            }
            const auto bind_2 = [&]() -> bool {
                return image(packet,
                    "l0_gate",
                    81u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_2()) {
                return false;
            }
            const auto bind_3 = [&]() -> bool {
                return image(packet,
                    "l0_normal",
                    72u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_3()) {
                return false;
            }
            const auto bind_4 = [&]() -> bool {
                return image(packet,
                    "l0_side",
                    78u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_4()) {
                return false;
            }
            return true;
        }
        bool textures_61(const material_evidence::MaterialSnapshot &raw,
            const MaterialPacket &packet,
            const MaterialDemand &,
            bool,
            NativeMaterialBindings &output,
            MaterialError &failure) {
            const auto bind_0 = [&]() -> bool {
                return image(packet,
                    "l0_color",
                    71u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_0()) {
                return false;
            }
            const auto bind_1 = [&]() -> bool {
                return image(packet,
                    "l0_coverage",
                    74u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_1()) {
                return false;
            }
            const auto bind_2 = [&]() -> bool {
                return image(packet,
                    "l0_gate",
                    81u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_2()) {
                return false;
            }
            const auto bind_3 = [&]() -> bool {
                return image(packet,
                    "l0_mfp",
                    78u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_3()) {
                return false;
            }
            const auto bind_4 = [&]() -> bool {
                return image(packet,
                    "l0_normal",
                    72u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_4()) {
                return false;
            }
            const auto bind_5 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_5 = 0;
                if (!file_word(packet, 85u, {}, 0u, word_5, failure)) {
                    return false;
                }
                if (!((word_5 & 0x1000u) == 0x1000u)) {
                    return true;
                }
                return image(packet,
                    "l0_tint",
                    76u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_5()) {
                return false;
            }
            return true;
        }
        bool textures_62(const material_evidence::MaterialSnapshot &,
            const MaterialPacket &packet,
            const MaterialDemand &,
            bool,
            NativeMaterialBindings &output,
            MaterialError &failure) {
            const auto bind_0 = [&]() -> bool {
                return image(packet,
                    "base_gate",
                    81u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_0()) {
                return false;
            }
            const auto bind_1 = [&]() -> bool {
                return image(packet,
                    "color",
                    71u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_1()) {
                return false;
            }
            const auto bind_2 = [&]() -> bool {
                return image(packet,
                    "normal",
                    72u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_2()) {
                return false;
            }
            const auto bind_3 = [&]() -> bool {
                return image(packet,
                    "pre_mask",
                    74u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_3()) {
                return false;
            }
            const auto bind_4 = [&]() -> bool {
                return image(packet,
                    "scatter",
                    78u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_4()) {
                return false;
            }
            return true;
        }
        bool textures_63(const material_evidence::MaterialSnapshot &raw,
            const MaterialPacket &packet,
            const MaterialDemand &,
            bool coverage,
            NativeMaterialBindings &output,
            MaterialError &failure) {
            const auto bind_0 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_0 = 0;
                if (!file_word(packet, 85u, {}, 0u, word_0, failure)) {
                    return false;
                }
                if (!((word_0 & 0x80u) == 0x80u)) {
                    return true;
                }
                return image(packet,
                    "color",
                    71u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_0()) {
                return false;
            }
            const auto bind_1 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_1 = 0;
                if (!file_word(packet, 85u, {}, 0u, word_1, failure)) {
                    return false;
                }
                if (!((word_1 & 0x4000u) == 0x4000u)) {
                    return true;
                }
                return image(packet,
                    "compound",
                    78u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_1()) {
                return false;
            }
            const auto bind_2 = [&]() -> bool {
                if (!(coverage)) {
                    return true;
                }
                return image(packet,
                    "coverage",
                    74u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_2()) {
                return false;
            }
            const auto bind_3 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_3 = 0;
                if (!file_word(packet, 85u, {}, 1u, word_3, failure)) {
                    return false;
                }
                if (!((word_3 & 0x2000u) == 0x2000u)) {
                    return true;
                }
                return image(packet,
                    "gate",
                    81u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_3()) {
                return false;
            }
            const auto bind_4 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_4 = 0;
                if (!file_word(packet, 85u, {}, 0u, word_4, failure)) {
                    return false;
                }
                if (!((word_4 & 0x800u) == 0x800u)) {
                    return true;
                }
                return image(packet,
                    "height",
                    75u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_4()) {
                return false;
            }
            const auto bind_5 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_5 = 0;
                if (!file_word(packet, 85u, {}, 0u, word_5, failure)) {
                    return false;
                }
                if (!((word_5 & 0x100u) == 0x100u)) {
                    return true;
                }
                return image(packet,
                    "normal",
                    72u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_5()) {
                return false;
            }
            const auto bind_6 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_6 = 0;
                if (!file_word(packet, 85u, {}, 0u, word_6, failure)) {
                    return false;
                }
                if (!((word_6 & 0x1000u) == 0x1000u)) {
                    return true;
                }
                return image(packet,
                    "tint_mask",
                    76u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_6()) {
                return false;
            }
            return true;
        }
        bool textures_64(const material_evidence::MaterialSnapshot &raw,
            const MaterialPacket &packet,
            const MaterialDemand &,
            bool,
            NativeMaterialBindings &output,
            MaterialError &failure) {
            const auto bind_0 = [&]() -> bool {
                return image(packet,
                    "l0_color",
                    71u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_0()) {
                return false;
            }
            const auto bind_1 = [&]() -> bool {
                return image(packet,
                    "l0_coverage",
                    74u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_1()) {
                return false;
            }
            const auto bind_2 = [&]() -> bool {
                return image(packet,
                    "l0_gate",
                    81u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_2()) {
                return false;
            }
            const auto bind_3 = [&]() -> bool {
                return image(packet,
                    "l0_normal",
                    72u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_3()) {
                return false;
            }
            const auto bind_4 = [&]() -> bool {
                return image(packet,
                    "l0_side",
                    78u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_4()) {
                return false;
            }
            const auto bind_5 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_5 = 0;
                if (!file_word(packet, 85u, {}, 0u, word_5, failure)) {
                    return false;
                }
                if (!((word_5 & 0x1000u) == 0x1000u)) {
                    return true;
                }
                return image(packet,
                    "l0_tint",
                    76u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_5()) {
                return false;
            }
            return true;
        }
        bool textures_65(const material_evidence::MaterialSnapshot &raw,
            const MaterialPacket &packet,
            const MaterialDemand &,
            bool,
            NativeMaterialBindings &output,
            MaterialError &failure) {
            const auto bind_0 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u && raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_0 = 0;
                if (!file_word(packet, 85u, {}, 0u, word_0, failure)) {
                    return false;
                }
                if (!((word_0 & 0x80u) == 0x80u)) {
                    return true;
                }
                return image(packet,
                    "l0_color",
                    71u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_0()) {
                return false;
            }
            const auto bind_1 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u && raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_1 = 0;
                if (!file_word(packet, 85u, {}, 0u, word_1, failure)) {
                    return false;
                }
                if (!((word_1 & 0x200u) == 0x200u)) {
                    return true;
                }
                return image(packet,
                    "l0_emission",
                    73u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_1()) {
                return false;
            }
            const auto bind_2 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u && raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_2 = 0;
                if (!file_word(packet, 85u, {}, 1u, word_2, failure)) {
                    return false;
                }
                if (!((word_2 & 0x2000u) == 0x2000u)) {
                    return true;
                }
                return image(packet,
                    "l0_gate",
                    81u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_2()) {
                return false;
            }
            const auto bind_3 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u && raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_3 = 0;
                if (!file_word(packet, 85u, {}, 0u, word_3, failure)) {
                    return false;
                }
                if (!((word_3 & 0x4000u) == 0x4000u)) {
                    return true;
                }
                return image(packet,
                    "l0_medium",
                    78u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_3()) {
                return false;
            }
            const auto bind_4 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u && raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_4 = 0;
                if (!file_word(packet, 85u, {}, 0u, word_4, failure)) {
                    return false;
                }
                if (!((word_4 & 0x100u) == 0x100u)) {
                    return true;
                }
                return image(packet,
                    "l0_normal",
                    72u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_4()) {
                return false;
            }
            const auto bind_5 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u && raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_5 = 0;
                if (!file_word(packet, 85u, {}, 0u, word_5, failure)) {
                    return false;
                }
                if (!((word_5 & 0x2000u) == 0x2000u)) {
                    return true;
                }
                return image(packet,
                    "l0_tint",
                    77u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_5()) {
                return false;
            }
            const auto bind_6 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u && raw.gpu.layer_count > 1u)) {
                    return true;
                }
                std::uint32_t word_6 = 0;
                if (!file_word(packet, 96u, {}, 0u, word_6, failure)) {
                    return false;
                }
                if (!((word_6 & 0x80u) == 0x80u)) {
                    return true;
                }
                return image(packet,
                    "l1_color",
                    87u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_6()) {
                return false;
            }
            const auto bind_7 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u && raw.gpu.layer_count > 1u)) {
                    return true;
                }
                std::uint32_t word_7 = 0;
                if (!file_word(packet, 96u, {}, 1u, word_7, failure)) {
                    return false;
                }
                if (!((word_7 & 0x2000u) == 0x2000u)) {
                    return true;
                }
                return image(packet,
                    "l1_gate",
                    97u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_7()) {
                return false;
            }
            const auto bind_8 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u && raw.gpu.layer_count > 1u)) {
                    return true;
                }
                std::uint32_t word_8 = 0;
                if (!file_word(packet, 96u, {}, 0u, word_8, failure)) {
                    return false;
                }
                if (!((word_8 & 0x400u) == 0x400u)) {
                    return true;
                }
                return image(packet,
                    "l1_mask",
                    90u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_8()) {
                return false;
            }
            const auto bind_9 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u && raw.gpu.layer_count > 1u)) {
                    return true;
                }
                std::uint32_t word_9 = 0;
                if (!file_word(packet, 96u, {}, 0u, word_9, failure)) {
                    return false;
                }
                if (!((word_9 & 0x4000u) == 0x4000u)) {
                    return true;
                }
                return image(packet,
                    "l1_medium",
                    94u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_9()) {
                return false;
            }
            const auto bind_10 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u && raw.gpu.layer_count > 1u)) {
                    return true;
                }
                std::uint32_t word_10 = 0;
                if (!file_word(packet, 96u, {}, 0u, word_10, failure)) {
                    return false;
                }
                if (!((word_10 & 0x100u) == 0x100u)) {
                    return true;
                }
                return image(packet,
                    "l1_normal",
                    88u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_10()) {
                return false;
            }
            const auto bind_11 = [&]() -> bool {
                std::uint32_t word_11 = 0;
                if (!file_word(packet, 8u, {}, 1u, word_11, failure)) {
                    return false;
                }
                if (!((word_11 & 0x6u) == 0x6u)) {
                    return true;
                }
                return image(packet,
                    "season",
                    5u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_11()) {
                return false;
            }
            return true;
        }
        bool textures_66(const material_evidence::MaterialSnapshot &raw,
            const MaterialPacket &packet,
            const MaterialDemand &,
            bool,
            NativeMaterialBindings &output,
            MaterialError &failure) {
            const auto bind_0 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                return image(packet,
                    "normal",
                    72u,
                    {},
                    true,
                    material::TextureView::linear,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_0()) {
                return false;
            }
            return true;
        }
        bool textures_67(const material_evidence::MaterialSnapshot &raw,
            const MaterialPacket &packet,
            const MaterialDemand &,
            bool,
            NativeMaterialBindings &output,
            MaterialError &failure) {
            const auto bind_0 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_0 = 0;
                if (!file_word(packet, 85u, {}, 0u, word_0, failure)) {
                    return false;
                }
                if (!((word_0 & 0x80u) == 0x80u)) {
                    return true;
                }
                return image(packet,
                    "l0_color",
                    71u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_0()) {
                return false;
            }
            const auto bind_1 = [&]() -> bool {
                return image(packet,
                    "l0_gate",
                    81u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_1()) {
                return false;
            }
            const auto bind_2 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_2 = 0;
                if (!file_word(packet, 85u, {}, 0u, word_2, failure)) {
                    return false;
                }
                if (!((word_2 & 0x400u) == 0x400u)) {
                    return true;
                }
                return image(packet,
                    "l0_mask",
                    74u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_2()) {
                return false;
            }
            const auto bind_3 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_3 = 0;
                if (!file_word(packet, 85u, {}, 0u, word_3, failure)) {
                    return false;
                }
                if (!((word_3 & 0x100u) == 0x100u)) {
                    return true;
                }
                return image(packet,
                    "l0_normal",
                    72u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_3()) {
                return false;
            }
            const auto bind_4 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_4 = 0;
                if (!file_word(packet, 85u, {}, 0u, word_4, failure)) {
                    return false;
                }
                if (!((word_4 & 0x74000u) != 0u)) {
                    return true;
                }
                return image(packet,
                    "l0_side",
                    78u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_4()) {
                return false;
            }
            const auto bind_5 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_5 = 0;
                if (!file_word(packet, 85u, {}, 0u, word_5, failure)) {
                    return false;
                }
                if (!((word_5 & 0x1000u) == 0x1000u)) {
                    return true;
                }
                return image(packet,
                    "l0_tint",
                    76u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_5()) {
                return false;
            }
            return true;
        }
        bool textures_68(const material_evidence::MaterialSnapshot &raw,
            const MaterialPacket &packet,
            const MaterialDemand &,
            bool,
            NativeMaterialBindings &output,
            MaterialError &failure) {
            const auto bind_0 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                std::uint32_t word_0 = 0;
                if (!file_word(packet, 96u, {}, 0u, word_0, failure)) {
                    return false;
                }
                if (!((word_0 & 0x80u) == 0x80u)) {
                    return true;
                }
                return image(packet,
                    "l1_color",
                    87u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_0()) {
                return false;
            }
            const auto bind_1 = [&]() -> bool {
                return image(packet,
                    "l1_gate",
                    97u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_1()) {
                return false;
            }
            const auto bind_2 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                std::uint32_t word_2 = 0;
                if (!file_word(packet, 96u, {}, 0u, word_2, failure)) {
                    return false;
                }
                if (!((word_2 & 0x400u) == 0x400u)) {
                    return true;
                }
                return image(packet,
                    "l1_mask",
                    90u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_2()) {
                return false;
            }
            const auto bind_3 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                std::uint32_t word_3 = 0;
                if (!file_word(packet, 96u, {}, 0u, word_3, failure)) {
                    return false;
                }
                if (!((word_3 & 0x100u) == 0x100u)) {
                    return true;
                }
                return image(packet,
                    "l1_normal",
                    88u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_3()) {
                return false;
            }
            const auto bind_4 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                std::uint32_t word_4 = 0;
                if (!file_word(packet, 96u, {}, 0u, word_4, failure)) {
                    return false;
                }
                if (!((word_4 & 0x74000u) != 0u)) {
                    return true;
                }
                return image(packet,
                    "l1_side",
                    94u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_4()) {
                return false;
            }
            const auto bind_5 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                std::uint32_t word_5 = 0;
                if (!file_word(packet, 96u, {}, 0u, word_5, failure)) {
                    return false;
                }
                if (!((word_5 & 0x1000u) == 0x1000u)) {
                    return true;
                }
                return image(packet,
                    "l1_tint",
                    92u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_5()) {
                return false;
            }
            return true;
        }
        bool textures_69(const material_evidence::MaterialSnapshot &raw,
            const MaterialPacket &packet,
            const MaterialDemand &,
            bool,
            NativeMaterialBindings &output,
            MaterialError &failure) {
            const auto bind_0 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 2u)) {
                    return true;
                }
                std::uint32_t word_0 = 0;
                if (!file_word(packet, 107u, {}, 0u, word_0, failure)) {
                    return false;
                }
                if (!((word_0 & 0x80u) == 0x80u)) {
                    return true;
                }
                return image(packet,
                    "l2_color",
                    103u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_0()) {
                return false;
            }
            const auto bind_1 = [&]() -> bool {
                return image(packet,
                    "l2_gate",
                    113u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_1()) {
                return false;
            }
            const auto bind_2 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 2u)) {
                    return true;
                }
                std::uint32_t word_2 = 0;
                if (!file_word(packet, 107u, {}, 0u, word_2, failure)) {
                    return false;
                }
                if (!((word_2 & 0x400u) == 0x400u)) {
                    return true;
                }
                return image(packet,
                    "l2_mask",
                    106u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_2()) {
                return false;
            }
            const auto bind_3 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 2u)) {
                    return true;
                }
                std::uint32_t word_3 = 0;
                if (!file_word(packet, 107u, {}, 0u, word_3, failure)) {
                    return false;
                }
                if (!((word_3 & 0x100u) == 0x100u)) {
                    return true;
                }
                return image(packet,
                    "l2_normal",
                    104u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_3()) {
                return false;
            }
            const auto bind_4 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 2u)) {
                    return true;
                }
                std::uint32_t word_4 = 0;
                if (!file_word(packet, 107u, {}, 0u, word_4, failure)) {
                    return false;
                }
                if (!((word_4 & 0x74000u) != 0u)) {
                    return true;
                }
                return image(packet,
                    "l2_side",
                    110u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_4()) {
                return false;
            }
            const auto bind_5 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 2u)) {
                    return true;
                }
                std::uint32_t word_5 = 0;
                if (!file_word(packet, 107u, {}, 0u, word_5, failure)) {
                    return false;
                }
                if (!((word_5 & 0x1000u) == 0x1000u)) {
                    return true;
                }
                return image(packet,
                    "l2_tint",
                    108u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_5()) {
                return false;
            }
            return true;
        }
        bool textures_70(const material_evidence::MaterialSnapshot &raw,
            const MaterialPacket &packet,
            const MaterialDemand &,
            bool,
            NativeMaterialBindings &output,
            MaterialError &failure) {
            const auto bind_0 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 3u)) {
                    return true;
                }
                std::uint32_t word_0 = 0;
                if (!file_word(packet, 118u, {}, 0u, word_0, failure)) {
                    return false;
                }
                if (!((word_0 & 0x80u) == 0x80u)) {
                    return true;
                }
                return image(packet,
                    "l3_color",
                    119u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_0()) {
                return false;
            }
            const auto bind_1 = [&]() -> bool {
                return image(packet,
                    "l3_gate",
                    129u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_1()) {
                return false;
            }
            const auto bind_2 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 3u)) {
                    return true;
                }
                std::uint32_t word_2 = 0;
                if (!file_word(packet, 118u, {}, 0u, word_2, failure)) {
                    return false;
                }
                if (!((word_2 & 0x400u) == 0x400u)) {
                    return true;
                }
                return image(packet,
                    "l3_mask",
                    122u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_2()) {
                return false;
            }
            const auto bind_3 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 3u)) {
                    return true;
                }
                std::uint32_t word_3 = 0;
                if (!file_word(packet, 118u, {}, 0u, word_3, failure)) {
                    return false;
                }
                if (!((word_3 & 0x100u) == 0x100u)) {
                    return true;
                }
                return image(packet,
                    "l3_normal",
                    120u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_3()) {
                return false;
            }
            const auto bind_4 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 3u)) {
                    return true;
                }
                std::uint32_t word_4 = 0;
                if (!file_word(packet, 118u, {}, 0u, word_4, failure)) {
                    return false;
                }
                if (!((word_4 & 0x74000u) != 0u)) {
                    return true;
                }
                return image(packet,
                    "l3_side",
                    126u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_4()) {
                return false;
            }
            const auto bind_5 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 3u)) {
                    return true;
                }
                std::uint32_t word_5 = 0;
                if (!file_word(packet, 118u, {}, 0u, word_5, failure)) {
                    return false;
                }
                if (!((word_5 & 0x1000u) == 0x1000u)) {
                    return true;
                }
                return image(packet,
                    "l3_tint",
                    124u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_5()) {
                return false;
            }
            return true;
        }
        bool textures_71(const material_evidence::MaterialSnapshot &raw,
            const MaterialPacket &packet,
            const MaterialDemand &,
            bool,
            NativeMaterialBindings &output,
            MaterialError &failure) {
            const auto bind_0 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_0 = 0;
                if (!file_word(packet, 85u, {}, 0u, word_0, failure)) {
                    return false;
                }
                if (!((word_0 & 0x2000u) == 0x2000u)) {
                    return true;
                }
                return image(packet,
                    "l0_ready",
                    77u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_0()) {
                return false;
            }
            return true;
        }
        bool textures_72(const material_evidence::MaterialSnapshot &raw,
            const MaterialPacket &packet,
            const MaterialDemand &,
            bool,
            NativeMaterialBindings &output,
            MaterialError &failure) {
            const auto bind_0 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_0 = 0;
                if (!file_word(packet, 85u, {}, 0u, word_0, failure)) {
                    return false;
                }
                if (!((word_0 & 0x80u) == 0x80u)) {
                    return true;
                }
                return image(packet,
                    "l0_color",
                    71u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_0()) {
                return false;
            }
            const auto bind_1 = [&]() -> bool {
                return image(packet,
                    "l0_gate",
                    81u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_1()) {
                return false;
            }
            const auto bind_2 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_2 = 0;
                if (!file_word(packet, 85u, {}, 0u, word_2, failure)) {
                    return false;
                }
                if (!((word_2 & 0x800u) == 0x800u)) {
                    return true;
                }
                return image(packet,
                    "l0_height",
                    75u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_2()) {
                return false;
            }
            const auto bind_3 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_3 = 0;
                if (!file_word(packet, 85u, {}, 0u, word_3, failure)) {
                    return false;
                }
                if (!((word_3 & 0x100u) == 0x100u)) {
                    return true;
                }
                return image(packet,
                    "l0_normal",
                    72u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_3()) {
                return false;
            }
            const auto bind_4 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_4 = 0;
                if (!file_word(packet, 85u, {}, 0u, word_4, failure)) {
                    return false;
                }
                if (!((word_4 & 0x74000u) != 0u)) {
                    return true;
                }
                return image(packet,
                    "l0_side",
                    78u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_4()) {
                return false;
            }
            const auto bind_5 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_5 = 0;
                if (!file_word(packet, 85u, {}, 0u, word_5, failure)) {
                    return false;
                }
                if (!((word_5 & 0x1000u) == 0x1000u)) {
                    return true;
                }
                return image(packet,
                    "l0_tint",
                    76u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_5()) {
                return false;
            }
            return true;
        }
        bool textures_73(const material_evidence::MaterialSnapshot &raw,
            const MaterialPacket &packet,
            const MaterialDemand &,
            bool,
            NativeMaterialBindings &output,
            MaterialError &failure) {
            const auto bind_0 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                std::uint32_t word_0 = 0;
                if (!file_word(packet, 96u, {}, 0u, word_0, failure)) {
                    return false;
                }
                if (!((word_0 & 0x80u) == 0x80u)) {
                    return true;
                }
                return image(packet,
                    "l1_color",
                    87u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_0()) {
                return false;
            }
            const auto bind_1 = [&]() -> bool {
                return image(packet,
                    "l1_gate",
                    97u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_1()) {
                return false;
            }
            const auto bind_2 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                std::uint32_t word_2 = 0;
                if (!file_word(packet, 96u, {}, 0u, word_2, failure)) {
                    return false;
                }
                if (!((word_2 & 0x100u) == 0x100u)) {
                    return true;
                }
                return image(packet,
                    "l1_normal",
                    88u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_2()) {
                return false;
            }
            const auto bind_3 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                std::uint32_t word_3 = 0;
                if (!file_word(packet, 96u, {}, 0u, word_3, failure)) {
                    return false;
                }
                if (!((word_3 & 0x74000u) != 0u)) {
                    return true;
                }
                return image(packet,
                    "l1_side",
                    94u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_3()) {
                return false;
            }
            const auto bind_4 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                std::uint32_t word_4 = 0;
                if (!file_word(packet, 96u, {}, 0u, word_4, failure)) {
                    return false;
                }
                if (!((word_4 & 0x1000u) == 0x1000u)) {
                    return true;
                }
                return image(packet,
                    "l1_tint",
                    92u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_4()) {
                return false;
            }
            return true;
        }
        bool textures_74(const material_evidence::MaterialSnapshot &raw,
            const MaterialPacket &packet,
            const MaterialDemand &,
            bool,
            NativeMaterialBindings &output,
            MaterialError &failure) {
            const auto bind_0 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 2u)) {
                    return true;
                }
                std::uint32_t word_0 = 0;
                if (!file_word(packet, 107u, {}, 0u, word_0, failure)) {
                    return false;
                }
                if (!((word_0 & 0x80u) == 0x80u)) {
                    return true;
                }
                return image(packet,
                    "l2_color",
                    103u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_0()) {
                return false;
            }
            const auto bind_1 = [&]() -> bool {
                return image(packet,
                    "l2_gate",
                    113u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_1()) {
                return false;
            }
            const auto bind_2 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 2u)) {
                    return true;
                }
                std::uint32_t word_2 = 0;
                if (!file_word(packet, 107u, {}, 0u, word_2, failure)) {
                    return false;
                }
                if (!((word_2 & 0x100u) == 0x100u)) {
                    return true;
                }
                return image(packet,
                    "l2_normal",
                    104u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_2()) {
                return false;
            }
            const auto bind_3 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 2u)) {
                    return true;
                }
                std::uint32_t word_3 = 0;
                if (!file_word(packet, 107u, {}, 0u, word_3, failure)) {
                    return false;
                }
                if (!((word_3 & 0x74000u) != 0u)) {
                    return true;
                }
                return image(packet,
                    "l2_side",
                    110u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_3()) {
                return false;
            }
            const auto bind_4 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 2u)) {
                    return true;
                }
                std::uint32_t word_4 = 0;
                if (!file_word(packet, 107u, {}, 0u, word_4, failure)) {
                    return false;
                }
                if (!((word_4 & 0x1000u) == 0x1000u)) {
                    return true;
                }
                return image(packet,
                    "l2_tint",
                    108u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_4()) {
                return false;
            }
            return true;
        }
        bool textures_75(const material_evidence::MaterialSnapshot &raw,
            const MaterialPacket &packet,
            const MaterialDemand &,
            bool,
            NativeMaterialBindings &output,
            MaterialError &failure) {
            const auto bind_0 = [&]() -> bool {
                return image(packet,
                    "l0_alpha",
                    74u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_0()) {
                return false;
            }
            const auto bind_1 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_1 = 0;
                if (!file_word(packet, 85u, {}, 0u, word_1, failure)) {
                    return false;
                }
                if (!((word_1 & 0x80u) == 0x80u)) {
                    return true;
                }
                return image(packet,
                    "l0_color",
                    71u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_1()) {
                return false;
            }
            const auto bind_2 = [&]() -> bool {
                return image(packet,
                    "l0_gate",
                    81u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_2()) {
                return false;
            }
            const auto bind_3 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_3 = 0;
                if (!file_word(packet, 85u, {}, 0u, word_3, failure)) {
                    return false;
                }
                if (!((word_3 & 0x800u) == 0x800u)) {
                    return true;
                }
                return image(packet,
                    "l0_height",
                    75u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_3()) {
                return false;
            }
            const auto bind_4 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_4 = 0;
                if (!file_word(packet, 85u, {}, 0u, word_4, failure)) {
                    return false;
                }
                if (!((word_4 & 0x100u) == 0x100u)) {
                    return true;
                }
                return image(packet,
                    "l0_normal",
                    72u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_4()) {
                return false;
            }
            const auto bind_5 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_5 = 0;
                if (!file_word(packet, 85u, {}, 0u, word_5, failure)) {
                    return false;
                }
                if (!((word_5 & 0x74000u) != 0u)) {
                    return true;
                }
                return image(packet,
                    "l0_side",
                    78u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_5()) {
                return false;
            }
            const auto bind_6 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 0u)) {
                    return true;
                }
                std::uint32_t word_6 = 0;
                if (!file_word(packet, 85u, {}, 0u, word_6, failure)) {
                    return false;
                }
                if (!((word_6 & 0x1000u) == 0x1000u)) {
                    return true;
                }
                return image(packet,
                    "l0_tint",
                    76u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_6()) {
                return false;
            }
            return true;
        }
        bool textures_76(const material_evidence::MaterialSnapshot &raw,
            const MaterialPacket &packet,
            const MaterialDemand &,
            bool,
            NativeMaterialBindings &output,
            MaterialError &failure) {
            const auto bind_0 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                std::uint32_t word_0 = 0;
                if (!file_word(packet, 96u, {}, 0u, word_0, failure)) {
                    return false;
                }
                if (!((word_0 & 0x400u) == 0x400u)) {
                    return true;
                }
                return image(packet,
                    "l1_alpha",
                    90u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_0()) {
                return false;
            }
            const auto bind_1 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                std::uint32_t word_1 = 0;
                if (!file_word(packet, 96u, {}, 0u, word_1, failure)) {
                    return false;
                }
                if (!((word_1 & 0x80u) == 0x80u)) {
                    return true;
                }
                return image(packet,
                    "l1_color",
                    87u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_1()) {
                return false;
            }
            const auto bind_2 = [&]() -> bool {
                return image(packet,
                    "l1_gate",
                    97u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_2()) {
                return false;
            }
            const auto bind_3 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                std::uint32_t word_3 = 0;
                if (!file_word(packet, 96u, {}, 0u, word_3, failure)) {
                    return false;
                }
                if (!((word_3 & 0x100u) == 0x100u)) {
                    return true;
                }
                return image(packet,
                    "l1_normal",
                    88u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_3()) {
                return false;
            }
            const auto bind_4 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                std::uint32_t word_4 = 0;
                if (!file_word(packet, 96u, {}, 0u, word_4, failure)) {
                    return false;
                }
                if (!((word_4 & 0x74000u) != 0u)) {
                    return true;
                }
                return image(packet,
                    "l1_side",
                    94u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_4()) {
                return false;
            }
            const auto bind_5 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 1u)) {
                    return true;
                }
                std::uint32_t word_5 = 0;
                if (!file_word(packet, 96u, {}, 0u, word_5, failure)) {
                    return false;
                }
                if (!((word_5 & 0x1000u) == 0x1000u)) {
                    return true;
                }
                return image(packet,
                    "l1_tint",
                    92u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_5()) {
                return false;
            }
            return true;
        }
        bool textures_77(const material_evidence::MaterialSnapshot &raw,
            const MaterialPacket &packet,
            const MaterialDemand &,
            bool,
            NativeMaterialBindings &output,
            MaterialError &failure) {
            const auto bind_0 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 2u)) {
                    return true;
                }
                std::uint32_t word_0 = 0;
                if (!file_word(packet, 107u, {}, 0u, word_0, failure)) {
                    return false;
                }
                if (!((word_0 & 0x400u) == 0x400u)) {
                    return true;
                }
                return image(packet,
                    "l2_alpha",
                    106u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_0()) {
                return false;
            }
            const auto bind_1 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 2u)) {
                    return true;
                }
                std::uint32_t word_1 = 0;
                if (!file_word(packet, 107u, {}, 0u, word_1, failure)) {
                    return false;
                }
                if (!((word_1 & 0x80u) == 0x80u)) {
                    return true;
                }
                return image(packet,
                    "l2_color",
                    103u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_1()) {
                return false;
            }
            const auto bind_2 = [&]() -> bool {
                return image(packet,
                    "l2_gate",
                    113u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_2()) {
                return false;
            }
            const auto bind_3 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 2u)) {
                    return true;
                }
                std::uint32_t word_3 = 0;
                if (!file_word(packet, 107u, {}, 0u, word_3, failure)) {
                    return false;
                }
                if (!((word_3 & 0x100u) == 0x100u)) {
                    return true;
                }
                return image(packet,
                    "l2_normal",
                    104u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_3()) {
                return false;
            }
            const auto bind_4 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 2u)) {
                    return true;
                }
                std::uint32_t word_4 = 0;
                if (!file_word(packet, 107u, {}, 0u, word_4, failure)) {
                    return false;
                }
                if (!((word_4 & 0x74000u) != 0u)) {
                    return true;
                }
                return image(packet,
                    "l2_side",
                    110u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_4()) {
                return false;
            }
            const auto bind_5 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 2u)) {
                    return true;
                }
                std::uint32_t word_5 = 0;
                if (!file_word(packet, 107u, {}, 0u, word_5, failure)) {
                    return false;
                }
                if (!((word_5 & 0x1000u) == 0x1000u)) {
                    return true;
                }
                return image(packet,
                    "l2_tint",
                    108u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_5()) {
                return false;
            }
            return true;
        }
        bool textures_78(const material_evidence::MaterialSnapshot &raw,
            const MaterialPacket &packet,
            const MaterialDemand &,
            bool,
            NativeMaterialBindings &output,
            MaterialError &failure) {
            const auto bind_0 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 3u)) {
                    return true;
                }
                std::uint32_t word_0 = 0;
                if (!file_word(packet, 118u, {}, 0u, word_0, failure)) {
                    return false;
                }
                if (!((word_0 & 0x400u) == 0x400u)) {
                    return true;
                }
                return image(packet,
                    "l3_alpha",
                    122u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_0()) {
                return false;
            }
            const auto bind_1 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 3u)) {
                    return true;
                }
                std::uint32_t word_1 = 0;
                if (!file_word(packet, 118u, {}, 0u, word_1, failure)) {
                    return false;
                }
                if (!((word_1 & 0x80u) == 0x80u)) {
                    return true;
                }
                return image(packet,
                    "l3_color",
                    119u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_1()) {
                return false;
            }
            const auto bind_2 = [&]() -> bool {
                return image(packet,
                    "l3_gate",
                    129u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_2()) {
                return false;
            }
            const auto bind_3 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 3u)) {
                    return true;
                }
                std::uint32_t word_3 = 0;
                if (!file_word(packet, 118u, {}, 0u, word_3, failure)) {
                    return false;
                }
                if (!((word_3 & 0x100u) == 0x100u)) {
                    return true;
                }
                return image(packet,
                    "l3_normal",
                    120u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_3()) {
                return false;
            }
            const auto bind_4 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 3u)) {
                    return true;
                }
                std::uint32_t word_4 = 0;
                if (!file_word(packet, 118u, {}, 0u, word_4, failure)) {
                    return false;
                }
                if (!((word_4 & 0x74000u) != 0u)) {
                    return true;
                }
                return image(packet,
                    "l3_side",
                    126u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_4()) {
                return false;
            }
            const auto bind_5 = [&]() -> bool {
                if (!(raw.gpu.layer_count > 3u)) {
                    return true;
                }
                std::uint32_t word_5 = 0;
                if (!file_word(packet, 118u, {}, 0u, word_5, failure)) {
                    return false;
                }
                if (!((word_5 & 0x1000u) == 0x1000u)) {
                    return true;
                }
                return image(packet,
                    "l3_tint",
                    124u,
                    {},
                    true,
                    material::TextureView::native,
                    material::SamplerOverride{},
                    output,
                    failure);
            };
            if (!bind_5()) {
                return false;
            }
            return true;
        }
        bool banks_0(const material_evidence::MaterialSnapshot &,
            const MaterialPacket &,
            NativeMaterialBindings &,
            MaterialError &) {
            return true;
        }
        bool banks_1(const material_evidence::MaterialSnapshot &,
            const MaterialPacket &packet,
            NativeMaterialBindings &output,
            MaterialError &failure) {
            const std::array<std::string, 9> slots_0 = {
                "bank0", "bank1", "bank2", "bank3", "bank4", "bank5", "bank6", "bank7", "bank8"};
            std::vector<std::uint32_t> images_0;
            const auto map_0_0 = [&]() -> bool {
                std::array<std::uint32_t, 5> indices{};
                indices[0] = 0xfu;
                bool active_0 = true;
                if (active_0) {
                    std::uint32_t word_0_0 = 0;
                    if (!file_word(packet, 85u, {}, 1u, word_0_0, failure)) {
                        return false;
                    }
                    active_0 = (word_0_0 & 0x2000u) == 0x2000u;
                }
                if (active_0) {
                    std::uint32_t word_0_1 = 0;
                    if (!file_word(packet, 85u, {}, 0u, word_0_1, failure)) {
                        return false;
                    }
                    active_0 = (word_0_1 & 0x80u) == 0x80u;
                }
                if (active_0) {
                    std::uint32_t image_0 = 0;
                    if (!packet.texture(71u, image_0, failure, {})) {
                        return false;
                    }
                    if (!bind_material_bank_image(slots_0,
                            images_0,
                            image_0,
                            material::TextureView::linear,
                            material::SamplerOverride{},
                            output,
                            indices[0],
                            failure)) {
                        return false;
                    }
                }
                indices[1] = 0xfu;
                bool active_1 = true;
                if (active_1) {
                    std::uint32_t word_1_0 = 0;
                    if (!file_word(packet, 85u, {}, 1u, word_1_0, failure)) {
                        return false;
                    }
                    active_1 = (word_1_0 & 0x2000u) == 0x2000u;
                }
                if (active_1) {
                    std::uint32_t word_1_1 = 0;
                    if (!file_word(packet, 85u, {}, 0u, word_1_1, failure)) {
                        return false;
                    }
                    active_1 = (word_1_1 & 0x100u) == 0x100u;
                }
                if (active_1) {
                    std::uint32_t image_1 = 0;
                    if (!packet.texture(72u, image_1, failure, {})) {
                        return false;
                    }
                    if (!bind_material_bank_image(slots_0,
                            images_0,
                            image_1,
                            material::TextureView::linear,
                            material::SamplerOverride{},
                            output,
                            indices[1],
                            failure)) {
                        return false;
                    }
                }
                indices[2] = 0xfu;
                bool active_2 = true;
                if (active_2) {
                    std::uint32_t image_2 = 0;
                    if (!packet.texture(81u, image_2, failure, {})) {
                        return false;
                    }
                    if (!bind_material_bank_image(slots_0,
                            images_0,
                            image_2,
                            material::TextureView::linear,
                            material::SamplerOverride{},
                            output,
                            indices[2],
                            failure)) {
                        return false;
                    }
                }
                indices[3] = 0xfu;
                bool active_3 = true;
                if (active_3) {
                    std::uint32_t word_3_0 = 0;
                    if (!file_word(packet, 85u, {}, 1u, word_3_0, failure)) {
                        return false;
                    }
                    active_3 = (word_3_0 & 0x2000u) == 0x2000u;
                }
                if (active_3) {
                    std::uint32_t word_3_1 = 0;
                    if (!file_word(packet, 85u, {}, 0u, word_3_1, failure)) {
                        return false;
                    }
                    active_3 = (word_3_1 & 0x7c000u) != 0u;
                }
                if (active_3) {
                    std::uint32_t image_3 = 0;
                    if (!packet.texture(78u, image_3, failure, {})) {
                        return false;
                    }
                    if (!bind_material_bank_image(slots_0,
                            images_0,
                            image_3,
                            material::TextureView::linear,
                            material::SamplerOverride{},
                            output,
                            indices[3],
                            failure)) {
                        return false;
                    }
                }
                indices[4] = 0xfu;
                bool active_4 = true;
                if (active_4) {
                    std::uint32_t word_4_0 = 0;
                    if (!file_word(packet, 85u, {}, 1u, word_4_0, failure)) {
                        return false;
                    }
                    active_4 = (word_4_0 & 0x2000u) == 0x2000u;
                }
                if (active_4) {
                    std::uint32_t word_4_1 = 0;
                    if (!file_word(packet, 85u, {}, 1u, word_4_1, failure)) {
                        return false;
                    }
                    active_4 = (word_4_1 & 0x100000u) == 0x100000u;
                }
                if (active_4) {
                    std::uint32_t image_4 = 0;
                    if (!packet.texture(84u, image_4, failure, {})) {
                        return false;
                    }
                    if (!bind_material_bank_image(slots_0,
                            images_0,
                            image_4,
                            material::TextureView::linear,
                            material::SamplerOverride{},
                            output,
                            indices[4],
                            failure)) {
                        return false;
                    }
                }
                return write_bank(output, "l0_native_roles", 0u, indices, 4u, failure);
            };
            if (!map_0_0()) {
                return false;
            }
            const auto map_0_1 = [&]() -> bool {
                std::array<std::uint32_t, 6> indices{};
                indices[0] = 0xfu;
                bool active_0 = true;
                if (active_0) {
                    std::uint32_t word_0_0 = 0;
                    if (!file_word(packet, 96u, {}, 1u, word_0_0, failure)) {
                        return false;
                    }
                    active_0 = (word_0_0 & 0x2000u) == 0x2000u;
                }
                if (active_0) {
                    std::uint32_t word_0_1 = 0;
                    if (!file_word(packet, 96u, {}, 0u, word_0_1, failure)) {
                        return false;
                    }
                    active_0 = (word_0_1 & 0x80u) == 0x80u;
                }
                if (active_0) {
                    std::uint32_t image_0 = 0;
                    if (!packet.texture(87u, image_0, failure, {})) {
                        return false;
                    }
                    if (!bind_material_bank_image(slots_0,
                            images_0,
                            image_0,
                            material::TextureView::linear,
                            material::SamplerOverride{},
                            output,
                            indices[0],
                            failure)) {
                        return false;
                    }
                }
                indices[1] = 0xfu;
                bool active_1 = true;
                if (active_1) {
                    std::uint32_t word_1_0 = 0;
                    if (!file_word(packet, 96u, {}, 1u, word_1_0, failure)) {
                        return false;
                    }
                    active_1 = (word_1_0 & 0x2000u) == 0x2000u;
                }
                if (active_1) {
                    std::uint32_t word_1_1 = 0;
                    if (!file_word(packet, 96u, {}, 0u, word_1_1, failure)) {
                        return false;
                    }
                    active_1 = (word_1_1 & 0x100u) == 0x100u;
                }
                if (active_1) {
                    std::uint32_t image_1 = 0;
                    if (!packet.texture(88u, image_1, failure, {})) {
                        return false;
                    }
                    if (!bind_material_bank_image(slots_0,
                            images_0,
                            image_1,
                            material::TextureView::linear,
                            material::SamplerOverride{},
                            output,
                            indices[1],
                            failure)) {
                        return false;
                    }
                }
                indices[2] = 0xfu;
                bool active_2 = true;
                if (active_2) {
                    std::uint32_t image_2 = 0;
                    if (!packet.texture(97u, image_2, failure, {})) {
                        return false;
                    }
                    if (!bind_material_bank_image(slots_0,
                            images_0,
                            image_2,
                            material::TextureView::linear,
                            material::SamplerOverride{},
                            output,
                            indices[2],
                            failure)) {
                        return false;
                    }
                }
                indices[3] = 0xfu;
                bool active_3 = true;
                if (active_3) {
                    std::uint32_t word_3_0 = 0;
                    if (!file_word(packet, 96u, {}, 1u, word_3_0, failure)) {
                        return false;
                    }
                    active_3 = (word_3_0 & 0x2000u) == 0x2000u;
                }
                if (active_3) {
                    std::uint32_t word_3_1 = 0;
                    if (!file_word(packet, 96u, {}, 0u, word_3_1, failure)) {
                        return false;
                    }
                    active_3 = (word_3_1 & 0x7c000u) != 0u;
                }
                if (active_3) {
                    std::uint32_t image_3 = 0;
                    if (!packet.texture(94u, image_3, failure, {})) {
                        return false;
                    }
                    if (!bind_material_bank_image(slots_0,
                            images_0,
                            image_3,
                            material::TextureView::linear,
                            material::SamplerOverride{},
                            output,
                            indices[3],
                            failure)) {
                        return false;
                    }
                }
                indices[4] = 0xfu;
                bool active_4 = true;
                if (active_4) {
                    std::uint32_t word_4_0 = 0;
                    if (!file_word(packet, 96u, {}, 1u, word_4_0, failure)) {
                        return false;
                    }
                    active_4 = (word_4_0 & 0x2000u) == 0x2000u;
                }
                if (active_4) {
                    std::uint32_t word_4_1 = 0;
                    if (!file_word(packet, 96u, {}, 0u, word_4_1, failure)) {
                        return false;
                    }
                    active_4 = (word_4_1 & 0x400u) == 0x400u;
                }
                if (active_4) {
                    std::uint32_t image_4 = 0;
                    if (!packet.texture(90u, image_4, failure, {})) {
                        return false;
                    }
                    if (!bind_material_bank_image(slots_0,
                            images_0,
                            image_4,
                            material::TextureView::linear,
                            material::SamplerOverride{},
                            output,
                            indices[4],
                            failure)) {
                        return false;
                    }
                }
                indices[5] = 0xfu;
                bool active_5 = true;
                if (active_5) {
                    std::uint32_t word_5_0 = 0;
                    if (!file_word(packet, 96u, {}, 1u, word_5_0, failure)) {
                        return false;
                    }
                    active_5 = (word_5_0 & 0x2000u) == 0x2000u;
                }
                if (active_5) {
                    std::uint32_t word_5_1 = 0;
                    if (!file_word(packet, 96u, {}, 1u, word_5_1, failure)) {
                        return false;
                    }
                    active_5 = (word_5_1 & 0x100000u) == 0x100000u;
                }
                if (active_5) {
                    std::uint32_t image_5 = 0;
                    if (!packet.texture(100u, image_5, failure, {})) {
                        return false;
                    }
                    if (!bind_material_bank_image(slots_0,
                            images_0,
                            image_5,
                            material::TextureView::linear,
                            material::SamplerOverride{},
                            output,
                            indices[5],
                            failure)) {
                        return false;
                    }
                }
                return write_bank(output, "l1_native_roles", 0u, indices, 4u, failure);
            };
            if (!map_0_1()) {
                return false;
            }
            const auto map_0_2 = [&]() -> bool {
                std::array<std::uint32_t, 1> indices{};
                indices[0] = 0xfu;
                bool active_0 = true;
                if (active_0) {
                    std::uint32_t word_0_0 = 0;
                    if (!file_word(packet, 8u, {}, 1u, word_0_0, failure)) {
                        return false;
                    }
                    active_0 = (word_0_0 & 0x4u) == 0x4u;
                }
                if (active_0) {
                    std::uint32_t image_0 = 0;
                    if (!packet.texture(5u, image_0, failure, {})) {
                        return false;
                    }
                    if (!bind_material_bank_image(slots_0,
                            images_0,
                            image_0,
                            material::TextureView::linear,
                            material::SamplerOverride{},
                            output,
                            indices[0],
                            failure)) {
                        return false;
                    }
                }
                return write_bank(output, "prefix_native_roles", 0u, indices, 4u, failure);
            };
            if (!map_0_2()) {
                return false;
            }
            return true;
        }
        bool banks_2(const material_evidence::MaterialSnapshot &raw,
            const MaterialPacket &packet,
            NativeMaterialBindings &output,
            MaterialError &failure) {
            const std::array<std::string, 15> slots_0 = {"bank0",
                "bank1",
                "bank2",
                "bank3",
                "bank4",
                "bank5",
                "bank6",
                "bank7",
                "bank8",
                "bank9",
                "bank10",
                "bank11",
                "bank12",
                "bank13",
                "bank14"};
            std::vector<std::uint32_t> images_0;
            const auto map_0_0 = [&]() -> bool {
                if (raw.gpu.layer_count <= 0u) {
                    return true;
                }
                std::array<std::uint32_t, 8> indices{};
                indices[0] = 0xfu;
                bool active_0 = true;
                if (active_0) {
                    std::uint32_t word_0_0 = 0;
                    if (!file_word(packet, 85u, {}, 1u, word_0_0, failure)) {
                        return false;
                    }
                    active_0 = (word_0_0 & 0x2000u) == 0x2000u;
                }
                if (active_0) {
                    std::uint32_t word_0_1 = 0;
                    if (!file_word(packet, 85u, {}, 0u, word_0_1, failure)) {
                        return false;
                    }
                    active_0 = (word_0_1 & 0x80u) == 0x80u;
                }
                if (active_0) {
                    std::uint32_t image_0 = 0;
                    if (!packet.texture(71u, image_0, failure, {})) {
                        return false;
                    }
                    if (!bind_material_bank_image(slots_0,
                            images_0,
                            image_0,
                            material::TextureView::native,
                            material::SamplerOverride{},
                            output,
                            indices[0],
                            failure)) {
                        return false;
                    }
                }
                indices[1] = 0xfu;
                bool active_1 = true;
                if (active_1) {
                    std::uint32_t word_1_0 = 0;
                    if (!file_word(packet, 85u, {}, 1u, word_1_0, failure)) {
                        return false;
                    }
                    active_1 = (word_1_0 & 0x2000u) == 0x2000u;
                }
                if (active_1) {
                    std::uint32_t word_1_1 = 0;
                    if (!file_word(packet, 85u, {}, 0u, word_1_1, failure)) {
                        return false;
                    }
                    active_1 = (word_1_1 & 0x100u) == 0x100u;
                }
                if (active_1) {
                    std::uint32_t image_1 = 0;
                    if (!packet.texture(72u, image_1, failure, {})) {
                        return false;
                    }
                    if (!bind_material_bank_image(slots_0,
                            images_0,
                            image_1,
                            material::TextureView::native,
                            material::SamplerOverride{},
                            output,
                            indices[1],
                            failure)) {
                        return false;
                    }
                }
                indices[2] = 0xfu;
                bool active_2 = true;
                if (active_2) {
                    std::uint32_t word_2_0 = 0;
                    if (!file_word(packet, 85u, {}, 1u, word_2_0, failure)) {
                        return false;
                    }
                    active_2 = (word_2_0 & 0x2000u) == 0x2000u;
                }
                if (active_2) {
                    std::uint32_t word_2_1 = 0;
                    if (!file_word(packet, 85u, {}, 0u, word_2_1, failure)) {
                        return false;
                    }
                    active_2 = (word_2_1 & 0x200u) == 0x200u;
                }
                if (active_2) {
                    std::uint32_t image_2 = 0;
                    if (!packet.texture(73u, image_2, failure, {})) {
                        return false;
                    }
                    if (!bind_material_bank_image(slots_0,
                            images_0,
                            image_2,
                            material::TextureView::native,
                            material::SamplerOverride{},
                            output,
                            indices[2],
                            failure)) {
                        return false;
                    }
                }
                indices[3] = 0xfu;
                bool active_3 = true;
                if (active_3) {
                    std::uint32_t word_3_0 = 0;
                    if (!file_word(packet, 85u, {}, 1u, word_3_0, failure)) {
                        return false;
                    }
                    active_3 = (word_3_0 & 0x2000u) == 0x2000u;
                }
                if (active_3) {
                    std::uint32_t word_3_1 = 0;
                    if (!file_word(packet, 85u, {}, 0u, word_3_1, failure)) {
                        return false;
                    }
                    active_3 = (word_3_1 & 0xc00u) == 0xc00u;
                }
                if (active_3) {
                    std::uint32_t image_3 = 0;
                    if (!packet.texture(74u, image_3, failure, {})) {
                        return false;
                    }
                    if (!bind_material_bank_image(slots_0,
                            images_0,
                            image_3,
                            material::TextureView::native,
                            material::SamplerOverride{},
                            output,
                            indices[3],
                            failure)) {
                        return false;
                    }
                }
                indices[4] = 0xfu;
                bool active_4 = true;
                if (active_4) {
                    std::uint32_t word_4_0 = 0;
                    if (!file_word(packet, 85u, {}, 1u, word_4_0, failure)) {
                        return false;
                    }
                    active_4 = (word_4_0 & 0x2000u) == 0x2000u;
                }
                if (active_4) {
                    std::uint32_t word_4_1 = 0;
                    if (!file_word(packet, 85u, {}, 0u, word_4_1, failure)) {
                        return false;
                    }
                    active_4 = (word_4_1 & 0x800u) == 0x800u;
                }
                if (active_4) {
                    std::uint32_t image_4 = 0;
                    if (!packet.texture(75u, image_4, failure, {})) {
                        return false;
                    }
                    if (!bind_material_bank_image(slots_0,
                            images_0,
                            image_4,
                            material::TextureView::native,
                            material::SamplerOverride{},
                            output,
                            indices[4],
                            failure)) {
                        return false;
                    }
                }
                indices[5] = 0xfu;
                bool active_5 = true;
                if (active_5) {
                    std::uint32_t word_5_0 = 0;
                    if (!file_word(packet, 85u, {}, 1u, word_5_0, failure)) {
                        return false;
                    }
                    active_5 = (word_5_0 & 0x2000u) == 0x2000u;
                }
                if (active_5) {
                    std::uint32_t word_5_1 = 0;
                    if (!file_word(packet, 85u, {}, 0u, word_5_1, failure)) {
                        return false;
                    }
                    active_5 = (word_5_1 & 0x1000u) == 0x1000u;
                }
                if (active_5) {
                    std::uint32_t image_5 = 0;
                    if (!packet.texture(76u, image_5, failure, {})) {
                        return false;
                    }
                    if (!bind_material_bank_image(slots_0,
                            images_0,
                            image_5,
                            material::TextureView::native,
                            material::SamplerOverride{},
                            output,
                            indices[5],
                            failure)) {
                        return false;
                    }
                }
                indices[6] = 0xfu;
                bool active_6 = true;
                if (active_6) {
                    std::uint32_t word_6_0 = 0;
                    if (!file_word(packet, 85u, {}, 1u, word_6_0, failure)) {
                        return false;
                    }
                    active_6 = (word_6_0 & 0x2000u) == 0x2000u;
                }
                if (active_6) {
                    std::uint32_t word_6_1 = 0;
                    if (!file_word(packet, 85u, {}, 0u, word_6_1, failure)) {
                        return false;
                    }
                    active_6 = (word_6_1 & 0x2000u) == 0x2000u;
                }
                if (active_6) {
                    std::uint32_t image_6 = 0;
                    if (!packet.texture(77u, image_6, failure, {})) {
                        return false;
                    }
                    if (!bind_material_bank_image(slots_0,
                            images_0,
                            image_6,
                            material::TextureView::native,
                            material::SamplerOverride{},
                            output,
                            indices[6],
                            failure)) {
                        return false;
                    }
                }
                indices[7] = 0xfu;
                bool active_7 = true;
                if (active_7) {
                    std::uint32_t word_7_0 = 0;
                    if (!file_word(packet, 85u, {}, 1u, word_7_0, failure)) {
                        return false;
                    }
                    active_7 = (word_7_0 & 0x2000u) == 0x2000u;
                }
                if (active_7) {
                    std::uint32_t word_7_1 = 0;
                    if (!file_word(packet, 85u, {}, 0u, word_7_1, failure)) {
                        return false;
                    }
                    active_7 = (word_7_1 & 0x74000u) != 0u;
                }
                if (active_7) {
                    std::uint32_t image_7 = 0;
                    if (!packet.texture(78u, image_7, failure, {})) {
                        return false;
                    }
                    if (!bind_material_bank_image(slots_0,
                            images_0,
                            image_7,
                            material::TextureView::native,
                            material::SamplerOverride{},
                            output,
                            indices[7],
                            failure)) {
                        return false;
                    }
                }
                return write_bank(output, "l0_native_roles", 0u, indices, 4u, failure);
            };
            if (!map_0_0()) {
                return false;
            }
            const auto map_0_1 = [&]() -> bool {
                if (raw.gpu.layer_count <= 0u) {
                    return true;
                }
                std::array<std::uint32_t, 1> indices{};
                indices[0] = 0xfu;
                bool active_0 = true;
                if (active_0) {
                    std::uint32_t image_0 = 0;
                    if (!packet.texture(81u, image_0, failure, {})) {
                        return false;
                    }
                    if (!bind_material_bank_image(slots_0,
                            images_0,
                            image_0,
                            material::TextureView::native,
                            material::SamplerOverride{},
                            output,
                            indices[0],
                            failure)) {
                        return false;
                    }
                }
                return write_bank(output, "l0_native_roles", 1u, indices, 4u, failure);
            };
            if (!map_0_1()) {
                return false;
            }
            const auto map_0_2 = [&]() -> bool {
                if (raw.gpu.layer_count <= 1u) {
                    return true;
                }
                std::array<std::uint32_t, 8> indices{};
                indices[0] = 0xfu;
                bool active_0 = true;
                if (active_0) {
                    std::uint32_t word_0_0 = 0;
                    if (!file_word(packet, 96u, {}, 1u, word_0_0, failure)) {
                        return false;
                    }
                    active_0 = (word_0_0 & 0x2000u) == 0x2000u;
                }
                if (active_0) {
                    std::uint32_t word_0_1 = 0;
                    if (!file_word(packet, 96u, {}, 0u, word_0_1, failure)) {
                        return false;
                    }
                    active_0 = (word_0_1 & 0x80u) == 0x80u;
                }
                if (active_0) {
                    std::uint32_t image_0 = 0;
                    if (!packet.texture(87u, image_0, failure, {})) {
                        return false;
                    }
                    if (!bind_material_bank_image(slots_0,
                            images_0,
                            image_0,
                            material::TextureView::native,
                            material::SamplerOverride{},
                            output,
                            indices[0],
                            failure)) {
                        return false;
                    }
                }
                indices[1] = 0xfu;
                bool active_1 = true;
                if (active_1) {
                    std::uint32_t word_1_0 = 0;
                    if (!file_word(packet, 96u, {}, 1u, word_1_0, failure)) {
                        return false;
                    }
                    active_1 = (word_1_0 & 0x2000u) == 0x2000u;
                }
                if (active_1) {
                    std::uint32_t word_1_1 = 0;
                    if (!file_word(packet, 96u, {}, 0u, word_1_1, failure)) {
                        return false;
                    }
                    active_1 = (word_1_1 & 0x100u) == 0x100u;
                }
                if (active_1) {
                    std::uint32_t image_1 = 0;
                    if (!packet.texture(88u, image_1, failure, {})) {
                        return false;
                    }
                    if (!bind_material_bank_image(slots_0,
                            images_0,
                            image_1,
                            material::TextureView::native,
                            material::SamplerOverride{},
                            output,
                            indices[1],
                            failure)) {
                        return false;
                    }
                }
                indices[2] = 0xfu;
                bool active_2 = true;
                if (active_2) {
                    std::uint32_t word_2_0 = 0;
                    if (!file_word(packet, 96u, {}, 1u, word_2_0, failure)) {
                        return false;
                    }
                    active_2 = (word_2_0 & 0x2000u) == 0x2000u;
                }
                if (active_2) {
                    std::uint32_t word_2_1 = 0;
                    if (!file_word(packet, 96u, {}, 0u, word_2_1, failure)) {
                        return false;
                    }
                    active_2 = (word_2_1 & 0x200u) == 0x200u;
                }
                if (active_2) {
                    std::uint32_t image_2 = 0;
                    if (!packet.texture(89u, image_2, failure, {})) {
                        return false;
                    }
                    if (!bind_material_bank_image(slots_0,
                            images_0,
                            image_2,
                            material::TextureView::native,
                            material::SamplerOverride{},
                            output,
                            indices[2],
                            failure)) {
                        return false;
                    }
                }
                indices[3] = 0xfu;
                bool active_3 = true;
                if (active_3) {
                    std::uint32_t word_3_0 = 0;
                    if (!file_word(packet, 96u, {}, 1u, word_3_0, failure)) {
                        return false;
                    }
                    active_3 = (word_3_0 & 0x2000u) == 0x2000u;
                }
                if (active_3) {
                    std::uint32_t word_3_1 = 0;
                    if (!file_word(packet, 96u, {}, 0u, word_3_1, failure)) {
                        return false;
                    }
                    active_3 = (word_3_1 & 0x400u) == 0x400u;
                }
                if (active_3) {
                    std::uint32_t image_3 = 0;
                    if (!packet.texture(90u, image_3, failure, {})) {
                        return false;
                    }
                    if (!bind_material_bank_image(slots_0,
                            images_0,
                            image_3,
                            material::TextureView::native,
                            material::SamplerOverride{},
                            output,
                            indices[3],
                            failure)) {
                        return false;
                    }
                }
                indices[4] = 0xfu;
                bool active_4 = true;
                if (active_4) {
                    std::uint32_t word_4_0 = 0;
                    if (!file_word(packet, 96u, {}, 1u, word_4_0, failure)) {
                        return false;
                    }
                    active_4 = (word_4_0 & 0x2000u) == 0x2000u;
                }
                if (active_4) {
                    std::uint32_t word_4_1 = 0;
                    if (!file_word(packet, 96u, {}, 0u, word_4_1, failure)) {
                        return false;
                    }
                    active_4 = (word_4_1 & 0x800u) == 0x800u;
                }
                if (active_4) {
                    std::uint32_t image_4 = 0;
                    if (!packet.texture(91u, image_4, failure, {})) {
                        return false;
                    }
                    if (!bind_material_bank_image(slots_0,
                            images_0,
                            image_4,
                            material::TextureView::native,
                            material::SamplerOverride{},
                            output,
                            indices[4],
                            failure)) {
                        return false;
                    }
                }
                indices[5] = 0xfu;
                bool active_5 = true;
                if (active_5) {
                    std::uint32_t word_5_0 = 0;
                    if (!file_word(packet, 96u, {}, 1u, word_5_0, failure)) {
                        return false;
                    }
                    active_5 = (word_5_0 & 0x2000u) == 0x2000u;
                }
                if (active_5) {
                    std::uint32_t word_5_1 = 0;
                    if (!file_word(packet, 96u, {}, 0u, word_5_1, failure)) {
                        return false;
                    }
                    active_5 = (word_5_1 & 0x1000u) == 0x1000u;
                }
                if (active_5) {
                    std::uint32_t image_5 = 0;
                    if (!packet.texture(92u, image_5, failure, {})) {
                        return false;
                    }
                    if (!bind_material_bank_image(slots_0,
                            images_0,
                            image_5,
                            material::TextureView::native,
                            material::SamplerOverride{},
                            output,
                            indices[5],
                            failure)) {
                        return false;
                    }
                }
                indices[6] = 0xfu;
                bool active_6 = true;
                if (active_6) {
                    std::uint32_t word_6_0 = 0;
                    if (!file_word(packet, 96u, {}, 1u, word_6_0, failure)) {
                        return false;
                    }
                    active_6 = (word_6_0 & 0x2000u) == 0x2000u;
                }
                if (active_6) {
                    std::uint32_t word_6_1 = 0;
                    if (!file_word(packet, 96u, {}, 0u, word_6_1, failure)) {
                        return false;
                    }
                    active_6 = (word_6_1 & 0x2000u) == 0x2000u;
                }
                if (active_6) {
                    std::uint32_t image_6 = 0;
                    if (!packet.texture(93u, image_6, failure, {})) {
                        return false;
                    }
                    if (!bind_material_bank_image(slots_0,
                            images_0,
                            image_6,
                            material::TextureView::native,
                            material::SamplerOverride{},
                            output,
                            indices[6],
                            failure)) {
                        return false;
                    }
                }
                indices[7] = 0xfu;
                bool active_7 = true;
                if (active_7) {
                    std::uint32_t word_7_0 = 0;
                    if (!file_word(packet, 96u, {}, 1u, word_7_0, failure)) {
                        return false;
                    }
                    active_7 = (word_7_0 & 0x2000u) == 0x2000u;
                }
                if (active_7) {
                    std::uint32_t word_7_1 = 0;
                    if (!file_word(packet, 96u, {}, 0u, word_7_1, failure)) {
                        return false;
                    }
                    active_7 = (word_7_1 & 0x74000u) != 0u;
                }
                if (active_7) {
                    std::uint32_t image_7 = 0;
                    if (!packet.texture(94u, image_7, failure, {})) {
                        return false;
                    }
                    if (!bind_material_bank_image(slots_0,
                            images_0,
                            image_7,
                            material::TextureView::native,
                            material::SamplerOverride{},
                            output,
                            indices[7],
                            failure)) {
                        return false;
                    }
                }
                return write_bank(output, "l1_native_roles", 0u, indices, 4u, failure);
            };
            if (!map_0_2()) {
                return false;
            }
            const auto map_0_3 = [&]() -> bool {
                if (raw.gpu.layer_count <= 1u) {
                    return true;
                }
                std::array<std::uint32_t, 1> indices{};
                indices[0] = 0xfu;
                bool active_0 = true;
                if (active_0) {
                    std::uint32_t image_0 = 0;
                    if (!packet.texture(97u, image_0, failure, {})) {
                        return false;
                    }
                    if (!bind_material_bank_image(slots_0,
                            images_0,
                            image_0,
                            material::TextureView::native,
                            material::SamplerOverride{},
                            output,
                            indices[0],
                            failure)) {
                        return false;
                    }
                }
                return write_bank(output, "l1_native_roles", 1u, indices, 4u, failure);
            };
            if (!map_0_3()) {
                return false;
            }
            const auto map_0_4 = [&]() -> bool {
                if (raw.gpu.layer_count <= 2u) {
                    return true;
                }
                std::array<std::uint32_t, 8> indices{};
                indices[0] = 0xfu;
                bool active_0 = true;
                if (active_0) {
                    std::uint32_t word_0_0 = 0;
                    if (!file_word(packet, 107u, {}, 1u, word_0_0, failure)) {
                        return false;
                    }
                    active_0 = (word_0_0 & 0x2000u) == 0x2000u;
                }
                if (active_0) {
                    std::uint32_t word_0_1 = 0;
                    if (!file_word(packet, 107u, {}, 0u, word_0_1, failure)) {
                        return false;
                    }
                    active_0 = (word_0_1 & 0x80u) == 0x80u;
                }
                if (active_0) {
                    std::uint32_t image_0 = 0;
                    if (!packet.texture(103u, image_0, failure, {})) {
                        return false;
                    }
                    if (!bind_material_bank_image(slots_0,
                            images_0,
                            image_0,
                            material::TextureView::native,
                            material::SamplerOverride{},
                            output,
                            indices[0],
                            failure)) {
                        return false;
                    }
                }
                indices[1] = 0xfu;
                bool active_1 = true;
                if (active_1) {
                    std::uint32_t word_1_0 = 0;
                    if (!file_word(packet, 107u, {}, 1u, word_1_0, failure)) {
                        return false;
                    }
                    active_1 = (word_1_0 & 0x2000u) == 0x2000u;
                }
                if (active_1) {
                    std::uint32_t word_1_1 = 0;
                    if (!file_word(packet, 107u, {}, 0u, word_1_1, failure)) {
                        return false;
                    }
                    active_1 = (word_1_1 & 0x100u) == 0x100u;
                }
                if (active_1) {
                    std::uint32_t image_1 = 0;
                    if (!packet.texture(104u, image_1, failure, {})) {
                        return false;
                    }
                    if (!bind_material_bank_image(slots_0,
                            images_0,
                            image_1,
                            material::TextureView::native,
                            material::SamplerOverride{},
                            output,
                            indices[1],
                            failure)) {
                        return false;
                    }
                }
                indices[2] = 0xfu;
                bool active_2 = true;
                if (active_2) {
                    std::uint32_t word_2_0 = 0;
                    if (!file_word(packet, 107u, {}, 1u, word_2_0, failure)) {
                        return false;
                    }
                    active_2 = (word_2_0 & 0x2000u) == 0x2000u;
                }
                if (active_2) {
                    std::uint32_t word_2_1 = 0;
                    if (!file_word(packet, 107u, {}, 0u, word_2_1, failure)) {
                        return false;
                    }
                    active_2 = (word_2_1 & 0x200u) == 0x200u;
                }
                if (active_2) {
                    std::uint32_t image_2 = 0;
                    if (!packet.texture(105u, image_2, failure, {})) {
                        return false;
                    }
                    if (!bind_material_bank_image(slots_0,
                            images_0,
                            image_2,
                            material::TextureView::native,
                            material::SamplerOverride{},
                            output,
                            indices[2],
                            failure)) {
                        return false;
                    }
                }
                indices[3] = 0xfu;
                bool active_3 = true;
                if (active_3) {
                    std::uint32_t word_3_0 = 0;
                    if (!file_word(packet, 107u, {}, 1u, word_3_0, failure)) {
                        return false;
                    }
                    active_3 = (word_3_0 & 0x2000u) == 0x2000u;
                }
                if (active_3) {
                    std::uint32_t word_3_1 = 0;
                    if (!file_word(packet, 107u, {}, 0u, word_3_1, failure)) {
                        return false;
                    }
                    active_3 = (word_3_1 & 0x400u) == 0x400u;
                }
                if (active_3) {
                    std::uint32_t image_3 = 0;
                    if (!packet.texture(106u, image_3, failure, {})) {
                        return false;
                    }
                    if (!bind_material_bank_image(slots_0,
                            images_0,
                            image_3,
                            material::TextureView::native,
                            material::SamplerOverride{},
                            output,
                            indices[3],
                            failure)) {
                        return false;
                    }
                }
                indices[4] = 0xfu;
                bool active_4 = true;
                if (active_4) {
                    std::uint32_t word_4_0 = 0;
                    if (!file_word(packet, 107u, {}, 1u, word_4_0, failure)) {
                        return false;
                    }
                    active_4 = (word_4_0 & 0x2000u) == 0x2000u;
                }
                if (active_4) {
                    std::uint32_t word_4_1 = 0;
                    if (!file_word(packet, 107u, {}, 0u, word_4_1, failure)) {
                        return false;
                    }
                    active_4 = (word_4_1 & 0x800u) == 0x800u;
                }
                if (active_4) {
                    std::uint32_t image_4 = 0;
                    if (!packet.texture(107u, image_4, failure, {})) {
                        return false;
                    }
                    if (!bind_material_bank_image(slots_0,
                            images_0,
                            image_4,
                            material::TextureView::native,
                            material::SamplerOverride{},
                            output,
                            indices[4],
                            failure)) {
                        return false;
                    }
                }
                indices[5] = 0xfu;
                bool active_5 = true;
                if (active_5) {
                    std::uint32_t word_5_0 = 0;
                    if (!file_word(packet, 107u, {}, 1u, word_5_0, failure)) {
                        return false;
                    }
                    active_5 = (word_5_0 & 0x2000u) == 0x2000u;
                }
                if (active_5) {
                    std::uint32_t word_5_1 = 0;
                    if (!file_word(packet, 107u, {}, 0u, word_5_1, failure)) {
                        return false;
                    }
                    active_5 = (word_5_1 & 0x1000u) == 0x1000u;
                }
                if (active_5) {
                    std::uint32_t image_5 = 0;
                    if (!packet.texture(108u, image_5, failure, {})) {
                        return false;
                    }
                    if (!bind_material_bank_image(slots_0,
                            images_0,
                            image_5,
                            material::TextureView::native,
                            material::SamplerOverride{},
                            output,
                            indices[5],
                            failure)) {
                        return false;
                    }
                }
                indices[6] = 0xfu;
                bool active_6 = true;
                if (active_6) {
                    std::uint32_t word_6_0 = 0;
                    if (!file_word(packet, 107u, {}, 1u, word_6_0, failure)) {
                        return false;
                    }
                    active_6 = (word_6_0 & 0x2000u) == 0x2000u;
                }
                if (active_6) {
                    std::uint32_t word_6_1 = 0;
                    if (!file_word(packet, 107u, {}, 0u, word_6_1, failure)) {
                        return false;
                    }
                    active_6 = (word_6_1 & 0x2000u) == 0x2000u;
                }
                if (active_6) {
                    std::uint32_t image_6 = 0;
                    if (!packet.texture(109u, image_6, failure, {})) {
                        return false;
                    }
                    if (!bind_material_bank_image(slots_0,
                            images_0,
                            image_6,
                            material::TextureView::native,
                            material::SamplerOverride{},
                            output,
                            indices[6],
                            failure)) {
                        return false;
                    }
                }
                indices[7] = 0xfu;
                bool active_7 = true;
                if (active_7) {
                    std::uint32_t word_7_0 = 0;
                    if (!file_word(packet, 107u, {}, 1u, word_7_0, failure)) {
                        return false;
                    }
                    active_7 = (word_7_0 & 0x2000u) == 0x2000u;
                }
                if (active_7) {
                    std::uint32_t word_7_1 = 0;
                    if (!file_word(packet, 107u, {}, 0u, word_7_1, failure)) {
                        return false;
                    }
                    active_7 = (word_7_1 & 0x74000u) != 0u;
                }
                if (active_7) {
                    std::uint32_t image_7 = 0;
                    if (!packet.texture(110u, image_7, failure, {})) {
                        return false;
                    }
                    if (!bind_material_bank_image(slots_0,
                            images_0,
                            image_7,
                            material::TextureView::native,
                            material::SamplerOverride{},
                            output,
                            indices[7],
                            failure)) {
                        return false;
                    }
                }
                return write_bank(output, "l2_native_roles", 0u, indices, 4u, failure);
            };
            if (!map_0_4()) {
                return false;
            }
            const auto map_0_5 = [&]() -> bool {
                if (raw.gpu.layer_count <= 2u) {
                    return true;
                }
                std::array<std::uint32_t, 1> indices{};
                indices[0] = 0xfu;
                bool active_0 = true;
                if (active_0) {
                    std::uint32_t image_0 = 0;
                    if (!packet.texture(113u, image_0, failure, {})) {
                        return false;
                    }
                    if (!bind_material_bank_image(slots_0,
                            images_0,
                            image_0,
                            material::TextureView::native,
                            material::SamplerOverride{},
                            output,
                            indices[0],
                            failure)) {
                        return false;
                    }
                }
                return write_bank(output, "l2_native_roles", 1u, indices, 4u, failure);
            };
            if (!map_0_5()) {
                return false;
            }
            const auto map_0_6 = [&]() -> bool {
                if (raw.gpu.layer_count <= 3u) {
                    return true;
                }
                std::array<std::uint32_t, 8> indices{};
                indices[0] = 0xfu;
                bool active_0 = true;
                if (active_0) {
                    std::uint32_t word_0_0 = 0;
                    if (!file_word(packet, 118u, {}, 1u, word_0_0, failure)) {
                        return false;
                    }
                    active_0 = (word_0_0 & 0x2000u) == 0x2000u;
                }
                if (active_0) {
                    std::uint32_t word_0_1 = 0;
                    if (!file_word(packet, 118u, {}, 0u, word_0_1, failure)) {
                        return false;
                    }
                    active_0 = (word_0_1 & 0x80u) == 0x80u;
                }
                if (active_0) {
                    std::uint32_t image_0 = 0;
                    if (!packet.texture(119u, image_0, failure, {})) {
                        return false;
                    }
                    if (!bind_material_bank_image(slots_0,
                            images_0,
                            image_0,
                            material::TextureView::native,
                            material::SamplerOverride{},
                            output,
                            indices[0],
                            failure)) {
                        return false;
                    }
                }
                indices[1] = 0xfu;
                bool active_1 = true;
                if (active_1) {
                    std::uint32_t word_1_0 = 0;
                    if (!file_word(packet, 118u, {}, 1u, word_1_0, failure)) {
                        return false;
                    }
                    active_1 = (word_1_0 & 0x2000u) == 0x2000u;
                }
                if (active_1) {
                    std::uint32_t word_1_1 = 0;
                    if (!file_word(packet, 118u, {}, 0u, word_1_1, failure)) {
                        return false;
                    }
                    active_1 = (word_1_1 & 0x100u) == 0x100u;
                }
                if (active_1) {
                    std::uint32_t image_1 = 0;
                    if (!packet.texture(120u, image_1, failure, {})) {
                        return false;
                    }
                    if (!bind_material_bank_image(slots_0,
                            images_0,
                            image_1,
                            material::TextureView::native,
                            material::SamplerOverride{},
                            output,
                            indices[1],
                            failure)) {
                        return false;
                    }
                }
                indices[2] = 0xfu;
                bool active_2 = true;
                if (active_2) {
                    std::uint32_t word_2_0 = 0;
                    if (!file_word(packet, 118u, {}, 1u, word_2_0, failure)) {
                        return false;
                    }
                    active_2 = (word_2_0 & 0x2000u) == 0x2000u;
                }
                if (active_2) {
                    std::uint32_t word_2_1 = 0;
                    if (!file_word(packet, 118u, {}, 0u, word_2_1, failure)) {
                        return false;
                    }
                    active_2 = (word_2_1 & 0x200u) == 0x200u;
                }
                if (active_2) {
                    std::uint32_t image_2 = 0;
                    if (!packet.texture(121u, image_2, failure, {})) {
                        return false;
                    }
                    if (!bind_material_bank_image(slots_0,
                            images_0,
                            image_2,
                            material::TextureView::native,
                            material::SamplerOverride{},
                            output,
                            indices[2],
                            failure)) {
                        return false;
                    }
                }
                indices[3] = 0xfu;
                bool active_3 = true;
                if (active_3) {
                    std::uint32_t word_3_0 = 0;
                    if (!file_word(packet, 118u, {}, 1u, word_3_0, failure)) {
                        return false;
                    }
                    active_3 = (word_3_0 & 0x2000u) == 0x2000u;
                }
                if (active_3) {
                    std::uint32_t word_3_1 = 0;
                    if (!file_word(packet, 118u, {}, 0u, word_3_1, failure)) {
                        return false;
                    }
                    active_3 = (word_3_1 & 0x400u) == 0x400u;
                }
                if (active_3) {
                    std::uint32_t image_3 = 0;
                    if (!packet.texture(122u, image_3, failure, {})) {
                        return false;
                    }
                    if (!bind_material_bank_image(slots_0,
                            images_0,
                            image_3,
                            material::TextureView::native,
                            material::SamplerOverride{},
                            output,
                            indices[3],
                            failure)) {
                        return false;
                    }
                }
                indices[4] = 0xfu;
                bool active_4 = true;
                if (active_4) {
                    std::uint32_t word_4_0 = 0;
                    if (!file_word(packet, 118u, {}, 1u, word_4_0, failure)) {
                        return false;
                    }
                    active_4 = (word_4_0 & 0x2000u) == 0x2000u;
                }
                if (active_4) {
                    std::uint32_t word_4_1 = 0;
                    if (!file_word(packet, 118u, {}, 0u, word_4_1, failure)) {
                        return false;
                    }
                    active_4 = (word_4_1 & 0x800u) == 0x800u;
                }
                if (active_4) {
                    std::uint32_t image_4 = 0;
                    if (!packet.texture(123u, image_4, failure, {})) {
                        return false;
                    }
                    if (!bind_material_bank_image(slots_0,
                            images_0,
                            image_4,
                            material::TextureView::native,
                            material::SamplerOverride{},
                            output,
                            indices[4],
                            failure)) {
                        return false;
                    }
                }
                indices[5] = 0xfu;
                bool active_5 = true;
                if (active_5) {
                    std::uint32_t word_5_0 = 0;
                    if (!file_word(packet, 118u, {}, 1u, word_5_0, failure)) {
                        return false;
                    }
                    active_5 = (word_5_0 & 0x2000u) == 0x2000u;
                }
                if (active_5) {
                    std::uint32_t word_5_1 = 0;
                    if (!file_word(packet, 118u, {}, 0u, word_5_1, failure)) {
                        return false;
                    }
                    active_5 = (word_5_1 & 0x1000u) == 0x1000u;
                }
                if (active_5) {
                    std::uint32_t image_5 = 0;
                    if (!packet.texture(124u, image_5, failure, {})) {
                        return false;
                    }
                    if (!bind_material_bank_image(slots_0,
                            images_0,
                            image_5,
                            material::TextureView::native,
                            material::SamplerOverride{},
                            output,
                            indices[5],
                            failure)) {
                        return false;
                    }
                }
                indices[6] = 0xfu;
                bool active_6 = true;
                if (active_6) {
                    std::uint32_t word_6_0 = 0;
                    if (!file_word(packet, 118u, {}, 1u, word_6_0, failure)) {
                        return false;
                    }
                    active_6 = (word_6_0 & 0x2000u) == 0x2000u;
                }
                if (active_6) {
                    std::uint32_t word_6_1 = 0;
                    if (!file_word(packet, 118u, {}, 0u, word_6_1, failure)) {
                        return false;
                    }
                    active_6 = (word_6_1 & 0x2000u) == 0x2000u;
                }
                if (active_6) {
                    std::uint32_t image_6 = 0;
                    if (!packet.texture(125u, image_6, failure, {})) {
                        return false;
                    }
                    if (!bind_material_bank_image(slots_0,
                            images_0,
                            image_6,
                            material::TextureView::native,
                            material::SamplerOverride{},
                            output,
                            indices[6],
                            failure)) {
                        return false;
                    }
                }
                indices[7] = 0xfu;
                bool active_7 = true;
                if (active_7) {
                    std::uint32_t word_7_0 = 0;
                    if (!file_word(packet, 118u, {}, 1u, word_7_0, failure)) {
                        return false;
                    }
                    active_7 = (word_7_0 & 0x2000u) == 0x2000u;
                }
                if (active_7) {
                    std::uint32_t word_7_1 = 0;
                    if (!file_word(packet, 118u, {}, 0u, word_7_1, failure)) {
                        return false;
                    }
                    active_7 = (word_7_1 & 0x74000u) != 0u;
                }
                if (active_7) {
                    std::uint32_t image_7 = 0;
                    if (!packet.texture(126u, image_7, failure, {})) {
                        return false;
                    }
                    if (!bind_material_bank_image(slots_0,
                            images_0,
                            image_7,
                            material::TextureView::native,
                            material::SamplerOverride{},
                            output,
                            indices[7],
                            failure)) {
                        return false;
                    }
                }
                return write_bank(output, "l3_native_roles", 0u, indices, 4u, failure);
            };
            if (!map_0_6()) {
                return false;
            }
            const auto map_0_7 = [&]() -> bool {
                if (raw.gpu.layer_count <= 3u) {
                    return true;
                }
                std::array<std::uint32_t, 1> indices{};
                indices[0] = 0xfu;
                bool active_0 = true;
                if (active_0) {
                    std::uint32_t image_0 = 0;
                    if (!packet.texture(129u, image_0, failure, {})) {
                        return false;
                    }
                    if (!bind_material_bank_image(slots_0,
                            images_0,
                            image_0,
                            material::TextureView::native,
                            material::SamplerOverride{},
                            output,
                            indices[0],
                            failure)) {
                        return false;
                    }
                }
                return write_bank(output, "l3_native_roles", 1u, indices, 4u, failure);
            };
            if (!map_0_7()) {
                return false;
            }
            const auto map_0_8 = [&]() -> bool {
                std::array<std::uint32_t, 1> indices{};
                indices[0] = 0xfu;
                bool active_0 = true;
                if (active_0) {
                    std::uint32_t word_0_0 = 0;
                    if (!file_word(packet, 8u, {}, 1u, word_0_0, failure)) {
                        return false;
                    }
                    active_0 = (word_0_0 & 0x6u) == 0x6u;
                }
                if (active_0) {
                    std::uint32_t image_0 = 0;
                    if (!packet.texture(5u, image_0, failure, {})) {
                        return false;
                    }
                    if (!bind_material_bank_image(slots_0,
                            images_0,
                            image_0,
                            material::TextureView::native,
                            material::SamplerOverride{},
                            output,
                            indices[0],
                            failure)) {
                        return false;
                    }
                }
                return write_bank(output, "prefix_native_roles", 0u, indices, 4u, failure);
            };
            if (!map_0_8()) {
                return false;
            }
            return true;
        }
        bool banks_3(const material_evidence::MaterialSnapshot &raw,
            const MaterialPacket &packet,
            NativeMaterialBindings &output,
            MaterialError &failure) {
            const std::array<std::string, 15> slots_0 = {"bank0",
                "bank1",
                "bank2",
                "bank3",
                "bank4",
                "bank5",
                "bank6",
                "bank7",
                "bank8",
                "bank9",
                "bank10",
                "bank11",
                "bank12",
                "bank13",
                "bank14"};
            std::vector<std::uint32_t> images_0;
            const auto map_0_0 = [&]() -> bool {
                if (raw.gpu.layer_count <= 0u) {
                    return true;
                }
                std::array<std::uint32_t, 8> indices{};
                indices[0] = 0xfu;
                bool active_0 = true;
                if (active_0) {
                    std::uint32_t word_0_0 = 0;
                    if (!file_word(packet, 85u, {}, 1u, word_0_0, failure)) {
                        return false;
                    }
                    active_0 = (word_0_0 & 0x2000u) == 0x2000u;
                }
                if (active_0) {
                    std::uint32_t word_0_1 = 0;
                    if (!file_word(packet, 85u, {}, 0u, word_0_1, failure)) {
                        return false;
                    }
                    active_0 = (word_0_1 & 0x80u) == 0x80u;
                }
                if (active_0) {
                    std::uint32_t image_0 = 0;
                    if (!packet.texture(71u, image_0, failure, {})) {
                        return false;
                    }
                    if (!bind_material_bank_image(slots_0,
                            images_0,
                            image_0,
                            material::TextureView::native,
                            material::SamplerOverride{},
                            output,
                            indices[0],
                            failure)) {
                        return false;
                    }
                }
                indices[1] = 0xfu;
                bool active_1 = true;
                if (active_1) {
                    std::uint32_t word_1_0 = 0;
                    if (!file_word(packet, 85u, {}, 1u, word_1_0, failure)) {
                        return false;
                    }
                    active_1 = (word_1_0 & 0x2000u) == 0x2000u;
                }
                if (active_1) {
                    std::uint32_t word_1_1 = 0;
                    if (!file_word(packet, 85u, {}, 0u, word_1_1, failure)) {
                        return false;
                    }
                    active_1 = (word_1_1 & 0x100u) == 0x100u;
                }
                if (active_1) {
                    std::uint32_t image_1 = 0;
                    if (!packet.texture(72u, image_1, failure, {})) {
                        return false;
                    }
                    if (!bind_material_bank_image(slots_0,
                            images_0,
                            image_1,
                            material::TextureView::native,
                            material::SamplerOverride{},
                            output,
                            indices[1],
                            failure)) {
                        return false;
                    }
                }
                indices[2] = 0xfu;
                bool active_2 = true;
                if (active_2) {
                    std::uint32_t word_2_0 = 0;
                    if (!file_word(packet, 85u, {}, 1u, word_2_0, failure)) {
                        return false;
                    }
                    active_2 = (word_2_0 & 0x2000u) == 0x2000u;
                }
                if (active_2) {
                    std::uint32_t word_2_1 = 0;
                    if (!file_word(packet, 85u, {}, 0u, word_2_1, failure)) {
                        return false;
                    }
                    active_2 = (word_2_1 & 0x200u) == 0x200u;
                }
                if (active_2) {
                    std::uint32_t image_2 = 0;
                    if (!packet.texture(73u, image_2, failure, {})) {
                        return false;
                    }
                    if (!bind_material_bank_image(slots_0,
                            images_0,
                            image_2,
                            material::TextureView::native,
                            material::SamplerOverride{},
                            output,
                            indices[2],
                            failure)) {
                        return false;
                    }
                }
                indices[3] = 0xfu;
                bool active_3 = true;
                if (active_3) {
                    std::uint32_t image_3 = 0;
                    if (!packet.texture(74u, image_3, failure, {})) {
                        return false;
                    }
                    if (!bind_material_bank_image(slots_0,
                            images_0,
                            image_3,
                            material::TextureView::native,
                            material::SamplerOverride{},
                            output,
                            indices[3],
                            failure)) {
                        return false;
                    }
                }
                indices[4] = 0xfu;
                bool active_4 = true;
                if (active_4) {
                    std::uint32_t word_4_0 = 0;
                    if (!file_word(packet, 85u, {}, 1u, word_4_0, failure)) {
                        return false;
                    }
                    active_4 = (word_4_0 & 0x2000u) == 0x2000u;
                }
                if (active_4) {
                    std::uint32_t word_4_1 = 0;
                    if (!file_word(packet, 85u, {}, 0u, word_4_1, failure)) {
                        return false;
                    }
                    active_4 = (word_4_1 & 0x800u) == 0x800u;
                }
                if (active_4) {
                    std::uint32_t image_4 = 0;
                    if (!packet.texture(75u, image_4, failure, {})) {
                        return false;
                    }
                    if (!bind_material_bank_image(slots_0,
                            images_0,
                            image_4,
                            material::TextureView::native,
                            material::SamplerOverride{},
                            output,
                            indices[4],
                            failure)) {
                        return false;
                    }
                }
                indices[5] = 0xfu;
                bool active_5 = true;
                if (active_5) {
                    std::uint32_t word_5_0 = 0;
                    if (!file_word(packet, 85u, {}, 1u, word_5_0, failure)) {
                        return false;
                    }
                    active_5 = (word_5_0 & 0x2000u) == 0x2000u;
                }
                if (active_5) {
                    std::uint32_t word_5_1 = 0;
                    if (!file_word(packet, 85u, {}, 0u, word_5_1, failure)) {
                        return false;
                    }
                    active_5 = (word_5_1 & 0x1000u) == 0x1000u;
                }
                if (active_5) {
                    std::uint32_t image_5 = 0;
                    if (!packet.texture(76u, image_5, failure, {})) {
                        return false;
                    }
                    if (!bind_material_bank_image(slots_0,
                            images_0,
                            image_5,
                            material::TextureView::native,
                            material::SamplerOverride{},
                            output,
                            indices[5],
                            failure)) {
                        return false;
                    }
                }
                indices[6] = 0xfu;
                bool active_6 = true;
                if (active_6) {
                    std::uint32_t word_6_0 = 0;
                    if (!file_word(packet, 85u, {}, 1u, word_6_0, failure)) {
                        return false;
                    }
                    active_6 = (word_6_0 & 0x2000u) == 0x2000u;
                }
                if (active_6) {
                    std::uint32_t word_6_1 = 0;
                    if (!file_word(packet, 85u, {}, 0u, word_6_1, failure)) {
                        return false;
                    }
                    active_6 = (word_6_1 & 0x2000u) == 0x2000u;
                }
                if (active_6) {
                    std::uint32_t image_6 = 0;
                    if (!packet.texture(77u, image_6, failure, {})) {
                        return false;
                    }
                    if (!bind_material_bank_image(slots_0,
                            images_0,
                            image_6,
                            material::TextureView::native,
                            material::SamplerOverride{},
                            output,
                            indices[6],
                            failure)) {
                        return false;
                    }
                }
                indices[7] = 0xfu;
                bool active_7 = true;
                if (active_7) {
                    std::uint32_t word_7_0 = 0;
                    if (!file_word(packet, 85u, {}, 1u, word_7_0, failure)) {
                        return false;
                    }
                    active_7 = (word_7_0 & 0x2000u) == 0x2000u;
                }
                if (active_7) {
                    std::uint32_t word_7_1 = 0;
                    if (!file_word(packet, 85u, {}, 0u, word_7_1, failure)) {
                        return false;
                    }
                    active_7 = (word_7_1 & 0x74000u) != 0u;
                }
                if (active_7) {
                    std::uint32_t image_7 = 0;
                    if (!packet.texture(78u, image_7, failure, {})) {
                        return false;
                    }
                    if (!bind_material_bank_image(slots_0,
                            images_0,
                            image_7,
                            material::TextureView::native,
                            material::SamplerOverride{},
                            output,
                            indices[7],
                            failure)) {
                        return false;
                    }
                }
                return write_bank(output, "l0_native_roles", 0u, indices, 4u, failure);
            };
            if (!map_0_0()) {
                return false;
            }
            const auto map_0_1 = [&]() -> bool {
                if (raw.gpu.layer_count <= 0u) {
                    return true;
                }
                std::array<std::uint32_t, 1> indices{};
                indices[0] = 0xfu;
                bool active_0 = true;
                if (active_0) {
                    std::uint32_t image_0 = 0;
                    if (!packet.texture(81u, image_0, failure, {})) {
                        return false;
                    }
                    if (!bind_material_bank_image(slots_0,
                            images_0,
                            image_0,
                            material::TextureView::native,
                            material::SamplerOverride{},
                            output,
                            indices[0],
                            failure)) {
                        return false;
                    }
                }
                return write_bank(output, "l0_native_roles", 1u, indices, 4u, failure);
            };
            if (!map_0_1()) {
                return false;
            }
            const auto map_0_2 = [&]() -> bool {
                if (raw.gpu.layer_count <= 1u) {
                    return true;
                }
                std::array<std::uint32_t, 8> indices{};
                indices[0] = 0xfu;
                bool active_0 = true;
                if (active_0) {
                    std::uint32_t word_0_0 = 0;
                    if (!file_word(packet, 96u, {}, 1u, word_0_0, failure)) {
                        return false;
                    }
                    active_0 = (word_0_0 & 0x2000u) == 0x2000u;
                }
                if (active_0) {
                    std::uint32_t word_0_1 = 0;
                    if (!file_word(packet, 96u, {}, 0u, word_0_1, failure)) {
                        return false;
                    }
                    active_0 = (word_0_1 & 0x80u) == 0x80u;
                }
                if (active_0) {
                    std::uint32_t image_0 = 0;
                    if (!packet.texture(87u, image_0, failure, {})) {
                        return false;
                    }
                    if (!bind_material_bank_image(slots_0,
                            images_0,
                            image_0,
                            material::TextureView::native,
                            material::SamplerOverride{},
                            output,
                            indices[0],
                            failure)) {
                        return false;
                    }
                }
                indices[1] = 0xfu;
                bool active_1 = true;
                if (active_1) {
                    std::uint32_t word_1_0 = 0;
                    if (!file_word(packet, 96u, {}, 1u, word_1_0, failure)) {
                        return false;
                    }
                    active_1 = (word_1_0 & 0x2000u) == 0x2000u;
                }
                if (active_1) {
                    std::uint32_t word_1_1 = 0;
                    if (!file_word(packet, 96u, {}, 0u, word_1_1, failure)) {
                        return false;
                    }
                    active_1 = (word_1_1 & 0x100u) == 0x100u;
                }
                if (active_1) {
                    std::uint32_t image_1 = 0;
                    if (!packet.texture(88u, image_1, failure, {})) {
                        return false;
                    }
                    if (!bind_material_bank_image(slots_0,
                            images_0,
                            image_1,
                            material::TextureView::native,
                            material::SamplerOverride{},
                            output,
                            indices[1],
                            failure)) {
                        return false;
                    }
                }
                indices[2] = 0xfu;
                bool active_2 = true;
                if (active_2) {
                    std::uint32_t word_2_0 = 0;
                    if (!file_word(packet, 96u, {}, 1u, word_2_0, failure)) {
                        return false;
                    }
                    active_2 = (word_2_0 & 0x2000u) == 0x2000u;
                }
                if (active_2) {
                    std::uint32_t word_2_1 = 0;
                    if (!file_word(packet, 96u, {}, 0u, word_2_1, failure)) {
                        return false;
                    }
                    active_2 = (word_2_1 & 0x200u) == 0x200u;
                }
                if (active_2) {
                    std::uint32_t image_2 = 0;
                    if (!packet.texture(89u, image_2, failure, {})) {
                        return false;
                    }
                    if (!bind_material_bank_image(slots_0,
                            images_0,
                            image_2,
                            material::TextureView::native,
                            material::SamplerOverride{},
                            output,
                            indices[2],
                            failure)) {
                        return false;
                    }
                }
                indices[3] = 0xfu;
                bool active_3 = true;
                if (active_3) {
                    std::uint32_t word_3_0 = 0;
                    if (!file_word(packet, 96u, {}, 1u, word_3_0, failure)) {
                        return false;
                    }
                    active_3 = (word_3_0 & 0x2000u) == 0x2000u;
                }
                if (active_3) {
                    std::uint32_t word_3_1 = 0;
                    if (!file_word(packet, 96u, {}, 0u, word_3_1, failure)) {
                        return false;
                    }
                    active_3 = (word_3_1 & 0x400u) == 0x400u;
                }
                if (active_3) {
                    std::uint32_t image_3 = 0;
                    if (!packet.texture(90u, image_3, failure, {})) {
                        return false;
                    }
                    if (!bind_material_bank_image(slots_0,
                            images_0,
                            image_3,
                            material::TextureView::native,
                            material::SamplerOverride{},
                            output,
                            indices[3],
                            failure)) {
                        return false;
                    }
                }
                indices[4] = 0xfu;
                bool active_4 = true;
                if (active_4) {
                    std::uint32_t word_4_0 = 0;
                    if (!file_word(packet, 96u, {}, 1u, word_4_0, failure)) {
                        return false;
                    }
                    active_4 = (word_4_0 & 0x2000u) == 0x2000u;
                }
                if (active_4) {
                    std::uint32_t word_4_1 = 0;
                    if (!file_word(packet, 96u, {}, 0u, word_4_1, failure)) {
                        return false;
                    }
                    active_4 = (word_4_1 & 0x800u) == 0x800u;
                }
                if (active_4) {
                    std::uint32_t image_4 = 0;
                    if (!packet.texture(91u, image_4, failure, {})) {
                        return false;
                    }
                    if (!bind_material_bank_image(slots_0,
                            images_0,
                            image_4,
                            material::TextureView::native,
                            material::SamplerOverride{},
                            output,
                            indices[4],
                            failure)) {
                        return false;
                    }
                }
                indices[5] = 0xfu;
                bool active_5 = true;
                if (active_5) {
                    std::uint32_t word_5_0 = 0;
                    if (!file_word(packet, 96u, {}, 1u, word_5_0, failure)) {
                        return false;
                    }
                    active_5 = (word_5_0 & 0x2000u) == 0x2000u;
                }
                if (active_5) {
                    std::uint32_t word_5_1 = 0;
                    if (!file_word(packet, 96u, {}, 0u, word_5_1, failure)) {
                        return false;
                    }
                    active_5 = (word_5_1 & 0x1000u) == 0x1000u;
                }
                if (active_5) {
                    std::uint32_t image_5 = 0;
                    if (!packet.texture(92u, image_5, failure, {})) {
                        return false;
                    }
                    if (!bind_material_bank_image(slots_0,
                            images_0,
                            image_5,
                            material::TextureView::native,
                            material::SamplerOverride{},
                            output,
                            indices[5],
                            failure)) {
                        return false;
                    }
                }
                indices[6] = 0xfu;
                bool active_6 = true;
                if (active_6) {
                    std::uint32_t word_6_0 = 0;
                    if (!file_word(packet, 96u, {}, 1u, word_6_0, failure)) {
                        return false;
                    }
                    active_6 = (word_6_0 & 0x2000u) == 0x2000u;
                }
                if (active_6) {
                    std::uint32_t word_6_1 = 0;
                    if (!file_word(packet, 96u, {}, 0u, word_6_1, failure)) {
                        return false;
                    }
                    active_6 = (word_6_1 & 0x2000u) == 0x2000u;
                }
                if (active_6) {
                    std::uint32_t image_6 = 0;
                    if (!packet.texture(93u, image_6, failure, {})) {
                        return false;
                    }
                    if (!bind_material_bank_image(slots_0,
                            images_0,
                            image_6,
                            material::TextureView::native,
                            material::SamplerOverride{},
                            output,
                            indices[6],
                            failure)) {
                        return false;
                    }
                }
                indices[7] = 0xfu;
                bool active_7 = true;
                if (active_7) {
                    std::uint32_t word_7_0 = 0;
                    if (!file_word(packet, 96u, {}, 1u, word_7_0, failure)) {
                        return false;
                    }
                    active_7 = (word_7_0 & 0x2000u) == 0x2000u;
                }
                if (active_7) {
                    std::uint32_t word_7_1 = 0;
                    if (!file_word(packet, 96u, {}, 0u, word_7_1, failure)) {
                        return false;
                    }
                    active_7 = (word_7_1 & 0x74000u) != 0u;
                }
                if (active_7) {
                    std::uint32_t image_7 = 0;
                    if (!packet.texture(94u, image_7, failure, {})) {
                        return false;
                    }
                    if (!bind_material_bank_image(slots_0,
                            images_0,
                            image_7,
                            material::TextureView::native,
                            material::SamplerOverride{},
                            output,
                            indices[7],
                            failure)) {
                        return false;
                    }
                }
                return write_bank(output, "l1_native_roles", 0u, indices, 4u, failure);
            };
            if (!map_0_2()) {
                return false;
            }
            const auto map_0_3 = [&]() -> bool {
                if (raw.gpu.layer_count <= 1u) {
                    return true;
                }
                std::array<std::uint32_t, 1> indices{};
                indices[0] = 0xfu;
                bool active_0 = true;
                if (active_0) {
                    std::uint32_t image_0 = 0;
                    if (!packet.texture(97u, image_0, failure, {})) {
                        return false;
                    }
                    if (!bind_material_bank_image(slots_0,
                            images_0,
                            image_0,
                            material::TextureView::native,
                            material::SamplerOverride{},
                            output,
                            indices[0],
                            failure)) {
                        return false;
                    }
                }
                return write_bank(output, "l1_native_roles", 1u, indices, 4u, failure);
            };
            if (!map_0_3()) {
                return false;
            }
            return true;
        }
        bool banks_4(const material_evidence::MaterialSnapshot &raw,
            const MaterialPacket &packet,
            NativeMaterialBindings &output,
            MaterialError &failure) {
            const std::array<std::string, 15> slots_0 = {"bank0",
                "bank1",
                "bank2",
                "bank3",
                "bank4",
                "bank5",
                "bank6",
                "bank7",
                "bank8",
                "bank9",
                "bank10",
                "bank11",
                "bank12",
                "bank13",
                "bank14"};
            std::vector<std::uint32_t> images_0;
            const auto map_0_0 = [&]() -> bool {
                if (raw.gpu.layer_count <= 0u) {
                    return true;
                }
                std::array<std::uint32_t, 8> indices{};
                indices[0] = 0xfu;
                bool active_0 = true;
                if (active_0) {
                    std::uint32_t word_0_0 = 0;
                    if (!file_word(packet, 85u, {}, 1u, word_0_0, failure)) {
                        return false;
                    }
                    active_0 = (word_0_0 & 0x2000u) == 0x2000u;
                }
                if (active_0) {
                    std::uint32_t word_0_1 = 0;
                    if (!file_word(packet, 85u, {}, 0u, word_0_1, failure)) {
                        return false;
                    }
                    active_0 = (word_0_1 & 0x80u) == 0x80u;
                }
                if (active_0) {
                    std::uint32_t image_0 = 0;
                    if (!packet.texture(71u, image_0, failure, {})) {
                        return false;
                    }
                    if (!bind_material_bank_image(slots_0,
                            images_0,
                            image_0,
                            material::TextureView::native,
                            material::SamplerOverride{},
                            output,
                            indices[0],
                            failure)) {
                        return false;
                    }
                }
                indices[1] = 0xfu;
                bool active_1 = true;
                if (active_1) {
                    std::uint32_t word_1_0 = 0;
                    if (!file_word(packet, 85u, {}, 1u, word_1_0, failure)) {
                        return false;
                    }
                    active_1 = (word_1_0 & 0x2000u) == 0x2000u;
                }
                if (active_1) {
                    std::uint32_t word_1_1 = 0;
                    if (!file_word(packet, 85u, {}, 0u, word_1_1, failure)) {
                        return false;
                    }
                    active_1 = (word_1_1 & 0x100u) == 0x100u;
                }
                if (active_1) {
                    std::uint32_t image_1 = 0;
                    if (!packet.texture(72u, image_1, failure, {})) {
                        return false;
                    }
                    if (!bind_material_bank_image(slots_0,
                            images_0,
                            image_1,
                            material::TextureView::native,
                            material::SamplerOverride{},
                            output,
                            indices[1],
                            failure)) {
                        return false;
                    }
                }
                indices[2] = 0xfu;
                bool active_2 = true;
                if (active_2) {
                    std::uint32_t word_2_0 = 0;
                    if (!file_word(packet, 85u, {}, 1u, word_2_0, failure)) {
                        return false;
                    }
                    active_2 = (word_2_0 & 0x2000u) == 0x2000u;
                }
                if (active_2) {
                    std::uint32_t word_2_1 = 0;
                    if (!file_word(packet, 85u, {}, 0u, word_2_1, failure)) {
                        return false;
                    }
                    active_2 = (word_2_1 & 0x200u) == 0x200u;
                }
                if (active_2) {
                    std::uint32_t image_2 = 0;
                    if (!packet.texture(73u, image_2, failure, {})) {
                        return false;
                    }
                    if (!bind_material_bank_image(slots_0,
                            images_0,
                            image_2,
                            material::TextureView::native,
                            material::SamplerOverride{},
                            output,
                            indices[2],
                            failure)) {
                        return false;
                    }
                }
                indices[3] = 0xfu;
                bool active_3 = true;
                if (active_3) {
                    std::uint32_t word_3_0 = 0;
                    if (!file_word(packet, 85u, {}, 1u, word_3_0, failure)) {
                        return false;
                    }
                    active_3 = (word_3_0 & 0x2000u) == 0x2000u;
                }
                if (active_3) {
                    std::uint32_t word_3_1 = 0;
                    if (!file_word(packet, 85u, {}, 0u, word_3_1, failure)) {
                        return false;
                    }
                    active_3 = (word_3_1 & 0xc00u) == 0xc00u;
                }
                if (active_3) {
                    std::uint32_t image_3 = 0;
                    if (!packet.texture(74u, image_3, failure, {})) {
                        return false;
                    }
                    if (!bind_material_bank_image(slots_0,
                            images_0,
                            image_3,
                            material::TextureView::native,
                            material::SamplerOverride{},
                            output,
                            indices[3],
                            failure)) {
                        return false;
                    }
                }
                indices[4] = 0xfu;
                bool active_4 = true;
                if (active_4) {
                    std::uint32_t word_4_0 = 0;
                    if (!file_word(packet, 85u, {}, 1u, word_4_0, failure)) {
                        return false;
                    }
                    active_4 = (word_4_0 & 0x2000u) == 0x2000u;
                }
                if (active_4) {
                    std::uint32_t word_4_1 = 0;
                    if (!file_word(packet, 85u, {}, 0u, word_4_1, failure)) {
                        return false;
                    }
                    active_4 = (word_4_1 & 0x800u) == 0x800u;
                }
                if (active_4) {
                    std::uint32_t image_4 = 0;
                    if (!packet.texture(75u, image_4, failure, {})) {
                        return false;
                    }
                    if (!bind_material_bank_image(slots_0,
                            images_0,
                            image_4,
                            material::TextureView::native,
                            material::SamplerOverride{},
                            output,
                            indices[4],
                            failure)) {
                        return false;
                    }
                }
                indices[5] = 0xfu;
                bool active_5 = true;
                if (active_5) {
                    std::uint32_t word_5_0 = 0;
                    if (!file_word(packet, 85u, {}, 1u, word_5_0, failure)) {
                        return false;
                    }
                    active_5 = (word_5_0 & 0x2000u) == 0x2000u;
                }
                if (active_5) {
                    std::uint32_t word_5_1 = 0;
                    if (!file_word(packet, 85u, {}, 0u, word_5_1, failure)) {
                        return false;
                    }
                    active_5 = (word_5_1 & 0x1000u) == 0x1000u;
                }
                if (active_5) {
                    std::uint32_t image_5 = 0;
                    if (!packet.texture(76u, image_5, failure, {})) {
                        return false;
                    }
                    if (!bind_material_bank_image(slots_0,
                            images_0,
                            image_5,
                            material::TextureView::native,
                            material::SamplerOverride{},
                            output,
                            indices[5],
                            failure)) {
                        return false;
                    }
                }
                indices[6] = 0xfu;
                bool active_6 = true;
                if (active_6) {
                    std::uint32_t word_6_0 = 0;
                    if (!file_word(packet, 85u, {}, 1u, word_6_0, failure)) {
                        return false;
                    }
                    active_6 = (word_6_0 & 0x2000u) == 0x2000u;
                }
                if (active_6) {
                    std::uint32_t word_6_1 = 0;
                    if (!file_word(packet, 85u, {}, 0u, word_6_1, failure)) {
                        return false;
                    }
                    active_6 = (word_6_1 & 0x2000u) == 0x2000u;
                }
                if (active_6) {
                    std::uint32_t image_6 = 0;
                    if (!packet.texture(77u, image_6, failure, {})) {
                        return false;
                    }
                    if (!bind_material_bank_image(slots_0,
                            images_0,
                            image_6,
                            material::TextureView::native,
                            material::SamplerOverride{},
                            output,
                            indices[6],
                            failure)) {
                        return false;
                    }
                }
                indices[7] = 0xfu;
                bool active_7 = true;
                if (active_7) {
                    std::uint32_t word_7_0 = 0;
                    if (!file_word(packet, 85u, {}, 1u, word_7_0, failure)) {
                        return false;
                    }
                    active_7 = (word_7_0 & 0x2000u) == 0x2000u;
                }
                if (active_7) {
                    std::uint32_t word_7_1 = 0;
                    if (!file_word(packet, 85u, {}, 0u, word_7_1, failure)) {
                        return false;
                    }
                    active_7 = (word_7_1 & 0x74000u) != 0u;
                }
                if (active_7) {
                    std::uint32_t image_7 = 0;
                    if (!packet.texture(78u, image_7, failure, {})) {
                        return false;
                    }
                    if (!bind_material_bank_image(slots_0,
                            images_0,
                            image_7,
                            material::TextureView::native,
                            material::SamplerOverride{},
                            output,
                            indices[7],
                            failure)) {
                        return false;
                    }
                }
                return write_bank(output, "l0_native_roles", 0u, indices, 4u, failure);
            };
            if (!map_0_0()) {
                return false;
            }
            const auto map_0_1 = [&]() -> bool {
                if (raw.gpu.layer_count <= 0u) {
                    return true;
                }
                std::array<std::uint32_t, 1> indices{};
                indices[0] = 0xfu;
                bool active_0 = true;
                if (active_0) {
                    std::uint32_t image_0 = 0;
                    if (!packet.texture(81u, image_0, failure, {})) {
                        return false;
                    }
                    if (!bind_material_bank_image(slots_0,
                            images_0,
                            image_0,
                            material::TextureView::native,
                            material::SamplerOverride{},
                            output,
                            indices[0],
                            failure)) {
                        return false;
                    }
                }
                return write_bank(output, "l0_native_roles", 1u, indices, 4u, failure);
            };
            if (!map_0_1()) {
                return false;
            }
            const auto map_0_2 = [&]() -> bool {
                if (raw.gpu.layer_count <= 1u) {
                    return true;
                }
                std::array<std::uint32_t, 8> indices{};
                indices[0] = 0xfu;
                bool active_0 = true;
                if (active_0) {
                    std::uint32_t word_0_0 = 0;
                    if (!file_word(packet, 96u, {}, 1u, word_0_0, failure)) {
                        return false;
                    }
                    active_0 = (word_0_0 & 0x2000u) == 0x2000u;
                }
                if (active_0) {
                    std::uint32_t word_0_1 = 0;
                    if (!file_word(packet, 96u, {}, 0u, word_0_1, failure)) {
                        return false;
                    }
                    active_0 = (word_0_1 & 0x80u) == 0x80u;
                }
                if (active_0) {
                    std::uint32_t image_0 = 0;
                    if (!packet.texture(87u, image_0, failure, {})) {
                        return false;
                    }
                    if (!bind_material_bank_image(slots_0,
                            images_0,
                            image_0,
                            material::TextureView::native,
                            material::SamplerOverride{},
                            output,
                            indices[0],
                            failure)) {
                        return false;
                    }
                }
                indices[1] = 0xfu;
                bool active_1 = true;
                if (active_1) {
                    std::uint32_t word_1_0 = 0;
                    if (!file_word(packet, 96u, {}, 1u, word_1_0, failure)) {
                        return false;
                    }
                    active_1 = (word_1_0 & 0x2000u) == 0x2000u;
                }
                if (active_1) {
                    std::uint32_t word_1_1 = 0;
                    if (!file_word(packet, 96u, {}, 0u, word_1_1, failure)) {
                        return false;
                    }
                    active_1 = (word_1_1 & 0x100u) == 0x100u;
                }
                if (active_1) {
                    std::uint32_t image_1 = 0;
                    if (!packet.texture(88u, image_1, failure, {})) {
                        return false;
                    }
                    if (!bind_material_bank_image(slots_0,
                            images_0,
                            image_1,
                            material::TextureView::native,
                            material::SamplerOverride{},
                            output,
                            indices[1],
                            failure)) {
                        return false;
                    }
                }
                indices[2] = 0xfu;
                bool active_2 = true;
                if (active_2) {
                    std::uint32_t word_2_0 = 0;
                    if (!file_word(packet, 96u, {}, 1u, word_2_0, failure)) {
                        return false;
                    }
                    active_2 = (word_2_0 & 0x2000u) == 0x2000u;
                }
                if (active_2) {
                    std::uint32_t word_2_1 = 0;
                    if (!file_word(packet, 96u, {}, 0u, word_2_1, failure)) {
                        return false;
                    }
                    active_2 = (word_2_1 & 0x200u) == 0x200u;
                }
                if (active_2) {
                    std::uint32_t image_2 = 0;
                    if (!packet.texture(89u, image_2, failure, {})) {
                        return false;
                    }
                    if (!bind_material_bank_image(slots_0,
                            images_0,
                            image_2,
                            material::TextureView::native,
                            material::SamplerOverride{},
                            output,
                            indices[2],
                            failure)) {
                        return false;
                    }
                }
                indices[3] = 0xfu;
                bool active_3 = true;
                if (active_3) {
                    std::uint32_t word_3_0 = 0;
                    if (!file_word(packet, 96u, {}, 1u, word_3_0, failure)) {
                        return false;
                    }
                    active_3 = (word_3_0 & 0x2000u) == 0x2000u;
                }
                if (active_3) {
                    std::uint32_t word_3_1 = 0;
                    if (!file_word(packet, 96u, {}, 0u, word_3_1, failure)) {
                        return false;
                    }
                    active_3 = (word_3_1 & 0x400u) == 0x400u;
                }
                if (active_3) {
                    std::uint32_t image_3 = 0;
                    if (!packet.texture(90u, image_3, failure, {})) {
                        return false;
                    }
                    if (!bind_material_bank_image(slots_0,
                            images_0,
                            image_3,
                            material::TextureView::native,
                            material::SamplerOverride{},
                            output,
                            indices[3],
                            failure)) {
                        return false;
                    }
                }
                indices[4] = 0xfu;
                bool active_4 = true;
                if (active_4) {
                    std::uint32_t word_4_0 = 0;
                    if (!file_word(packet, 96u, {}, 1u, word_4_0, failure)) {
                        return false;
                    }
                    active_4 = (word_4_0 & 0x2000u) == 0x2000u;
                }
                if (active_4) {
                    std::uint32_t word_4_1 = 0;
                    if (!file_word(packet, 96u, {}, 0u, word_4_1, failure)) {
                        return false;
                    }
                    active_4 = (word_4_1 & 0x800u) == 0x800u;
                }
                if (active_4) {
                    std::uint32_t image_4 = 0;
                    if (!packet.texture(91u, image_4, failure, {})) {
                        return false;
                    }
                    if (!bind_material_bank_image(slots_0,
                            images_0,
                            image_4,
                            material::TextureView::native,
                            material::SamplerOverride{},
                            output,
                            indices[4],
                            failure)) {
                        return false;
                    }
                }
                indices[5] = 0xfu;
                bool active_5 = true;
                if (active_5) {
                    std::uint32_t word_5_0 = 0;
                    if (!file_word(packet, 96u, {}, 1u, word_5_0, failure)) {
                        return false;
                    }
                    active_5 = (word_5_0 & 0x2000u) == 0x2000u;
                }
                if (active_5) {
                    std::uint32_t word_5_1 = 0;
                    if (!file_word(packet, 96u, {}, 0u, word_5_1, failure)) {
                        return false;
                    }
                    active_5 = (word_5_1 & 0x1000u) == 0x1000u;
                }
                if (active_5) {
                    std::uint32_t image_5 = 0;
                    if (!packet.texture(92u, image_5, failure, {})) {
                        return false;
                    }
                    if (!bind_material_bank_image(slots_0,
                            images_0,
                            image_5,
                            material::TextureView::native,
                            material::SamplerOverride{},
                            output,
                            indices[5],
                            failure)) {
                        return false;
                    }
                }
                indices[6] = 0xfu;
                bool active_6 = true;
                if (active_6) {
                    std::uint32_t word_6_0 = 0;
                    if (!file_word(packet, 96u, {}, 1u, word_6_0, failure)) {
                        return false;
                    }
                    active_6 = (word_6_0 & 0x2000u) == 0x2000u;
                }
                if (active_6) {
                    std::uint32_t word_6_1 = 0;
                    if (!file_word(packet, 96u, {}, 0u, word_6_1, failure)) {
                        return false;
                    }
                    active_6 = (word_6_1 & 0x2000u) == 0x2000u;
                }
                if (active_6) {
                    std::uint32_t image_6 = 0;
                    if (!packet.texture(93u, image_6, failure, {})) {
                        return false;
                    }
                    if (!bind_material_bank_image(slots_0,
                            images_0,
                            image_6,
                            material::TextureView::native,
                            material::SamplerOverride{},
                            output,
                            indices[6],
                            failure)) {
                        return false;
                    }
                }
                indices[7] = 0xfu;
                bool active_7 = true;
                if (active_7) {
                    std::uint32_t word_7_0 = 0;
                    if (!file_word(packet, 96u, {}, 1u, word_7_0, failure)) {
                        return false;
                    }
                    active_7 = (word_7_0 & 0x2000u) == 0x2000u;
                }
                if (active_7) {
                    std::uint32_t word_7_1 = 0;
                    if (!file_word(packet, 96u, {}, 0u, word_7_1, failure)) {
                        return false;
                    }
                    active_7 = (word_7_1 & 0x74000u) != 0u;
                }
                if (active_7) {
                    std::uint32_t image_7 = 0;
                    if (!packet.texture(94u, image_7, failure, {})) {
                        return false;
                    }
                    if (!bind_material_bank_image(slots_0,
                            images_0,
                            image_7,
                            material::TextureView::native,
                            material::SamplerOverride{},
                            output,
                            indices[7],
                            failure)) {
                        return false;
                    }
                }
                return write_bank(output, "l1_native_roles", 0u, indices, 4u, failure);
            };
            if (!map_0_2()) {
                return false;
            }
            const auto map_0_3 = [&]() -> bool {
                if (raw.gpu.layer_count <= 1u) {
                    return true;
                }
                std::array<std::uint32_t, 1> indices{};
                indices[0] = 0xfu;
                bool active_0 = true;
                if (active_0) {
                    std::uint32_t image_0 = 0;
                    if (!packet.texture(97u, image_0, failure, {})) {
                        return false;
                    }
                    if (!bind_material_bank_image(slots_0,
                            images_0,
                            image_0,
                            material::TextureView::native,
                            material::SamplerOverride{},
                            output,
                            indices[0],
                            failure)) {
                        return false;
                    }
                }
                return write_bank(output, "l1_native_roles", 1u, indices, 4u, failure);
            };
            if (!map_0_3()) {
                return false;
            }
            const auto map_0_4 = [&]() -> bool {
                if (raw.gpu.layer_count <= 2u) {
                    return true;
                }
                std::array<std::uint32_t, 8> indices{};
                indices[0] = 0xfu;
                bool active_0 = true;
                if (active_0) {
                    std::uint32_t word_0_0 = 0;
                    if (!file_word(packet, 107u, {}, 1u, word_0_0, failure)) {
                        return false;
                    }
                    active_0 = (word_0_0 & 0x2000u) == 0x2000u;
                }
                if (active_0) {
                    std::uint32_t word_0_1 = 0;
                    if (!file_word(packet, 107u, {}, 0u, word_0_1, failure)) {
                        return false;
                    }
                    active_0 = (word_0_1 & 0x80u) == 0x80u;
                }
                if (active_0) {
                    std::uint32_t image_0 = 0;
                    if (!packet.texture(103u, image_0, failure, {})) {
                        return false;
                    }
                    if (!bind_material_bank_image(slots_0,
                            images_0,
                            image_0,
                            material::TextureView::native,
                            material::SamplerOverride{},
                            output,
                            indices[0],
                            failure)) {
                        return false;
                    }
                }
                indices[1] = 0xfu;
                bool active_1 = true;
                if (active_1) {
                    std::uint32_t word_1_0 = 0;
                    if (!file_word(packet, 107u, {}, 1u, word_1_0, failure)) {
                        return false;
                    }
                    active_1 = (word_1_0 & 0x2000u) == 0x2000u;
                }
                if (active_1) {
                    std::uint32_t word_1_1 = 0;
                    if (!file_word(packet, 107u, {}, 0u, word_1_1, failure)) {
                        return false;
                    }
                    active_1 = (word_1_1 & 0x100u) == 0x100u;
                }
                if (active_1) {
                    std::uint32_t image_1 = 0;
                    if (!packet.texture(104u, image_1, failure, {})) {
                        return false;
                    }
                    if (!bind_material_bank_image(slots_0,
                            images_0,
                            image_1,
                            material::TextureView::native,
                            material::SamplerOverride{},
                            output,
                            indices[1],
                            failure)) {
                        return false;
                    }
                }
                indices[2] = 0xfu;
                bool active_2 = true;
                if (active_2) {
                    std::uint32_t word_2_0 = 0;
                    if (!file_word(packet, 107u, {}, 1u, word_2_0, failure)) {
                        return false;
                    }
                    active_2 = (word_2_0 & 0x2000u) == 0x2000u;
                }
                if (active_2) {
                    std::uint32_t word_2_1 = 0;
                    if (!file_word(packet, 107u, {}, 0u, word_2_1, failure)) {
                        return false;
                    }
                    active_2 = (word_2_1 & 0x200u) == 0x200u;
                }
                if (active_2) {
                    std::uint32_t image_2 = 0;
                    if (!packet.texture(105u, image_2, failure, {})) {
                        return false;
                    }
                    if (!bind_material_bank_image(slots_0,
                            images_0,
                            image_2,
                            material::TextureView::native,
                            material::SamplerOverride{},
                            output,
                            indices[2],
                            failure)) {
                        return false;
                    }
                }
                indices[3] = 0xfu;
                bool active_3 = true;
                if (active_3) {
                    std::uint32_t word_3_0 = 0;
                    if (!file_word(packet, 107u, {}, 1u, word_3_0, failure)) {
                        return false;
                    }
                    active_3 = (word_3_0 & 0x2000u) == 0x2000u;
                }
                if (active_3) {
                    std::uint32_t word_3_1 = 0;
                    if (!file_word(packet, 107u, {}, 0u, word_3_1, failure)) {
                        return false;
                    }
                    active_3 = (word_3_1 & 0x400u) == 0x400u;
                }
                if (active_3) {
                    std::uint32_t image_3 = 0;
                    if (!packet.texture(106u, image_3, failure, {})) {
                        return false;
                    }
                    if (!bind_material_bank_image(slots_0,
                            images_0,
                            image_3,
                            material::TextureView::native,
                            material::SamplerOverride{},
                            output,
                            indices[3],
                            failure)) {
                        return false;
                    }
                }
                indices[4] = 0xfu;
                bool active_4 = true;
                if (active_4) {
                    std::uint32_t word_4_0 = 0;
                    if (!file_word(packet, 107u, {}, 1u, word_4_0, failure)) {
                        return false;
                    }
                    active_4 = (word_4_0 & 0x2000u) == 0x2000u;
                }
                if (active_4) {
                    std::uint32_t word_4_1 = 0;
                    if (!file_word(packet, 107u, {}, 0u, word_4_1, failure)) {
                        return false;
                    }
                    active_4 = (word_4_1 & 0x800u) == 0x800u;
                }
                if (active_4) {
                    std::uint32_t image_4 = 0;
                    if (!packet.texture(107u, image_4, failure, {})) {
                        return false;
                    }
                    if (!bind_material_bank_image(slots_0,
                            images_0,
                            image_4,
                            material::TextureView::native,
                            material::SamplerOverride{},
                            output,
                            indices[4],
                            failure)) {
                        return false;
                    }
                }
                indices[5] = 0xfu;
                bool active_5 = true;
                if (active_5) {
                    std::uint32_t word_5_0 = 0;
                    if (!file_word(packet, 107u, {}, 1u, word_5_0, failure)) {
                        return false;
                    }
                    active_5 = (word_5_0 & 0x2000u) == 0x2000u;
                }
                if (active_5) {
                    std::uint32_t word_5_1 = 0;
                    if (!file_word(packet, 107u, {}, 0u, word_5_1, failure)) {
                        return false;
                    }
                    active_5 = (word_5_1 & 0x1000u) == 0x1000u;
                }
                if (active_5) {
                    std::uint32_t image_5 = 0;
                    if (!packet.texture(108u, image_5, failure, {})) {
                        return false;
                    }
                    if (!bind_material_bank_image(slots_0,
                            images_0,
                            image_5,
                            material::TextureView::native,
                            material::SamplerOverride{},
                            output,
                            indices[5],
                            failure)) {
                        return false;
                    }
                }
                indices[6] = 0xfu;
                bool active_6 = true;
                if (active_6) {
                    std::uint32_t word_6_0 = 0;
                    if (!file_word(packet, 107u, {}, 1u, word_6_0, failure)) {
                        return false;
                    }
                    active_6 = (word_6_0 & 0x2000u) == 0x2000u;
                }
                if (active_6) {
                    std::uint32_t word_6_1 = 0;
                    if (!file_word(packet, 107u, {}, 0u, word_6_1, failure)) {
                        return false;
                    }
                    active_6 = (word_6_1 & 0x2000u) == 0x2000u;
                }
                if (active_6) {
                    std::uint32_t image_6 = 0;
                    if (!packet.texture(109u, image_6, failure, {})) {
                        return false;
                    }
                    if (!bind_material_bank_image(slots_0,
                            images_0,
                            image_6,
                            material::TextureView::native,
                            material::SamplerOverride{},
                            output,
                            indices[6],
                            failure)) {
                        return false;
                    }
                }
                indices[7] = 0xfu;
                bool active_7 = true;
                if (active_7) {
                    std::uint32_t word_7_0 = 0;
                    if (!file_word(packet, 107u, {}, 1u, word_7_0, failure)) {
                        return false;
                    }
                    active_7 = (word_7_0 & 0x2000u) == 0x2000u;
                }
                if (active_7) {
                    std::uint32_t word_7_1 = 0;
                    if (!file_word(packet, 107u, {}, 0u, word_7_1, failure)) {
                        return false;
                    }
                    active_7 = (word_7_1 & 0x74000u) != 0u;
                }
                if (active_7) {
                    std::uint32_t image_7 = 0;
                    if (!packet.texture(110u, image_7, failure, {})) {
                        return false;
                    }
                    if (!bind_material_bank_image(slots_0,
                            images_0,
                            image_7,
                            material::TextureView::native,
                            material::SamplerOverride{},
                            output,
                            indices[7],
                            failure)) {
                        return false;
                    }
                }
                return write_bank(output, "l2_native_roles", 0u, indices, 4u, failure);
            };
            if (!map_0_4()) {
                return false;
            }
            const auto map_0_5 = [&]() -> bool {
                if (raw.gpu.layer_count <= 2u) {
                    return true;
                }
                std::array<std::uint32_t, 1> indices{};
                indices[0] = 0xfu;
                bool active_0 = true;
                if (active_0) {
                    std::uint32_t image_0 = 0;
                    if (!packet.texture(113u, image_0, failure, {})) {
                        return false;
                    }
                    if (!bind_material_bank_image(slots_0,
                            images_0,
                            image_0,
                            material::TextureView::native,
                            material::SamplerOverride{},
                            output,
                            indices[0],
                            failure)) {
                        return false;
                    }
                }
                return write_bank(output, "l2_native_roles", 1u, indices, 4u, failure);
            };
            if (!map_0_5()) {
                return false;
            }
            const auto map_0_6 = [&]() -> bool {
                if (raw.gpu.layer_count <= 3u) {
                    return true;
                }
                std::array<std::uint32_t, 8> indices{};
                indices[0] = 0xfu;
                bool active_0 = true;
                if (active_0) {
                    std::uint32_t word_0_0 = 0;
                    if (!file_word(packet, 118u, {}, 1u, word_0_0, failure)) {
                        return false;
                    }
                    active_0 = (word_0_0 & 0x2000u) == 0x2000u;
                }
                if (active_0) {
                    std::uint32_t word_0_1 = 0;
                    if (!file_word(packet, 118u, {}, 0u, word_0_1, failure)) {
                        return false;
                    }
                    active_0 = (word_0_1 & 0x80u) == 0x80u;
                }
                if (active_0) {
                    std::uint32_t image_0 = 0;
                    if (!packet.texture(119u, image_0, failure, {})) {
                        return false;
                    }
                    if (!bind_material_bank_image(slots_0,
                            images_0,
                            image_0,
                            material::TextureView::native,
                            material::SamplerOverride{},
                            output,
                            indices[0],
                            failure)) {
                        return false;
                    }
                }
                indices[1] = 0xfu;
                bool active_1 = true;
                if (active_1) {
                    std::uint32_t word_1_0 = 0;
                    if (!file_word(packet, 118u, {}, 1u, word_1_0, failure)) {
                        return false;
                    }
                    active_1 = (word_1_0 & 0x2000u) == 0x2000u;
                }
                if (active_1) {
                    std::uint32_t word_1_1 = 0;
                    if (!file_word(packet, 118u, {}, 0u, word_1_1, failure)) {
                        return false;
                    }
                    active_1 = (word_1_1 & 0x100u) == 0x100u;
                }
                if (active_1) {
                    std::uint32_t image_1 = 0;
                    if (!packet.texture(120u, image_1, failure, {})) {
                        return false;
                    }
                    if (!bind_material_bank_image(slots_0,
                            images_0,
                            image_1,
                            material::TextureView::native,
                            material::SamplerOverride{},
                            output,
                            indices[1],
                            failure)) {
                        return false;
                    }
                }
                indices[2] = 0xfu;
                bool active_2 = true;
                if (active_2) {
                    std::uint32_t word_2_0 = 0;
                    if (!file_word(packet, 118u, {}, 1u, word_2_0, failure)) {
                        return false;
                    }
                    active_2 = (word_2_0 & 0x2000u) == 0x2000u;
                }
                if (active_2) {
                    std::uint32_t word_2_1 = 0;
                    if (!file_word(packet, 118u, {}, 0u, word_2_1, failure)) {
                        return false;
                    }
                    active_2 = (word_2_1 & 0x200u) == 0x200u;
                }
                if (active_2) {
                    std::uint32_t image_2 = 0;
                    if (!packet.texture(121u, image_2, failure, {})) {
                        return false;
                    }
                    if (!bind_material_bank_image(slots_0,
                            images_0,
                            image_2,
                            material::TextureView::native,
                            material::SamplerOverride{},
                            output,
                            indices[2],
                            failure)) {
                        return false;
                    }
                }
                indices[3] = 0xfu;
                bool active_3 = true;
                if (active_3) {
                    std::uint32_t word_3_0 = 0;
                    if (!file_word(packet, 118u, {}, 1u, word_3_0, failure)) {
                        return false;
                    }
                    active_3 = (word_3_0 & 0x2000u) == 0x2000u;
                }
                if (active_3) {
                    std::uint32_t word_3_1 = 0;
                    if (!file_word(packet, 118u, {}, 0u, word_3_1, failure)) {
                        return false;
                    }
                    active_3 = (word_3_1 & 0x400u) == 0x400u;
                }
                if (active_3) {
                    std::uint32_t image_3 = 0;
                    if (!packet.texture(122u, image_3, failure, {})) {
                        return false;
                    }
                    if (!bind_material_bank_image(slots_0,
                            images_0,
                            image_3,
                            material::TextureView::native,
                            material::SamplerOverride{},
                            output,
                            indices[3],
                            failure)) {
                        return false;
                    }
                }
                indices[4] = 0xfu;
                bool active_4 = true;
                if (active_4) {
                    std::uint32_t word_4_0 = 0;
                    if (!file_word(packet, 118u, {}, 1u, word_4_0, failure)) {
                        return false;
                    }
                    active_4 = (word_4_0 & 0x2000u) == 0x2000u;
                }
                if (active_4) {
                    std::uint32_t word_4_1 = 0;
                    if (!file_word(packet, 118u, {}, 0u, word_4_1, failure)) {
                        return false;
                    }
                    active_4 = (word_4_1 & 0x800u) == 0x800u;
                }
                if (active_4) {
                    std::uint32_t image_4 = 0;
                    if (!packet.texture(123u, image_4, failure, {})) {
                        return false;
                    }
                    if (!bind_material_bank_image(slots_0,
                            images_0,
                            image_4,
                            material::TextureView::native,
                            material::SamplerOverride{},
                            output,
                            indices[4],
                            failure)) {
                        return false;
                    }
                }
                indices[5] = 0xfu;
                bool active_5 = true;
                if (active_5) {
                    std::uint32_t word_5_0 = 0;
                    if (!file_word(packet, 118u, {}, 1u, word_5_0, failure)) {
                        return false;
                    }
                    active_5 = (word_5_0 & 0x2000u) == 0x2000u;
                }
                if (active_5) {
                    std::uint32_t word_5_1 = 0;
                    if (!file_word(packet, 118u, {}, 0u, word_5_1, failure)) {
                        return false;
                    }
                    active_5 = (word_5_1 & 0x1000u) == 0x1000u;
                }
                if (active_5) {
                    std::uint32_t image_5 = 0;
                    if (!packet.texture(124u, image_5, failure, {})) {
                        return false;
                    }
                    if (!bind_material_bank_image(slots_0,
                            images_0,
                            image_5,
                            material::TextureView::native,
                            material::SamplerOverride{},
                            output,
                            indices[5],
                            failure)) {
                        return false;
                    }
                }
                indices[6] = 0xfu;
                bool active_6 = true;
                if (active_6) {
                    std::uint32_t word_6_0 = 0;
                    if (!file_word(packet, 118u, {}, 1u, word_6_0, failure)) {
                        return false;
                    }
                    active_6 = (word_6_0 & 0x2000u) == 0x2000u;
                }
                if (active_6) {
                    std::uint32_t word_6_1 = 0;
                    if (!file_word(packet, 118u, {}, 0u, word_6_1, failure)) {
                        return false;
                    }
                    active_6 = (word_6_1 & 0x2000u) == 0x2000u;
                }
                if (active_6) {
                    std::uint32_t image_6 = 0;
                    if (!packet.texture(125u, image_6, failure, {})) {
                        return false;
                    }
                    if (!bind_material_bank_image(slots_0,
                            images_0,
                            image_6,
                            material::TextureView::native,
                            material::SamplerOverride{},
                            output,
                            indices[6],
                            failure)) {
                        return false;
                    }
                }
                indices[7] = 0xfu;
                bool active_7 = true;
                if (active_7) {
                    std::uint32_t word_7_0 = 0;
                    if (!file_word(packet, 118u, {}, 1u, word_7_0, failure)) {
                        return false;
                    }
                    active_7 = (word_7_0 & 0x2000u) == 0x2000u;
                }
                if (active_7) {
                    std::uint32_t word_7_1 = 0;
                    if (!file_word(packet, 118u, {}, 0u, word_7_1, failure)) {
                        return false;
                    }
                    active_7 = (word_7_1 & 0x74000u) != 0u;
                }
                if (active_7) {
                    std::uint32_t image_7 = 0;
                    if (!packet.texture(126u, image_7, failure, {})) {
                        return false;
                    }
                    if (!bind_material_bank_image(slots_0,
                            images_0,
                            image_7,
                            material::TextureView::native,
                            material::SamplerOverride{},
                            output,
                            indices[7],
                            failure)) {
                        return false;
                    }
                }
                return write_bank(output, "l3_native_roles", 0u, indices, 4u, failure);
            };
            if (!map_0_6()) {
                return false;
            }
            const auto map_0_7 = [&]() -> bool {
                if (raw.gpu.layer_count <= 3u) {
                    return true;
                }
                std::array<std::uint32_t, 1> indices{};
                indices[0] = 0xfu;
                bool active_0 = true;
                if (active_0) {
                    std::uint32_t image_0 = 0;
                    if (!packet.texture(129u, image_0, failure, {})) {
                        return false;
                    }
                    if (!bind_material_bank_image(slots_0,
                            images_0,
                            image_0,
                            material::TextureView::native,
                            material::SamplerOverride{},
                            output,
                            indices[0],
                            failure)) {
                        return false;
                    }
                }
                return write_bank(output, "l3_native_roles", 1u, indices, 4u, failure);
            };
            if (!map_0_7()) {
                return false;
            }
            return true;
        }
        bool banks_5(const material_evidence::MaterialSnapshot &raw,
            const MaterialPacket &packet,
            NativeMaterialBindings &output,
            MaterialError &failure) {
            const std::array<std::string, 11> slots_0 = {
                "bank0", "bank1", "bank2", "bank3", "bank4", "bank5", "bank6", "bank7", "bank8", "bank9", "bank10"};
            std::vector<std::uint32_t> images_0;
            const auto map_0_0 = [&]() -> bool {
                if (raw.gpu.layer_count <= 0u) {
                    return true;
                }
                std::array<std::uint32_t, 4> indices{};
                indices[0] = 0xfu;
                bool active_0 = true;
                if (active_0) {
                    std::uint32_t image_0 = 0;
                    if (!packet.texture(81u, image_0, failure, {})) {
                        return false;
                    }
                    if (!bind_material_bank_image(slots_0,
                            images_0,
                            image_0,
                            material::TextureView::native,
                            material::SamplerOverride{},
                            output,
                            indices[0],
                            failure)) {
                        return false;
                    }
                }
                indices[1] = 0xfu;
                bool active_1 = true;
                if (active_1) {
                    std::uint32_t word_1_0 = 0;
                    if (!file_word(packet, 85u, {}, 1u, word_1_0, failure)) {
                        return false;
                    }
                    active_1 = (word_1_0 & 0x2000u) == 0x2000u;
                }
                if (active_1) {
                    std::uint32_t word_1_1 = 0;
                    if (!file_word(packet, 85u, {}, 0u, word_1_1, failure)) {
                        return false;
                    }
                    active_1 = (word_1_1 & 0x80u) == 0x80u;
                }
                if (active_1) {
                    std::uint32_t image_1 = 0;
                    if (!packet.texture(71u, image_1, failure, {})) {
                        return false;
                    }
                    if (!bind_material_bank_image(slots_0,
                            images_0,
                            image_1,
                            material::TextureView::native,
                            material::SamplerOverride{},
                            output,
                            indices[1],
                            failure)) {
                        return false;
                    }
                }
                indices[2] = 0xfu;
                bool active_2 = true;
                if (active_2) {
                    std::uint32_t word_2_0 = 0;
                    if (!file_word(packet, 85u, {}, 1u, word_2_0, failure)) {
                        return false;
                    }
                    active_2 = (word_2_0 & 0x2000u) == 0x2000u;
                }
                if (active_2) {
                    std::uint32_t word_2_1 = 0;
                    if (!file_word(packet, 85u, {}, 0u, word_2_1, failure)) {
                        return false;
                    }
                    active_2 = (word_2_1 & 0x100u) == 0x100u;
                }
                if (active_2) {
                    std::uint32_t image_2 = 0;
                    if (!packet.texture(72u, image_2, failure, {})) {
                        return false;
                    }
                    if (!bind_material_bank_image(slots_0,
                            images_0,
                            image_2,
                            material::TextureView::native,
                            material::SamplerOverride{},
                            output,
                            indices[2],
                            failure)) {
                        return false;
                    }
                }
                indices[3] = 0xfu;
                bool active_3 = true;
                if (active_3) {
                    std::uint32_t word_3_0 = 0;
                    if (!file_word(packet, 85u, {}, 1u, word_3_0, failure)) {
                        return false;
                    }
                    active_3 = (word_3_0 & 0x2000u) == 0x2000u;
                }
                if (active_3) {
                    std::uint32_t word_3_1 = 0;
                    if (!file_word(packet, 85u, {}, 0u, word_3_1, failure)) {
                        return false;
                    }
                    active_3 = (word_3_1 & 0x7c000u) != 0u;
                }
                if (active_3) {
                    std::uint32_t image_3 = 0;
                    if (!packet.texture(78u, image_3, failure, {})) {
                        return false;
                    }
                    if (!bind_material_bank_image(slots_0,
                            images_0,
                            image_3,
                            material::TextureView::native,
                            material::SamplerOverride{},
                            output,
                            indices[3],
                            failure)) {
                        return false;
                    }
                }
                return write_bank(output, "l0_map0", 0u, indices, {}, failure);
            };
            if (!map_0_0()) {
                return false;
            }
            const auto map_0_1 = [&]() -> bool {
                if (raw.gpu.layer_count <= 0u) {
                    return true;
                }
                std::array<std::uint32_t, 3> indices{};
                indices[0] = 0xfu;
                bool active_0 = true;
                if (active_0) {
                    std::uint32_t word_0_0 = 0;
                    if (!file_word(packet, 85u, {}, 1u, word_0_0, failure)) {
                        return false;
                    }
                    active_0 = (word_0_0 & 0x2000u) == 0x2000u;
                }
                if (active_0) {
                    std::uint32_t word_0_1 = 0;
                    if (!file_word(packet, 85u, {}, 1u, word_0_1, failure)) {
                        return false;
                    }
                    active_0 = (word_0_1 & 0x80u) == 0x80u;
                }
                if (active_0) {
                    std::uint32_t image_0 = 0;
                    if (!packet.texture(80u, image_0, failure, {})) {
                        return false;
                    }
                    if (!bind_material_bank_image(slots_0,
                            images_0,
                            image_0,
                            material::TextureView::native,
                            material::SamplerOverride{},
                            output,
                            indices[0],
                            failure)) {
                        return false;
                    }
                }
                indices[1] = 0xfu;
                bool active_1 = true;
                if (active_1) {
                    std::uint32_t word_1_0 = 0;
                    if (!file_word(packet, 85u, {}, 1u, word_1_0, failure)) {
                        return false;
                    }
                    active_1 = (word_1_0 & 0x2000u) == 0x2000u;
                }
                if (active_1) {
                    std::uint32_t word_1_1 = 0;
                    if (!file_word(packet, 85u, {}, 0u, word_1_1, failure)) {
                        return false;
                    }
                    active_1 = (word_1_1 & 0x400u) == 0x400u;
                }
                if (active_1) {
                    std::uint32_t image_1 = 0;
                    if (!packet.texture(74u, image_1, failure, {})) {
                        return false;
                    }
                    if (!bind_material_bank_image(slots_0,
                            images_0,
                            image_1,
                            material::TextureView::native,
                            material::SamplerOverride{},
                            output,
                            indices[1],
                            failure)) {
                        return false;
                    }
                }
                indices[2] = 0xfu;
                bool active_2 = true;
                if (active_2) {
                    std::uint32_t word_2_0 = 0;
                    if (!file_word(packet, 85u, {}, 1u, word_2_0, failure)) {
                        return false;
                    }
                    active_2 = (word_2_0 & 0x2000u) == 0x2000u;
                }
                if (active_2) {
                    std::uint32_t word_2_1 = 0;
                    if (!file_word(packet, 85u, {}, 0u, word_2_1, failure)) {
                        return false;
                    }
                    active_2 = (word_2_1 & 0x800u) == 0x800u;
                }
                if (active_2) {
                    std::uint32_t image_2 = 0;
                    if (!packet.texture(75u, image_2, failure, {})) {
                        return false;
                    }
                    if (!bind_material_bank_image(slots_0,
                            images_0,
                            image_2,
                            material::TextureView::native,
                            material::SamplerOverride{},
                            output,
                            indices[2],
                            failure)) {
                        return false;
                    }
                }
                return write_bank(output, "l0_map1", 0u, indices, {}, failure);
            };
            if (!map_0_1()) {
                return false;
            }
            const auto map_0_2 = [&]() -> bool {
                if (raw.gpu.layer_count <= 1u) {
                    return true;
                }
                std::array<std::uint32_t, 4> indices{};
                indices[0] = 0xfu;
                bool active_0 = true;
                if (active_0) {
                    std::uint32_t image_0 = 0;
                    if (!packet.texture(97u, image_0, failure, {})) {
                        return false;
                    }
                    if (!bind_material_bank_image(slots_0,
                            images_0,
                            image_0,
                            material::TextureView::native,
                            material::SamplerOverride{},
                            output,
                            indices[0],
                            failure)) {
                        return false;
                    }
                }
                indices[1] = 0xfu;
                bool active_1 = true;
                if (active_1) {
                    std::uint32_t word_1_0 = 0;
                    if (!file_word(packet, 96u, {}, 1u, word_1_0, failure)) {
                        return false;
                    }
                    active_1 = (word_1_0 & 0x2000u) == 0x2000u;
                }
                if (active_1) {
                    std::uint32_t word_1_1 = 0;
                    if (!file_word(packet, 96u, {}, 0u, word_1_1, failure)) {
                        return false;
                    }
                    active_1 = (word_1_1 & 0x80u) == 0x80u;
                }
                if (active_1) {
                    std::uint32_t image_1 = 0;
                    if (!packet.texture(87u, image_1, failure, {})) {
                        return false;
                    }
                    if (!bind_material_bank_image(slots_0,
                            images_0,
                            image_1,
                            material::TextureView::native,
                            material::SamplerOverride{},
                            output,
                            indices[1],
                            failure)) {
                        return false;
                    }
                }
                indices[2] = 0xfu;
                bool active_2 = true;
                if (active_2) {
                    std::uint32_t word_2_0 = 0;
                    if (!file_word(packet, 96u, {}, 1u, word_2_0, failure)) {
                        return false;
                    }
                    active_2 = (word_2_0 & 0x2000u) == 0x2000u;
                }
                if (active_2) {
                    std::uint32_t word_2_1 = 0;
                    if (!file_word(packet, 96u, {}, 0u, word_2_1, failure)) {
                        return false;
                    }
                    active_2 = (word_2_1 & 0x100u) == 0x100u;
                }
                if (active_2) {
                    std::uint32_t image_2 = 0;
                    if (!packet.texture(88u, image_2, failure, {})) {
                        return false;
                    }
                    if (!bind_material_bank_image(slots_0,
                            images_0,
                            image_2,
                            material::TextureView::native,
                            material::SamplerOverride{},
                            output,
                            indices[2],
                            failure)) {
                        return false;
                    }
                }
                indices[3] = 0xfu;
                bool active_3 = true;
                if (active_3) {
                    std::uint32_t word_3_0 = 0;
                    if (!file_word(packet, 96u, {}, 1u, word_3_0, failure)) {
                        return false;
                    }
                    active_3 = (word_3_0 & 0x2000u) == 0x2000u;
                }
                if (active_3) {
                    std::uint32_t word_3_1 = 0;
                    if (!file_word(packet, 96u, {}, 0u, word_3_1, failure)) {
                        return false;
                    }
                    active_3 = (word_3_1 & 0x7c000u) != 0u;
                }
                if (active_3) {
                    std::uint32_t image_3 = 0;
                    if (!packet.texture(94u, image_3, failure, {})) {
                        return false;
                    }
                    if (!bind_material_bank_image(slots_0,
                            images_0,
                            image_3,
                            material::TextureView::native,
                            material::SamplerOverride{},
                            output,
                            indices[3],
                            failure)) {
                        return false;
                    }
                }
                return write_bank(output, "l1_map0", 0u, indices, {}, failure);
            };
            if (!map_0_2()) {
                return false;
            }
            const auto map_0_3 = [&]() -> bool {
                if (raw.gpu.layer_count <= 1u) {
                    return true;
                }
                std::array<std::uint32_t, 3> indices{};
                indices[0] = 0xfu;
                bool active_0 = true;
                if (active_0) {
                    std::uint32_t word_0_0 = 0;
                    if (!file_word(packet, 96u, {}, 1u, word_0_0, failure)) {
                        return false;
                    }
                    active_0 = (word_0_0 & 0x2000u) == 0x2000u;
                }
                if (active_0) {
                    std::uint32_t word_0_1 = 0;
                    if (!file_word(packet, 96u, {}, 1u, word_0_1, failure)) {
                        return false;
                    }
                    active_0 = (word_0_1 & 0x80u) == 0x80u;
                }
                if (active_0) {
                    std::uint32_t image_0 = 0;
                    if (!packet.texture(96u, image_0, failure, {})) {
                        return false;
                    }
                    if (!bind_material_bank_image(slots_0,
                            images_0,
                            image_0,
                            material::TextureView::native,
                            material::SamplerOverride{},
                            output,
                            indices[0],
                            failure)) {
                        return false;
                    }
                }
                indices[1] = 0xfu;
                bool active_1 = true;
                if (active_1) {
                    std::uint32_t word_1_0 = 0;
                    if (!file_word(packet, 96u, {}, 1u, word_1_0, failure)) {
                        return false;
                    }
                    active_1 = (word_1_0 & 0x2000u) == 0x2000u;
                }
                if (active_1) {
                    std::uint32_t word_1_1 = 0;
                    if (!file_word(packet, 96u, {}, 0u, word_1_1, failure)) {
                        return false;
                    }
                    active_1 = (word_1_1 & 0x400u) == 0x400u;
                }
                if (active_1) {
                    std::uint32_t image_1 = 0;
                    if (!packet.texture(90u, image_1, failure, {})) {
                        return false;
                    }
                    if (!bind_material_bank_image(slots_0,
                            images_0,
                            image_1,
                            material::TextureView::native,
                            material::SamplerOverride{},
                            output,
                            indices[1],
                            failure)) {
                        return false;
                    }
                }
                indices[2] = 0xfu;
                bool active_2 = true;
                if (active_2) {
                    std::uint32_t word_2_0 = 0;
                    if (!file_word(packet, 96u, {}, 1u, word_2_0, failure)) {
                        return false;
                    }
                    active_2 = (word_2_0 & 0x2000u) == 0x2000u;
                }
                if (active_2) {
                    std::uint32_t word_2_1 = 0;
                    if (!file_word(packet, 96u, {}, 0u, word_2_1, failure)) {
                        return false;
                    }
                    active_2 = (word_2_1 & 0x800u) == 0x800u;
                }
                if (active_2) {
                    std::uint32_t image_2 = 0;
                    if (!packet.texture(91u, image_2, failure, {})) {
                        return false;
                    }
                    if (!bind_material_bank_image(slots_0,
                            images_0,
                            image_2,
                            material::TextureView::native,
                            material::SamplerOverride{},
                            output,
                            indices[2],
                            failure)) {
                        return false;
                    }
                }
                return write_bank(output, "l1_map1", 0u, indices, {}, failure);
            };
            if (!map_0_3()) {
                return false;
            }
            const auto map_0_4 = [&]() -> bool {
                if (raw.gpu.layer_count <= 2u) {
                    return true;
                }
                std::array<std::uint32_t, 4> indices{};
                indices[0] = 0xfu;
                bool active_0 = true;
                if (active_0) {
                    std::uint32_t image_0 = 0;
                    if (!packet.texture(113u, image_0, failure, {})) {
                        return false;
                    }
                    if (!bind_material_bank_image(slots_0,
                            images_0,
                            image_0,
                            material::TextureView::native,
                            material::SamplerOverride{},
                            output,
                            indices[0],
                            failure)) {
                        return false;
                    }
                }
                indices[1] = 0xfu;
                bool active_1 = true;
                if (active_1) {
                    std::uint32_t word_1_0 = 0;
                    if (!file_word(packet, 107u, {}, 1u, word_1_0, failure)) {
                        return false;
                    }
                    active_1 = (word_1_0 & 0x2000u) == 0x2000u;
                }
                if (active_1) {
                    std::uint32_t word_1_1 = 0;
                    if (!file_word(packet, 107u, {}, 0u, word_1_1, failure)) {
                        return false;
                    }
                    active_1 = (word_1_1 & 0x80u) == 0x80u;
                }
                if (active_1) {
                    std::uint32_t image_1 = 0;
                    if (!packet.texture(103u, image_1, failure, {})) {
                        return false;
                    }
                    if (!bind_material_bank_image(slots_0,
                            images_0,
                            image_1,
                            material::TextureView::native,
                            material::SamplerOverride{},
                            output,
                            indices[1],
                            failure)) {
                        return false;
                    }
                }
                indices[2] = 0xfu;
                bool active_2 = true;
                if (active_2) {
                    std::uint32_t word_2_0 = 0;
                    if (!file_word(packet, 107u, {}, 1u, word_2_0, failure)) {
                        return false;
                    }
                    active_2 = (word_2_0 & 0x2000u) == 0x2000u;
                }
                if (active_2) {
                    std::uint32_t word_2_1 = 0;
                    if (!file_word(packet, 107u, {}, 0u, word_2_1, failure)) {
                        return false;
                    }
                    active_2 = (word_2_1 & 0x100u) == 0x100u;
                }
                if (active_2) {
                    std::uint32_t image_2 = 0;
                    if (!packet.texture(104u, image_2, failure, {})) {
                        return false;
                    }
                    if (!bind_material_bank_image(slots_0,
                            images_0,
                            image_2,
                            material::TextureView::native,
                            material::SamplerOverride{},
                            output,
                            indices[2],
                            failure)) {
                        return false;
                    }
                }
                indices[3] = 0xfu;
                bool active_3 = true;
                if (active_3) {
                    std::uint32_t word_3_0 = 0;
                    if (!file_word(packet, 107u, {}, 1u, word_3_0, failure)) {
                        return false;
                    }
                    active_3 = (word_3_0 & 0x2000u) == 0x2000u;
                }
                if (active_3) {
                    std::uint32_t word_3_1 = 0;
                    if (!file_word(packet, 107u, {}, 0u, word_3_1, failure)) {
                        return false;
                    }
                    active_3 = (word_3_1 & 0x7c000u) != 0u;
                }
                if (active_3) {
                    std::uint32_t image_3 = 0;
                    if (!packet.texture(110u, image_3, failure, {})) {
                        return false;
                    }
                    if (!bind_material_bank_image(slots_0,
                            images_0,
                            image_3,
                            material::TextureView::native,
                            material::SamplerOverride{},
                            output,
                            indices[3],
                            failure)) {
                        return false;
                    }
                }
                return write_bank(output, "l2_map0", 0u, indices, {}, failure);
            };
            if (!map_0_4()) {
                return false;
            }
            const auto map_0_5 = [&]() -> bool {
                if (raw.gpu.layer_count <= 2u) {
                    return true;
                }
                std::array<std::uint32_t, 3> indices{};
                indices[0] = 0xfu;
                bool active_0 = true;
                if (active_0) {
                    std::uint32_t word_0_0 = 0;
                    if (!file_word(packet, 107u, {}, 1u, word_0_0, failure)) {
                        return false;
                    }
                    active_0 = (word_0_0 & 0x2000u) == 0x2000u;
                }
                if (active_0) {
                    std::uint32_t word_0_1 = 0;
                    if (!file_word(packet, 107u, {}, 1u, word_0_1, failure)) {
                        return false;
                    }
                    active_0 = (word_0_1 & 0x80u) == 0x80u;
                }
                if (active_0) {
                    std::uint32_t image_0 = 0;
                    if (!packet.texture(112u, image_0, failure, {})) {
                        return false;
                    }
                    if (!bind_material_bank_image(slots_0,
                            images_0,
                            image_0,
                            material::TextureView::native,
                            material::SamplerOverride{},
                            output,
                            indices[0],
                            failure)) {
                        return false;
                    }
                }
                indices[1] = 0xfu;
                bool active_1 = true;
                if (active_1) {
                    std::uint32_t word_1_0 = 0;
                    if (!file_word(packet, 107u, {}, 1u, word_1_0, failure)) {
                        return false;
                    }
                    active_1 = (word_1_0 & 0x2000u) == 0x2000u;
                }
                if (active_1) {
                    std::uint32_t word_1_1 = 0;
                    if (!file_word(packet, 107u, {}, 0u, word_1_1, failure)) {
                        return false;
                    }
                    active_1 = (word_1_1 & 0x400u) == 0x400u;
                }
                if (active_1) {
                    std::uint32_t image_1 = 0;
                    if (!packet.texture(106u, image_1, failure, {})) {
                        return false;
                    }
                    if (!bind_material_bank_image(slots_0,
                            images_0,
                            image_1,
                            material::TextureView::native,
                            material::SamplerOverride{},
                            output,
                            indices[1],
                            failure)) {
                        return false;
                    }
                }
                indices[2] = 0xfu;
                bool active_2 = true;
                if (active_2) {
                    std::uint32_t word_2_0 = 0;
                    if (!file_word(packet, 107u, {}, 1u, word_2_0, failure)) {
                        return false;
                    }
                    active_2 = (word_2_0 & 0x2000u) == 0x2000u;
                }
                if (active_2) {
                    std::uint32_t word_2_1 = 0;
                    if (!file_word(packet, 107u, {}, 0u, word_2_1, failure)) {
                        return false;
                    }
                    active_2 = (word_2_1 & 0x800u) == 0x800u;
                }
                if (active_2) {
                    std::uint32_t image_2 = 0;
                    if (!packet.texture(107u, image_2, failure, {})) {
                        return false;
                    }
                    if (!bind_material_bank_image(slots_0,
                            images_0,
                            image_2,
                            material::TextureView::native,
                            material::SamplerOverride{},
                            output,
                            indices[2],
                            failure)) {
                        return false;
                    }
                }
                return write_bank(output, "l2_map1", 0u, indices, {}, failure);
            };
            if (!map_0_5()) {
                return false;
            }
            return true;
        }
        bool banks_6(const material_evidence::MaterialSnapshot &,
            const MaterialPacket &packet,
            NativeMaterialBindings &output,
            MaterialError &failure) {
            const std::array<std::string, 8> slots_0 = {
                "bank0", "bank1", "bank2", "bank3", "bank4", "bank5", "bank6", "bank7"};
            std::vector<std::uint32_t> images_0;
            const auto map_0_0 = [&]() -> bool {
                std::array<std::uint32_t, 4> indices{};
                indices[0] = 0xfu;
                bool active_0 = true;
                if (active_0) {
                    std::uint32_t image_0 = 0;
                    if (!packet.texture(81u, image_0, failure, {})) {
                        return false;
                    }
                    if (!bind_material_bank_image(slots_0,
                            images_0,
                            image_0,
                            material::TextureView::native,
                            material::SamplerOverride{},
                            output,
                            indices[0],
                            failure)) {
                        return false;
                    }
                }
                indices[1] = 0xfu;
                bool active_1 = true;
                if (active_1) {
                    std::uint32_t word_1_0 = 0;
                    if (!file_word(packet, 85u, {}, 0u, word_1_0, failure)) {
                        return false;
                    }
                    active_1 = (word_1_0 & 0x80u) == 0x80u;
                }
                if (active_1) {
                    std::uint32_t image_1 = 0;
                    if (!packet.texture(71u, image_1, failure, {})) {
                        return false;
                    }
                    if (!bind_material_bank_image(slots_0,
                            images_0,
                            image_1,
                            material::TextureView::native,
                            material::SamplerOverride{},
                            output,
                            indices[1],
                            failure)) {
                        return false;
                    }
                }
                indices[2] = 0xfu;
                bool active_2 = true;
                if (active_2) {
                    std::uint32_t word_2_0 = 0;
                    if (!file_word(packet, 85u, {}, 0u, word_2_0, failure)) {
                        return false;
                    }
                    active_2 = (word_2_0 & 0x100u) == 0x100u;
                }
                if (active_2) {
                    std::uint32_t image_2 = 0;
                    if (!packet.texture(72u, image_2, failure, {})) {
                        return false;
                    }
                    if (!bind_material_bank_image(slots_0,
                            images_0,
                            image_2,
                            material::TextureView::native,
                            material::SamplerOverride{},
                            output,
                            indices[2],
                            failure)) {
                        return false;
                    }
                }
                indices[3] = 0xfu;
                bool active_3 = true;
                if (active_3) {
                    std::uint32_t image_3 = 0;
                    if (!packet.texture(77u, image_3, failure, {})) {
                        return false;
                    }
                    if (!bind_material_bank_image(slots_0,
                            images_0,
                            image_3,
                            material::TextureView::native,
                            material::SamplerOverride{},
                            output,
                            indices[3],
                            failure)) {
                        return false;
                    }
                }
                return write_bank(output, "role_map0", 0u, indices, {}, failure);
            };
            if (!map_0_0()) {
                return false;
            }
            const auto map_0_1 = [&]() -> bool {
                std::array<std::uint32_t, 3> indices{};
                indices[0] = 0xfu;
                bool active_0 = true;
                if (active_0) {
                    std::uint32_t word_0_0 = 0;
                    if (!file_word(packet, 85u, {}, 0u, word_0_0, failure)) {
                        return false;
                    }
                    active_0 = (word_0_0 & 0x74000u) != 0u;
                }
                if (active_0) {
                    std::uint32_t image_0 = 0;
                    if (!packet.texture(78u, image_0, failure, {})) {
                        return false;
                    }
                    if (!bind_material_bank_image(slots_0,
                            images_0,
                            image_0,
                            material::TextureView::native,
                            material::SamplerOverride{},
                            output,
                            indices[0],
                            failure)) {
                        return false;
                    }
                }
                indices[1] = 0xfu;
                bool active_1 = true;
                if (active_1) {
                    std::uint32_t word_1_0 = 0;
                    if (!file_word(packet, 85u, {}, 0u, word_1_0, failure)) {
                        return false;
                    }
                    active_1 = (word_1_0 & 0x200u) == 0x200u;
                }
                if (active_1) {
                    std::uint32_t image_1 = 0;
                    if (!packet.texture(73u, image_1, failure, {})) {
                        return false;
                    }
                    if (!bind_material_bank_image(slots_0,
                            images_0,
                            image_1,
                            material::TextureView::native,
                            material::SamplerOverride{},
                            output,
                            indices[1],
                            failure)) {
                        return false;
                    }
                }
                indices[2] = 0xfu;
                bool active_2 = true;
                if (active_2) {
                    std::uint32_t word_2_0 = 0;
                    if (!file_word(packet, 8u, {}, 1u, word_2_0, failure)) {
                        return false;
                    }
                    active_2 = (word_2_0 & 0x6u) == 0x6u;
                }
                if (active_2) {
                    std::uint32_t word_2_1 = 0;
                    if (!file_word(packet, 36u, {}, 0u, word_2_1, failure)) {
                        return false;
                    }
                    active_2 =
                        (std::isfinite(std::bit_cast<float>(word_2_1)) && std::bit_cast<float>(word_2_1) >= 0.0f);
                }
                if (active_2) {
                    std::uint32_t image_2 = 0;
                    if (!packet.texture(5u, image_2, failure, {})) {
                        return false;
                    }
                    if (!bind_material_bank_image(slots_0,
                            images_0,
                            image_2,
                            material::TextureView::native,
                            material::SamplerOverride{},
                            output,
                            indices[2],
                            failure)) {
                        return false;
                    }
                }
                return write_bank(output, "role_map1", 0u, indices, {}, failure);
            };
            if (!map_0_1()) {
                return false;
            }
            return true;
        }
        bool banks_7(const material_evidence::MaterialSnapshot &raw,
            const MaterialPacket &packet,
            NativeMaterialBindings &output,
            MaterialError &failure) {
            const std::array<std::string, 11> slots_0 = {
                "bank0", "bank1", "bank2", "bank3", "bank4", "bank5", "bank6", "bank7", "bank8", "bank9", "bank10"};
            std::vector<std::uint32_t> images_0;
            const auto map_0_0 = [&]() -> bool {
                if (raw.gpu.layer_count <= 0u) {
                    return true;
                }
                std::array<std::uint32_t, 5> indices{};
                indices[0] = 0xfu;
                bool active_0 = true;
                if (active_0) {
                    std::uint32_t image_0 = 0;
                    if (!packet.texture(81u, image_0, failure, {})) {
                        return false;
                    }
                    if (!bind_material_bank_image(slots_0,
                            images_0,
                            image_0,
                            material::TextureView::native,
                            material::SamplerOverride{},
                            output,
                            indices[0],
                            failure)) {
                        return false;
                    }
                }
                indices[1] = 0xfu;
                bool active_1 = true;
                if (active_1) {
                    std::uint32_t word_1_0 = 0;
                    if (!file_word(packet, 85u, {}, 1u, word_1_0, failure)) {
                        return false;
                    }
                    active_1 = (word_1_0 & 0x2000u) == 0x2000u;
                }
                if (active_1) {
                    std::uint32_t word_1_1 = 0;
                    if (!file_word(packet, 85u, {}, 0u, word_1_1, failure)) {
                        return false;
                    }
                    active_1 = (word_1_1 & 0x80u) == 0x80u;
                }
                if (active_1) {
                    std::uint32_t image_1 = 0;
                    if (!packet.texture(71u, image_1, failure, {})) {
                        return false;
                    }
                    if (!bind_material_bank_image(slots_0,
                            images_0,
                            image_1,
                            material::TextureView::native,
                            material::SamplerOverride{},
                            output,
                            indices[1],
                            failure)) {
                        return false;
                    }
                }
                indices[2] = 0xfu;
                bool active_2 = true;
                if (active_2) {
                    std::uint32_t word_2_0 = 0;
                    if (!file_word(packet, 85u, {}, 1u, word_2_0, failure)) {
                        return false;
                    }
                    active_2 = (word_2_0 & 0x2000u) == 0x2000u;
                }
                if (active_2) {
                    std::uint32_t image_2 = 0;
                    if (!packet.texture(72u, image_2, failure, {})) {
                        return false;
                    }
                    if (!bind_material_bank_image(slots_0,
                            images_0,
                            image_2,
                            material::TextureView::native,
                            material::SamplerOverride{},
                            output,
                            indices[2],
                            failure)) {
                        return false;
                    }
                }
                indices[3] = 0xfu;
                bool active_3 = true;
                if (active_3) {
                    std::uint32_t word_3_0 = 0;
                    if (!file_word(packet, 85u, {}, 1u, word_3_0, failure)) {
                        return false;
                    }
                    active_3 = (word_3_0 & 0x2000u) == 0x2000u;
                }
                if (active_3) {
                    std::uint32_t word_3_1 = 0;
                    if (!file_word(packet, 85u, {}, 0u, word_3_1, failure)) {
                        return false;
                    }
                    active_3 = (word_3_1 & 0x800u) == 0x800u;
                }
                if (active_3) {
                    std::uint32_t image_3 = 0;
                    if (!packet.texture(75u, image_3, failure, {})) {
                        return false;
                    }
                    if (!bind_material_bank_image(slots_0,
                            images_0,
                            image_3,
                            material::TextureView::native,
                            material::SamplerOverride{},
                            output,
                            indices[3],
                            failure)) {
                        return false;
                    }
                }
                indices[4] = 0xfu;
                bool active_4 = true;
                if (active_4) {
                    std::uint32_t word_4_0 = 0;
                    if (!file_word(packet, 85u, {}, 1u, word_4_0, failure)) {
                        return false;
                    }
                    active_4 = (word_4_0 & 0x2000u) == 0x2000u;
                }
                if (active_4) {
                    std::uint32_t word_4_1 = 0;
                    if (!file_word(packet, 85u, {}, 0u, word_4_1, failure)) {
                        return false;
                    }
                    active_4 = (word_4_1 & 0x74000u) != 0u;
                }
                if (active_4) {
                    std::uint32_t image_4 = 0;
                    if (!packet.texture(78u, image_4, failure, {})) {
                        return false;
                    }
                    if (!bind_material_bank_image(slots_0,
                            images_0,
                            image_4,
                            material::TextureView::native,
                            material::SamplerOverride{},
                            output,
                            indices[4],
                            failure)) {
                        return false;
                    }
                }
                return write_bank(output, "reference_domain", 1u, indices, 4u, failure);
            };
            if (!map_0_0()) {
                return false;
            }
            const auto map_0_1 = [&]() -> bool {
                if (raw.gpu.layer_count <= 1u) {
                    return true;
                }
                std::array<std::uint32_t, 5> indices{};
                indices[0] = 0xfu;
                bool active_0 = true;
                if (active_0) {
                    std::uint32_t image_0 = 0;
                    if (!packet.texture(97u, image_0, failure, {})) {
                        return false;
                    }
                    if (!bind_material_bank_image(slots_0,
                            images_0,
                            image_0,
                            material::TextureView::native,
                            material::SamplerOverride{},
                            output,
                            indices[0],
                            failure)) {
                        return false;
                    }
                }
                indices[1] = 0xfu;
                bool active_1 = true;
                if (active_1) {
                    std::uint32_t word_1_0 = 0;
                    if (!file_word(packet, 96u, {}, 1u, word_1_0, failure)) {
                        return false;
                    }
                    active_1 = (word_1_0 & 0x2000u) == 0x2000u;
                }
                if (active_1) {
                    std::uint32_t word_1_1 = 0;
                    if (!file_word(packet, 96u, {}, 0u, word_1_1, failure)) {
                        return false;
                    }
                    active_1 = (word_1_1 & 0x80u) == 0x80u;
                }
                if (active_1) {
                    std::uint32_t image_1 = 0;
                    if (!packet.texture(87u, image_1, failure, {})) {
                        return false;
                    }
                    if (!bind_material_bank_image(slots_0,
                            images_0,
                            image_1,
                            material::TextureView::native,
                            material::SamplerOverride{},
                            output,
                            indices[1],
                            failure)) {
                        return false;
                    }
                }
                indices[2] = 0xfu;
                bool active_2 = true;
                if (active_2) {
                    std::uint32_t word_2_0 = 0;
                    if (!file_word(packet, 96u, {}, 1u, word_2_0, failure)) {
                        return false;
                    }
                    active_2 = (word_2_0 & 0x2000u) == 0x2000u;
                }
                if (active_2) {
                    std::uint32_t image_2 = 0;
                    if (!packet.texture(88u, image_2, failure, {})) {
                        return false;
                    }
                    if (!bind_material_bank_image(slots_0,
                            images_0,
                            image_2,
                            material::TextureView::native,
                            material::SamplerOverride{},
                            output,
                            indices[2],
                            failure)) {
                        return false;
                    }
                }
                indices[3] = 0xfu;
                bool active_3 = true;
                if (active_3) {
                    std::uint32_t word_3_0 = 0;
                    if (!file_word(packet, 96u, {}, 1u, word_3_0, failure)) {
                        return false;
                    }
                    active_3 = (word_3_0 & 0x2000u) == 0x2000u;
                }
                if (active_3) {
                    std::uint32_t word_3_1 = 0;
                    if (!file_word(packet, 96u, {}, 0u, word_3_1, failure)) {
                        return false;
                    }
                    active_3 = (word_3_1 & 0x800u) == 0x800u;
                }
                if (active_3) {
                    std::uint32_t image_3 = 0;
                    if (!packet.texture(91u, image_3, failure, {})) {
                        return false;
                    }
                    if (!bind_material_bank_image(slots_0,
                            images_0,
                            image_3,
                            material::TextureView::native,
                            material::SamplerOverride{},
                            output,
                            indices[3],
                            failure)) {
                        return false;
                    }
                }
                indices[4] = 0xfu;
                bool active_4 = true;
                if (active_4) {
                    std::uint32_t word_4_0 = 0;
                    if (!file_word(packet, 96u, {}, 1u, word_4_0, failure)) {
                        return false;
                    }
                    active_4 = (word_4_0 & 0x2000u) == 0x2000u;
                }
                if (active_4) {
                    std::uint32_t word_4_1 = 0;
                    if (!file_word(packet, 96u, {}, 0u, word_4_1, failure)) {
                        return false;
                    }
                    active_4 = (word_4_1 & 0x74000u) != 0u;
                }
                if (active_4) {
                    std::uint32_t image_4 = 0;
                    if (!packet.texture(94u, image_4, failure, {})) {
                        return false;
                    }
                    if (!bind_material_bank_image(slots_0,
                            images_0,
                            image_4,
                            material::TextureView::native,
                            material::SamplerOverride{},
                            output,
                            indices[4],
                            failure)) {
                        return false;
                    }
                }
                return write_bank(output, "reference_domain", 2u, indices, 4u, failure);
            };
            if (!map_0_1()) {
                return false;
            }
            const auto map_0_2 = [&]() -> bool {
                if (raw.gpu.layer_count <= 2u) {
                    return true;
                }
                std::array<std::uint32_t, 5> indices{};
                indices[0] = 0xfu;
                bool active_0 = true;
                if (active_0) {
                    std::uint32_t image_0 = 0;
                    if (!packet.texture(113u, image_0, failure, {})) {
                        return false;
                    }
                    if (!bind_material_bank_image(slots_0,
                            images_0,
                            image_0,
                            material::TextureView::native,
                            material::SamplerOverride{},
                            output,
                            indices[0],
                            failure)) {
                        return false;
                    }
                }
                indices[1] = 0xfu;
                bool active_1 = true;
                if (active_1) {
                    std::uint32_t word_1_0 = 0;
                    if (!file_word(packet, 107u, {}, 1u, word_1_0, failure)) {
                        return false;
                    }
                    active_1 = (word_1_0 & 0x2000u) == 0x2000u;
                }
                if (active_1) {
                    std::uint32_t word_1_1 = 0;
                    if (!file_word(packet, 107u, {}, 0u, word_1_1, failure)) {
                        return false;
                    }
                    active_1 = (word_1_1 & 0x80u) == 0x80u;
                }
                if (active_1) {
                    std::uint32_t image_1 = 0;
                    if (!packet.texture(103u, image_1, failure, {})) {
                        return false;
                    }
                    if (!bind_material_bank_image(slots_0,
                            images_0,
                            image_1,
                            material::TextureView::native,
                            material::SamplerOverride{},
                            output,
                            indices[1],
                            failure)) {
                        return false;
                    }
                }
                indices[2] = 0xfu;
                bool active_2 = true;
                if (active_2) {
                    std::uint32_t word_2_0 = 0;
                    if (!file_word(packet, 107u, {}, 1u, word_2_0, failure)) {
                        return false;
                    }
                    active_2 = (word_2_0 & 0x2000u) == 0x2000u;
                }
                if (active_2) {
                    std::uint32_t image_2 = 0;
                    if (!packet.texture(104u, image_2, failure, {})) {
                        return false;
                    }
                    if (!bind_material_bank_image(slots_0,
                            images_0,
                            image_2,
                            material::TextureView::native,
                            material::SamplerOverride{},
                            output,
                            indices[2],
                            failure)) {
                        return false;
                    }
                }
                indices[3] = 0xfu;
                bool active_3 = true;
                if (active_3) {
                    std::uint32_t word_3_0 = 0;
                    if (!file_word(packet, 107u, {}, 1u, word_3_0, failure)) {
                        return false;
                    }
                    active_3 = (word_3_0 & 0x2000u) == 0x2000u;
                }
                if (active_3) {
                    std::uint32_t word_3_1 = 0;
                    if (!file_word(packet, 107u, {}, 0u, word_3_1, failure)) {
                        return false;
                    }
                    active_3 = (word_3_1 & 0x800u) == 0x800u;
                }
                if (active_3) {
                    std::uint32_t image_3 = 0;
                    if (!packet.texture(107u, image_3, failure, {})) {
                        return false;
                    }
                    if (!bind_material_bank_image(slots_0,
                            images_0,
                            image_3,
                            material::TextureView::native,
                            material::SamplerOverride{},
                            output,
                            indices[3],
                            failure)) {
                        return false;
                    }
                }
                indices[4] = 0xfu;
                bool active_4 = true;
                if (active_4) {
                    std::uint32_t word_4_0 = 0;
                    if (!file_word(packet, 107u, {}, 1u, word_4_0, failure)) {
                        return false;
                    }
                    active_4 = (word_4_0 & 0x2000u) == 0x2000u;
                }
                if (active_4) {
                    std::uint32_t word_4_1 = 0;
                    if (!file_word(packet, 107u, {}, 0u, word_4_1, failure)) {
                        return false;
                    }
                    active_4 = (word_4_1 & 0x74000u) != 0u;
                }
                if (active_4) {
                    std::uint32_t image_4 = 0;
                    if (!packet.texture(110u, image_4, failure, {})) {
                        return false;
                    }
                    if (!bind_material_bank_image(slots_0,
                            images_0,
                            image_4,
                            material::TextureView::native,
                            material::SamplerOverride{},
                            output,
                            indices[4],
                            failure)) {
                        return false;
                    }
                }
                return write_bank(output, "reference_domain", 3u, indices, 4u, failure);
            };
            if (!map_0_2()) {
                return false;
            }
            return true;
        }
        bool bind_primary_basic_side(const material_evidence::MaterialSnapshot &,
            const MaterialPacket &packet,
            const MaterialDemand &,
            bool,
            NativeMaterialBindings &output,
            MaterialError &failure) {
            return image(packet, "color", 71u, {}, true, material::TextureView::native, {}, output, failure) &&
                image(packet, "normal", 72u, {}, true, material::TextureView::native, {}, output, failure) &&
                image(packet, "side_response", 78u, {}, true, material::TextureView::native, {}, output, failure);
        }

        /** @brief 为 PSB98A8 已核验的直接透射请求绑定原 R78，保持关闭分支的输入集合。 */
        bool bind_map_b98a8_side(const material_evidence::MaterialSnapshot &,
            const MaterialPacket &packet,
            const MaterialDemand &,
            bool,
            NativeMaterialBindings &output,
            MaterialError &failure) {
            std::uint32_t flags;
            if (!runtime_word(packet, 85u, 120u, 0u, flags, failure)) {
                return false;
            }
            if ((flags & 0x10000u) == 0u) {
                return true;
            }
            if (!image(packet, "l0_side", 78u, 308u, true, material::TextureView::native, {}, output, failure)) {
                return false;
            }
            output.params["source_direct_burley"] = std::vector<std::uint32_t>{1u};
            return true;
        }

    }
    const CodProgramImages *cod_program_images(std::string_view program) {
        if (program == "ff25.scope.optical.902b.sp") {
            return &cod_scope_optical_images();
        }

        static const CodProgramImages primary_side[] = {
            {"cod.primary_basic_side.ca2092",
                bind_primary_basic_side,
                banks_0,
                {"color", "normal", "side_response"},
                {},
                true},
            {"cod.primary_basic_side.fb94",
                bind_primary_basic_side,
                banks_0,
                {"color", "normal", "side_response"},
                {},
                true},
            {"ff25.weapon.f74.null_context_reference_emission",
                textures_weapon_f74_emission,
                banks_0,
                {"color", "normal", "tint_mask", "emission", "l0_auxiliary", "l1_camo_coverage", "l2_camo_coverage"},
                {},
                true},
        };
        for (const auto &entry : primary_side) {
            if (entry.id == program) {
                return &entry;
            }
        }
        static const CodProgramImages programs[] = {
            {"ff25.af43.instance_uv_tint",
                textures_19,
                banks_0,
                {"l0_opacity_mask",
                    "l0_color",
                    "l0_normal",
                    "l0_tint_mask",
                    "l0_emissive",
                    "l1_color",
                    "l1_normal",
                    "l1_tint_mask",
                    "l1_gate",
                    "l1_mask",
                    "l2_color",
                    "l2_normal",
                    "l2_tint_mask",
                    "l2_gate",
                    "l2_mask",
                    "af43_l0_side",
                    "af43_l1_side",
                    "af43_l2_side",
                    "af43_l0_color",
                    "af43_l0_normal",
                    "af43_l0_tint",
                    "af43_l1_color",
                    "af43_l1_normal",
                    "af43_l1_tint",
                    "af43_l2_color",
                    "af43_l2_normal",
                    "af43_l2_tint",
                    "af43_l0_gate",
                    "af43_l1_gate",
                    "af43_l1_mask",
                    "af43_l2_gate",
                    "af43_l2_mask"},
                {},
                true},
            {"ff25.c1.eyelash", textures_0, banks_0, {}, {}, false},
            {"ff25.character.2e05.external", textures_23, banks_0, {"weight", "side", "prefix_mask"}, {}, true},
            {"ff25.character.e0.local", textures_22, banks_0, {"color", "normal", "weight", "layer_mask"}, {}, true},
            {"ff25.character.optical.back_reference", textures_0, banks_0, {}, {}, false},
            {"ff25.character.optical.chromatic_front_reference", textures_0, banks_0, {}, {}, false},
            {"ff25.character.optical.front_reference", textures_0, banks_0, {}, {}, false},
            {"ff25.da2f.mayhem_transport_current", textures_0, banks_0, {}, {}, false},
            {"ff25.e662.static_reference.layers3",
                textures_24,
                banks_0,
                {"l0_opacity_mask",
                    "l0_color",
                    "l0_normal",
                    "l0_tint_mask",
                    "l0_emissive",
                    "e662_color",
                    "e662_normal",
                    "e662_side",
                    "e662_mask",
                    "e662_global_mask"},
                {},
                true},
            {"ff25.eye_current_direct_sp", textures_14, banks_0, {"color", "normal", "emissive"}, {}, true},
            {"ff25.eye_local", textures_14, banks_0, {"color", "normal", "emissive"}, {}, true},
            {"ff25.eye_local_relocated_scene", textures_14, banks_0, {"color", "normal", "emissive"}, {}, true},
            {"ff25.eye_preview", textures_14, banks_0, {"color", "normal", "emissive"}, {}, true},
            {"ff25.fc.optical.selected_single",
                textures_18,
                banks_0,
                {"l0_transmission",
                    "l0_side",
                    "l0_gate",
                    "l0_weight_mask",
                    "l0_opacity_mask",
                    "l0_color",
                    "l0_normal",
                    "l0_tint_mask",
                    "l0_emissive",
                    "fc_gate",
                    "fc_side",
                    "fc_tx",
                    "fc_prefix"},
                {},
                true},
            {"ff25.file_ga_normal", textures_66, banks_0, {"normal"}, {}, true},
            {"ff25.hair.2e3c.deb7_independent_diffuse",
                textures_20,
                banks_0,
                {"primary_color", "color", "normal", "mask", "side"},
                {},
                true},
            {"ff25.hair.96c5.ace2_independent_diffuse",
                textures_21,
                banks_0,
                {"l0_color", "l0_normal", "l0_opacity_mask", "color", "normal", "side", "mask"},
                {},
                true},
            {"ff25.layer_colour", textures_0, banks_0, {}, {}, false},
            {"ff25.layer_colour.lighting_members", textures_0, banks_0, {}, {}, false},
            {"ff25.layered.arms124.layers1", textures_5, banks_0, {"l0_opacity_mask"}, {}, true},
            {"ff25.layered.arms124.layers1.native_418daca9", textures_5, banks_0, {"l0_opacity_mask"}, {}, true},
            {"ff25.layered.arms220.layers1", textures_5, banks_0, {"l0_opacity_mask"}, {}, true},
            {"ff25.layered.camo140.layers3",
                textures_9,
                banks_0,
                {"l0_opacity_mask", "l0_color", "l0_normal", "l0_tint_mask", "l0_emissive"},
                {},
                true},
            {"ff25.layered.diffuse",
                textures_10,
                banks_0,
                {"primary_color", "primary_normal", "color", "normal", "side", "primary_mask", "mask"},
                {},
                true},
            {"ff25.layered.f586.layers1", textures_5, banks_0, {"l0_opacity_mask"}, {}, true},
            {"ff25.layered.f586.layers1.native_df30f75c", textures_5, banks_0, {"l0_opacity_mask"}, {}, true},
            {"ff25.layered.face164.layers1",
                textures_16,
                banks_0,
                {"face208_colour",
                    "face208_normal",
                    "l0_transmission",
                    "l0_side",
                    "l0_gate",
                    "l0_weight_mask",
                    "l0_opacity_mask",
                    "l0_color",
                    "l0_normal",
                    "l0_tint_mask",
                    "l0_emissive"},
                {},
                true},
            {"ff25.layered.first140.layers1", textures_5, banks_0, {"l0_opacity_mask"}, {}, true},
            {"ff25.layered.first140.layers1.native_ps582_color", textures_5, banks_0, {"l0_opacity_mask"}, {}, true},
            {"ff25.layered.first236.layers1", textures_5, banks_0, {"l0_opacity_mask"}, {}, true},
            {"ff25.layered.first236.layers1.native_c1981965", textures_5, banks_0, {"l0_opacity_mask"}, {}, true},
            {"ff25.layered.hair.secondary.16c",
                textures_0,
                banks_1,
                {"bank0", "bank1", "bank2", "bank3", "bank4", "bank5", "bank6", "bank7", "bank8"},
                {"l0_native_roles", "l1_native_roles", "prefix_native_roles"},
                true},
            {"ff25.layered.hair172.layers1", textures_5, banks_0, {"l0_opacity_mask"}, {}, true},
            {"ff25.layered.hair172b13.layers1",
                textures_6,
                banks_0,
                {"l0_opacity_mask",
                    "l0_color",
                    "l0_normal",
                    "l0_tint_mask",
                    "l0_emissive",
                    "l0_transmission",
                    "l0_side",
                    "l0_gate",
                    "l0_weight_mask"},
                {},
                true},
            {"ff25.layered.layered",
                textures_12,
                banks_0,
                {"l0_color",
                    "l0_normal",
                    "l0_tint_mask",
                    "l0_emissive",
                    "l1_color",
                    "l1_normal",
                    "l1_tint_mask",
                    "l1_gate",
                    "l1_mask",
                    "l2_color",
                    "l2_normal",
                    "l2_tint_mask",
                    "l2_gate",
                    "l2_mask",
                    "l3_color",
                    "l3_normal",
                    "l3_tint_mask",
                    "l3_gate",
                    "l3_mask",
                    "l0_opacity_mask"},
                {},
                true},
            {"ff25.layered.seven140.layers1", textures_5, banks_0, {"l0_opacity_mask"}, {}, true},
            {"ff25.layered.seven140.layers1.native_4cb10255", textures_5, banks_0, {"l0_opacity_mask"}, {}, true},
            {"ff25.layered.seven140.layers1.native_df30f75c", textures_5, banks_0, {"l0_opacity_mask"}, {}, true},
            {"ff25.layered.seven140.layers1.native_e1f243fe", textures_5, banks_0, {"l0_opacity_mask"}, {}, true},
            {"ff25.layered.seven204.layers1", textures_5, banks_0, {"l0_opacity_mask"}, {}, true},
            {"ff25.layered.skin204.layers1",
                textures_9,
                banks_0,
                {"l0_opacity_mask", "l0_color", "l0_normal", "l0_tint_mask", "l0_emissive"},
                {},
                true},
            {"ff25.layered.skin204b13.layers1",
                textures_6,
                banks_0,
                {"l0_transmission",
                    "l0_side",
                    "l0_gate",
                    "l0_weight_mask",
                    "l0_opacity_mask",
                    "l0_color",
                    "l0_normal",
                    "l0_tint_mask",
                    "l0_emissive"},
                {},
                true},
            {"ff25.layered.surface",
                textures_11,
                banks_0,
                {"l0_color",
                    "l0_normal",
                    "l0_tint_mask",
                    "l0_emissive",
                    "l0_side",
                    "l0_gate",
                    "l1_color",
                    "l1_normal",
                    "l1_tint_mask",
                    "l1_gate",
                    "l1_mask",
                    "l1_side",
                    "l2_color",
                    "l2_normal",
                    "l2_tint_mask",
                    "l2_gate",
                    "l2_mask",
                    "l2_side",
                    "l0_opacity_mask",
                    "source_emission_sample",
                    "post_prefix104",
                    "post_prefix108",
                    "post_prefix112"},
                {},
                true},
            {"ff25.layered.training188.layers1", textures_5, banks_0, {"l0_opacity_mask"}, {}, true},
            {"ff25.layered.training284.layers1", textures_5, banks_0, {"l0_opacity_mask"}, {}, true},
            {"ff25.layered.weight156.layers1",
                textures_9,
                banks_0,
                {"l0_opacity_mask", "l0_color", "l0_normal", "l0_tint_mask", "l0_emissive"},
                {},
                true},
            {"ff25.layered.weight172.layers1",
                textures_9,
                banks_0,
                {"l0_opacity_mask", "l0_color", "l0_normal", "l0_tint_mask", "l0_emissive"},
                {},
                true},
            {"ff25.layered_coat", textures_0, banks_0, {}, {}, false},
            {"ff25.local513.native_local_surface", textures_0, banks_0, {}, {}, false},
            {"ff25.local_channels.static_no_camo", textures_1, banks_0, {"color", "normal", "tint_mask"}, {}, true},
            {"ff25.local_channels.static_no_camo.emission",
                textures_2,
                banks_0,
                {"color", "normal", "tint_mask", "emission"},
                {},
                true},
            {"ff25.local_channels.static_no_camo_relocated_scene",
                textures_1,
                banks_0,
                {"color", "normal", "tint_mask"},
                {},
                true},
            {"ff25.local_channels.static_primary", textures_1, banks_0, {"color", "normal", "tint_mask"}, {}, true},
            {"ff25.local_channels.static_primary_relocated_scene",
                textures_1,
                banks_0,
                {"color", "normal", "tint_mask"},
                {},
                true},
            {"ff25.local_channels.static_primary_sp", textures_1, banks_0, {"color", "normal", "tint_mask"}, {}, true},
            {"ff25.local_channels.static_primary_sp.emission",
                textures_2,
                banks_0,
                {"color", "normal", "emission", "tint_mask"},
                {},
                true},
            {"ff25.local_channels.static_primary_sp.mfp_screen_unscoped",
                textures_sp_unscoped_retro,
                banks_0,
                {"color", "normal", "tint_mask", "retro_side", "retro_projection"},
                {},
                true},
            {"ff25.local_channels.static_primary_sp.retro_unscoped",
                textures_sp_unscoped_retro,
                banks_0,
                {"color", "normal", "tint_mask", "retro_side", "retro_projection"},
                {},
                true},
            {"ff25.local_layers.alternate_side", textures_0, banks_0, {}, {}, false},
            {"ff25.local_layers.alternate_side_relocated_scene", textures_0, banks_0, {}, {}, false},
            {"ff25.local_layers.constant_fields_local_visibility", textures_0, banks_0, {}, {}, false},
            {"ff25.local_layers.covered_transmission", textures_0, banks_0, {}, {}, false},
            {"ff25.local_layers.covered_transmission_alternate", textures_0, banks_0, {}, {}, false},
            {"ff25.local_layers.covered_transmission_alternate_relocated_scene", textures_0, banks_0, {}, {}, false},
            {"ff25.local_layers.covered_transmission_film_object_frame", textures_0, banks_0, {}, {}, false},
            {"ff25.local_layers.covered_transmission_object_frame", textures_0, banks_0, {}, {}, false},
            {"ff25.local_layers.covered_transmission_ready_local", textures_0, banks_0, {}, {}, false},
            {"ff25.local_layers.covered_transmission_relocated_scene", textures_0, banks_0, {}, {}, false},
            {"ff25.local_layers.covered_transmission_side", textures_0, banks_0, {}, {}, false},
            {"ff25.local_layers.covered_transmission_side_relocated_scene", textures_0, banks_0, {}, {}, false},
            {"ff25.local_layers.directional_mfp_current", textures_0, banks_0, {}, {}, false},
            {"ff25.local_layers.directional_mfp_ready_layers", textures_0, banks_0, {}, {}, false},
            {"ff25.local_layers.directional_one_mfp_current", textures_0, banks_0, {}, {}, false},
            {"ff25.local_layers.directional_one_mfp_object_frame", textures_0, banks_0, {}, {}, false},
            {"ff25.local_layers.directional_one_mfp_ready_entity_depth", textures_0, banks_0, {}, {}, false},
            {"ff25.local_layers.directional_one_mfp_relocated", textures_0, banks_0, {}, {}, false},
            {"ff25.local_layers.fb94_emission_mfp_current", textures_0, banks_0, {}, {}, false},
            {"ff25.local_layers.fb94_mfp_screen_current", textures_0, banks_0, {}, {}, false},
            {"ff25.local_layers.four_mfp_constant_red", textures_0, banks_0, {}, {}, false},
            {"ff25.local_layers.grouped_basic", textures_0, banks_0, {}, {}, false},
            {"ff25.local_layers.grouped_directional", textures_0, banks_0, {}, {}, false},
            {"ff25.local_layers.grouped_refracted", textures_0, banks_0, {}, {}, false},
            {"ff25.local_layers.local_directional", textures_0, banks_0, {}, {}, false},
            {"ff25.local_layers.local_directional_ready_zero", textures_0, banks_0, {}, {}, false},
            {"ff25.local_layers.local_directional_ready_zero_relocated_scene", textures_0, banks_0, {}, {}, false},
            {"ff25.local_layers.local_directional_relocated_scene", textures_0, banks_0, {}, {}, false},
            {"ff25.local_layers.local_side", textures_0, banks_0, {}, {}, false},
            {"ff25.local_layers.masked_local_emission_sp", textures_0, banks_0, {}, {}, false},
            {"ff25.local_layers.masked_local_mfp", textures_0, banks_0, {}, {}, false},
            {"ff25.local_layers.masked_local_two_sp", textures_0, banks_0, {}, {}, false},
            {"ff25.local_layers.masked_local_visibility", textures_0, banks_0, {}, {}, false},
            {"ff25.local_layers.masked_local_visibility_alternate", textures_0, banks_0, {}, {}, false},
            {"ff25.local_layers.masked_local_visibility_relocated_scene", textures_0, banks_0, {}, {}, false},
            {"ff25.local_layers.masked_local_visibility_scene_variant", textures_0, banks_0, {}, {}, false},
            {"ff25.local_layers.masked_local_visibility_sp", textures_0, banks_0, {}, {}, false},
            {"ff25.local_layers.masked_mfp_constant_red", textures_0, banks_0, {}, {}, false},
            {"ff25.local_layers.mfp_screen_current", textures_0, banks_0, {}, {}, false},
            {"ff25.local_layers.mfp_screen_four_tint_remap", textures_0, banks_0, {}, {}, false},
            {"ff25.local_layers.mfp_screen_relocated", textures_0, banks_0, {}, {}, false},
            {"ff25.local_layers.mfp_screen_tint_remap", textures_0, banks_0, {}, {}, false},
            {"ff25.local_layers.model_atlas_emission_reference", textures_0, banks_0, {}, {}, false},
            {"ff25.local_layers.model_displaced_emission_reference", textures_0, banks_0, {}, {}, false},
            {"ff25.local_layers.model_local_directional_emission_reference", textures_0, banks_0, {}, {}, false},
            {"ff25.local_layers.model_local_emission_reference", textures_0, banks_0, {}, {}, false},
            {"ff25.local_layers.model_local_four_mfp_reference", textures_0, banks_0, {}, {}, false},
            {"ff25.local_layers.model_local_mfp_reference", textures_0, banks_0, {}, {}, false},
            {"ff25.local_layers.model_local_side_reference", textures_0, banks_0, {}, {}, false},
            {"ff25.local_layers.model_masked_mfp_reference", textures_0, banks_0, {}, {}, false},
            {"ff25.local_layers.model_transmission_film_reference", textures_0, banks_0, {}, {}, false},
            {"ff25.local_layers.model_view_emission_reference", textures_0, banks_0, {}, {}, false},
            {"ff25.local_layers.object_frame_local_side", textures_0, banks_0, {}, {}, false},
            {"ff25.local_layers.opaque_film_short_prefix", textures_0, banks_0, {}, {}, false},
            {"ff25.local_layers.opaque_local_visibility", textures_0, banks_0, {}, {}, false},
            {"ff25.local_layers.opaque_local_visibility_dual", textures_0, banks_0, {}, {}, false},
            {"ff25.local_layers.opaque_local_visibility_relocated_scene", textures_0, banks_0, {}, {}, false},
            {"ff25.local_layers.opaque_mfp_emission", textures_0, banks_0, {}, {}, false},
            {"ff25.local_layers.opaque_mfp_two_current", textures_0, banks_0, {}, {}, false},
            {"ff25.local_layers.primary_side", textures_0, banks_0, {}, {}, false},
            {"ff25.local_layers.sampled_side", textures_0, banks_0, {}, {}, false},
            {"ff25.local_layers.sampled_side_one_relocated_scene", textures_0, banks_0, {}, {}, false},
            {"ff25.local_layers.sampled_side_relocated_scene", textures_0, banks_0, {}, {}, false},
            {"ff25.local_layers.sampled_side_sp", textures_0, banks_0, {}, {}, false},
            {"ff25.local_layers.sampled_side_two_relocated_scene", textures_0, banks_0, {}, {}, false},
            {"ff25.local_layers.sampled_side_two_sp", textures_0, banks_0, {}, {}, false},
            {"ff25.local_layers.side_mfp_screen_current", textures_0, banks_0, {}, {}, false},
            {"ff25.local_layers.side_mfp_two_screen_current", textures_0, banks_0, {}, {}, false},
            {"ff25.local_layers.single_side", textures_0, banks_0, {}, {}, false},
            {"ff25.local_layers.single_side_alternate", textures_0, banks_0, {}, {}, false},
            {"ff25.local_layers.single_side_constant_red", textures_0, banks_0, {}, {}, false},
            {"ff25.local_layers.single_side_constant_red_sp", textures_0, banks_0, {}, {}, false},
            {"ff25.local_layers.single_side_relocated_scene", textures_0, banks_0, {}, {}, false},
            {"ff25.local_layers.single_side_short_prefix", textures_0, banks_0, {}, {}, false},
            {"ff25.local_layers.single_side_short_prefix_a4c223", textures_0, banks_0, {}, {}, false},
            {"ff25.local_layers.single_side_short_prefix_sp", textures_0, banks_0, {}, {}, false},
            {"ff25.local_layers.static_primary.one", textures_0, banks_0, {}, {}, false},
            {"ff25.local_layers.static_primary.one_relocated_scene", textures_0, banks_0, {}, {}, false},
            {"ff25.local_layers.static_primary.one_scene_auxiliary", textures_0, banks_0, {}, {}, false},
            {"ff25.local_layers.static_primary.three", textures_0, banks_0, {}, {}, false},
            {"ff25.local_layers.static_primary.three_active_basic", textures_0, banks_0, {}, {}, false},
            {"ff25.local_layers.static_primary.three_relocated_scene", textures_0, banks_0, {}, {}, false},
            {"ff25.local_layers.static_primary.two", textures_0, banks_0, {}, {}, false},
            {"ff25.local_layers.static_primary.two_active_masked", textures_0, banks_0, {}, {}, false},
            {"ff25.local_layers.static_primary.two_relocated_scene", textures_0, banks_0, {}, {}, false},
            {"ff25.local_layers.static_primary.two_sp", textures_0, banks_0, {}, {}, false},
            {"ff25.local_layers.three_mfp_relocated", textures_0, banks_0, {}, {}, false},
            {"ff25.local_layers.transmission", textures_0, banks_0, {}, {}, false},
            {"ff25.local_layers.transmission_mfp_masked_constant_red", textures_0, banks_0, {}, {}, false},
            {"ff25.local_layers.transmission_mfp_masked_current", textures_0, banks_0, {}, {}, false},
            {"ff25.local_layers.transmission_mfp_ready_emission", textures_0, banks_0, {}, {}, false},
            {"ff25.local_layers.transmission_mfp_screen_current", textures_0, banks_0, {}, {}, false},
            {"ff25.local_layers.transmission_mfp_short_prefix", textures_0, banks_0, {}, {}, false},
            {"ff25.local_layers.transmission_relocated_scene", textures_0, banks_0, {}, {}, false},
            {"ff25.local_layers.two_side_constant_red", textures_0, banks_0, {}, {}, false},
            {"ff25.local_layers.two_side_constant_red_sp", textures_0, banks_0, {}, {}, false},
            {"ff25.local_layers.unit_prefixed_gate", textures_0, banks_0, {}, {}, false},
            {"ff25.local_layers.visibility_mfp_two_sp", textures_0, banks_0, {}, {}, false},
            {"ff25.local_layers.watch_current", textures_0, banks_0, {}, {}, false},
            {"ff25.map.33f325.reference",
                textures_0,
                banks_7,
                {"bank0", "bank1", "bank2", "bank3", "bank4", "bank5", "bank6", "bank7", "bank8", "bank9", "bank10"},
                {"reference_domain"},
                true},
            {"ff25.map.4730_reference",
                textures_62,
                banks_0,
                {"base_gate", "color", "normal", "pre_mask", "scatter"},
                {},
                true},
            {"ff25.map.67ef05da_reference",
                textures_62,
                banks_0,
                {"base_gate", "color", "normal", "pre_mask", "scatter"},
                {},
                true},
            {"ff25.map.69ec.reference",
                textures_0,
                banks_5,
                {"bank0", "bank1", "bank2", "bank3", "bank4", "bank5", "bank6", "bank7", "bank8", "bank9", "bank10"},
                {"l0_map0", "l0_map1", "l1_map0", "l1_map1", "l2_map0", "l2_map1"},
                true},
            {"ff25.map.940147.reference.layers1",
                textures_0,
                banks_6,
                {"bank0", "bank1", "bank2", "bank3", "bank4", "bank5", "bank6", "bank7"},
                {"role_map0", "role_map1"},
                true},
            {"ff25.map.base_ready_response.primary_depth", textures_0, banks_0, {}, {}, false},
            {"ff25.map.base_transport.plain_depth", textures_0, banks_0, {}, {}, false},
            {"ff25.map.card.09404ee64b4bafc8",
                textures_55,
                banks_0,
                {"card_t44", "card_t45", "card_t46", "card_t47", "card_t48", "card_t49", "card_t69", "card_t76"},
                {},
                true},
            {"ff25.map.card.0c9e24c8",
                textures_56,
                banks_0,
                {"card_t44", "card_t45", "card_t46", "card_t47", "card_t48", "card_t49"},
                {},
                true},
            {"ff25.map.card.106b7eaa",
                textures_57,
                banks_0,
                {"card_t44", "card_t45", "card_t47", "card_t48", "card_t49"},
                {},
                true},
            {"ff25.map.card.124d9f13faf40255",
                textures_56,
                banks_0,
                {"card_t44", "card_t45", "card_t46", "card_t47", "card_t48", "card_t49"},
                {},
                true},
            {"ff25.map.card.517b0f1d0d27e188",
                textures_56,
                banks_0,
                {"card_t44", "card_t45", "card_t46", "card_t47", "card_t48", "card_t49"},
                {},
                true},
            {"ff25.map.card.61c6111c2a9c087e",
                textures_59,
                banks_0,
                {"card_t44", "card_t45", "card_t46", "card_t47", "card_t48", "card_t49", "card_t76"},
                {},
                true},
            {"ff25.map.card.6b115f10",
                textures_56,
                banks_0,
                {"card_t44", "card_t45", "card_t46", "card_t47", "card_t48", "card_t49"},
                {},
                true},
            {"ff25.map.card.762755b984826dab",
                textures_55,
                banks_0,
                {"card_t44", "card_t45", "card_t46", "card_t47", "card_t48", "card_t49", "card_t69", "card_t76"},
                {},
                true},
            {"ff25.map.card.ff9e04af",
                textures_56,
                banks_0,
                {"card_t44", "card_t45", "card_t46", "card_t47", "card_t48", "card_t49"},
                {},
                true},
            {"ff25.map.card.fixed106b.36645964d79e7f0d",
                textures_58,
                banks_0,
                {"card_t44", "card_t45", "card_t47", "card_t48"},
                {},
                true},
            {"ff25.map.card13620_reference",
                textures_55,
                banks_0,
                {"card_t44", "card_t45", "card_t46", "card_t47", "card_t48", "card_t49", "card_t69", "card_t76"},
                {},
                true},
            {"ff25.map.card735e_reference",
                textures_56,
                banks_0,
                {"card_t44", "card_t45", "card_t46", "card_t47", "card_t48", "card_t49"},
                {},
                true},
            {"ff25.map.card77e7_reference",
                textures_58,
                banks_0,
                {"card_t44", "card_t45", "card_t47", "card_t48"},
                {},
                true},
            {"ff25.map.carddec411_reference",
                textures_56,
                banks_0,
                {"card_t44", "card_t45", "card_t46", "card_t47", "card_t48", "card_t49"},
                {},
                true},
            {"ff25.map.covered_transport.alpha.layer_loop",
                textures_41,
                banks_0,
                {"l0_color",
                    "l0_normal",
                    "l0_tint_mask",
                    "l0_thin",
                    "l0_side",
                    "l1_color",
                    "l1_normal",
                    "l1_height",
                    "l1_tint_mask",
                    "l1_thin",
                    "l1_side",
                    "l1_gate",
                    "l2_color",
                    "l2_normal",
                    "l2_height",
                    "l2_tint_mask",
                    "l2_thin",
                    "l2_side",
                    "l2_gate",
                    "l1_weight_mask",
                    "l2_weight_mask",
                    "l3_color",
                    "l3_normal",
                    "l3_height",
                    "l3_tint_mask",
                    "l3_thin",
                    "l3_side",
                    "l3_gate",
                    "l3_weight_mask",
                    "l0_coverage_mask"},
                {},
                true},
            {"ff25.map.covered_transport.scalar.depth", textures_0, banks_0, {}, {}, false},
            {"ff25.map.covered_transport.scalar.seasonal", textures_0, banks_0, {}, {}, false},
            {"ff25.map.curve_surface", textures_0, banks_0, {}, {}, false},
            {"ff25.map.f0.1a0_reference.single",
                textures_63,
                banks_0,
                {"color", "normal", "coverage", "height", "tint_mask", "compound", "gate"},
                {},
                true},
            {"ff25.map.f0.25be_reference",
                textures_39,
                banks_0,
                {"l0_color",
                    "l0_normal",
                    "l0_tint",
                    "l1_color",
                    "l1_normal",
                    "l1_tint",
                    "l1_gate",
                    "l2_color",
                    "l2_normal",
                    "l2_tint",
                    "l2_gate"},
                {},
                true},
            {"ff25.map.f0.298b_prevariants_reference", textures_0, banks_0, {}, {}, false},
            {"ff25.map.f0.298b_reference", textures_0, banks_0, {}, {}, false},
            {"ff25.map.f0.298bd2_reference", textures_0, banks_0, {}, {}, false},
            {"ff25.map.f0.2ecc_reference", textures_38, banks_0, {"l0_color", "l0_normal", "l0_side"}, {}, true},
            {"ff25.map.f0.2f610_reference",
                textures_44,
                banks_0,
                {"base_media",
                    "prefix_t5",
                    "l0_color",
                    "l0_normal",
                    "l0_weight_mask",
                    "l0_latent_side",
                    "l0_weight_gate",
                    "l1_color",
                    "l1_normal",
                    "l1_emissive",
                    "l1_weight_mask",
                    "l1_latent_side",
                    "l1_weight_gate",
                    "l2_color",
                    "l2_normal",
                    "l2_emissive",
                    "l2_weight_mask",
                    "l2_latent_side",
                    "l2_weight_gate"},
                {},
                true},
            {"ff25.map.f0.30ed_reference",
                textures_37,
                banks_0,
                {"l0_color", "l0_normal", "l0_side", "l1_color", "l1_normal", "l1_height", "l1_gate"},
                {},
                true},
            {"ff25.map.f0.360a_reference.single",
                textures_60,
                banks_0,
                {"l0_color", "l0_normal", "l0_coverage", "l0_side", "l0_gate"},
                {},
                true},
            {"ff25.map.f0.3766_reference",
                textures_46,
                banks_0,
                {"l0_color", "l0_normal", "l0_coverage", "l0_tint_mask", "l0_mfp_side", "l0_gate"},
                {},
                true},
            {"ff25.map.f0.3fe7_reference",
                textures_50,
                banks_0,
                {"l0_color",
                    "l0_normal",
                    "l0_tint_mask",
                    "l0_emissive",
                    "l1_color",
                    "l1_normal",
                    "l1_tint_mask",
                    "l1_emissive",
                    "l1_gate",
                    "l1_mask",
                    "l1_height"},
                {},
                true},
            {"ff25.map.f0.4d09_reference",
                textures_64,
                banks_0,
                {"l0_color", "l0_normal", "l0_coverage", "l0_tint", "l0_side", "l0_gate"},
                {},
                true},
            {"ff25.map.f0.51d8_reference",
                textures_40,
                banks_0,
                {"l0_color",
                    "l0_normal",
                    "l0_tint_mask",
                    "l0_emissive",
                    "l0_thin",
                    "l0_side",
                    "l1_color",
                    "l1_normal",
                    "l1_tint_mask",
                    "l1_emissive",
                    "l1_thin",
                    "l1_side",
                    "l1_gate",
                    "l1_height",
                    "l1_weight_height"},
                {},
                true},
            {"ff25.map.f0.5c275_reference.single",
                textures_61,
                banks_0,
                {"l0_color", "l0_normal", "l0_coverage", "l0_tint", "l0_mfp", "l0_gate"},
                {},
                true},
            {"ff25.map.f0.5f32_pre7755_reference.4",
                textures_0,
                banks_4,
                {"bank0",
                    "bank1",
                    "bank2",
                    "bank3",
                    "bank4",
                    "bank5",
                    "bank6",
                    "bank7",
                    "bank8",
                    "bank9",
                    "bank10",
                    "bank11",
                    "bank12",
                    "bank13",
                    "bank14"},
                {"l0_native_roles", "l1_native_roles", "l2_native_roles", "l3_native_roles"},
                true},
            {"ff25.map.f0.5f32_reference.double",
                textures_0,
                banks_3,
                {"bank0",
                    "bank1",
                    "bank2",
                    "bank3",
                    "bank4",
                    "bank5",
                    "bank6",
                    "bank7",
                    "bank8",
                    "bank9",
                    "bank10",
                    "bank11",
                    "bank12",
                    "bank13",
                    "bank14"},
                {"l0_native_roles", "l1_native_roles"},
                true},
            {"ff25.map.f0.87fe_reference",
                textures_43,
                banks_0,
                {"l0_color",
                    "l0_normal",
                    "l0_tint_mask",
                    "l0_thin",
                    "l0_side",
                    "l1_color",
                    "l1_normal",
                    "l1_height",
                    "l1_tint_mask",
                    "l1_thin",
                    "l1_side",
                    "l1_gate",
                    "l2_color",
                    "l2_normal",
                    "l2_height",
                    "l2_tint_mask",
                    "l2_thin",
                    "l2_side",
                    "l2_gate",
                    "l1_weight_mask",
                    "l2_weight_mask",
                    "l3_color",
                    "l3_normal",
                    "l3_height",
                    "l3_tint_mask",
                    "l3_thin",
                    "l3_side",
                    "l3_gate",
                    "l3_weight_mask"},
                {},
                true},
            {"ff25.map.f0.8f07_7755_reference",
                textures_49,
                banks_0,
                {"l0_weight_gate",
                    "l0_color",
                    "l0_normal",
                    "l0_tint_mask",
                    "l0_emissive",
                    "l0_ready",
                    "l0_thickness",
                    "l0_weight_mask",
                    "l0_height",
                    "l1_weight_gate",
                    "l1_color",
                    "l1_normal",
                    "l1_tint_mask",
                    "l1_emissive",
                    "l1_ready",
                    "l1_thickness",
                    "l1_weight_mask",
                    "l1_height",
                    "l2_weight_gate",
                    "l2_color",
                    "l2_normal",
                    "l2_tint_mask",
                    "l2_emissive",
                    "l2_ready",
                    "l2_thickness",
                    "l2_weight_mask",
                    "l2_height"},
                {},
                true},
            {"ff25.map.f0.986b_reference",
                textures_48,
                banks_0,
                {"l0_color", "l0_normal", "l0_thickness", "l0_emissive", "l0_weight_mask", "l0_tint", "l0_weight_gate"},
                {},
                true},
            {"ff25.map.f0.ab2f_reference",
                textures_47,
                banks_0,
                {"l0_color",
                    "l0_normal",
                    "l0_tint_mask",
                    "l0_thickness",
                    "l0_ready",
                    "l0_gate",
                    "l1_color",
                    "l1_normal",
                    "l1_tint_mask",
                    "l1_thickness",
                    "l1_ready",
                    "l1_gate",
                    "l1_height",
                    "l1_weight_mask"},
                {},
                true},
            {"ff25.map.f0.base_ready_surface",
                textures_35,
                banks_0,
                {"l0_color",
                    "l0_normal",
                    "l0_tint_mask",
                    "l0_emissive",
                    "l1_color",
                    "l1_normal",
                    "l1_tint_mask",
                    "l1_emissive",
                    "l1_gate",
                    "l1_mask",
                    "l1_height",
                    "l0_thin",
                    "l0_side"},
                {},
                true},
            {"ff25.map.f0.de1d_reference.base",
                textures_65,
                banks_0,
                {"season",
                    "l0_color",
                    "l0_normal",
                    "l0_emission",
                    "l0_tint",
                    "l0_medium",
                    "l0_gate",
                    "l1_color",
                    "l1_normal",
                    "l1_mask",
                    "l1_medium",
                    "l1_gate"},
                {},
                true},
            {"ff25.map.f0.direct_diffuse_surface",
                textures_51,
                banks_0,
                {"l0_color", "l0_normal", "l0_tint_mask", "l0_emissive", "l0_side", "l0_coverage_mask"},
                {},
                true},
            {"ff25.map.f0.ps87_b001_reference.single",
                textures_45,
                banks_0,
                {"l0_color",
                    "l0_normal",
                    "l0_tint_mask",
                    "l0_side",
                    "l1_color",
                    "l1_normal",
                    "l1_height",
                    "l1_tint_mask",
                    "l1_side",
                    "l1_gate",
                    "l2_color",
                    "l2_normal",
                    "l2_height",
                    "l2_tint_mask",
                    "l2_side",
                    "l2_gate",
                    "l1_weight_mask",
                    "l2_weight_mask",
                    "l3_color",
                    "l3_normal",
                    "l3_height",
                    "l3_tint_mask",
                    "l3_side",
                    "l3_gate",
                    "l3_weight_mask"},
                {},
                true},
            {"ff25.map.f0.ready_local_surface.3d0e_fold",
                textures_35,
                banks_0,
                {"l0_color",
                    "l0_normal",
                    "l0_tint_mask",
                    "l0_emissive",
                    "l1_color",
                    "l1_normal",
                    "l1_tint_mask",
                    "l1_emissive",
                    "l1_gate",
                    "l1_mask",
                    "l1_height",
                    "l0_thin",
                    "l0_side"},
                {},
                true},
            {"ff25.map.f0.ready_local_surface.f263",
                textures_35,
                banks_0,
                {"l0_color",
                    "l0_normal",
                    "l0_tint_mask",
                    "l0_emissive",
                    "l1_color",
                    "l1_normal",
                    "l1_tint_mask",
                    "l1_emissive",
                    "l1_gate",
                    "l1_mask",
                    "l1_height",
                    "l0_thin",
                    "l0_side"},
                {},
                true},
            {"ff25.map.f0_0b09.direct_dbef",
                textures_54,
                banks_0,
                {"l0_coverage_mask",
                    "l0_color",
                    "l0_normal",
                    "l0_tint_mask",
                    "l0_side",
                    "l1_color",
                    "l1_normal",
                    "l1_tint_mask",
                    "l1_side",
                    "l1_gate",
                    "l2_color",
                    "l2_normal",
                    "l2_tint_mask",
                    "l2_side",
                    "l2_gate",
                    "l3_color",
                    "l3_normal",
                    "l3_tint_mask",
                    "l3_side",
                    "l3_gate",
                    "l1_mask",
                    "l2_mask",
                    "l3_mask"},
                {},
                true},
            {"ff25.map.f0_0b09.multi",
                textures_53,
                banks_0,
                {"l0_color",
                    "l0_normal",
                    "l0_tint_mask",
                    "l0_side",
                    "l1_color",
                    "l1_normal",
                    "l1_tint_mask",
                    "l1_side",
                    "l1_gate",
                    "l2_color",
                    "l2_normal",
                    "l2_tint_mask",
                    "l2_side",
                    "l2_gate",
                    "l3_color",
                    "l3_normal",
                    "l3_tint_mask",
                    "l3_side",
                    "l3_gate",
                    "l1_mask",
                    "l2_mask",
                    "l3_mask"},
                {},
                true},
            {"ff25.map.f0_0b09.opaque",
                textures_53,
                banks_0,
                {"l0_color",
                    "l0_normal",
                    "l0_tint_mask",
                    "l0_side",
                    "l1_color",
                    "l1_normal",
                    "l1_tint_mask",
                    "l1_side",
                    "l1_gate",
                    "l2_color",
                    "l2_normal",
                    "l2_tint_mask",
                    "l2_side",
                    "l2_gate",
                    "l3_color",
                    "l3_normal",
                    "l3_tint_mask",
                    "l3_side",
                    "l3_gate",
                    "l1_mask",
                    "l2_mask",
                    "l3_mask"},
                {},
                true},
            {"ff25.map.f0_793e.single",
                textures_52,
                banks_0,
                {"l0_color", "l0_normal", "l0_tint_mask", "l0_coverage_mask"},
                {},
                true},
            {"ff25.map.local_relocated_surface",
                textures_36,
                banks_0,
                {"l0_color",
                    "l0_normal",
                    "l0_tint_mask",
                    "l0_side",
                    "l1_color",
                    "l1_normal",
                    "l1_tint_mask",
                    "l1_side",
                    "l1_gate",
                    "l1_mask",
                    "l1_height",
                    "l2_color",
                    "l2_normal",
                    "l2_tint_mask",
                    "l2_side",
                    "l2_gate",
                    "l2_mask",
                    "l2_height",
                    "l3_color",
                    "l3_normal",
                    "l3_tint_mask",
                    "l3_side",
                    "l3_gate",
                    "l3_mask",
                    "l3_height",
                    "l0_emissive",
                    "l1_emissive",
                    "l2_emissive",
                    "l3_emissive"},
                {},
                true},
            {"ff25.map.local_side_surface",
                textures_36,
                banks_0,
                {"l0_color",
                    "l0_normal",
                    "l0_tint_mask",
                    "l0_side",
                    "l1_color",
                    "l1_normal",
                    "l1_tint_mask",
                    "l1_side",
                    "l1_gate",
                    "l1_mask",
                    "l1_height",
                    "l2_color",
                    "l2_normal",
                    "l2_tint_mask",
                    "l2_side",
                    "l2_gate",
                    "l2_mask",
                    "l2_height",
                    "l3_color",
                    "l3_normal",
                    "l3_tint_mask",
                    "l3_side",
                    "l3_gate",
                    "l3_mask",
                    "l3_height",
                    "l0_emissive",
                    "l1_emissive",
                    "l2_emissive",
                    "l3_emissive"},
                {},
                true},
            {"ff25.map.local_surface.depth_plain", textures_0, banks_0, {}, {}, false},
            {"ff25.map.local_surface.depth_terrain", textures_0, banks_0, {}, {}, false},
            {"ff25.map.model_010a.static_local", textures_0, banks_0, {}, {}, false},
            {"ff25.map.model_0b65.static_local", textures_0, banks_0, {}, {}, false},
            {"ff25.map.model_28f83.static_local", textures_0, banks_0, {}, {}, false},
            {"ff25.map.model_3395.static_local", textures_0, banks_0, {}, {}, false},
            {"ff25.map.model_6d07.static_local", textures_0, banks_0, {}, {}, false},
            {"ff25.map.model_6e91.screen_diffusion", textures_0, banks_0, {}, {}, false},
            {"ff25.map.model_6e91.secondary_reference", textures_0, banks_0, {}, {}, false},
            {"ff25.map.model_6e91.static_local", textures_0, banks_0, {}, {}, false},
            {"ff25.map.model_6e91.unit_pre_reference", textures_0, banks_0, {}, {}, false},
            {"ff25.map.model_988a8.ordinal_local", textures_0, banks_0, {}, {}, false},
            {"ff25.map.model_acdd.static_local", textures_0, banks_0, {}, {}, false},
            {"ff25.map.model_b41d2.static_local", textures_0, banks_0, {}, {}, false},
            {"ff25.map.model_beb84.ordinal_local", textures_0, banks_0, {}, {}, false},
            {"ff25.map.model_f835.spline_reference", textures_0, banks_0, {}, {}, false},
            {"ff25.map.model_f835.static_local", textures_0, banks_0, {}, {}, false},
            {"ff25.map.native.0856f4d3f2da758aa6ec785314d09c1b43369a853546151ec976c4fd1fdbeb76",
                textures_0,
                banks_0,
                {},
                {},
                false},
            {"ff25.map.native.0b091c58a29283e1a125b2e3f7aaac542d31caa13c3b355a8646410321d68395",
                textures_0,
                banks_0,
                {},
                {},
                false},
            {"ff25.map.native.1a7d310bc65a79472d36453ca4fdf25dd8a4b7d76ba8f3991f426eca9ca1f957",
                textures_0,
                banks_0,
                {},
                {},
                false},
            {"ff25.map.native.1d364c07ec72c0731a4328ed8c5aab26b0384e92d5e37a8476ae4a403f9566b5",
                textures_0,
                banks_0,
                {},
                {},
                false},
            {"ff25.map.native.1d82f8aa503d097c990c55bbe7bc2bd76b475ce62a87afe7cd7e696065fa7295",
                textures_0,
                banks_0,
                {},
                {},
                false},
            {"ff25.map.native.1e5938d835bdcc450155c03ffc6c0d4f2d8e54cb897bccc267bf250a6c26194d",
                textures_0,
                banks_0,
                {},
                {},
                false},
            {"ff25.map.native.2149c983ebc0b9d18d7591db0682f04ccc61b811317fa8e761de7e94f14b8c73",
                textures_0,
                banks_0,
                {},
                {},
                false},
            {"ff25.map.native.2610b3fc8cc7a2b1b8bdcfeda90d8053f9ca98f69ee3d3c451f9c95b5861e755",
                textures_0,
                banks_0,
                {},
                {},
                false},
            {"ff25.map.native.296abd446e422f81a4ded57836ea31a9b199c15ccfaf0267a4333757450a2b62",
                textures_0,
                banks_0,
                {},
                {},
                false},
            {"ff25.map.native.2d07ea1dda4fb0b2a8100eb57d8c5cb4c1d5d61b8501a6c00f13b343b5e170f3",
                textures_0,
                banks_0,
                {},
                {},
                false},
            {"ff25.map.native.2dfc479988816968193b7e679b94903c4ad5dde60785504fad2fa4126b6bdcc0",
                textures_0,
                banks_0,
                {},
                {},
                false},
            {"ff25.map.native.350b494712e9ce0c3f64c343fa60ed0f5d84d7371f71e9d1b775e0604c038dfe",
                textures_0,
                banks_0,
                {},
                {},
                false},
            {"ff25.map.native.351e3e3413e9c9d1c3ee1dd162eaef0287e102d75e57473708938cf9636e8119",
                textures_0,
                banks_0,
                {},
                {},
                false},
            {"ff25.map.native.3730669ddbbcf698ea80d26867bd707e7274792b2c150c46d0805a0dd9526a38",
                textures_0,
                banks_0,
                {},
                {},
                false},
            {"ff25.map.native.37c5a55c4a2237115dd433636918d1b4cfcf981ad30435eff82e18f89e493280",
                textures_0,
                banks_0,
                {},
                {},
                false},
            {"ff25.map.native.384c5744e2853a575bb8388209a57090be76790092ec41a94519b5ea4a337dc9",
                textures_0,
                banks_0,
                {},
                {},
                false},
            {"ff25.map.native.3e85454ac91a584b323570a041216e45b784b1f4405733c37db14a4c238176f8",
                textures_0,
                banks_0,
                {},
                {},
                false},
            {"ff25.map.native.448dd942453bc21f437cc6b6ebec38a2b69ffb9a58ab4845501f0fbcc0df2506",
                textures_0,
                banks_0,
                {},
                {},
                false},
            {"ff25.map.native.453bada86880f03c1cb54b841184ef327e33316790ed8d9f3aab08582c617f36",
                textures_0,
                banks_0,
                {},
                {},
                false},
            {"ff25.map.native.466eafdea0dfb6fdd73dd9ee8ce21856469e18642df893113ef798d6caf221d2",
                textures_0,
                banks_0,
                {},
                {},
                false},
            {"ff25.map.native.4d1d9cc2e52925d5c2d5965d8a9fbdbfcb1f6092639b04c9bbdc989232f07566",
                textures_0,
                banks_0,
                {},
                {},
                false},
            {"ff25.map.native.562adb051bcf376a4469051a3ab048d0e479e5b86e7d4ec6a9618d22ded02d44",
                textures_0,
                banks_0,
                {},
                {},
                false},
            {"ff25.map.native.592987e82ad922c1f89740981cacfb68211bba0a3e7650c4389e631c2555bf2b",
                textures_0,
                banks_0,
                {},
                {},
                false},
            {"ff25.map.native.5b628b0412279ee1b2238b1bd21abc9766e45c0573752409666bcd90ea6850ab",
                textures_0,
                banks_0,
                {},
                {},
                false},
            {"ff25.map.native.5f0712c29bd01ee1db3d87cef801a40d57e896e281fc7bc0c013e4b5ebcde739",
                textures_0,
                banks_0,
                {},
                {},
                false},
            {"ff25.map.native.5f87ae9c0eff6a4694cd1943dd0467122a071f258f15564fda43d5fa7b5ae6b3",
                textures_0,
                banks_0,
                {},
                {},
                false},
            {"ff25.map.native.68452a59cd06307c425d4817262f8a041e59e79e3329468d45d9ea85df0c01b3",
                textures_0,
                banks_0,
                {},
                {},
                false},
            {"ff25.map.native.69cfd1ef108bd22288bd5d3f9762a0c70b7a251e2356938277165e10b8b652b7",
                textures_0,
                banks_0,
                {},
                {},
                false},
            {"ff25.map.native.6e86573aafe3e20f1d0b9feda0fb86f42f770c47696a5754278551ace8021d68",
                textures_0,
                banks_0,
                {},
                {},
                false},
            {"ff25.map.native.7169ec135d23e2730f5f8bd39b2b1b8fa2a686c9db4764f08c281e8070a07d7f",
                textures_0,
                banks_0,
                {},
                {},
                false},
            {"ff25.map.native.73054ed3e06a66f90f4a5199969ce502783859cf7c72a5e1ddbe704af530ba67",
                textures_0,
                banks_0,
                {},
                {},
                false},
            {"ff25.map.native.764a5f1493f7c262ec32e3b14a1587d3efac028b6f8f0a36bd374f781e9ab3b9",
                textures_0,
                banks_0,
                {},
                {},
                false},
            {"ff25.map.native.78628478ddc660a74da46e4a0218bf59a9868647136dba8d8c28ad9c8e745a81",
                textures_0,
                banks_0,
                {},
                {},
                false},
            {"ff25.map.native.7c62373c2aae0f9d18b7725f1cc15e558a54cad147893ef73175af868a4f4d8d",
                textures_0,
                banks_0,
                {},
                {},
                false},
            {"ff25.map.native.7c98b6efb5a1535a320368864e1bec28b56ec8e1a840a6047d862a8e253eb3da",
                textures_0,
                banks_0,
                {},
                {},
                false},
            {"ff25.map.native.801e80d4453c449dddd360c4f3c934fbfc05fc818391480074f158e6b59b8662",
                textures_0,
                banks_0,
                {},
                {},
                false},
            {"ff25.map.native.80386a9aed39a7cc8feda184e21994853103a22725e5b0c99b4a23aa87d6d65e",
                textures_0,
                banks_0,
                {},
                {},
                false},
            {"ff25.map.native.849a83324c915b4e244b7d601dc20c7f6c8cde392399af10f76b326b75a31c5c",
                textures_0,
                banks_0,
                {},
                {},
                false},
            {"ff25.map.native.8b49058655b629865b8a7f6728975ab50db2bb23577f4fee9aef65b0ef6a710d",
                textures_0,
                banks_0,
                {},
                {},
                false},
            {"ff25.map.native.8c0740d8f8864f7f8f56d3938a06366191fb37d0e447043428b4a36cd1b303a9",
                textures_0,
                banks_0,
                {},
                {},
                false},
            {"ff25.map.native.8df410574cc7bfcf45f3abb0fa24f2dfca1c65edf2a4047781ed5d37264bbc41",
                textures_0,
                banks_0,
                {},
                {},
                false},
            {"ff25.map.native.8f8a592328fedfda0339f88489d07782554795047b263ed9aac7c7e7114160e8",
                textures_0,
                banks_0,
                {},
                {},
                false},
            {"ff25.map.native.9108628b84a1dad3ab76c8b31ce9bd9fb8e4a2706d675ad97596b858ba0f4606",
                textures_0,
                banks_0,
                {},
                {},
                false},
            {"ff25.map.native.93e20139a41553d39a41a44810f45302fdd1a65c2495f5ea33375c410b470d12",
                textures_0,
                banks_0,
                {},
                {},
                false},
            {"ff25.map.native.94c229a64742f966f5024fb4e346f44336b52779f04c644334ae7ca9154b75d8",
                textures_0,
                banks_0,
                {},
                {},
                false},
            {"ff25.map.native.995b23ad9e34c7f2127e116725dcc105ade842eab39e8f61149b850ad9d74661",
                textures_0,
                banks_0,
                {},
                {},
                false},
            {"ff25.map.native.99b7ef51bcbde0c15034041c1dc4cba9aa4c4e2b36aad2cd559d002dcd92dea8",
                textures_0,
                banks_0,
                {},
                {},
                false},
            {"ff25.map.native.9d81ea04f6e4a6be97a4796d10be2a02dd10c986123fff408e45409c16973df6",
                textures_0,
                banks_0,
                {},
                {},
                false},
            {"ff25.map.native.a1647fb374a03fed96bf23d9d1a7f709c025f709df19c0c80ad0717e66f15100",
                textures_0,
                banks_0,
                {},
                {},
                false},
            {"ff25.map.native.a20c12a229ba957a1428a5dcb7c408381d20a5aa9c424945e76c723974f4177f",
                textures_0,
                banks_0,
                {},
                {},
                false},
            {"ff25.map.native.a2c914e0ca8148f946c259ca1de73805c2e2abd5642e67485049494b83f1a890",
                textures_0,
                banks_0,
                {},
                {},
                false},
            {"ff25.map.native.a673a8a72196c621b6c4f00b5087e0938e11e3d5d8fc9ea113433fbb070a4fe0",
                textures_0,
                banks_0,
                {},
                {},
                false},
            {"ff25.map.native.a675ba4c2adb26de2b8f12ce10dbcf4cd17c6c034e1cedc759439cd6d04b8a90",
                textures_0,
                banks_0,
                {},
                {},
                false},
            {"ff25.map.native.a6d6efb0878933297b40209e1386a49b030b68f7b49e9d30cc1caf8b482c10ac",
                textures_0,
                banks_0,
                {},
                {},
                false},
            {"ff25.map.native.a6f6410fa19393ea1ff807e5ab6676ba11f98e7618465a93edbd916ba392567c",
                textures_0,
                banks_0,
                {},
                {},
                false},
            {"ff25.map.native.b01b2650b02a5add6bbb38a5de48c8dec497fabab39f2a6a1e4d1990c8c5a412",
                textures_0,
                banks_0,
                {},
                {},
                false},
            {"ff25.map.native.b38e1128ef80934abdb7c2dad66aa28d10b3c6c01cd95a98a448a4d2d6e2a73f",
                textures_0,
                banks_0,
                {},
                {},
                false},
            {"ff25.map.native.b6d23cde3d031716d34747009f3fa43a9437c382500415100fcc6ea5908de6f7",
                textures_0,
                banks_0,
                {},
                {},
                false},
            {"ff25.map.native.bc208772b63f8eb274665a9ed51ffb64e4a64c19bbf6b818daab116c4ff2d85c",
                textures_0,
                banks_0,
                {},
                {},
                false},
            {"ff25.map.native.bc8f7eaded1f84127bd76cdfcef13f619a94c0b9b1a6f8223d7c403259a09abe",
                textures_0,
                banks_0,
                {},
                {},
                false},
            {"ff25.map.native.c026a74dab94d81e6562c91fd3a804ca30980cdd430507dab31263d55196c4cd",
                textures_0,
                banks_0,
                {},
                {},
                false},
            {"ff25.map.native.cae8b6c3a327ce456d1dde951055302dc31ae166a90facd48e47cc537811abc7",
                textures_0,
                banks_0,
                {},
                {},
                false},
            {"ff25.map.native.cc0ec5972025e9148a0d23b7bcbc082cded780357596a3d93d41d01f0d07b9a2",
                textures_0,
                banks_0,
                {},
                {},
                false},
            {"ff25.map.native.d0ae6ffc3d65f42260e4571e5c78c8f94819008a5f31c4e04d6ccde0935ad180",
                textures_0,
                banks_0,
                {},
                {},
                false},
            {"ff25.map.native.d398a133fbf0b2b0930b9bbac3eeca956a4783d85545e354f2a1bf98556eb71b",
                textures_0,
                banks_0,
                {},
                {},
                false},
            {"ff25.map.native.d7a21f711f2a0ac268548cdff519981aec6417dd3d28ce9edcab0cedfa3563b2",
                textures_0,
                banks_0,
                {},
                {},
                false},
            {"ff25.map.native.d8d098b35b8f7f2ed94394fd21208475ce2e8e863635386555a56042057a175e",
                textures_0,
                banks_0,
                {},
                {},
                false},
            {"ff25.map.native.dc53a73964b20da72392f9b1c1f238717cbb0be2589b545a04e9421d67757877",
                textures_0,
                banks_0,
                {},
                {},
                false},
            {"ff25.map.native.dcbe0e0b9fb3e679d9c933d1ac8bafc78eb698911f78ca27ef84d8ebbcc4bdfc",
                textures_0,
                banks_0,
                {},
                {},
                false},
            {"ff25.map.native.df75bf985d5848a44e14619fe0f6b4ee6c8b239fff6c93af0ca39e9e1a26c79b",
                textures_0,
                banks_0,
                {},
                {},
                false},
            {"ff25.map.native.e0d4a18bdf03f6754440304a2df703c6385004190532520d6f3ef4b034886331",
                textures_0,
                banks_0,
                {},
                {},
                false},
            {"ff25.map.native.e3d70ed6f18f95e54dedd7bec9d6653c9071d479adab6e3b02da8d4c46a8926b",
                textures_0,
                banks_0,
                {},
                {},
                false},
            {"ff25.map.native.e3da367aa73e5359ea2fd0ffec3ced81cf8dc46fdb0d6e0813dc4312dc3d74f5",
                textures_0,
                banks_0,
                {},
                {},
                false},
            {"ff25.map.native.eff593b4d38d09a5fc27c0dcb93cd9b1654fe98752200db167446febcaf2d9a2",
                textures_0,
                banks_0,
                {},
                {},
                false},
            {"ff25.map.native.f21487628dec27eeadde0d0a5feb20325466f59ee005ab3211b8efd80cba26ea",
                textures_0,
                banks_0,
                {},
                {},
                false},
            {"ff25.map.native.f228e70d2774db60418e24738ddbc9276b03b91bd450d7be137276d250a4c4a4",
                textures_0,
                banks_0,
                {},
                {},
                false},
            {"ff25.map.native.f25375d89a15dbc335eea0f34a26159e38fbeb576acf2667e81ce074fc827095",
                textures_0,
                banks_0,
                {},
                {},
                false},
            {"ff25.map.native.f32f12658776aa47fa5c64e8cba1d41398c46d573f685e569a04055f81c21060",
                textures_0,
                banks_0,
                {},
                {},
                false},
            {"ff25.map.native.f5a2fb84ecf707447d1a2d8a139faa09c780c3d2c54522e37a3de82478c10b02",
                textures_0,
                banks_0,
                {},
                {},
                false},
            {"ff25.map.native.fd3d9bca8db848e88f1a54f1da477dbe8b090a11b3ded7cfa920658216bdc13a",
                textures_0,
                banks_0,
                {},
                {},
                false},
            {"ff25.map.native.ff72c6abdd1aadc7b22f5a26048a54172ad47855ccfc702d4728f8adae7e9e9d",
                textures_0,
                banks_0,
                {},
                {},
                false},
            {"ff25.map.native_surface.1a0cab8c",
                textures_3,
                banks_0,
                {"l0_emissive",
                    "l0_color",
                    "l0_normal",
                    "l0_tint_mask",
                    "l1_color",
                    "l1_normal",
                    "l1_tint_mask",
                    "l1_gate",
                    "l1_mask",
                    "l2_color",
                    "l2_normal",
                    "l2_tint_mask",
                    "l2_gate",
                    "l2_mask",
                    "l3_color",
                    "l3_normal",
                    "l3_tint_mask",
                    "l3_gate",
                    "l3_mask"},
                {},
                true},
            {"ff25.map.native_surface.438a95a4",
                textures_3,
                banks_0,
                {"l0_emissive",
                    "l0_color",
                    "l0_normal",
                    "l0_tint_mask",
                    "l1_color",
                    "l1_normal",
                    "l1_tint_mask",
                    "l1_gate",
                    "l1_mask",
                    "l2_color",
                    "l2_normal",
                    "l2_tint_mask",
                    "l2_gate",
                    "l2_mask",
                    "l3_color",
                    "l3_normal",
                    "l3_tint_mask",
                    "l3_gate",
                    "l3_mask"},
                {},
                true},
            {"ff25.map.native_surface.8823cb5f",
                textures_4,
                banks_0,
                {"l0_color",
                    "l0_normal",
                    "l0_tint_mask",
                    "l0_emissive",
                    "l1_color",
                    "l1_normal",
                    "l1_tint_mask",
                    "l1_gate",
                    "l1_mask",
                    "l1_height",
                    "l1_emissive",
                    "l2_color",
                    "l2_normal",
                    "l2_tint_mask",
                    "l2_gate",
                    "l2_mask",
                    "l2_height",
                    "l2_emissive",
                    "l3_color",
                    "l3_normal",
                    "l3_tint_mask",
                    "l3_gate",
                    "l3_mask",
                    "l3_height",
                    "l3_emissive"},
                {},
                true},
            {"ff25.map.ordinal_local_surface.primary_depth", textures_0, banks_0, {}, {}, false},
            {"ff25.map.power_layered.surface",
                textures_42,
                banks_0,
                {"l0_color",
                    "l0_normal",
                    "l0_emissive",
                    "l0_ready",
                    "l0_packed",
                    "l0_gate",
                    "l1_color",
                    "l1_normal",
                    "l1_emissive",
                    "l1_ready",
                    "l1_packed",
                    "l1_gate",
                    "l0_mask",
                    "weather_mask"},
                {},
                true},
            {"ff25.map.primary_identity.local_channels", textures_0, banks_0, {}, {}, false},
            {"ff25.map.primary_identity.two_local_channels", textures_0, banks_0, {}, {}, false},
            {"ff25.map.primary_static.c58_one_local_channels", textures_0, banks_0, {}, {}, false},
            {"ff25.map.primary_static.c58_two_local_channels", textures_0, banks_0, {}, {}, false},
            {"ff25.map.primary_static.e7e83e_single_local_channels", textures_0, banks_0, {}, {}, false},
            {"ff25.map.primary_static.four_local_channels", textures_0, banks_0, {}, {}, false},
            {"ff25.map.primary_static.local_channels", textures_0, banks_0, {}, {}, false},
            {"ff25.map.primary_static.ps010ac7_four_secondary_mask_channels", textures_0, banks_0, {}, {}, false},
            {"ff25.map.primary_static.ps010ac7_local_channels", textures_0, banks_0, {}, {}, false},
            {"ff25.map.primary_static.ps010ac7_single_local_channels", textures_0, banks_0, {}, {}, false},
            {"ff25.map.primary_static.ps010ac7_three_local_channels", textures_0, banks_0, {}, {}, false},
            {"ff25.map.primary_static.ps010ac7_three_secondary_mask_channels", textures_0, banks_0, {}, {}, false},
            {"ff25.map.primary_static.ps010ac7_two_height_channels", textures_0, banks_0, {}, {}, false},
            {"ff25.map.primary_static.ps010ac7_two_local_channels", textures_0, banks_0, {}, {}, false},
            {"ff25.map.primary_static.ps010ac7_two_secondary_local_channels", textures_0, banks_0, {}, {}, false},
            {"ff25.map.primary_static.ps010ac7_two_secondary_mask_channels", textures_0, banks_0, {}, {}, false},
            {"ff25.map.primary_static.ps2e4f23_single_local_channels", textures_0, banks_0, {}, {}, false},
            {"ff25.map.primary_static.psb98a8_single_local_channels", bind_map_b98a8_side, banks_0, {"l0_side"}, {}, false},
            {"ff25.map.primary_static.three_local_channels", textures_0, banks_0, {}, {}, false},
            {"ff25.map.primary_static.two_height_channels", textures_0, banks_0, {}, {}, false},
            {"ff25.map.primary_static.two_local_channels", textures_0, banks_0, {}, {}, false},
            {"ff25.map.primary_static.two_mask_channels", textures_0, banks_0, {}, {}, false},
            {"ff25.map.projected_layered.surface",
                textures_0,
                banks_2,
                {"bank0",
                    "bank1",
                    "bank2",
                    "bank3",
                    "bank4",
                    "bank5",
                    "bank6",
                    "bank7",
                    "bank8",
                    "bank9",
                    "bank10",
                    "bank11",
                    "bank12",
                    "bank13",
                    "bank14"},
                {"l0_native_roles", "l1_native_roles", "l2_native_roles", "l3_native_roles", "prefix_native_roles"},
                true},
            {"ff25.map.source_covered_response.primary_depth", textures_0, banks_0, {}, {}, false},
            {"ff25.map.strict_covered_response.primary_depth", textures_0, banks_0, {}, {}, false},
            {"ff25.map.weighted_transmission", textures_0, banks_0, {}, {}, false},
            {"ff25.map.world.interior.primary",
                textures_32,
                banks_0,
                {"interior_array", "interior_mask", "l0_color", "l0_normal", "l0_tint_mask"},
                {},
                true},
            {"ff25.map.world.packed_surface",
                textures_34,
                banks_0,
                {"l0_color",
                    "l0_normal",
                    "l0_emission",
                    "l0_grade",
                    "l0_medium",
                    "l1_gate",
                    "l1_color",
                    "l1_normal",
                    "l1_emission",
                    "l1_mask",
                    "l1_height",
                    "l1_grade",
                    "l1_medium"},
                {},
                true},
            {"ff25.map.world.primary.auxiliary",
                textures_4,
                banks_0,
                {"l0_color",
                    "l0_normal",
                    "l0_tint_mask",
                    "l0_emissive",
                    "l1_color",
                    "l1_normal",
                    "l1_tint_mask",
                    "l1_emissive",
                    "l1_gate",
                    "l1_mask",
                    "l1_height",
                    "l2_color",
                    "l2_normal",
                    "l2_tint_mask",
                    "l2_emissive",
                    "l2_gate",
                    "l2_mask",
                    "l2_height",
                    "l3_color",
                    "l3_normal",
                    "l3_tint_mask",
                    "l3_emissive",
                    "l3_gate",
                    "l3_mask",
                    "l3_height"},
                {},
                true},
            {"ff25.map.world.primary.back_transport",
                textures_27,
                banks_0,
                {"l0_color", "l0_normal", "l0_tint_mask", "l0_emissive", "l0_thin", "l0_side"},
                {},
                true},
            {"ff25.map.world.primary.local_six",
                textures_26,
                banks_0,
                {"l0_color", "l0_normal", "l0_tint_mask", "l0_emissive"},
                {},
                true},
            {"ff25.map.world.primary.ready",
                textures_28,
                banks_0,
                {"l0_color", "l0_normal", "l0_tint_mask", "l0_emissive", "l0_thin", "l0_side"},
                {},
                true},
            {"ff25.map.world.primary.texture_gate",
                textures_4,
                banks_0,
                {"l0_color",
                    "l0_normal",
                    "l0_tint_mask",
                    "l0_emissive",
                    "l1_color",
                    "l1_normal",
                    "l1_tint_mask",
                    "l1_emissive",
                    "l1_gate",
                    "l1_mask",
                    "l1_height",
                    "l2_color",
                    "l2_normal",
                    "l2_tint_mask",
                    "l2_emissive",
                    "l2_gate",
                    "l2_mask",
                    "l2_height",
                    "l3_color",
                    "l3_normal",
                    "l3_tint_mask",
                    "l3_emissive",
                    "l3_gate",
                    "l3_mask",
                    "l3_height"},
                {},
                true},
            {"ff25.map.world.primary.texture_gate_local",
                textures_4,
                banks_0,
                {"l0_color",
                    "l0_normal",
                    "l0_tint_mask",
                    "l0_emissive",
                    "l1_color",
                    "l1_normal",
                    "l1_tint_mask",
                    "l1_emissive",
                    "l1_gate",
                    "l1_mask",
                    "l1_height",
                    "l2_color",
                    "l2_normal",
                    "l2_tint_mask",
                    "l2_emissive",
                    "l2_gate",
                    "l2_mask",
                    "l2_height",
                    "l3_color",
                    "l3_normal",
                    "l3_tint_mask",
                    "l3_emissive",
                    "l3_gate",
                    "l3_mask",
                    "l3_height"},
                {},
                true},
            {"ff25.map.world.world_layered_auxiliary_surface", textures_0, banks_0, {}, {}, false},
            {"ff25.map.world.world_layered_local_surface", textures_0, banks_0, {}, {}, false},
            {"ff25.map.world.world_ready_back_2",
                textures_29,
                banks_0,
                {"l0_color",
                    "l0_normal",
                    "l0_tint_mask",
                    "l0_thin",
                    "l0_side",
                    "l0_emissive",
                    "l1_color",
                    "l1_normal",
                    "l1_tint_mask",
                    "l1_thin",
                    "l1_side",
                    "l1_gate",
                    "l1_mask",
                    "l1_height"},
                {},
                true},
            {"ff25.map.world.world_ready_back_3",
                textures_30,
                banks_0,
                {"l0_color",
                    "l0_normal",
                    "l0_tint_mask",
                    "l0_thin",
                    "l0_side",
                    "l0_emissive",
                    "l1_color",
                    "l1_normal",
                    "l1_tint_mask",
                    "l1_thin",
                    "l1_side",
                    "l1_gate",
                    "l1_mask",
                    "l1_height",
                    "l2_color",
                    "l2_normal",
                    "l2_tint_mask",
                    "l2_thin",
                    "l2_side",
                    "l2_gate",
                    "l2_mask",
                    "l2_height"},
                {},
                true},
            {"ff25.map.world.world_reference_auxiliary_surface",
                textures_26,
                banks_0,
                {"l0_color", "l0_normal", "l0_tint_mask", "l0_emissive"},
                {},
                true},
            {"ff25.map.world.world_reference_local_surface",
                textures_26,
                banks_0,
                {"l0_color", "l0_normal", "l0_tint_mask", "l0_emissive"},
                {},
                true},
            {"ff25.map.world.world_reference_ready_surface",
                textures_28,
                banks_0,
                {"l0_color", "l0_normal", "l0_tint_mask", "l0_emissive", "l0_thin", "l0_side"},
                {},
                true},
            {"ff25.map.world61c7.array.single",
                textures_33,
                banks_0,
                {"interior", "interior_mask", "l0_color", "l0_normal", "l0_tint_mask"},
                {},
                true},
            {"ff25.map.world61c7.cube.single",
                textures_33,
                banks_0,
                {"interior", "interior_mask", "l0_color", "l0_normal", "l0_tint_mask"},
                {},
                true},
            {"ff25.map.world_ecf6.dual",
                textures_31,
                banks_0,
                {"l0_color",
                    "l0_normal",
                    "l0_tint_mask",
                    "l1_color",
                    "l1_normal",
                    "l1_tint_mask",
                    "l1_gate",
                    "l1_mask"},
                {},
                true},
            {"ff25.map.world_side_layers.3ee76fe03578cc45", textures_0, banks_0, {}, {}, false},
            {"ff25.map_world_coverage.485366141b9ba63b", textures_0, banks_0, {}, {}, false},
            {"ff25.map_world_layers.0e7859f75309", textures_0, banks_0, {}, {}, false},
            {"ff25.map_world_layers.1062f269f8ac", textures_0, banks_0, {}, {}, false},
            {"ff25.map_world_layers.12d4c3ba1ada", textures_0, banks_0, {}, {}, false},
            {"ff25.map_world_layers.143b42f65148", textures_0, banks_0, {}, {}, false},
            {"ff25.map_world_layers.165df31fcdc4", textures_0, banks_0, {}, {}, false},
            {"ff25.map_world_layers.214db8708929", textures_0, banks_0, {}, {}, false},
            {"ff25.map_world_layers.23262c4c1b58", textures_0, banks_0, {}, {}, false},
            {"ff25.map_world_layers.271c6819def9", textures_0, banks_0, {}, {}, false},
            {"ff25.map_world_layers.296abd446e42", textures_0, banks_0, {}, {}, false},
            {"ff25.map_world_layers.2ba692a27e69", textures_0, banks_0, {}, {}, false},
            {"ff25.map_world_layers.2ffaeef9e2e9", textures_0, banks_0, {}, {}, false},
            {"ff25.map_world_layers.35449e4a73da", textures_0, banks_0, {}, {}, false},
            {"ff25.map_world_layers.41f635376c67", textures_0, banks_0, {}, {}, false},
            {"ff25.map_world_layers.468989f103ab", textures_0, banks_0, {}, {}, false},
            {"ff25.map_world_layers.4b28570965aa", textures_0, banks_0, {}, {}, false},
            {"ff25.map_world_layers.4bac7c4b1e11", textures_0, banks_0, {}, {}, false},
            {"ff25.map_world_layers.4c259635149a", textures_0, banks_0, {}, {}, false},
            {"ff25.map_world_layers.5008d8ff2ead", textures_0, banks_0, {}, {}, false},
            {"ff25.map_world_layers.5090f302b0c1", textures_0, banks_0, {}, {}, false},
            {"ff25.map_world_layers.55dc96430e23", textures_0, banks_0, {}, {}, false},
            {"ff25.map_world_layers.57c21d849923", textures_0, banks_0, {}, {}, false},
            {"ff25.map_world_layers.57d5860d1944", textures_0, banks_0, {}, {}, false},
            {"ff25.map_world_layers.592987e82ad9", textures_0, banks_0, {}, {}, false},
            {"ff25.map_world_layers.5f0222dcdf9c", textures_0, banks_0, {}, {}, false},
            {"ff25.map_world_layers.6af52656b19e", textures_0, banks_0, {}, {}, false},
            {"ff25.map_world_layers.70e50548944f", textures_0, banks_0, {}, {}, false},
            {"ff25.map_world_layers.7191d1b531d6", textures_0, banks_0, {}, {}, false},
            {"ff25.map_world_layers.74996731e393", textures_0, banks_0, {}, {}, false},
            {"ff25.map_world_layers.76e09661b400", textures_0, banks_0, {}, {}, false},
            {"ff25.map_world_layers.79d3b5ef462b", textures_0, banks_0, {}, {}, false},
            {"ff25.map_world_layers.7b40a706f829", textures_0, banks_0, {}, {}, false},
            {"ff25.map_world_layers.7f2b2ad182a6", textures_0, banks_0, {}, {}, false},
            {"ff25.map_world_layers.80386a9aed39", textures_0, banks_0, {}, {}, false},
            {"ff25.map_world_layers.857991ab42a6", world_displacement_texture, banks_0, {"world_displacement"}, {}, true},
            {"ff25.map_world_layers.87d8dd9bd6cc", textures_0, banks_0, {}, {}, false},
            {"ff25.map_world_layers.8837b51ac912", textures_0, banks_0, {}, {}, false},
            {"ff25.map_world_layers.8b2c1fbdc089", textures_0, banks_0, {}, {}, false},
            {"ff25.map_world_layers.8bc7bfc0949b", textures_0, banks_0, {}, {}, false},
            {"ff25.map_world_layers.8c7a5ea9dec4", textures_0, banks_0, {}, {}, false},
            {"ff25.map_world_layers.8eacd1d7dd45", textures_0, banks_0, {}, {}, false},
            {"ff25.map_world_layers.93cd699f6346", textures_0, banks_0, {}, {}, false},
            {"ff25.map_world_layers.9d2a94edc5f8", textures_0, banks_0, {}, {}, false},
            {"ff25.map_world_layers.9d328e2a5cf6", textures_0, banks_0, {}, {}, false},
            {"ff25.map_world_layers.a34fd7450e28", textures_0, banks_0, {}, {}, false},
            {"ff25.map_world_layers.ae80e6bbf9f4", textures_0, banks_0, {}, {}, false},
            {"ff25.map_world_layers.b2dfc222e3d0", textures_0, banks_0, {}, {}, false},
            {"ff25.map_world_layers.b4dc1a69925b", textures_0, banks_0, {}, {}, false},
            {"ff25.map_world_layers.b505809e52d3", textures_0, banks_0, {}, {}, false},
            {"ff25.map_world_layers.b533c2234181", textures_0, banks_0, {}, {}, false},
            {"ff25.map_world_layers.c1704b664d5c", textures_0, banks_0, {}, {}, false},
            {"ff25.map_world_layers.c19a5df494ff", textures_0, banks_0, {}, {}, false},
            {"ff25.map_world_layers.ca18bfdecab6", textures_0, banks_0, {}, {}, false},
            {"ff25.map_world_layers.d47df6c791e6", textures_0, banks_0, {}, {}, false},
            {"ff25.map_world_layers.d6a824ad101f", textures_0, banks_0, {}, {}, false},
            {"ff25.map_world_layers.dac8c3e6ba3f", textures_0, banks_0, {}, {}, false},
            {"ff25.map_world_layers.e058e924a8f6", textures_0, banks_0, {}, {}, false},
            {"ff25.map_world_layers.e21af5680f84", textures_0, banks_0, {}, {}, false},
            {"ff25.map_world_layers.e5c25ae69524", world_displacement_texture, banks_0, {"world_displacement"}, {}, true},
            {"ff25.map_world_layers.e620fcc03466", textures_0, banks_0, {}, {}, false},
            {"ff25.map_world_layers.e9901d7b8939", textures_0, banks_0, {}, {}, false},
            {"ff25.map_world_layers.eaa874691045", textures_0, banks_0, {}, {}, false},
            {"ff25.map_world_layers.eda65ba2c6b0", textures_0, banks_0, {}, {}, false},
            {"ff25.map_world_layers.ef61df3c094c", textures_0, banks_0, {}, {}, false},
            {"ff25.map_world_layers.f029bd88fc45", textures_0, banks_0, {}, {}, false},
            {"ff25.map_world_layers.fe34d252b661", textures_0, banks_0, {}, {}, false},
            {"ff25.own0065.rgb_response.2a98cd3630ad1647.layers1",
                textures_6,
                banks_0,
                {"l0_transmission",
                    "l0_side",
                    "l0_gate",
                    "l0_weight_mask",
                    "l0_opacity_mask",
                    "l0_color",
                    "l0_normal",
                    "l0_tint_mask",
                    "l0_emissive"},
                {},
                true},
            {"ff25.own0439.rgb_response.inactive_r84.layers1",
                textures_6,
                banks_0,
                {"l0_opacity_mask",
                    "l0_color",
                    "l0_normal",
                    "l0_tint_mask",
                    "l0_emissive",
                    "l0_transmission",
                    "l0_side",
                    "l0_gate",
                    "l0_weight_mask"},
                {},
                true},
            {"ff25.own192.rgb_response.37b77f205df648f9.layers2", textures_5, banks_0, {"l0_opacity_mask"}, {}, true},
            {"ff25.own1a.rgb_response.layers1",
                textures_6,
                banks_0,
                {"l0_transmission",
                    "l0_side",
                    "l0_gate",
                    "l0_weight_mask",
                    "l0_opacity_mask",
                    "l0_color",
                    "l0_normal",
                    "l0_tint_mask",
                    "l0_emissive"},
                {},
                true},
            {"ff25.own4d76.rgb_response.65e9acc136d73d5f.layers1",
                textures_6,
                banks_0,
                {"l0_transmission",
                    "l0_side",
                    "l0_gate",
                    "l0_weight_mask",
                    "l0_opacity_mask",
                    "l0_color",
                    "l0_normal",
                    "l0_tint_mask",
                    "l0_emissive"},
                {},
                true},
            {"ff25.own625.rgb_response.7b975e37769d432a.layers1",
                textures_6,
                banks_0,
                {"l0_transmission",
                    "l0_side",
                    "l0_gate",
                    "l0_weight_mask",
                    "l0_opacity_mask",
                    "l0_color",
                    "l0_normal",
                    "l0_tint_mask",
                    "l0_emissive"},
                {},
                true},
            {"ff25.own653.rgb_response.299a629e8087c32f.layers1",
                textures_6,
                banks_0,
                {"l0_transmission",
                    "l0_side",
                    "l0_gate",
                    "l0_weight_mask",
                    "l0_opacity_mask",
                    "l0_color",
                    "l0_normal",
                    "l0_tint_mask",
                    "l0_emissive"},
                {},
                true},
            {"ff25.own7bfe.rgb_response.3404c40db6f088ad.layers2",
                textures_7,
                banks_0,
                {"l0_transmission",
                    "l0_side",
                    "l0_gate",
                    "l0_weight_mask",
                    "l0_opacity_mask",
                    "l0_color",
                    "l0_normal",
                    "l0_tint_mask",
                    "l0_emissive",
                    "l1_color",
                    "l1_normal",
                    "l1_tint_mask",
                    "l1_gate",
                    "l1_mask"},
                {},
                true},
            {"ff25.own9c.rgb_response.layers1",
                textures_9,
                banks_0,
                {"l0_opacity_mask", "l0_color", "l0_normal", "l0_tint_mask", "l0_emissive"},
                {},
                true},
            {"ff25.own9ef.side_reference", textures_13, banks_0, {"color"}, {}, true},
            {"ff25.owna8ad.rgb_response.0e1a5283000c9ee4.layers1", textures_5, banks_0, {"l0_opacity_mask"}, {}, true},
            {"ff25.owna916.rgb_response.layers1", textures_5, banks_0, {"l0_opacity_mask"}, {}, true},
            {"ff25.ownd1c5.rgb_response.7382f7b05338fb2a.layers1", textures_5, banks_0, {"l0_opacity_mask"}, {}, true},
            {"ff25.owndfdb.rgb_response.4bbe3c0bd95fc912.layers1",
                textures_6,
                banks_0,
                {"l0_transmission",
                    "l0_side",
                    "l0_gate",
                    "l0_weight_mask",
                    "l0_opacity_mask",
                    "l0_color",
                    "l0_normal",
                    "l0_tint_mask",
                    "l0_emissive"},
                {},
                true},
            {"ff25.ps582.wet.single",
                textures_17,
                banks_0,
                {"l0_opacity_mask", "l0_color", "l0_normal", "l0_tint_mask", "l0_emissive"},
                {},
                true},
            {"ff25.r84.0439a171",
                textures_6,
                banks_0,
                {"l0_opacity_mask",
                    "l0_color",
                    "l0_normal",
                    "l0_tint_mask",
                    "l0_emissive",
                    "l0_transmission",
                    "l0_side",
                    "l0_gate",
                    "l0_weight_mask"},
                {},
                true},
            {"ff25.r84.91109fee",
                textures_9,
                banks_0,
                {"l0_opacity_mask", "l0_color", "l0_normal", "l0_tint_mask", "l0_emissive"},
                {},
                true},
            {"ff25.rare917.rgb_response",
                textures_8,
                banks_0,
                {"l0_transmission",
                    "l0_side",
                    "l0_gate",
                    "l0_weight_mask",
                    "l0_opacity_mask",
                    "l0_color",
                    "l0_normal",
                    "l0_tint_mask",
                    "l0_emissive"},
                {},
                true},
            {"ff25.single_texture_59f1", textures_15, banks_0, {"color"}, {}, true},
            {"ff25.skin.f586.multilayer2.strict_loop", textures_0, banks_0, {}, {}, false},
            {"ff25.skin.f586.native_single_layer_preparation", textures_0, banks_0, {}, {}, false},
            {"ff25.skin.f586.side17.single_continuation",
                textures_25,
                banks_0,
                {"l0_transmission",
                    "l0_side",
                    "l0_gate",
                    "l0_weight_mask",
                    "l0_opacity_mask",
                    "l0_color",
                    "l0_normal",
                    "l0_tint_mask",
                    "l0_emissive",
                    "f586c_side"},
                {},
                true},
            {"ff25.skin.f586.single14.strict_reference",
                textures_8,
                banks_0,
                {"l0_transmission",
                    "l0_side",
                    "l0_gate",
                    "l0_weight_mask",
                    "l0_opacity_mask",
                    "l0_color",
                    "l0_normal",
                    "l0_tint_mask",
                    "l0_emissive"},
                {},
                true},
            {"ff25.transmission.single_layer_optical", textures_0, banks_0, {}, {}, false},
            {"ff25.weapon.f74.null_context_reference",
                textures_weapon_f74_reference,
                banks_0,
                {"color", "normal", "tint_mask", "l0_auxiliary", "l1_camo_coverage", "l2_camo_coverage"},
                {},
                true},
            {"ff25.weapon.fb94.native_direct", textures_1, banks_0, {"color", "normal", "tint_mask"}, {}, true},
            {"ff25_visibility_encoded_ready", textures_71, banks_0, {"l0_ready"}, {}, true},
            {"layer_state_layered_0",
                textures_67,
                banks_0,
                {"l0_color", "l0_normal", "l0_mask", "l0_tint", "l0_side", "l0_gate"},
                {},
                true},
            {"layer_state_layered_1",
                textures_68,
                banks_0,
                {"l1_color", "l1_normal", "l1_mask", "l1_tint", "l1_side", "l1_gate"},
                {},
                true},
            {"layer_state_layered_2",
                textures_69,
                banks_0,
                {"l2_color", "l2_normal", "l2_mask", "l2_tint", "l2_side", "l2_gate"},
                {},
                true},
            {"layer_state_layered_3",
                textures_70,
                banks_0,
                {"l3_color", "l3_normal", "l3_mask", "l3_tint", "l3_side", "l3_gate"},
                {},
                true},
            {"layer_state_prevariants_0",
                textures_75,
                banks_0,
                {"l0_color", "l0_normal", "l0_tint", "l0_side", "l0_gate", "l0_alpha", "l0_height"},
                {},
                true},
            {"layer_state_prevariants_1",
                textures_76,
                banks_0,
                {"l1_color", "l1_normal", "l1_tint", "l1_side", "l1_gate", "l1_alpha"},
                {},
                true},
            {"layer_state_prevariants_2",
                textures_77,
                banks_0,
                {"l2_color", "l2_normal", "l2_tint", "l2_side", "l2_gate", "l2_alpha"},
                {},
                true},
            {"layer_state_prevariants_3",
                textures_78,
                banks_0,
                {"l3_color", "l3_normal", "l3_tint", "l3_side", "l3_gate", "l3_alpha"},
                {},
                true},
            {"layer_state_single_0",
                textures_72,
                banks_0,
                {"l0_color", "l0_normal", "l0_tint", "l0_side", "l0_gate", "l0_height"},
                {},
                true},
            {"layer_state_single_1",
                textures_73,
                banks_0,
                {"l1_color", "l1_normal", "l1_tint", "l1_side", "l1_gate"},
                {},
                true},
            {"layer_state_single_2",
                textures_74,
                banks_0,
                {"l2_color", "l2_normal", "l2_tint", "l2_side", "l2_gate"},
                {},
                true},
        };
        const auto found = std::ranges::lower_bound(programs, program, {}, &CodProgramImages::id);
        return found != std::end(programs) && found->id == program ? found : nullptr;
    }
}
