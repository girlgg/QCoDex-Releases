struct WaterCoverageTile {
    float4 origin_size;
    uint mask_layer;
    uint height_layer;
    float height_scale;
    float padding;
    float2 height_uv;
    float2 wave_fade_distance;
    float2 optical_uv;
    uint optical_first;
    uint optical_count;
};
[[vk::binding(14, 0)]] StructuredBuffer<WaterCoverageTile> water_tiles;
[[vk::binding(15, 0)]] Texture2DArray<float> water_masks;
[[vk::binding(16, 0)]] Texture2DArray<float> water_heights;
struct WaterLayerPages {
    uint4 coverage, height, optical;
};
[[vk::binding(61, 0)]] ConstantBuffer<WaterLayerPages> water_layer_pages;

// Clamp within the original layer before moving to a page so filtering never reaches another original layer.
float water_layer_sample(Texture2DArray<float> image, float2 uv, uint layer, uint4 packing) {
    const uint per_page = packing.z * packing.w;
    if (per_page == 1) {
        return image.SampleLevel(environment_sampler, float3(uv, layer), 0.0);
    }
    const uint slot = layer % per_page;
    const float2 size = float2(packing.xy);
    const float2 texel = clamp(uv * size, 0.5, size - 0.5);
    const float2 origin = float2(slot % packing.z, slot / packing.z) * size;
    const float2 page_uv = (origin + texel) / (size * float2(packing.zw));
    return image.SampleLevel(environment_sampler, float3(page_uv, layer / per_page), 0.0);
}
struct WaterCoverageOutput {
    float4 position : SV_Position;
    [[vk::location(0)]] float2 uv : TEXCOORD0;
    [[vk::location(1)]] nointerpolation uint layer : TEXCOORD1;
    [[vk::location(2)]] float3 world_position : TEXCOORD2;
    [[vk::location(3)]] nointerpolation float2 optical_uv : TEXCOORD3;
    [[vk::location(4)]] nointerpolation uint optical_first : TEXCOORD4;
    [[vk::location(5)]] nointerpolation uint optical_count : TEXCOORD5;
    [[vk::location(6)]] nointerpolation uint tile_index : TEXCOORD6;
    [[vk::location(7)]] float2 source_xy : TEXCOORD7;
};
static const float2 water_corners[6] = {
        float2(0.0, 0.0), float2(1.0, 0.0), float2(1.0, 1.0),
        float2(0.0, 0.0), float2(1.0, 1.0), float2(0.0, 1.0)
};
WaterCoverageOutput water_vertex(WaterCoverageTile tile, uint instance, float2 corner, float height, float3 displacement) {
    const float3 source = tile.origin_size.xyz + float3(corner * tile.origin_size.w, height) + displacement;
    WaterCoverageOutput output;
    const float4 world = mul(frame.model, float4(source, 1.0));
    output.position = mul(frame.view_projection, world);
    output.world_position = world.xyz;
    output.optical_uv = tile.optical_uv;
    output.optical_first = tile.optical_first;
    output.optical_count = tile.optical_count;
    output.tile_index = instance;
    output.source_xy = tile.origin_size.xy + corner * tile.origin_size.w;
    output.uv = float2(corner.x, 1.0 - corner.y);
    output.layer = tile.mask_layer;
    return output;
}
WaterCoverageOutput vs_water_coverage(uint vertex : SV_VertexID, uint instance : SV_InstanceID) {
    return water_vertex(water_tiles[instance], instance, water_corners[vertex], 0.0, 0.0);
}
float2 water_grid_corner(uint vertex) {
    const uint cell = vertex / 6;
    return (float2(cell % 16, cell / 16) + water_corners[vertex % 6]) * (1.0 / 16.0);
}
float water_tile_height(WaterCoverageTile tile, float2 corner) {
    if (tile.height_scale == 0.0) {
        return 0.0;
    }
    const float2 uv = float2(corner.x, 1.0 - corner.y) * tile.height_uv.x + tile.height_uv.y;
    return water_layer_sample(water_heights, uv, tile.height_layer, water_layer_pages.height) * tile.height_scale;
}
WaterCoverageOutput vs_water_height_coverage(uint vertex : SV_VertexID, uint instance : SV_InstanceID) {
    const WaterCoverageTile tile = water_tiles[instance];
    const float2 corner = water_grid_corner(vertex);
    return water_vertex(tile, instance, corner, water_tile_height(tile, corner), 0.0);
}
float4 fs_water_coverage(WaterCoverageOutput input) : SV_Target0 {
    const float coverage = water_layer_sample(water_masks, input.uv, input.layer, water_layer_pages.coverage);
    if (coverage <= 128.0 / 255.0) {
        discard;
    }
    // Geometry inspection uses a fixed color to reveal the authored coverage.
    return float4(0.13, 0.31, 0.46, 1.0);
}

[[vk::binding(36, 0)]] Texture2D<float4> water_opaque_color;
struct WaterOpticalLayer {
    float3 extinction;
    uint mask_layer;
    float3 scattering;
    float phase;
    float4 surface_response;
    uint wave_first;
    uint wave_count;
    float smoothness;
    uint moving_normal;
    float4 smoothness_distance_curve;
};
[[vk::binding(38, 0)]] StructuredBuffer<WaterOpticalLayer> water_optical_layers;
[[vk::binding(39, 0)]] Texture2DArray<float> water_optical_masks;

struct WaterWave {
    float4 number_amplitude_speed_strength;
    float4 direction_phase;
};
struct WaterWaveFrame {
    float4 source_time;
};
[[vk::binding(51, 0)]] StructuredBuffer<WaterWave> water_waves;
[[vk::binding(52, 0)]] ConstantBuffer<WaterWaveFrame> water_wave_frame;

float3 water_wave_displacement(WaterCoverageTile tile, float2 corner) {
    if (tile.wave_fade_distance.y <= 0.0) {
        return 0.0;
    }
    const float3 eye_delta = frame.camera_exposure.xyz - engine_column4(frame.model, 3).xyz;
    const float3 model_x = engine_column4(frame.model, 0).xyz;
    const float3 model_y = engine_column4(frame.model, 1).xyz;
    const float3 model_z = engine_column4(frame.model, 2).xyz;
    const float3 source_eye = float3(dot(eye_delta, model_x), dot(eye_delta, model_y), dot(eye_delta, model_z)) /
        float3(dot(model_x, model_x), dot(model_y, model_y), dot(model_z, model_z));
    const float2 source_xy = tile.origin_size.xy + corner * tile.origin_size.w;
    const float distance = length(float3(source_xy - source_eye.xy, source_eye.z));
    const float distance_weight = saturate((tile.wave_fade_distance.y - distance) /
        (tile.wave_fade_distance.y - tile.wave_fade_distance.x));
    const float2 uv = float2(corner.x, 1.0 - corner.y) * tile.optical_uv.x + tile.optical_uv.y;
    float3 result = 0.0;
    for (uint i = 0; i < tile.optical_count; ++i) {
        const WaterOpticalLayer layer = water_optical_layers[tile.optical_first + i];
        if (!layer.wave_count) {
            continue;
        }
        const float weight = water_layer_sample(water_optical_masks, uv, layer.mask_layer, water_layer_pages.optical);
        for (uint j = 0; j < layer.wave_count; ++j) {
            const WaterWave wave = water_waves[layer.wave_first + j];
            const float4 parameters = wave.number_amplitude_speed_strength;
            const float angle = dot(wave.direction_phase.xy, source_xy) * parameters.x -
                parameters.z * water_wave_frame.source_time.x - wave.direction_phase.z;
            float sine_value, cosine_value;
            sincos(angle, sine_value, cosine_value);
            result += weight * parameters.y *
                float3(wave.direction_phase.xy * (parameters.w * cosine_value), sine_value);
        }
    }
    return result * distance_weight;
}
WaterCoverageOutput vs_water_wave_coverage(uint vertex : SV_VertexID, uint instance : SV_InstanceID) {
    const WaterCoverageTile tile = water_tiles[instance];
    const float2 corner = water_grid_corner(vertex);
    return water_vertex(tile, instance, corner, 0.0, water_wave_displacement(tile, corner));
}
WaterCoverageOutput vs_water_wave_height_coverage(uint vertex : SV_VertexID, uint instance : SV_InstanceID) {
    const WaterCoverageTile tile = water_tiles[instance];
    const float2 corner = water_grid_corner(vertex);
    return water_vertex(tile, instance, corner, water_tile_height(tile, corner), water_wave_displacement(tile, corner));
}

struct WaterReflectionLevels {
    uint4 levels[16];
};
[[vk::binding(49, 0)]] StructuredBuffer<float2> scene_depth_bounds;
[[vk::binding(50, 0)]] ConstantBuffer<WaterReflectionLevels> water_reflection_levels;
[[vk::binding(53, 0)]] Texture2D<float4> water_environment_brdf;
[[vk::binding(54, 0)]] Texture3D<float> water_hg_phase;

struct WaterFlowTile {
    float2 constant_rg;
    uint layer;
    uint kind;
};
struct WaterMovingNormalLayer {
    float4 uv_velocity;
    float4 frequency_speed;
    float flow_mip_floor;
    float slope_scale;
    uint normal_layer;
    uint padding;
};
struct WaterMovingNormalFrame {
    float4 frame;
    float4 source_time;
};
[[vk::binding(55, 0)]] Texture2DArray<float2> water_flow_images;
[[vk::binding(56, 0)]] Texture2DArray<float4> water_moving_normal_images;
[[vk::binding(57, 0)]] StructuredBuffer<WaterFlowTile> water_flow_tiles;
[[vk::binding(58, 0)]] StructuredBuffer<WaterMovingNormalLayer> water_moving_normal_layers;
[[vk::binding(59, 0)]] ConstantBuffer<WaterMovingNormalFrame> water_moving_normal_frame;
[[vk::binding(60, 0)]] SamplerState water_moving_normal_sampler;

float2 water_flow_velocity(WaterFlowTile tile, float2 uv, float mip) {
    const float2 rg = tile.kind == 2 ? tile.constant_rg :
        water_flow_images.SampleLevel(environment_sampler, float3(uv, tile.layer), mip);
    return (rg * 2.0 - 1.0) * water_moving_normal_frame.frame.x;
}

// FF25 两侧 PS 按原四个采样格中心求流向，并在流向坐标中平移 G/A 法线。
float2 water_moving_slope(WaterFlowTile tile, WaterMovingNormalLayer layer, float2 uv, float2 source_xy,
    float2 flow_uv, float flow_mip_shift, float base_speed) {
    const float2 grid = uv * layer.frequency_speed.z;
    const float2 weight = abs(frac(grid) * 2.0 - 1.0);
    const float2 position = source_xy * layer.frequency_speed.x;
    const float cell_mip = max(0.0, layer.flow_mip_floor - flow_mip_shift);
    const float strength = max(base_speed * layer.uv_velocity.z + layer.uv_velocity.w, 0.0);
    float2 slope = 0.0;
    [unroll]
    for (uint index = 0; index < 4; ++index) {
        const float2 offset = float2(index & 1, index >> 1);
        const float2 center = floor(grid + offset * 0.5) + (1.0 - offset) * 0.5;
        const float2 coords = center * (layer.frequency_speed.w * flow_uv.x) + flow_uv.y;
        const float2 velocity = water_flow_velocity(tile, coords, cell_mip);
        const float speed = length(velocity);
        const float2 direction = speed > 0.0 ? velocity / speed : 0.0;
        const float2 across = float2(direction.y, -direction.x);
        const float time_offset = speed * layer.frequency_speed.x * layer.frequency_speed.y *
            water_moving_normal_frame.source_time.x;
        const float2 normal_uv = float2(dot(across, position), dot(direction, position) - time_offset) *
            layer.uv_velocity.xy;
        const float2 ga = water_moving_normal_images.Sample(water_moving_normal_sampler,
            float3(normal_uv, layer.normal_layer)).ga;
        const float2 local_slope = float2(ga.x + ga.y - 1.0, ga.x - ga.y) * layer.slope_scale;
        const float2 cell_weight = lerp(1.0 - weight, weight, offset);
        slope += (across * local_slope.x + direction * local_slope.y) * layer.uv_velocity.xy *
            (cell_weight.x * cell_weight.y);
    }
    return slope * strength;
}

bool clip_water_reflection(float4 start, float4 slope, out float distance) {
    const float depths[6] = {
        start.w + start.x, start.w - start.x, start.w + start.y, start.w - start.y, start.z, start.w - start.z
    };
    const float gradients[6] = {
        slope.w + slope.x, slope.w - slope.x, slope.w + slope.y, slope.w - slope.y, slope.z, slope.w - slope.z
    };
    distance = asfloat(0x7f7fffffu);
    for (uint plane = 0; plane < 6; ++plane) {
        if (gradients[plane] < 0.0) {
            distance = min(distance, -depths[plane] / gradients[plane]);
        }
    }
    return distance > 0.0 && distance < asfloat(0x7f7fffffu);
}

float2 projected_water_pixel(float4 clip, float2 extent) {
    return (clip.xy / clip.w * float2(0.5, -0.5) + 0.5) * extent;
}

float water_ray_cell_exit(float2 pixel, float2 direction, uint2 cell, float cell_size) {
    const float2 boundary = (float2(cell) + float2(direction >= 0.0)) * cell_size;
    const float2 delta = boundary - pixel;
    const float2 exits = float2(direction.x == 0.0 ? 2.0 : delta.x / direction.x,
        direction.y == 0.0 ? 2.0 : delta.y / direction.y);
    return min(exits.x, exits.y);
}

bool water_reflection_hit(float3 start, float3 direction, out float2 hit_pixel) {
    const float3 forward = engine_camera_forward();
    const float4 clip_start = mul(frame.view_projection, float4(start, 1));
    const float4 clip_direction = mul(frame.view_projection, float4(direction, 0));
    float travel;
    hit_pixel = 0.0;
    if (!clip_water_reflection(clip_start, clip_direction, travel)) {
        return false;
    }
    const float4 clip_end = clip_start + clip_direction * travel;
    const float start_depth = dot(start - frame.camera_exposure.xyz, forward);
    const float end_depth = start_depth + dot(direction, forward) * travel;
    if (min(start_depth, end_depth) <= 0.0 || min(clip_start.w, clip_end.w) <= 0.0) {
        return false;
    }

    const float2 extent = float2(water_reflection_levels.levels[0].xy);
    const float2 first = projected_water_pixel(clip_start, extent);
    const float2 span = projected_water_pixel(clip_end, extent) - first;
    const float extent_max = max(abs(span.x), abs(span.y));
    if (extent_max < 1.0) {
        return false;
    }
    const float advance = 0.001 / extent_max;
    const float reciprocal_start = 1.0 / start_depth;
    const float reciprocal_end = 1.0 / end_depth;
    if (any(first < 0.0) || any(first >= extent)) {
        return false;
    }
    float cursor = water_ray_cell_exit(first, span, uint2(first), 1.0) + advance;
    uint level = 0;
    for (uint step_index = 0; step_index < 128 && cursor < 1.0; ++step_index) {
        const float2 pixel = first + cursor * span;
        if (any(pixel < 0.0) || any(pixel >= extent)) {
            return false;
        }
        const float cell_extent = float(1u << level);
        const uint2 cell = uint2(pixel / cell_extent);
        const uint4 description = water_reflection_levels.levels[level];
        const float2 bounds = scene_depth_bounds[description.z + cell.y * description.x + cell.x];
        const float exit = min(1.0, cursor + water_ray_cell_exit(pixel, span, cell, cell_extent));
        const float2 segment = rcp(lerp(reciprocal_start, reciprocal_end, float2(cursor, exit)));
        const float nearest = min(segment.x, segment.y);
        const float farthest = max(segment.x, segment.y);
        if (nearest <= bounds.y && farthest >= bounds.x) {
            if (level != 0) {
                --level;
                continue;
            }
            hit_pixel = pixel;
            return true;
        }
        level = min(level + 1, water_reflection_levels.levels[0].w - 1);
        cursor = exit + advance;
    }
    return false;
}

/** @brief 水体的单视线光学参考，使用水前色深和作者分层消光图。
 * @note 零各向异性采用均匀介质和已选方向光积分。入射遮挡、间接光和水面反射依赖独立输入。
 */
/** @brief Evaluate the authored smoothness curve of the water surface before secondary optical layers. */
float water_base_smoothness(WaterOpticalLayer layer, float source_view_depth) {
    const float4 curve = layer.smoothness_distance_curve;
    if (curve.z == 0.0) {
        return layer.smoothness;
    }
    const float x = saturate(curve.x * source_view_depth + curve.y);
    return (1.0 + curve.z * x / (curve.w - 1.0 + x * (2.0 - curve.w))) * layer.smoothness;
}

float4 shade_water_depth(WaterCoverageOutput input,
    uint sample_index, float3 surface_normal, bool reflect_scene, bool environment_brdf, bool sample_hg,
    bool moving_normals = false) {
    const float2 uv = EvaluateAttributeAtSample(input.uv, sample_index);
    const float coverage = water_layer_sample(water_masks, uv, input.layer, water_layer_pages.coverage);
    if (coverage <= 128.0 / 255.0 || input.optical_count == 0u) {
        discard;
    }
    // 原水面阶段按样本运行。每个样本仅与同位置的不透明样本比较深度。
    const uint2 pixel = uint2(input.position.xy);
    const uint2 shape = engine_sample_grid_shape(frame.light_count.z);
    const uint2 sample_cell = uint2(sample_index % shape.x, sample_index / shape.x);
    const float depth_before_water = engine_scene_sample_depth.Load(int3(pixel * shape + sample_cell, 0)).r;
    const float3 from_eye = EvaluateAttributeAtSample(input.world_position, sample_index) - frame.camera_exposure.xyz;
    const float view_distance = dot(from_eye, engine_camera_forward());
    if (view_distance <= 0.0 || depth_before_water <= view_distance) {
        discard;
    }

    const float units_per_display = 1.0 / length(engine_column4(frame.model, 0).xyz);
    const float2 optical_uv = uv * input.optical_uv.x + input.optical_uv.y;
    float3 extinction = 0.0;
    float3 scattering = 0.0;
    float phase = 0.0;
    float4 surface_response = 0.0;
    bool supported_response = true;
    bool supported_smoothness = true;
    float smoothness = 0.0;
    float motion_fade = 0.0;
    float base_speed = 0.0;
    float mip_shift = 0.0;
    float base_mip = 0.0;
    float2 motion_slope = 0.0;
    WaterFlowTile flow_tile = (WaterFlowTile)0;
    if (moving_normals) {
        flow_tile = water_flow_tiles[input.tile_index];
        const float4 motion_frame = water_moving_normal_frame.frame;
        motion_fade = saturate((motion_frame.z - view_distance * units_per_display) / (motion_frame.z - motion_frame.y));
        if (flow_tile.kind != 0u && motion_fade > 0.0) {
            uint flow_width, flow_height, flow_layers;
            water_flow_images.GetDimensions(flow_width, flow_height, flow_layers);
            mip_shift = float(firstbithigh(int(motion_frame.w)) - firstbitlow(int(flow_width)));
            const float2 dx = ddx_coarse(input.uv) * motion_frame.w;
            const float2 dy = ddy_coarse(input.uv) * motion_frame.w;
            base_mip = max(0.0, max(0.0, 0.5 * log2(max(dot(dx, dx), dot(dy, dy)))) - mip_shift);
            base_speed = length(water_flow_velocity(flow_tile, optical_uv, base_mip));
        }
    }
    for (uint index = 0u; index < input.optical_count; ++index) {
        const WaterOpticalLayer layer = water_optical_layers[input.optical_first + index];
        const float weight = water_layer_sample(
            water_optical_masks, optical_uv, layer.mask_layer, water_layer_pages.optical);
        extinction += layer.extinction * weight;
        scattering += layer.scattering * weight;
        phase += layer.phase * weight;
        if (moving_normals && flow_tile.kind != 0u && motion_fade > 0.0 &&
            layer.moving_normal != 0xffffffffu && weight > 0.0) {
            const WaterMovingNormalLayer moving = water_moving_normal_layers[layer.moving_normal];
            motion_slope += water_moving_slope(flow_tile, moving, uv, input.source_xy,
                input.optical_uv, mip_shift, base_speed) * weight;
        }
        if (reflect_scene && weight > 0.0) {
            supported_response = supported_response && layer.surface_response.w >= 0.0;
            // 原水面在每层混色之后以半精度保存当前累积。
            surface_response = f16tof32(f32tof16(surface_response + layer.surface_response * weight));
            if (environment_brdf) {
                supported_smoothness = supported_smoothness && layer.smoothness >= 0.0;
                const float authored_smoothness = water_base_smoothness(layer, view_distance * units_per_display);
                // 原水面按光学行累加，在每一行写回半精度。
                smoothness = f16tof32(f32tof16(smoothness + authored_smoothness * weight));
            }
        }
    }

    // FF24、FF25 MP 和 SP 均对消光乘 0.01，并限制散射积分的分母。
    const float3 sigma = extinction * 0.01;
    const bool unbounded = depth_before_water == asfloat(0x7f7fffffu);
    float3 transmission;
    if (unbounded) {
        // 场景没有可见水底时，取均匀介质积分的无限距离极限。
        transmission = step(sigma, 0.0);
    } else {
        const float water_length =
            (depth_before_water - view_distance) * length(from_eye) / view_distance * units_per_display;
        transmission = exp(-sigma * water_length);
    }

    const float3 view_ray = normalize(from_eye);
    float3 incident_radiance = 0.0;
    if (sample_hg || phase == 0.0) {
        for (uint index = 0u; index < frame.light_count.x; ++index) {
            const LightGpu light = lights[index];
            if (light.source.w > 0.5) {
                continue;
            }
            // 未带原表的旧来源只保留此前零各向异性的 1/(4*pi) 路径。
            float angular_weight = 0.25;
            if (sample_hg) {
                // FF24 %7161–7170，FF25 MP %11062–11071 与 SP %11024–11033。
                const float direction_sign = phase > 0.0 ? 1.0 : -1.0;
                const float cosine = dot(normalize(light.source.xyz), view_ray);
                const float3 coordinates = float3(direction_sign * 0.5 * cosine + 0.4921875,
                    0.07176496833562851, abs(phase) - 0.03125);
                angular_weight = water_hg_phase.SampleLevel(environment_sampler, coordinates, 0.0) * 3.141592653589793;
            }
            incident_radiance += light.radiance.rgb * angular_weight;
        }
    }
    const float3 in_scattered = (scattering * 0.01) * incident_radiance *
        (1.0 - transmission) / max(sigma, 0.00006103515625);
    const float4 behind = water_opaque_color.Load(int3(pixel, 0));
    const float alpha = unbounded ? max(behind.a, 1.0 - min(transmission.r, min(transmission.g, transmission.b))) : behind.a;
    float3 color = behind.rgb * transmission + in_scattered;
    if (reflect_scene && supported_response && surface_response.w > 0.0) {
        const float normal_squared = dot(surface_normal, surface_normal);
        float3 normal = surface_normal * rsqrt(max(normal_squared, 1e-30));
        if (moving_normals && motion_fade > 0.0 && flow_tile.kind != 0u) {
            const float3 source_x = normalize(engine_column4(frame.model, 0).xyz);
            const float3 source_y = normalize(engine_column4(frame.model, 1).xyz);
            const float3 source_z = normalize(engine_column4(frame.model, 2).xyz);
            normal = normalize(normal * (dot(normal, source_z) >= 0.0 ? 1.0 : -1.0) +
                (source_x * motion_slope.x + source_y * motion_slope.y) * motion_fade);
        }
        float2 reflected_pixel;
        if (normal_squared > 0.0 && water_reflection_hit(from_eye + frame.camera_exposure.xyz,
                reflect(view_ray, normal), reflected_pixel)) {
            const float tinted = saturate(surface_response.w - 0.1) * (1.0 / 0.9);
            float3 specular = saturate(tinted * surface_response.rgb + min(surface_response.w, 0.1));
            if (environment_brdf && supported_smoothness) {
                // FF24 t33.2 与 FF25 t35.2 均以 N·V 和平滑度在原 64×64 图的纹素中心范围采样。
                const float normal_view = saturate(abs(dot(normal, view_ray)));
                const float2 brdf_uv = float2(normal_view, saturate(smoothness)) * (63.0 / 64.0) + (0.5 / 64.0);
                const float2 terms = water_environment_brdf.SampleLevel(environment_sampler, brdf_uv, 0.0).ba;
                specular = saturate(terms.x * specular + terms.y);
            }
            const float reflected = max(specular.r, max(specular.g, specular.b));
            const float4 hit = water_opaque_color.Load(int3(int2(reflected_pixel), 0));
            color = color * (1.0 - reflected) + hit.rgb * specular;
        }
    }
    return float4(color, alpha);
}

float4 fs_water_depth_transmission(WaterCoverageOutput input, uint sample_index : SV_SampleIndex) : SV_Target0 {
    return shade_water_depth(input, sample_index, 0.0, false, false, false);
}

float4 fs_water_depth_reflection(WaterCoverageOutput input, uint sample_index : SV_SampleIndex) : SV_Target0 {
    // 与实际高度瓦片使用同一个插值几何位置，保持边缘样本的原始覆盖。
    const float3 normal = cross(ddx_coarse(input.world_position), ddy_coarse(input.world_position));
    return shade_water_depth(input, sample_index, normal, true, false, false);
}

float4 fs_water_depth_reflection_brdf(WaterCoverageOutput input, uint sample_index : SV_SampleIndex) : SV_Target0 {
    const float3 normal = cross(ddx_coarse(input.world_position), ddy_coarse(input.world_position));
    return shade_water_depth(input, sample_index, normal, true, true, false);
}

float4 fs_water_depth_transmission_hg(WaterCoverageOutput input, uint sample_index : SV_SampleIndex) : SV_Target0 {
    return shade_water_depth(input, sample_index, 0.0, false, false, true);
}

float4 fs_water_depth_reflection_hg(WaterCoverageOutput input, uint sample_index : SV_SampleIndex) : SV_Target0 {
    const float3 normal = cross(ddx_coarse(input.world_position), ddy_coarse(input.world_position));
    return shade_water_depth(input, sample_index, normal, true, false, true);
}

float4 fs_water_depth_reflection_brdf_hg(WaterCoverageOutput input, uint sample_index : SV_SampleIndex) : SV_Target0 {
    const float3 normal = cross(ddx_coarse(input.world_position), ddy_coarse(input.world_position));
    return shade_water_depth(input, sample_index, normal, true, true, true);
}

float4 fs_water_depth_reflection_flow(WaterCoverageOutput input, uint sample_index : SV_SampleIndex) : SV_Target0 {
    const float3 normal = cross(ddx_coarse(input.world_position), ddy_coarse(input.world_position));
    return shade_water_depth(input, sample_index, normal, true, false, false, true);
}

float4 fs_water_depth_reflection_brdf_flow(WaterCoverageOutput input, uint sample_index : SV_SampleIndex) : SV_Target0 {
    const float3 normal = cross(ddx_coarse(input.world_position), ddy_coarse(input.world_position));
    return shade_water_depth(input, sample_index, normal, true, true, false, true);
}

float4 fs_water_depth_reflection_hg_flow(WaterCoverageOutput input, uint sample_index : SV_SampleIndex) : SV_Target0 {
    const float3 normal = cross(ddx_coarse(input.world_position), ddy_coarse(input.world_position));
    return shade_water_depth(input, sample_index, normal, true, false, true, true);
}

float4 fs_water_depth_reflection_brdf_hg_flow(WaterCoverageOutput input, uint sample_index : SV_SampleIndex) : SV_Target0 {
    const float3 normal = cross(ddx_coarse(input.world_position), ddy_coarse(input.world_position));
    return shade_water_depth(input, sample_index, normal, true, true, true, true);
}
