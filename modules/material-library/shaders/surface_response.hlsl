// Authored standard response, independent of any native material encoding.
struct MaterialSurfaceResponse {
    float3 diffuse;float3 f0;float roughness;float3 normal;
    float3 emission;float occlusion;float opacity;uint model;
    // 原始底色与 1 + 金属度。零表示着色程序未发布此接收面输入。
    float4 receiver_source;
    // 接收面漫反射底色与金属度重新组合时保留原有介电反射率。
    float receiver_dielectric_f0;
    // 掠射高光颜色，零值关闭。角度和逐灯能量由光照程序计算。
    float3 sheen;
};
/** @brief 求同一标准 BRDF 的漫反射系数与独立镜面项，二者均包含投影余弦。 */
float3 material_surface_brdf(float3 n, float3 v, float3 l, MaterialSurfaceResponse a, float projected_cosine,
    out float3 diffuse_coefficient, out float3 non_diffuse) {
    float nl=max(dot(n,l),0.0),nv=max(dot(n,v),0.0001);
    diffuse_coefficient = 0.0;
    non_diffuse = 0.0;
    if (nl <= 0.0) {
        return 0.0;
    }
    float3 h=normalize(v+l);float nh=max(dot(n,h),0.0),vh=max(dot(v,h),0.0);
    float alpha=max(a.roughness*a.roughness,0.0009),a2=alpha*alpha;
    float d=a2/(PI*pow(nh*nh*(a2-1.0)+1.0,2.0));float k=pow(a.roughness+1.0,2.0)/8.0;
    float g=(nl/(nl*(1.0-k)+k))*(nv/(nv*(1.0-k)+k));float3 f=a.f0+(1.0-a.f0)*pow(1.0-vh,5.0);
    const float cosine_weight = projected_cosine >= 0.0 ? projected_cosine : nl;
    const float3 specular = d*g*f/max(4.0*nl*nv,0.0001);
    diffuse_coefficient = ((1.0-f)/PI)*cosine_weight;
    non_diffuse = specular*cosine_weight;
    return ((1.0-f)*a.diffuse/PI+specular)*cosine_weight;
}

float3 material_surface_brdf(float3 n,float3 v,float3 l,MaterialSurfaceResponse a,float projected_cosine=-1.0){
    float3 diffuse_coefficient, non_diffuse;
    return material_surface_brdf(n, v, l, a, projected_cosine, diffuse_coefficient, non_diffuse);
}
