[[vk::binding(0, 3)]] Texture2D<float4> engine_receiver_normal_buffer;
[[vk::binding(4, 3)]] Texture2D<float2> engine_receiver_depth_valid_buffer;

float3 engine_receiver_normal_at(int3 pixel) {
    return engine_receiver_normal_buffer.Load(pixel).xyz;
}

bool engine_receiver_valid_at(int3 pixel) {
    return engine_receiver_depth_valid_buffer.Load(pixel).y != 0.0;
}
