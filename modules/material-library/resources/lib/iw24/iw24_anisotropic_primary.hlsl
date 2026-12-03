// requires: iw24_primary_brdf, iw24_packed_native_types
/** @brief PSd886 自身方向图响应；基础字段与原方向、强度分别保存，不解析来源布局。 */
struct iw24_AnisotropicAttributes {
    iw24_PackedLitAttributes surface;
    float3 direction;
    float anisotropy;
};
/** @brief 保留原 RG 编码方向在真实几何 T/B 中的第一次归一化；不补退化方向。 */
float3 iw24_anisotropic_tangent_direction(float4 sampled,float3 tangent,float3 bitangent){
    precise float x=sampled.r*2.0;
    x=x-1.0;
    precise float y=sampled.g*2.0;
    y=y-1.0;
    precise float3 first=x*tangent;
    precise float3 second=y*bitangent;
    return normalize(first+second);
}
/** @brief 保留原法线偏移乘法、相加及第二次归一化；amount 由自身原字段解释。 */
float3 iw24_anisotropic_normal_bias(float3 direction,float amount,float3 normal){
    precise float3 bias=amount*normal;
    return normalize(bias+direction);
}
/** @brief PSd886 原方向消费者；只提取同责纯步骤，原乘法和归一化次序不变。 */
float3 iw24_anisotropic_direction(float4 sampled,uint4 words,float3 tangent,float3 bitangent,float3 normal){
    float3 direction=iw24_anisotropic_tangent_direction(sampled,tangent,bitangent);
    precise float amount=asfloat(words.y)*sampled.a;
    return iw24_anisotropic_normal_bias(direction,amount,normal);
}
/** @brief 在调用方已夹至原下界的粗糙度上计算各向异性 DV，不进行光滑度往返换算。 */
float iw24_anisotropic_dv_at_roughness(float roughness,float nh_squared,float tangent_half,float nv,float nl_absolute,float anisotropy){
    precise float r2=roughness*roughness;
    precise float r4=r2*r2;
    precise float inverse=1.0-r4;
    precise float nv_squared=nv*nv;
    precise float av=nv_squared*inverse;
    av=av+r4;
    precise float bv=iw24_primary_sqrt(av)+nv;
    precise float ratio=max(1.0-anisotropy,asfloat(0x3a83126fu));
    precise float ratio_squared=ratio*ratio;
    precise float axis=ratio_squared*r4;
    precise float tangent_squared=tangent_half*tangent_half;
    precise float rest=1.0-nh_squared;
    rest=rest-tangent_squared;
    precise float projected=tangent_squared/axis;
    projected=projected+nh_squared;
    precise float other=rest/r4;
    precise float distribution=projected+other;
    precise float nl_squared=nl_absolute*nl_absolute;
    precise float al=nl_squared*inverse;
    al=al+r4;
    precise float bl=iw24_primary_sqrt(al)+nl_absolute;
    precise float area=r4*ratio;
    precise float denominator=distribution*distribution;
    denominator=denominator*area;
    denominator=denominator*bv;
    denominator=denominator*bl;
    return asfloat(0x3f850000u)/denominator;
}
/** @brief 既有 PSd886 / PS0251 入口保留原光滑度相减、夹取及同一分母运算次序。 */
float iw24_anisotropic_dv(float smoothness,float nh_squared,float tangent_half,float nv,float nl_absolute,float anisotropy){
    precise float roughness=max(1.0-smoothness,asfloat(0x3c23d70au));
    return iw24_anisotropic_dv_at_roughness(roughness,nh_squared,tangent_half,nv,nl_absolute,anisotropy);
}
