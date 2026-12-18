// 7044 / 7395 的 2x2 均值。奇数边缘延拓。
[[vk::binding(1,0)]] Texture2D<float4> source_hdr;
float4 ff_reduce_hdr(float4 position : SV_Position) : SV_Target0 {
    uint w,h;
    source_hdr.GetDimensions(w,h);
    int2 p = int2(position.xy)*2;
    int2 q = min(p+1,int2(w,h)-1);
    float3 sum = source_hdr.Load(int3(p,0)).rgb + source_hdr.Load(int3(q,0)).rgb
        + source_hdr.Load(int3(q.x,p.y,0)).rgb + source_hdr.Load(int3(p.x,q.y,0)).rgb;
    return float4(clamp(sum*0.25,0,32255),1);
}

[[vk::binding(2,0)]] SamplerState history_filter;
// 7056 的旋转双环，半径以目标像素计。
float4 ff_reduce_ring(float4 position : SV_Position) : SV_Target0 {
    uint w,h;
    source_hdr.GetDimensions(w,h);
    float2 scale = rcp(ceil(0.5*float2(w,h)));
    float noise = frac(52.9829189*frac(dot(position.xy,float2(0.06711056,0.00583715))));
    float3 color = 0.479925*source_hdr.SampleLevel(history_filter,position.xy*scale,0).rgb;
    [unroll]
    for (uint i=0;i<8;++i) {
        float angle = (noise+1+2*i)*0.39269908;
        float radius = (i&1) ? 0.939981 : 1.88648;
        float weight = (i&1) ? 0.302964 : 0.0759475;
        float2 at = position.xy + radius*float2(sin(angle),cos(angle));
        color += weight*source_hdr.SampleLevel(history_filter,at*scale,0).rgb;
    }
    return float4(clamp(0.501110*color,0,32255),1);
}

// 四级逐轴归一化核。常量取自 7080、7118、7154、7190 的滤波参数。
static const float kernels[4][12] = {
    {0.163053,0.150677,0.118904,0.080127,0.046109,0.022657,0,0,0,0,0,0},
    {0.123271,0.117780,0.102733,0.081803,0.059464,0.039460,0.023905,0.013220,0,0,0,0},
    {0.099094,0.096204,0.088030,0.075921,0.061714,0.047282,0.034143,0.023238,0.014907,0.009013,0,0},
    {0.082844,0.081142,0.076245,0.068730,0.059437,0.049311,0.039247,0.029967,0.021951,0.015425,0.010399,0.006725}
};
float4 ff_gaussian(float2 p, int2 axis) {
    uint w,h;
    source_hdr.GetDimensions(w,h);
    int2 pixel = int2(p);
    float3 sum = source_hdr.Load(int3(pixel,0)).rgb * kernels[FF_KERNEL][0];
    [unroll]
    for (int i=1;i<=5+2*FF_KERNEL;++i) {
        int2 a = max(0,pixel-axis*i);
        int2 b = min(int2(w,h)-1,pixel+axis*i);
        sum += kernels[FF_KERNEL][i]*(source_hdr.Load(int3(a,0)).rgb+source_hdr.Load(int3(b,0)).rgb);
    }
    return float4(sum,1);
}
float4 ff_blur_x(float4 p : SV_Position) : SV_Target0 { return ff_gaussian(p.xy,int2(1,0)); }
float4 ff_blur_y(float4 p : SV_Position) : SV_Target0 { return ff_gaussian(p.xy,int2(0,1)); }
