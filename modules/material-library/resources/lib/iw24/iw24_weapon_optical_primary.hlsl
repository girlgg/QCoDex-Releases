// requires: iw24_primary_brdf, iw24_packed_native_types, iw24_thin_film_primary
/** @brief 两个独立镜片程序的局部输入；帧权重必须来自真实来源，不能由参考模型请求生成。 */
struct iw24_WeaponLensAttributes {
    iw24_PackedLitAttributes surface;
    float film;
    float frame_weight;
};
/** @brief 保留自身双源输出：delta*coverage、coverage*partial、frame、负号和原 min 上界。 */
float3 iw24_weapon_lens_destination(float3 beer,float energy,float coverage,float frame_weight){
    precise float3 delta=beer*energy;
    delta=delta-1.0;
    precise float3 partial=delta*coverage;
    precise float3 product=coverage*partial;
    product=product*frame_weight;
    precise float3 loss=-0.0-product;
    loss=min(loss,32255.0);
    return 1.0-loss;
}

/** @brief 自身 PS211 的无 cb255 载荷；不生成或保存原生帧权重。 */
struct iw24_WeaponLensFrontAttributes {
    iw24_PackedLitAttributes surface;
    float film;
};
/** @brief 由各自已核程序调用的薄膜校正；实际图像和采样状态仍由来源门限定。 */
float3 iw24_weapon_optical_film(iw24_PackedLitAttributes surface,float film,float3 base,float cosine){
    if(film>0.0){
        float3 sampled=ff24_thin_film_texture.SampleLevel(ff24_thin_film_sampler,float2(film,cosine),0.0).rgb;
        return iw24_thin_film_lookup(base,iw24_077_f0(surface),sampled);
    }
    return base;
}
/** @brief 保留原 RG/BA、厚度平方及可选薄膜的能量运算次序。 */
float iw24_weapon_optical_energy(iw24_PackedLitAttributes surface,float film,float cosine){
    float4 lookup=ff24_brdf_energy_texture.SampleLevel(ff24_brdf_energy_sampler,
        float2(cosine,surface.smoothness)*0.984375+0.0078125,0.0);
    float3 reflected=iw24_primary_optical_reflectance(lookup,surface.thickness,iw24_077_f0(surface));
    reflected=iw24_weapon_optical_film(surface,film,reflected,cosine);
    return 1.0-max(reflected.r,max(reflected.g,reflected.b));
}
/** @brief 保留原视向 Beer 的指数、127 门及每通道选择，不提供来源默认值。 */
float3 iw24_weapon_optical_view_beer(iw24_PackedLitAttributes surface,float nv){
    precise float distance=surface.thickness/max(nv,asfloat(0x3a83126fu));
    precise float3 power=surface.absorption*asfloat(0xbfb8aa3bu);
    power=power*distance;
    float3 beer=select(surface.absorption<127.0,saturate(exp2(power)),float3(0,0,0));
    return beer;
}
/** @brief 共同的 front 单 DV / Fresnel 核；背向能力仍由各自固定模型决定。 */
float3 iw24_weapon_optical_front_response(iw24_PackedLitAttributes surface,float film,
    float3 n,float3 v,float3 l,float raw_nl,float3 f0,float3 cd){
    float3 h=normalize(v+l);
    float nh=dot(n,h),nv=saturate(dot(n,v)),vh=dot(v,h);
    float dv=iw24_primary_dv(iw24_077_roughness(surface),nh*nh,nv,abs(raw_nl));
    float square=saturate(surface.thickness*surface.thickness);
    float power=iw24_primary_thickness_power(1.0-abs(vh),square);
    precise float3 fresnel=power*(1.0-f0)+f0;
    fresnel=iw24_weapon_optical_film(surface,film,fresnel,abs(vh));
    return iw24_primary_front_response_fresnel_diffuse(cd,fresnel,dv,raw_nl,vh,
        iw24_weapon_optical_energy(surface,film,raw_nl),surface.native_occlusion,surface.native_angular_gain,1.0);
}
/** @brief 自身 PS211 先平方 coverage，再乘 RGB delta；不借用其它镜片的顺序或帧乘法。 */
float3 iw24_weapon_lens_front_destination(float3 beer,float energy,float coverage){
    precise float3 delta=beer*energy;
    delta=delta-1.0;
    precise float coverage_squared=coverage*coverage;
    precise float3 product=coverage_squared*delta;
    precise float3 loss=-0.0-product;
    loss=min(loss,32255.0);
    return 1.0-loss;
}
