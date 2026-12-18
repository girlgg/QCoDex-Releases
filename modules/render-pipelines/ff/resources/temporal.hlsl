// 每个视图独有的提交历史，裁剪矩阵使用与场景相同的列主序。
struct FFHistory {
    column_major float4x4 previous;
    uint4 valid;
};
[[vk::binding(0,0)]] ConstantBuffer<FFHistory> history;
[[vk::binding(1,0)]] Texture2D<float2> meter;
[[vk::binding(2,0), vk::image_format("rg32f")]] RWTexture2D<float2> adapted;

[numthreads(1,1,1)]
void ff_adapt() {
    float2 value = meter.Load(int3(0,0,0));
    float target = value.x / max(value.y, 0.000061);
#ifdef FF_EXPOSURE_CURVE
    target = ff_log_gain(target);
#endif
    // logaccumfinish 在对数域内趋近目标。FF24 普通地图使用已核验的帧权重。
#ifdef FF_MAP_SDR
    const float adaptation = 0.8;
#else
    const float adaptation = 0.125;
#endif
    if (history.valid.y != 0) {
        float2 prior = adapted[uint2(0,0)];
        if (prior.y > 0.0) target = lerp(prior.x, target, adaptation);
    }
    adapted[uint2(0,0)] = value.y > 0.0 ? float2(target, 1.0) : 0.0;
}

struct Camera {
    column_major float4x4 model;
    column_major float4x4 clip;
    column_major float4x4 inverse_clip;
    float4 eye;
};
[[vk::binding(3,0)]] ConstantBuffer<Camera> camera;
[[vk::binding(4,0)]] Texture2D<float4> current;
[[vk::binding(5,0)]] Texture2D<float4> previous;
[[vk::binding(6,0)]] Texture2D<float> scene_z;
[[vk::binding(7,0)]] SamplerState linear_clamp;

#ifdef FF_TRANSPARENT_HISTORY
[[vk::binding(8,0)]] Texture2D<float4> opaque_hdr;
[[vk::binding(9,0)]] Texture2D<float4> blended_hdr;
[[vk::binding(10,0), vk::image_format("r32f")]] RWTexture2D<float> mask_out;
[[vk::binding(11,0)]] Texture2D<float> history_weight;

// 原版以 PQ 量化亮度比较两个阶段。预览的两个 HDR 均未预曝光，亮度尺度一致。
float2 ff_range(Texture2D<float4> image, uint2 at, uint2 last) {
    float2 bounds = float2(65504,0);
    [unroll] for (uint i=0; i<4; ++i) {
        uint2 p = min(at + uint2((i&1)*2,i&2),last);
        float y = dot(image.Load(int3(p,0)).rgb,float3(0.2126,0.7152,0.0722));
        bounds = float2(min(bounds.x,y),max(bounds.y,y));
    }
    float2 t = pow(saturate(bounds*0.0032),0.1593017578125);
    float2 pq = pow((0.8359375+18.8515625*t)/(1+18.6875*t),78.84375);
    return saturate(round(pq * 376.8908386)/255.0);
}

[numthreads(8,8,1)]
void ff_transparent_history(uint3 id : SV_DispatchThreadID) {
    uint2 size;
    opaque_hdr.GetDimensions(size.x,size.y);
    uint2 origin = id.xy * 4;
    if (any(origin>=size)) return;
    float2 a = ff_range(opaque_hdr,origin,size-1);
    float2 b = ff_range(blended_hdr,origin,size-1);
    float2 agree = saturate(1-abs(a-b)/max(max(a,b),1e-5));
    float weight = min(agree.x,agree.y);
    if (weight > 0.9834) weight = 1.0;
    mask_out[id.xy] = (1.0+14.0*pow(weight,4.0))/15.0;
}
#endif

struct TemporalOutput {
    float4 display : SV_Target0;
    float4 next : SV_Target1;
};

float3 ff_reproject(int2 pixel, int2 size, float z, float3 center) {
    if (history.valid.x == 0 || z <= 0.0 || z > 65504.0) return center;
    float2 ndc = ((pixel + 0.5) / float2(size) - 0.5) * float2(2,-2);
    float4 near_point = mul(camera.inverse_clip, float4(ndc,1,1));
    float3 ray = near_point.xyz - camera.eye.xyz * near_point.w;
    float forward = dot(ray, camera.clip[3].xyz);
    if (forward <= 0.0) return center;
    float4 clip = mul(history.previous, float4(camera.eye.xyz + ray * (z / forward),1));
    if (clip.w <= 0.0) return center;
    float2 uv = 0.5 + clip.xy * float2(0.5,-0.5) / clip.w;
    if (any(uv <= 0.0) || any(uv >= 1.0)) return center;
    float4 old = previous.SampleLevel(linear_clamp,uv,0);
    if (abs(old.w - clip.w) > clip.w * 0.01) return center;

    // 用当前邻域的一、二阶矩限制重投影。保留中心样本以免裁掉孤立亮点。
    float3 mean = 0.0, moment = 0.0;
    [unroll] for (int y = -1; y <= 1; ++y) {
        [unroll] for (int x = -1; x <= 1; ++x) {
            int2 p = clamp(pixel + int2(x,y), int2(0,0), size-1);
            float3 v = current.Load(int3(p,0)).rgb;
            mean += v;
            moment += v*v;
        }
    }
    mean /= 9.0;
    float3 deviation = sqrt(max(moment / 9.0 - mean*mean, 0.0));
    float3 limited = clamp(old.rgb, min(center,mean-deviation), max(center,mean+deviation));
    float3 difference = abs(old.rgb - limited);
    float rejection = saturate(max(difference.r, max(difference.g,difference.b)) * 4.0);
    float weight = 0.75 * (1.0 - rejection);
#ifdef FF_TRANSPARENT_HISTORY
    weight *= history_weight.Load(int3(pixel/4,0));
#endif
    return lerp(center, limited, weight);
}

TemporalOutput ff_temporal(float4 position : SV_Position) {
    int2 pixel = int2(position.xy);
    uint width, height;
    current.GetDimensions(width,height);
    float z = scene_z.Load(int3(pixel,0));
    float4 color = current.Load(int3(pixel,0));
    // 固定相机的两次投影分别偏移 ±1/4 像素。混合相邻原始样本，避免循环混入同一相位。
    bool pair = history.valid.z != 0;
    float3 filtered = pair ? 0.5 * (color.rgb + previous.Load(int3(pixel,0)).rgb)
                           : ff_reproject(pixel,int2(width,height),z,color.rgb);
    TemporalOutput output;
    output.display = float4(filtered,color.a);
    output.next = float4(pair ? color.rgb : filtered, z <= 65504.0 ? z : 0.0);
    return output;
}
