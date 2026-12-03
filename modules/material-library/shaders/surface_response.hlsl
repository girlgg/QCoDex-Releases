// Authored standard response, independent of any native material encoding.
struct MaterialSurfaceResponse {
    float3 diffuse;float3 f0;float roughness;float3 normal;
    float3 emission;float occlusion;float opacity;uint model;
};
float3 material_surface_brdf(float3 n,float3 v,float3 l,MaterialSurfaceResponse a,float projected_cosine=-1.0){
    float nl=max(dot(n,l),0.0),nv=max(dot(n,v),0.0001);if(nl<=0)return 0.0;
    float3 h=normalize(v+l);float nh=max(dot(n,h),0.0),vh=max(dot(v,h),0.0);
    float alpha=max(a.roughness*a.roughness,0.0009),a2=alpha*alpha;
    float d=a2/(PI*pow(nh*nh*(a2-1.0)+1.0,2.0));float k=pow(a.roughness+1.0,2.0)/8.0;
    float g=(nl/(nl*(1.0-k)+k))*(nv/(nv*(1.0-k)+k));float3 f=a.f0+(1.0-a.f0)*pow(1.0-vh,5.0);
    const float cosine_weight = projected_cosine >= 0.0 ? projected_cosine : nl;
    return ((1.0-f)*a.diffuse/PI+d*g*f/max(4.0*nl*nv,0.0001))*cosine_weight;
}
