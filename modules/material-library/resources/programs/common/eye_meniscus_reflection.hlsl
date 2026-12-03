VertexOutput eye_meniscus_vertex(VertexInput input) {
    VertexOutput output = engine_vertex_values(input);
    float4x4 placement = engine_columns4(input.instance0, input.instance1, input.instance2, input.instance3);
    float4x4 world = mul(frame.model, placement);
    output.uv_normal1.xyz = normalize(mul(world, float4(-input.uv_normal1.xyz, 0.0)).xyz);
    output.uv_normal2.xyz = normalize(mul(world, float4(input.uv_normal2.xyz, 0.0)).xyz);
    return output;
}

UnlitAttributes evaluate_material(Surface surface) {
    float4 wetness = sample_wetness(surface.uv);
    float2 xy = wetness.rg * 2.0 - 1.0;
    float z = sqrt(saturate(1.0 - dot(xy, xy)));
    float3 normal = normalize(xy.x * surface.normal_transforms[0].xyz +
        xy.y * surface.normal_transforms[1].xyz + z * surface.raw_world_normal);
    float3 dx = ddx_fine(normal);
    float3 dy = ddy_fine(normal);
    float variance = min((dot(dx, dx) + dot(dy, dy)) * asfloat(0x3e22f983u), 1.0);
    float roughness = 1.0 - saturate(params.smoothness);
    float roughness_squared = roughness * roughness;
    float reflectance = saturate(params.reflectance * wetness.b);
    MaterialSurfaceResponse response = (MaterialSurfaceResponse)0;
    response.normal = normal;
    response.roughness = sqrt(sqrt(saturate(roughness_squared * roughness_squared + variance)));
    response.f0 = 0.16 * reflectance * reflectance;
    response.occlusion = 1.0;
    UnlitAttributes result;
    result.color = material_surface_lighting(surface.world_position, surface.view_dir, response) *
        saturate(params.strength * wetness.b);
    result.opacity = 0.0;
    return result;
}
