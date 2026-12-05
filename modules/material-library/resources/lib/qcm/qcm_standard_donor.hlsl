// requires: qcm_mfp_donor_publish

/** @brief 从可见标准表面发布实际工作台光照系数与基础色平方根的乘积。 */
[earlydepthstencil]
qcm_MfpDonorOutput qcm_standard_diffuse_donor(VertexOutput input, bool front_facing : SV_IsFrontFace,
    uint sample_index : SV_SampleIndex, uint primitive_index : SV_PrimitiveID) {
    uint2 pixel = uint2(input.clip_position.xy);
    if (!engine_visible_fragment(int2(pixel), sample_index, input.instance_index, primitive_index)) {
        discard;
    }
    Surface s = engine_surface_at_sample(input, front_facing, sample_index);
    MaterialAttributes a = evaluate_material(s);
    if (!all(isfinite(a.diffuse)) || any(a.diffuse < 0.0) || !all(isfinite(a.normal))) {
        discard;
    }
    float3 coefficient;
    material_surface_lighting(s.world_position, s.view_dir, a, coefficient);
    return qcm_mfp_publish_diffuse(min(coefficient * sqrt(a.diffuse), 32255.0), pixel, sample_index);
}
