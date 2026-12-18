// Scene-only light shape access. Keep normalization, clamp and operation order.
void scene_light_sample(LightGpu light, float3 position, out float3 direction, out float attenuation) {
    direction = normalize(light.source.xyz);
    attenuation = 1.0;
    if (light.source.w > 0.5) {
        float3 delta = light.source.xyz - position;
        float distance_squared = max(dot(delta, delta), 0.0001);
        direction = delta * rsqrt(distance_squared);
        attenuation = max(length(cross(light.axis_u.xyz, light.axis_v.xyz)), 0.0001) / distance_squared;
    }
}
// Environment lookup policy shared by the standard and ordinary lit responses.
// Direction selection, occlusion, BRDF integration and transmission remain local.
float3 scene_specular_environment(float3 direction, float roughness) {
    uint width, height, levels;
    environment_specular.GetDimensions(0u, width, height, levels);
    return environment_specular.SampleLevel(environment_sampler, latlong(direction), roughness * max(float(levels) - 1.0, 0.0)).rgb;
}

// Map spot shape, from the measured static analytic branch of the authored light.
struct MapSpotLightGpu {
    float4 position_inverse_radius;
    float4 direction_cone_scale;
    float4 segment_cone_bias;
    float4 radiance_cone_offset;
    float4 falloff;
    float4 camera_window;
    float4 camera_window_scale;
    float4 finite_segment;
    float4 point_parameters;
    float4 profile_reference;
    float4 profile_tangent;
};
[[vk::binding(17, 0)]] StructuredBuffer<MapSpotLightGpu> map_spot_lights;
[[vk::binding(67, 0)]] Texture2DArray<float> map_light_profiles;
[[vk::binding(68, 0)]] SamplerState map_light_profile_sampler;

struct MapAreaLightGpu {
    float4 position_inverse_radius_squared;
    float4 half_tangent;
    float4 half_bitangent;
    float4 cone_origin_scale;
    float4 cone_direction_bias;
    float4 radiance;
};
[[vk::binding(65, 0)]] StructuredBuffer<MapAreaLightGpu> map_area_lights;
[[vk::binding(66, 0)]] StructuredBuffer<float4> map_area_lookup;

struct MapReflectionProbeGpu {
    float4 center_radiance, origin_parallax, orientation;
    float4 axes[3];
    float4 inverse_fade_positive, inverse_fade_negative;
    float4 planes[6];
    uint4 indices;
};
[[vk::binding(69, 0)]] StructuredBuffer<MapReflectionProbeGpu> map_reflection_probes;
[[vk::binding(70, 0)]] Texture2DArray<float4> map_reflection_octahedra;
[[vk::binding(71, 0)]] Texture2D<float4> map_reflection_ggx;
[[vk::binding(72, 0)]] SamplerState map_reflection_sampler;

// 与 MapReflectionProbe 行数字的原生线性采样标志一致。
static const uint map_reflection_linear_sampling = 0x80000000u;

/** @brief 将源坐标反射射线投到原六个盒平面，并修正采样方向及平滑度。 */
void scene_reflection_parallax(MapReflectionProbeGpu probe, float3 position, float3 direction, float smoothness,
    out float3 sample_direction, out float mip_smoothness, out float travel) {
    travel = 131072.0;
    sample_direction = direction;
    mip_smoothness = smoothness;
    if (probe.origin_parallax.w == 0.0) {
        return;
    }
    float cut = 131072.0;
    [unroll]
    for (uint j = 0u; j < 6u; ++j) {
        const float4 plane = probe.planes[j];
        const float projection = dot(direction, plane.xyz);
        if (projection >= 0.0000001) {
            cut = min(cut, abs(dot(position, plane.xyz) - plane.w) / projection);
        }
    }
    travel = cut;
    const float3 offset = position + cut * direction - probe.origin_parallax.xyz;
    const float squared = dot(offset, offset);
    if (squared > 0.0) {
        sample_direction = offset * rsqrt(squared);
    }
    const float ratio = (cut * cut) / (squared + 0.00001);
    const float root = asfloat((asint(ratio) >> 1) + 0x1fbd1df5);
    const float gloss = saturate(((2.191299915 * smoothness - 3.873110056) * smoothness +
        0.6818100214) * smoothness + 1.0);
    const float x = saturate(root * gloss);
    mip_smoothness = saturate(((4.277090073 - 3.199270010 * x) * x - 2.077820063) * x + 1.0);
}

/** @brief FF24 World95e %6648–6802 及水面 %3802–3871 的原方向盒权重。 */
float scene_reflection_box_weight(MapReflectionProbeGpu probe, float3 position, float remaining, float side_factor) {
    const float3 relative = position - probe.center_radiance.xyz;
    const float3 local = float3(dot(probe.axes[0].xyz, relative), dot(probe.axes[1].xyz, relative),
        dot(probe.axes[2].xyz, relative));
    const float3 distance = float3(probe.axes[0].w, probe.axes[1].w, probe.axes[2].w) - abs(local);
    const float3 fade = lerp(probe.inverse_fade_negative.xyz, probe.inverse_fade_positive.xyz,
        0.5 * (float3(sign(local)) + 1.0));
    const float3 box = distance * fade;
    return min(remaining, saturate(min(box.x, min(box.y, box.z)))) * (side_factor - probe.inverse_fade_positive.w);
}

/** @brief 读取完整六级线性八面体图，保留 FF24 原 256 像素模式的分数 LOD 和边缘缩进。 */
float3 scene_reflection_linear_radiance(
    MapReflectionProbeGpu probe, float3 position, float3 direction, float smoothness, out float travel) {
    float3 sample_direction;
    float mip_smoothness;
    scene_reflection_parallax(probe, position, direction, smoothness, sample_direction, mip_smoothness, travel);
    const float2 unfolded = sample_direction.xy / dot(abs(sample_direction), 1.0);
    const float2 folded = (1.0 - abs(unfolded.yx)) *
        float2(unfolded.x < 0.0 ? -1.0 : 1.0, unfolded.y < 0.0 ? -1.0 : 1.0);
    const float2 octahedral = (sample_direction.z <= 0.0 ? folded : unfolded) * 0.5 + 0.5;
    const float lod = max(0.0, 5.0 * (1.0 - mip_smoothness));
    const float border = exp2(min(lod, 3.0) + 2.0) / 256.0;
    const uint tiles = probe.indices.z;
    const uint per_page = tiles * tiles;
    const uint tile = probe.indices.x % per_page;
    const float2 tile_origin = float2(tile % tiles, tile / tiles);
    const float2 uv = (tile_origin + octahedral * (1.0 - 2.0 * border) + border) / float(tiles);
    const float3 atlas = float3(uv, float(probe.indices.x / per_page));
    const float level = floor(lod);
    const float3 low = map_reflection_octahedra.SampleLevel(map_reflection_sampler, atlas, level).rgb;
    const float3 high = map_reflection_octahedra.SampleLevel(map_reflection_sampler, atlas, min(level + 1.0, 5.0)).rgb;
    return lerp(low, high, frac(lod));
}

#ifdef QCODEX_MAP_VERTEX_SKY_IRRADIANCE
/** @brief 原普通不透明受体的探针辐射。由所属材质使用原逐视角能量查找表。 */
float3 scene_opaque_probe_radiance(float3 world, float3 reflected, float smoothness,
    float4 receiver_irradiance, out float remaining, out float travel) {
    travel = 0;
    remaining = 1.0;
    const uint header = map_reflection_probes[0].indices.w;
    if ((header & map_reflection_linear_sampling) == 0u) {
        return 0.0;
    }
    const uint count = header & ~map_reflection_linear_sampling;
    const float3 position = engine_source_position(world);
    const float3 direction = normalize(engine_source_position(engine_column4(frame.model, 3).xyz + reflected));
    const float irradiance_limit = dot(receiver_irradiance.rgb, float3(0.2126, 0.7152, 0.0722));
    float3 radiance = 0.0;
    for (uint i = 0u; i < count && remaining > 0.0; ++i) {
        const MapReflectionProbeGpu probe = map_reflection_probes[i];
        const bool limited = probe.inverse_fade_negative.w != 0.0;
        if (limited && receiver_irradiance.w == 0.0) {
            continue;
        }
        // %5892 普通受体为 0。原水下接收分支另有水面高度和折射方向。
        const float weight = scene_reflection_box_weight(probe, position, remaining, 1.0);
        if (weight <= 0.0) {
            continue;
        }
        const float gain = limited ? min(probe.center_radiance.w, irradiance_limit) : probe.center_radiance.w;
        float distance;
        radiance += scene_reflection_linear_radiance(probe, position, direction, smoothness, distance) * (weight * gain);
        travel += distance * weight;
        remaining -= weight;
    }
    return radiance;
}
#endif

/** @brief 复用 FF25 MP/SP World PS 的逐级八面体边缘缩进和四个双线性样本。 */
float3 scene_reflection_mip(float2 uv, uint image, uint tiles, uint level) {
    const uint per_page = tiles * tiles;
    const uint tile = image % per_page;
    const float2 tile_origin = float2(tile % tiles, tile / tiles);
    const float border = float(4u << min(level, 3u)) / 256.0;
    const float2 inner = uv * (1.0 - 2.0 * border) + border;
    const float texel = exp2(float(level)) / 256.0;
    const float2 subpixel = frac(inner / texel - 0.5);
    const float2 negative = ((0.24 * subpixel + 0.56) * subpixel + 0.2) * texel;
    const float2 positive = ((0.24 * subpixel - 1.04) * subpixel + 1.02) * texel;
    const float half_texel = 0.5 * texel;
    const float2 lower = (tile_origin + clamp(inner - negative, half_texel, 1.0 - half_texel)) / float(tiles);
    const float2 upper = (tile_origin + clamp(inner + positive, half_texel, 1.0 - half_texel)) / float(tiles);
    const float page = float(image / per_page);
    const float3 lower_x = lerp(
        map_reflection_octahedra.SampleLevel(map_reflection_sampler, float3(lower.x, upper.y, page), level).rgb,
        map_reflection_octahedra.SampleLevel(map_reflection_sampler, float3(lower.x, lower.y, page), level).rgb,
        0.85 - 0.7 * subpixel.y);
    const float3 upper_x = lerp(
        map_reflection_octahedra.SampleLevel(map_reflection_sampler, float3(upper.x, upper.y, page), level).rgb,
        map_reflection_octahedra.SampleLevel(map_reflection_sampler, float3(upper.x, lower.y, page), level).rgb,
        0.85 - 0.7 * subpixel.y);
    return lerp(lower_x, upper_x, 0.7 * subpixel.x + 0.3);
}

/** @brief 用接收面的原生烘焙照度约束启用亮度上限的静态反射。 */
float3 scene_map_reflection(float3 world, float3 normal, float3 geometric_normal, float3 view, float roughness,
    float3 f0, uint baked_sample, float3 baked_irradiance, out float uncovered) {
    uncovered = 1.0;
    const uint count = map_reflection_probes[0].indices.w;
    if (count == 0u || (count & map_reflection_linear_sampling) != 0u) {
        return 0.0;
    }
    const float3 source_position = engine_source_position(world);
    const float3 reflected = reflect(-view, normal);
    const float3 direction = normalize(engine_source_position(engine_column4(frame.model, 3).xyz + reflected));
    const float3 source_geometric_normal = normalize(float3(
        dot(geometric_normal, engine_column4(frame.model, 0).xyz),
        dot(geometric_normal, engine_column4(frame.model, 1).xyz),
        dot(geometric_normal, engine_column4(frame.model, 2).xyz)));
    const uint baked_modes = uint(frame.map_environment.w);
    const bool has_baked_irradiance = baked_sample == 0x80000000u ? (baked_modes & 2u) != 0u :
        baked_sample != 0u && (baked_modes & 1u) != 0u;
    const float irradiance_limit = max(0.0, dot(baked_irradiance, float3(0.2126, 0.7152, 0.0722)));
    float remaining = 1.0;
    float3 radiance = 0.0;
    for (uint i = 0u; i < count && remaining > 0.0; ++i) {
        const MapReflectionProbeGpu probe = map_reflection_probes[i];
        const bool uses_limit = probe.inverse_fade_negative.w != 0.0;
        if (uses_limit && !has_baked_irradiance) {
            continue;
        }
        const float3 relative = source_position - probe.center_radiance.xyz;
        const float3 local = float3(dot(probe.axes[0].xyz, relative), dot(probe.axes[1].xyz, relative),
            dot(probe.axes[2].xyz, relative));
        const float3 distance_to_edge = float3(probe.axes[0].w, probe.axes[1].w, probe.axes[2].w) - abs(local);
        if (any(distance_to_edge <= 0.0)) {
            continue;
        }
        const float3 positive = probe.inverse_fade_positive.xyz;
        const float3 negative = probe.inverse_fade_negative.xyz;
        const float3 center_fade = 0.5 * (positive + negative);
        const float3 fade = float3(local.x == 0.0 ? center_fade.x : local.x > 0.0 ? positive.x : negative.x,
            local.y == 0.0 ? center_fade.y : local.y > 0.0 ? positive.y : negative.y,
            local.z == 0.0 ? center_fade.z : local.z > 0.0 ? positive.z : negative.z);
        const float3 box_weight = distance_to_edge * fade;
        float edge_weight = saturate(min(box_weight.x, min(box_weight.y, box_weight.z)));
        const float inverse_edge_width = probe.inverse_fade_positive.w;
        const float nearest_edge = min(distance_to_edge.x, min(distance_to_edge.y, distance_to_edge.z));
        const float radial_squared = dot(relative, relative);
        if (inverse_edge_width > 0.0 && nearest_edge * inverse_edge_width < 1.0 && radial_squared > 0.0) {
            // MP %11707 / SP %11442 使用正反面修正后的几何法线。
            const float3 radial = relative * rsqrt(radial_squared);
            edge_weight *= saturate(1.5 - 2.5 * dot(source_geometric_normal, radial));
        }
        const float weight = min(remaining, edge_weight);
        if (weight <= 0.0) {
            continue;
        }
        float3 sample_direction;
        float mip_roughness;
        float travel;
        scene_reflection_parallax(probe, source_position, direction, roughness, sample_direction, mip_roughness, travel);
        if (probe.orientation.w < 1.0) {
            const float3 cross_term = 2.0 * cross(probe.orientation.xyz, sample_direction);
            sample_direction += probe.orientation.w * cross_term + cross(probe.orientation.xyz, cross_term);
        }
        const float3 packed = sample_direction / dot(abs(sample_direction), 1.0);
        const float2 folded = (1.0 - abs(packed.yx)) * float2(packed.x < 0.0 ? -1.0 : 1.0,
            packed.y < 0.0 ? -1.0 : 1.0);
        const float2 uv = (packed.z < 0.0 ? folded : packed.xy) * 0.5 + 0.5;
        const float lod = 5.0 * (1.0 - mip_roughness);
        const uint level = uint(floor(lod));
        const float3 low = scene_reflection_mip(uv, probe.indices.x, probe.indices.z, level);
        const float3 high = scene_reflection_mip(uv, probe.indices.x, probe.indices.z, min(level + 1u, 5u));
        const float radiance_scale = uses_limit ? min(probe.center_radiance.w, irradiance_limit) :
            probe.center_radiance.w;
        radiance += lerp(low, high, frac(lod)) * (weight * radiance_scale);
        remaining -= weight;
    }
    uncovered = saturate(remaining);
    const float2 ggx_uv = float2(saturate(dot(normal, view)), roughness) * 0.984375 + 0.0078125;
    const float2 energy = map_reflection_ggx.SampleLevel(map_reflection_sampler, ggx_uv, 0.0).ba;
    const float3 response = energy.x * f0 + energy.y;
    return radiance * response * (1.0 + (1.0 / max(energy.x + energy.y, 0.000001) - 1.0) * f0);
}

uint scene_map_spot_light_count() {
    if (frame.map_environment.y == 0.0 || frame.map_environment.z == 0.0) {
        return 0u;
    }
    uint count, stride;
    map_spot_lights.GetDimensions(count, stride);
    return count;
}

// 带有限宽度的原始中心距离响应。解析覆盖使用来源半径、线段和锥角。
float scene_map_soft_window(MapSpotLightGpu light, float3 position,
    out float shadow_weight) {
    shadow_weight = 1.0;
    const float3 delta = light.position_inverse_radius.xyz - position;
    const float distance_squared = dot(delta, delta);
    if (distance_squared == 0.0) {
        return 0.0;
    }
    const float3 segment = light.segment_cone_bias.xyz;
    const float segment_squared = dot(segment, segment);
    const float along_segment = segment_squared > 0.0
        ? clamp(dot(-delta, segment) / segment_squared, -1.0, 1.0) : 0.0;
    const float3 nearest = delta + along_segment * segment;
    const float radial = saturate((1.0 - length(nearest) * light.position_inverse_radius.w) * light.point_parameters.z);
    if (radial <= 0.0) {
        return 0.0;
    }
    float cone = 1.0;
    if (light.direction_cone_scale.w > 0.0) {
        const float3 axis = light.direction_cone_scale.xyz;
        const bool radial_cone = light.point_parameters.w != 0.0;
        if (radial_cone && dot(axis, nearest) <= 0.0) {
            return 0.0;
        }
        const float3 cone_delta = radial_cone ? nearest + axis * light.radiance_cone_offset.w : nearest;
        const float cone_length_squared = dot(cone_delta, cone_delta);
        if (cone_length_squared == 0.0) {
            return 0.0;
        }
        const float cosine = dot(axis, cone_delta) * rsqrt(cone_length_squared);
        const float weight = saturate(cosine * light.direction_cone_scale.w + light.segment_cone_bias.w);
        cone = radial_cone ? weight : 1.0;
        shadow_weight = radial_cone ? 1.0 : weight;
    }
    const float window = radial * cone;
    return window * window * (3.0 - 2.0 * window);
}

// 可见页已经包含径向和锥窗口，相机淡出与发光体宽度只在着色时计算。
float scene_map_camera_fade(MapSpotLightGpu light) {
    const float signed_camera_distance =
        length(light.position_inverse_radius.xyz - frame.camera_exposure.xyz) * sign(light.falloff.w);
    const float fade = saturate((signed_camera_distance - light.falloff.x) * abs(light.falloff.w));
    return 1.0 - fade * fade * (3.0 - 2.0 * fade);
}

float scene_map_soft_radiance(MapSpotLightGpu light, float3 position, out float3 incoming) {
    const float3 delta = light.position_inverse_radius.xyz - position;
    const float distance_squared = dot(delta, delta);
    incoming = 0.0;
    if (distance_squared == 0.0) return 0.0;
    const float luminous_distance = sqrt(distance_squared);
    const float ratio = light.falloff.y / (luminous_distance + light.falloff.z);
    incoming = delta / luminous_distance;
    return saturate(ratio * ratio) * scene_map_camera_fade(light);
}

/** @brief 按原相机距离端点做三次平滑插值，零跨度取阶跃。 */
float scene_map_camera_window_ramp(float distance, float start, float end) {
    const float span = end - start;
    const float phase = span != 0.0 ? saturate((distance - start) / span) : step(start, distance);
    return phase * phase * (3.0 - 2.0 * phase);
}

void scene_map_spot_light_sample(MapSpotLightGpu light, float3 position, float3 normal,
    out float3 incoming, out float attenuation, out float projected_cosine, out float shadow_weight) {
    shadow_weight = 1.0;
    incoming = 0.0;
    attenuation = 0.0;
    projected_cosine = -1.0;
    if (light.point_parameters.x > 0.0) {
        const float3 delta = light.position_inverse_radius.xyz - position;
        const float distance_squared = dot(delta, delta);
        const float inverse_radius = light.position_inverse_radius.w;
        const float normalized_squared = distance_squared * (inverse_radius * inverse_radius);
        if (distance_squared > 0.0 && normalized_squared < 1.0) {
            // 原始无宽度解析点灯对距离四次方加窗，分母以下限保护的米平方求值。
            const float scale = light.point_parameters.x;
            incoming = delta * rsqrt(distance_squared);
            const float cone = light.direction_cone_scale.w > 0.0
                ? saturate(dot(light.direction_cone_scale.xyz, incoming) * light.direction_cone_scale.w +
                    light.segment_cone_bias.w) : 1.0;
            const float window = saturate(1.0 - normalized_squared * normalized_squared) * cone;
            attenuation = (window * window) / max(0.0001, distance_squared * (scale * scale));
            if (light.profile_reference.w > 0.0 && attenuation > 0.0) {
                const float3 outgoing = -incoming;
                const float x = dot(outgoing, light.profile_reference.xyz);
                const float y = dot(outgoing, light.profile_tangent.xyz);
                const float u = x == 0.0 ? (y < 0.0 ? -0.25 : 0.25) : atan2(y, x) * 0.15915493667125702;
                const float v = dot(outgoing, light.direction_cone_scale.xyz) * 0.5 + 0.5;
                attenuation *= map_light_profiles.SampleLevel(
                    map_light_profile_sampler, float3(u, v, light.profile_reference.w - 1.0), 0.0);
            }
        }
        return;
    }
    float camera_weight = 1.0;
    if (light.camera_window_scale.y != 0.0) {
        const float distance =
            length(frame.camera_exposure.xyz - light.position_inverse_radius.xyz) * light.camera_window_scale.x;
        const float fade_in = scene_map_camera_window_ramp(distance, light.camera_window.x, light.camera_window.y);
        const float fade_out = scene_map_camera_window_ramp(
            distance * light.camera_window_scale.y, light.camera_window.z, light.camera_window.w);
        camera_weight = fade_in * (1.0 - fade_out);
        if (camera_weight == 0.0) {
            return;
        }
    }
    if (light.falloff.y > 0.0) {
        float window = scene_map_soft_window(light, position, shadow_weight);
        if (window <= 0.0) return;
        attenuation = window * scene_map_soft_radiance(light, position, incoming);
        attenuation *= camera_weight;
        return;
    }
    const float3 segment = light.segment_cone_bias.xyz;
    const float3 from_center = position - light.position_inverse_radius.xyz;
    const float segment_squared = dot(segment, segment);
    const float along_segment = segment_squared > 0.0
        ? clamp(dot(from_center, segment) / segment_squared, -1.0, 1.0) : 0.0;
    const float3 delta = along_segment * segment - from_center;
    const float distance_squared = dot(delta, delta);
    const float3 axis = light.direction_cone_scale.xyz;
    const float axial = dot(delta, axis);
    const float radial = saturate((1.0 - sqrt(distance_squared) * light.position_inverse_radius.w) * light.falloff.x);
    if (radial == 0.0 || axial <= 0.0 || distance_squared == 0.0) {
        return;
    }
    const float3 cone_delta = delta + axis * light.radiance_cone_offset.w;
    const float cone_length_squared = dot(cone_delta, cone_delta);
    if (cone_length_squared == 0.0) {
        return;
    }
    const float cosine = dot(axis, cone_delta) * rsqrt(cone_length_squared);
    const float fade = radial * saturate(cosine * light.direction_cone_scale.w + light.segment_cone_bias.w);
    incoming = delta * rsqrt(distance_squared);
    attenuation = fade * fade * (3.0 - 2.0 * fade) * camera_weight;
    const float width = light.finite_segment.x;
    if (width == 0.0 || attenuation == 0.0) {
        return;
    }

    // MP %14804–14876 / SP %14531–14603。先投到初始入射的截面，再回投发光线段。
    float3 representative = delta;
    if (segment_squared > 0.0) {
        const float3 projected = normal + (1.0 + saturate(-dot(normal, incoming))) * incoming;
        const float height = dot(incoming, delta) / dot(incoming, projected);
        const float along = clamp(dot(from_center + projected * height, segment) / segment_squared, -1.0, 1.0);
        representative = along * segment - from_center;
    }
    const float distance = length(representative);
    const float shifted_distance = distance + light.finite_segment.y;
    if (distance <= 0.0 || shifted_distance <= 0.0) {
        attenuation = 0.0;
        return;
    }
    incoming = representative / distance;
    const float ratio = width / shifted_distance;
    const float incident = dot(normal, incoming);
    const float integrated = max(incident, -ratio) + ratio;
    projected_cosine = incident < ratio ? integrated * integrated / (4.0 * ratio) : incident;
    attenuation *= ratio * ratio;
    if (light.finite_segment.z != 0.0) {
        const float extent = max(shifted_distance, width);
        attenuation *= rsqrt(1.0 + segment_squared / (extent * extent));
    }
}

struct BakedVolumeSampleGpu {
    float4 row_x, row_y, row_z, origin, span;
};
[[vk::binding(18, 0)]] StructuredBuffer<BakedVolumeSampleGpu> map_baked_samples;
[[vk::binding(19, 0)]] Texture3D<float4> map_baked_lighting;
[[vk::binding(20, 0)]] Texture3D<float4> map_baked_high_bands;
[[vk::binding(21, 0)]] SamplerState map_baked_sampler;
[[vk::binding(22, 0)]] Texture2D<float> map_lightmap_weight;
[[vk::binding(23, 0)]] Texture2D<float3> map_lightmap_lighting;
[[vk::binding(24, 0)]] Texture2D<float2> map_lightmap_direction;

/** @brief 核验本次绘制有实际可读取的区内烘焙体采样行。 */
bool scene_baked_sample_available(uint index) {
    if (index == 0u || index == 0x80000000u || (uint(frame.map_environment.w) & 1u) == 0u) {
        return false;
    }
    uint length, stride;
    map_baked_samples.GetDimensions(length, stride);
    return index < length;
}

/** @brief 将本区烘焙放置记录和源坐标转换为低频体纹理取样坐标。 */
float3 scene_baked_sample_uv(BakedVolumeSampleGpu sample_data, float3 native_position) {
    const float4 source_position = float4(native_position, 1.0);
    const float3 local = saturate(float3(dot(sample_data.row_x, source_position), dot(sample_data.row_y, source_position),
        dot(sample_data.row_z, source_position)));
    const float3 texel = sample_data.origin.xyz + local * sample_data.span.xyz + 0.5;
    uint width, height, depth;
    map_baked_lighting.GetDimensions(width, height, depth);
    return texel / float3(width, height, depth);
}

struct SceneVertexIrradiance {
    float3 rgb;
    float4 moments;
};

struct SceneFirstBands {
    float3 low, y1, z1, x1, m0;
};

/** @brief 两个顶点接口共享前三页。A.w 与 B.xy 是二阶轴向项。 */
SceneFirstBands scene_first_bands(float3 base, float3 low) {
    const float4 a = map_baked_high_bands.SampleLevel(map_baked_sampler, base, 0.0) * 2.0 - 1.0;
    const float4 b = map_baked_high_bands.SampleLevel(map_baked_sampler, base + float3(0.5, 0.0, 0.0), 0.0) * 2.0 - 1.0;
    const float4 c = map_baked_high_bands.SampleLevel(map_baked_sampler, base + float3(0.0, 1.0 / 3.0, 0.0), 0.0) * 2.0 - 1.0;
    SceneFirstBands bands;
    bands.low = low;
    bands.y1 = float3(b.zw, c.x) * low * 1.732050776482;
    bands.z1 = a.xyz * low * 1.732050776482;
    bands.x1 = c.yzw * low * 1.732050776482;
    bands.m0 = float3(a.w, b.xy) * low * 2.236068010330;
    return bands;
}

struct SceneQuadraticBands {
    float3 xy, yz, xz, diagonal;
};

SceneQuadraticBands scene_quadratic_bands(float3 base) {
    const float4 d = map_baked_high_bands.SampleLevel(map_baked_sampler, base + float3(0.5, 1.0 / 3.0, 0.0), 0.0) * 2.0 - 1.0;
    const float4 e = map_baked_high_bands.SampleLevel(map_baked_sampler, base + float3(0.0, 2.0 / 3.0, 0.0), 0.0) * 2.0 - 1.0;
    const float4 f = map_baked_high_bands.SampleLevel(map_baked_sampler, base + float3(0.5, 2.0 / 3.0, 0.0), 0.0) * 2.0 - 1.0;
    SceneQuadraticBands q;
    q.xy = f.yzw;
    q.yz = float3(d.w, e.xy);
    q.xz = d.xyz;
    q.diagonal = float3(e.zw, f.x);
    return q;
}

/** @brief VS9d28 %608–872 的六页烘焙体照度及其方向矩，使用源空间法线。 */
SceneVertexIrradiance scene_vertex_baked_irradiance(uint index, float3 source, float3 n, float gain) {
    const float3 uv = scene_baked_sample_uv(map_baked_samples[index], source);
    const float3 low = map_baked_lighting.SampleLevel(map_baked_sampler, uv, 0.0).rgb * gain;
    const float3 base = uv * float3(0.5, 1.0 / 3.0, 1.0);
    const SceneFirstBands bands = scene_first_bands(base, low);
    const SceneQuadraticBands q = scene_quadratic_bands(base);
    const float3 y1 = bands.y1, z1 = bands.z1, x1 = bands.x1;
    const float3 axis = float3(-n.y, n.z, -n.x);
    const float3 first = y1 * axis.x + z1 * axis.y + x1 * axis.z;
    const float3 m0 = bands.m0;
    const float3 xy2 = q.xy * low * 1.936491727829;
    const float3 yz2 = q.yz * low * 1.936491727829;
    const float3 xz2 = q.xz * low * 1.936491727829;
    const float3 diagonal2 = q.diagonal * low * 1.936491727829;
    const float3 second = m0 * (0.946174681187 * n.z * n.z - 0.315391570330) +
        1.092548489571 * (xy2 * n.x * n.y - yz2 * n.y * n.z - xz2 * n.x * n.z) +
        0.546274244785 * diagonal2 * (n.x * n.x - n.y * n.y);
    SceneVertexIrradiance value;
    value.rgb = max(0.0, 0.282094806433 * low + (2.0 / 3.0 * 0.488602519035) * first + 0.25 * second);
    const float3 sum = map_baked_samples[index].span.w != 0.0 ? 1.0.xxx : float3(0.2126, 0.7152, 0.0722);
    const float dc = dot(low, sum);
    const float3 band_1 = float3(dot(y1, sum), dot(z1, sum), dot(x1, sum));
    const float band_20 = dot(m0, sum);
    const float3 direction = axis * 1.534990072250;
    const float xy = dot(xy2, sum);
    const float yz = dot(yz2, sum);
    const float xz = dot(xz2, sum);
    const float diagonal = dot(diagonal2, sum);
    // 5a0a4e %1483、27b1be %1573 起，亮度矩在表面法线的切平面内投影。
    if (map_baked_samples[index].span.w == 0.0) {
        const float3 l = float3(-band_1.z, -band_1.x, band_1.y);
        const float3 qn = float3(diagonal*n.x + xy*n.y - xz*n.z, xy*n.x - diagonal*n.y - yz*n.z,
            -xz*n.x - yz*n.y + 1.732050776482*band_20*n.z);
        const float d1 = dot(l, n);
        const float3 v = 0.5 * (l + (3.0699801445 * dot(value.rgb, sum) - d1) * n)
            + 0.419262737036 * (qn - dot(qn, n) * n);
        value.moments = float4(0.5 * dc + 0.43301269412 * d1, -v.y, v.z, -v.x);
        return value;
    }
    value.moments.x = 0.282094806433 * (0.590818047523 * dc + dot(direction, band_1) / 3.0);
    value.moments.yzw = 0.056418959051 * (
        2.954090118408 * band_1 + 2.558316946030 * dc * axis +
        band_20 * float3(-1.144114136696 * axis.x, 1.490712046623 * direction.y, -1.144114136696 * axis.z) +
        1.290994524956 * float3(dot(direction, float3(-diagonal, yz, xy)),
            dot(direction, float3(yz, 0.0, xz)), dot(direction, float3(xy, xz, diagonal))));
    return value;
}

/** @brief 按主区体纹理及其已准备的系数布局求静态烘焙照度。
 * @note 只接收已准备的本区放置索引。低频在求值前转换到场景线性单位。
 */
float3 scene_baked_irradiance(uint index, float3 position, float3 normal) {
    if (!scene_baked_sample_available(index)) {
        return 0.0;
    }
    const BakedVolumeSampleGpu sample_data = map_baked_samples[index];
    const float3 x = engine_column4(frame.model, 0).xyz;
    const float3 y = engine_column4(frame.model, 1).xyz;
    const float3 z = engine_column4(frame.model, 2).xyz;
    const float3 n = normalize(float3(dot(normal, x), dot(normal, y), dot(normal, z)));
    return scene_vertex_baked_irradiance(index, engine_source_position(position), n, frame.map_environment_gain.y).rgb;
}

/** @brief 求同一原始表面三图的方向性照度分量，并转换为场景线性单位。 */
// 三图共用一次取样，材质决定是否同时求反射方向的响应。
struct SceneLightmap {
    float3 lighting, direction;
    float weight, axial;
};

SceneLightmap scene_read_lightmap(float2 uv, float3 geometric_normal, float4 tangent) {
    const float weight = map_lightmap_weight.SampleLevel(map_baked_sampler, uv, 0.0);
    const float3 lighting = map_lightmap_lighting.SampleLevel(map_baked_sampler, uv, 0.0);
    const float2 encoded = map_lightmap_direction.SampleLevel(map_baked_sampler, uv, 0.0) * 2.0 - 1.0;
    const float2 xy = float2(encoded.x + encoded.y, encoded.x - encoded.y) * 0.5;
    const float depth = max(0.03418932855129242, 1.0 - abs(xy.x) - abs(xy.y));
    const float3 local_direction = normalize(float3(xy, depth));
    const float3 t = normalize(tangent.xyz);
    const float3 b = cross(geometric_normal, t) * tangent.w;
    const float3 direction = normalize(t * local_direction.x + b * local_direction.y +
        geometric_normal * local_direction.z);
    SceneLightmap value = {lighting * frame.map_environment_gain.y, direction, weight, local_direction.z};
    return value;
}

float3 scene_surface_lightmap_irradiance(uint index, float2 uv, float3 n, float3 geometric_normal,
    float4 tangent) {
    if (index != 0x80000000u || (uint(frame.map_environment.w) & 2u) == 0u) {
        return 0.0;
    }
    const SceneLightmap value = scene_read_lightmap(uv, geometric_normal, tangent);
    const float normal_response = 0.5 + 0.5 * dot(n, geometric_normal);
    const float directional_response = saturate(dot(n, value.direction)) * (1.0 - value.weight) / value.axial;
    // MP %10538–10545 / SP %10271–10278。在场景线性域使用 .w 的二进制尺度，曝光在合成时处理。
    return value.lighting * (normal_response * value.weight + directional_response);
}

#if defined(QCODEX_MAP_SURFACE_LIGHTMAP) || defined(QCODEX_MAP_BAKED_VOLUME_SKY) || \
    defined(QCODEX_WATER_SKY_IRRADIANCE) || defined(QCODEX_MAP_VERTEX_SKY_IRRADIANCE)
struct MapSkyIrradianceGpu {
    float4 bounds, height_ranges, height_uv, basis_uv, depth_and_normal;
    float3 coefficient_bias;
    uint baked_volume_blend_radius;
    float3 coefficient_scale;
    uint direct_world;
    float4 basis_bias[2], boundary[2], color[3];
    float4 block_scale, block_extent_distance;
    uint4 fallback[3];
};
[[vk::binding(73, 0)]] StructuredBuffer<MapSkyIrradianceGpu> map_sky_irradiance;
[[vk::binding(74, 0)]] Texture2D<float> map_sky_irradiance_mask;
[[vk::binding(75, 0)]] Texture2D<float2> map_sky_irradiance_height;
[[vk::binding(76, 0)]] Texture3D<float3> map_sky_irradiance_coefficients;
[[vk::binding(77, 0)]] Texture2DArray<float4> map_sky_irradiance_basis;
[[vk::binding(78, 0)]] Texture2D<uint> map_sky_irradiance_indirection;
[[vk::binding(79, 0)]] Texture3D<float3> map_sky_irradiance_blocks;
[[vk::binding(80, 0)]] Texture2D<float3> map_sky_irradiance_fallback_dc;
[[vk::binding(81, 0)]] Texture2DArray<float4> map_sky_irradiance_fallback_bands;

float2 scene_sky_block_uv(uint key, float2 cell, float2 inverse_extent) {
    const uint2 tile = uint2(key & 255u, key >> 8u);
    return (float2(tile * 9u) + (cell - floor(cell / 8.0) * 8.0) + 0.5) * inverse_extent;
}

/** @brief 以原体图和六层基底重建两组球谐系数，两个布局共用源通道配对。 */
void scene_sky_svd_bands(MapSkyIrradianceGpu params, float2 xy, float2 height_uv, float depth,
    out float4 a, out float4 b) {
    const float uv_depth = depth * params.depth_and_normal.x + params.depth_and_normal.y;
    const float3 coeff = params.coefficient_bias + params.coefficient_scale *
        map_sky_irradiance_coefficients.SampleLevel(map_baked_sampler, float3(height_uv, uv_depth), 0.0);
    const float2 uv = xy * params.basis_uv.xz + params.basis_uv.yw;
    a = params.basis_bias[0];
    b = params.basis_bias[1];
    [unroll] for (uint channel = 0; channel < 3; ++channel) {
        const float4 even = map_sky_irradiance_basis.SampleLevel(map_baked_sampler, float3(uv, 2u * channel), 0.0);
        const float4 odd = map_sky_irradiance_basis.SampleLevel(map_baked_sampler, float3(uv, 2u * channel + 1u), 0.0);
        a += float4(even.x, odd.x, odd.z, even.w) * coeff[channel];
        b += float4(even.y, odd.y, even.z, odd.w) * coeff[channel];
    }
}

/** @brief 直接 World 布局离开柱图后以原边界系数替代重建的基底。 */
void scene_direct_world_sky_boundary(MapSkyIrradianceGpu params, float2 source, inout float4 a, inout float4 b) {
    const float2 edge = max(source - params.bounds.zw, params.bounds.xy - source);
    const float boundary = saturate(max(edge.x, edge.y) / 512.0);
    a = lerp(a, params.boundary[0], boundary);
    b = lerp(b, params.boundary[1], boundary);
}

#ifdef QCODEX_MAP_VERTEX_SKY_IRRADIANCE
/** @brief VS9d28 %1814–1932 从四个矩解出原高光方向和混合比例。 */
float scene_vertex_highlight_weight(float4 moments, float3 axis, float3 direction) {
    const float3 projected = moments.yzw * (2.0 / 3.0);
    const float3 normal_sh = 1.023326754570 * axis;
    const float3 direction_sh = 1.023326754570 * float3(-direction.y, direction.z, -direction.x);
    const float normal_integral = 1.772453904152 * moments.x + dot(projected, normal_sh);
    const float lambert_integral = 0.282094806433 * moments.x + dot(projected, 0.488602519035 * axis);
    const float directional_lambert = 0.250000029802 + dot(direction_sh, 0.488602519035 * axis);
    const float directional_normal = 1.570796370506 + dot(direction_sh, normal_sh);
    const float directional_integral = 0.886226952076 * moments.x + dot(direction_sh, projected);
    const float product = directional_lambert * directional_lambert;
    const float denominator = lambert_integral *
        (1.832595705986 - 2.0 * directional_lambert * directional_normal + 4.188790321350 * product);
    if (denominator == 0.0) {
        return 0.0;
    }
    return saturate((1.832595705986 * lambert_integral - directional_integral * directional_lambert +
        product * normal_integral - directional_normal * lambert_integral * directional_lambert) / denominator);
}

/** @brief VS9d28 %564–1813 以原 DetailMask 混合烘焙体和 CTSkyLight。 */
SceneVertexIrradiance scene_vertex_ct_sky_irradiance(MapSkyIrradianceGpu params, float3 source, float3 n,
    uint baked_sample, bool baked_available, float gain) {
    const float2 eye = engine_source_position(frame.camera_exposure.xyz).xy;
    const float distance = length(source.xy - eye);
    const float2 extent = params.bounds.zw - params.bounds.xy;
    const float2 xy = (source.xy - params.bounds.xy) / extent;
    float receiver = 0.0;
    SceneVertexIrradiance baked = (SceneVertexIrradiance)0;
    if (baked_available) {
        receiver = map_sky_irradiance_mask.SampleLevel(map_baked_sampler, xy, 0.0);
        if (params.baked_volume_blend_radius != 0u) {
            receiver = min(receiver, saturate((float(params.baked_volume_blend_radius) - distance) / 192.0));
        }
        if (receiver > 0.0) {
            baked = scene_vertex_baked_irradiance(baked_sample, source, n, gain);
        }
    }

    const float2 shifted = xy + params.depth_and_normal.z * n.xy / extent;
    const float2 height_uv = shifted * params.height_uv.xz + params.height_uv.yw;
    const float2 height_texel = map_sky_irradiance_height.SampleLevel(map_baked_sampler, height_uv, 0.0);
    const float2 height = lerp(params.height_ranges.xz, params.height_ranges.yw, height_texel);
    if (height.y <= height.x) {
        if (baked_available && receiver == 0.0) {
            return scene_vertex_baked_irradiance(baked_sample, source, n, gain);
        }
        return baked;
    }
    const float depth = saturate((source.z - height.x) / (height.y - height.x));
    const bool inside = all(shifted >= 0.0) && all(shifted <= 1.0);
    const float above = inside ? saturate(7.0 * (source.z - height.y) / (height.y - height.x)) : 0.0;
    float3 primary = 0.0;
    float3 secondary = 0.0;
    if (inside && frame.map_environment_gain.w > 0.0) {
        const uint2 index = uint2(floor(params.block_scale.zw * shifted));
        const uint keys = all(index < uint2(params.block_scale.zw))
            ? map_sky_irradiance_indirection.Load(int3(index, 0)) : 0xffffffffu;
        const float2 cell = params.block_scale.xy * shifted;
        const float slice = depth * 0.4375 + 0.03125;
        const uint first = keys & 65535u;
        if (receiver < 1.0 && first != 65535u) {
            const float2 uv = scene_sky_block_uv(first, cell, params.block_extent_distance.xy);
            primary = map_sky_irradiance_blocks.SampleLevel(map_baked_sampler, float3(uv, slice), 0.0);
        }
        const uint second = keys >> 16u;
        if (second != 65535u && params.block_extent_distance.w > 0.0) {
            const float fade = smoothstep(0.0, 1.0, (distance - params.block_extent_distance.z) /
                params.block_extent_distance.w);
            const float2 uv = scene_sky_block_uv(second, cell, params.block_extent_distance.xy);
            const float3 color = map_sky_irradiance_blocks.SampleLevel(map_baked_sampler, float3(uv, slice), 0.0);
            const float3 direction = map_sky_irradiance_blocks.SampleLevel(
                map_baked_sampler, float3(uv, slice + 0.5), 0.0) * 2.0 - 1.0;
            const float squared = dot(direction, direction);
            const float response = squared > 0.0 ? max(0.0, dot(n, direction) * rsqrt(squared)) : 0.0;
            secondary = color * (fade * response * 3.544907808304);
        }
    }

    const float3 axis = float3(-n.y, n.z, -n.x);
    const float3 baked_block = secondary * ((1.0 - above) * receiver * gain);
    baked.rgb += max(0.0, baked_block * 0.282094806433);
    baked.moments += dot(baked_block, 1.0.xxx) * float4(0.166666701436, 0.144337579608 * axis);
    if (receiver < 1.0) {
        // %1285–1449 先组装 RGB 的一阶向量，再使用三个颜色共用的限幅系数。
        float4 a, b;
        scene_sky_svd_bands(params, shifted, height_uv, depth, a, b);
        scene_direct_world_sky_boundary(params, source.xy, a, b);
        const float3 red = float3(a.y * params.color[0].r,
            a.z * params.color[0].r + b.y * params.color[1].r + b.w * params.color[2].r, a.w * params.color[0].r);
        const float3 green = float3(a.y * params.color[0].g,
            a.z * params.color[0].g + b.y * params.color[1].g + b.w * params.color[2].g, a.w * params.color[0].g);
        const float3 blue = float3(a.y * params.color[0].b,
            a.z * params.color[0].b + b.y * params.color[1].b + b.w * params.color[2].b, a.w * params.color[0].b);
        const float3 dc = a.x * params.color[0].xyz + b.x * params.color[1].xyz + b.z * params.color[2].xyz;
        const float3 magnitude = float3(length(red), length(green), length(blue));
        const float3 limits = select(magnitude > 0.0, dc * 0.577350258827 / (magnitude + 1e-10), 1.0);
        const float limit = saturate(min(limits.x, min(limits.y, limits.z)));
        float4 bands[3] = {float4(max(dc.r, 0.0) + primary.r + secondary.r, red * limit),
            float4(max(dc.g, 0.0) + primary.g + secondary.g, green * limit),
            float4(max(dc.b, 0.0) + primary.b + secondary.b, blue * limit)};
        [unroll] for (uint channel = 0; channel < 3; ++channel) {
            if (above > 0.0 && params.block_extent_distance.x > 0.0 && params.depth_and_normal.w == 1.0) {
                bands[channel] = lerp(bands[channel], f16tof32(params.fallback[channel]), above);
            }
            bands[channel] *= gain;
        }
        const float4 combined = bands[0] + bands[1] + bands[2];
        const float4 sky_moments = float4(
            0.282094806433 * (0.590818047523 * combined.x + 0.767495036125 * dot(combined.yzw, axis)),
            0.056418959051 * (4.431135177612 * combined.yzw + 2.558316946030 * combined.x * axis));
        const float4 sh = float4(0.282094806433, 0.488602519035 * axis);
        const float3 sky_rgb = max(0.0, float3(dot(bands[0], sh), dot(bands[1], sh), dot(bands[2], sh)));
        baked.rgb = lerp(sky_rgb, baked.rgb, receiver);
        baked.moments = lerp(sky_moments, baked.moments, receiver);
    }
    return baked;
}

/** @brief 为 World95e 原普通色通道产生可插值的逐顶点照度及高光方向。 */
void scene_vertex_sky_irradiance(float3 world, float3 normal, uint baked_sample,
    out float4 irradiance, out float4 highlight) {
    irradiance = 0.0;
    highlight = 0.0;
    const bool sky_enabled = frame.map_environment_gain.z > 0.0;
    const bool baked_available = scene_baked_sample_available(baked_sample);
    if (!sky_enabled && !baked_available) {
        return;
    }
    const float3 x = engine_column4(frame.model, 0).xyz;
    const float3 y = engine_column4(frame.model, 1).xyz;
    const float3 z = engine_column4(frame.model, 2).xyz;
    const float3 n = normalize(float3(dot(normal, x), dot(normal, y), dot(normal, z)));
    const float3 source = engine_source_position(world);
    const float gain = frame.map_environment_gain.y;
    SceneVertexIrradiance value;
    if (sky_enabled) {
        const MapSkyIrradianceGpu params = map_sky_irradiance[0];
        if (params.direct_world != 0u) {
            value = scene_vertex_ct_sky_irradiance(params, source, n, baked_sample, baked_available, gain);
        } else if (baked_available) {
            value = scene_vertex_baked_irradiance(baked_sample, source, n, gain);
        } else {
            return;
        }
    } else {
        value = scene_vertex_baked_irradiance(baked_sample, source, n, gain);
    }
    const float4 moments = value.moments;
    const float3 axis = float3(-n.y, n.z, -n.x);
    const float3 direction = float3(-moments.w, -moments.y, moments.z);
    if (baked_available && map_baked_samples[baked_sample].span.w == 0.0) {
        // FF25 的向量长度编码了方向可见性，不能归一化。
        const float3 l = direction * 0.651470005512;
        const float axial = dot(l, n);
        const float dc = moments.x * 1.128379225731;
        const float b = 2.0 * dc - axial;
        const float root = sqrt(max(0.0, b*b - 3.0 * (dc*dc - dot(l,l))));
        const float offset = min(axial, max(0.0, (b-root) / 3.0));
        const float3 v = axial > 0.0 ? clamp((l - offset * n) / axial, -20.0, 20.0) : 0.0;
        irradiance = float4(value.rgb, 1.0);
        highlight = float4(normalize(x) * v.x + normalize(y) * v.y + normalize(z) * v.z, 1.0);
        return;
    }
    const float squared = dot(direction, direction);
    float3 highlight_direction = n;
    float visibility = 1.0;
    if (squared > 0.0) {
        const float initial = scene_vertex_highlight_weight(moments, axis, direction * rsqrt(squared));
        const float energy = 0.282094806433 * moments.x + (2.0 / 3.0 * 0.488602519035) * dot(moments.yzw, axis);
        const float3 corrected = direction - (1.023326754570 * energy * initial) * n;
        const float corrected_squared = dot(corrected, corrected);
        if (corrected_squared > 0.0) {
            highlight_direction = corrected * rsqrt(corrected_squared);
            visibility = scene_vertex_highlight_weight(moments, axis, highlight_direction);
        }
    }
    const float3 world_highlight = normalize(x * highlight_direction.x + y * highlight_direction.y +
        z * highlight_direction.z);
    irradiance = float4(value.rgb, 1.0);
    highlight = float4(world_highlight, visibility);
}
#endif

#ifdef QCODEX_WATER_SKY_IRRADIANCE
/** @brief FF24 水面 %2412–3010 的零阶照度上限，保持在预览场景线性域。 */
float scene_water_probe_irradiance_limit(float3 source, float3 n) {
    const MapSkyIrradianceGpu params = map_sky_irradiance[0];
    const float2 extent = params.bounds.zw - params.bounds.xy;
    const float2 xy = (source.xy + params.depth_and_normal.z * n.xy - params.bounds.xy) / extent;
    const float2 height_uv = xy * params.height_uv.xz + params.height_uv.yw;
    const float2 range_texel = map_sky_irradiance_height.SampleLevel(map_baked_sampler, height_uv, 0.0);
    const float2 height = lerp(params.height_ranges.xz, params.height_ranges.yw, range_texel);
    const float depth = saturate((source.z - height.x) / (height.y - height.x));
    float4 a, b;
    scene_sky_svd_bands(params, xy, height_uv, depth, a, b);
    scene_direct_world_sky_boundary(params, source.xy, a, b);
    float3 dc = max(0.0, a.x * params.color[0].xyz + b.x * params.color[1].xyz + b.z * params.color[2].xyz);
    const bool inside = all(xy >= 0.0) && all(xy <= 1.0);
    if (inside && frame.map_environment_gain.w > 0.0) {
        const uint2 index = uint2(floor(params.block_scale.zw * xy));
        const uint keys = all(index < uint2(params.block_scale.zw))
            ? map_sky_irradiance_indirection.Load(int3(index, 0)) : 0xffffffffu;
        const float2 cell = params.block_scale.xy * xy;
        const float slice = depth * 0.4375 + 0.03125;
        const uint first = keys & 65535u;
        if (first != 65535u) {
            const float2 uv = scene_sky_block_uv(first, cell, params.block_extent_distance.xy);
            dc += map_sky_irradiance_blocks.SampleLevel(map_baked_sampler, float3(uv, slice), 0.0);
        }
        const uint second = keys >> 16u;
        if (second != 65535u) {
            const float2 eye = engine_source_position(frame.camera_exposure.xyz).xy;
            const float fade = smoothstep(0.0, 1.0,
                (length(source.xy - eye) - params.block_extent_distance.z) / params.block_extent_distance.w);
            const float2 uv = scene_sky_block_uv(second, cell, params.block_extent_distance.xy);
            const float3 color = map_sky_irradiance_blocks.SampleLevel(map_baked_sampler, float3(uv, slice), 0.0);
            const float3 direction = map_sky_irradiance_blocks.SampleLevel(
                map_baked_sampler, float3(uv, slice + 0.5), 0.0) * 2.0 - 1.0;
            const float squared = dot(direction, direction);
            const float response = squared > 0.0 ? abs(dot(n, direction) * rsqrt(squared)) : 0.0;
            dc += color * (fade * response * 3.544907808304);
        }
    }
    if (inside && source.z > height.y && params.depth_and_normal.w == 1.0) {
        const float above = saturate(7.0 * (source.z - height.y) / (height.y - height.x));
        const float3 fallback = f16tof32(uint3(params.fallback[0].x, params.fallback[1].x, params.fallback[2].x));
        dc = lerp(dc, fallback, above);
    }
    return dot(dc, float3(0.2126, 0.7152, 0.0722)) * 0.282094806433;
}
#endif

/** @brief 原无屏幕遮蔽分支的方向照度，材质 AO 是可见度常量。 */
float scene_sky_directional_irradiance(float4 bands, float3 geometric, float3 direction, float visibility) {
    if (bands.x <= 0.0) {
        return 0.0;
    }
    // MP %10189–10488 / SP %9922–10221，R、G、B 各自重建一阶和二阶方向响应。
    const float3 v = clamp(bands.yzw * ((0.577350258827 / bands.x) * 1.5), -1.0, 1.0);
    const float3 band_vector = float3(-v.z, -v.x, v.y);
    const float d = dot(band_vector, geometric);
    const float3 p = band_vector - d * geometric;
    const float k = 2.0 * d * d - dot(p, p);
    const float dc_term = 0.141047403216 + 0.151309147477 * d - 0.068991906941 * k;
    const float axial = 0.141047403216 + 0.412880450487 * d + 0.226687684655 * k;
    const float3 gradient = (0.358541369438 + 0.650495111942 * d) * p + axial * geometric;
    return max(0.0, (dc_term + dot(gradient, direction)) * (bands.x * visibility));
}

/** @brief 返回接收端照度和原 DetailMask 权重，天空系数留给表面响应求值。 */
float3 scene_sky_bands(float3 world, float3 normal, float3 receiver, bool volume_receiver, uint volume_sample,
    out float3x4 sky, out float receiver_mix) {
    sky = (float3x4)0;
    receiver_mix = 1.0;
    if (frame.map_environment_gain.z == 0.0) {
        return receiver;
    }
    const MapSkyIrradianceGpu params = map_sky_irradiance[0];
    if (params.direct_world != 0u) {
        return receiver;
    }
    const float3 source = engine_source_position(world);
    const float2 extent = params.bounds.zw - params.bounds.xy;
    const float2 xy = (source.xy - params.bounds.xy) / extent;
    float receiver_weight = map_sky_irradiance_mask.SampleLevel(map_baked_sampler, xy, 0.0);
    if (volume_receiver) {
        if (!scene_baked_sample_available(volume_sample)) {
            receiver_weight = 0.0;
        } else if (receiver_weight > 0.0 && params.baked_volume_blend_radius != 0u) {
            // MP PS6E9112 %9342–9371 / SP PS010AC7 %9087–9116。
            const float2 eye = engine_source_position(frame.camera_exposure.xyz).xy;
            const float distance_weight = saturate(
                (float(params.baked_volume_blend_radius) - length(source.xy - eye)) / 192.0);
            receiver_weight = min(receiver_weight, distance_weight);
        }
    }
    const bool blocks_enabled = frame.map_environment_gain.w > 0.0;
    if (receiver_weight >= 1.0 && !blocks_enabled) {
        return receiver;
    }
    const float3 x = engine_column4(frame.model, 0).xyz;
    const float3 y = engine_column4(frame.model, 1).xyz;
    const float3 z = engine_column4(frame.model, 2).xyz;
    const float3 n = normalize(float3(dot(normal, x), dot(normal, y), dot(normal, z)));
    const float2 shifted = xy + params.depth_and_normal.z * n.xy / extent;
    const float2 height_uv = shifted * params.height_uv.xz + params.height_uv.yw;
    const float2 range_texel = map_sky_irradiance_height.SampleLevel(map_baked_sampler, height_uv, 0.0);
    const float2 height = lerp(params.height_ranges.xz, params.height_ranges.yw, range_texel);
    if (height.y <= height.x) {
        return receiver;
    }
    const bool inside = all(shifted >= 0.0) && all(shifted <= 1.0);
    const float above = inside ? saturate(7.0 * (source.z - height.y) / (height.y - height.x)) : 0.0;
    const float depth = saturate((source.z - height.x) / (height.y - height.x));
    float3 primary = 0.0;
    float3 secondary = 0.0;
    if (inside && blocks_enabled) {
        const uint2 index = uint2(floor(params.block_scale.zw * shifted));
        const float2 cell = params.block_scale.xy * shifted;
        const uint keys = all(index < uint2(params.block_scale.zw))
            ? map_sky_irradiance_indirection.Load(int3(index, 0)) : 0xffffffffu;
        const float slice = depth * 0.4375 + 0.03125;
        const uint first = keys & 65535u;
        const uint second = keys >> 16u;
        if (receiver_weight < 1.0 && first != 65535u) {
            const float2 block_uv = scene_sky_block_uv(first, cell, params.block_extent_distance.xy);
            primary = map_sky_irradiance_blocks.SampleLevel(map_baked_sampler, float3(block_uv, slice), 0.0);
        }
        if (second != 65535u && params.block_extent_distance.w > 0.0) {
            const float2 eye = engine_source_position(frame.camera_exposure.xyz).xy;
            const float fade = smoothstep(0.0, 1.0,
                (length(source.xy - eye) - params.block_extent_distance.z) / params.block_extent_distance.w);
            if (fade > 0.0) {
                const float2 block_uv = scene_sky_block_uv(second, cell, params.block_extent_distance.xy);
                const float3 block_color = map_sky_irradiance_blocks.SampleLevel(map_baked_sampler,
                    float3(block_uv, slice), 0.0);
                const float3 block_direction = map_sky_irradiance_blocks.SampleLevel(map_baked_sampler,
                    float3(block_uv, slice + 0.5), 0.0) * 2.0 - 1.0;
                const float squared = dot(block_direction, block_direction);
                const float directional = squared > 0.0 ? max(0.0, dot(n, block_direction) * rsqrt(squared)) : 0.0;
                secondary = block_color * (fade * directional);
            }
        }
    }
    // 第二组键也给接收端的漫反射项供光。
    const float3 receiver_block = secondary * ((1.0 - above) * receiver_weight * frame.map_environment_gain.y);
    if (receiver_weight >= 1.0) {
        return receiver + receiver_block;
    }
    if (above > 0.0 && params.depth_and_normal.w == 0.0) {
        return receiver + receiver_block * receiver_weight;
    }
    float4 a, b;
    scene_sky_svd_bands(params, shifted, height_uv, depth, a, b);
    const float2 edge = max(source.xy - params.bounds.zw, params.bounds.xy - source.xy);
    const float bound = saturate(max(edge.x, edge.y) / 512.0);
    a = lerp(a, params.boundary[0], bound);
    b = lerp(b, params.boundary[1], bound);
    const float3 dc = max(0.0, a.x * params.color[0].xyz + b.x * params.color[1].xyz + b.z * params.color[2].xyz)
        + primary + secondary * 3.544907808304;
    const float3 band_1 = a.y * params.color[0].xyz;
    const float3 band_2 = a.z * params.color[0].xyz + b.y * params.color[1].xyz + b.w * params.color[2].xyz;
    const float3 band_3 = a.w * params.color[0].xyz;
    const bool fallback_texture = above > 0.0 && params.depth_and_normal.w == 2.0;
    float3 fallback_dc = 0.0;
    if (fallback_texture) {
        fallback_dc = map_sky_irradiance_fallback_dc.SampleLevel(map_baked_sampler, height_uv, 0.0);
    }
    [unroll] for (uint channel = 0; channel < 3; ++channel) {
        float4 bands = float4(dc[channel], band_1[channel], band_2[channel], band_3[channel]);
        if (above > 0.0) {
            float4 fallback;
            if (fallback_texture) {
                // MP %10081–10108 / SP %9814–9841 取原 RGB 归一化一阶系数，并乘各自的 DC。
                const float3 relative = map_sky_irradiance_fallback_bands.SampleLevel(
                    map_baked_sampler, float3(height_uv, channel), 0.0).xyz;
                fallback = float4(fallback_dc[channel], relative * (1.154700517654419 * fallback_dc[channel]));
            } else {
                fallback = f16tof32(params.fallback[channel]) * float4(1.0, 2.0 / 3.0, 2.0 / 3.0, 2.0 / 3.0);
            }
            bands = lerp(bands, fallback, above);
        }
        sky[channel] = bands;
    }
    receiver_mix = receiver_weight;
    return receiver + receiver_block;
}
#endif
