[[vk::binding(0,3)]] Texture2D<float4> g_normal;
[[vk::binding(1,3)]] Texture2D<float4> g_diffuse;
[[vk::binding(2,3)]] Texture2D<float4> g_f0;
[[vk::binding(3,3)]] Texture2D<float4> g_emission;
[[vk::binding(4,3)]] Texture2D<float2> g_depth_valid;
[[vk::binding(5, 3)]] Texture2D<float4> g_receiver_normal;
[[vk::binding(6, 3)]] Texture2D<float4> g_receiver_smoothness;
[[vk::binding(7, 3)]] Texture2D<float4> g_receiver_color;
[[vk::binding(8, 3)]] Texture2D<float4> g_receiver_metalness;
[[vk::binding(9, 3)]] Texture2D<float4> g_receiver_source;

float4 shade_deferred(float4 pixel, float4 overlay, bool independent_smoothness = false,
    float4 smoothness = 0.0, float4 color = 0.0, float4 metalness = 0.0,
    float4 source_material = float4(0.0, 0.0, 0.0, -1.0)) {
    int3 at=int3(int2(pixel.xy),0);float2 depth_valid=g_depth_valid.Load(at);if(depth_valid.y==0.0)discard;
    float2 uv=pixel.xy/float2(frame.viewport.xy);
    float4 world=mul(frame.inverse_view_projection,float4(uv*float2(2,-2)+float2(-1,1),depth_valid.x,1));
    float3 position=world.xyz/world.w;
    float4 normal=g_normal.Load(at),diffuse=g_diffuse.Load(at),f0=g_f0.Load(at),emission=g_emission.Load(at);
    if (overlay.a > 0.0) {
        const float3 source_normal = mul(transpose(frame.model_direction), normal.xyz);
        const float3x3 basis = receiver_normal_basis(receiver_normal_face(source_normal));
        const float3 initial = float3(receiver_normal_encode(normalize(source_normal), basis), 1.0 - normal.w);
        const float3 merged = overlay.rgb + initial * (1.0 - overlay.a);
        normal.xyz = mul(frame.model_direction, receiver_normal_decode(merged.rg, basis));
        if (!independent_smoothness) {
            normal.w = 1.0 - saturate(merged.b);
        }
    }
    if (smoothness.a > 0.0) {
        normal.w = 1.0 - saturate(smoothness.r + (1.0 - normal.w) * (1.0 - smoothness.a));
    }
    if (source_material.a >= 0.0 && color.a > 0.0) {
        const float3 base = saturate(color.rgb + source_material.rgb * (1.0 - color.a));
        const float metallic = saturate(metalness.r + source_material.a * (1.0 - metalness.a));
        diffuse.xyz = base * (1.0 - metallic);
        const float dielectric_f0 = depth_valid.y - 1.0;
        f0.xyz = lerp(dielectric_f0.xxx, base, metallic);
    }
    MaterialSurfaceResponse a=(MaterialSurfaceResponse)0;a.normal=normal.xyz;a.roughness=normal.w;a.diffuse=diffuse.xyz;
    a.occlusion=diffuse.w;a.f0=f0.xyz;a.emission=emission.xyz;a.model=uint(f0.w);
    float mode=frame.environment.w;float3 lit;
    if(mode>=1.0&&mode<=6.0){
        if(mode==1)lit=a.model==1?a.emission:a.diffuse;else if(mode==2)lit=normalize(a.normal)*0.5+0.5;
        else if(mode==3)lit=a.roughness;else if(mode==4)lit=a.f0;else if(mode==5)lit=a.occlusion;else lit=a.emission;
    }else lit=a.model==1?a.emission:material_surface_lighting(position,normalize(frame.camera_exposure.xyz-position),a);
    return float4(lerp(lit,float3(1.0,0.45,0.04),emission.w*0.24),1);
}

float4 fs_deferred(float4 pixel : SV_Position) : SV_Target0 {
    return shade_deferred(pixel, 0.0);
}

float4 fs_deferred_receiver_normal(float4 pixel : SV_Position) : SV_Target0 {
    return shade_deferred(pixel, g_receiver_normal.Load(int3(int2(pixel.xy), 0)));
}

float4 fs_deferred_receiver_material(float4 pixel : SV_Position) : SV_Target0 {
    const int3 at = int3(int2(pixel.xy), 0);
    return shade_deferred(pixel, g_receiver_normal.Load(at), true, g_receiver_smoothness.Load(at),
        g_receiver_color.Load(at), g_receiver_metalness.Load(at), g_receiver_source.Load(at));
}
