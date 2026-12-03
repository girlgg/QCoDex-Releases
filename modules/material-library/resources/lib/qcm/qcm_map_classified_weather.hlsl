float2 qcm_weather_projection_plane(float3 source, uint plane) {
    if (plane == 0u) {
        return source.yz;
    }
    if (plane == 1u) {
        return float2(-source.x, source.z);
    }
    return source.xy;
}

float qcm_weather_mask_load(uint3 mask, int2 texel) {
    const uint2 xy = uint2(clamp(texel, 0, int2(mask.yz) - 1));
    const uint address = mask.x + xy.y * mask.y + xy.x;
    const uint word = engine_map_classified_mask_word(address & ~3u);
    return float((word >> (8u * (address & 3u))) & 255u) / 255.0;
}

float qcm_weather_projection_red(float2 local_uv, float4 transform, uint3 mask, float border) {
    const float2 uv = (local_uv - transform.zw) * transform.xy;
    if (mask.y == 0u || any(uv < 0.0) || any(uv > 1.0)) {
        return border;
    }
    const float2 texel = uv * float2(mask.yz) - 0.5;
    const int2 base = int2(floor(texel));
    const float2 f = frac(texel);
    const float a = lerp(qcm_weather_mask_load(mask, base),
        qcm_weather_mask_load(mask, base + int2(1, 0)), f.x);
    const float b = lerp(qcm_weather_mask_load(mask, base + int2(0, 1)),
        qcm_weather_mask_load(mask, base + int2(1, 1)), f.x);
    return lerp(a, b, f.y);
}

float qcm_weather_depth_texel(int2 texel, uint edge, uint cascade) {
    const int2 xy = clamp(texel, 0, int(edge) - 1);
    return engine_map_classified_depth_load(xy, cascade);
}

float qcm_weather_depth_compare(float2 texel, uint edge, uint cascade, float reference) {
    const float2 grid = texel - 0.5;
    const int2 base = int2(floor(grid));
    const float2 f = frac(grid);
    const float a = lerp(float(reference > qcm_weather_depth_texel(base, edge, cascade)),
        float(reference > qcm_weather_depth_texel(base + int2(1, 0), edge, cascade)), f.x);
    const float b = lerp(float(reference > qcm_weather_depth_texel(base + int2(0, 1), edge, cascade)),
        float(reference > qcm_weather_depth_texel(base + int2(1, 1), edge, cascade)), f.x);
    return lerp(a, b, f.y);
}

// FF25 MP/SP cs_weather_hash_grid_compute_no_3d: the closest region page compares the top of the cell.
bool qcm_weather_cell_exposed(float3 center, float step, float2 eye) {
    const uint edge = engine_map_classified_counts().y;
    if (edge == 0u || step >= 16.0) {
        return true;
    }
    const float4 depth_mapping = engine_map_classified_depth_mapping();
    const float texel_step = engine_map_classified_depth_cascade_steps().x;
    const float2 origin = floor(eye / texel_step) * texel_step;
    const float2 texel = (center.xy - origin) / texel_step + 0.5 * float(edge);
    const float height = (center.z + 0.5 * step - depth_mapping.x) * depth_mapping.y;
    if (any(texel < 0.0) || any(texel > float(edge)) || height < 0.0 || height > 1.0) {
        return true;
    }
    return qcm_weather_depth_compare(texel, edge, 0u, height + 1.0 / 65535.0) > 0.0;
}

// PS6E91 %3320–%3514 / PS010AC7 %3309–%3497. S1 reads point-clamped depths,
// and S0 compares before interpolation. The default CB3[271].w radius is 24 source units.
float qcm_weather_pixel_exposed(float3 position, float normal_z, float random, bool slope_blend) {
    const uint4 counts = engine_map_classified_counts();
    const uint edge = counts.y;
    const float4 mapping = engine_map_classified_depth_mapping();
    const float height = (position.z - mapping.x) * mapping.y;
    if (counts.w == 0u || height < 0.0 || height > 1.0) {
        return 1.0;
    }
    const float2 eye = engine_source_position(frame.camera_exposure.xyz).xy;
    const float4 steps = engine_map_classified_depth_cascade_steps();
    uint cascade = counts.w;
    float2 center = 0.0;
    float radius = 0.0;
    [loop]
    for (uint layer = 0u; layer < counts.w; ++layer) {
        const float step = steps[layer];
        const float2 origin = floor(eye / step) * step;
        const float2 delta = (position.xy - origin) / step;
        if (all(abs(delta) < 0.5 * float(edge))) {
            cascade = layer;
            center = delta + 0.5 * float(edge);
            radius = 24.0 / step;
        }
    }
    if (cascade == counts.w) {
        return 1.0;
    }

    const float reference = height + 1.0 / 65535.0;
    const float angle = random * 1.5707963267948966;
    const float2 axis = float2(cos(angle), sin(angle));
    const float2 perpendicular = float2(-axis.y, axis.x);
    const float depth_a = qcm_weather_depth_texel(int2(floor(center + radius * axis)), edge, cascade);
    const float depth_b = qcm_weather_depth_texel(int2(floor(center - radius * axis)), edge, cascade);
    const float depth_c = qcm_weather_depth_texel(int2(floor(center + radius * perpendicular)), edge, cascade);
    const float depth_d = qcm_weather_depth_texel(int2(floor(center - radius * perpendicular)), edge, cascade);
    const float visible_a = float(reference >= depth_a);
    const float visible_count = visible_a + float(reference >= depth_b) +
        float(reference >= depth_c) + float(reference >= depth_d);
    if (visible_count == 0.0 || visible_count == 4.0) {
        return visible_count * 0.25;
    }

    const float center_visibility = slope_blend ? qcm_weather_depth_compare(center, edge, cascade, reference) : 0.0;
    const float edge_weight = saturate((normal_z - 0.342) * 6.3291144);
    if (max(max(depth_a, depth_b), max(depth_c, depth_d)) - height < mapping.y * 48.0) {
        return slope_blend ? lerp(center_visibility, 1.0, edge_weight) : 1.0;
    }
    const float2 gradient = (depth_a - depth_b) * axis + (depth_c - depth_d) * perpendicular;
    const float magnitude = length(gradient);
    if (magnitude < 0.001) {
        return slope_blend ? center_visibility : visible_a;
    }

    const float2 direction = gradient * (radius / magnitude);
    float visibility = center_visibility;
    [loop]
    for (uint tap = slope_blend ? 1u : 0u; tap < 4u; ++tap) {
        // The original subtracts a nonnegative fraction before clamping to the tap's quarter.
        const float offset = float(tap) * 0.25;
        visibility += qcm_weather_depth_compare(center + offset * direction, edge, cascade, reference);
    }
    const float filtered = sqrt(visibility * 0.25);
    return slope_blend ? lerp(center_visibility, filtered, edge_weight) : filtered;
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

// Evaluate the original first selected signed key directly, without a frame-delayed hash cache.
float qcm_weather_classified_amount(float3 center, float step, float2 eye, float default_amount) {
    const uint count = engine_map_classified_counts().x;
    if (count == 0u) {
        return default_amount;
    }
    const bool exposed = qcm_weather_cell_exposed(center, step, eye);
    float available = 1.0;
    float priority_coverage = 0.0;
    float priority = 255.0;
    float covered = 0.0;
    float amount = 0.0;
    [loop]
    for (uint index = 0; index < count; ++index) {
        const EngineClassifiedWeatherVolume volume = engine_map_classified_volume(index);
        const float3 relative = center - volume.center.xyz;
        const float3 local_position = float3(dot(relative, volume.x.xyz), dot(relative, volume.y.xyz),
            dot(relative, volume.z.xyz));
        const float3 inside = float3(volume.x.w, volume.y.w, volume.z.w) - abs(local_position);
        if (any(inside <= 0.0)) {
            continue;
        }
        if (volume.projection.w < priority) {
            available -= priority_coverage;
            priority_coverage = 0.0;
            priority = volume.projection.w;
        }
        const float edge = volume.projection.x;
        const float fade = saturate(min(inside.x, inside.y) * edge + (edge == 0.0 ? 1.0 : 0.0));
        const float weight = min(available, fade * fade * (3.0 - 2.0 * fade));
        priority_coverage = max(priority_coverage, weight);
        covered += weight;
        if (exposed) {
            const float2 local_uv = 0.5 + local_position.xy * float2(0.5, -0.5) / float2(volume.x.w, volume.y.w);
            if (volume.projection.z != 0.0) {
                const float reduction = qcm_weather_projection_red(
                    local_uv, volume.transform, volume.mask.xyz, volume.projection.y);
                amount += saturate(volume.center.w - reduction) * weight;
            } else if (volume.second_projection.y != 0.0 && engine_map_classified_secondary_projection()) {
                // MP %374 / SP %373: bit 0x10 selects the second R channel for slot 25.
                amount += qcm_weather_projection_red(
                    local_uv, volume.second_transform, volume.second_mask.xyz, volume.second_projection.x) * weight;
            }
        }
        if (available <= 0.0) {
            break;
        }
    }
    const float classified = saturate(saturate(amount / max(1.0, covered)) + saturate(1.0 - covered) * default_amount);
    return round(classified * 255.0) / 255.0;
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
        const float3 delta = position - eye;
        const float lod = round(clamp(0.5 * log2(dot(delta, delta)) - 8.0, 1.0, 8.0));
        const float step = 4.0 * exp2(lod);
        const float3 grid = position / step - 0.5;
        const float3 jitter = float3(random, frac(random + 0.7548776865), frac(random + 0.5698403120));
        const float3 cell = floor(grid) + float3(frac(grid) >= jitter);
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
