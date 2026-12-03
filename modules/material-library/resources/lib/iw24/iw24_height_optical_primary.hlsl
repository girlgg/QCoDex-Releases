// requires: iw24_height_primary
/** @brief 各自已核高度层的光学载荷；不包括最终照明、实例行或视图覆盖。 */
struct iw24_HeightOpticalFields {
    float3 absorption;
    float thickness;
    float3 scatter_colour;
};
/** @brief 保留启用位与原始 R8..11/R4..7 的独立吸收、厚度和散射解码。 */
iw24_HeightOpticalFields iw24_unpack_height_optical(float3 absorption_sample,float4 angular,
    uint4 words,uint4 coefficients,uint4 optical,bool beer){
    iw24_HeightOpticalFields result;
    result.absorption=127.0;
    if(beer&&(words.x&1024u)!=0u)result.absorption=iw24_native_absorption_unclamped(absorption_sample,optical);
    result.thickness=asfloat(0x3b808081u);
    if((words.x&2048u)!=0u){
        precise float thickness=f16tof32((optical.z<<4u)&32752u)*angular.a;
        result.thickness=max(thickness,asfloat(0x3b808081u));
    }
    result.scatter_colour=0.0;
    if((words.x&8192u)!=0u){
        precise float gain=float((coefficients.z>>16u)&255u)*asfloat(0x3c008081u);
        result.scatter_colour=gain*((words.x&2097152u)!=0u?angular.rgb:angular.ggg);
    }
    return result;
}
/** @brief 保留自身 normal-mode0 插值与 mode4 加法；独立原始位决定每个光学权重。 */
iw24_HeightOpticalFields iw24_fold_height_optical(iw24_HeightOpticalFields base,
    iw24_HeightOpticalFields layer,uint4 words,float weight){
    float absorption_weight=(words.x&1024u)!=0u?weight:0.0;
    float thickness_weight=(words.x&2048u)!=0u?weight:0.0;
    float scatter_weight=(words.x&8192u)!=0u?weight:0.0;
    if((words.x&12u)==0u){
        precise float3 absorption=layer.absorption-base.absorption;
        absorption=absorption_weight*absorption;
        base.absorption=absorption+base.absorption;
        precise float thickness=layer.thickness-base.thickness;
        thickness=thickness_weight*thickness;
        base.thickness=thickness+base.thickness;
        precise float3 scatter=layer.scatter_colour-base.scatter_colour;
        scatter=scatter_weight*scatter;
        base.scatter_colour=scatter+base.scatter_colour;
    }else{
        precise float3 absorption=absorption_weight*layer.absorption;
        base.absorption=absorption+base.absorption;
        precise float thickness=thickness_weight*layer.thickness;
        base.thickness=thickness+base.thickness;
        precise float3 scatter=scatter_weight*layer.scatter_colour;
        base.scatter_colour=scatter+base.scatter_colour;
    }
    return base;
}
