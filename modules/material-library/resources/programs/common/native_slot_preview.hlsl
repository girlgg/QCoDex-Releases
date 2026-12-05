/** @brief 将已核验的文件局部输入用于工作台的普通不透明表面。 */
MaterialAttributes evaluate_material(Surface s) {
    float2 scaled = s.uv * params.uv_scale;
    float c = cos(params.uv_angle);
    float t = sin(params.uv_angle);
    float2 uv = params.uv_offset + float2(c * scaled.x - t * scaled.y, t * scaled.x + c * scaled.y);
    float4 color = sample_color(uv);
    float tint_mask = sample_tint_mask(uv).r;

    MaterialAttributes a = (MaterialAttributes)0;
    a.diffuse = params.nonlinear_tint != 0u
        ? qcm_layer_masked_nonlinear_tint(color.rgb, params.tint, tint_mask)
        : color.rgb * lerp(1.0, params.tint, tint_mask);
    a.f0 = saturate((color.a * float(params.reflectance_word & 255u)
        + float((params.reflectance_word >> 8u) & 255u)) * (1.0 / 255.0));
    a.normal = normalize(s.world_normal);
    a.opacity = 1.0;
    a.occlusion = 1.0;
    a.roughness = 0.65;
    if (params.normal_enabled != 0u) {
        cod_Nog nog = cod_decode_nog(sample_normal(uv), params.normal_word);
        float z = sqrt(saturate(1.0 - dot(nog.normal_xy, nog.normal_xy)));
        a.normal = mat_apply_normal(s, float3(nog.normal_xy, z), 1.0);
        a.roughness = 1.0 - saturate(nog.gloss);
        a.occlusion = nog.ambient_occlusion;
    }
    return a;
}
