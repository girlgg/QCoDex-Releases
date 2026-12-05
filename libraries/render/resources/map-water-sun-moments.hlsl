[[vk::binding(11, 0), vk::image_format("rgba16")]] RWTexture2DArray<float4> water_sun_moments;

// FF24 cs_update_msm_prepassed %819–%851. 原稳定序列在一次离屏帧内完成累计。
float4 water_encode_moments(float depth) {
    const float r = 1.0 - 2.0 * depth;
    const float r2 = r * r;
    const float r3 = r2 * r;
    const float r4 = r2 * r2;
    return float4(2.0 - 3.0 * depth - 2.0 * r3, 4.0 * (r2 - r4),
        0.5 + 0.8660253882408142 - 1.7320507764816284 * depth - 0.3849001824855804 * r3,
        0.5 * (r2 + r4));
}

float water_moment_sample_depth(float2 uv) {
    if (all(uv >= 0.0) && all(uv < 1.0)) {
        const float3 depth = water_shadow_sample(uv, 1e30);
        if (depth.z > depth.y) {
            return saturate((depth.x - depth.y) / (depth.z - depth.y));
        }
    }
    return 0.0;
}

[numthreads(8, 8, 1)]
void cs_water_sun_moments(uint3 id : SV_DispatchThreadID) {
    uint width, height, layers;
    water_sun_moments.GetDimensions(width, height, layers);
    const float2 center = water_shadow_clipmap_center(id.z);
    const float step = water_shadow_clipmap_texel(id.z);
    const float coverage = step * float(width);
    const float2 wrapped = frac((float2(id.xy) + 0.5) / float(width) - center / coverage);
    const float2 projected = center + (wrapped - 0.5) * coverage;
    // 原 cb3[347].y 的 4 档使用一或二个子格。每格累计至完整样本数，不读取前一帧图像。
    const uint subgrid = max(1u, (4u << id.z) >> 4u);
    float4 moments = 0.0;
    for (uint index = 0; index < subgrid * subgrid; ++index) {
        const uint2 subpixel = uint2(index % subgrid, index / subgrid);
        const float2 uv = projected + ((float2(subpixel) + 0.5) / float(subgrid) - 0.5) * step;
        moments += (water_encode_moments(water_moment_sample_depth(uv)) - moments) / float(index + 1u);
    }
    water_sun_moments[id] = moments;
}

[[vk::binding(12, 0), vk::image_format("rgba32i")]] RWTexture2D<int4> water_sun_moment_centers_history;
[[vk::binding(13, 0), vk::image_format("r32ui")]] RWTexture2DArray<uint> water_sun_moment_sequences;

groupshared uint water_sun_moment_sequence;

// FF24 057463d0 保留上一帧中心。单轴位移超过八个原纹素才移动，位移向零取整。
[numthreads(4, 1, 1)]
void cs_water_sun_moment_centers(uint3 id : SV_DispatchThreadID) {
    const bool initial = all(frame.frame_sequence.xy == 0u);
    const int2 address = int2(id.x, 0);
    int2 previous = 0;
    if (!initial) {
        previous = water_sun_moment_centers_history[address].xy;
    }
    const float step = water_shadow_clipmap_texel(id.x);
    const float group_step = 8.0 * step;
    const float2 source_camera = water_shadow_project(engine_source_position(frame.camera_exposure.xyz));
    const float2 shift = (source_camera - float2(previous) * group_step) / step;
    const int2 current = any(abs(shift) > 8.0) ? previous + int2(shift / 8.0) : previous;
    water_sun_moment_centers_history[address] = int4(current, previous);
}

// FF24 cs_update_msm_prepass %62–%92。原批次以八纹素为单位检测环形窗口受影响的组。
bool water_moment_group_exposed(int current, int previous, uint relative, uint ring) {
    if (current == previous) {
        return false;
    }
    const int group = current + int(relative);
    return relative + 1u == ring || (current < previous ? group <= previous : group + 1 - int(ring) >= previous);
}

// FF24 cs_update_msm_prepassed %56–%134、%818–%851。默认采样档每次给最远层的 2×2 网格补一个样本。
[numthreads(8, 8, 1)]
void cs_water_update_sun_moments(uint3 id : SV_DispatchThreadID, uint3 group : SV_GroupID, uint lane : SV_GroupIndex) {
    uint width, height, layers;
    water_sun_moments.GetDimensions(width, height, layers);
    const uint2 ring = uint2(width, height) >> 3u;
    const int4 centers = water_sun_moment_centers_history[int2(id.z, 0)];
    const uint2 relative = (group.xy - uint2(centers.xy)) & (ring - 1u);
    const uint subgrid = max(1u, (4u << id.z) >> 4u);
    const uint samples = subgrid * subgrid;
    if (lane == 0u) {
        const bool reset = all(frame.frame_sequence.xy == 0u) ||
            water_moment_group_exposed(centers.x, centers.z, relative.x, ring.x) ||
            water_moment_group_exposed(centers.y, centers.w, relative.y, ring.y);
        water_sun_moment_sequence = 0u;
        if (!reset) {
            water_sun_moment_sequence = water_sun_moment_sequences[group];
        }
        if (water_sun_moment_sequence < samples) {
            water_sun_moment_sequences[group] = water_sun_moment_sequence + 1u;
        }
    }
    GroupMemoryBarrierWithGroupSync();
    const uint index = water_sun_moment_sequence;
    if (index >= samples) {
        return;
    }
    const float step = water_shadow_clipmap_texel(id.z);
    const float2 projected = (float2(centers.xy) + float2(relative) - float2(ring) * 0.5) * (8.0 * step) +
        (float2(id.xy & 7u) + 0.5) * step;
    const uint2 subpixel = uint2(index % subgrid, index / subgrid);
    const float2 uv = projected + ((float2(subpixel) + 0.5) / float(subgrid) - 0.5) * step;
    float4 moments = 0.0;
    if (index > 0u) {
        moments = water_sun_moments[id];
    }
    water_sun_moments[id] = moments + (water_encode_moments(water_moment_sample_depth(uv)) - moments) / float(index + 1u);
}
