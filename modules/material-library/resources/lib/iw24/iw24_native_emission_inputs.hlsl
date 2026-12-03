/** @brief 已分别核验的发光人物 profile 共用本地单 DV 输入；来源、时间及必需图像由提供方核验。 */
iw24_PackedLitAttributes iw24_evaluate_native_emission_inputs(Surface s){
    iw24_PackedLitAttributes a=iw24_evaluate_packed_basic_inputs(s,true,params.native_angular_words);
    float2 uv=iw24_base_uv(s.uv,params.surface0_words);
    // Own rawS is unclamped at1007, then unconditionally saturated at6307
    // after inactive layers/no-service phis; the shared base saturation is retained.
    a.native_occlusion=sample_native_occlusion(uv).b;
    a.native_angular_gain=0.0;
    if((params.surface0_words.x&63488u)!=0u){
        float4 angular_mask=sample_native_angular_mask(uv);
        if((params.surface0_words.x&16384u)!=0u){
            precise float mask=angular_mask.r*asfloat(0x3b808081u);
            if((params.surface0_words.x&2097152u)!=0u)mask=asfloat(0x3b808081u);
            a.native_angular_gain=mask*float(params.native_angular_words.z>>24u);
        }
    }
    a.native_dual_roughness=0.0;
    return a;
}
/** @brief 只解释原 C108 本地增益和其自己的曝光门，不并入最终 C36 曝光。 */
float iw24_emission_extra_gain(){
    return iw24_emission_gain(params.native_extra_controls,params.surface_emission_exposure);
}
/** @brief 原 R94.R 在所有 extra 混合后无条件读取，之后才应用独立最终曝光门。 */
float3 iw24_emission_finish(Surface s,float3 emission){
    precise float3 result=sample_native_extra_mask(s.uv).r*emission;
    if((params.native_emission_controls.y&1u)!=0u)result=params.surface_emission_exposure*result;
    return result;
}
