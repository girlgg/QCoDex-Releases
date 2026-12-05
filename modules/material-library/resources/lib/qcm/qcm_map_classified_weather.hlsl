// requires: qcm_map_weather_depth, qcm_map_weather_projection

float2 qcm_weather_projection_plane(float3 source, uint plane) {
    if (plane == 0u) {
        return source.yz;
    }
    if (plane == 1u) {
        return float2(-source.x, source.z);
    }
    return source.xy;
}

// FF25 3D weather compute hashes the low and high words of the selected signed 18/18/18-bit cell key.
uint qcm_weather_cell_hash(uint key) {
    key = key + 2127912214u + (key << 12u);
    key = key ^ 3345072700u ^ (key >> 19u);
    key = key + 374761393u + (key << 5u);
    key = (key + 3550635116u) ^ (key << 9u);
    return key + 4251993797u + (key << 3u);
}

uint qcm_weather_sparse_texel(float3 cell, uint4 scale_and_address, uint3 size, uint stride) {
    const float3 uv = frac(cell * asfloat(scale_and_address.xyz));
    const uint3 texel = min(uint3(uv * float3(size)), size - 1u);
    return scale_and_address.w + ((texel.z * size.y + texel.y) * size.x + texel.x) * stride;
}

// This program consumes the native classified byte and its valid bit. The lower layer has its own consumer.
float2 qcm_weather_sparse_classified(uint selector, float3 position, float random) {
    // SP 087fa632/087fa649 publish the original reciprocal and cell step for selectors 1 to 6.
    const float steps[6] = {112.0, 96.0, 80.0, 64.0, 48.0, 32.0};
    const float step = steps[selector - 1u];
    const float inv_step = rcp(step);
    const float2 xy = position.xy + 131072.0;
    const float z = position.z + 4096.0;
    if (any(xy < 0.0) || any(xy >= 262144.0) || z < 0.0) {
        return 0.0;
    }
    float2 tile = floor(xy / 8192.0);
    const float3 grid = float3(xy - tile * 8192.0, z) * inv_step;
    const float3 phase = frac(grid);
    const float3 dither = float3(random, frac(random + 0.7548776865), frac(random + 0.5698403120));
    float3 cell = floor(grid) + float3(phase * phase * (3.0 - 2.0 * phase) >= dither);
    // SP %572–%573 truncate the grid size before the two cell bounds checks.
    if (any(cell.xy >= floor(8192.0 * inv_step))) {
        const float2 next_position = tile * 8192.0 + (cell.xy + 0.5) * step;
        tile = floor(next_position / 8192.0);
        cell.xy = floor((next_position - tile * 8192.0) * inv_step);
        cell.z = floor((cell.z + 0.5) * (step * inv_step));
    }
    const uint slot = min(uint(tile.x) * 32u + uint(tile.y), 1023u);
    const uint table_row = engine_map_classified_sparse_word(4u + slot * 4u);
    if (table_row == 0u) {
        return 0.0;
    }

    const float3 center = cell + 0.5;
    const uint index_address = qcm_weather_sparse_texel(center, engine_map_classified_sparse_record(table_row),
        engine_map_classified_sparse_record(table_row + 16u).xyz, 4u);
    const uint packed_index = engine_map_classified_sparse_word(index_address);
    const uint3 displacement = uint3(packed_index, packed_index >> 10u, packed_index >> 20u) & 1023u;
    const uint lookup_address = qcm_weather_sparse_texel(center + float3(displacement),
        engine_map_classified_sparse_record(table_row + 32u),
        engine_map_classified_sparse_record(table_row + 48u).xyz, 8u);
    const uint key = engine_map_classified_sparse_word(lookup_address) - 0x3f800000u;
    const uint word = engine_map_classified_sparse_word(lookup_address + 4u) - 0x3f800000u;
    const uint3 key_bytes = uint3(key, key >> 8u, key >> 16u) & 255u;
    if (any(key_bytes != (uint3(cell) & 255u)) || (word & 0x04000000u) == 0u) {
        return 0.0;
    }
    return float2(float((word >> 16u) & 255u) / 255.0, 1.0);
}

/** @brief 从原 Source40 噪声选择三维天气格的第一个有符号键。 */
float3 qcm_weather_select_cell(float3 position, float3 eye, float random, out float lod, out float step) {
    const float3 delta = position - eye;
    lod = round(clamp(0.5 * log2(dot(delta, delta)) - 8.0, 1.0, 8.0));
    step = 4.0 * exp2(lod);
    const float3 grid = position / step - 0.5;
    const float3 jitter = float3(random, frac(random + 0.7548776865), frac(random + 0.5698403120));
    return floor(grid) + float3(frac(grid) >= jitter);
}

/** @brief 原区域按优先级组记录覆盖上限，并累计本格所有区域的权重。 */
struct qcm_WeatherRegionMix {
    float available, priority_coverage, priority, covered;
};

float qcm_weather_region_weight(EngineClassifiedWeatherVolume volume, float3 center,
    inout qcm_WeatherRegionMix mix, out float2 local_uv) {
    const float3 relative = center - volume.center.xyz;
    const float3 local_position = float3(dot(relative, volume.x.xyz), dot(relative, volume.y.xyz),
        dot(relative, volume.z.xyz));
    const float3 inside = float3(volume.x.w, volume.y.w, volume.z.w) - abs(local_position);
    local_uv = 0.0;
    if (any(inside <= 0.0)) {
        return 0.0;
    }
    if (volume.projection.w < mix.priority) {
        mix.available -= mix.priority_coverage;
        mix.priority_coverage = 0.0;
        mix.priority = volume.projection.w;
    }
    const float edge = volume.projection.x;
    const float fade = saturate(min(inside.x, inside.y) * edge + (edge == 0.0 ? 1.0 : 0.0));
    const float weight = min(mix.available, fade * fade * (3.0 - 2.0 * fade));
    mix.priority_coverage = max(mix.priority_coverage, weight);
    mix.covered += weight;
    local_uv = 0.5 + local_position.xy * float2(0.5, -0.5) / float2(volume.x.w, volume.y.w);
    return weight;
}

float qcm_weather_pack_region_amount(float amount, float covered, float default_amount) {
    const float combined = saturate(saturate(amount / max(1.0, covered)) + saturate(1.0 - covered) * default_amount);
    return round(combined * 255.0) / 255.0;
}

/** @brief 重放已选有符号区域键中供 FF25 SP PS010AC7 使用的积水字节。 */
float qcm_weather_spatial_puddles(Surface surface, float3 position, uint count, float default_amount) {
    const float3 eye = engine_source_position(frame.camera_exposure.xyz);
    const float random = engine_map_classified_weather_noise(uint2(surface.fragment_position.xy));
    float lod, step;
    const float3 cell = qcm_weather_select_cell(position, eye, random, lod, step);
    const float3 center = (cell + 0.5) * step;
    const bool exposed = qcm_weather_cell_exposed(center, step, eye.xy);
    qcm_WeatherRegionMix mix = {1.0, 0.0, 255.0, 0.0};
    float amount = 0.0;
    [loop]
    for (uint index = 0u; index < count; ++index) {
        const EngineClassifiedWeatherVolume volume = engine_map_classified_volume(index);
        float2 local_uv;
        const float weight = qcm_weather_region_weight(volume, center, mix, local_uv);
        if (exposed && weight > 0.0) {
            float projected = 1.0;
            if (volume.puddle.z != 0.0) {
                projected = qcm_weather_projection_channel(
                    local_uv, volume.transform, volume.puddle_mask.xyz, volume.puddle.y);
            }
            amount += volume.puddle.x * projected * weight;
        }
        if (mix.available <= 0.0) {
            break;
        }
    }
    return qcm_weather_pack_region_amount(amount, mix.covered, default_amount);
}

// Evaluate the original first selected signed key directly, without a frame-delayed hash cache.
float qcm_weather_classified_amount(float3 center, float step, float2 eye, float default_amount) {
    const uint count = engine_map_classified_counts().x;
    if (count == 0u) {
        return default_amount;
    }
    const bool exposed = qcm_weather_cell_exposed(center, step, eye);
    qcm_WeatherRegionMix mix = {1.0, 0.0, 255.0, 0.0};
    float amount = 0.0;
    [loop]
    for (uint index = 0; index < count; ++index) {
        const EngineClassifiedWeatherVolume volume = engine_map_classified_volume(index);
        float2 local_uv;
        const float weight = qcm_weather_region_weight(volume, center, mix, local_uv);
        if (exposed && weight > 0.0) {
            if (volume.projection.z != 0.0) {
                const float reduction = qcm_weather_projection_channel(
                    local_uv, volume.transform, volume.mask.xyz, volume.projection.y);
                amount += saturate(volume.center.w - reduction) * weight;
            } else if (volume.second_projection.y != 0.0 && engine_map_classified_secondary_projection()) {
                // MP %374 / SP %373: bit 0x10 selects the second R channel for slot 25.
                amount += qcm_weather_projection_channel(
                    local_uv, volume.second_transform, volume.second_mask.xyz, volume.second_projection.x) * weight;
            }
        }
        if (mix.available <= 0.0) {
            break;
        }
    }
    return qcm_weather_pack_region_amount(amount, mix.covered, default_amount);
}
// FF25 slot 25. The texture-controlled R85 path requires its native R74 projection source.
void qcm_apply_classified_weather(Surface s, uint4 prefix, uint base_layer_word, uint depth_filter,
    inout SurfaceLitAttributes material) {
    const uint surface_type = (prefix.w >> 12u) & 15u;
    const float4 layer = engine_map_classified_weather_row(0);
    const float cutoff = 1.0 / 255.0;
    const float3 position = engine_source_position(s.world_position);
    const float3 position_dx = engine_map_classified_weather_dx(position);
    const float3 position_dy = engine_map_classified_weather_dy(position);
    if (!material.material_valid || (prefix.z & 512u) == 0u || surface_type < 1u || surface_type > 10u ||
        (base_layer_word & 0x00800400u) == 0x00800400u) {
        return;
    }
    // PS6E91 的槽 25 循环不读取 CB3[649].z。PS010AC7 仍需要原材质累计高度。
    if (layer.w != 0.0 && depth_filter != 2u) {
        return;
    }
    const float random = engine_map_classified_weather_noise(uint2(s.fragment_position.xy));
    const uint sparse_selector = engine_map_classified_sparse_word(0u);
    float weather_amount = layer.x;
    float2 sparse = 0.0;
    if (engine_map_classified_counts().x != 0u || sparse_selector != 0u) {
        const float3 eye = engine_source_position(frame.camera_exposure.xyz);
        float lod, step;
        const float3 cell = qcm_weather_select_cell(position, eye, random, lod, step);
        const float3 center = (cell + 0.5) * step;
        weather_amount = qcm_weather_classified_amount(center, step, eye.xy, layer.x);
        if (sparse_selector != 0u) {
            const uint3 key = asuint(int3(cell)) & 0x3ffffu;
            const uint key_low = key.x | (key.y << 18u);
            const uint key_high = (key.y >> 14u) | (key.z << 4u) | (uint(lod) << 22u);
            const uint mixed = qcm_weather_cell_hash(key_low) ^ qcm_weather_cell_hash(key_high);
            sparse = qcm_weather_sparse_classified(sparse_selector, center, float(mixed >> 16u) / 65535.0);
        }
    }
    if (lerp(weather_amount, sparse.x, sparse.y) < cutoff) {
        return;
    }

    // PS6E91 %4290–%4347，PS010AC7 %4255–%4297。原指数的输入是已折叠的基础 AO。
    const uint row = 4u + 2u * (surface_type - 1u);
    const float4 surface = engine_map_classified_weather_row(row);
    const float4 local = engine_map_classified_weather_row(row + 1u);
    const float3 source_x = normalize(engine_column4(frame.model, 0).xyz);
    const float3 source_y = normalize(engine_column4(frame.model, 1).xyz);
    const float3 source_z = normalize(engine_column4(frame.model, 2).xyz);
    const float3 geometric = normalize(s.world_normal);
    const float3 normal = float3(dot(geometric, source_x), dot(geometric, source_y), dot(geometric, source_z));
    if (depth_filter != 0u) {
        const float face_normal_z = dot(s.raw_world_normal, source_z) * (s.front_facing ? 1.0 : -1.0);
        weather_amount *= qcm_weather_pixel_exposed(position, face_normal_z, random, depth_filter == 2u);
    }
    // Native B[10] selects the sparse classified byte after the ordinary per-pixel occlusion factor.
    weather_amount = lerp(weather_amount, sparse.x, sparse.y);
    if (weather_amount < cutoff) {
        return;
    }
    const float slope = saturate(normal.z + surface.x);
    const float base_occlusion = saturate(material.occlusion + local.z);
    const float exponent_origin = 1065292416.0;
    const float occlusion_weight = saturate(asfloat(int((float(asint(base_occlusion)) - exponent_origin) *
        surface.y + exponent_origin)));
    const float combined = weather_amount * saturate(slope * (saturate(surface.z + surface.w) +
        saturate(local.x + local.y) * occlusion_weight));
    if (combined < cutoff) {
        return;
    }

    // PS6E91 %3244–%3288：原法线四次方分布选择三个投影平面。槽 25 的 UV 扰动次数为零。
    const float threshold = 0.2 * random + 0.4;
    const float3 squared = normal * normal;
    const float3 axes = squared * squared;
    const float address = threshold * (axes.x + axes.y + axes.z);
    const uint plane = address <= axes.x ? 0u : (address <= axes.x + axes.y ? 1u : 2u);
    const float2 uv = qcm_weather_projection_plane(position, plane) * layer.y;
    const float2 dx = qcm_weather_projection_plane(position_dx, plane) * layer.y;
    const float2 dy = qcm_weather_projection_plane(position_dy, plane) * layer.y;
    const float coverage = engine_map_classified_weather_sample(2u, uv, dx, dy).r;
    const float half_width = max(0.5 * layer.z * saturate(1.0 - abs(2.0 * combined - 1.0)), 4.0 / 255.0);
    const float low = saturate(1.0 - combined - half_width);
    const float high = saturate(1.0 - combined + half_width);
    const float t = saturate((coverage - low) / (high - low));
    const float4 ramps = engine_map_classified_weather_row(3);
    const float weight = saturate(t * t * (3.0 - 2.0 * t) * ramps.x + ramps.y);
    if (weight < cutoff) {
        return;
    }

    const float4 channels = engine_map_classified_weather_row(1);
    const float4 sampling = engine_map_classified_weather_row(2);
    const float4 colour = engine_map_classified_weather_sample(0u, uv, dx, dy);
    const float reflectance = colour.a * channels.x + channels.y;
    const float metallic = saturate(reflectance - 0.1) / 0.9;
    const float3 diffuse = saturate(saturate(1.0 - metallic) * colour.rgb);
    const float3 f0 = saturate(metallic * colour.rgb + min(reflectance, 0.1));
    material.diffuse_override = float4(lerp(surface_lit_diffuse(material), diffuse, weight), 1.0);
    material.f0_override = float4(lerp(surface_lit_f0(material), f0, weight), 1.0);
    const float4 surface_map = engine_map_classified_weather_sample(1u, uv, dx, dy);
    const float2 oct = float2(surface_map.g + surface_map.a - 1.0, surface_map.g - surface_map.a) * sampling.x;
    const float3 local_normal = normalize(float3(oct, 1.0 - abs(oct.x) - abs(oct.y)));
    const float facing = abs(local_normal.z);
    float3 projected = float3(normal.x + local_normal.x, normal.y + local_normal.y, normal.z * facing);
    if (plane == 0u) {
        projected = float3(normal.x * facing, normal.y + local_normal.x, normal.z + local_normal.y);
    } else if (plane == 1u) {
        projected = float3(normal.x - local_normal.x, normal.y * facing, normal.z + local_normal.y);
    }
    const float3 mapped = normalize(projected.x * source_x + projected.y * source_y + projected.z * source_z);
    material.normal = normalize(lerp(material.normal, mapped, weight));
    material.occlusion = lerp(material.occlusion, surface_map.b, weight);
    material.smoothness = lerp(material.smoothness, surface_map.r * channels.z + channels.w, weight);
    float3 emission = 0.0;
    if (sampling.w != 0.0) {
        const float3 sample_value = engine_map_classified_weather_sample(3u, uv, dx, dy).rgb;
        emission = (sampling.z != 0.0 ? sample_value : sample_value.ggg) * sampling.y;
    }
    material.emissive = lerp(material.emissive, emission, weight);
}
