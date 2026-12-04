#include <qcodex/materials/declaration_values.hpp>
#include <qcodex/localization/message.hpp>
// Recognition remains separate from source and GPU preparation.
#include "cod_program_selection.hpp"
#include "cod_scope_optical.hpp"
#include <algorithm>
#include <array>

namespace qcodex::asset_readers::ff25::native {
    namespace {
        const materials::Declaration::array_t &table_rows(const materials::Declaration &j, const char *key) {
            return materials::declarations::items(j, key);
        }

        MaterialInputError unsupported(localization::Text detail) {
            return MaterialInputError(
                MaterialFailure::unsupported_output_scope, "preview_pass_composition", std::move(detail));
        }
        bool blend(std::string_view name, material::BlendMode &operation_output, MaterialError &operation_failure) {

            constexpr std::array names{
                "opaque", "masked", "translucent", "premultiplied", "additive", "scene_composite", "accumulation"};
            const auto found = std::find(names.begin(), names.end(), name);
            if (found == names.end()) {
                operation_failure = diagnostics::Failure{"material_config_invalid",
                    qcodex::localization::message("message.material-matcher.unknown_material_blend_mode")};
                return false;
            }
            operation_output = static_cast<material::BlendMode>(found - names.begin());
            return true;
        }
        /** @brief 具体原生程序已实现路径之间的选择关系，仅在双方均独立准备成功时使用。
         * @note 关系限定于下面的具体程序身份与各自 qualifier 支持域；不是算法家族的
         *       通用等级，也不声明原生整帧等价。没有关系的有效路径保留歧义。
         *       自有响应路径对应 cod_program_definitions 的逐 PS 证据；通用路径保留其
         *       原有局部通道。受限单层/零控制路径在自己的实际输入域内独立成立。
         */
        bool specializes(std::string_view implementation, std::string_view alternative) {
            static constexpr std::pair<std::string_view, std::string_view> implementations[] = {
                {"ff25.weapon.f74.null_context_reference", "ff25.local_channels.static_no_camo_relocated_scene"},
                {"ff25.weapon.fb94.native_direct", "ff25.local_channels.static_primary_relocated_scene"},
                {"ff25.weapon.fb94.native_direct", "cod.primary_basic_side.fb94"},
                {"ff25.local_layers.static_primary.one_scene_auxiliary",
                    "ff25.local_channels.static_primary_relocated_scene"},
                {"ff25.local_layers.side_mfp_screen_current", "ff25.local_layers.single_side_relocated_scene"},
                {"ff25.local_layers.side_mfp_screen_current", "ff25.local_layers.single_side_constant_red_sp"},
                {"ff25.local_layers.side_mfp_two_screen_current", "ff25.local_layers.alternate_side_relocated_scene"},
                {"ff25.local_layers.two_side_constant_red_sp", "ff25.local_layers.alternate_side_relocated_scene"},
                {"ff25.local_layers.sampled_side_one_relocated_scene",
                    "ff25.local_layers.sampled_side_relocated_scene"},
                {"ff25.local_layers.sampled_side_one_relocated_scene", "ff25.local_layers.sampled_side_sp"},
                // 两条路径共用 sampled_side 的限定、参数和图像，重叠时保留当前场景布局的程序身份。
                {"ff25.local_layers.sampled_side_relocated_scene", "ff25.local_layers.sampled_side_sp"},
                {"ff25.eye_current_direct_sp", "ff25.eye_local_relocated_scene"},
                {"ff25.local_layers.directional_one_mfp_current",
                    "ff25.local_layers.local_directional_relocated_scene"},
                {"ff25.local_layers.masked_local_mfp", "ff25.local_layers.masked_local_visibility_relocated_scene"},
                {"ff25.local_layers.masked_local_visibility_scene_variant",
                    "ff25.local_layers.masked_local_visibility_sp"},
                {"ff25.local_layers.fb94_mfp_screen_current", "ff25.local_channels.static_primary_relocated_scene"},
                {"ff25.local_layers.fb94_mfp_screen_current", "cod.primary_basic_side.fb94"},
                {"ff25.local_layers.fb94_mfp_screen_current", "ff25.local_layers.static_primary.one_relocated_scene"},
                {"ff25.local_layers.fb94_mfp_screen_current", "ff25.local_layers.static_primary.two_relocated_scene"},
                {"ff25.local_layers.fb94_mfp_screen_current", "ff25.local_layers.static_primary.three_relocated_scene"},
                {"ff25.local_layers.fb94_mfp_screen_current", "ff25.local_channels.static_primary_sp"},
                {"ff25.local_layers.fb94_mfp_screen_current", "ff25.local_layers.static_primary.two_sp"},
                // fb94 与 SP2335 的已证本地循环共享 ca2092 运算。重叠时统一到已核的现装原生模型路径，
                // 单层循环能保留本地层混合，而两种通道回退只发布底层 C/S/G/GA。
                {"ff25.local_layers.static_primary.one_relocated_scene",
                    "ff25.local_channels.static_primary_relocated_scene"},
                {"ff25.local_layers.static_primary.one_relocated_scene", "ff25.local_channels.static_primary_sp"},
                {"ff25.local_channels.static_primary_relocated_scene", "ff25.local_channels.static_primary_sp"},
                {"ff25.local_layers.static_primary.two_relocated_scene", "ff25.local_layers.static_primary.two_sp"},
                {"ff25.local_layers.four_mfp_constant_red", "ff25.local_layers.single_side_constant_red"},
                {"ff25.local_layers.masked_mfp_constant_red", "ff25.local_layers.single_side_constant_red"},
                {"ff25.ownd1c5.rgb_response.7382f7b05338fb2a.layers1", "ff25.layered.arms220.layers1"},
                {"ff25.own653.rgb_response.299a629e8087c32f.layers1", "ff25.layered.seven140.layers1.native_df30f75c"},
                {"ff25.own7bfe.rgb_response.3404c40db6f088ad.layers2", "ff25.layered.seven140.layers1.native_e1f243fe"},
                {"ff25.rare917.rgb_response", "ff25.layered.f586.layers1.native_df30f75c"},
                {"ff25.own0439.rgb_response.inactive_r84.layers1", "ff25.layered.hair172b13.layers1"},
                {"ff25.owndfdb.rgb_response.4bbe3c0bd95fc912.layers1", "ff25.layered.seven140.layers1"},
                {"ff25.own625.rgb_response.7b975e37769d432a.layers1", "ff25.layered.seven140.layers1.native_4cb10255"},
                {"ff25.own4d76.rgb_response.65e9acc136d73d5f.layers1", "ff25.layered.seven140.layers1.native_e1f243fe"},
                {"ff25.own0065.rgb_response.2a98cd3630ad1647.layers1", "ff25.layered.seven140.layers1.native_4cb10255"},
                {"ff25.own192.rgb_response.37b77f205df648f9.layers2", "ff25.layered.arms124.layers1.native_418daca9"},
                {"ff25.owna8ad.rgb_response.0e1a5283000c9ee4.layers1", "ff25.layered.arms124.layers1"},
                {"ff25.owna916.rgb_response.layers1", "ff25.layered.first236.layers1.native_c1981965"},
                {"ff25.own9c.rgb_response.layers1", "ff25.layered.weight172.layers1"},
                {"ff25.own1a.rgb_response.layers1", "ff25.layered.seven140.layers1.native_4cb10255"},
                {"ff25.layered.diffuse", "ff25.layered.surface"},
                {"ff25.layered.diffuse", "ff25.layered.layered"},
                {"ff25.layered.surface", "ff25.layered.layered"},
                {"ff25.own9ef.side_reference", "ff25.layer_colour.lighting_members"},
                {"ff25.layered.first140.layers1.native_ps582_color", "ff25.ps582.wet.single"},
                {"ff25.layered.hair.secondary.16c", "ff25.layered.hair172.layers1"},
                {"ff25.fc.optical.selected_single", "ff25.layered.f586.layers1"},
                {"ff25.r84.0439a171", "ff25.layered.hair172b13.layers1"},
                {"ff25.r84.91109fee", "ff25.layered.skin204.layers1"},
                {"ff25.af43.instance_uv_tint", "ff25.layered.first236.layers1"},
                {"ff25.hair.2e3c.deb7_independent_diffuse", "ff25.layered.hair172.layers1"},
                {"ff25.hair.96c5.ace2_independent_diffuse", "ff25.layered.first140.layers1"},
                {"ff25.transmission.single_layer_optical", "ff25.layered.seven204.layers1"},
                {"ff25.e662.static_reference.layers3", "ff25.layered.camo140.layers3"},
                {"ff25.skin.f586.native_single_layer_preparation", "ff25.layered.f586.layers1"},
                {"ff25.skin.f586.native_single_layer_preparation", "ff25.skin.f586.side17.single_continuation"},
                {"ff25.skin.f586.native_single_layer_preparation", "ff25.skin.f586.single14.strict_reference"},
                {"ff25.skin.f586.side17.single_continuation", "ff25.layered.f586.layers1"},
                {"ff25.skin.f586.side17.single_continuation", "ff25.skin.f586.single14.strict_reference"},
                {"ff25.skin.f586.multilayer2.strict_loop", "ff25.layered.f586.layers1"},
                {"ff25.skin.f586.multilayer2.strict_loop", "ff25.skin.f586.side17.single_continuation"},
                {"ff25.skin.f586.multilayer2.strict_loop", "ff25.skin.f586.single14.strict_reference"},
                {"ff25.skin.f586.single14.strict_reference", "ff25.layered.f586.layers1"},
                {"ff25.c1.eyelash", "ff25.layered.seven140.layers1"},
                // 同一 PS010AC7 单层原程序。两条路径均完成准备时，选择消费 R83 的 SP 静态湿度响应。
                {"ff25.map.model_010a.static_local", "ff25.map.primary_static.ps010ac7_single_local_channels"},
                {"ff25.map.model_010a.static_local", "ff25.map.primary_static.ps010ac7_local_channels"},
                // 同源局部通道宽域与已验的具体层组合重合时，保留具体组合的程序身份。
                {"ff25.map.primary_static.ps010ac7_four_secondary_mask_channels",
                    "ff25.map.primary_static.ps010ac7_local_channels"},
                {"ff25.map.primary_static.ps010ac7_single_local_channels",
                    "ff25.map.primary_static.ps010ac7_local_channels"},
                {"ff25.map.primary_static.ps010ac7_three_local_channels",
                    "ff25.map.primary_static.ps010ac7_local_channels"},
                {"ff25.map.primary_static.ps010ac7_three_secondary_mask_channels",
                    "ff25.map.primary_static.ps010ac7_local_channels"},
                {"ff25.map.primary_static.ps010ac7_two_height_channels",
                    "ff25.map.primary_static.ps010ac7_local_channels"},
                {"ff25.map.primary_static.ps010ac7_two_local_channels",
                    "ff25.map.primary_static.ps010ac7_local_channels"},
                {"ff25.map.primary_static.ps010ac7_two_secondary_local_channels",
                    "ff25.map.primary_static.ps010ac7_local_channels"},
                {"ff25.map.primary_static.ps010ac7_two_secondary_mask_channels",
                    "ff25.map.primary_static.ps010ac7_local_channels"},
                {"ff25.map_world_layers.80386a9aed39",
                    "ff25.map.native.80386a9aed39a7cc8feda184e21994853103a22725e5b0c99b4a23aa87d6d65e"},
                {"ff25.map_world_layers.296abd446e42",
                    "ff25.map.native.296abd446e422f81a4ded57836ea31a9b199c15ccfaf0267a4333757450a2b62"},
                {"ff25.map_world_layers.592987e82ad9",
                    "ff25.map.native.592987e82ad922c1f89740981cacfb68211bba0a3e7650c4389e631c2555bf2b"},
                {"ff25.map.world_side_layers.3ee76fe03578cc45",
                    "ff25.map.native.80386a9aed39a7cc8feda184e21994853103a22725e5b0c99b4a23aa87d6d65e"},
                {"ff25.map.world.primary.local_six",
                    "ff25.map.native.448dd942453bc21f437cc6b6ebec38a2b69ffb9a58ab4845501f0fbcc0df2506"},
                {"ff25.map.world.primary.texture_gate", "ff25.map.world.primary.back_transport"},
                {"ff25.map.world.primary.texture_gate", "ff25.map.world.primary.ready"},
                {"ff25.map.world.primary.texture_gate_local",
                    "ff25.map.native.849a83324c915b4e244b7d601dc20c7f6c8cde392399af10f76b326b75a31c5c"},
                {"ff25.map.world.primary.texture_gate_local",
                    "ff25.map.native.8b49058655b629865b8a7f6728975ab50db2bb23577f4fee9aef65b0ef6a710d"},
                {"ff25.map.world.primary.auxiliary",
                    "ff25.map.native.3e85454ac91a584b323570a041216e45b784b1f4405733c37db14a4c238176f8"},
                {"ff25.map.world.primary.auxiliary",
                    "ff25.map.native.a675ba4c2adb26de2b8f12ce10dbcf4cd17c6c034e1cedc759439cd6d04b8a90"},
                {"ff25.map.world.primary.auxiliary",
                    "ff25.map.native.b38e1128ef80934abdb7c2dad66aa28d10b3c6c01cd95a98a448a4d2d6e2a73f"},
                {"ff25.map.world.primary.auxiliary",
                    "ff25.map.native.cc0ec5972025e9148a0d23b7bcbc082cded780357596a3d93d41d01f0d07b9a2"},
                {"ff25.map.world.primary.auxiliary",
                    "ff25.map.native.dc53a73964b20da72392f9b1c1f238717cbb0be2589b545a04e9421d67757877"},
                {"ff25.map.world.primary.auxiliary",
                    "ff25.map.native.e0d4a18bdf03f6754440304a2df703c6385004190532520d6f3ef4b034886331"},
                {"ff25.map.world.world_ready_back_2", "ff25.map_world_layers.2ffaeef9e2e9"},
                {"ff25.map.world.world_ready_back_3", "ff25.map_world_layers.8837b51ac912"},
                {"ff25.map.world.world_layered_local_surface",
                    "ff25.map.native.1d364c07ec72c0731a4328ed8c5aab26b0384e92d5e37a8476ae4a403f9566b5"},
                {"ff25.map.world.world_layered_auxiliary_surface",
                    "ff25.map.native.7c62373c2aae0f9d18b7725f1cc15e558a54cad147893ef73175af868a4f4d8d"},
                {"ff25.map.world.world_layered_auxiliary_surface",
                    "ff25.map.native.a6d6efb0878933297b40209e1386a49b030b68f7b49e9d30cc1caf8b482c10ac"},
                {"ff25.map.world.packed_surface",
                    "ff25.map.native.8b49058655b629865b8a7f6728975ab50db2bb23577f4fee9aef65b0ef6a710d"},
                {"ff25.map.world.packed_surface", "ff25.map.world.primary.texture_gate_local"},
                {"ff25.map.f0.30ed_reference",
                    "ff25.map.native.2610b3fc8cc7a2b1b8bdcfeda90d8053f9ca98f69ee3d3c451f9c95b5861e755"},
                {"ff25.map.f0.2ecc_reference",
                    "ff25.map.native.37c5a55c4a2237115dd433636918d1b4cfcf981ad30435eff82e18f89e493280"},
                {"ff25.map.f0.25be_reference",
                    "ff25.map.native.93e20139a41553d39a41a44810f45302fdd1a65c2495f5ea33375c410b470d12"},
                {"ff25.map.f0.25be_reference", "ff25.map.local_side_surface"},
                {"ff25.map.base_transport.plain_depth",
                    "ff25.map.native.73054ed3e06a66f90f4a5199969ce502783859cf7c72a5e1ddbe704af530ba67"},
                {"ff25.map.projected_layered.surface",
                    "ff25.map.native.73054ed3e06a66f90f4a5199969ce502783859cf7c72a5e1ddbe704af530ba67"},
                {"ff25.map.local_side_surface",
                    "ff25.map.native.93e20139a41553d39a41a44810f45302fdd1a65c2495f5ea33375c410b470d12"},
                {"ff25.map.f0_0b09.multi",
                    "ff25.map.native.0b091c58a29283e1a125b2e3f7aaac542d31caa13c3b355a8646410321d68395"},
                {"ff25.map.f0_0b09.opaque",
                    "ff25.map.native.0b091c58a29283e1a125b2e3f7aaac542d31caa13c3b355a8646410321d68395"},
                {"ff25.map.f0_0b09.direct_dbef",
                    "ff25.map.native.0b091c58a29283e1a125b2e3f7aaac542d31caa13c3b355a8646410321d68395"},
                {"cod.primary_basic_side.ca2092", "ff25.local_channels.static_primary"},
                {"cod.primary_basic_side.fb94", "ff25.local_channels.static_primary_relocated_scene"},
            };
            return std::ranges::find(implementations, std::pair{implementation, alternative}) !=
                std::end(implementations);
        }
    } // namespace
    bool material_record_state(const material_evidence::MaterialSnapshot &raw,
        std::optional<std::uint32_t> technique,
        const CodPreparedProgram &rule,
        const MaterialDemand &demand,
        bool coverage,
        material::StateOverride &operation_output,
        MaterialError &operation_failure) {

        const material_evidence::Technique *read_1;
        if (!material_technique(raw, technique, read_1, operation_failure)) {
            return false;
        }
        const auto *selected = read_1;
        if (!selected) {
            operation_failure = MaterialInputError(MaterialFailure::unresolved_source,
                "native_pass_state",
                qcodex::localization::message("message.material-matcher.no_selected_technique_header"));
            return false;
        }
        NativePassState state;
        if (!material_pass_state(*selected, state, operation_failure)) {
            return false;
        }
        if (rule.id == "ff25.scope.optical.902b.sp" &&
            !qualify_scope_optical_pass(*selected, state, operation_failure)) {
            return false;
        }
        const auto &schema = rule.program_schema;
        const auto &contract = demand.contract();
        material::BlendMode mode;
        if (!blend(*state.blend, mode, operation_failure)) {
            return false;
        }
        const bool depth = state.depth_test, write = state.depth_write;
        const auto prepass = [&](std::optional<NativePassState> &operation_output,
                                 MaterialError &operation_failure) -> bool {
            const material_evidence::Technique *p;
            if (!material_prepass(raw, p, operation_failure)) {
                return false;
            }
            if (!p) {
                operation_output = std::optional<NativePassState>{};
                return true;
            }
            NativePassState read_state_value;
            qcodex::asset_readers::ff25::native::MaterialError read_state_failure;
            const bool read_state = material_pass_state(*p, read_state_value, read_state_failure);
            if (read_state) {
                operation_output = std::move(read_state_value);
                return true;
            }
            if (std::holds_alternative<MaterialInputError>(read_state_failure)) {
                operation_output = std::optional<NativePassState>{};
                return true;
            }
            operation_failure = std::get<diagnostics::Failure>(read_state_failure);
            return false;
        };

        std::string read_6;
        if (diagnostics::Failure read_6_failure;
            !materials::declarations::optional(schema, "blend", std::string{}, read_6, read_6_failure)) {
            operation_failure = read_6_failure;
            return false;
        }
        if (std::move(read_6) == "accumulation") {
            if (mode != material::BlendMode::additive || !depth || write) {
                operation_failure = unsupported(qcodex::localization::message(
                    "message.material-matcher.accumulation_requires_an_additive_depth_tested_read_only_native_colour_pass"));
                return false;
            }
            mode = material::BlendMode::accumulation;
        } else if (mode == material::BlendMode::additive && depth && !write) {
            std::optional<NativePassState> p;
            if (!prepass(p, operation_failure)) {
                return false;
            }
            if (p && p->depth_test && p->depth_write && p->blend == "opaque") {
                mode = material::BlendMode::opaque;
            }
        }
        bool coverage_output = false;
        std::string read_16;
        if (diagnostics::Failure read_16_failure;
            !materials::declarations::optional(schema, "blend", std::string{}, read_16, read_16_failure)) {
            operation_failure = read_16_failure;
            return false;
        }
        bool condition_read_19 = static_cast<bool>(std::move(read_16) == "masked");
        if (condition_read_19) {
            bool condition_read_18 = static_cast<bool>(schema.contains("coverage"));
            if (condition_read_18) {
                bool read_17;
                if (diagnostics::Failure read_17_failure;
                    !materials::declarations::optional(contract, "depth_prepared", false, read_17, read_17_failure)) {
                    operation_failure = read_17_failure;
                    return false;
                }
                condition_read_18 = static_cast<bool>(std::move(read_17));
            }
            condition_read_19 = static_cast<bool>(condition_read_18);
        }
        if (condition_read_19) {
            bool depth_declared = false;
            for (const auto &pass : table_rows(contract, "passes")) {
                const materials::Declaration *technique_field;
                if (diagnostics::Failure technique_field_failure;
                    !materials::declarations::field(pass, "technique", technique_field, technique_field_failure)) {
                    operation_failure = technique_field_failure;
                    return false;
                }
                if (serialization::equal_values((*technique_field), materials::Declaration(std::uint64_t{0}))) {
                    depth_declared = true;
                    break;
                }
            }
            if (depth_declared) {
                bool condition_read_15 = static_cast<bool>(table_rows(contract, "coverage").empty());
                if (!condition_read_15) {
                    std::optional<std::uint32_t> read_14;
                    if (!demand.coverage_kind(read_14, operation_failure)) {
                        return false;
                    }
                    condition_read_15 = static_cast<bool>(std::move(read_14).has_value());
                }
                if (condition_read_15) {
                    coverage_output = true;
                }
            }
        }

        if (coverage_output) {
            std::optional<NativePassState> p;
            if (!prepass(p, operation_failure)) {
                return false;
            }
            if (mode != material::BlendMode::opaque || !depth || write || !p || p->blend != "opaque" ||
                !p->depth_test || !p->depth_write || p->two_sided != state.two_sided) {
                operation_failure = unsupported(localization::message(
                    "message.material-matcher.declared_coverage_output_requires_matching_opaque_depth_prepared_native_passes"));
                return false;
            }
            mode = material::BlendMode::masked;
        }
        std::optional<float> cutoff;
        if (rule.definition->alpha_cutoff && (rule.definition->coverage_prepass.empty() || coverage)) {
            cutoff = rule.definition->alpha_cutoff;
        }
        if (cutoff && mode == material::BlendMode::opaque) {
            mode = material::BlendMode::masked;
        }
        if (cutoff && mode != material::BlendMode::masked) {
            operation_failure = unsupported(
                qcodex::localization::message("message.material-matcher.alpha_cutoff_requires_a_masked_output"));
            return false;
        }
        material::StateOverride result;
        result.blend = mode;
        result.two_sided = *state.two_sided;
        result.alpha_cutoff = cutoff;
        if (rule.id == "ff25.scope.optical.902b.sp") {
            // 保留已读的原生动作；附件内容和动态模板参考值仍由帧来源独立准备。
            result.depth_stencil = state.depth_stencil;
        }
        operation_output = std::move(result);
        return true;
    }
    MaterialProgramResolution select_cod_program(
        std::optional<std::uint32_t> technique, std::span<const CodProgramOutcome> outcomes) {

        MaterialProgramResolution result;
        result.technique = technique;
        std::vector<const CodProgramOutcome *> hits;
        std::vector<MaterialProgramFailure> failures;
        for (const auto &outcome : outcomes) {
            if (outcome.input) {
                hits.push_back(&outcome);
            } else if (outcome.failure && outcome.failure->kind != MaterialFailure::interface_mismatch) {
                failures.push_back(program_failure_report(*outcome.failure, outcome.rule->id));
            }
        }
        // 不在 erase_if 中读取正在压缩的 hits，关系判断始终基于同一批已准备结果。
        const auto prepared = hits;
        std::erase_if(hits, [&](const CodProgramOutcome *candidate) {
            return std::ranges::any_of(prepared, [&](const CodProgramOutcome *implementation) {
                return specializes(implementation->rule->id, candidate->rule->id);
            });
        });
        if (hits.size() > 1) {
            std::vector<std::string> programs;
            for (const auto *hit : hits) {
                programs.push_back(hit->rule->id);
            }
            result.code = "material_program_ambiguous";
            result.diagnostic.state = "ambiguous";
            result.diagnostic.rules = std::move(programs);
        } else if (!hits.empty()) {
            result.input = hits.front()->input;
            result.diagnostic.state = "instance";
            result.diagnostic.rule_id = hits.front()->rule->id;
        } else {
            result.code = failures.empty() ? "material_program_unrecognized" : "material_contract_unsatisfied";
            result.diagnostic.state = failures.empty() ? "program_unrecognized" : "contract_unsatisfied";
        }
        if (!failures.empty()) {
            result.diagnostic.failures = std::move(failures);
        }
        return result;
    }
} // namespace qcodex::asset_readers::ff25::native
