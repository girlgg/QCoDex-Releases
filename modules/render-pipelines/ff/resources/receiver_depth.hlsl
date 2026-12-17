// 普通相机投影的齐次 w 与轴向距离成正比。深度以源场景单位表示。
struct FFReceiverView {
    column_major float4x4 model;
    column_major float4x4 view_projection;
    column_major float4x4 inverse_view_projection;
};
[[vk::binding(0, 0)]] ConstantBuffer<FFReceiverView> view;
#ifdef FF_MULTISAMPLE
[[vk::binding(116, 0)]] Texture2DMS<float2> receiver;
#else
[[vk::binding(116, 0)]] Texture2D<float2> receiver;
#endif

float ff_unit_scale() {
    return length(float3(view.model[0][0], view.model[1][0], view.model[2][0]));
}

float ff_view_distance(float2 surface) {
    if (surface.y == 0) return 0.0;
    float inverse_w = view.inverse_view_projection[3][2] * surface.x + view.inverse_view_projection[3][3];
    return rcp(max(1e-8, ff_unit_scale() * inverse_w));
}

float ff_depth_base(float4 position : SV_Position) : SV_Target0 {
    int2 p = int2(position.xy);
#ifdef FF_MULTISAMPLE
    uint width, height, samples;
    receiver.GetDimensions(width, height, samples);
    float depth = 0.0;
    for (uint i = 0; i < samples; ++i) {
        depth = max(depth, ff_view_distance(receiver.Load(p, i)));
    }
    return depth;
#else
    return ff_view_distance(receiver.Load(int3(p, 0)));
#endif
}

[[vk::binding(118, 0)]] Texture2D<float> ff_depth_input;
float ff_depth_reduce(float4 position : SV_Position) : SV_Target0 {
    uint w, h;
    ff_depth_input.GetDimensions(w, h);
    int2 p = int2(position.xy) * 2;
    int2 q = min(p + 1, int2(w, h) - 1);
    return max(max(ff_depth_input.Load(int3(p, 0)), ff_depth_input.Load(int3(q.x, p.y, 0))),
               max(ff_depth_input.Load(int3(p.x, q.y, 0)), ff_depth_input.Load(int3(q, 0))));
}
