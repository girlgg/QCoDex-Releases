// requires: qcm_mfp_donor_publish

/** @brief Eye 保留自身四组顶点来源和显式深度的当前帧 D0 输出。 */
struct qcm_EyeCurrentDonorOutput {
    float3 diffuse : SV_Target1;
    uint coverage : SV_Coverage;
    float depth : SV_Depth;
};

/** @brief 只向真实可见样本发布 Eye 的 K*sqrt(C)；有符号结果越出 UFLOAT 域时报告问题。 */
[earlydepthstencil]
qcm_EyeCurrentDonorOutput qcm_eye_current_diffuse_donor(EyeCurrentIdentifiedVertexOutput input,
    bool front_facing : SV_IsFrontFace, uint sample_index : SV_SampleIndex,
    uint primitive_index : SV_PrimitiveID) {
    uint2 pixel = uint2(input.eye.geometry.clip_position.xy);
    if (!engine_visible_fragment(int2(pixel),sample_index,input.instance_index,primitive_index)) { discard; }
    Surface s = eye_current_surface(input.eye,front_facing);
    s.sample_index = sample_index;
    s.sample_index_available = true;
    SurfaceEyeAttributes a = evaluate_material(s);
    EyeCurrentLightingComponents lighting = eye_current_lighting_components(s,a);
    float3 raw_diffuse = lighting.diffuse_coefficient * sqrt(a.albedo);
    qcm_EyeCurrentDonorOutput output = (qcm_EyeCurrentDonorOutput)0;
    output.depth = s.fragment_position.z;
    output.coverage = 1u << sample_index;
    // UFLOAT cannot represent negative D0. Keep signed source values intact;
    // this is an execution-domain diagnostic, not a replacement donor of zero.
    if (!engine_source_record_validated() || !all(isfinite(a.albedo)) || any(a.albedo < 0.0)
        || !all(isfinite(raw_diffuse)) || any(raw_diffuse < 0.0)) {
        qcm_mfp_status_or(qcm_mfp_status_word(pixel,sample_index),4u);
        return output;
    }
    float3 diffuse = min(raw_diffuse,32255.0);
    qcm_MfpDonorOutput published = qcm_mfp_publish_diffuse(diffuse,pixel,sample_index);
    output.diffuse = published.diffuse;
    output.coverage = published.coverage;
    return output;
}
