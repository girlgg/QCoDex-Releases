// FF24 4872。预通道远深度使用源场景单位，四个分量保留透视插值的起点权重。
[[vk::binding(119,0)]] Texture2D<float> half_depth;
[[vk::binding(120,0)]] Texture2D<float> quarter_depth;
[[vk::binding(121,0)]] Texture2D<float> eighth_depth;
[[vk::binding(122,0)]] Texture2D<float> full_depth;
[[vk::binding(123,0)]] SamplerState depth_filter;
struct TraceHistory { column_major float4x4 previous; uint4 valid; };
[[vk::binding(124,0)]] ConstantBuffer<TraceHistory> trace_history;

float trace_depth(float2 uv, float level) {
    if (level >= 2.5) return eighth_depth.SampleLevel(depth_filter,uv,0);
    if (level >= 1.5) return quarter_depth.SampleLevel(depth_filter,uv,0);
    if (level >= 0.5) return half_depth.SampleLevel(depth_filter,uv,0);
    return full_depth.SampleLevel(depth_filter,uv,0);
}

float trace_fraction(float2 uv, float2 size, float z, float3 ray, float phase) {
    float4 end = mul(view.view_projection,float4(ray,0));
    if (end.w <= 1e-5) return 0;
    float2 delta = 0.5 + float2(0.5,-0.5)*end.xy/end.w - uv;
    float pixels = length(delta*size);
    if (pixels < 1) return 0;
    float last = z;
    [loop]
    for (uint i=0; i<=9; ++i) {
        float t = min(pow((float(i)+phase)/9.0,2.0),0.999939);
        float2 p = uv + delta*(t+rcp(pixels));
        if (any(p<=0) || any(p>=1)) break;
        float d = z/(1.0-t);
        float scene = trace_depth(p, pixels*t/32.0);
        float diff = d - scene*1.002;
        if (t*pixels>1 && scene>z && diff>0 && diff<max(48.0,0.95*(d-last))) {
            return 1.0-z/scene;
        }
        last = d;
    }
    return 0;
}

float4 ff_trace(float4 position : SV_Position) : SV_Target0 {
    const float miss = asfloat(0x7f800000u);
    if (trace_history.valid.x == 0) return miss;
    uint w,h;
    full_depth.GetDimensions(w,h);
    float2 size = float2(w,h);
    float2 noise = frac(52.9829189*frac(dot(floor(position.xy),float2(0.06711056,0.00583715))
        + float2(0,0.37)) + float(trace_history.valid.w%256u)*0.618034);
    int2 pixel = min(int2(size)-1,int2(position.xy)*4 + int2(noise*2));
#ifdef FF_MULTISAMPLE
    float2 surface = receiver.Load(pixel,0);
#else
    float2 surface = receiver.Load(int3(pixel,0));
#endif
    if (surface.y == 0) return -miss;
    float2 uv = (pixel+0.5)/size;
    float4 world = mul(view.inverse_view_projection,float4((uv-0.5)*float2(2,-2),surface.x,1));
    float4 eye = mul(view.inverse_view_projection,float4(0,0,1,0));
    if (world.w<=0 || abs(eye.w)<1e-8) return -miss;
    float3 v = normalize(eye.xyz/eye.w-world.xyz/world.w);
    float3 n = ff_unpack_normal(surface.y);
    float nv = saturate(dot(n,v));
    if (nv<=0) return -miss;
    float3 x = normalize(cross(abs(n.z)<0.99 ? float3(0,0,1) : float3(1,0,0),n));
    float3 y = cross(n,x);
    float z = ff_view_distance(surface);
    float4 alpha = float4(0.01,0.14,0.27,0.40);
    alpha *= alpha;
    float4 a2 = alpha*alpha;
    float4 smith = sqrt(nv*nv*(1-a2)+a2)+nv;
    float4 total = 0, sum = 0;
    [loop]
    for (uint i=0;i<4;++i) {
        float2 u = frac(noise+(i+1)*float2(0.819173,0.671044));
        // 将视线拉伸到各向同性半球，采可见微表面法线，再恢复原分布。
        float3 vh = normalize(float3(alpha[i]*float2(dot(x,v),dot(y,v)),nv));
        float3 t = vh.z<0.99999 ? normalize(float3(-vh.y,vh.x,0)) : float3(1,0,0);
        float2 disk = sqrt(u.x*(1-0.05*i))*float2(cos(6.283185*u.y),sin(6.283185*u.y));
        disk.y = lerp(sqrt(saturate(1-disk.x*disk.x)),disk.y,0.5+0.5*vh.z);
        float3 h = disk.x*t + disk.y*cross(vh,t) + sqrt(saturate(1-dot(disk,disk)))*vh;
        h = normalize(alpha[i]*(x*h.x+y*h.y)+n*max(0,h.z));
        float3 ray = reflect(-v,h);
        if (dot(ray,n)<=0) continue;
        float hit = trace_fraction(uv,size,z,ray,frac(noise.x+0.5));
        if (hit<=0) continue;
        float nh = saturate(dot(n,h));
        float4 denom = (1-nh*nh)+nh*nh*a2;
        float4 pdf = a2/max(denom*denom,1e-18)/smith;
        float4 weights = pdf/max(pdf[i],1e-12);
        sum += weights*hit;
        total += weights;
    }
    return any(total<=0) ? miss : 1-sum/total;
}
