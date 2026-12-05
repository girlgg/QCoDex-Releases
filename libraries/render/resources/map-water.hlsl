struct WaterCoverageTile {
    float4 origin_size;
    uint mask_layer;
    uint height_layer;
    float height_scale;
    float height_delta;
    float2 height_uv;
    float2 wave_fade_distance;
    float2 optical_uv;
    uint optical_first;
    uint optical_count;
    float2 depth_scale_bias;
    uint depth_layer;
    uint depth_type;
    float2 wave_depth_scale_bias;
    uint wave_depth_layer;
    uint wave_depth_type;
    uint2 wave_shore_range;
    float thin_film_depth_extent;
    uint thin_film_depth_type;
    float2 thin_film_depth_scale_bias;
    uint thin_film_depth_layer, thin_film_depth_padding;
};
[[vk::binding(14, 0)]] StructuredBuffer<WaterCoverageTile> water_tiles;
[[vk::binding(15, 0)]] Texture2DArray<float> water_masks;
[[vk::binding(16, 0)]] Texture2DArray<float> water_heights;
[[vk::binding(97, 0)]] Texture2DArray<float> water_primary_depth;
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

float water_depth_value(Texture2DArray<float> image,
    uint depth_type,
    uint layer,
    float2 scale_bias,
    float2 uv,
    float base_lod,
    float extent) {
    if (depth_type == 0u) {
        return 0.0;
    }
    float red = 0.0;
    if (depth_type == 1u) {
        uint width, height, layers;
        image.GetDimensions(width, height, layers);
        const float lod = max(base_lod - float(firstbithigh(int(extent)) - firstbitlow(int(width))), 0.0);
        red = image.SampleLevel(environment_sampler, float3(uv, layer), lod);
    }
    return red * scale_bias.x + scale_bias.y;
}

#ifdef QCODEX_WATER_WAVE_DEPTH
float water_wave_depth_sample(uint atlas, uint layer, float2 scale_bias, float2 uv, float base_lod, float extent);
#endif
#ifdef QCODEX_WATER_THIN_FILM
[[vk::binding(QCODEX_WATER_THIN_FILM_LUT, 0)]] Texture2D<float4> water_thin_film_lut;
float water_thin_film_depth_sample(uint atlas, uint layer, float2 scale_bias, float2 uv, float lod, float extent);
float water_thin_film_mask_sample(uint atlas, float3 uv, SamplerState repeating_sampler);
#endif
#if defined(QCODEX_WATER_LOCAL_FOAM) || defined(QCODEX_WATER_THIN_FILM)
[[vk::binding(102, 0)]] SamplerState water_local_repeat;
#endif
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
    [[vk::location(8)]] float3 height_normal : TEXCOORD8;
    [[vk::location(9)]] float foam_srgb : TEXCOORD9;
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
    output.height_normal = 0.0;
    output.foam_srgb = 0.0;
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

// cs_water_tile_process_verts 在原块 UV 向 +X/+Y 各偏移一个 WaterSystem 基准纹素，再写八面体顶点法线。
float3 water_height_vertex_normal(WaterCoverageTile tile, float2 corner, float height) {
    if (tile.height_delta == 0.0) {
        return 0.0;
    }
    const float step = tile.height_delta;
    const float2 adjacent = float2(water_tile_height(tile, corner + float2(step, 0.0)),
        water_tile_height(tile, corner + float2(0.0, step)));
    const float3 normal = float3(height - adjacent, step * tile.origin_size.w);
    const float2 oct = normal.xy / dot(abs(normal), float3(1.0, 1.0, 1.0));
    // 原顶点记录写 round(127 * oct + 127)，VS 以 UNORM8 重建方向。
    float2 decoded = round(oct * 127.0 + 127.0) * (2.0 / 255.0) - 1.0;
    const float z = 1.0 - abs(decoded.x) - abs(decoded.y);
    decoded -= sign(decoded) * max(-z, 0.0);
    return mul((float3x3)frame.model, float3(decoded, z));
}

WaterCoverageOutput vs_water_height_coverage_normals(uint vertex : SV_VertexID, uint instance : SV_InstanceID) {
    const WaterCoverageTile tile = water_tiles[instance];
    const float2 corner = water_grid_corner(vertex);
    const float height = water_tile_height(tile, corner);
    WaterCoverageOutput output = water_vertex(tile, instance, corner, height, 0.0);
    output.height_normal = water_height_vertex_normal(tile, corner, height);
    return output;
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
    float4 vertex_foam;
    float4 foam_response;
    float4 foam_sampling;
    uint foam_color_layer;
    uint foam_flags;
    uint local_foam;
    float wave_depth_scale;
    float2 wave_distance;
    uint thin_film_atlas, thin_film_layer;
    float4 thin_film_sampling;
};
[[vk::binding(38, 0)]] StructuredBuffer<WaterOpticalLayer> water_optical_layers;
[[vk::binding(39, 0)]] Texture2DArray<float> water_optical_masks;
[[vk::binding(84, 0)]] Texture2DArray<float4> water_foam_colors;

struct WaterWave {
    float4 number_amplitude_speed_strength;
    float4 direction_phase;
};
struct WaterWaveFrame {
    float4 source_time;
    float4 shore_scale_bias;
};
[[vk::binding(51, 0)]] StructuredBuffer<WaterWave> water_waves;
[[vk::binding(52, 0)]] ConstantBuffer<WaterWaveFrame> water_wave_frame;
#ifdef QCODEX_WATER_WAVE_SHORE
[[vk::binding(95, 0)]] StructuredBuffer<float4> water_wave_shore;

// The native vertex program attenuates waves using the nearest point on the tile's authored shoreline.
float water_shore_wave_weight(uint2 range, float2 source_xy) {
    if (range.y == 0u) {
        return 1.0;
    }
    float nearest = 1.0e12;
    for (uint i = 0; i < range.y; ++i) {
        const float4 segment = water_wave_shore[range.x + i];
        const float2 direction = segment.zw - segment.xy;
        const float2 relative = source_xy - segment.xy;
        const float length_squared = dot(direction, direction);
        const float fraction = length_squared > 0.0 ? saturate(dot(relative, direction) / length_squared) : 0.0;
        const float2 delta = relative - fraction * direction;
        nearest = min(nearest, dot(delta, delta));
    }
    return saturate(sqrt(nearest) * water_wave_frame.shore_scale_bias.x + water_wave_frame.shore_scale_bias.y);
}
#endif

// 原顶点程序在相位窗口两侧读取原剖面宽度并计算两个平滑响应。
float water_foam_wave_window(float angle, float2 widths) {
    const float phase = frac((angle - 1.570796326794897) * 0.159154943091895);
    const float2 inverse_width = select(widths > 0.0, 1.0 / max(widths, 0.001), 0.0);
    const float2 t = saturate(float2(phase, 1.0 - phase) * inverse_width);
    const float2 shaped = t * t * (3.0 - 2.0 * t);
    return saturate(2.0 - shaped.x - shaped.y);
}

float3 water_wave_displacement(WaterCoverageTile tile, float2 corner, out float foam_srgb) {
    foam_srgb = 0.0;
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
    const float2 uv = float2(corner.x, 1.0 - corner.y) * tile.optical_uv.x + tile.optical_uv.y;
    const float extent = water_wave_frame.source_time.z;
    const float base_lod = max(log2(extent * (1.0 / 16.0)), 0.0);
#ifdef QCODEX_WATER_WAVE_SHORE
    const float shore_weight = water_shore_wave_weight(tile.wave_shore_range, source_xy);
#else
    const float shore_weight = 1.0;
#endif
    float depth = 0.0;
    if (tile.wave_depth_type == 0u) {
        depth = water_depth_value(water_primary_depth, tile.depth_type, tile.depth_layer, tile.depth_scale_bias,
            uv, base_lod, extent);
    } else if (tile.wave_depth_type == 1u) {
        depth = tile.wave_depth_scale_bias.y;
    }
#ifdef QCODEX_WATER_WAVE_DEPTH
    else if (tile.wave_depth_type >= 3u) {
        depth = water_wave_depth_sample(tile.wave_depth_type - 3u, tile.wave_depth_layer, tile.wave_depth_scale_bias,
            uv, base_lod, extent);
    }
#endif
    float3 result = 0.0;
    float foam = 0.0;
    for (uint i = 0; i < tile.optical_count; ++i) {
        const WaterOpticalLayer layer = water_optical_layers[tile.optical_first + i];
        const bool use_foam = water_wave_frame.source_time.y != 0.0 && (layer.foam_flags & 1u) != 0u;
        if (!layer.wave_count && !use_foam) {
            continue;
        }
        const float weight = water_layer_sample(water_optical_masks, uv, layer.mask_layer, water_layer_pages.optical);
        const float2 range = layer.wave_distance.y > 0.0 ? layer.wave_distance : tile.wave_fade_distance;
        const float distance_weight = saturate((range.y - distance) / (range.y - range.x));
        const float amplitude_scale = distance_weight * shore_weight *
            ((layer.foam_flags & 2u) != 0u ? saturate(1.0 - weight) : 1.0);
        // 原顶点只对垂直波高乘浅水响应，水平位移保留波形方向。
        const float vertical = layer.wave_depth_scale > 0.0 ? saturate(depth * layer.wave_depth_scale) : 1.0;
        float deformation = 0.0;
        float crest = 0.0;
        for (uint j = 0; j < layer.wave_count; ++j) {
            const WaterWave wave = water_waves[layer.wave_first + j];
            const float4 parameters = wave.number_amplitude_speed_strength;
            const float angle = dot(wave.direction_phase.xy, source_xy) * parameters.x -
                parameters.z * water_wave_frame.source_time.x - wave.direction_phase.z;
            float sine_value, cosine_value;
            sincos(angle, sine_value, cosine_value);
            result += weight * parameters.y * amplitude_scale *
                float3(wave.direction_phase.xy * (parameters.w * cosine_value), sine_value * vertical);
            if (use_foam) {
                // 使用普通视图的波幅计算每个原波的水平雅可比矩阵行列式。
                const float q = sine_value * parameters.y * amplitude_scale * parameters.x * parameters.w;
                const float2 direction = wave.direction_phase.xy;
                const float cross_term = direction.x * direction.y * q;
                const float2 diagonal = 1.0 - direction * direction * q;
                deformation += diagonal.x * diagonal.y - cross_term * cross_term;
                crest += water_foam_wave_window(angle, layer.vertex_foam.zw);
            }
        }
        if (use_foam) {
            const float2 average = layer.wave_count == 0u ? 1.0 : float2(deformation, crest) / float(layer.wave_count);
            const float affine = (1.0 - average.x) * layer.vertex_foam.x + layer.vertex_foam.y;
            const float response = (layer.foam_flags & 4u) != 0u ? saturate(affine) : affine;
            foam += amplitude_scale * weight * average.y * response;
        }
    }
    // 原计算写截断的 sRGB 字节。插值发生在片段阶段解码之前。
    const float encoded = foam <= 0.0031308 ? 12.92 * foam : 1.055 * pow(foam, 1.0 / 2.4) - 0.055;
    foam_srgb = floor(clamp(encoded * 255.0, 0.0, 255.0)) * (1.0 / 255.0);
    return result;
}
WaterCoverageOutput vs_water_wave_coverage(uint vertex : SV_VertexID, uint instance : SV_InstanceID) {
    const WaterCoverageTile tile = water_tiles[instance];
    const float2 corner = water_grid_corner(vertex);
    float foam;
    const float3 displacement = water_wave_displacement(tile, corner, foam);
    WaterCoverageOutput output = water_vertex(tile, instance, corner, 0.0, displacement);
    output.foam_srgb = foam;
    return output;
}
WaterCoverageOutput vs_water_wave_height_coverage(uint vertex : SV_VertexID, uint instance : SV_InstanceID) {
    const WaterCoverageTile tile = water_tiles[instance];
    const float2 corner = water_grid_corner(vertex);
    float foam;
    const float3 displacement = water_wave_displacement(tile, corner, foam);
    WaterCoverageOutput output = water_vertex(tile, instance, corner, water_tile_height(tile, corner), displacement);
    output.foam_srgb = foam;
    return output;
}

WaterCoverageOutput vs_water_wave_height_coverage_normals(uint vertex : SV_VertexID, uint instance : SV_InstanceID) {
    const WaterCoverageTile tile = water_tiles[instance];
    const float2 corner = water_grid_corner(vertex);
    const float height = water_tile_height(tile, corner);
    float foam;
    const float3 displacement = water_wave_displacement(tile, corner, foam);
    WaterCoverageOutput output = water_vertex(tile, instance, corner, height, displacement);
    output.foam_srgb = foam;
    if (tile.wave_fade_distance.y == 0.0) {
        output.height_normal = water_height_vertex_normal(tile, corner, height);
    }
    return output;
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

#ifdef QCODEX_WATER_LOCAL_FOAM
struct WaterLocalFoamProfile {
    float4 base_alpha;
    float4 coverage_scale_bias;
    float4 coordinates;
    float4 phase;
    float4 response;
    float2 drive;
    float remap_width;
    float constant_mask;
    float3 constant_direction;
    uint direction_layer;
    uint mask_layer;
    uint mask_atlas;
    uint detail_atlas;
    uint detail_layer;
    float4 detail_sampling;
    float4 detail_response;
};
struct WaterLocalFoamFrame {
    float source_time;
    float extent;
    float flow_scale;
    float padding;
};
[[vk::binding(94, 0)]] Texture2D<float> water_local_phase;
[[vk::binding(96, 0)]] Texture2DArray<float4> water_local_direction;
[[vk::binding(98, 0)]] Texture2DArray<float2> water_local_flow;
[[vk::binding(99, 0)]] StructuredBuffer<WaterLocalFoamProfile> water_local_profiles;
[[vk::binding(100, 0)]] StructuredBuffer<WaterFlowTile> water_local_tiles;
[[vk::binding(101, 0)]] ConstantBuffer<WaterLocalFoamFrame> water_local_frame;

float2 water_local_source_xy(float3 position, float units_per_display) {
    const float3 from_origin = position - engine_column4(frame.model, 3).xyz;
    return float2(dot(from_origin, engine_column4(frame.model, 0).xyz),
        dot(from_origin, engine_column4(frame.model, 1).xyz)) * (units_per_display * units_per_display);
}

// 原水面块采样以基准方形纹理计算 LOD，并扣掉当前绑图宽度造成的 mip 差。
float water_local_lod(float base_lod, uint width) {
    return max(base_lod - float(firstbithigh(int(water_local_frame.extent)) - firstbitlow(int(width))), 0.0);
}

float water_local_red(WaterLocalFoamProfile profile, float2 uv) {
    if (profile.mask_layer == 0xffffffffu) {
        return profile.constant_mask;
    }
    return water_local_sample_mask(profile.mask_atlas, float3(uv, profile.mask_layer), water_local_repeat);
}

float2 water_local_variant(float cell, float2 uv) {
    const float3 noise = frac(sin(cell * float3(127.1, 269.5, 113.5)) * 43758.546875);
    const float angle = noise.x * 6.283185482025146;
    float sine, cosine;
    sincos(angle, sine, cosine);
    return float2(cosine * uv.x - sine * uv.y, sine * uv.x + cosine * uv.y) + noise.yz;
}

float water_local_red_phased(WaterLocalFoamProfile profile, float2 uv, float phase) {
    if (profile.phase.w <= 0.0 || profile.mask_layer == 0xffffffffu) {
        return water_local_red(profile, uv);
    }
    const float local_phase = phase * profile.phase.w * 0.5;
    const float2 slices = float2(local_phase + 0.5, local_phase);
    const float2 cell = floor(slices) * 2.0 + float2(0.0, 1.0);
    const float2 fraction = frac(slices);
    const float2 band = 2.0 * min(fraction, 1.0 - fraction);
    return band.x * water_local_red(profile, water_local_variant(cell.x, uv)) +
        band.y * water_local_red(profile, water_local_variant(cell.y, uv));
}

struct WaterLocalFoamResponse {
    float weight;
    float2 detail_slope;
    float2 detail_smoothness;
    float angular_response;
};

#ifdef QCODEX_WATER_FOAM_DETAIL
// FF25 MP %1688–1701、SP %1457–1470。原边沿形状直接在浮点编码上近似幂运算。
float water_foam_edge_power(float value, float exponent) {
    const float bias = 1065292416.0;
    return asfloat(int(max(0.0, (float(asint(value)) - bias) * exponent + bias)));
}
#endif

// FF24 PS8 %539、%861、%1353、%1472–1473，FF25 MP %995、%1745–1746 及 SP %900、%1514–1515。
// 顶点泡沫只进入基础覆盖。原程序与动态泡沫支路合并后再做宽度重映射。
WaterLocalFoamResponse water_local_foam_response(WaterLocalFoamProfile profile, WaterCoverageTile tile,
    WaterFlowTile flow_tile, float vertex_foam, float2 tile_xy, float2 source_xy, float2 optical_uv,
    float base_lod, float distance_to_eye, float detail_fade) {
    WaterLocalFoamResponse result = (WaterLocalFoamResponse)0;
    result.angular_response = 1.0;
    float depth = 0.0;
    if (profile.coverage_scale_bias.x != 0.0) {
        depth = water_depth_value(water_primary_depth, tile.depth_type, tile.depth_layer, tile.depth_scale_bias,
            optical_uv, base_lod, water_local_frame.extent);
    }
    const float3 ends = float3(5000.0, 10000.0, 20000.0);
    const float3 fade = saturate((ends - distance_to_eye) / (ends * 0.15));
    const float3 bands = profile.base_alpha.yzw * fade;
    const float base_alpha = max(max(0.0, profile.base_alpha.x), max(bands.x, max(bands.y, bands.z)));
    const float base = max(vertex_foam, saturate(depth * profile.coverage_scale_bias.x + profile.coverage_scale_bias.y)) +
        saturate(base_alpha * profile.coverage_scale_bias.z + profile.coverage_scale_bias.w);

    float2 flow = 0.0;
    if (profile.drive.x != 0.0 || profile.phase.x * profile.response.x != 0.0) {
        float2 rg = flow_tile.constant_rg;
        if (flow_tile.kind == 1u) {
            uint width, height, layers;
            water_local_flow.GetDimensions(width, height, layers);
            rg = water_local_flow.SampleLevel(environment_sampler, float3(optical_uv, flow_tile.layer),
                water_local_lod(base_lod, width));
        }
        flow = (rg * 2.0 - 1.0) * water_local_frame.flow_scale;
    }
    const float drive = max(length(flow) * profile.drive.x + profile.drive.y, 0.0) * profile.response.y;
    float weight = 0.0;
    if (saturate(drive + profile.response.z) * base >= 1.0 / 255.0) {
        const float2 position = lerp(tile_xy, source_xy, profile.coordinates.z);
        float2 displacement = 0.0;
        if (profile.phase.x != 0.0) {
            const float3 direction = profile.direction_layer == 0xffffffffu ? profile.constant_direction :
                water_local_direction.Sample(water_local_repeat,
                    float3(position * profile.coordinates.y, profile.direction_layer)).rgb;
            const float2 coarse = (direction.rg * 2.0 - 1.0) * (profile.phase.x * profile.coordinates.w * direction.b);
            displacement = lerp(coarse, flow, profile.response.x) * profile.phase.x;
        }
        const float phase = water_local_phase.SampleLevel(water_local_repeat, source_xy * 0.0012062726309522986, 0.0);
        const float time = water_local_frame.source_time + profile.phase.x * phase;
        const float half_period = 0.5 * profile.phase.y;
        const float2 clocks = float2(time, time + half_period);
        const float2 wrap = clocks - trunc(clocks * profile.phase.z) * profile.phase.y;
        const float mix_weight = saturate(abs(half_period - wrap.x) * (2.0 * profile.phase.z));
        const float2 previous_uv = (position - displacement * wrap.x) * profile.coordinates.x;
        const float2 next_uv = (position - displacement * wrap.y) * profile.coordinates.x;
        const float previous = water_local_red_phased(profile, previous_uv, phase);
        const float next = water_local_red_phased(profile, next_uv, phase);
        const float animation = saturate(lerp(previous, next, mix_weight) * drive + profile.response.z);
        weight = animation * base;
#ifdef QCODEX_WATER_FOAM_DETAIL
        if (profile.detail_layer != 0xffffffffu && animation > 0.0 && detail_fade > 0.0) {
            // FF25 MP %1643–1727、SP %1412–1496。细节读取两个未经随机旋转的主相位。
            const float2 scale = profile.detail_sampling.xy;
            const float4 a = water_local_sample_detail(profile.detail_atlas,
                float3(previous_uv * scale, profile.detail_layer), water_local_repeat);
            const float4 b = water_local_sample_detail(profile.detail_atlas,
                float3(next_uv * scale, profile.detail_layer), water_local_repeat);
            const float2 raw = lerp(a, b, mix_weight).rg;
            const float raw_alpha = lerp(a.a, b.a, mix_weight);
            const float threshold = 1.0 - animation;
            const float width = profile.detail_sampling.z;
            const float exponent = profile.detail_sampling.w;
            const float lo = saturate(threshold - water_foam_edge_power(animation, exponent) * width);
            const float hi = saturate(threshold + water_foam_edge_power(threshold, exponent) * width);
            const float inverse_width = asfloat(2129859010 - asint(hi - lo));
            const float edge = saturate((raw.r - lo) * inverse_width);
            const float amount = edge * detail_fade * profile.detail_response.w * animation;
            // MP %1720–1741 / SP %1489–1510。B 从中性值按细节和主动画覆盖插值。
            result.angular_response = lerp(1.0, lerp(a.b, b.b, mix_weight), amount);
            const float2 slope = float2(raw.g + raw_alpha - 1.0, raw.g - raw_alpha);
            result.detail_slope = slope * scale * profile.detail_response.z * amount;
            const float2 decoded = saturate(float2(a.r, b.r) * profile.detail_response.x + profile.detail_response.y);
            result.detail_smoothness = float2(lerp(decoded.x, decoded.y, mix_weight), amount);
        }
#endif
    }
    if (profile.remap_width >= 0.0) {
        const float center = base * (1.0 + profile.remap_width);
        const float lo = saturate(1.0 - center);
        const float hi = saturate(1.0 + 2.0 * profile.remap_width - center);
        const float t = hi > lo ? saturate((weight - lo) / (hi - lo)) : float(weight > lo);
        weight = t * t * (3.0 - 2.0 * t);
    }
    result.weight = weight;
    return result;
}
#endif

#ifdef QCODEX_WATER_THIN_FILM
float3 water_film_delta(float2 film, float angle, float3 f0) {
    if (film.y == 0.0) {
        return 0.0;
    }
    const float3 dye = water_thin_film_lut.SampleLevel(environment_sampler,
        float2(film.x, film.x > 0.0 ? angle : 0.0), 0.0).rgb;
    return (4.0 * film.y) * f0 * (1.0 - f0) * (dye - 0.5);
}
#endif

#ifdef QCODEX_WATER_DIRECT_LIGHT
// MP %9841–9847 / SP %9355–9361，以原浮点编码近似五次幂。
float water_direct_pow5(float value) {
    return saturate(asfloat(int(max(0.0, float(asint(max(value, 0.0))) * 5.0 - 4261169664.0))));
}

// FF24 %5715–5742，近似平方根按原正浮点编码计算。
float water_center_half_distribution(float normal_view, float normal_light, float normal_half, float roughness) {
    const float alpha = max(roughness, 0.01);
    const float alpha2 = alpha * alpha;
    const float alpha4 = alpha2 * alpha2;
    const float one_minus_alpha4 = 1.0 - alpha4;
    const float nh2 = normal_half * normal_half;
    const float v = normal_view * normal_view * one_minus_alpha4 + alpha4;
    const float l = normal_light * normal_light * one_minus_alpha4 + alpha4;
    const float visibility_view = asfloat((asint(v) >> 1) + 532487669) + normal_view;
    const float visibility_light = asfloat((asint(l) >> 1) + 532487669) + normal_light;
    const float distribution = 1.0 - nh2 + alpha4 * nh2;
    return (1.0390625 * alpha4) / (distribution * distribution * visibility_view * visibility_light);
}

#ifdef QCODEX_WATER_SUN_MOMENTS
[[vk::binding(QCODEX_WATER_SUN_MOMENTS, 0)]] Texture2DArray<float4> water_sun_moments;

// FF24 水面 PS %4698–%4726、%4889–%4952。量化后退化的矩分布由原点深度处理。
float water_moment_visibility(float4 packed, float receiver, float point_visibility) {
    const float a = packed.x - 0.5;
    const float c = packed.z - 0.5;
    float4 m = float4(mad(1.7320507764816284, c, a * -0.3333333432674408),
        mad(0.125, packed.y, packed.w),
        mad(1.299038052558899, c, a * -0.75),
        mad(-0.125, packed.y, packed.w));
    m = lerp(m, float4(0.0, 0.63, 0.0, 0.36), 0.00006);
    const float z = 1.0 - 2.0 * receiver;
    const float inverse_variance = rcp(max(1e-7, m.y - m.x * m.x));
    const float cov23 = m.z - m.y * m.x;
    const float delta = z - m.x;
    const float determinant = m.w - m.y * m.y - cov23 * cov23 * inverse_variance;
    if (determinant <= 0.0) {
        return point_visibility;
    }
    const float c2 = (z * z - m.y - inverse_variance * cov23 * delta) / determinant;
    const float c1 = (delta - c2 * cov23) * inverse_variance;
    const float c0 = 1.0 - c1 * m.x - c2 * m.y;
    const float discriminant = c1 * c1 - 4.0 * c2 * c0;
    if (c2 == 0.0 || discriminant <= 0.0) {
        return point_visibility;
    }
    const float root = (c1 >= 0.0 ? -sqrt(discriminant) : sqrt(discriminant)) - c1;
    const float2 depths = float2(root / (2.0 * c2), 2.0 * c0 / root);
    const float z1 = min(depths.x, depths.y);
    const float z2 = max(depths.x, depths.y);
    if (z <= z1) {
        return 1.0;
    }
    const bool high = z > z2;
    const float reference = high ? z1 : z;
    const float probability = (reference * z2 + m.y - (reference + z2) * m.x) /
        ((z - z1) * (high ? z - z2 : z2 - z1));
    return saturate(1.0 - 1.25 * saturate(high ? 1.0 - probability : probability));
}

bool water_clipmap_moments(float2 uv, uint2 extent, uint layer, bool nearest, out float4 packed) {
    packed = 0.0;
    const float2 center = water_shadow_clipmap_center(layer);
    const float step = water_shadow_clipmap_texel(layer);
    const float coverage = step * float(extent.x);
    if (any(abs(uv - center) >= coverage * 0.5)) {
        return false;
    }
    const float2 sample_position = frac(uv / coverage + 0.5) * float2(extent);
    const uint2 mask = extent - 1u;
    if (nearest) {
        packed = water_sun_moments.Load(int4(uint2(sample_position) & mask, layer, 0));
        return true;
    }
    const float2 pixel = sample_position - 0.5;
    const float2 fraction = frac(pixel);
#ifndef QCODEX_WATER_SUN_MOMENT_TILE_FILTER
    const float2 first = uv - fraction * step;
    const uint4 shape = water_static_sun_depth[3];
    const float tiles_per_uv = float(shape.x) / float(shape.y);
    if (any(floor(first * tiles_per_uv) != floor((first + step) * tiles_per_uv))) {
        return false;
    }
#endif
    const uint2 texel = uint2(int2(floor(pixel)));
    const float4 a = water_sun_moments.Load(int4(texel & mask, layer, 0));
    const float4 b = water_sun_moments.Load(int4((texel + uint2(1, 0)) & mask, layer, 0));
    const float4 c = water_sun_moments.Load(int4((texel + uint2(0, 1)) & mask, layer, 0));
    const float4 d = water_sun_moments.Load(int4((texel + uint2(1, 1)) & mask, layer, 0));
    packed = lerp(lerp(a, b, fraction.x), lerp(c, d, fraction.x), fraction.y);
    return true;
}

// FF24 水面 PS %4322–%4371。选层用未吸附的视点；三轴距离统一到原压缩投影尺度。
float water_clipmap_visibility(float2 uv, float3 source_position, float sun_z, float receiver,
    float2 depth_range, float point_visibility) {
    if (sun_z == 0.0) {
        return point_visibility;
    }
    uint2 extent;
    uint layers;
    water_sun_moments.GetDimensions(extent.x, extent.y, layers);
    const float3 camera = engine_source_position(frame.camera_exposure.xyz);
    const float2 delta = abs(uv - water_shadow_project(camera));
    const float height = abs(source_position.z - camera.z) * length(asfloat(water_static_sun_depth[0]).xyz);
    const float distance = max(max(delta.x, delta.y / abs(sun_z)), height);
    const float span = water_shadow_clipmap_texel(0) * float(extent.x);
    const float lod = log2(max(1.0, 4.0 * distance / span));
    const float base_layer = floor(lod);
    float transition = 0.0;
#ifdef QCODEX_WATER_SUN_MOMENT_BLEND
    transition = saturate((lod - base_layer - 0.825) * 8.0);
#endif
    const float level = min(base_layer + transition, float(layers - 1u));
    const uint layer = uint(level);
    float2 fine_uv = uv;
    float2 coarse_uv = uv;
    bool nearest_fine = false;
    bool nearest_coarse = false;
#ifdef QCODEX_WATER_SUN_MOMENT_TILE_FILTER
    // FF24 水面 PS %4372–%4567。原阈值以 512 个源纹素的区间编码，过渡时分别选择两层的采样方式。
    const uint resolution = water_static_sun_depth[3].x;
    const float2 tile_uv = frac(uv * float(resolution >> 9u));
    const bool in_transition = frac(transition) != 0.0;
    const float fine_margin = exp2(in_transition ? base_layer : float(layer)) * (4.0 / 1024.0);
    nearest_fine = water_shadow_near_tile_edge(tile_uv, fine_margin);
    nearest_coarse = in_transition && water_shadow_near_tile_edge(tile_uv, 2.0 * fine_margin);
    if (nearest_fine || nearest_coarse) {
        const float step = water_shadow_clipmap_texel(layer);
        const float2 shifted_uv = uv + water_shadow_vogel_offset(uv, resolution) * (nearest_coarse ? 2.0 * step : step);
        if (any(shifted_uv < 0.0) || any(shifted_uv >= 1.0)) {
            return point_visibility;
        }
        fine_uv = nearest_fine ? shifted_uv : uv;
        coarse_uv = nearest_coarse ? shifted_uv : uv;
        // FF24 水面 PS %4731–%4887。接收深度使用与抖动后矩位置对应的原压缩区间。
        depth_range = water_shadow_sample(shifted_uv, 0.0, false).yz;
    }
#endif
    if (depth_range.y <= depth_range.x) {
        return point_visibility;
    }
    float4 packed;
    if (!water_clipmap_moments(fine_uv, extent, layer, nearest_fine, packed)) {
        return point_visibility;
    }
#ifdef QCODEX_WATER_SUN_MOMENT_BLEND
    if (frac(level) > 0.0) {
        float4 coarse;
        if (!water_clipmap_moments(coarse_uv, extent, layer + 1u, nearest_coarse, coarse)) {
            return point_visibility;
        }
        // FF24 水面 PS %4649–%4698。插值编码矩，随后求解同一个矩分布。
        packed = lerp(packed, coarse, frac(level));
    }
#endif
    return water_moment_visibility(packed, saturate((receiver - depth_range.x) / (depth_range.y - depth_range.x)),
        point_visibility);
}
#endif

#ifdef QCODEX_WATER_STATIC_SUN_DEPTH
float water_static_sun_visibility(float3 world_position) {
    const float4 projection_z = asfloat(water_static_sun_depth[2]);
    const float3 translation = engine_column4(frame.model, 3).xyz;
    const float3 source_light = normalize(engine_source_position(translation + lights[0].source.xyz));
    if (dot(normalize(projection_z.xyz), source_light) < 0.99999) {
        return 1.0;
    }
    const float3 source_position = engine_source_position(world_position);
    const float2 uv = water_shadow_project(source_position);
    if (any(uv < 0.0) || any(uv >= 1.0)) {
        return 1.0;
    }
    const float receiver = min(dot(projection_z, float4(source_position, 1.0)), 1.0);
#ifdef QCODEX_WATER_SUN_MOMENTS
    const float3 depth = water_shadow_sample(uv, 1e30);
    const float point_visibility = float(depth.x <= receiver);
    return water_clipmap_visibility(uv, source_position, source_light.z, receiver, depth.yz, point_visibility);
#else
    return float(water_shadow_sample(uv, receiver).x <= receiver);
#endif
}
#endif

// FF24 %5689–5916。主光中心方向与原普通水面 BRDF。
float3 water_direct_center_sun(float3 normal, float3 view_ray, float4 surface, float3 f0,
    float base_smoothness, float angular_response, float2 film) {
    const float3 direction = normalize(lights[0].source.xyz);
    const float3 view = -view_ray;
    const float3 half_sum = direction + view;
    const float3 halfway = half_sum * rsqrt(max(dot(half_sum, half_sum), 1.1754943508222875e-38));
    const float normal_light = dot(normal, direction);
    const float normal_view = saturate(dot(normal, view));
    const float normal_half = dot(normal, halfway);
    const float light_facing = saturate(normal_light);
    const float smoothness = saturate(base_smoothness * frame.water_sunlight.w);
    const float roughness = 1.0 - smoothness;
    const float inverse_gate = asfloat(2129859010 - asint(1.0 - saturate(angular_response)));
    const float cosine_gate = light_facing * saturate(light_facing * light_facing * inverse_gate);
    const float view_half = abs(dot(view, halfway));
    const float2 brdf_scale_bias = float2(63.0 / 64.0, 0.5 / 64.0);
    const float2 front_uv = float2(light_facing, smoothness) * brdf_scale_bias.x + brdf_scale_bias.y;
    const float2 front_energy = water_environment_brdf.SampleLevel(environment_sampler, front_uv, 0.0).ba;
    float3 front_reflection = front_energy.x * f0 + front_energy.y;
    float3 front_fresnel = f0 + (1.0 - f0) * water_direct_pow5(1.0 - view_half);
#ifdef QCODEX_WATER_THIN_FILM
    front_reflection += water_film_delta(film, light_facing, f0);
    front_fresnel += water_film_delta(film, view_half, f0);
#endif
    front_reflection = saturate(front_reflection);
    const float front_transmission = 1.0 - max(front_reflection.r, max(front_reflection.g, front_reflection.b));
    const float3 front_specular = cosine_gate * saturate(front_fresnel) *
        water_center_half_distribution(normal_view, abs(normal_light), normal_half, roughness);
    const float diffuse_color_weight = saturate(1.0 - saturate(surface.w - 0.1) * (1.0 / 0.9));
    const float3 diffuse = saturate(surface.rgb * diffuse_color_weight) * (cosine_gate * front_transmission);

    // FF24 %5813–5894。反面光瓣使用反射视线与此侧的能量查表。
    const float back_facing = saturate(-normal_light);
    const float3 back_half_sum = direction - reflect(view_ray, normal);
    const float3 back_half =
        back_half_sum * rsqrt(max(dot(back_half_sum, back_half_sum), 1.1754943508222875e-38));
    const float back_normal_half = dot(-normal, back_half);
    const float back_roughness = saturate(roughness * (4.7037506103515625 * f0.g + 0.427946001291275));
    const float2 back_uv = float2(back_facing, smoothness) * brdf_scale_bias.x + brdf_scale_bias.y;
    const float2 back_energy = water_environment_brdf.SampleLevel(environment_sampler, back_uv, 0.0).ba;
    float3 back_reflection = back_energy.x * f0 + back_energy.y;
#ifdef QCODEX_WATER_THIN_FILM
    back_reflection += water_film_delta(film, back_facing, f0);
#endif
    back_reflection = saturate(back_reflection);
    const float back_transmission = 1.0 - max(back_reflection.r, max(back_reflection.g, back_reflection.b));
    const float back_specular = back_facing * back_transmission *
        water_center_half_distribution(normal_view, back_facing, back_normal_half, back_roughness);
    return lights[0].radiance.rgb * (front_specular + diffuse + back_specular);
}

float3 water_direct_sun(float3 normal, float3 view_ray, float4 surface, float3 f0, float base_smoothness,
    float angular_response, float2 film) {
    const float4 sun = frame.water_sunlight;
    const float3 direction = normalize(lights[0].source.xyz);
    const float3 radiance = lights[0].radiance.rgb;
    const float3 view = -view_ray;
    const float min_normal_float = 1.1754943508222875e-38;
    const float3 center_half_sum = direction + view;
    const float3 center_half = center_half_sum * rsqrt(max(dot(center_half_sum, center_half_sum), min_normal_float));
    const float normal_light = dot(normal, direction);
    const float normal_view = dot(normal, view);
    const float view_half = dot(view, center_half);
    const float normal_half = abs(dot(normal, center_half));
    const float facing = saturate(normal_light);
    const float roughness = 1.0 - saturate(base_smoothness) * sun.w;
    const float roughness2 = roughness * roughness;
    const float inverse_gate = asfloat(2129859010 - asint(1.0 - saturate(angular_response)));
    const float cosine_gate = facing * saturate(facing * facing * inverse_gate);

    // SP %9339–9378。原 Burley 漫反射的逆向项使用未移动到太阳圆盘的半角。
    const float diffuse90 = max(0.55 - 0.2 * roughness, 1.25 - 1.6 * roughness);
    const float retro = (min(4.0 * roughness2, 1.0) + normal_half) * diffuse90 *
        (view_half * view_half) / (normal_half + 0.025);
    const float diffuse_base = 1.05 * (1.0 - water_direct_pow5(1.0 - normal_light)) *
        (1.0 - water_direct_pow5(0.9999899864196777 - abs(normal_view)));
    const float diffuse = lerp(diffuse_base, retro, roughness) + 0.38 * roughness2;
    const float2 brdf_uv = float2(normal_light, 1.0 - roughness) * (63.0 / 64.0) + (0.5 / 64.0);
    const float2 energy = water_environment_brdf.SampleLevel(environment_sampler, brdf_uv, 0.0).ba;
    float3 diffuse_fresnel = f0 * energy.x + energy.y;
    float3 specular_fresnel = f0 + (1.0 - f0) * water_direct_pow5(1.0 - abs(view_half));
#ifdef QCODEX_WATER_THIN_FILM
    diffuse_fresnel += water_film_delta(film, normal_light, f0);
    specular_fresnel += water_film_delta(film, abs(view_half), f0);
#endif
    diffuse_fresnel = saturate(diffuse_fresnel);
    specular_fresnel = saturate(specular_fresnel);
    const float transmitted = 1.0 - max(diffuse_fresnel.r, max(diffuse_fresnel.g, diffuse_fresnel.b));
    // 普通水块不含运行时覆盖体，SP %2465 为零时的反面漫反射乘数为 1。
    const float3 diffuse_light = min(radiance * (diffuse * cosine_gate * transmitted + saturate(-normal_light)), 32255.0);
    const float diffuse_color_weight = saturate(1.0 - saturate(surface.w - 0.1) * (1.0 / 0.9));

    // SP %9379–9456。沿镜反射方向选择太阳圆盘内或其边沿的代表光线。
    const float3 mirror = reflect(view_ray, normal);
    const float disk_cosine = dot(direction, mirror);
    const float3 tangent = mirror - direction * disk_cosine;
    const float3 disk_ray = disk_cosine > sun.y ? mirror :
        direction * sun.y + tangent * (sun.x * rsqrt(max(dot(tangent, tangent), min_normal_float)));
    const float3 disk_half_sum = view + disk_ray;
    const float disk_half = dot(normal, disk_half_sum) * rsqrt(max(dot(disk_half_sum, disk_half_sum), min_normal_float));
    const float disk_half2 = disk_half * disk_half;
    const float specular_roughness = max(roughness, 0.03);
    const float alpha2 = specular_roughness * specular_roughness;
    const float alpha4 = alpha2 * alpha2;
    const float distribution = 1.0 - disk_half2 + alpha4 * disk_half2;
    const float nv = saturate(normal_view);
    const float nl = abs(normal_light);
    const float visibility = nl * sqrt(alpha4 + (1.0 - alpha4) * nv * nv) +
        nv * sqrt(alpha4 + (1.0 - alpha4) * nl * nl);
    const float dv = min(alpha4 / max(2.0 * distribution * distribution * visibility, min_normal_float), 65504.0);
    const float roughness_energy = asfloat(int(float(asint(alpha4)) * 0.748924970626831 + 267468320.0));
    const float width = roughness_energy + sun.z * 0.3758920133113861;
    const float disk_energy = dv * cosine_gate * roughness_energy * asfloat(2129859010 - asint(width));
    const float3 specular_light = min(radiance * disk_energy * specular_fresnel, 32255.0);
    return diffuse_light * saturate(surface.rgb * diffuse_color_weight) + specular_light;
}
#endif

#ifdef QCODEX_WATER_REFLECTION_PROBES
/** @brief FF24 %3802–4077。原盒渐隐、剩余权重及八面体采样用于水面的间接镜面反射。 */
float3 water_probe_lighting(float3 world, float3 reflected, float3 normal, float smoothness, bool front_facing) {
    const uint count = map_reflection_probes[0].indices.w & ~map_reflection_linear_sampling;
    const float3 position = engine_source_position(world);
    const float3 direction = normalize(engine_source_position(engine_column4(frame.model, 3).xyz + reflected));
    float3 radiance = 0.0;
    float remaining = 1.0;
#ifdef QCODEX_WATER_SKY_IRRADIANCE
    bool sampled_irradiance = false;
    float irradiance_limit = 0.0;
    const bool sky_available = frame.map_environment_gain.z > 0.0;
#else
    const bool sky_available = false;
#endif
    for (uint i = 0u; i < count && remaining > 0.0; ++i) {
        const MapReflectionProbeGpu probe = map_reflection_probes[i];
        if (probe.inverse_fade_negative.w != 0.0 && !sky_available) {
            continue;
        }
        const float weight = scene_reflection_box_weight(probe, position, remaining, front_facing ? 1.0 : 2.0);
        if (weight <= 0.0) {
            continue;
        }
        float gain = probe.center_radiance.w;
#ifdef QCODEX_WATER_SKY_IRRADIANCE
        if (probe.inverse_fade_negative.w != 0.0) {
            if (!sampled_irradiance) {
                const float3 source_normal = normalize(float3(
                    dot(normal, engine_column4(frame.model, 0).xyz),
                    dot(normal, engine_column4(frame.model, 1).xyz),
                    dot(normal, engine_column4(frame.model, 2).xyz)));
                irradiance_limit = scene_water_probe_irradiance_limit(position, source_normal);
                sampled_irradiance = true;
            }
            gain = min(gain, irradiance_limit);
        }
#endif
        radiance += scene_reflection_linear_radiance(probe, position, direction, smoothness) * (weight * gain);
        remaining -= weight;
    }
    return radiance;
}
#endif

float4 shade_water_depth(WaterCoverageOutput input,
    uint sample_index, float3 surface_normal, bool shade_surface, bool environment_brdf, bool sample_hg,
    bool moving_normals = false, bool front_facing = true) {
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
#if defined(QCODEX_WATER_THIN_FILM) || defined(QCODEX_WATER_DIRECT_LIGHT)
    float2 thin_film = 0.0;
#endif
#ifdef QCODEX_WATER_DIRECT_LIGHT
    const bool sunlight_active = frame.light_count.w != 0u && frame.water_sunlight.x != 0.0;
    float sunlight_angular_response = 0.0;
#endif
#ifdef QCODEX_WATER_THIN_FILM
    const WaterCoverageTile film_tile = water_tiles[input.tile_index];
    const float2 film_dx = ddx_coarse(input.uv) * film_tile.thin_film_depth_extent;
    const float2 film_dy = ddy_coarse(input.uv) * film_tile.thin_film_depth_extent;
    const float film_lod = max(0.0, 0.5 * log2(max(dot(film_dx, film_dx), dot(film_dy, film_dy))));
    float film_tile_depth = 0.0;
    if (film_tile.thin_film_depth_type == 1u) {
        film_tile_depth = film_tile.thin_film_depth_scale_bias.y;
    } else if (film_tile.thin_film_depth_type >= 2u) {
        film_tile_depth = water_thin_film_depth_sample(film_tile.thin_film_depth_type - 2u,
            film_tile.thin_film_depth_layer, film_tile.thin_film_depth_scale_bias,
            optical_uv, film_lod, film_tile.thin_film_depth_extent);
    }
#endif
#ifdef QCODEX_WATER_FOAM_DETAIL
    float2 foam_detail_slope = 0.0;
#endif
    const float foam_srgb = EvaluateAttributeAtSample(input.foam_srgb, sample_index);
    const float vertex_foam = foam_srgb <= 0.04045 ? foam_srgb / 12.92 : pow((foam_srgb + 0.055) / 1.055, 2.4);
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
#ifdef QCODEX_WATER_LOCAL_FOAM
    const float2 local_xy = water_local_source_xy(from_eye + frame.camera_exposure.xyz, units_per_display);
    const float2 tile_dx = ddx_coarse(input.uv) * water_local_frame.extent;
    const float2 tile_dy = ddy_coarse(input.uv) * water_local_frame.extent;
    const float local_lod = max(0.0, 0.5 * log2(max(dot(tile_dx, tile_dx), dot(tile_dy, tile_dy))));
    const float local_distance = length(from_eye) * units_per_display;
    // 普通视图 cb5[23].zw 用正向视深，从 750 到 1000 原地图单位淡出。
    const float detail_fade = saturate(4.0 - 0.004 * view_distance * units_per_display);
    const WaterFlowTile native_flow = water_local_tiles[input.tile_index];
#endif
    for (uint index = 0u; index < input.optical_count; ++index) {
        const WaterOpticalLayer layer = water_optical_layers[input.optical_first + index];
        const float weight = water_layer_sample(
            water_optical_masks, optical_uv, layer.mask_layer, water_layer_pages.optical);
        extinction += layer.extinction * weight;
        scattering += layer.scattering * weight;
        phase += layer.phase * weight;
#ifdef QCODEX_WATER_THIN_FILM
        const bool depth_affine = layer.thin_film_atlas == 0xffffffffu;
        if (any(layer.thin_film_sampling.xy != 0.0) && (depth_affine || film_tile_depth != 0.0)) {
            float thickness;
            if (depth_affine) {
                // FF24 %1630–1631，直接对原瓦片第三路红值转换厚度。
                thickness = film_tile_depth * layer.thin_film_sampling.x + layer.thin_film_sampling.y;
            } else {
                // FF25 MP %1920–1945 / SP %1687–1712，遮罩仿射值乘原瓦片深度。
                const float2 film_uv = input.source_xy * layer.thin_film_sampling.z;
                const float red = layer.thin_film_layer == 0xffffffffu ? layer.thin_film_sampling.w :
                    water_thin_film_mask_sample(layer.thin_film_atlas,
                        float3(film_uv, layer.thin_film_layer), water_local_repeat);
                thickness = (red * layer.thin_film_sampling.x + layer.thin_film_sampling.y) * film_tile_depth;
            }
            thin_film = f16tof32(f32tof16(saturate(thin_film + weight * float2(thickness, float(thickness > 0.0)))));
        }
#endif
        if (moving_normals && flow_tile.kind != 0u && motion_fade > 0.0 &&
            layer.moving_normal != 0xffffffffu && weight > 0.0) {
            const WaterMovingNormalLayer moving = water_moving_normal_layers[layer.moving_normal];
            motion_slope += water_moving_slope(flow_tile, moving, uv, input.source_xy,
                input.optical_uv, mip_shift, base_speed) * weight;
        }
        if (shade_surface && weight > 0.0) {
            supported_response = supported_response && layer.surface_response.w >= 0.0;
            float4 response = layer.surface_response;
            float foam_weight = (layer.foam_flags & 1u) != 0u ? vertex_foam : 0.0;
            float foam_smoothness = layer.foam_sampling.w;
#ifdef QCODEX_WATER_DIRECT_LIGHT
            float foam_angular_response = 1.0;
#endif
#ifdef QCODEX_WATER_LOCAL_FOAM
            if (layer.local_foam != 0xffffffffu) {
                const WaterLocalFoamResponse local = water_local_foam_response(water_local_profiles[layer.local_foam],
                    water_tiles[input.tile_index], native_flow, foam_weight, input.source_xy, local_xy, optical_uv,
                    local_lod, local_distance, detail_fade);
                foam_weight = local.weight;
#ifdef QCODEX_WATER_DIRECT_LIGHT
                foam_angular_response = local.angular_response;
#endif
#ifdef QCODEX_WATER_FOAM_DETAIL
                foam_detail_slope += local.detail_slope * (weight * foam_weight);
                if (foam_smoothness >= 0.0) {
                    foam_smoothness = lerp(foam_smoothness, local.detail_smoothness.x, local.detail_smoothness.y);
                }
#endif
            }
#endif
#ifdef QCODEX_WATER_DIRECT_LIGHT
            // MP %1910–1912、%1970–1981 / SP %1679–1681、%1737–1748。B 与其他通道独立回写半精度。
            if (sunlight_active) {
                const float angular = lerp(1.0, foam_angular_response, foam_weight);
                sunlight_angular_response = f16tof32(f32tof16(sunlight_angular_response + weight * angular));
            }
#endif
            const bool use_foam = foam_weight > 0.0;
            if (use_foam) {
                float4 foam_response = layer.foam_response;
                if (layer.foam_color_layer != 0xffffffffu) {
                    // 原色图以线性泡沫权重作横坐标，alpha 还原原泡沫反射率。
                    foam_response = water_foam_colors.SampleLevel(environment_sampler,
                        float3(foam_weight, layer.foam_sampling.z, layer.foam_color_layer), 0.0);
                    foam_response.w = foam_response.w * layer.foam_sampling.x + layer.foam_sampling.y;
                }
                response = lerp(response, foam_response, foam_weight);
            }
            // 原水面在每层混色之后以半精度保存当前累积。
            surface_response = f16tof32(f32tof16(surface_response + response * weight));
            if (environment_brdf) {
                supported_smoothness = supported_smoothness && layer.smoothness >= 0.0;
                float authored_smoothness = water_base_smoothness(layer, view_distance * units_per_display);
                if (use_foam && foam_smoothness >= 0.0) {
                    authored_smoothness = lerp(authored_smoothness, foam_smoothness, foam_weight);
                }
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
    if (shade_surface && supported_response && (surface_response.w > 0.0
#ifdef QCODEX_WATER_DIRECT_LIGHT
            || (sunlight_active && supported_smoothness)
#endif
        )) {
        const float normal_squared = dot(surface_normal, surface_normal);
        float3 normal = surface_normal * rsqrt(max(normal_squared, 1e-30));
        if (moving_normals && motion_fade > 0.0 && flow_tile.kind != 0u) {
            const float3 source_x = normalize(engine_column4(frame.model, 0).xyz);
            const float3 source_y = normalize(engine_column4(frame.model, 1).xyz);
            const float3 source_z = normalize(engine_column4(frame.model, 2).xyz);
            normal = normalize(normal * (dot(normal, source_z) >= 0.0 ? 1.0 : -1.0) +
                (source_x * motion_slope.x + source_y * motion_slope.y) * motion_fade);
        }
#ifdef QCODEX_WATER_FOAM_DETAIL
        if (any(foam_detail_slope != 0.0)) {
            const float3 source_x = normalize(engine_column4(frame.model, 0).xyz);
            const float3 source_y = normalize(engine_column4(frame.model, 1).xyz);
            const float3 source_z = normalize(engine_column4(frame.model, 2).xyz);
            const float3 n = float3(dot(normal, source_x), dot(normal, source_y), dot(normal, source_z));
            // FF25 MP %2032–2046、%2696–2718。细节坡度以水面原法线的正交基解释。
            const float direction = n.z >= 0.0 ? 1.0 : -1.0;
            const float a = -1.0 / (direction + n.z);
            const float b = n.x * n.y * a;
            const float3 tangent = float3(1.0 + direction * n.x * n.x * a, direction * b, -direction * n.x);
            const float3 bitangent = float3(b, direction + n.y * n.y * a, -n.y);
            const float normal_z = 1.0 - 0.6 * dot(foam_detail_slope, foam_detail_slope);
            const float3 perturbed = normalize(n * normal_z + tangent * foam_detail_slope.x + bitangent * foam_detail_slope.y);
            normal = source_x * perturbed.x + source_y * perturbed.y + source_z * perturbed.z;
        }
#endif
        const float tinted = saturate(surface_response.w - 0.1) * (1.0 / 0.9);
        const float3 f0 = saturate(tinted * surface_response.rgb + min(surface_response.w, 0.1));
#if defined(QCODEX_WATER_THIN_FILM) || defined(QCODEX_WATER_DIRECT_LIGHT) || defined(QCODEX_WATER_REFLECTION_PROBES)
        // 仅由屏幕导数提供法线时，恢复原水块上表面的符号。传入的原高度法线保留原朝向。
        const bool flip_derivative = !any(input.height_normal != 0.0) &&
            dot(normal, engine_column4(frame.model, 2).xyz) < 0.0;
        const float3 native_normal = flip_derivative ? -normal : normal;
#endif
#if !defined(QCODEX_WATER_NO_SCREEN_REFLECTION) || defined(QCODEX_WATER_REFLECTION_PROBES)
        if (surface_response.w > 0.0 && normal_squared > 0.0) {
            const float3 world = from_eye + frame.camera_exposure.xyz;
            const float3 reflected = reflect(view_ray, normal);
            float screen_weight = 0.0;
            float3 reflected_radiance = 0.0;
#ifndef QCODEX_WATER_NO_SCREEN_REFLECTION
            float2 reflected_pixel;
            if (water_reflection_hit(world, reflected, reflected_pixel)) {
                reflected_radiance = water_opaque_color.Load(int3(int2(reflected_pixel), 0)).rgb;
                screen_weight = 1.0;
            }
#endif
#ifdef QCODEX_WATER_REFLECTION_PROBES
            if (screen_weight < 1.0 && environment_brdf && supported_smoothness) {
                reflected_radiance += (1.0 - screen_weight) *
                    water_probe_lighting(world, reflected, front_facing ? native_normal : -native_normal,
                        saturate(smoothness), front_facing);
            }
#endif
            float3 specular = f0;
            if (environment_brdf && supported_smoothness) {
                // FF24 t33.2 与 FF25 t35.2 均以 N·V 和平滑度在原 64×64 图的纹素中心范围采样。
                const float normal_view = saturate(abs(dot(normal, view_ray)));
                const float2 brdf_uv = float2(normal_view, saturate(smoothness)) * (63.0 / 64.0) + (0.5 / 64.0);
                const float2 terms = water_environment_brdf.SampleLevel(environment_sampler, brdf_uv, 0.0).ba;
                specular = terms.x * f0 + terms.y;
            }
#ifdef QCODEX_WATER_THIN_FILM
            // MP %4603–4637 / SP %4410–4444。
            specular += water_film_delta(thin_film, saturate(dot(native_normal, -view_ray)), f0);
#endif
            specular = saturate(specular);
            const float reflectance = max(specular.r, max(specular.g, specular.b));
            color = color * (1.0 - screen_weight * reflectance) + reflected_radiance * specular;
        }
#endif
#ifdef QCODEX_WATER_DIRECT_LIGHT
        if (sunlight_active && environment_brdf && supported_smoothness && normal_squared > 0.0) {
            // 原片段在独立镜面项中加入直射，并以基础表面色乘漫反射，均发生在水面。
            if (frame.water_sunlight.x < 0.0) {
                float visibility = 1.0;
#ifdef QCODEX_WATER_STATIC_SUN_DEPTH
                visibility = water_static_sun_visibility(EvaluateAttributeAtSample(input.world_position, sample_index));
#endif
                color += visibility * water_direct_center_sun(native_normal, view_ray, surface_response, f0, smoothness,
                    sunlight_angular_response, thin_film);
            } else {
                color += water_direct_sun(native_normal, view_ray, surface_response, f0, smoothness,
                    sunlight_angular_response, thin_film);
            }
        }
#endif
    }
    return float4(color, alpha);
}

float4 fs_water_depth_transmission(WaterCoverageOutput input, uint sample_index : SV_SampleIndex) : SV_Target0 {
    return shade_water_depth(input, sample_index, 0.0, false, false, false);
}

float3 water_reflection_surface_normal(WaterCoverageOutput input) {
    const float3 triangle_normal = cross(ddx_coarse(input.world_position), ddy_coarse(input.world_position));
    return any(input.height_normal != 0.0) ? input.height_normal : triangle_normal;
}

float4 fs_water_depth_reflection(WaterCoverageOutput input, uint sample_index : SV_SampleIndex) : SV_Target0 {
    // 与实际高度瓦片使用同一个插值几何位置，保持边缘样本的原始覆盖。
    const float3 normal = water_reflection_surface_normal(input);
    return shade_water_depth(input, sample_index, normal, true, false, false);
}

float4 fs_water_depth_reflection_brdf(WaterCoverageOutput input,
    uint sample_index : SV_SampleIndex, bool front_facing : SV_IsFrontFace) : SV_Target0 {
    const float3 normal = water_reflection_surface_normal(input);
    return shade_water_depth(input, sample_index, normal, true, true, false, false, front_facing);
}

float4 fs_water_depth_transmission_hg(WaterCoverageOutput input, uint sample_index : SV_SampleIndex) : SV_Target0 {
    return shade_water_depth(input, sample_index, 0.0, false, false, true);
}

float4 fs_water_depth_reflection_hg(WaterCoverageOutput input, uint sample_index : SV_SampleIndex) : SV_Target0 {
    const float3 normal = water_reflection_surface_normal(input);
    return shade_water_depth(input, sample_index, normal, true, false, true);
}

float4 fs_water_depth_reflection_brdf_hg(WaterCoverageOutput input,
    uint sample_index : SV_SampleIndex, bool front_facing : SV_IsFrontFace) : SV_Target0 {
    const float3 normal = water_reflection_surface_normal(input);
    return shade_water_depth(input, sample_index, normal, true, true, true, false, front_facing);
}

float4 fs_water_depth_reflection_flow(WaterCoverageOutput input, uint sample_index : SV_SampleIndex) : SV_Target0 {
    const float3 normal = water_reflection_surface_normal(input);
    return shade_water_depth(input, sample_index, normal, true, false, false, true);
}

float4 fs_water_depth_reflection_brdf_flow(WaterCoverageOutput input,
    uint sample_index : SV_SampleIndex, bool front_facing : SV_IsFrontFace) : SV_Target0 {
    const float3 normal = water_reflection_surface_normal(input);
    return shade_water_depth(input, sample_index, normal, true, true, false, true, front_facing);
}

float4 fs_water_depth_reflection_hg_flow(WaterCoverageOutput input, uint sample_index : SV_SampleIndex) : SV_Target0 {
    const float3 normal = water_reflection_surface_normal(input);
    return shade_water_depth(input, sample_index, normal, true, false, true, true);
}

float4 fs_water_depth_reflection_brdf_hg_flow(WaterCoverageOutput input,
    uint sample_index : SV_SampleIndex, bool front_facing : SV_IsFrontFace) : SV_Target0 {
    const float3 normal = water_reflection_surface_normal(input);
    return shade_water_depth(input, sample_index, normal, true, true, true, true, front_facing);
}
