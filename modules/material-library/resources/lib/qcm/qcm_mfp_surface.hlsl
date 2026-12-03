// requires: qcm_mfp_publish, qcm_mfp_workbench
// Actual source-local material publication into the current workbench frame.
// Callers own their source interpretation and provide an evaluated surface;
// this shared pass never parses a game packet or replaces private selectors.
uint qcm_mfp_surface_status_word(uint2 pixel, uint sample_index) {
    return (pixel.y * engine_preparation_extent.viewport.x + pixel.x) * 4u + sample_index;
}
uint qcm_mfp_surface_status_or(uint word, uint flags) {
    uint previous;
    InterlockedOr(engine_preparation_mfp_status[word],flags,previous);
    return previous;
}

// Preparation records actual ownership even if a later material or lighting
// evaluation fails. It does not publish a synthetic valid D0.
[earlydepthstencil]
void qcm_mfp_surface_preparation(VertexOutput input, uint sample_index : SV_SampleIndex,
    uint primitive_index : SV_PrimitiveID) {
    uint2 pixel = uint2(input.clip_position.xy);
    if (engine_visible_fragment(int2(pixel),sample_index,input.instance_index,primitive_index)) {
        qcm_mfp_surface_status_or(qcm_mfp_surface_status_word(pixel,sample_index),1u);
    }
}

struct qcm_MfpMrtOutput {
    float3 non_diffuse : SV_Target0;
    float3 diffuse : SV_Target1;
    float4 p : SV_Target2;
    float2 g : SV_Target3;
    uint coverage : SV_Coverage;
};

/** @brief 从当前材质、实际光照和相机发布量化 P/G 及未量化 sqrt(C) 的 D0。 */
qcm_MfpMrtOutput qcm_mfp_surface_mrt(Surface s, SurfaceLitAttributes a) {
    uint2 pixel = uint2(s.fragment_position.xy);
    uint sample_index = s.sample_index;
    uint word = qcm_mfp_surface_status_word(pixel,sample_index);
    qcm_MfpMrtOutput output = (qcm_MfpMrtOutput)0;
    output.coverage = 1u << sample_index;
    if (!a.material_valid) {
        qcm_mfp_surface_status_or(word,4u);
        return output;
    }
    qcm_MfpWorkbenchFrame adapter = qcm_mfp_workbench_frame(params.preview_mfp_phase_policy);
    if (adapter.issues != 0u) {
        qcm_mfp_surface_status_or(word,adapter.issues << 2u);
        return output;
    }
    qcm_MfpPublishMaterial material = {surface_lit_diffuse(a),a.screen_mean_free_path,
        a.screen_mfp_presence,a.screen_aggregate_wet};
    qcm_MfpPublishFrame view = {s.fragment_position.w * adapter.source_scale,
        1.0 / float(frame.viewport.x * 2u),adapter.tan_half_fov.x,
        params.preview_mfp_controls.x,params.preview_mfp_controls.y};
    qcm_MfpPublishResult published = qcm_mfp_publish(material,view);
    if (published.issues != 0u) {
        qcm_mfp_surface_status_or(word,published.issues << 2u);
        return output;
    }
    SurfaceLitLightingComponents lighting = surface_lit_lighting_components(s,a,false);
    float3 diffuse = a.screen_aggregate_wet >= 1.0 ? float3(0.0,0.0,0.0)
        : min(lighting.diffuse_coefficient * published.sqrt_color,32255.0);
    float3 non_diffuse = min(lighting.non_diffuse,32255.0);
    if (!all(isfinite(diffuse)) || !all(isfinite(non_diffuse))) {
        qcm_mfp_surface_status_or(word,4u);
        return output;
    }
    // draw.state.x is the renderer's per-mesh highlighted bool, not the
    // independent engine_visibility material ID. Keep it outside D0/RGB.
    uint selected = draw.state.x != 0u ? qcm_mfp_status_selected : 0u;
    uint previous = qcm_mfp_surface_status_or(word,2u | selected);
    if ((previous & 2u) != 0u) {
        qcm_mfp_surface_status_or(word,8u);
        return output;
    }
    output.non_diffuse = non_diffuse + (published.publish_128 != 0u ? 0.0 : diffuse * published.sqrt_color);
    output.diffuse = diffuse;
    // Explicit workbench attachment initialization: P is zero when not
    // published. This does not claim the native UAV clear/alias schedule.
    if (published.write_p) { output.p = published.p; }
    output.g = published.g;
    return output;
}
