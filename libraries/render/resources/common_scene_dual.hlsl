// Explicit dual-frequency carrier. Center and sample lanes remain distinct.
struct VertexOutputDual {
    [[vk::ext_decorate(18)]] precise float4 clip_position : SV_Position;
    [[vk::location(0)]] linear float3 world_position : TEXCOORD0;
    [[vk::location(1)]] linear float3 world_normal : TEXCOORD1;
    [[vk::location(2)]] linear float4 world_tangent : TEXCOORD2;
    [[vk::location(3)]] linear float2 uv : TEXCOORD3;
    [[vk::location(4)]] linear float4 color : COLOR0;
    [[vk::location(5)]] linear float3 model_position : TEXCOORD4;
    [[vk::location(6)]] sample float3 sample_world_position : TEXCOORD5;
    [[vk::location(7)]] sample float3 sample_world_normal : TEXCOORD6;
    [[vk::location(8)]] sample float4 sample_world_tangent : TEXCOORD7;
    [[vk::location(9)]] sample float2 sample_uv : TEXCOORD8;
    [[vk::location(10)]] sample float4 sample_color : COLOR1;
    [[vk::location(11)]] sample float3 sample_model_position : TEXCOORD9;
    [[vk::location(12)]] linear float4 center_clip_position : TEXCOORD10;
    [[vk::location(13)]] nointerpolation float3 object_axis_x : TEXCOORD11;
    [[vk::location(14)]] nointerpolation float3 object_axis_y : TEXCOORD12;
    [[vk::location(15)]] nointerpolation float4 object_axis_z : TEXCOORD13;
    [[vk::location(17)]] nointerpolation uint baked_sample : TEXCOORD16;
    [[vk::location(24)]] nointerpolation float2 source_instance_xy : TEXCOORD23;
#ifdef QCODEX_MAP_SURFACE_LIGHTMAP
    [[vk::location(19)]] sample float2 lightmap_uv : TEXCOORD18;
#endif
};
VertexOutputDual vs_main_dual(VertexInput input) {
    VertexOutput v = engine_vertex_values(input); VertexOutputDual output;
    output.clip_position = v.clip_position; output.world_position = v.world_position;
    output.world_normal = v.world_normal; output.world_tangent = v.world_tangent;
    output.uv = v.uv; output.color = v.color; output.model_position = v.model_position;
    output.sample_world_position = v.world_position; output.sample_world_normal = v.world_normal;
    output.sample_world_tangent = v.world_tangent; output.sample_uv = v.uv;
    output.sample_color = v.color; output.sample_model_position = v.model_position;
    output.center_clip_position = v.clip_position; output.object_axis_x = v.object_axis_x;
    output.object_axis_y = v.object_axis_y; output.object_axis_z = v.object_axis_z;
    output.baked_sample = v.baked_sample;
    output.source_instance_xy = v.source_instance_xy;
#ifdef QCODEX_MAP_SURFACE_LIGHTMAP
    output.lightmap_uv = v.lightmap_uv;
#endif
    return output;
}
