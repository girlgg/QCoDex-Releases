[[vk::binding(0,3)]] Texture2D<float4> g_normal;
[[vk::binding(1,3)]] Texture2D<float4> g_diffuse;
[[vk::binding(2,3)]] Texture2D<float4> g_f0;
[[vk::binding(3,3)]] Texture2D<float4> g_emission;
[[vk::binding(4,3)]] Texture2D<float2> g_depth_valid;
float4 fs_deferred(float4 pixel:SV_Position):SV_Target0{
    int3 at=int3(int2(pixel.xy),0);float2 depth_valid=g_depth_valid.Load(at);if(depth_valid.y==0.0)discard;
    float2 uv=pixel.xy/float2(frame.viewport.xy);
    float4 world=mul(frame.inverse_view_projection,float4(uv*float2(2,-2)+float2(-1,1),depth_valid.x,1));
    float3 position=world.xyz/world.w;
    float4 normal=g_normal.Load(at),diffuse=g_diffuse.Load(at),f0=g_f0.Load(at),emission=g_emission.Load(at);
    MaterialSurfaceResponse a=(MaterialSurfaceResponse)0;a.normal=normal.xyz;a.roughness=normal.w;a.diffuse=diffuse.xyz;
    a.occlusion=diffuse.w;a.f0=f0.xyz;a.emission=emission.xyz;a.model=uint(f0.w);
    float mode=frame.environment.w;float3 lit;
    if(mode>=1.0&&mode<=6.0){
        if(mode==1)lit=a.model==1?a.emission:a.diffuse;else if(mode==2)lit=normalize(a.normal)*0.5+0.5;
        else if(mode==3)lit=a.roughness;else if(mode==4)lit=a.f0;else if(mode==5)lit=a.occlusion;else lit=a.emission;
    }else lit=a.model==1?a.emission:material_surface_lighting(position,normalize(frame.camera_exposure.xyz-position),a);
    return float4(lerp(lit,float3(1.0,0.45,0.04),emission.w*0.24),1);
}
