/** @brief 采样按源行序上传的 LTC 层，保留半像素中心和钳位边缘。 */
float4 map_area_sample(uint base, uint side, float2 uv) {
    const float2 pixel = clamp(uv * float(side) - 0.5, 0.0, float(side - 1));
    const uint2 low = uint2(pixel);
    const uint2 high = min(low + 1u, side - 1u);
    const float2 weight = pixel - float2(low);
    const float4 top = lerp(map_area_lookup[base + low.y * side + low.x],
        map_area_lookup[base + low.y * side + high.x], weight.x);
    const float4 bottom = lerp(map_area_lookup[base + high.y * side + low.x],
        map_area_lookup[base + high.y * side + high.x], weight.x);
    return lerp(top, bottom, weight.y);
}

float3 map_area_transform(float3 direction, float3 tangent, float3 bitangent, float3 normal, float4 m) {
    const float3 local = float3(dot(direction, tangent), dot(direction, bitangent), dot(direction, normal));
    return float3(local.x * m.x + local.z * m.z, local.y, local.x * m.y + local.z * m.w);
}

/** @brief 把变换后的椭圆表示为三维圆锥，取负特征值和对应轴来查询原始球冠积分。 */
float map_area_ellipse(float3 center, float3 u, float3 v) {
    const float3 cross_axes = cross(u, v);
    if (dot(cross_axes, center) < 1.0e-5) {
        return 0.0;
    }
    const float3 plane = normalize(cross_axes);
    const float distance = dot(center, plane);
    const float uu = dot(u, u), vv = dot(v, v), uv = dot(u, v);
    const float inverse_gram = 1.0 / dot(cross_axes, cross_axes);
    const float3 dual_u = (vv * u - uv * v) * inverse_gram;
    const float3 dual_v = (uu * v - uv * u) * inverse_gram;
    const float3 a = distance * dual_u - dot(dual_u, center) * plane;
    const float3 b = distance * dual_v - dot(dual_v, center) * plane;
    const float3 row0 = a.x * a + b.x * b - plane.x * plane;
    const float3 row1 = a.y * a + b.y * b - plane.y * plane;
    const float3 row2 = a.z * a + b.z * b - plane.z * plane;
    const float mean = (row0.x + row1.y + row2.z) / 3.0;
    const float3 centered0 = row0 - float3(mean, 0, 0);
    const float3 centered1 = row1 - float3(0, mean, 0);
    const float3 centered2 = row2 - float3(0, 0, mean);
    const float spread = sqrt((dot(centered0, centered0) + dot(centered1, centered1) + dot(centered2, centered2)) / 6.0);
    const float inverse_spread = 1.0 / spread;
    const float determinant = dot(centered0 * inverse_spread,
        cross(centered1 * inverse_spread, centered2 * inverse_spread));
    const float phase = acos(clamp(0.5 * determinant, -1.0, 1.0)) / 3.0;
    const float upper = mean + (2.0 * spread) * cos(phase);
    const float negative = mean + (2.0 * spread) * cos(phase + 2.0943951023931955);
    const float lower = 3.0 * mean - upper - negative;
    if (negative >= 0.0 || lower <= 0.0) {
        return 0.0;
    }
    const float3 eigen0 = row0 - float3(negative, 0, 0);
    const float3 eigen1 = row1 - float3(0, negative, 0);
    const float3 eigen2 = row2 - float3(0, 0, negative);
    const float3 axis01 = cross(eigen0, eigen1);
    const float3 axis02 = cross(eigen0, eigen2);
    const float3 axis12 = cross(eigen1, eigen2);
    const float3 axis0 = dot(axis01, axis01) > dot(axis02, axis02) ? axis01 : axis02;
    const float3 axis1 = dot(axis0, axis0) > dot(axis12, axis12) ? axis0 : axis12;
    const float3 direction = normalize(dot(axis1, plane) < 0.0 ? -axis1 : axis1);
    const float cap = saturate(-negative / sqrt((upper - negative) * (lower - negative)));
    const float2 lookup = float2(0.5 + direction.z * (127.0 / 256.0), (0.5 + 127.0 * cap) / 128.0);
    return cap * map_area_sample(2u * 64u * 64u, 128u, lookup).w;
}

/** @brief 对单位端点之间的原始矩形积分边求有向向量。 */
float3 map_area_rectangle_edge(float3 a, float3 b) {
    const float cosine = dot(a, b);
    const float x = abs(cosine);
    const float rational = ((0.014520600438117981 * x + 0.49651551246643066) * x + 0.8543984889984131) /
        ((x + 4.161672592163086) * x + 3.4175939559936523);
    const float edge = cosine > 0.0 ? rational : 0.5 * rsqrt(max(1.0 - cosine * cosine, 1.0e-7)) - rational;
    return cross(a, b) * edge;
}

/** @brief 依原始顶点顺序积分仅向正面发光的 LTC 矩形。 */
float map_area_rectangle(float3 center, float3 u, float3 v) {
    const float3 a = center - u - v;
    const float3 b = center + u - v;
    const float3 c = center + u + v;
    const float3 d = center - u + v;
    if (dot(a, cross(d - a, b - a)) < 0.0) {
        return 0.0;
    }
    const float3 na = normalize(a);
    const float3 nb = normalize(b);
    const float3 nc = normalize(c);
    const float3 nd = normalize(d);
    const float3 edge = map_area_rectangle_edge(na, nb) + map_area_rectangle_edge(nb, nc) +
        map_area_rectangle_edge(nc, nd) + map_area_rectangle_edge(nd, na);
    const float magnitude = length(edge);
    return max(0.0, (magnitude * magnitude + edge.z) / (1.0 + magnitude));
}

float map_area_lobe(bool rectangle, float3 center, float3 u, float3 v,
    float3 tangent, float3 bitangent, float3 normal, float4 matrix) {
    const float3 local_center = map_area_transform(center, tangent, bitangent, normal, matrix);
    const float3 local_u = map_area_transform(u, tangent, bitangent, normal, matrix);
    const float3 local_v = map_area_transform(v, tangent, bitangent, normal, matrix);
    return rectangle ? map_area_rectangle(local_center, local_u, local_v) : map_area_ellipse(local_center, local_u, local_v);
}

/** @brief 用原始面形、光度、远近衰减及 LTC 漫反射和镜面两层计算直接响应。 */
float3 map_area_direct_lighting(float3 position, float3 normal, float3 view, MaterialSurfaceResponse surface,
    out float3 diffuse_coefficient) {
    diffuse_coefficient = 0.0;
    if (frame.map_environment.y == 0.0) {
        return 0.0;
    }
    uint count, stride;
    map_area_lights.GetDimensions(count, stride);
    if (count == 0u || map_area_lights[0].position_inverse_radius_squared.w == 0.0) {
        return 0.0;
    }
    const float nv = saturate(dot(normal, view));
    float3 tangent = view - normal * dot(normal, view);
    if (dot(tangent, tangent) < 1.0e-8) {
        tangent = cross(abs(normal.y) < 0.99 ? float3(0, 1, 0) : float3(1, 0, 0), normal);
    }
    tangent = normalize(tangent);
    const float3 bitangent = cross(normal, tangent);
    const float2 matrix_uv = (0.5 + 63.0 * float2(max(surface.roughness, 0.04472136), sqrt(1.0 - nv))) / 64.0;
    const float4 specular_matrix = map_area_sample(0u, 64u, matrix_uv);
    const float4 diffuse_matrix = map_area_sample(64u * 64u, 64u, matrix_uv);
    const float4 integrated = map_area_sample(2u * 64u * 64u, 128u, float2(nv, surface.roughness));
    const float3 specular_color = lerp(integrated.g, integrated.r, surface.f0);
    float3 color = 0.0;
    for (uint i = 0; i < count; ++i) {
        const MapAreaLightGpu light = map_area_lights[i];
        const bool rectangle = light.cone_origin_scale.w == 0.0;
        const float3 delta = light.position_inverse_radius_squared.xyz - position;
        const float relative_squared = dot(delta, delta) * light.position_inverse_radius_squared.w;
        const float radial = saturate(1.0 - relative_squared * relative_squared);
        float angular = 1.0;
        if (!rectangle) {
            const float3 toward_origin = normalize(light.cone_origin_scale.xyz - position);
            angular = saturate(dot(toward_origin, light.cone_direction_bias.xyz) * light.cone_origin_scale.w +
                light.cone_direction_bias.w);
        }
        const float attenuation = radial * angular;
        if (attenuation > 0.0) {
            const float3 source_center = delta * light.radiance.w;
            const float3 u = light.half_tangent.xyz * light.radiance.w;
            const float3 v = light.half_bitangent.xyz * light.radiance.w;
            float diffuse = 0.0;
            if (light.half_tangent.w != 0.0) {
                diffuse = map_area_lobe(rectangle, source_center, u, v, tangent, bitangent, normal, diffuse_matrix);
            }
            float specular = 0.0;
            if (light.half_bitangent.w != 0.0) {
                specular = map_area_lobe(rectangle, source_center, u, v, tangent, bitangent, normal, specular_matrix);
            }
            const float diffuse_factor = diffuse * integrated.b;
            color += (surface.diffuse * diffuse_factor + specular_color * specular) *
                light.radiance.xyz * (PI * attenuation * attenuation);
            diffuse_coefficient += diffuse_factor * light.radiance.xyz * (PI * attenuation * attenuation);
        }
    }
    return color;
}

/** @brief 同时计算标准表面光照及其对线性基础色的实际漫反射系数。 */
float3 material_surface_lighting(float3 position, float3 view, MaterialSurfaceResponse a,
    out float3 diffuse_coefficient) {
    float3 n = normalize(a.normal);
    float3 lit = a.emission;
    diffuse_coefficient = 0.0;
    for (uint i = 0u; i < frame.light_count.x; ++i) {
        LightGpu light = lights[i];
        float3 direction, light_diffuse, non_diffuse;
        float attenuation;
        scene_light_sample(light, position, direction, attenuation);
        lit += material_surface_brdf(n, view, direction, a, -1.0, light_diffuse, non_diffuse) *
            light.radiance.xyz * attenuation;
        diffuse_coefficient += light_diffuse * light.radiance.xyz * attenuation;
    }
    const uint map_spot_count = scene_map_spot_light_count();
    for (uint i = 0u; i < map_spot_count; ++i) {
        const MapSpotLightGpu light = map_spot_lights[i];
        float3 direction;
        float attenuation, projected_cosine;
        float shadow_weight;
        scene_map_spot_light_sample(light, position, n, direction, attenuation, projected_cosine, shadow_weight);
        if (attenuation > 0.0) {
            float3 light_diffuse, non_diffuse;
            lit += material_surface_brdf(n, view, direction, a, projected_cosine, light_diffuse, non_diffuse) *
                light.radiance_cone_offset.xyz * attenuation;
            diffuse_coefficient += light_diffuse * light.radiance_cone_offset.xyz * attenuation;
        }
    }
    float3 area_diffuse;
    lit += map_area_direct_lighting(position, n, view, a, area_diffuse);
    diffuse_coefficient += area_diffuse;
    if (frame.environment.y > 0.0) {
        float3 specular = scene_specular_environment(reflect(-view, n), a.roughness);
        float3 irradiance = sh_irradiance(n);
        lit += (irradiance * a.diffuse * a.occlusion + specular * a.f0) * frame.environment.y;
        diffuse_coefficient += irradiance * a.occlusion * frame.environment.y;
    }
    return lit;
}

float3 material_surface_lighting(float3 position, float3 view, MaterialSurfaceResponse a) {
    float3 diffuse_coefficient;
    return material_surface_lighting(position, view, a, diffuse_coefficient);
}
