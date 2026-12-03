// requires: qcm_mfp_workbench
// Actual per-sample HDR composition. Texture-array layers retain the physical
// sample identity; single-sample mode consumes only the actual layer zero.

struct MfpScreenOutput {
    [[vk::location(0)]] [[vk::index(0)]] float4 source : SV_Target0;
    [[vk::location(0)]] [[vk::index(1)]] float4 attenuation : SV_Target1;
};

float4 vs_mfp_resolve(uint index : SV_VertexID) : SV_Position {
    float2 first_two = index == 1u ? float2(3.0, -1.0) : float2(-1.0, -1.0);
    return float4(index == 2u ? float2(-1.0, 3.0) : first_two, 0.0, 1.0);
}

/** @brief 双源替换仅作用于当前owner样本；未owner结果的source与attenuation均为0。 */
MfpScreenOutput fs_mfp_resolve(float4 position : SV_Position, uint sample_index : SV_SampleIndex) {
    MfpScreenOutput result = (MfpScreenOutput)0;
    // Primary shading already owns material debug/unlit and its highlight.
    // Zero source and attenuation preserve that actual primary HDR output.
    if (frame.environment.w >= 1.0 && frame.environment.w <= 6.0) {
        return result;
    }
    uint2 pixel = uint2(position.xy);
    uint4 view = engine_preparation_mfp_resolved_view_info();
    float4 source;
    if ((frame.light_count.z != 1u && frame.light_count.z != 4u) || sample_index >= frame.light_count.z
        || any(view.xy != engine_preparation_extent.viewport.xy) || view.z != 4u || view.w != 1u
        || any(pixel >= view.xy)) {
        source = qcm_mfp_issue_colour(qcm_mfp_issue_sample_contract);
    } else {
        source = engine_preparation_mfp_resolved.Load(int4(pixel, sample_index, 0));
        if (!qcm_skin_sss_finite4(source) || (source.a != 0.0 && source.a != 1.0)) {
            source = qcm_mfp_issue_colour(qcm_mfp_issue_status);
        }
    }
    result.source = source;
    result.attenuation = source.aaaa;
    return result;
}
