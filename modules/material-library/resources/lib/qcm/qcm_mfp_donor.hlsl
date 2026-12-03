// requires: qcm_mfp_donor_publish

// Same-frame workbench D0 contribution. The native full-frame lighting values
// are not reconstructed here; the coefficient comes from the actual preview
// lighting evaluation, before multiplication by the explicit diffuse colour.
/** @brief 只向真实可见的不透明样本发布当前照明的 D0；失败不创建有效 donor。 */
[earlydepthstencil]
qcm_MfpDonorOutput qcm_mfp_diffuse_donor(VertexOutput input, bool front_facing : SV_IsFrontFace,
    uint sample_index : SV_SampleIndex, uint primitive_index : SV_PrimitiveID) {
    uint2 pixel = uint2(input.clip_position.xy);
    if (!engine_visible_fragment(int2(pixel),sample_index,input.instance_index,primitive_index)) { discard; }
    Surface s = engine_surface_at_sample(input,front_facing,sample_index);
    SurfaceLitAttributes a = evaluate_material(s);
    if (!a.material_valid) { discard; }
    SurfaceLitLightingComponents lighting = surface_lit_lighting_components(s,a,false);
    float3 diffuse = min(lighting.diffuse_coefficient * sqrt(surface_lit_diffuse(a)),32255.0);
    return qcm_mfp_publish_diffuse(diffuse,pixel,sample_index);
}
