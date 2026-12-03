[[vk::binding(0, 0)]] Texture2D<float4> source_image;
[[vk::binding(1, 0)]] Texture2D<float4> source_detail;
[[vk::binding(2, 0)]] SamplerState linear_clamp;
[[vk::binding(3, 0), vk::image_format("rgba16f")]] RWTexture2D<float4> filtered_image;
[[vk::binding(4, 0)]] cbuffer VeilFilter {
    float4 filter_values;
};

static const float hdr_limit = 32255.0;

float veil_hdr_weight(float3 sample_rgb) {
    const float peak = max(sample_rgb.r, max(sample_rgb.g, sample_rgb.b));
    // cs_downsample_veil_tonemap 的快速反比例近似。
    return asfloat(2129859010u - asuint(1.0 + peak));
}

float3 veil_downsample(uint2 pixel, uint2 size, bool weighted, bool clamp_input) {
    const float2 uv = (float2(pixel) + 0.5) / size;
    const float4 red = source_image.GatherRed(linear_clamp, uv);
    const float4 green = source_image.GatherGreen(linear_clamp, uv);
    const float4 blue = source_image.GatherBlue(linear_clamp, uv);
    float3 sum = 0.0;
    float weight_sum = 0.0;
    [unroll]
    for (uint index = 0; index < 4; ++index) {
        float3 sample_rgb = float3(red[index], green[index], blue[index]);
        if (clamp_input) {
            sample_rgb = clamp(sample_rgb, -hdr_limit, hdr_limit);
        }
        const float sample_weight = weighted ? veil_hdr_weight(sample_rgb) : 1.0;
        sum += sample_rgb * sample_weight;
        weight_sum += sample_weight;
    }
    return clamp(sum / max(weight_sum, 0.00001), -hdr_limit, hdr_limit);
}

[numthreads(8, 8, 1)]
void cs_veil_downsample(uint3 thread_id : SV_DispatchThreadID) {
    uint2 size;
    filtered_image.GetDimensions(size.x, size.y);
    if (any(thread_id.xy >= size)) {
        return;
    }
    filtered_image[thread_id.xy] = float4(veil_downsample(thread_id.xy, size, false, false), 1.0);
}

[numthreads(8, 8, 1)]
void cs_veil_downsample_hdr(uint3 thread_id : SV_DispatchThreadID) {
    uint2 size;
    filtered_image.GetDimensions(size.x, size.y);
    if (any(thread_id.xy >= size)) {
        return;
    }
    filtered_image[thread_id.xy] = float4(veil_downsample(thread_id.xy, size, true, false), 1.0);
}

[numthreads(8, 8, 1)]
void cs_veil_downsample_clamped_hdr(uint3 thread_id : SV_DispatchThreadID) {
    uint2 size;
    filtered_image.GetDimensions(size.x, size.y);
    if (any(thread_id.xy >= size)) {
        return;
    }
    filtered_image[thread_id.xy] = float4(veil_downsample(thread_id.xy, size, true, true), 1.0);
}

float3 veil_tap(float2 uv, float2 step_uv, float angle, float radius) {
    float sine, cosine;
    sincos(angle, sine, cosine);
    return source_image.SampleLevel(linear_clamp, uv + step_uv * radius * float2(sine, cosine), 0).rgb;
}

[numthreads(8, 8, 1)]
void cs_veil_upsample(uint3 thread_id : SV_DispatchThreadID) {
    uint2 size;
    filtered_image.GetDimensions(size.x, size.y);
    if (any(thread_id.xy >= size)) {
        return;
    }
    const float2 pixel = float2(thread_id.xy) + 0.5;
    const float2 uv = pixel / size;
    const float2 step_uv = (2.0 / size) * filter_values.zw;
    // cs_upsample_veil 同时使用中心和四个分别旋转的高斯采样点。
    const float diagonal = frac(frac(dot(pixel, float2(0.06711056, 0.00583715))) * 52.9829178) * 0.7853982;
    const float3 center = source_image.SampleLevel(linear_clamp, uv, 0).rgb;
    const float3 near_taps = veil_tap(uv, step_uv, diagonal + 2.3561945, 0.9399805) +
        veil_tap(uv, step_uv, diagonal + 5.4977875, 0.9399805);
    const float3 far_taps = veil_tap(uv, step_uv, diagonal + 0.7853982, 1.8864758) +
        veil_tap(uv, step_uv, diagonal + 3.926991, 1.8864758);
    const float3 low = (center * 0.479925 + near_taps * 0.302964 + far_taps * 0.0759475) * 0.8079189;
    const float3 high = source_detail.SampleLevel(linear_clamp, uv, 0).rgb;
    filtered_image[thread_id.xy] = float4(low * filter_values.x + high * filter_values.y, 1.0);
}
