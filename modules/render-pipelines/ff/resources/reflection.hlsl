// 历史图保存未预曝光的线性辐射。复用视图提交代次，禁止同帧读回。
struct ReflectionHistory { column_major float4x4 previous; uint4 valid; };
[[vk::binding(160,0)]] ConstantBuffer<ReflectionHistory> reflection_history;
[[vk::binding(161,0)]] Texture2D<float4> reflection_hits;
[[vk::binding(162,0)]] Texture2D<float4> reflection_0;
[[vk::binding(163,0)]] Texture2D<float4> reflection_1;
[[vk::binding(164,0)]] Texture2D<float4> reflection_2;
[[vk::binding(165,0)]] Texture2D<float4> reflection_3;
[[vk::binding(166,0)]] Texture2D<float4> reflection_4;

[[vk::binding(167,0)]] Texture2D<float4> reflection_previous;

float3 ff_history_level(float2 uv, uint level) {
    switch (level) {
    case 0: return reflection_0.SampleLevel(map_reflection_sampler,uv,0).rgb;
    case 1: return reflection_1.SampleLevel(map_reflection_sampler,uv,0).rgb;
    case 2: return reflection_2.SampleLevel(map_reflection_sampler,uv,0).rgb;
    case 3: return reflection_3.SampleLevel(map_reflection_sampler,uv,0).rgb;
    default: return reflection_4.SampleLevel(map_reflection_sampler,uv,0).rgb;
    }
}

// 5590 取四层追踪的透视权重。7330 改用盒交点，不读遮挡物的追踪结果。
float4 ff_screen_reflection(float3 world, float3 ray, float gloss, float3 response,
        uint2 pixel, bool paired, float box_distance) {
    if (!reflection_history.valid.x) return 0;
    float4 start = mul(reflection_history.previous,float4(world,1));
    float4 direction = mul(reflection_history.previous,float4(ray,0));
    float confidence = saturate(8*direction.w);
    if (start.w<=0 || confidence<=0) return 0;
    float distance;
    if (paired) {
        float peak = max(response.x,max(response.y,response.z));
        confidence *= saturate(10*gloss*(1+peak)-4);
        if (confidence<=0) return 0;
        float noise = frac(52.9829189*frac(dot(pixel,float2(0.06711056,0.00583715))));
        uint layer = min(3u,uint(saturate((0.99-gloss)/0.39)*3+noise));
        float hit = reflection_hits.Load(int3(pixel/4,0))[layer];
        if (!isfinite(hit) || hit<=0 || hit>=1) return 0;
        distance = start.w*(1-hit)/(hit*direction.w);
    } else {
#ifdef FF_EXTINCTION
        if (params.extinction_mode != 4u || box_distance<=0) return 0;
        distance = box_distance*length(engine_column4(frame.model,0).xyz);
#else
        return 0;
#endif
    }
    float4 end = start + direction*distance;
    float2 uv = 0.5 + float2(0.5,-0.5)*end.xy/end.w;
    if (any(uv<=0) || any(uv>=1)) return 0;
    // 产品历史的 alpha 为上帧轴深。盒交点和低分辨率射线都有可能投到前景遮挡物上。
    uint width,height;
    reflection_previous.GetDimensions(width,height);
    float depth = reflection_previous.Load(int3(uv*float2(width,height),0)).w;
    if (depth<=0) return 0;
    float relative = abs(depth-end.w)/end.w;
    confidence *= 1-smoothstep(0.01,0.05,relative);
    if (confidence<=0) return 0;
    float2 edge = saturate(1-2*uv);
    float2 fade = 1-edge*edge;
    confidence *= saturate(2*fade.x*fade.y);
    float rough = 1-gloss;
    float exponent = -0.0847393*rough*rough*(end.w-start.w)*160 /
        max(1e-6,2*end.w/length(frame.view_projection[0].xyz));
    float lod = 4*saturate(1.01835*(1-exp2(exponent)));
    uint level = uint(lod);
    float3 color = lerp(ff_history_level(uv,level),ff_history_level(uv,level+1),frac(lod));
    return float4(color,confidence);
}
