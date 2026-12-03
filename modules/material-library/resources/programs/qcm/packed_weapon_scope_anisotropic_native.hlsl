/** @brief PS538 自身普通作者表面、R52 双方向和 R12-R 权重；不借厚度 Fresnel 或 Beer 背向。 */
PackedLitAttributes evaluate_material(Surface s){
    PackedLitAttributes a=(PackedLitAttributes)0;
    a.surface=iw24_evaluate_ga_optical_inputs(s);
    float3x3 basis=mat_tangent_frame(s);
    float3 tangent=float3(basis[0][0],basis[1][0],basis[2][0]);
    float3 bitangent=float3(basis[0][1],basis[1][1],basis[2][1]);
    iw24_dual_anisotropic_inputs(a,sample_native_anisotropy_map(s.uv),params.native_anisotropy_words,
        params.native_anisotropy_colour_words,tangent,bitangent);
    return a;
}
