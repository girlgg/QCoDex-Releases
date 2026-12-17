// 分离分量已乘过一次开方底色。普通前景通过最终身份使后方记录失效。
#ifdef FF_MULTISAMPLE
#define FF_IMAGE Texture2DMS
#define FF_LOAD(tex,p,s) tex.Load(p,s)
#else
#define FF_IMAGE Texture2D
#define FF_LOAD(tex,p,s) tex.Load(int3(p,0))
#endif
[[vk::binding(0, 0)]] FF_IMAGE<float4> diffuse;
[[vk::binding(1, 0)]] FF_IMAGE<float4> albedo;
[[vk::binding(2, 0)]] FF_IMAGE<float2> auxiliary;
[[vk::binding(3, 0)]] FF_IMAGE<uint> owner;
[[vk::binding(4, 0)]] FF_IMAGE<uint4> visibility;

bool ff_separated(int2 pixel, uint sample_id, float2 aux) {
    return max(aux.x, aux.y) >= 1.0/255.0 &&
           FF_LOAD(owner,pixel,sample_id) == FF_LOAD(visibility,pixel,sample_id).y;
}

struct DiffusionView {
    column_major float4x4 model;
    column_major float4x4 view_projection;
};
[[vk::binding(5, 0)]] ConstantBuffer<DiffusionView> view;

float3 ff_burley_cdf(float3 x) {
    return saturate(1.0 - 0.25 * exp(-x) - 0.75 * exp(-x/3.0));
}

float ff_burley_inverse(float u) {
    float a = max(1.0 - u, 1e-6);
    float c = pow(1.0 + 4.0*a*(2.0*a+sqrt(1.0+4.0*a*a)), 1.0/3.0);
    return 3.0*log((1.0 + c + rcp(c))/(4.0*a));
}

float3 ff_profile(float3 scale, float radius) {
    return scale * (exp(-scale*radius) + exp(-scale*radius/3.0));
}

// 投影到来源单位。预览采用稳定的采样相位，避免静止相机随帧闪动。
float3 ff_diffusion(int2 pixel, float4 center, float3 a, float3 distance) {
    uint width, height;
#ifdef FF_MULTISAMPLE
    uint samples;
    diffuse.GetDimensions(width,height,samples);
#else
    diffuse.GetDimensions(width,height);
#endif
    float unit = length(float3(view.model[0][0],view.model[1][0],view.model[2][0]));
    float z = rcp(max(abs(center.w)*unit,1e-8));
    float pitch = 2.0*z/max(height*length(view.view_projection[1].xyz),1e-6);
    float3 q = a*a - 0.33;
    float3 scale = (3.5 + 100.0*q*q*q*q)/max(distance,1e-4);
    float3 inner = ff_burley_cdf(0.5*pitch*scale);
    bool mis = center.w < 0;
    float3 outer = mis ? ff_burley_cdf(12.0*pitch*scale) : 1.0.xxx;
    float3 mass = saturate(outer-inner);
    float largest = max(mass.x,max(mass.y,mass.z));
    uint count = uint(12.0*largest);
    if (!count) return center.rgb;
    float3 prob = distance / max(dot(distance,1.0.xxx),1e-6);
    float3 sum = 0, weights = 0, total = 0;
    float span = max(distance.x,max(distance.y,distance.z));
    float phase = frac(52.982*frac(dot(float2(pixel),float2(0.06711056,0.00583715))));
    [loop] for (uint i=0; i<count; ++i) {
        float pick = frac(phase + i*0.754877666);
        uint channel = mis ? (pick<prob.r ? 0 : (pick<prob.r+prob.g ? 1 : 2)) :
            (scale.r <= min(scale.g,scale.b) ? 0 : (scale.g <= scale.b ? 1 : 2));
        if (mass[channel] <= 0) continue;
        float t = (float(i)+phase)/float(count);
        float radius = ff_burley_inverse(inner[channel]+mass[channel]*t)/scale[channel];
        float angle = 6.2831853*phase + 2.3999632*i;
        int2 p = pixel + int2(round(radius*float2(cos(angle),sin(angle))/max(pitch,1e-7)));
        if (any(p<0) || any(p>=int2(width,height))) continue;
        if (!ff_separated(p,0,FF_LOAD(auxiliary,p,0))) continue;
        float4 tap = FF_LOAD(diffuse,p,0);
        float dz = z - rcp(max(abs(tap.w)*unit,1e-8));
        float3 profile = ff_profile(scale,radius);
        float3 pdf = profile / max(mass,1e-6);
        float den = mis ? dot(prob,pdf) : pdf[channel];
        if (den <= 0) continue;
        float3 w = profile / den;
        total += w;
        if (mis) {
            float d = dz/max(span,1e-4);
            w *= exp(-d*d);
        } else {
            w = ff_profile(scale,length(float2(radius,dz))) / den;
        }
        weights += w;
        sum += tap.rgb*w;
    }
    float3 filtered;
    if (mis) {
        float3 coverage = weights * mass / max(total,1e-6);
        filtered = lerp(center.rgb,sum/max(weights,1e-6),step(1e-4,coverage));
    } else {
        filtered = (sum + center.rgb*1e-4)/(weights + 1e-4);
    }
    return (inner*center.rgb + mass*filtered)/max(inner+mass,1e-6);
}

#ifdef FF_MULTISAMPLE
float4 ff_resolve(float4 position : SV_Position, uint sample_id : SV_SampleIndex) : SV_Target0 {
#else
float4 ff_resolve(float4 position : SV_Position) : SV_Target0 {
    uint sample_id = 0;
#endif
    int2 pixel = int2(position.xy);
    float2 aux = FF_LOAD(auxiliary,pixel,sample_id);
    if (!ff_separated(pixel,sample_id,aux)) discard;
    float4 base = FF_LOAD(albedo,pixel,sample_id);
    float4 light = FF_LOAD(diffuse,pixel,sample_id);
    float3 filtered = ff_diffusion(pixel,light,base.rgb,2.0*float3(base.a,aux));
    return float4(filtered * base.rgb, 0.0);
}
