// The standard geometry helper restores the exact ordinary source vertex and placement.
// This programme independently restores its four interleaved float4 inputs (64 B/vertex).
VertexInput path_vertex(uint vertex, uint placement);
VertexOutput path_interpolate(VertexOutput a, VertexOutput b, VertexOutput c, float3 weights);
EyeCurrentSourceInput eye_current_path_input(uint vertex) {
    EyeCurrentSourceInput input;
    input.source_a = asfloat(path_material_vertices.Load4(vertex * 64u));
    input.source_b = asfloat(path_material_vertices.Load4(vertex * 64u + 16u));
    input.source_c = asfloat(path_material_vertices.Load4(vertex * 64u + 32u));
    input.source_length_pupil = asfloat(path_material_vertices.Load4(vertex * 64u + 48u));
    return input;
}
Surface material_path_hit_surface(uint3 indices, float3 weights, uint placement, bool front) {
    EyeCurrentVertexOutput a = eye_current_vertex(path_vertex(indices.x, placement), eye_current_path_input(indices.x));
    EyeCurrentVertexOutput b = eye_current_vertex(path_vertex(indices.y, placement), eye_current_path_input(indices.y));
    EyeCurrentVertexOutput c = eye_current_vertex(path_vertex(indices.z, placement), eye_current_path_input(indices.z));
    EyeCurrentVertexOutput hit;
    hit.geometry = path_interpolate(a.geometry, b.geometry, c.geometry, weights);
    hit.source_a = a.source_a * weights.x + b.source_a * weights.y + c.source_a * weights.z;
    hit.source_b = a.source_b * weights.x + b.source_b * weights.y + c.source_b * weights.z;
    hit.source_c = a.source_c * weights.x + b.source_c * weights.y + c.source_c * weights.z;
    hit.source_length_pupil = a.source_length_pupil * weights.x + b.source_length_pupil * weights.y + c.source_length_pupil * weights.z;
    Surface surface = eye_current_surface(hit, front);
    surface.triangle_available = true;
    surface.triangle_world_a = a.geometry.world_position;
    surface.triangle_world_b = b.geometry.world_position;
    surface.triangle_world_c = c.geometry.world_position;
    return surface;
}
MaterialSurfaceResponse material_path_response(Surface s, MaterialAttributes a) {
    return eye_current_path_response(s, a);
}
float3 material_path_brdf(Surface s, MaterialAttributes a, MaterialSurfaceResponse response,
    float3 n, float3 v, float3 l) {
    return eye_current_response(s, a, l);
}
float3 material_path_direct(Surface s, MaterialAttributes a, MaterialSurfaceResponse response,
    float3 n, float3 v, float3 l, float3 incoming) {
    return eye_current_response(s, a, l) * incoming;
}
float3 material_path_debug(Surface s, MaterialAttributes a, float mode) {
    return engine_debug(s, a, mode);
}
float material_path_back_probability(MaterialAttributes a) {
    return eye_current_path_back_probability(a);
}
