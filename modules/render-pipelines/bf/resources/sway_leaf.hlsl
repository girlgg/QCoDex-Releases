#define BF_SWAY_LEAF

// c6263419 %150..162、0f1d0b39 %136..157。t7 和 t8 保留独立的权重、相位。
float2 bfLeafWindPair(uint address, uint vertex, uint alternate) {
    uint slot = alternate != 0 ? 7 : 6;
    uint color = streams.Load(bfStreamOffset(address, slot) + 4 * vertex);
    return float2(color & 255, (color >> 8) & 255) / 255;
}

// c6263419 %204..265、%323..370。两路正弦取较大值，沿风向和法线上的投影共同偏移。
float3 bfLeafSway(float3 local, float3 axis, float2 pair, float4 wind) {
    precise float3 velocity = float3(wind.x, 1e-7, wind.z);
    precise float speed = sqrt(velocity.x * velocity.x + 1e-14 + velocity.z * velocity.z);
    precise float3 direction = normalize(velocity);
    precise float3 drive = (direction + axis * dot(direction, axis)) * 0.0125;
    precise float phase = wind.w + pair.y * 3.141592741;
    precise float a = length(local - float3(0, 3.650000095, 0)) * 9.174500465;
    precise float b = length(local - float3(0, 5, 0)) * 16.31254005;
    precise float first = sin(a - phase * 9.9124403 + sin(local.x * 3.099999905));
    precise float second = sin(b - phase * 13.99961376 + sin(local.x * 2));
    precise float amount = max(first * 0.5 + 0.5, second * 0.5 + 0.5);
    return drive * (speed * (pair.x * (amount * 0.8999999762)));
}
