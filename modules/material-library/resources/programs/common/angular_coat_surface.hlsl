MaterialAttributes evaluate_material(Surface surface) {
    const float2 uv = surface.uv;
    const float start = 1.0 - params.gradient.y;
    const float range = 1.0 - params.gradient.x - start;
    float blend = params.gradient.z;
    if (abs(range) > 0.0000152587890625) {
        blend = lerp(blend, params.gradient.w, saturate((uv.y - start) / range));
    }
    const float3 normal = normalize(surface.raw_world_normal);
    const float grazing = 1.0 - saturate(dot(normal, normalize(surface.view_dir)));
    const float3 color = saturate(lerp(lerp(params.first_color, params.second_color, blend),
        params.grazing_color, grazing * grazing));
    const float smudge = sample_smudge(uv * params.smudge_mapping.x).r;
    const float smoothness = saturate(0.95 * (1.0 - smudge * params.smudge_mapping.y));

    MaterialSurfaceResponse response = (MaterialSurfaceResponse)0;
    response.diffuse = color;
    response.f0 = float3(0.04, 0.04, 0.04);
    response.normal = normal;
    response.roughness = 1.0 - smoothness;
    response.occlusion = 1.0;
    response.opacity = 1.0;
    return response;
}
