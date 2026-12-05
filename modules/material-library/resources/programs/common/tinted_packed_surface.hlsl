VertexOutput tinted_packed_vertex(VertexInput input) {
    VertexOutput output = placed_prepare_tangent_basis(input, engine_vertex_values(input));
    output.uv *= params.uv_scale;
    return output;
}

MaterialAttributes evaluate_material(Surface surface) {
    const float4 color = sample_color_smoothness(surface.uv);
    const float3 packed = sample_normal_occlusion(surface.uv).rgb;
    const float2 xy = packed.rg * 2.0 - 1.0;
    const float z = sqrt(saturate(1.0 - dot(xy, xy)));
    const float3 direction = surface.world_tangent.xyz * xy.x + surface.normal_transforms[0].xyz * xy.y +
        surface.raw_world_normal * z;

    MaterialSurfaceResponse result = (MaterialSurfaceResponse)0;
    result.roughness = 1.0 - saturate(color.a);
    if (params.overlay_response != 0) {
        result.diffuse = saturate(select(color.rgb < 0.5, 2.0 * color.rgb * params.tint,
            1.0 - 2.0 * (1.0 - color.rgb) * (1.0 - params.tint)));
        const float facing = dot(direction, surface.view_dir);
        result.normal = normalize(direction - surface.view_dir * (2.0 * min(facing, 0.0)));
        const float occlusion = saturate(packed.b);
        const float power = exp2(-1.0 - 16.0 * result.roughness * result.roughness);
        result.occlusion = saturate(occlusion - 1.0 + pow(saturate(dot(result.normal, surface.view_dir)) + occlusion, power));
    } else {
        result.diffuse = saturate(color.rgb * (2.0 * params.tint));
        result.normal = normalize(direction) * (surface.front_facing ? 1.0 : -1.0);
        result.occlusion = saturate(packed.b);
    }
    result.receiver_dielectric_f0 = 0.04;
    result.f0 = result.receiver_dielectric_f0.xxx;
    result.receiver_source = float4(result.diffuse, 1.0);
    result.opacity = 1.0;
    return result;
}
