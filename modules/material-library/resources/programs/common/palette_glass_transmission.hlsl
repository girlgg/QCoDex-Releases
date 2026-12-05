VertexOutput palette_glass_vertex(VertexInput input) {
    VertexOutput output = engine_vertex_values(input);
    if (params.weather_enabled != 0) {
        return placed_prepare_tangent_basis(input, output);
    }
    output.uv_normal1.xyz = cross(output.world_normal, output.world_tangent.xyz) * output.world_tangent.w;
    return output;
}

// 组合原始逐面颜色、涂膜读数、表面法线及 Target1 的局部反射系数。
NativeScopeColourAttributes evaluate_material(Surface surface) {
    float3 tangent = surface.world_tangent.xyz;
    float3 bitangent = surface.normal_transforms[0].xyz;
    float3 geometric_normal = normalize(surface.raw_world_normal);
    float3 view = normalize(surface.view_dir);
    float2 second_uv = surface.uv_layers[1];
    float4 local_normal = sample_glass_normal(second_uv * params.masks.x);
    float3 detail = sample_detail_mask(surface.uv * params.masks.y).rgb;
    float local_weight = params.local_normal_all_uvs != 0 || second_uv.y <= 0.0 ? 1.0 : 0.0;
    float reflectance = lerp(detail.g * 0.125, local_normal.b, local_weight);

    float2 normal_xy = local_normal.rg * 2.0 - 1.0;
    float normal_z = sqrt(saturate(1.0 - dot(normal_xy, normal_xy)));
    float3 perturbed = normal_xy.x * tangent + normal_xy.y * bitangent + normal_z * surface.raw_world_normal;
    float3 detailed_normal = lerp(geometric_normal, perturbed, local_weight);

    float dirt = 0.0;
    float3 final_normal = normalize(detailed_normal);
    float film_view_x = view.x;
    if (params.deposit_response != 0) {
        float deposit = sample_deposit_mask(surface.uv).r;
        float3 source_x = normalize(engine_column4(frame.model, 0).xyz);
        float3 source_y = normalize(engine_column4(frame.model, 1).xyz);
        film_view_x = dot(view, source_x);
        float deposit_control = saturate(lerp(deposit, deposit * detail.b * detail.b * detail.b, params.masks.z));
        float transition = (1.0 - params.masks.w) * 1.5;
        float lower = saturate(transition - 0.5);
        float upper = saturate(transition + asfloat(0x3f08f5c2u));
        float deposit_weight = upper > lower ? saturate((deposit_control - lower) / (upper - lower)) :
            (deposit_control > lower ? 1.0 : 0.0);
        deposit_weight *= deposit_weight * (3.0 - 2.0 * deposit_weight);
        float vertical = dot(geometric_normal, source_y) + asfloat(0xbf4ccccdu);
        float ground_curve = saturate(asfloat(0x3f19999au) * vertical * vertical * vertical + asfloat(0x3f7c9630u));
        float ground_weight = params.masks.z != 0.0 ?
            saturate((ground_curve - 1.0 + params.masks.z) / params.masks.z) :
            (ground_curve > 1.0 ? 1.0 : 0.0);
        ground_weight *= detail.b * saturate((params.masks.z + asfloat(0x3f19999au)) * asfloat(0x3f36db6du));
        dirt = max(deposit_weight, ground_weight);
        float2 slope = float2(-ddx_coarse(dirt), ddy_coarse(dirt)) * (1.5 * dirt);
        final_normal = normalize(tangent * (dot(detailed_normal, tangent) + slope.x) +
            bitangent * (dot(detailed_normal, bitangent) + slope.y) +
            surface.raw_world_normal * dot(detailed_normal, surface.raw_world_normal));
    }
    if (params.weather_enabled != 0) {
        const float3 source = engine_source_position(surface.world_position);
        const float3 source_normal = mul(transpose(frame.model_direction), geometric_normal);
        const float normal_y = mul(transpose(frame.model_direction), detailed_normal).y;
        const float noise = sample_weather_noise(source.xz * params.weather_uv_scales.y).r;
        const float uv_mask = sample_weather_mask(surface.uv_layers[2]).r;
        const float coverage = weathering_coverage(source.y, normal_y, noise, uv_mask, params.weather_polynomial,
            params.weather_height, params.weather_coverage_range, params.weather_mask_bias);
        const float2 normal_ba = sample_weather_surface(source.xz * params.weather_uv_scales.x).ba;
        const float3 direction = weathering_normal(source_normal, normal_ba,
            0.5 * coverage * params.weather_normal_strength);
        const float mix_weight = weathering_ramp(coverage * params.weather_tint.a, params.weather_normal_range);
        final_normal = normalize(lerp(detailed_normal, mul(frame.model_direction, direction), mix_weight));
        film_view_x = mul(transpose(frame.model_direction), view).x;
    }

    float view_dot = dot(geometric_normal, view);
    float3 source_tint = params.constant_tint.w != 0.0 ? params.constant_tint.rgb : surface.color.rgb;
    float3 tint = lerp(source_tint, params.edge_tint, 1.0 - saturate(view_dot));
    float2 film_uv = surface.uv * (3.0 * params.overlay_uv.zw) + params.overlay_uv.xy;
    float film_sample = sample_film_map(film_uv).r;
    float phase = frac((3.0 - 2.0 * view_dot) *
        (params.film_phase + (1.0 + 0.5 * abs(film_view_x)) * params.film.w * film_sample) + params.film.z);
    float3 hue = cos((phase + float3(asfloat(0x3f2aaaabu), asfloat(0x3eaaaaabu), 0.0)) * asfloat(0x40c90fdbu));
    float angular = 1.0 - saturate(dot(view, surface.raw_world_normal));
    float strength = params.film.x < 0.0 ? 1.0 - pow(angular, params.film.x + 5.0) : pow(angular, params.film.x);
    float3 film_tint = 1.0 + strength * (hue * (0.5 * params.film.y) - 0.5);
    float3 overlay = lerp(2.0 * tint * film_tint, 1.0 - 2.0 * (1.0 - tint) * (1.0 - film_tint),
        step(0.5, tint));
    tint = lerp(tint, overlay, surface.front_facing ? saturate(view_dot) : 0.0);
    tint = lerp(tint, params.vertex_alpha_tint.rgb, surface.color.a * params.vertex_alpha_tint.a);

    const float reference_f0 = 0.16 * 0.5 * 0.5;
    float f0 = max(reference_f0, saturate(max(dirt, reflectance)));
    float grazing = 1.0 - abs(dot(view, final_normal));
    float grazing_squared = grazing * grazing;
    float transmission = 1.0 - (f0 + (1.0 - f0) * grazing_squared * grazing_squared * grazing);
    NativeScopeColourAttributes result;
    result.coefficient = saturate(transmission * saturate(tint));
    return result;
}
