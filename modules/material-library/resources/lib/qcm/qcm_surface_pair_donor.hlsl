// requires: qcm_mfp_donor_publish
/** @brief 使用两组真实照明分解发布第一组 C 的同帧 D0；第二组完整响应保留在独立项。 */
[earlydepthstencil]
qcm_MfpDonorOutput qcm_pair_diffuse_donor(VertexOutput input, bool front_facing : SV_IsFrontFace,
    uint sample_index : SV_SampleIndex, uint primitive_index : SV_PrimitiveID) {
    uint2 pixel = uint2(input.clip_position.xy);
    if (!engine_visible_fragment(int2(pixel),sample_index,input.instance_index,primitive_index)) {
        discard;
    }
    Surface s = engine_surface_at_sample(input,front_facing,sample_index);
    qcm_SurfacePairAttributes a = evaluate_material(s);
    if (!a.material_valid) {
        discard;
    }
    SurfaceLitLightingComponents lighting = qcm_pair_lighting_components(s,a);
    float3 diffuse = min(lighting.diffuse_coefficient*sqrt(surface_lit_diffuse(a.first)),32255.0);
    return qcm_mfp_publish_diffuse(diffuse,pixel,sample_index);
}
