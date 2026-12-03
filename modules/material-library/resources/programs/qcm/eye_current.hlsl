// Current source-qualified eye optics and material response. Instance axes use
// the frozen provider request; illumination retains workbench policy scope.
SurfaceEyeAttributes evaluate_material(Surface s) {
    return eye_current_evaluate_material(s);
}

// Three native Cartesian XYZ axes are coefficients in the verified original source vertex N/T/B frame.
// Index native_to_preview changes triangle winding only; it is not a source axis permutation.
// The fourth value retains source length and the fresh pupil scalar; no UV fit is used.
// Standard positions, skinning, normals and placements remain engine-owned.
struct EyeCurrentSourceInput {
    [[vk::location(19)]] float4 source_a : TEXCOORD12;
    [[vk::location(20)]] float4 source_b : TEXCOORD13;
    [[vk::location(21)]] float4 source_c : TEXCOORD14;
    [[vk::location(22)]] float4 source_length_pupil : TEXCOORD15;
};
struct EyeCurrentVertexOutput {
    VertexOutput geometry;
    // 共用 VertexOutput 使用到 location18，眼材质插值量从 location19 开始。
    [[vk::location(19)]] float4 source_a : TEXCOORD18;
    [[vk::location(20)]] float4 source_b : TEXCOORD19;
    [[vk::location(21)]] float4 source_c : TEXCOORD20;
    [[vk::location(22)]] float4 source_length_pupil : TEXCOORD21;
};
EyeCurrentVertexOutput eye_current_vertex(VertexInput input, EyeCurrentSourceInput source) {
    EyeCurrentVertexOutput output;
    output.geometry = engine_vertex_values(input);
    // These are the actual component-baked, unskinned geometry frame values.
    // Do not take a dot against this frame on the CPU: that would cancel the component rotation.
    float3 tangent = input.tangent.xyz;
    float3 normal = input.normal;
    float3 bitangent = cross(normal, tangent) * input.tangent.w;
    float3 a = tangent * source.source_a.x + bitangent * source.source_a.y + normal * source.source_a.z;
    float3 b = tangent * source.source_b.x + bitangent * source.source_b.y + normal * source.source_b.z;
    float3 c = tangent * source.source_c.x + bitangent * source.source_c.y + normal * source.source_c.z;
    float4x4 placement = engine_columns4(input.instance0, input.instance1, input.instance2, input.instance3);
    float4x4 model_to_world = mul(frame.model, placement);
    output.source_a = float4(mul(model_to_world, float4(a, 0.0)).xyz, 0.0);
    output.source_b = float4(mul(model_to_world, float4(b, 0.0)).xyz, 0.0);
    output.source_c = float4(mul(model_to_world, float4(c, 0.0)).xyz, 0.0);
    output.source_length_pupil = source.source_length_pupil;
    return output;
}
Surface eye_current_surface(EyeCurrentVertexOutput input, bool front) {
    Surface surface = engine_surface(input.geometry, front);
    surface.material_values[0] = input.source_a;
    surface.material_values[1] = input.source_b;
    surface.material_values[2] = input.source_c;
    surface.material_values[3] = input.source_length_pupil;
    return surface;
}
/** @brief 只为当前光栅可见性携带真实实例编号；原四组顶点来源与 ray 入口保持原样。 */
struct EyeCurrentIdentifiedVertexOutput {
    EyeCurrentVertexOutput eye;
    [[vk::location(23)]] nointerpolation uint instance_index : TEXCOORD22;
};

EyeCurrentIdentifiedVertexOutput eye_current_identified_vertex(VertexInput input, EyeCurrentSourceInput source,
    uint instance_index : SV_InstanceID) {
    EyeCurrentIdentifiedVertexOutput output;
    output.eye = eye_current_vertex(input,source);
    output.instance_index = instance_index;
    return output;
}

EngineFragmentOutput eye_current_fragment(EyeCurrentIdentifiedVertexOutput input, bool front : SV_IsFrontFace,
    uint primitive_index : SV_PrimitiveID) {
    EngineFragmentOutput output = engine_fragment(eye_current_surface(input.eye,front));
    output.surface_id = engine_fragment_visibility(input.instance_index,primitive_index);
    return output;
}
