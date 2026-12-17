[[vk::binding(0, 0)]] Texture2D<float4> scene_hdr;
[[vk::binding(1, 0)]] Texture2D<float2> partial_input;
[[vk::binding(2, 0), vk::image_format("rg32f")]] RWTexture2D<float2> partial_output;
[[vk::binding(3, 0), vk::image_format("r32f")]] RWTexture2D<float> log_luminance_output;
[[vk::binding(4, 0)]] Texture2D<float> guide_source;
[[vk::binding(5, 0)]] Texture2D<float> guide_detail;
[[vk::binding(6, 0)]] SamplerState guide_sampler;
[[vk::binding(7, 0)]] cbuffer ExposureGuideFilter {
    float4 guide_filter;
};

[[vk::binding(8, 0)]] Texture2D<float> scene_depth;

groupshared float2 tile_meter[64];

void reduce_meter_tile(uint index, uint2 tile, float2 sample_meter) {
    tile_meter[index] = sample_meter;
    GroupMemoryBarrierWithGroupSync();
    [unroll]
    for (uint lane_offset = 32; lane_offset != 0; lane_offset >>= 1) {
        if (index < lane_offset) {
            tile_meter[index] += tile_meter[index + lane_offset];
        }
        GroupMemoryBarrierWithGroupSync();
    }
    if (index == 0) {
        partial_output[tile] = tile_meter[0];
    }
}

// logaccumfromtex2d：Rec.709 线性亮度，普通视图中心指数为 2。
void measure_scene(uint3 pixel, uint3 tile, uint index, bool store_guide, bool foreground) {
    uint2 size;
    scene_hdr.GetDimensions(size.x, size.y);
    float2 sample_meter = 0.0;
    if (all(pixel.xy < size)) {
        const float3 rgb = scene_hdr.Load(int3(pixel.xy, 0)).rgb;
        const float log_luminance = log(clamp(dot(rgb, float3(0.2126, 0.7152, 0.0722)), 0.000061, 65504.0));
        const float2 screen = 2.0 * float2(pixel.xy) / max(float2(size) - 1.0, 1.0) - 1.0;
        const float center_weight = 1.0 - saturate(length(screen));
        const float weight = max(center_weight * center_weight, 0.000061);
        if (store_guide) log_luminance_output[pixel.xy] = log_luminance;
        // 模型检查时背景是未受光的清屏色，仅以有效视深作为测光掩码。
        if (!foreground || scene_depth.Load(int3(pixel.xy,0)) < 3.4e38) {
            sample_meter = float2(weight * log_luminance, weight);
        }
    }
    reduce_meter_tile(index, tile.xy, sample_meter);
}

[numthreads(8, 8, 1)]
void cs_local_exposure_measure(uint3 pixel : SV_DispatchThreadID, uint3 tile : SV_GroupID, uint index : SV_GroupIndex) {
    measure_scene(pixel, tile, index, true, false);
}

[numthreads(8, 8, 1)]
void cs_exposure_measure(uint3 pixel : SV_DispatchThreadID, uint3 tile : SV_GroupID, uint index : SV_GroupIndex) {
    measure_scene(pixel, tile, index, false, false);
}

[numthreads(8, 8, 1)]
void cs_exposure_foreground(uint3 pixel : SV_DispatchThreadID, uint3 tile : SV_GroupID, uint index : SV_GroupIndex) {
    measure_scene(pixel, tile, index, false, true);
}

// 原归约独立累加对数亮度与权重，边界之外不加入统计。
[numthreads(8, 8, 1)]
void cs_local_exposure_reduce(uint3 pixel : SV_DispatchThreadID, uint3 tile : SV_GroupID, uint index : SV_GroupIndex) {
    uint2 size;
    partial_input.GetDimensions(size.x, size.y);
    float2 sample_meter = 0.0;
    if (all(pixel.xy < size)) {
        sample_meter = partial_input.Load(int3(pixel.xy, 0));
    }
    reduce_meter_tile(index, tile.xy, sample_meter);
}

float guide_jitter(float2 pixel) {
    return frac(frac(dot(pixel, float2(0.06711056, 0.00583715))) * 52.9829178);
}

float sample_guide(float2 uv, float2 step_uv, float angle, float radius) {
    float sine, cosine;
    sincos(angle, sine, cosine);
    return guide_source.SampleLevel(guide_sampler, uv + radius * step_uv * float2(sine, cosine), 0);
}

// 原模式 0 的普通 cs_downsample_veil 使用中心、四近和四远旋转采样。
[numthreads(8, 8, 1)]
void cs_local_exposure_guide_down(uint3 thread_id : SV_DispatchThreadID) {
    uint2 size;
    log_luminance_output.GetDimensions(size.x, size.y);
    if (any(thread_id.xy >= size)) {
        return;
    }
    const float2 pixel = float2(thread_id.xy) + 0.5;
    const float2 uv = pixel / size;
    const float2 step_uv = guide_filter.zw / size;
    const float rotation = guide_jitter(pixel) * 0.392699093;
    float near_sum = 0.0;
    float far_sum = 0.0;
    [unroll]
    for (uint index = 0; index < 4; ++index) {
        const float angle = rotation + float(index) * 1.57079637;
        near_sum += sample_guide(uv, step_uv, angle + 1.17809725, 0.939980507);
        far_sum += sample_guide(uv, step_uv, angle + 0.392699093, 1.88647580);
    }
    const float center = guide_source.SampleLevel(guide_sampler, uv, 0);
    log_luminance_output[thread_id.xy] =
        clamp((center * 0.479925007 + near_sum * 0.302964002 + far_sum * 0.075947501) * 0.501109719,
            -32255.0,
            32255.0);
}

// 原 cs_upsample_veil 将低频导引的五个采样与当前分辨率的导引合成。
[numthreads(8, 8, 1)]
void cs_local_exposure_guide_up(uint3 thread_id : SV_DispatchThreadID) {
    uint2 size;
    log_luminance_output.GetDimensions(size.x, size.y);
    if (any(thread_id.xy >= size)) {
        return;
    }
    const float2 pixel = float2(thread_id.xy) + 0.5;
    const float2 uv = pixel / size;
    const float2 step_uv = 2.0 * guide_filter.zw / size;
    const float rotation = guide_jitter(pixel) * 0.785398185;
    const float center = guide_source.SampleLevel(guide_sampler, uv, 0);
    const float near_sum = sample_guide(uv, step_uv, rotation + 2.35619450, 0.939980507) +
        sample_guide(uv, step_uv, rotation + 5.49778748, 0.939980507);
    const float far_sum = sample_guide(uv, step_uv, rotation + 0.785398185, 1.88647580) +
        sample_guide(uv, step_uv, rotation + 3.92699075, 1.88647580);
    const float low = (center * 0.479925007 + near_sum * 0.302964002 + far_sum * 0.075947501) * 0.807918906;
    const float detail = guide_detail.SampleLevel(guide_sampler, uv, 0);
    log_luminance_output[thread_id.xy] = low * guide_filter.x + detail * guide_filter.y;
}
