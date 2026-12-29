// 体积的三个轴和半尺寸保持来源单位。预览面仅在独立粒子文档中使用。
struct ImpactView {
    column_major float4x4 model, vp, inverse_vp;
};
struct ImpactRecord {
    float4 center, axis, u, v, color, tint, ranges;
};
[[vk::binding(0,0)]] ConstantBuffer<ImpactView> camera;
[[vk::binding(1,0)]] StructuredBuffer<ImpactRecord> marks;
[[vk::binding(2,0)]] SamplerState linear_sampler;
[[vk::binding(3,0)]] Texture2D<float4> albedo_map;
[[vk::binding(4,0)]] Texture2D<float4> surface_map;
[[vk::binding(5,0)]] Texture2D<float4> coverage_map;
[[vk::binding(6,0)]] Texture2D<float4> modulation_map;
#ifdef FF_MULTISAMPLE
[[vk::binding(116,0)]] Texture2DMS<float2> receiver;
#else
[[vk::binding(116,0)]] Texture2D<float2> receiver;
#endif
struct Vertex {
    float4 position : SV_Position;
    nointerpolation uint index : TEXCOORD0;
    float2 ndc : TEXCOORD1;
};
Vertex mark_vertex(uint vertex : SV_VertexID, uint instance : SV_InstanceID) {
    ImpactRecord m = marks[instance];
    float2 lo = 1, hi = -1;
    float4x4 clip = mul(camera.vp,camera.model);
    [unroll] for (uint i=0;i<8;++i) {
        float3 p = m.center.xyz + m.axis.xyz * ((i&1)?abs(m.axis.w):-abs(m.axis.w))
            + m.u.xyz * ((i&2)?m.u.w:-m.u.w) + m.v.xyz * ((i&4)?m.v.w:-m.v.w);
        float4 c=mul(clip,float4(p,1));
        lo=min(lo,c.w>0?c.xy/c.w:float2(-1,-1));
        hi=max(hi,c.w>0?c.xy/c.w:float2(1,1));
    }
    Vertex o;
    o.ndc=float2(vertex==1||vertex==3||vertex==5?hi.x:lo.x,vertex==2||vertex>=4?hi.y:lo.y);
    o.position=float4(o.ndc,0,1);
    o.index=instance;
    return o;
}
float3 source_point(float2 ndc,float z) {
    float4 w=mul(camera.inverse_vp,float4(ndc,z,1));
    float3 p=w.xyz/w.w-float3(camera.model[0][3],camera.model[1][3],camera.model[2][3]);
    float3x3 axes=(float3x3)camera.model;
    return mul(p,axes)/dot(axes[0],axes[0]);
}
struct Result {
    float4 color : SV_Target0;
#ifndef IMPACT_PREVIEW
    float4 normal : SV_Target1;
    float4 surface : SV_Target2;
#endif
};
Result mark_fragment(Vertex i,uint sample_id : SV_SampleIndex) {
    ImpactRecord m=marks[i.index];
#ifdef IMPACT_BIRTH_ONLY
    if (m.axis.w >= 0) discard;
#endif
    float3 p;
    float facing=1;
#ifdef IMPACT_PREVIEW
    // 经过来源原点、垂直于投影方向的参考面，移动、旋转与深度越界仍由投影体决定。
    float3 a=source_point(i.ndc,1), b=source_point(i.ndc,0.5);
    float denom = dot(m.axis.xyz, b - a);
    if (abs(denom) < 1e-8) discard;
    p = a - (b - a) * (dot(m.axis.xyz, a) / denom);
#else
#ifdef FF_MULTISAMPLE
    float2 surface=receiver.Load(int2(i.position.xy),sample_id);
#else
    float2 surface=receiver.Load(int3(i.position.xy,0));
#endif
    if(surface.y==0 || (m.axis.w < 0 && frac(surface.y)==0)) discard;
    p=source_point(i.ndc,surface.x);
    uint packed=uint(surface.y)-1;
    float2 xy=float2(packed&255,packed>>8)*(2.0/255)-1;
    float3 n=float3(xy,1-abs(xy.x)-abs(xy.y));
    n.xy-=sign(n.xy)*max(-n.z,0);
    facing=saturate(dot(normalize(n),normalize(mul((float3x3)camera.model,m.axis.xyz))));
#endif
    float3 delta=p-m.center.xyz;
    float2 uv=0.5+float2(dot(delta,m.u.xyz),dot(delta,m.v.xyz))*0.5/float2(m.u.w,m.v.w);
    if(any(uv<0)||any(uv>=1)||abs(dot(delta,m.axis.xyz))>=abs(m.axis.w)) discard;
    float opacity=saturate(coverage_map.SampleLevel(linear_sampler,uv,0).r*m.color.a*facing);
    Result o=(Result)0;
#ifdef IMPACT_COLOR
    float4 albedo = albedo_map.SampleLevel(linear_sampler, uv, 0);
    float3 color = albedo.rgb;
#ifndef IMPACT_PREVIEW
    o.surface.r = saturate(albedo.a * m.ranges.x + m.ranges.y) * opacity;
#endif
    float modulation=modulation_map.SampleLevel(linear_sampler,uv,0).r;
    float3 tint=m.tint.rgb*m.color.rgb;
    color = decal_color(color, tint, modulation);
    o.color=float4(color*opacity,opacity);
#endif
#ifdef IMPACT_NORMAL
    float4 packed_surface = surface_map.SampleLevel(linear_sampler, uv, 0);
    float3 tangent = decal_normal(packed_surface.ga, m.center.w);
#ifndef IMPACT_PREVIEW
    o.surface.g = saturate(packed_surface.r * m.ranges.z + m.ranges.w) * opacity;
#endif
    float3 normal = m.axis.xyz * tangent.z - m.u.xyz * tangent.x + m.v.xyz * tangent.y;
    normal=normalize(mul((float3x3)camera.model,normal));
#ifdef IMPACT_PREVIEW
    float diffuse=saturate(dot(normal,normalize(float3(0.6,0.4,0.7))));
#ifdef IMPACT_COLOR
    o.color.rgb*=0.3+diffuse;
#else
    o.color=float4((0.15+diffuse).xxx*opacity,opacity);
#endif
#else
    o.normal=float4(normal*opacity,opacity);
#endif
#endif
#ifndef IMPACT_PREVIEW
    o.surface.a = opacity;
#endif
    return o;
}
