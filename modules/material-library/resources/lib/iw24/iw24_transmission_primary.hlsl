// requires: iw24_height_optical_primary, iw24_thin_film_primary
/** @brief 两个独立传输程序的层标量；原位身份由所属提供方核验。 */
struct iw24_TransmissionLayerScalars {
    float film;
    float additional_diffuse;
};
/** @brief 保留自身 bit12 / bit15 的独立 producer；此处传入的是原 mask.B 或 bit21 的常量分支。
 * @note 不把 BF 程序的 alpha 输入通道推广到本程序，也不合成原生帧数据。
 */
iw24_TransmissionLayerScalars iw24_unpack_transmission_scalars(float4 angular,uint4 words,
    uint4 coefficients,uint4 optical){
    float selected=(words.x&2097152u)!=0u?1.0:angular.b;
    iw24_TransmissionLayerScalars result;
    result.film=iw24_thin_film_scalar(selected,words,optical);
    result.additional_diffuse=0.0;
    if((words.x&32768u)!=0u){
        precise float gain=f16tof32((coefficients.w>>22u)<<5u);
        result.additional_diffuse=gain*selected;
    }
    return result;
}
/** @brief 保留自身 normal-mode0 插值及 normal-mode4 加法；两个标量各有独立启用权重。 */
iw24_TransmissionLayerScalars iw24_fold_transmission_scalars(iw24_TransmissionLayerScalars base,
    iw24_TransmissionLayerScalars layer,uint4 words,float weight){
    base.film=iw24_fold_thin_film(base.film,layer.film,words,weight);
    float enabled=(words.x&32768u)!=0u?weight:0.0;
    if((words.x&12u)==0u){
        precise float delta=layer.additional_diffuse-base.additional_diffuse;
        delta=enabled*delta;
        base.additional_diffuse=delta+base.additional_diffuse;
    }else{
        precise float added=enabled*layer.additional_diffuse;
        base.additional_diffuse=added+base.additional_diffuse;
    }
    return base;
}
/** @brief 以两个独立传输 PS 已核的 RG/BA 次序构造 RGB 能量；不选择 LUT 或采样状态。 */
float3 iw24_transmission_energy(float4 lookup,float3 f0,float thickness_squared){
    precise float weight=1.0-thickness_squared;
    precise float coefficient=(lookup.b-lookup.r)*weight;
    coefficient=coefficient+lookup.r;
    precise float bias=(lookup.a-lookup.g)*weight;
    bias=bias+lookup.g;
    precise float3 energy=coefficient*f0;
    return energy+bias;
}

/** @brief 保留本程序附加漫反射的第二次反射及半向量；不以单位法线代数化简原 producer。
 * @param[in] reflected_view 原本地法线对入射视向的第一次反射。
 * @param[in] opposite_normal 原本地法线逐分量取负值。
 */
float iw24_transmission_diffuse_multiplier(float3 reflected_view,float3 opposite_normal,float3 light,float gain){
    if(gain>0.0){
        precise float projected=dot(reflected_view,opposite_normal);
        projected=projected*2.0;
        precise float3 correction=projected*opposite_normal;
        precise float3 second_reflection=reflected_view-correction;
        precise float3 half_direction=second_reflection+light;
        float inverse=rsqrt(dot(half_direction,half_direction));
        precise float3 half_vector=half_direction*inverse;
        float normal_half=dot(opposite_normal,half_vector);
        return iw24_primary_additional_diffuse(normal_half,gain);
    }
    return 1.0;
}
