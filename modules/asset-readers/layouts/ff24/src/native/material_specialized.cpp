#include <qcodex/localization/message.hpp>
#include "material_specialized.hpp"
#include <bit>
#include <cmath>
namespace qcodex::asset_readers::ff24::native::rules {
    namespace {
        bool zero(ByteSpan bytes) {
            return std::ranges::all_of(bytes, [](auto value) {
                return value == 0;
            });
        }
        bool identity_uv(const Block &uv) {
            return zero(ByteSpan(uv).subspan(4, 8)) &&
                std::equal(uv.begin() + 12, uv.end(), std::array<std::uint8_t, 4>{0, 60, 0, 60}.begin());
        }
        bool eye_float(
            const Block &value, std::size_t offset, float &operation_output, RuleFailure &operation_failure) {
            std::uint32_t read_1;
            if (diagnostics::Failure read_1_failure; !u32(value, offset, read_1, read_1_failure)) {
                operation_failure = read_1_failure;
                return false;
            }
            const auto x = std::bit_cast<float>(read_1);
            if (!std::isfinite(x) || x < 0.f) {
                operation_failure = Issue{"eye_parameter",
                    qcodex::localization::message(
                        "message.material-specialized.static_eye_parameter_exceeds_recovered_nonnegative_finite_range")};
                return false;
            }
            operation_output = std::move(x);
            return true;
        }
        bool base_configuration(const Input &native,
            std::string_view pixel,
            std::size_t start,
            const State &surface,
            const Block &coefficients,
            const Block &tint,
            bool has_color,
            bool has_normal,
            MaterialSurfaceConfiguration &operation_output,
            RuleFailure &operation_failure) {
            Block read_1;
            if (!native.constant(0, 36, read_1, operation_failure)) {
                return false;
            }
            const auto &flags = std::move(read_1);
            std::optional<std::uint32_t> color, normal;
            if (has_color) {
                std::uint32_t read_2;
                if (!native.texture(0, start, read_2, operation_failure)) {
                    return false;
                }
                color = read_2;
            }
            if (has_normal) {
                std::uint32_t read_3;
                if (!native.texture(4, start + 16, read_3, operation_failure)) {
                    return false;
                }
                normal = read_3;
            }
            std::array<std::uint32_t, 4> read_4;
            if (!words(flags, read_4, operation_failure)) {
                return false;
            }
            std::optional<std::string> read_5;
            if (!projection(native, read_5, operation_failure)) {
                return false;
            }
            MaterialSurfaceConfiguration prepared;
            prepared.color = color;
            prepared.normal = normal;
            prepared.vertex_alpha = false;
            prepared.tint = has_color ? material_evidence_floats(squared_rgb(tint)) : std::array<double, 3>{1, 1, 1};
            prepared.uv_words = std::move(read_4);
            prepared.height_prepass = false;
            prepared.techset_projection = std::move(read_5);
            prepared.normal_strength = has_normal ? float(coefficients[6]) / 255.f : 0.f;
            prepared.smoothness_scale = has_normal ? float(coefficients[4]) / 255.f : 0.f;
            prepared.smoothness_bias = has_normal ? float(coefficients[5]) / 255.f : 0.35f;
            prepared.reflectance_scale = has_color ? float(coefficients[0]) / 255.f : 0.f;
            prepared.reflectance_bias = has_color ? float(coefficients[1]) / 255.f
                                                  : float(std::bit_cast<double>(std::uint64_t(0x3fa23c0be0000000)));
            prepared.two_sided = surface.two_sided;
            prepared.pixel_shader = pixel;
            prepared.native_displacement = false;
            prepared.texture_start = start;
            prepared.premultiplied = false;

            operation_output = std::move(prepared);
            return true;
        }
    } // namespace
    bool eye_configuration(const Input &native,
        const MaterialTechnique &technique,
        MaterialEyeConfiguration &operation_output,
        RuleFailure &operation_failure) {
        const bool read_1 = stage_matches(technique, "ps", eye_PS_COMPACT);
        const bool compact = read_1;
        const auto vertex = compact ? eye_VS_COMPACT : eye_VS;
        const bool read_2 = stage_matches(technique, "vs", vertex);
        if (!read_2) {
            operation_failure = Issue{"vertex_shader",
                qcodex::localization::message("message.material-specialized.eye_record_or_complete_color_vs_differs")};
            return false;
        }

        const auto *read_3 = native.technique(0);
        const auto *prepass = read_3;
        if (!prepass) {
            operation_failure = Issue{"prepass",
                qcodex::localization::message("message.material-specialized.eye_opaque_depth_prepass_is_absent")};
            return false;
        }
        const bool read_4 = stage_matches(*prepass, "ps", eye_PREPASS_PS);
        bool condition_read_6 = static_cast<bool>(!read_4);
        if (!condition_read_6) {
            const bool read_5 = stage_matches(*prepass, "vs", eye_PREPASS_VS);
            condition_read_6 = static_cast<bool>(!read_5);
        }
        if (condition_read_6) {
            operation_failure = Issue{"prepass",
                qcodex::localization::message(
                    "message.material-specialized.complete_eye_depth_ps_vs_is_not_recovered")};
            return false;
        }

        State color;
        if (!state(technique, color, operation_failure)) {
            return false;
        }
        State depth;
        if (!state(*prepass, depth, operation_failure)) {
            return false;
        }
        const auto &color_header = technique.header;
        const auto &depth_header = prepass->header;
        bool condition_read_19 = static_cast<bool>(color.blend != "opaque");
        if (!condition_read_19) {
            bool condition_read_18 = static_cast<bool>(color.color_mask != 15);
            if (!condition_read_18) {
                bool condition_read_17 = static_cast<bool>(color.two_sided);
                if (!condition_read_17) {
                    bool condition_read_16 = static_cast<bool>(!color.depth_test);
                    if (!condition_read_16) {
                        bool condition_read_15 = static_cast<bool>(depth.blend != "opaque");
                        if (!condition_read_15) {
                            bool condition_read_14 = static_cast<bool>(depth.two_sided);
                            if (!condition_read_14) {
                                bool condition_read_13 = static_cast<bool>(!depth.depth_test);
                                if (!condition_read_13) {
                                    bool condition_read_12 = static_cast<bool>(!depth.depth_write);
                                    if (!condition_read_12) {
                                        std::uint64_t read_9;
                                        if (diagnostics::Failure read_9_failure; !u64(
                                                color_header, technique.coordinates().raster, read_9, read_9_failure)) {
                                            operation_failure = read_9_failure;
                                            return false;
                                        }
                                        bool condition_read_11 = static_cast<bool>(read_9 != 0x801);
                                        if (!condition_read_11) {
                                            std::uint64_t read_10;
                                            if (diagnostics::Failure read_10_failure; !u64(depth_header,
                                                    prepass->coordinates().raster,
                                                    read_10,
                                                    read_10_failure)) {
                                                operation_failure = read_10_failure;
                                                return false;
                                            }
                                            condition_read_11 = static_cast<bool>(read_10 != 0xe01);
                                        }
                                        condition_read_12 = static_cast<bool>(condition_read_11);
                                    }
                                    condition_read_13 = static_cast<bool>(condition_read_12);
                                }
                                condition_read_14 = static_cast<bool>(condition_read_13);
                            }
                            condition_read_15 = static_cast<bool>(condition_read_14);
                        }
                        condition_read_16 = static_cast<bool>(condition_read_15);
                    }
                    condition_read_17 = static_cast<bool>(condition_read_16);
                }
                condition_read_18 = static_cast<bool>(condition_read_17);
            }
            condition_read_19 = static_cast<bool>(condition_read_18);
        }
        if (condition_read_19) {
            operation_failure = Issue{"state",
                qcodex::localization::message(
                    "message.material-specialized.eye_color_depth_state_exceeds_recovered_combination")};
            return false;
        }

        const std::size_t count = compact ? 6 : 8, start = 36 + 16 * count;
        bool condition_read_22 = static_cast<bool>(native.table38.size() != count);
        if (!condition_read_22) {
            bool condition_read_21 = static_cast<bool>(native.table28.size() != 8);
            if (!condition_read_21) {
                std::uint32_t read_20;
                if (diagnostics::Failure read_20_failure; !native.fields.descriptor_word(read_20, read_20_failure)) {
                    operation_failure = read_20_failure;
                    return false;
                }
                condition_read_21 = static_cast<bool>(read_20 != start + 32);
            }
            condition_read_22 = static_cast<bool>(condition_read_21);
        }
        if (condition_read_22) {
            operation_failure = Issue{"layout",
                qcodex::localization::message(
                    "message.material-specialized.eye_gpu_record_differs_from_program_specific_layout")};
            return false;
        }

        Block read_23;
        if (!native.constant(36, 52, read_23, operation_failure)) {
            return false;
        }
        const auto &flags = std::move(read_23);
        Block read_24;
        if (!native.constant(81, compact ? 84 : 116, read_24, operation_failure)) {
            return false;
        }
        const auto &iris = std::move(read_24);
        Block read_25;
        if (!native.constant(82, compact ? 100 : 132, read_25, operation_failure)) {
            return false;
        }
        const auto &controls = std::move(read_25);
        Block read_26;
        if (!native.constant(83, compact ? 116 : 148, read_26, operation_failure)) {
            return false;
        }
        const auto &tint = std::move(read_26);
        std::uint32_t read_27;
        if (diagnostics::Failure read_27_failure; !u32(flags, 0, read_27, read_27_failure)) {
            operation_failure = read_27_failure;
            return false;
        }
        bool condition_read_32 =
            static_cast<bool>((read_27 & ~std::uint32_t(0x40000000)) != (compact ? 0x0c020010u : 0x0c020002u));
        if (!condition_read_32) {
            std::uint32_t read_28;
            if (diagnostics::Failure read_28_failure; !u32(flags, 4, read_28, read_28_failure)) {
                operation_failure = read_28_failure;
                return false;
            }
            bool condition_read_31 =
                static_cast<bool>((read_28 & ~std::uint32_t(1)) != (compact ? 0x00040080u : 0x000c009au));
            if (!condition_read_31) {
                bool condition_read_30 = static_cast<bool>(!zero(ByteSpan(flags).subspan(8)));
                if (!condition_read_30) {
                    std::uint32_t read_29;
                    if (diagnostics::Failure read_29_failure; !u32(iris, 12, read_29, read_29_failure)) {
                        operation_failure = read_29_failure;
                        return false;
                    }
                    condition_read_30 = static_cast<bool>(read_29 != 0);
                }
                condition_read_31 = static_cast<bool>(condition_read_30);
            }
            condition_read_32 = static_cast<bool>(condition_read_31);
        }
        if (condition_read_32) {
            operation_failure = Issue{"eye_control",
                qcodex::localization::message(
                    "message.material-specialized.eye_axis_coverage_or_base_coefficient_branch_is_unrecovered")};
            return false;
        }

        float read_33;
        if (!eye_float(iris, 0, read_33, operation_failure)) {
            return false;
        }
        float read_34;
        if (!eye_float(iris, 4, read_34, operation_failure)) {
            return false;
        }
        const std::array radial = {read_33, read_34};
        float read_35;
        if (!eye_float(controls, 0, read_35, operation_failure)) {
            return false;
        }
        float read_36;
        if (!eye_float(controls, 4, read_36, operation_failure)) {
            return false;
        }
        float read_37;
        if (!eye_float(controls, 8, read_37, operation_failure)) {
            return false;
        }
        float read_38;
        if (!eye_float(controls, 12, read_38, operation_failure)) {
            return false;
        }
        const std::array control = {read_35, read_36, read_37, read_38};
        if (radial[0] <= 0.f || radial[0] >= 1.f || radial[1] <= 0.f || control[0] <= 0.f ||
            control[0] * 0.1679999977350235f >= 0.20000000298023224f) {
            operation_failure = Issue{"eye_parameter",
                qcodex::localization::message(
                    "message.material-specialized.eye_radial_transform_has_an_invalid_denominator_or_radius")};
            return false;
        }
        std::uint32_t read_39;
        if (!native.texture(0, start, read_39, operation_failure)) {
            return false;
        }
        std::uint32_t read_40;
        if (!native.texture(4, start + 4, read_40, operation_failure)) {
            return false;
        }
        float read_41;
        if (!eye_float(tint, 0, read_41, operation_failure)) {
            return false;
        }
        float read_42;
        if (!eye_float(tint, 4, read_42, operation_failure)) {
            return false;
        }
        operation_output = MaterialEyeConfiguration{read_39,
            read_40,
            material_evidence_floats(radial),
            material_evidence_floats(control),
            {read_41, read_42},
            {float(tint[8]) / 255.f, float(tint[9]) / 255.f},
            float(tint[14]) / 255.f,
            compact};
        return true;
    }
    bool channel_atlas_configuration(const Input &native,
        const MaterialTechnique &technique,
        MaterialSurfaceConfiguration &output,
        RuleFailure &failure) {
        const auto *prepass = native.technique(0);
        if (!prepass || !stage_matches(*prepass, "ps", r_PREPASS) ||
            !stage_matches(*prepass, "vs", r_PREPASS_SH_TRIANGLES_VS)) {
            failure = Issue{"prepass", "The channel-atlas reference path requires its complete native depth PS/VS"};
            return false;
        }
        State surface, depth;
        if (!state(technique, surface, failure) || !state(*prepass, depth, failure)) {
            return false;
        }
        if (depth.blend != "opaque" || depth.two_sided || !depth.depth_test || !depth.depth_write) {
            failure = Issue{"state", "The channel-atlas depth state differs from its recovered opaque path"};
            return false;
        }
        Block flags, controls, coefficients, tint, uv;
        if (!native.constant(0, 36, flags, failure) || !native.constant(36, 484, controls, failure) ||
            !native.constant(4, 100, coefficients, failure) || !native.constant(12, 228, tint, failure) ||
            !native.constant(16, 292, uv, failure)) {
            return false;
        }
        std::array<std::uint32_t, 4> base_words, control_words;
        if (!words(flags, base_words, failure) || !words(controls, control_words, failure)) {
            return false;
        }
        // 原生 d11 PS 的已证实际启用组合：基础颜色/法线、无额外层/发光/覆盖输入。
        if (base_words[0] != 0x01e02830 || base_words[1] != 0 ||
            control_words != std::array<std::uint32_t, 4>{0x0c020002, 0x00080098, 0, 0}) {
            failure = Issue{"channel_atlas_controls", "The channel-atlas material enables an unrecovered base branch"};
            return false;
        }
        for (std::uint8_t layer = 1; layer <= 3; ++layer) {
            Block value;
            if (!native.constant(layer, 36 + 16 * layer, value, failure)) {
                return false;
            }
            if (!zero(value)) {
                failure = Issue{"layers", "Additional channel-atlas material layers are not recovered"};
                return false;
            }
        }
        if (!identity_uv(uv) || coefficients[2] != 1 || coefficients[3] != 1) {
            failure = Issue{"uv", "The channel-atlas base requires an unrecovered UV sequence or time transform"};
            return false;
        }
        for (const auto bits : std::array<std::uint16_t, 5>{std::uint16_t((base_words[2] << 4) & 32752),
                 std::uint16_t((base_words[2] >> 7) & 32752),
                 std::uint16_t((base_words[2] >> 22) << 5),
                 std::uint16_t(base_words[3]),
                 std::uint16_t(base_words[3] >> 16)}) {
            if ((bits & 0x7c00) == 0x7c00) {
                failure = Issue{"uv", "The channel-atlas base UV contains a non-finite half"};
                return false;
            }
        }
        return base_configuration(
            native, r_PS_CHANNEL_ATLAS, 548, surface, coefficients, tint, true, true, output, failure);
    }
    bool watch_rtt_configuration(const Input &native,
        const MaterialTechnique &technique,
        MaterialSurfaceConfiguration &output,
        RuleFailure &failure) {
        const auto *prepass = native.technique(0);
        if (!prepass || !stage_matches(*prepass, "ps", r_PREPASS) ||
            !stage_matches(*prepass, "vs", r_PREPASS_SH_TRIANGLES_VS)) {
            failure = Issue{"prepass", "The watch RTT path requires its complete native depth PS/VS"};
            return false;
        }
        State surface, depth;
        if (!state(technique, surface, failure) || !state(*prepass, depth, failure)) {
            return false;
        }
        if (depth.blend != "opaque" || depth.two_sided || !depth.depth_test || !depth.depth_write) {
            failure = Issue{"state", "The watch RTT depth state differs from its recovered opaque path"};
            return false;
        }
        // 原始 PS 全 CFG 的当前来源特化：N.xy=0、G=.35、AO=1、MFP=0；不套用 FF25 控制字。
        struct Constant {
            std::uint8_t resource;
            std::size_t offset;
            std::array<std::uint32_t, 4> expected;
        };
        constexpr std::array<Constant, 6> required{{
            {0, 36, {0x01e00800, 0, 0x001e03c0, 0}},
            {4, 100, {0x01010000, 0, 0x000018e7, 0x001c03c0}},
            {8, 164, {0x00ffffff, 0x701c0380, 0x781e03c0, 0x20443bef}},
            {12, 228, {0x00ffffff, 0, 0x3c003c00, 0x3c003c00}},
            {16, 292, {0, 0, 0, 0x3c003c00}},
            {36, 484, {0x0c020042, 0x00081391, 0, 0}},
        }};
        Block coefficients, tint;
        for (const auto &item : required) {
            Block bytes;
            std::array<std::uint32_t, 4> actual;
            if (!native.constant(item.resource, item.offset, bytes, failure) || !words(bytes, actual, failure)) {
                return false;
            }
            if (actual != item.expected) {
                failure = Issue{"watch_rtt_controls", "The watch RTT source enables an unrecovered local branch"};
                return false;
            }
            if (item.resource == 4) {
                coefficients = bytes;
            } else if (item.resource == 12) {
                tint = bytes;
            }
        }
        for (std::uint8_t layer = 1; layer <= 3; ++layer) {
            Block value;
            if (!native.constant(layer, 36 + 16 * layer, value, failure)) {
                return false;
            }
            if (!zero(value)) {
                failure = Issue{"layers", "Additional watch RTT material layers are not recovered"};
                return false;
            }
        }
        return base_configuration(
            native, r_PS_WATCH_RTT, 564, surface, coefficients, tint, false, false, output, failure);
    }
    bool transmission_configuration(const Input &native,
        const MaterialTechnique &technique,
        MaterialSurfaceConfiguration &operation_output,
        RuleFailure &operation_failure) {
        /// @brief 已证 SH 分支只启用 resource38.a 厚度；不接受其它层、控制字或未知 VS。
        const bool sh_transmission = stage_matches(technique, "ps", r_PS_SH_TRANSMISSION);
        const bool layered = sh_transmission || stage_matches(technique, "ps", r_PS_LAYERED_TRANSMISSION);
        const auto pixel = sh_transmission ? r_PS_SH_TRANSMISSION
            : layered                      ? r_PS_LAYERED_TRANSMISSION
                                           : r_PS_TRANSMISSION;
        const bool read_2 = stage_matches(technique, "vs", layered ? r_VS_LAYERED_TRANSMISSION : r_VS_TRANSMISSION);
        if (!read_2) {
            operation_failure = Issue{"transmission_vs",
                qcodex::localization::message(
                    "message.material-specialized.transmission_vertex_color_uv_program_is_not_recovered")};
            return false;
        }

        State surface;
        if (!state(technique, surface, operation_failure)) {
            return false;
        }
        const auto &th = technique.header;
        bool condition_read_8 = static_cast<bool>(surface.blend != "scene_composite");
        if (!condition_read_8) {
            bool condition_read_7 = static_cast<bool>(surface.color_mask != 15);
            if (!condition_read_7) {
                bool condition_read_6 = static_cast<bool>(!surface.depth_test);
                if (!condition_read_6) {
                    bool condition_read_5 = static_cast<bool>(surface.depth_write);
                    if (!condition_read_5) {
                        std::uint64_t read_4;
                        if (diagnostics::Failure read_4_failure;
                            !u64(th, technique.coordinates().blend, read_4, read_4_failure)) {
                            operation_failure = read_4_failure;
                            return false;
                        }
                        condition_read_5 = static_cast<bool>(read_4 != 0x580b0);
                    }
                    condition_read_6 = static_cast<bool>(condition_read_5);
                }
                condition_read_7 = static_cast<bool>(condition_read_6);
            }
            condition_read_8 = static_cast<bool>(condition_read_7);
        }
        if (condition_read_8) {
            operation_failure = Issue{"state",
                qcodex::localization::message(
                    "message.material-specialized.transmission_does_not_use_recovered_dual_source_rgb_read_only_depth_state")};
            return false;
        }

        bool condition_read_11 = static_cast<bool>(native.table38.size() != 32);
        if (!condition_read_11) {
            bool condition_read_10 = static_cast<bool>(native.table28.size() != 37);
            if (!condition_read_10) {
                std::uint32_t read_9;
                if (diagnostics::Failure read_9_failure; !native.fields.descriptor_word(read_9, read_9_failure)) {
                    operation_failure = read_9_failure;
                    return false;
                }
                condition_read_10 = static_cast<bool>(read_9 != 696);
            }
            condition_read_11 = static_cast<bool>(condition_read_10);
        }
        if (condition_read_11) {
            operation_failure = Issue{"layout",
                qcodex::localization::message(
                    "message.material-specialized.transmission_gpu_record_differs_from_recovered_layout")};
            return false;
        }

        Block read_12;
        if (!native.constant(0, 36, read_12, operation_failure)) {
            return false;
        }
        const auto &flags = std::move(read_12);
        Block read_13;
        if (!native.constant(36, 484, read_13, operation_failure)) {
            return false;
        }
        const auto &controls = std::move(read_13);
        std::uint32_t control;
        if (diagnostics::Failure control_failure; !u32(controls, 0, control, control_failure)) {
            operation_failure = control_failure;
            return false;
        }
        const bool has_layer = !sh_transmission && layered && control == 0x0c020880;
        const std::uint32_t expected = sh_transmission ? 0x01e00c30
            : has_layer                                ? 0x01e02430
            : layered                                  ? 0x01e02c30
                                                       : 0x01e00430;
        bool known = control == 0x0c020042;
        if (sh_transmission) {
            std::uint32_t controls_second_word;
            if (diagnostics::Failure control_failure; !u32(controls, 4, controls_second_word, control_failure)) {
                operation_failure = control_failure;
                return false;
            }
            known = control == 0x0c020044 && controls_second_word == 0x000a0018 &&
                zero(ByteSpan(controls).subspan(8)) && surface.two_sided;
        } else if (layered) {
            bool condition_read_16 = static_cast<bool>((control == 0x0c020040 || control == 0x0c020880));
            if (condition_read_16) {
                std::uint32_t read_14;
                if (diagnostics::Failure read_14_failure; !u32(controls, 4, read_14, read_14_failure)) {
                    operation_failure = read_14_failure;
                    return false;
                }
                bool condition_read_15 = static_cast<bool>(read_14 == (has_layer ? 0x80018u : 0x80019u));
                if (condition_read_15) {
                    condition_read_15 = static_cast<bool>(zero(ByteSpan(controls).subspan(8)) && !surface.two_sided);
                }
                condition_read_16 = static_cast<bool>(condition_read_15);
            }
            if (condition_read_16) {
                known = true;
            } else {
                known = false;
            }
        }
        std::uint32_t read_17;
        if (diagnostics::Failure read_17_failure; !u32(flags, 0, read_17, read_17_failure)) {
            operation_failure = read_17_failure;
            return false;
        }
        bool condition_read_24 = static_cast<bool>(read_17 != expected);
        if (!condition_read_24) {
            std::uint32_t read_18;
            if (diagnostics::Failure read_18_failure; !u32(flags, 4, read_18, read_18_failure)) {
                operation_failure = read_18_failure;
                return false;
            }
            bool condition_read_23 = static_cast<bool>(read_18);
            if (!condition_read_23) {
                std::uint32_t read_19;
                if (diagnostics::Failure read_19_failure; !u32(flags, 8, read_19, read_19_failure)) {
                    operation_failure = read_19_failure;
                    return false;
                }
                bool condition_read_22 = static_cast<bool>(read_19 != 0x001e03c0);
                if (!condition_read_22) {
                    std::uint32_t read_20;
                    if (diagnostics::Failure read_20_failure; !u32(flags, 12, read_20, read_20_failure)) {
                        operation_failure = read_20_failure;
                        return false;
                    }
                    bool condition_read_21 = static_cast<bool>(read_20);
                    if (!condition_read_21) {
                        condition_read_21 = static_cast<bool>(!known);
                    }
                    condition_read_22 = static_cast<bool>(condition_read_21);
                }
                condition_read_23 = static_cast<bool>(condition_read_22);
            }
            condition_read_24 = static_cast<bool>(condition_read_23);
        }
        if (condition_read_24) {
            operation_failure = Issue{"transmission_controls",
                qcodex::localization::message(
                    "message.material-specialized.transmission_contains_unrecovered_layer_coverage_or_thickness_controls")};
            return false;
        }

        for (std::uint8_t i = 1; i <= 3; ++i) {
            if (i == 1 && has_layer) {
                continue;
            }
            Block read_25;
            if (!native.constant(i, 36 + 16 * i, read_25, operation_failure)) {
                return false;
            }
            if (!zero(ByteSpan(std::move(read_25)).first(8))) {
                operation_failure = Issue{"layers",
                    qcodex::localization::message(
                        "message.material-specialized.additional_transmission_material_layers_are_unrecovered")};
                return false;
            }
        }
        Block read_26;
        if (!native.constant(16, 292, read_26, operation_failure)) {
            return false;
        }
        const auto &uv = std::move(read_26);
        Block read_27;
        if (!native.constant(4, 100, read_27, operation_failure)) {
            return false;
        }
        const auto &coefficients = std::move(read_27);
        Block read_28;
        if (!native.constant(12, 228, read_28, operation_failure)) {
            return false;
        }
        const auto &tint = std::move(read_28);
        if (!identity_uv(uv) || coefficients[2] != 1 || coefficients[3] != 1 || tint[0] != 255 || tint[1] != 255 ||
            tint[2] != 255) {
            operation_failure = Issue{"transmission_uv",
                qcodex::localization::message(
                    "message.material-specialized.transmission_requires_unrecovered_uv_sequence_or_tint")};
            return false;
        }
        Block read_29;
        if (!native.constant(8, 164, read_29, operation_failure)) {
            return false;
        }
        const auto &absorption = std::move(read_29);
        std::uint32_t packed;
        if (diagnostics::Failure packed_failure; !u32(absorption, 8, packed, packed_failure)) {
            operation_failure = packed_failure;
            return false;
        }
        float factor;
        if (!positive_half((packed >> 7) & 32752, factor, operation_failure)) {
            return false;
        }
        std::optional<MaterialThickness> thickness;
        std::optional<MaterialTransmissionLayer> layer;
        std::optional<std::uint32_t> coverage;
        if (layered && !has_layer) {
            std::uint32_t read_30;
            if (!native.texture(38, 672, read_30, operation_failure)) {
                return false;
            }
            float read_31;
            if (!positive_half((packed << 4) & 32752, read_31, operation_failure)) {
                return false;
            }
            thickness = MaterialThickness{read_30, read_31};
        }
        if (has_layer) {
            Block read_32;
            if (!native.constant(1, 52, read_32, operation_failure)) {
                return false;
            }
            const auto &lf = std::move(read_32);
            std::uint32_t read_33;
            if (diagnostics::Failure read_33_failure; !u32(lf, 0, read_33, read_33_failure)) {
                operation_failure = read_33_failure;
                return false;
            }
            bool condition_read_39 = static_cast<bool>(read_33 != 0x01e02c30);
            if (!condition_read_39) {
                std::uint32_t read_34;
                if (diagnostics::Failure read_34_failure; !u32(lf, 4, read_34, read_34_failure)) {
                    operation_failure = read_34_failure;
                    return false;
                }
                bool condition_read_38 = static_cast<bool>(read_34 != 4);
                if (!condition_read_38) {
                    std::uint32_t read_35;
                    if (diagnostics::Failure read_35_failure; !u32(lf, 8, read_35, read_35_failure)) {
                        operation_failure = read_35_failure;
                        return false;
                    }
                    bool condition_read_37 = static_cast<bool>(read_35 != 0x001e03c0);
                    if (!condition_read_37) {
                        std::uint32_t read_36;
                        if (diagnostics::Failure read_36_failure; !u32(lf, 12, read_36, read_36_failure)) {
                            operation_failure = read_36_failure;
                            return false;
                        }
                        condition_read_37 = static_cast<bool>(read_36);
                    }
                    condition_read_38 = static_cast<bool>(condition_read_37);
                }
                condition_read_39 = static_cast<bool>(condition_read_38);
            }
            if (condition_read_39) {
                operation_failure = Issue{"layers",
                    qcodex::localization::message(
                        "message.material-specialized.second_transmission_layer_uses_unrecovered_blend_or_field_branches")};
                return false;
            }

            Block read_40;
            if (!native.constant(17, 308, read_40, operation_failure)) {
                return false;
            }
            const auto &luv = std::move(read_40);
            Block read_41;
            if (!native.constant(5, 116, read_41, operation_failure)) {
                return false;
            }
            const auto &coeff = std::move(read_41);
            if (!identity_uv(luv) || coeff[2] != 1 || coeff[3] != 1) {
                operation_failure = Issue{"layers_uv",
                    qcodex::localization::message(
                        "message.material-specialized.second_transmission_layer_requires_nonidentity_or_sequence_uv")};
                return false;
            }
            Block read_42;
            if (!native.constant(13, 244, read_42, operation_failure)) {
                return false;
            }
            const auto &lt = std::move(read_42);
            Block read_43;
            if (!native.constant(9, 180, read_43, operation_failure)) {
                return false;
            }
            const auto &la = std::move(read_43);
            std::uint32_t lp;
            if (diagnostics::Failure lp_failure; !u32(la, 8, lp, lp_failure)) {
                operation_failure = lp_failure;
                return false;
            }
            std::uint32_t read_44;
            if (!native.texture(1, 552, read_44, operation_failure)) {
                return false;
            }
            std::uint32_t read_45;
            if (!native.texture(5, 568, read_45, operation_failure)) {
                return false;
            }
            std::uint32_t read_46;
            if (!native.texture(35, 660, read_46, operation_failure)) {
                return false;
            }
            float read_47;
            if (!positive_half((lp >> 7) & 32752, read_47, operation_failure)) {
                return false;
            }
            std::uint32_t read_48;
            if (!native.texture(39, 676, read_48, operation_failure)) {
                return false;
            }
            float read_49;
            if (!positive_half((lp << 4) & 32752, read_49, operation_failure)) {
                return false;
            }
            MaterialTransmissionLayer prepared_layer;
            prepared_layer.color = read_44;
            prepared_layer.normal = read_45;
            prepared_layer.tint = material_evidence_floats(squared_rgb(lt));
            prepared_layer.normal_strength = float(coeff[6]) / 255.f;
            prepared_layer.smoothness_scale = float(coeff[4]) / 255.f;
            prepared_layer.smoothness_bias = float(coeff[5]) / 255.f;
            prepared_layer.reflectance_scale = float(coeff[0]) / 255.f;
            prepared_layer.reflectance_bias = float(coeff[1]) / 255.f;
            prepared_layer.absorption = read_46;
            prepared_layer.absorption_tint = material_evidence_floats(squared_rgb(la));
            prepared_layer.absorption_factor = read_47;
            prepared_layer.thickness = MaterialThickness{read_48, read_49};

            layer = std::move(prepared_layer);
        }
        MaterialSurfaceConfiguration config;
        if (!base_configuration(
                native, pixel, 548, surface, coefficients, tint, true, true, config, operation_failure)) {
            return false;
        }
        config.vertex_alpha = true;
        config.uv_words = {0, 0, 0x001e03c0, 0};
        std::uint32_t image;
        if (!native.texture(34, 656, image, operation_failure)) {
            return false;
        }
        if (has_layer) {
            std::uint32_t read_50;
            if (!native.texture(50, 688, read_50, operation_failure)) {
                return false;
            }
            coverage = read_50;
        }
        config.transmission = MaterialTransmission{image,
            material_evidence_floats(squared_rgb(absorption)),
            factor,
            std::move(thickness),
            coverage,
            std::move(layer)};
        std::uint32_t read_51;
        if (diagnostics::Failure read_51_failure; !u32(flags, 0, read_51, read_51_failure)) {
            operation_failure = read_51_failure;
            return false;
        }
        std::optional<MaterialEmission> read_52;
        if (!emission(native, 0, read_51, read_52, operation_failure)) {
            return false;
        }
        config.emission = std::move(read_52);
        operation_output = std::move(config);
        return true;
    }
    bool premultiplied_configuration(const Input &native,
        const MaterialTechnique &technique,
        MaterialSurfaceConfiguration &operation_output,
        RuleFailure &operation_failure) {
        const bool read_1 = stage_matches(technique, "vs", r_VS_PREMULTIPLIED);
        if (!read_1) {
            operation_failure = Issue{"vertex_shader",
                qcodex::localization::message(
                    "message.material-specialized.premultiplied_color_uv_vertex_program_is_not_recovered")};
            return false;
        }

        State surface;
        if (!state(technique, surface, operation_failure)) {
            return false;
        }
        const auto &th = technique.header;
        bool condition_read_8 = static_cast<bool>(surface.blend != "premultiplied");
        if (!condition_read_8) {
            bool condition_read_7 = static_cast<bool>(surface.color_mask != 15);
            if (!condition_read_7) {
                bool condition_read_6 = static_cast<bool>(!surface.two_sided);
                if (!condition_read_6) {
                    bool condition_read_5 = static_cast<bool>(!surface.depth_test);
                    if (!condition_read_5) {
                        bool condition_read_4 = static_cast<bool>(surface.depth_write);
                        if (!condition_read_4) {
                            std::uint64_t read_3;
                            if (diagnostics::Failure read_3_failure;
                                !u64(th, technique.coordinates().blend, read_3, read_3_failure)) {
                                operation_failure = read_3_failure;
                                return false;
                            }
                            condition_read_4 = static_cast<bool>(read_3 != 0x28050);
                        }
                        condition_read_5 = static_cast<bool>(condition_read_4);
                    }
                    condition_read_6 = static_cast<bool>(condition_read_5);
                }
                condition_read_7 = static_cast<bool>(condition_read_6);
            }
            condition_read_8 = static_cast<bool>(condition_read_7);
        }
        if (condition_read_8) {
            operation_failure = Issue{"state",
                qcodex::localization::message(
                    "message.material-specialized.premultiplied_material_does_not_use_recovered_blend_read_only_depth_two_sided_state")};
            return false;
        }

        bool condition_read_11 = static_cast<bool>(native.table38.size() != 32);
        if (!condition_read_11) {
            bool condition_read_10 = static_cast<bool>(native.table28.size() != 33);
            if (!condition_read_10) {
                std::uint32_t read_9;
                if (diagnostics::Failure read_9_failure; !native.fields.descriptor_word(read_9, read_9_failure)) {
                    operation_failure = read_9_failure;
                    return false;
                }
                condition_read_10 = static_cast<bool>(read_9 != 680);
            }
            condition_read_11 = static_cast<bool>(condition_read_10);
        }
        if (condition_read_11) {
            operation_failure = Issue{"layout",
                qcodex::localization::message("message.material-specialized.premultiplied_gpu_layout_differs")};
            return false;
        }

        Block read_12;
        if (!native.constant(0, 36, read_12, operation_failure)) {
            return false;
        }
        const auto &flags = std::move(read_12);
        Block read_13;
        if (!native.constant(36, 484, read_13, operation_failure)) {
            return false;
        }
        const auto &controls = std::move(read_13);
        std::uint32_t read_14;
        if (diagnostics::Failure read_14_failure; !u32(flags, 0, read_14, read_14_failure)) {
            operation_failure = read_14_failure;
            return false;
        }
        bool condition_read_25 = static_cast<bool>((read_14 & ~std::uint32_t(0x2000)) != 0x01e008b0);
        if (!condition_read_25) {
            std::uint32_t read_15;
            if (diagnostics::Failure read_15_failure; !u32(flags, 4, read_15, read_15_failure)) {
                operation_failure = read_15_failure;
                return false;
            }
            bool condition_read_24 = static_cast<bool>(read_15);
            if (!condition_read_24) {
                std::uint32_t read_16;
                if (diagnostics::Failure read_16_failure; !u32(flags, 8, read_16, read_16_failure)) {
                    operation_failure = read_16_failure;
                    return false;
                }
                bool condition_read_23 = static_cast<bool>(read_16 != 0x001e03c0);
                if (!condition_read_23) {
                    std::uint32_t read_17;
                    if (diagnostics::Failure read_17_failure; !u32(flags, 12, read_17, read_17_failure)) {
                        operation_failure = read_17_failure;
                        return false;
                    }
                    bool condition_read_22 = static_cast<bool>(read_17);
                    if (!condition_read_22) {
                        std::uint32_t read_18;
                        if (diagnostics::Failure read_18_failure; !u32(controls, 0, read_18, read_18_failure)) {
                            operation_failure = read_18_failure;
                            return false;
                        }
                        bool condition_read_21 = static_cast<bool>(read_18 != 0x4c020042);
                        if (!condition_read_21) {
                            std::uint32_t read_19;
                            if (diagnostics::Failure read_19_failure; !u32(controls, 4, read_19, read_19_failure)) {
                                operation_failure = read_19_failure;
                                return false;
                            }
                            bool condition_read_20 = static_cast<bool>(read_19 != 0x000a0098);
                            if (!condition_read_20) {
                                condition_read_20 = static_cast<bool>(!zero(ByteSpan(controls).subspan(8)));
                            }
                            condition_read_21 = static_cast<bool>(condition_read_20);
                        }
                        condition_read_22 = static_cast<bool>(condition_read_21);
                    }
                    condition_read_23 = static_cast<bool>(condition_read_22);
                }
                condition_read_24 = static_cast<bool>(condition_read_23);
            }
            condition_read_25 = static_cast<bool>(condition_read_24);
        }
        if (condition_read_25) {
            operation_failure = Issue{"coverage",
                qcodex::localization::message(
                    "message.material-specialized.premultiplied_material_has_unrecovered_coverage_or_base_field_controls")};
            return false;
        }

        for (std::uint8_t i = 1; i <= 3; ++i) {
            Block read_26;
            if (!native.constant(i, 36 + 16 * i, read_26, operation_failure)) {
                return false;
            }
            if (!zero(ByteSpan(std::move(read_26)).first(8))) {
                operation_failure = Issue{"layers",
                    qcodex::localization::message(
                        "message.material-specialized.additional_layers_of_this_premultiplied_material_are_unrecovered")};
                return false;
            }
        }
        Block read_27;
        if (!native.constant(16, 292, read_27, operation_failure)) {
            return false;
        }
        const auto &uv = std::move(read_27);
        Block read_28;
        if (!native.constant(4, 100, read_28, operation_failure)) {
            return false;
        }
        const auto &coefficients = std::move(read_28);
        Block read_29;
        if (!native.constant(12, 228, read_29, operation_failure)) {
            return false;
        }
        const auto &tint = std::move(read_29);
        if (!identity_uv(uv) || coefficients[2] != 1 || coefficients[3] != 1 || tint[0] != 255 || tint[1] != 255 ||
            tint[2] != 255) {
            operation_failure = Issue{"uv",
                qcodex::localization::message(
                    "message.material-specialized.premultiplied_material_requires_nonidentity_sequence_uv_or_unrecovered_tint")};
            return false;
        }
        MaterialSurfaceConfiguration config;
        if (!base_configuration(
                native, r_PS_PREMULTIPLIED, 548, surface, coefficients, tint, true, true, config, operation_failure)) {
            return false;
        }
        std::uint32_t read_30;
        if (!native.texture(12, 596, read_30, operation_failure)) {
            return false;
        }
        config.opacity = read_30;
        config.vertex_alpha = true;
        config.uv_words = {0, 0, 0x001e03c0, 0};
        config.premultiplied = true;
        std::uint32_t read_31;
        if (diagnostics::Failure read_31_failure; !u32(flags, 0, read_31, read_31_failure)) {
            operation_failure = read_31_failure;
            return false;
        }
        std::optional<MaterialEmission> read_32;
        if (!emission(native, 0, read_31, read_32, operation_failure)) {
            return false;
        }
        config.emission = std::move(read_32);
        operation_output = std::move(config);
        return true;
    }
    bool transparent_configuration(const Input &native,
        const MaterialTechnique &technique,
        const TransparentProgram &profile,
        MaterialSurfaceConfiguration &operation_output,
        RuleFailure &operation_failure) {
        const bool read_1 = stage_matches(technique, "vs", profile.vertex);
        if (!read_1) {
            operation_failure = Issue{"vertex_shader",
                qcodex::localization::message("message.material-specialized.complete_transparent_color_vs_differs")};
            return false;
        }

        State surface;
        if (!state(technique, surface, operation_failure)) {
            return false;
        }
        if (surface.blend != (profile.premultiplied ? "premultiplied" : "scene_composite") ||
            surface.color_mask != 15 || !surface.depth_test || surface.depth_write) {
            operation_failure = Issue{"state",
                qcodex::localization::message(
                    "message.material-specialized.transparent_color_read_only_depth_state_differs")};
            return false;
        }
        const auto start = 36 + 16 * profile.constants;
        bool condition_read_4 = static_cast<bool>(native.table38.size() != profile.constants);
        if (!condition_read_4) {
            bool condition_read_3 = static_cast<bool>(native.table28.size() != profile.textures);
            if (!condition_read_3) {
                std::uint32_t read_2;
                if (diagnostics::Failure read_2_failure; !native.fields.descriptor_word(read_2, read_2_failure)) {
                    operation_failure = read_2_failure;
                    return false;
                }
                condition_read_3 = static_cast<bool>(read_2 != start + 4 * profile.textures);
            }
            condition_read_4 = static_cast<bool>(condition_read_3);
        }
        if (condition_read_4) {
            operation_failure = Issue{"layout",
                qcodex::localization::message(
                    "message.material-specialized.transparent_gpu_record_differs_from_program_specific_bindings")};
            return false;
        }

        Block read_5;
        if (!native.constant(0, 36, read_5, operation_failure)) {
            return false;
        }
        std::array<std::uint32_t, 4> flags;
        if (!words(std::move(read_5), flags, operation_failure)) {
            return false;
        }
        const auto unrecovered_flags = 0x100u | 0x200u | 0x40000u | 0x4000000u | 0x8000000u | 0x10000000u;
        const bool threshold_opacity = (flags[0] & 0x100000u) != 0u;
        if (flags[1] || (flags[0] & unrecovered_flags) ||
            (threshold_opacity && profile.pixel != r_PS_PREMULTIPLIED_28A3)) {
            operation_failure = Issue{"transparent_formula",
                qcodex::localization::message(
                    "message.material-specialized.transparent_base_layer_has_unrecovered_uv_coverage_or_color_remapping")};
            return false;
        }
        Block read_6;
        if (!native.constant(36, 484, read_6, operation_failure)) {
            return false;
        }
        const auto &controls = std::move(read_6);
        std::uint32_t control;
        if (diagnostics::Failure control_failure; !u32(controls, 0, control, control_failure)) {
            operation_failure = control_failure;
            return false;
        }
        std::uint32_t extra;
        if (diagnostics::Failure extra_failure; !u32(controls, 4, extra, extra_failure)) {
            operation_failure = extra_failure;
            return false;
        }
        if ((control & (128 | 0x100000)) || (extra & (4 | 0x4000000))) {
            operation_failure = Issue{"transparent_coverage",
                qcodex::localization::message(
                    "message.material-specialized.transparent_coverage_requires_extra_mask_or_scene_depth_input")};
            return false;
        }
        bool has_layers = false;
        for (std::uint8_t i = 1; i <= 3; ++i) {
            Block read_7;
            if (!native.constant(i, 36 + 16 * i, read_7, operation_failure)) {
                return false;
            }
            std::uint64_t read_8;
            if (diagnostics::Failure read_8_failure; !u64(std::move(read_7), 0, read_8, read_8_failure)) {
                operation_failure = read_8_failure;
                return false;
            }
            has_layers |= read_8 != 0;
        }
        const bool weapon_height = profile.pixel == "0000000000000000";
        // PS77c 的 R1 / R0 是两份独立表面；后续 own reader 核验原字，不进入通用 layer fold。
        const bool weapon_two_surface =
            profile.pixel == "2731eebc50ca3a8d";
        std::optional<MaterialLayers> layered;
        if (has_layers) {
            if (!weapon_height && !weapon_two_surface &&
                profile.pixel != "0000000000000000" &&
                profile.pixel != "0000000000000000") {
                operation_failure = Issue{"transparent_layers",
                    qcodex::localization::message(
                        "message.material-specialized.additional_absorption_thickness_layers_of_this_transparent_program_are_unrecovered")};
                return false;
            }
            std::optional<MaterialLayers> read_9;
            if (!layers(native, 140, weapon_height, read_9, operation_failure, true)) {
                return false;
            }
            layered = std::move(read_9);
        }
        std::optional<MaterialHeightWeights> height;
        if (weapon_height && !height_weights(native, false, 144, height, operation_failure)) {
            return false;
        }
        for (const auto bits : std::array<std::uint16_t, 5>{std::uint16_t((flags[2] << 4) & 32752),
                 std::uint16_t((flags[2] >> 7) & 32752),
                 std::uint16_t((flags[2] >> 22) << 5),
                 std::uint16_t(flags[3]),
                 std::uint16_t(flags[3] >> 16)}) {
            if ((bits & 0x7c00) == 0x7c00) {
                operation_failure = Issue{"uv",
                    qcodex::localization::message(
                        "message.material-specialized.transparent_base_uv_contains_a_non_finite_half")};
                return false;
            }
        }
        Block read_10;
        if (!native.constant(16, 292, read_10, operation_failure)) {
            return false;
        }
        const auto &uv = std::move(read_10);
        Block read_11;
        if (!native.constant(4, 100, read_11, operation_failure)) {
            return false;
        }
        const auto &coefficients = std::move(read_11);
        if (!identity_uv(uv) || coefficients[2] != 1 || coefficients[3] != 1) {
            operation_failure = Issue{"uv",
                qcodex::localization::message(
                    "message.material-specialized.transparent_base_uv_animation_or_sequence_is_unrecovered")};
            return false;
        }
        const bool has_color = (flags[0] & 16) != 0, has_normal = (flags[0] & 32) != 0;
        Block read_12;
        if (!native.constant(12, 228, read_12, operation_failure)) {
            return false;
        }
        const auto &tint = std::move(read_12);
        std::optional<MaterialTransmission> transmission;
        if (flags[0] & 1024) {
            Block read_13;
            if (!native.constant(8, 164, read_13, operation_failure)) {
                return false;
            }
            const auto &absorption = std::move(read_13);
            std::uint32_t packed;
            if (diagnostics::Failure packed_failure; !u32(absorption, 8, packed, packed_failure)) {
                operation_failure = packed_failure;
                return false;
            }
            std::optional<MaterialThickness> thickness;
            if (flags[0] & 2048) {
                std::uint32_t read_14;
                if (!native.texture(38, start + 124, read_14, operation_failure)) {
                    return false;
                }
                float read_15;
                if (!positive_half((packed << 4) & 32752, read_15, operation_failure)) {
                    return false;
                }
                thickness = MaterialThickness{read_14, read_15};
            }
            std::uint32_t read_16;
            if (!native.texture(34, start + 108, read_16, operation_failure)) {
                return false;
            }
            float read_17;
            if (!positive_half((packed >> 7) & 32752, read_17, operation_failure)) {
                return false;
            }
            transmission = MaterialTransmission{
                read_16, material_evidence_floats(squared_rgb(absorption)), read_17, std::move(thickness), {}, {}};
        }
        MaterialSurfaceConfiguration config;
        if (!base_configuration(native,
                profile.pixel,
                start,
                surface,
                coefficients,
                tint,
                has_color,
                has_normal,
                config,
                operation_failure)) {
            return false;
        }
        if (flags[0] & 128) {
            std::uint32_t read_18;
            if (!native.texture(12, start + 48, read_18, operation_failure)) {
                return false;
            }
            config.opacity = read_18;
        }
        config.vertex_alpha = (control & 0x10000000) == 0;
        config.layers = std::move(layered);
        config.height_weights = std::move(height);
        config.transmission = std::move(transmission);
        config.premultiplied = profile.premultiplied;
        config.transparent_profile = MaterialTransparentProfile{std::string(profile.pixel),
            std::string(profile.vertex),
            profile.constants,
            profile.textures,
            profile.face_oriented,
            profile.premultiplied};
        std::optional<MaterialEmission> read_19;
        if (!emission(native, 0, flags[0], read_19, operation_failure)) {
            return false;
        }
        config.emission = std::move(read_19);
        operation_output = std::move(config);
        return true;
    }
} // namespace qcodex::asset_readers::ff24::native::rules
