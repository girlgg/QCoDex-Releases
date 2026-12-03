/** @brief 自身完整原 PS 的 selector3 双材质输入与响应；提供方独立资格、原图和参考策略先通过。 */
PackedLitAttributes evaluate_material(Surface s){
    PackedLitAttributes a=iw24_evaluate_weapon_pair_source(s);
    float4 direction=sample_native_anisotropy_map(s.uv);
    float3x3 frame=mat_tangent_frame(s);
    float3 tangent=float3(frame[0][0],frame[1][0],frame[2][0]);
    float3 bitangent=float3(frame[0][1],frame[1][1],frame[2][1]);
    a.direction=iw24_anisotropic_direction(direction,params.native_anisotropy_words,tangent,bitangent,a.lower.normal);
    a.anisotropy=saturate(asfloat(params.native_anisotropy_words.x)*direction.b);
    a.anisotropic=1u;
    return a;
}
