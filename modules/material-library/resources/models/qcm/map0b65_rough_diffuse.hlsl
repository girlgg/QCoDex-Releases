/** @brief PS0B65 自身 source-local 粗糙漫反射与普通 RGB 输出；不接 F0/GGX/Source35。 */
struct qcm_Map0b65Attributes {
    /// @brief 自身局部 Cd；不作金属度或 F0 投影。
    float3 albedo;
    /// @brief 真实参考几何的世界法线，使用时按原参考切口归一。
    float3 normal;
    /// @brief 原输入与真实 required 图均已准备；缺源时不发布有效表面。
    bool material_valid;
};
typedef qcm_Map0b65Attributes MaterialAttributes;
/** @brief 原 overlay 保留臂的 literal G=.35；光栅使用明确的工作台 footprint1，ray 无屏幕导数。 */
float map0b65_roughness(qcm_Map0b65Attributes a) {
    precise float g=asfloat(0x3eb33333u);
    precise float roughness=max(1.0-g,asfloat(0x3cf5c28fu));
#ifdef QCODEX_MATERIAL_RAY_STAGE
    return roughness;
#else
    precise float variance=qcm_native_geometric_variance(normalize(a.normal),1.0);
    return qcm_native_filtered_roughness(variance,roughness);
#endif
}
/** @brief 原两种 direct caller 的商先算、VH²后乘与独立末序；只消费工作台已给定灯方向。 */
float map0b65_direct_response(float3 n,float3 v,float3 l,float roughness) {
    precise float3 sum=v+l;
    precise float length_squared=dot(sum,sum);
    if(length_squared<=asfloat(0x00800000u)){return 0.0;}
    precise float3 h=sum*rsqrt(length_squared);
    precise float nh=abs(dot(n,h));
    precise float vh=dot(v,h);
    qcm_NativeRoughDiffuseTerms terms=qcm_native_rough_diffuse_terms(roughness,nh);
    precise float product=terms.numerator*terms.fit;
    precise float quotient=product/terms.denominator;
    precise float vh_squared=vh*vh;
    precise float first=vh_squared*quotient;
    precise float raw_nl=dot(n,l);
    precise float pow_l=qcm_native_pow5_bits(1.0-raw_nl);
    precise float pow_v=qcm_native_pow5_bits(asfloat(0x3f7fff58u)-abs(dot(n,v)));
    precise float left=1.0-pow_l;
    precise float scale=left*1.0499999523162842;
    precise float right=1.0-pow_v;
    precise float second=scale*right;
    precise float delta=(first-second)*roughness;
    precise float broad=terms.square*0.3799999952316284;
    precise float base=second+broad;
    precise float response=base+delta;
    // 原 presence=0 的末端算式仍单独保留；不把它解释成默认实例字段。
    precise float remainder=1.0-response;
    precise float adjustment=remainder*0.0;
    return adjustment+response;
}
/** @brief 自身环境响应先加 broad 再加 roughness delta；保留与旧 wrapper 不同的末序。 */
float map0b65_environment_response(float cosine,float roughness) {
    precise float half_cosine=cosine*0.5;
    precise float a=half_cosine+0.5;
    precise float root=asfloat((asint(a)>>1)+532487669);
    qcm_NativeRoughDiffuseTerms terms=qcm_native_rough_diffuse_terms(roughness,root);
    precise float product=terms.numerator*terms.fit;
    precise float quotient=product/terms.denominator;
    precise float first=quotient*a;
    precise float pow_value=qcm_native_pow5_bits(1.0-cosine);
    precise float second=(1.0-pow_value)*1.0499999523162842;
    precise float delta=(first-second)*roughness;
    precise float broad=terms.square*0.3799999952316284;
    precise float base=second+broad;
    precise float response=base+delta;
    precise float remainder=1.0-response;
    precise float adjustment=remainder*0.0;
    return adjustment+response;
}
/** @brief 原普通输出的两次 sqrt(Cd) 因子与各 MRT 上限；不重关联成 Cd*illumination。 */
float3 map0b65_colour_sink(float3 colour,float3 illumination) {
    precise float3 root=sqrt(colour);
    precise float3 first=root*illumination;
    precise float3 mrt1=min(first,32255.0);
    precise float3 second=mrt1*root;
    precise float3 independent=min(float3(0.0,0.0,0.0),32255.0);
    return independent+second;
}
/** @brief 原 AO=1 的方向权重；PI、灯形及照度单位是工作台的显式参考适配。 */
float map0b65_directional(float nl) {
    precise float squared=nl*nl;
    precise float reciprocal=asfloat(2129859010);
    return saturate(squared*reciprocal)*nl/PI;
}
float engine_opacity(qcm_Map0b65Attributes a){return 1.0;}
float3 engine_debug(Surface s,qcm_Map0b65Attributes a,float mode) {
    if(mode==1.0){return a.albedo;}
    if(mode==2.0){return normalize(a.normal)*0.5+0.5;}
    if(mode==3.0){return map0b65_roughness(a).xxx;}
    if(mode==5.0){return 1.0;}
    return 0.0;
}
float3 engine_shade(Surface s,qcm_Map0b65Attributes a,bool scene) {
    if(!a.material_valid){discard;}
    float3 n=normalize(a.normal),v=s.view_dir;
    float roughness=map0b65_roughness(a);
    precise float3 illumination=0.0;
    if(frame.environment.y>0.0) {
        float cosine=saturate(dot(n,v));
        precise float response=map0b65_environment_response(cosine,roughness);
        precise float3 irradiance=sh_irradiance(n)*frame.environment.y;
        precise float3 environment=irradiance*response;
        illumination=illumination+environment;
    }
    for(uint i=0u;i<frame.light_count.x;++i) {
        float3 l;float attenuation;
        scene_light_sample(lights[i],s.world_position,l,attenuation);
        precise float nl=saturate(dot(n,l));
        if(nl>0.0) {
            precise float response=map0b65_direct_response(n,v,l,roughness);
            precise float directional=map0b65_directional(nl);
            precise float3 incoming=lights[i].radiance.xyz*attenuation;
            precise float3 weighted=incoming*directional;
            precise float3 contribution=weighted*response;
            illumination=illumination+min(contribution,32255.0);
        }
    }
    return map0b65_colour_sink(a.albedo,illumination);
}
uint engine_coverage(float opacity,float dx,float dy,float cutoff){return opacity>=cutoff?0xffffffffu:0u;}
