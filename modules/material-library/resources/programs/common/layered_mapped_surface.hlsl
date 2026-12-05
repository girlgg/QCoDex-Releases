VertexOutput layered_mapped_vertex(VertexInput input) {
    return placed_prepare_tangent_basis(input, engine_vertex_values(input));
}

/** @brief 以原 UV 的粗导数重建覆盖层切线基，保留无导数时的几何法线。 */
float3 mapped_trim_normal(Surface surface, float3 geometry_normal, float2 uv, float2 xy) {
    const float2 uv_dx = ddx_coarse(uv);
    const float2 uv_dy = ddy_coarse(uv);
    if (all(abs(uv_dx) <= 1.0e-6) || all(abs(uv_dy) <= 1.0e-6)) {
        return geometry_normal;
    }
    const float3 dpx = ddx_coarse(surface.world_position);
    const float3 dpy = ddy_coarse(surface.world_position);
    const float3 x = cross(dpy, geometry_normal);
    const float3 y = cross(geometry_normal, dpx);
    const float3 tangent = x * uv_dx.x + y * uv_dy.x;
    const float3 bitangent = x * uv_dx.y + y * uv_dy.y;
    const float magnitude = max(dot(tangent, tangent), dot(bitangent, bitangent));
    if (magnitude <= 0.0) {
        return geometry_normal;
    }
    const float z = sqrt(saturate(1.0 - dot(xy, xy)));
    return z * geometry_normal + (bitangent * xy.y - tangent * xy.x) * rsqrt(magnitude);
}

MaterialAttributes evaluate_material(Surface surface) {
    const float2 uv = surface.uv;
    const float2 atlas_uv = surface.uv_layers[1];
    const float2 trim_uv = surface.uv_layers[2];
    float4 color = sample_primary_color(uv);
    float4 packed = sample_primary_normal(uv);
    float atlas_normal_weight = 1.0;
    float alternate_tint_weight = 1.0;
    if (params.layers.z != 0 || params.atlas_normal_alpha_weight != 0) {
        const float4 alternative_normal = sample_alternate_normal(uv);
        float weight = sample_alternate_mask(atlas_uv).r;
        if (params.remap_alternate != 0) {
            const float coverage = 1.0 - alternative_normal.a;
            const float4 alpha_curve = params.secondary_alpha_curve;
            const float4 mask_curve = params.mask_curve;
            const float alpha_term = saturate((alpha_curve.x * coverage * coverage + alpha_curve.z) * coverage +
                alpha_curve.y * coverage * coverage + alpha_curve.w);
            const float mask_term = saturate((mask_curve.x * weight * weight + mask_curve.z) * weight +
                mask_curve.y * weight * weight + mask_curve.w);
            weight = saturate(alpha_term + weight - mask_term * alpha_term);
        }
        if (params.atlas_normal_alpha_weight != 0) {
            atlas_normal_weight = lerp(packed.a, alternative_normal.a, weight);
        }
        if (params.tint_uses_alternate_mask != 0) {
            alternate_tint_weight = weight;
        }
        if (params.layers.z != 0) {
            color = lerp(color, sample_alternate_color(uv), weight);
            packed = lerp(packed, alternative_normal, weight);
        }
    }

    const float3 geometry_normal = normalize(surface.raw_world_normal);
    const float2 xy = packed.rg * 2.0 - 1.0;
    const float z = sqrt(saturate(1.0 - dot(xy, xy)));
    float3 normal = z * geometry_normal - xy.x * surface.world_tangent.xyz - xy.y * surface.normal_transforms[0].xyz;
    if (params.interpolated_tangent_basis != 0) {
        // 原始软件顶点以已经解码的 T、B、N 三列完成插值，主法线沿这三列合成。
        normal = xy.x * surface.world_tangent.xyz + xy.y * surface.normal_transforms[0].xyz +
            z * surface.raw_world_normal;
    }
    if (params.layers.y != 0) {
        const float weight = sample_trim_mask(trim_uv).r;
        const float4 trim = sample_trim_normal(trim_uv);
        const uint selector = params.vertex_tint != 0 ? uint(round(saturate(surface.color.a) * 2.0)) : 0;
        const float3 trim_tint = selector == 1 ? params.trim_tint_1 : selector == 2 ? params.trim_tint_2 : params.trim_tint_0;
        float4 trim_color = sample_trim_color(trim_uv);
        trim_color.rgb *= trim_tint;
        color = lerp(color, trim_color, weight);
        packed.ba = lerp(packed.ba, trim.ba, weight);
        normal = lerp(normal, mapped_trim_normal(surface, geometry_normal, trim_uv, trim.rg * 2.0 - 1.0), weight);
    }

    float authored_metalness = params.metalness.x == 0.0 ? packed.b : params.metalness.y;
    const float3 selected_tint = params.vertex_tint != 0 ? surface.color.rgb : params.tint;
    const float3 tint = params.replace_tint != 0 ? selected_tint : 2.0 * color.rgb * selected_tint;
    const float tint_weight = (params.layers.w != 0 ? packed.a : 1.0) * alternate_tint_weight * (1.0 - authored_metalness);
    color.rgb = lerp(color.rgb, tint, tint_weight);
    const float3 auxiliary_controls = params.auxiliary_color_controls;
    if (auxiliary_controls.x != 0.0) {
        const float4 auxiliary = sample_auxiliary_color(surface.uv_layers[3]);
        const float coverage = auxiliary.a * auxiliary_controls.y;
        color.rgb = lerp(color.rgb, auxiliary.rgb, coverage);
        color.a += coverage * auxiliary_controls.z;
    }
    if (params.layers.x != 0) {
        const float4 atlas = sample_atlas_color(atlas_uv);
        const float atlas_trim_weight = params.atlas_trim_alpha_weight != 0 ? packed.a : 1.0;
        color.rgb = lerp(color.rgb, 2.0 * color.rgb * atlas.rgb * params.atlas_color_weight.rgb,
            params.atlas_color_weight.a * atlas_normal_weight * atlas_trim_weight);
        color.a *= atlas.a;
        color.a *= params.atlas_smoothness_scale;
    }

    // 原 b9acab45 在天气坡度取样前修正朝向，天气法线混合后直接归一化。
    normal -= 2.0 * min(0.0, dot(normal, surface.view_dir)) * surface.view_dir;
    if (params.weather_enabled != 0u) {
        const float3 source = engine_source_position(surface.world_position);
        const float height = params.weather_instance_relative_height != 0u ? source.y - surface.source_instance_y : source.y;
        const float3 source_normal = mul(transpose(frame.model_direction), normal);
        const float2 mask_uv = surface.uv_layers[3];
        const float2 projected_uv = params.weather_use_mask_uv_projection != 0u ? mask_uv : source.xz;
        // 原排列只在高度阈值非零且附加高度衰减关闭时叠加近地覆盖。
        const float nearby = weathering_near_height(height, params.weather_height.x);
        const float noise = sample_weather_noise(projected_uv * params.weather_uv_scales.y).r;
        const float coverage = weathering_coverage(height, source_normal.y, noise,
            sample_weather_mask(mask_uv).r, params.weather_polynomial, params.weather_height,
            params.weather_coverage_range, params.weather_mask_bias + nearby);
        const float amount = coverage * params.weather_tint.a;
        const float4 weather = sample_weather_surface(projected_uv * params.weather_uv_scales.x);
        color.rgb = lerp(color.rgb, weathering_color(weather.r, params.weather_tint.rgb), amount);
        color.a = lerp(color.a, weather.g, amount);
        authored_metalness *= 1.0 - amount;
        const float3 geometric = normalize(mul(transpose(frame.model_direction), surface.raw_world_normal));
        const float3 weather_normal = weathering_normal(geometric, weather.ba, coverage * 0.5 * params.weather_normal_strength);
        normal = lerp(normal, mul(frame.model_direction, weather_normal), weathering_ramp(amount, params.weather_normal_range));
    }

    MaterialSurfaceResponse result = (MaterialSurfaceResponse)0;
    const float3 base_color = saturate(color.rgb);
    const float metalness = saturate(authored_metalness);
    result.diffuse = base_color * (1.0 - metalness);
    result.receiver_dielectric_f0 = 0.04;
    result.f0 = lerp(result.receiver_dielectric_f0.xxx, base_color, metalness);
    result.receiver_source = float4(base_color, 1.0 + metalness);
    result.normal = normalize(normal);
    result.roughness = 1.0 - saturate(color.a);
    result.occlusion = params.metalness.x == 1.0 ? saturate(packed.b) : 1.0;
    result.opacity = 1.0;
    return result;
}
