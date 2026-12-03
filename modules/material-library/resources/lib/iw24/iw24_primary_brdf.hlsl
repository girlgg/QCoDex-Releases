// Qualified local FF24 RGB F0, denominator and integer-bit Fresnel.
float iw24_primary_metal(float reflectance){
    return saturate(reflectance-asfloat(0x3dcccccdu))*asfloat(0x3f8e38e4u);
}
float3 iw24_primary_f0(float3 albedo,float reflectance){
    return saturate(iw24_primary_metal(reflectance)*albedo+min(reflectance,asfloat(0x3dcccccdu)));
}
float3 iw24_primary_diffuse(float3 albedo,float reflectance){
    return saturate(saturate(1.0-iw24_primary_metal(reflectance))*albedo);
}
float iw24_primary_sqrt(float value){return asfloat((asint(value)>>1)+532487669);}
float iw24_primary_pow5(float value){
    // Native fptosi overflows at exact zero. Zero is the explicit finite
    // preview endpoint; positive representable (1-cosine) uses original bits.
    if(value<=0.0)return 0.0;
    precise float bits=float(asint(value));
    precise float scaled=bits*5.0;
    precise float adjusted=scaled-4261169664.0;
    return asfloat(int(adjusted));
}
float iw24_primary_dv_denominator(float roughness,float nh_squared,float nv,float nl_absolute,out float r4){
    // Independently identical PS077/46ea/f854/305 and d11 local denominator.
    precise float r2=roughness*roughness;
    r4=r2*r2;
    precise float inverse=1.0-r4;
    precise float nv_squared=nv*nv;
    precise float av=nv_squared*inverse;
    av=av+r4;
    precise float bv=iw24_primary_sqrt(av)+nv;
    precise float q0=r4*nh_squared,q1=1.0-nh_squared,q=q1+q0;
    precise float nl_squared=nl_absolute*nl_absolute;
    precise float al=nl_squared*inverse;
    al=al+r4;
    precise float bl=iw24_primary_sqrt(al)+nl_absolute;
    precise float denominator=q*q;
    denominator=denominator*bv;
    denominator=denominator*bl;
    return denominator;
}
float iw24_primary_dv(float roughness,float nh_squared,float nv,float nl_absolute){
    // PS077 SSA7878..7906: original numerator/divide/multiply order retained.
    precise float r4;
    precise float denominator=iw24_primary_dv_denominator(roughness,nh_squared,nv,nl_absolute,r4);
    precise float dv=asfloat(0x3f850000u)/denominator;
    return dv*r4;
}

float iw24_primary_dual_dv(float roughness_a,float roughness_b,float nh_squared,float nv,float nl_absolute){
    // Independently equal d11 SSA8638..8696 and 309c SSA9351..9409.
    precise float r4a,r4b;
    precise float da=iw24_primary_dv_denominator(roughness_a,nh_squared,nv,nl_absolute,r4a);
    precise float reciprocal_a=1.0/da;
    precise float ua=r4a*reciprocal_a;
    precise float first=ua*asfloat(0x3f850000u);
    precise float db=iw24_primary_dv_denominator(roughness_b,nh_squared,nv,nl_absolute,r4b);
    precise float reciprocal_b=1.0/db;
    precise float ub=r4b*reciprocal_b;
    precise float delta=ub-ua;
    precise float correction=delta*asfloat(0x3e1f999au);
    return correction+first;
}
float iw24_primary_diffuse_energy(float3 f0,float sample_b,float sample_a){
    precise float3 energy=sample_b*f0+sample_a;
    return 1.0-max(energy.r,max(energy.g,energy.b));
}
/** @brief 按已核厚度平方在原 RG / BA 两组能量系数间插值，再逐 RGB 乘加 F0。
 * @note 只接收普通数值；各调用方独立核验原图、采样位置、光滑度与来源资格。
 */
float3 iw24_primary_optical_reflectance(float4 lookup,float thickness,float3 f0){
    precise float squared=thickness*thickness;
    squared=saturate(squared);
    precise float weight=1.0-squared;
    precise float coefficient=(lookup.b-lookup.r)*weight;
    coefficient=coefficient+lookup.r;
    precise float bias=(lookup.a-lookup.g)*weight;
    bias=bias+lookup.g;
    precise float3 result=coefficient*f0+bias;
    return result;
}
/** @brief 保留各自原 PS 已核的 NL / AO 位倒数前因子；不读材质、灯或场景。
 * @note 旧前向入口与双材质入口共用同一八节点体，原常量与乘法次序保持。
 */
float iw24_primary_horizon(float raw_nl,float occlusion){
    float nl=saturate(raw_nl);
    precise float inverse_visibility=asfloat(2129859010-asint(1.0-occlusion));
    precise float nl_squared=nl*nl;
    return saturate(nl_squared*inverse_visibility)*nl;
}
/** @brief 由各自已核的 Cd 计算角度颜色；黑色分支保留零倒数和原乘加次序。
 * @note 不读材质或场景；旧 front 与双组 response 共用同一数值体。
 */
float3 iw24_primary_angular_colour(float3 cd){
    precise float luminance=dot(cd,float3(asfloat(0x3e59b3d0u),asfloat(0x3f371759u),asfloat(0x3d93dd98u)));
    precise float inverse_luminance=luminance>0.0?1.0/luminance:0.0;
    precise float3 angular_colour=cd*inverse_luminance;
    angular_colour=angular_colour-1.0;
    angular_colour=angular_colour*0.5;
    angular_colour=angular_colour+1.0;
    return angular_colour;
}
/** @brief 同责前向响应的三个数值分量；调用方保留自身 coverage 与最终合成位置。 */
struct iw24_PrimaryFrontComponents {
    float3 diffuse;
    float3 specular;
    float horizon;
};
/** @brief 同一前向响应数值体；不附加来源默认值或 coverage。
 * @note Energy 仅由实际 caller 取 float 或 float3，保持旧 scalar 乘法和新 RGB 乘法各自宽度。
 */
template<typename Energy>
iw24_PrimaryFrontComponents iw24_primary_front_components(float3 cd,float3 fresnel,float dv,
    float raw_nl,float raw_vh,Energy diffuse_energy,float occlusion,float angular_gain,float diffuse_multiplier){
    precise float horizon=iw24_primary_horizon(raw_nl,occlusion);
    precise float3 angular_colour=iw24_primary_angular_colour(cd);
    precise float angular_power=iw24_primary_pow5(1.0-raw_vh);
    precise float angular_scalar=angular_power*angular_gain;
    precise Energy angular_weight=diffuse_energy*angular_scalar;
    precise float3 specular=fresnel*dv;
    specular=angular_weight*angular_colour+specular;
    precise float3 diffuse=cd*diffuse_energy;
    diffuse=diffuse*diffuse_multiplier;
    iw24_PrimaryFrontComponents result;
    result.diffuse=diffuse;result.specular=specular;result.horizon=horizon;
    return result;
}
/** @brief 既有 scalar-energy 入口保留广播及原 sum→horizon 次序。 */
float3 iw24_primary_front_response_fresnel_diffuse(float3 cd,float3 fresnel,float dv,float raw_nl,float raw_vh,
    float diffuse_energy,float occlusion,float angular_gain,float diffuse_multiplier){
    iw24_PrimaryFrontComponents response=iw24_primary_front_components(cd,fresnel,dv,raw_nl,raw_vh,
        diffuse_energy,occlusion,angular_gain,diffuse_multiplier);
    return (response.diffuse+response.specular)*response.horizon;
}
/** @brief RGB DV 先与原 Fresnel 逐分量相乘，再进入既有唯一前向合成体。
 * @note 旧 scalar DV 函数体保持原样；此处单位 DV 不改变有限 specular 值，编译时可直接消除。
 */
float3 iw24_primary_front_response_rgb_dv(float3 cd,float3 fresnel,float3 dv,float raw_nl,float raw_vh,
    float diffuse_energy,float occlusion,float angular_gain){
    precise float3 specular=fresnel*dv;
    return iw24_primary_front_response_fresnel_diffuse(cd,specular,1.0,raw_nl,raw_vh,
        diffuse_energy,occlusion,angular_gain,1.0);
}
/** @brief 既有调用方保留自身 F0 / power 表达式，再进入同一合成点。 */
float3 iw24_primary_front_response_power_diffuse(float3 cd,float3 f0,float dv,float raw_nl,float raw_vh,
    float diffuse_energy,float occlusion,float angular_gain,float power,float diffuse_multiplier){
    precise float3 fresnel=power*(1.0-f0)+f0;
    return iw24_primary_front_response_fresnel_diffuse(cd,fresnel,dv,raw_nl,raw_vh,
        diffuse_energy,occlusion,angular_gain,diffuse_multiplier);
}
float3 iw24_primary_front_response_power(float3 cd,float3 f0,float dv,float raw_nl,float raw_vh,
    float diffuse_energy,float occlusion,float angular_gain,float power){
    return iw24_primary_front_response_power_diffuse(cd,f0,dv,raw_nl,raw_vh,
        diffuse_energy,occlusion,angular_gain,power,1.0);
}

float3 iw24_primary_front_response(float3 cd,float3 f0,float dv,float raw_nl,float raw_vh,
    float diffuse_energy,float occlusion,float angular_gain){
    float power=iw24_primary_pow5(1.0-abs(raw_vh));
    return iw24_primary_front_response_power(cd,f0,dv,raw_nl,raw_vh,
        diffuse_energy,occlusion,angular_gain,power);
}
/** @brief 计算 PS3ceb 已证的附加漫反射倍率；独立镜面项保持原式。
 * @param[in] normal_half 原生响应使用的法线与归一化半向量点积。
 * @param[in] gain 由该 PS 自身层混合产生的附加标量。
 */
float iw24_primary_additional_diffuse(float normal_half,float gain){
    if(gain>0.0){
        precise float squared=normal_half*normal_half;
        precise float scaled=squared*asfloat(0x3f7ded29u);
        precise float denominator=1.0-scaled;
        denominator=denominator*denominator;
        precise float result=asfloat(0x3b04b5ddu)/denominator;
        result=result*gain;
        return result+1.0;
    }
    return 1.0;
}
/** @brief 将 PS3ceb 自身附加分量接入同一原生正向响应，不改写镜面或 horizon。 */
float3 iw24_primary_front_response_additional(float3 cd,float3 f0,float dv,float raw_nl,float raw_vh,
    float diffuse_energy,float occlusion,float angular_gain,float normal_half,float gain){
    float power=iw24_primary_pow5(1.0-abs(raw_vh));
    float multiplier=iw24_primary_additional_diffuse(normal_half,gain);
    return iw24_primary_front_response_power_diffuse(cd,f0,dv,raw_nl,raw_vh,
        diffuse_energy,occlusion,angular_gain,power,multiplier);
}
/** @brief 保留各自 RGB loss 的两段 coverage 乘积；不平方 coverage 或改变相乘分组。 */
float3 iw24_primary_sequential_coverage_product(float3 delta,float coverage){
    precise float3 partial=delta*coverage;
    precise float3 product=coverage*partial;
    return product;
}
/** @brief 计算各自已核背向 DV 的光滑度与局部颜色粗糙度；不读取帧或来源。
 * @note 旧背向入口与 World976C 共用原乘加顺序，输出保留原 saturate。
 */
float iw24_primary_absorption_back_roughness(float smoothness,float f0_green,float3 local_colour){
    precise float inverse_smoothness=1.0-smoothness;
    precise float coefficient=f0_green*asfloat(0x40968520u);
    coefficient=coefficient+asfloat(0x3edb1bbdu);
    precise float roughness=inverse_smoothness*coefficient;
    roughness=roughness+dot(local_colour,
        float3(asfloat(0x3e59b3d0u),asfloat(0x3f371759u),asfloat(0x3d93dd98u)));
    roughness=saturate(roughness);
    return roughness;
}
/** @brief 按原 Beer 与背向 NL/能量/DV 次序组合普通背向数值；来源及几何点积由调用者独立核验。 */
float3 iw24_primary_absorption_back_response(float3 absorption,float thickness,float raw_nl,
    float back_nl,float opposite_energy,float dv){
    precise float distance=thickness/max(abs(raw_nl),asfloat(0x3a83126fu));
    precise float3 power=absorption*asfloat(0xbfb8aa3bu);
    power=power*distance;
    float3 beer=select(absorption<127.0,saturate(exp2(power)),float3(0,0,0));
    precise float3 back=beer*back_nl;
    back=back*opposite_energy;
    return back*dv;
}
/** @brief 计算 c445/a796 各自证实相同的背向吸收与 DV 数学；能量由调用方保留自身 LUT 分量。
 * @note 所有参数均为普通数值，不读取 packet、材质属性或场景资源。
 */
float3 iw24_primary_absorption_back(float3 n,float3 v,float3 l,float smoothness,float f0_green,
    float3 local_colour,float3 absorption,float thickness,float opposite_energy){
    float raw_nl=dot(n,l),back_nl=saturate(-raw_nl),nv=saturate(dot(n,v));
    float roughness=iw24_primary_absorption_back_roughness(smoothness,f0_green,local_colour);
    float3 reflected=reflect(-v,n),h=normalize(l-reflected);
    float nh=dot(-n,h);
    float dv=iw24_primary_dv(max(roughness,asfloat(0x3c23d70au)),nh*nh,nv,back_nl);
    return iw24_primary_absorption_back_response(absorption,thickness,raw_nl,back_nl,opposite_energy,dv);
}

/** @brief 保留各自已核薄层厚度平方所选的位指数；不解释 packet 或属性。 */
float iw24_primary_thickness_power(float value,float thickness_squared){
    // PS47df SSA10065..10076. As in the qualified pow5 helper, exactzero
    // has a finite preview endpoint instead of undefined native fptosi overflow.
    if(value<=0.0)return 0.0;
    precise float exponent=5.0-thickness_squared*asfloat(0x3fccccccu);
    precise float offset=thickness_squared*asfloat(0x4ecb303au);
    offset=offset+asfloat(0xcf7dfc4au);
    precise float bits=float(asint(value));
    precise float scaled=bits*exponent;
    return asfloat(int(offset+scaled));
}
