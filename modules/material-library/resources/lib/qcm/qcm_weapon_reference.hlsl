// requires: qcm_character_local

/** @brief F74 三层 NULL 材质上下文参考：先求原 L0，两个 NoMatch 迭代逐项保留全部状态。
 * @note 原 R78/R97/R113 前置读取的图像来源独立必需；其采样值在此精确分支不进入输出，
 * 不制造额外采样或有限值消费者，也不把未执行的原生采样器称为恢复。
 */
SurfaceLitAttributes qcm_weapon_reference_surface(Surface s) {
    SurfaceLitAttributes a = surface_lit_defaults(s);
    a.material_valid = false;
    if (!engine_source_record_validated() || params.source_layer_count != 3u
        || params.l0_execution_word != 0x1000u || params.l1_execution_word != 0x4000u
        || params.l2_execution_word != 0x4000u || params.source_layer_enabled != 1u
        || params.source_native_lighting_profile != 2u || params.source_rgb_reflectance != 1u) return a;
    precise float4 colour = sample_color(s.uv);
    precise float4 normal_sample = sample_normal(s.uv);
    qcm_CharacterLocal local = qcm_character_basic_local(colour, normal_sample, params.tint_word,
        params.s_coefficient_word, params.g_normal_word, params.luminance_word, float4(1,0,0,1), 1.0);
    qcm_CharacterNormal normal = qcm_character_normal_frame(s.raw_world_normal, s.world_tangent.xyz,
        s.world_tangent.w, s.front_facing, params.prefix_y, local.normal_xy);
    a.material_valid = engine_color_is_resident() && engine_normal_is_resident()
        && qcm_character_finite2(s.uv) && local.computed == 1u && local.issues == 0u
        && normal.computed == 1u && normal.issues == 0u;
    if (a.material_valid) {
        a.albedo = local.layer_rgb;
        a.reflectance = local.alpha_scalar2149;
        a.smoothness = local.smoothness_g;
        a.normal = normal.value;
        a.occlusion = local.visibility_b;
    }
    // 严格 flags16..18 与 execution.bit16 均未启用；粗糙漫反射仍由同一原生核计算。
    a.side.angular_diffuse_enabled = true;
    if (params.source_geometric_normal_filter != 0u) {
        float scale = params.preview_normal_derivative_scale;
        float3 geometric = s.raw_world_normal * (s.front_facing ? 1.0 : -1.0);
        float length_squared = dot(geometric, geometric);
        a.material_valid = a.material_valid && qcm_character_finite(scale) && scale >= 0.0
            && qcm_character_finite(length_squared) && length_squared > 0.0;
        a.geometric_roughness_filter = float4(geometric * rsqrt(length_squared), scale);
    }
    // 原 2023→3760 的两个 NoMatch：28 个 float 状态均原样携带，不构造运行期 Camo 层。
    surface_lit_rgb_reflectance(a);
    surface_lit_native_local_inputs(a, params.source_native_lighting_profile,
        params.source_native_view_energy_compensation != 0u);
    return a;
}
