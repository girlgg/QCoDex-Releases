// 场景颜色链按层读取前一级，横纵滤波共用同一份积分权重。
#ifdef OFFSET_FILTER
[[vk::binding(0,0)]] Texture2D<float4> source;
[[vk::binding(1,0)]] RWTexture2D<float4> target;
[[vk::binding(2,0)]] SamplerState linearClamp;
struct Kernel {
    uint radius;
    float spacing;
    float2 padding;
    float4 weight[129];
};
[[vk::binding(3,0)]] ConstantBuffer<Kernel> kernel;
[numthreads(8,8,1)]
void downsample(uint2 pos : SV_DispatchThreadID) {
    uint w,h;
    target.GetDimensions(w,h);
    if (any(pos >= uint2(w,h))) return;
    float2 texel = rcp(float2(w,h));
    float2 center = float2(pos) + .5;
    float2 uv = center * texel;
    float noise = frac(52.9829189 * frac(dot(center, float2(.06711056, .00583715))));
    float3 sum = source.SampleLevel(linearClamp, uv, 0).rgb * .479925;
    [unroll] for (uint i=0; i<8; ++i) {
        float angle = (noise + 1 + 2*i) * .3926990817;
        float2 shift = float2(sin(angle), cos(angle)) * texel * kernel.spacing;
        bool inner = (i & 1) != 0;
        float2 coord = uv + shift * (inner ? .939981 : 1.88648);
        sum += source.SampleLevel(linearClamp, coord, 0).rgb * (inner ? .302964 : .0759475);
    }
    target[pos] = float4(clamp(sum * .50111, -32255., 32255.), 1);
}

float weight(uint i) {
    return kernel.weight[i>>2][i&3];
}
void blur(uint2 pos, int2 stepAxis) {
    uint w,h;
    target.GetDimensions(w,h);
    if (any(pos >= uint2(w,h))) return;
    float3 sum = source[pos].rgb * weight(0);
    int2 end = int2(w,h)-1;
    for (uint i=1; i<=kernel.radius; ++i) {
        int2 delta = stepAxis * int(i);
        int2 lo = max(int2(0,0), int2(pos)-delta);
        int2 hi = min(end, int2(pos)+delta);
        sum += (source[lo].rgb + source[hi].rgb) * weight(i);
    }
    target[pos] = float4(sum,1);
}
[numthreads(8,8,1)]
void vertical(uint2 pos : SV_DispatchThreadID) { blur(pos,int2(0,1)); }
[numthreads(8,8,1)]
void horizontal(uint2 pos : SV_DispatchThreadID) { blur(pos,int2(1,0)); }
#else
[[vk::binding(0,0)]] Texture2D<float4> scene;
#ifdef OFFSET_MS
[[vk::binding(1,0)]] Texture2DMS<float4> vectors;
#else
[[vk::binding(1,0)]] Texture2D<float4> vectors;
#endif
[[vk::binding(2,0)]] SamplerState linearClamp;
float4 screen(uint id : SV_VertexID) : SV_Position {
    return float4(float2(id==1 ? 3 : -1, id==2 ? 3 : -1),0,1);
}
float4 resolveOffset(float4 position : SV_Position
#ifdef OFFSET_MS
    ,uint sampleId : SV_SampleIndex
#endif
) : SV_Target0 {
    uint w,h;
    scene.GetDimensions(w,h);
#ifdef OFFSET_MS
    float4 v = vectors.Load(int2(position.xy),sampleId);
#else
    float4 v = vectors.Load(int3(position.xy,0));
#endif
    if (!v.w || !any(v.xyz)) discard;
    float2 uv = position.xy / float2(w,h);
    float a = saturate(v.w);
    return float4(scene.SampleLevel(linearClamp, uv + .1*v.xy, 5*v.z).rgb*a, a);
}
#endif
