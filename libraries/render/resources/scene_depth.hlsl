// Opaque-only view-depth reconstruction; this pass has its own bindings so the
// scene depth being written never appears as an input attachment.
struct DepthFrame {
    column_major float4x4 model;
    column_major float4x4 view_projection;
    column_major float4x4 inverse_view_projection;
    float4 camera_exposure;
    float4 environment;
    float4 diffuse_sh[9];
    uint4 light_count;
    uint4 viewport;
};
[[vk::binding(0, 0)]] ConstantBuffer<DepthFrame> frame;
[[vk::binding(1, 0)]] Texture2D<float> opaque_depth_single;
[[vk::binding(2, 0)]] Texture2DMS<float> opaque_depth_msaa;
[[vk::binding(3, 0)]] Texture2D<uint4> opaque_visibility_single;
[[vk::binding(4, 0)]] Texture2DMS<uint4> opaque_visibility_msaa;
float4 vs_scene_depth(uint index : SV_VertexID) : SV_Position {
    const float2 positions[3] = {float2(-1.0, -3.0), float2(3.0, 1.0), float2(-1.0, 1.0)};
    return float4(positions[index], 0.0, 1.0);
}
float preview_view_depth(float2 pixel_center, uint2 extent, float depth) {
    if (depth <= 0.0) return asfloat(0x7f7fffffu);
    float2 uv = pixel_center / float2(extent);
    float2 ndc = float2(uv.x * 2.0 - 1.0, 1.0 - uv.y * 2.0);
    float4 world_h = mul(frame.inverse_view_projection, float4(ndc, depth, 1.0));
    float3 world = world_h.xyz / world_h.w;
    float4 near_point = mul(frame.inverse_view_projection, float4(0.0, 0.0, 1.0, 1.0));
    float4 far_point = mul(frame.inverse_view_projection, float4(0.0, 0.0, 0.0, 1.0));
    float3 forward = normalize(far_point.xyz * near_point.w - near_point.xyz * far_point.w);
    return dot(world - frame.camera_exposure.xyz, forward);
}
float fs_depth_single(float4 position : SV_Position) : SV_Target0 {
    uint width, height; opaque_depth_single.GetDimensions(width, height);
    return preview_view_depth(position.xy, uint2(width, height), opaque_depth_single.Load(int3(int2(position.xy), 0)));
}
float fs_depth_msaa(float4 position : SV_Position) : SV_Target0 {
    uint width, height, count; opaque_depth_msaa.GetDimensions(width, height, count);
    float nearest = 0.0;
    for (uint sample = 0u; sample < count; ++sample) nearest = max(nearest, opaque_depth_msaa.Load(int2(position.xy), sample));
    return preview_view_depth(position.xy, uint2(width, height), nearest);
}
uint2 sample_grid_shape(uint samples) {
    switch (samples) {
    case 1u: return uint2(1u, 1u);
    case 2u: return uint2(2u, 1u);
    case 4u: return uint2(2u, 2u);
    case 8u: return uint2(4u, 2u);
    default: return uint2(0u, 0u);
    }
}
float2 fs_sample_depth_single(float4 position : SV_Position) : SV_Target0 {
    uint width, height; opaque_depth_single.GetDimensions(width, height);
    int2 pixel = int2(position.xy); float depth = opaque_depth_single.Load(int3(pixel, 0));
    return float2(preview_view_depth(float2(pixel) + 0.5, uint2(width, height), depth), depth);
}
float2 fs_sample_depth_msaa(float4 position : SV_Position) : SV_Target0 {
    uint width, height, count; opaque_depth_msaa.GetDimensions(width, height, count);
    uint2 shape = sample_grid_shape(count), grid_pixel = uint2(position.xy);
    uint2 pixel = grid_pixel / shape, cell = grid_pixel % shape;
    // Subcells encode actual sample IDs, not hardware subpixel positions.
    uint sample = cell.y * shape.x + cell.x;
    float depth = opaque_depth_msaa.Load(int2(pixel), sample);
    return float2(preview_view_depth(float2(pixel) + 0.5, uint2(width, height), depth), depth);
}
uint4 fs_visibility_single(float4 position : SV_Position) : SV_Target0 {
    return opaque_visibility_single.Load(int3(int2(position.xy), 0));
}
uint4 fs_visibility_msaa(float4 position : SV_Position) : SV_Target0 {
    uint width, height, count; opaque_visibility_msaa.GetDimensions(width, height, count);
    uint2 shape = sample_grid_shape(count), grid_pixel = uint2(position.xy);
    uint2 pixel = grid_pixel / shape, cell = grid_pixel % shape;
    return opaque_visibility_msaa.Load(int2(pixel), cell.y * shape.x + cell.x);
}
