/** @brief 自身 fb94 的 source-local 单层与有限原生直接响应；不读伪造实体行。 */
SurfaceLitAttributes evaluate_material(Surface s) {
    SurfaceLitAttributes a = surface_lit_defaults(s);
    a.material_valid = false;
    if (!engine_source_record_validated() || params.source_layer_enabled != 1u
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
    // 已核 execution.bit16、amount 与 retro 系数为零；粗糙漫反射本身仍由同一原生核计算。
    a.side.angular_diffuse_enabled = true;
    if (params.source_geometric_normal_filter != 0u) {
        float scale = params.preview_normal_derivative_scale;
        float3 geometric = s.raw_world_normal * (s.front_facing ? 1.0 : -1.0);
        float length_squared = dot(geometric, geometric);
        a.material_valid = a.material_valid && qcm_character_finite(scale) && scale >= 0.0
            && qcm_character_finite(length_squared) && length_squared > 0.0;
        a.geometric_roughness_filter = float4(geometric * rsqrt(length_squared), scale);
    }
    surface_lit_rgb_reflectance(a);
    surface_lit_native_local_inputs(a, params.source_native_lighting_profile,
        params.source_native_view_energy_compensation != 0u);
    return a;
}
