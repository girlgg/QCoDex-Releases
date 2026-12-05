/** @brief 对原始蒙皮基底的三列分别应用预览放置变换。 */
VertexOutput hair_card_vertex(VertexInput input) {
    VertexOutput output = engine_vertex_values(input);
    if (params.primary_strand_light != 0u) {
        output = placed_prepare_explicit_tangent_basis(input, output);
    }
    return output;
}

/** @brief 原 aa146d0c 第一发丝高光叶。 */
float hair_primary_lobe(float3 strand, float3 light_direction, float3 view_direction) {
    const float light_longitude = dot(strand, light_direction);
    const float view_longitude = dot(strand, view_direction);
    const float cosine_product = sqrt(saturate(1.0 - light_longitude * light_longitude)) *
        sqrt(saturate(1.0 - view_longitude * view_longitude));
    const float longitudinal_cosine = cosine_product - light_longitude * view_longitude;
    // 原材料把饱和标量打包成低八位，主叶读取的高八位恒为零。
    const float width = 0.13089971244335175;
    const float inverse_variance = rcp(width * width);
    const float exponent = 1.4426950216293335 * inverse_variance;
    const float normalization = width * inverse_variance / (exp2(exponent) - exp2(-exponent));
    return normalization * rsqrt(saturate(cosine_product * 6.2831854820251465 + 1e-5)) *
        exp2(exponent * longitudinal_cosine);
}

/** @brief 原 aa146d0c 第二发丝高光叶使用相反的固定法线偏移。 */
float hair_secondary_lobe(float3 strand, float3 light_direction, float3 view_direction) {
    const float light_longitude = dot(strand, light_direction);
    const float view_longitude = dot(strand, view_direction);
    const float cosine_product = sqrt(saturate(1.0 - light_longitude * light_longitude)) *
        sqrt(saturate(1.0 - view_longitude * view_longitude));
    const float longitudinal_cosine = cosine_product - light_longitude * view_longitude;
    return 0.022470621392130852 * rsqrt(saturate(cosine_product * 6.2831854820251465 + 1e-5)) *
        exp2(6.569482803344727 * longitudinal_cosine);
}

/** @brief 将发丝反射方向限制在原始方向光圆盘内。 */
float3 hair_disk_incident(float3 light_direction, float3 strand, float3 view_direction, float2 angular_radius) {
    const float3 reflection_normal = view_direction - strand * dot(view_direction, strand);
    const float normal_squared = dot(reflection_normal, reflection_normal);
    if (normal_squared == 0.0 || angular_radius.y <= 0.0) {
        return light_direction;
    }
    const float3 reflected = reflect(-view_direction, reflection_normal * rsqrt(normal_squared));
    const float alignment = dot(reflected, light_direction);
    if (alignment >= angular_radius.x) {
        return reflected;
    }
    const float3 transverse = reflected - alignment * light_direction;
    const float transverse_squared = dot(transverse, transverse);
    if (transverse_squared == 0.0) {
        return light_direction;
    }
    return normalize(light_direction * angular_radius.x + transverse * (angular_radius.y * rsqrt(transverse_squared)));
}

/** @brief 以 t33.R 的作者角度和 t32.RG 偏移求直接光的发丝高光。 */
float3 hair_card_direct_light(Surface surface, float strand_angle, float3 color) {
    const float3 tangent = surface.normal_transforms[0].xyz;
    const float3 bitangent = surface.normal_transforms[1].xyz;
    // 材质球和平面的占位切线列相同，保留局部颜色与覆盖预览。
    if (all(cross(tangent, bitangent) == 0.0)) {
        return 0.0;
    }
    const float3 normal = normalize(surface.normal_transforms[2].xyz);
    const float2 lookup = sample_strand_direction(surface.uv).rg - 0.5;
    const float shift = dot(lookup, params.strand_shift.xz) + params.strand_shift.y;
    const float angle = strand_angle * 12.566370964050293;
    const float3 direction = sin(angle) * tangent + cos(angle) * bitangent + shift * normal;
    const float direction_squared = dot(direction, direction);
    if (direction_squared == 0.0) {
        return 0.0;
    }
    const float3 strand = direction * rsqrt(direction_squared);
    const float3 shifted_strand = normalize(strand - 0.07 * normal);
    const bool neutral_secondary = params.neutral_secondary_strand_light != 0u;
    // 原中性 ForwardShadingIBLConstants 的 cb4[1].x 为零，保留选中染色的完整权重。
    const float3 secondary_color = neutral_secondary ? 10.0 * pow(max(abs(color), 1e-6), 0.49799996614456177) : 0.0;
    float3 radiance = 0.0;
    for (uint index = 0; index < frame.light_count.x; ++index) {
        const LightGpu light = lights[index];
        if (light.source.w != 0.0) {
            continue;
        }
        const float3 center = normalize(light.source.xyz);
        const float center_cosine = saturate(dot(normal, center));
        if (center_cosine == 0.0) {
            continue;
        }
        const bool has_disk = light.axis_u.w == 1.0;
        const float3 incident =
            has_disk ? hair_disk_incident(center, strand, surface.view_dir, light.axis_u.xy) : center;
        const float incident_cosine = has_disk ? saturate(dot(normal, incident)) : center_cosine;
        const float specular_scale = has_disk ? light.axis_u.z : 1.0;
        const float3 half_sum = incident + surface.view_dir;
        const float half_squared = dot(half_sum, half_sum);
        if (half_squared == 0.0) {
            continue;
        }
        const float incident_half = saturate(dot(incident, half_sum * rsqrt(half_squared)));
        const float grazing = 1.0 - incident_half;
        const float grazing_squared = grazing * grazing;
        const float fresnel = min(0.2, 0.0465 + 0.9535 * grazing_squared * grazing_squared * grazing);
        float3 lobes = hair_primary_lobe(shifted_strand, incident, surface.view_dir);
        if (neutral_secondary) {
            lobes += secondary_color * hair_secondary_lobe(normalize(strand + 0.07 * normal),
                incident,
                surface.view_dir);
        }
        radiance += light.radiance.rgb * (0.4 * center_cosine * incident_cosine * fresnel * specular_scale) * lobes;
    }
    return radiance;
}

/** @brief 毛发卡片的原始局部染色、覆盖和已准备的参考高光。 */
UnlitAttributes evaluate_material(Surface surface) {
    float4 card = sample_hair_card(surface.uv);
    UnlitAttributes result;
    float3 color = lerp(params.first_color, params.second_color, card.g);
    if (card.b >= params.third_color_cutoff) {
        color = params.third_color;
    }
    result.color = saturate(color);
    if (params.primary_strand_light != 0u) {
        result.color += hair_card_direct_light(surface, card.r, result.color);
    }
    result.opacity = saturate(card.a * params.coverage_multiplier) * params.sky_fade;
    return result;
}
