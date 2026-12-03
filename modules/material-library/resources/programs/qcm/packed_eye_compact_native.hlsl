/** @brief 独立 compact 眼睛局部响应；来源、原字和实际图像由其自身提供方资格绑定。 */
PackedEyeAttributes evaluate_material(Surface s) {
    PackedEyeAttributes a=iw24_evaluate_eye(s,true,params.native_eye_tint_words);
    precise float3 emission=sample_native_eye_emission(a.iris_uv).rgb;
    if((params.native_eye_compact_controls.y&1u)!=0u) {
        emission=params.surface_emission_exposure*emission;
    }
    uint word=params.native_eye_emission_words.y;
    float3 coefficients=f16tof32(uint3((word<<4u)&32752u,(word>>7u)&32752u,(word>>22u)<<5u));
    emission=coefficients*emission;
    precise float3 removed=emission*a.sclera_weight;
    a.native_emission=emission-removed;
    a.native_emission_enabled=1.0;
    return a;
}
