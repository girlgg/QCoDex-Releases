/** @brief 各自资格的 b26 / b668 原始单表面、R52 两方向及 C37/C38；不创建原生帧替换输入。 */
PackedLitAttributes evaluate_material(Surface s){
    PackedLitAttributes a=(PackedLitAttributes)0;
    a.surface=iw24_evaluate_ga_optical_source_inputs(s);
    // The admitted own base has no R12 opacity mask or extra material layers.
    // Original COLOR.x is raw vertex byte3, retained by the source helper in
    // canonical s.color.a. It reaches primary RGB through 6278, apart from 6286.
    a.surface.output_opacity=1.0;
    float3x3 frame=mat_tangent_frame(s);
    float3 tangent=float3(frame[0][0],frame[1][0],frame[2][0]);
    float3 bitangent=float3(frame[0][1],frame[1][1],frame[2][1]);
    iw24_dual_anisotropic_inputs(a,sample_native_anisotropy_map(s.uv),
        params.native_anisotropy_words,params.native_anisotropy_colour_words,tangent,bitangent);
    return a;
}
