// The same native vertex entry consumes the original packed quaternion channel.
// Positions are unchanged: the static BLAS and every placement retain source geometry.

fivef32_pre7755_vertex_output fivef32_ray_vertex(uint vertex, uint placement) {
    uint at = vertex * 184, instance = placement * 192;
    fivef32_pre7755_vertex_input input = (fivef32_pre7755_vertex_input)0;
    input.position = asfloat(path_vertices.Load3(at));
    input.texcoords = asfloat(path_vertices.Load4(at + 40));
    input.color = asfloat(path_vertices.Load4(at + 56));
    input.secondary_frame = asfloat(path_vertices.Load4(at + 136));
    input.instance0 = asfloat(path_placements.Load4(instance));
    input.instance1 = asfloat(path_placements.Load4(instance + 16));
    input.instance2 = asfloat(path_placements.Load4(instance + 32));
    input.instance3 = asfloat(path_placements.Load4(instance + 48));
    input.raw_q = asfloat(path_material_vertices.Load4(vertex * 16));
    return fivef32_pre7755_vertex(input);
}
Surface material_path_hit_surface(uint3 indices, float3 weights, uint placement, bool front) {
    fivef32_pre7755_vertex_output a = fivef32_ray_vertex(indices.x, placement);
    fivef32_pre7755_vertex_output b = fivef32_ray_vertex(indices.y, placement);
    fivef32_pre7755_vertex_output c = fivef32_ray_vertex(indices.z, placement);
    fivef32_pre7755_vertex_output hit = a;
    hit.world_position = a.world_position * weights.x + b.world_position * weights.y + c.world_position * weights.z;
    hit.world_normal = a.world_normal * weights.x + b.world_normal * weights.y + c.world_normal * weights.z;
    hit.world_tangent = a.world_tangent * weights.x + b.world_tangent * weights.y + c.world_tangent * weights.z;
    hit.texcoords = a.texcoords * weights.x + b.texcoords * weights.y + c.texcoords * weights.z;
    hit.color = a.color * weights.x + b.color * weights.y + c.color * weights.z;
    hit.secondary_frame = a.secondary_frame * weights.x + b.secondary_frame * weights.y + c.secondary_frame * weights.z;
    return fivef32_pre7755_surface(hit, front);
}
MaterialSurfaceResponse material_path_response(Surface s, MaterialAttributes attributes) {
    qcm_5f32_layer_state c = fivef32_pre7755_local(s);
    qcm_5f32_pre7755_post_record p = qcm_5f32_pre7755_post(c, params.constant_registers[8], params.reference_lut, params.reference_normal_cone);
    MaterialSurfaceResponse result = (MaterialSurfaceResponse)0;
    result.normal = fivef32_pre7755_normal(s, c);
    result.diffuse = p.cd;
    result.f0 = p.f0;
    result.roughness = p.roughness;
    result.occlusion = c.ao;
    result.emission = c.emission * c.opacity;
    // Keep the raster program's explicit invalid-input endpoint; never turn it into a valid surface.
    if (!c.valid) {
        result.model = 1;
        result.emission = float3(1, 0, 1);
    }
    return result;
}
float3 material_path_direct(Surface s, MaterialAttributes attributes, MaterialSurfaceResponse response,
    float3 n, float3 v, float3 l, float3 incoming) {
    qcm_5f32_layer_state c = fivef32_pre7755_local(s);
    qcm_5f32_pre7755_post_record p = qcm_5f32_pre7755_post(c, params.constant_registers[8], params.reference_lut, params.reference_normal_cone);
    float3 halfway = l + v;
    float3 h = dot(halfway, halfway) > 0.0 ? normalize(halfway) : n;
    // Native directional transport and split projection, including back transmission.
    // Pass actual incident radiance before native finite caps; do not scale a pre-clamped unit response.
    // Finite area lights are integrated by the path sampler instead of raster's radius approximation.
    return qcm_5f32_pre7755_projection(p.cd, qcm_5f32_pre7755_direct(p, c, dot(n,v), dot(n,l), dot(n,h), dot(v,h), incoming));
}
float3 material_path_brdf(Surface s, MaterialAttributes attributes, MaterialSurfaceResponse response,
    float3 n, float3 v, float3 l) {
    return material_path_direct(s, attributes, response, n, v, l, 1.0);
}
float material_path_back_probability(MaterialAttributes attributes) {
    return any(attributes.scatter_transmittance > 0.0) ? 0.5 : 0.0;
}
float3 material_path_debug(Surface s, MaterialAttributes attributes, float mode) {
    if (mode == 1.0) return attributes.albedo;
    if (mode == 2.0) return normalize(attributes.normal) * 0.5 + 0.5;
    if (mode == 3.0) return surface_lit_roughness(attributes);
    if (mode == 4.0) return surface_lit_f0(attributes);
    if (mode == 5.0) return attributes.occlusion;
    return attributes.emissive;
}
