// 27309814，0ab89c8f / f5227416 与 92bc633a / e27db89c。
// 两项技术各有 32 字节 cb1，set2 的 +64 来自同一实例字段。
[[vk::binding(0,1)]] cbuffer WaterScreen {
    uint4 surface_words[2];
    uint4 distortion_words[2];
    uint screen_word;
    uint draw_flags;
};
[[vk::binding(21,0)]] Texture2D<float> screenDepth;
[[vk::binding(22,0)]] Texture2D<float4> screenLine;

struct WaterPlane {
    float4 position : SV_Position;
    float3 uv : TEXCOORD0;
    nointerpolation float weight : TEXCOORD1;
};

// 92bc633a %57..112、%113..122、%177..213。在相机局部坐标直接投影近平面，
// 负高度视口完成 Y 翻转。工作台透视相机没有非对称偏移。
WaterPlane waterPlane(BfVertex input, float bias) {
    uint address = bfInstanceAddress(useInstanceAttribute ? input.attribute : input.instance);
    float2 p = bfHalf2(streams.Load(bfStreamOffset(address, 0) + input.vertex * 8));
    float z = depthProjection.x / (1 - depthProjection.y) + bias;
    WaterPlane result;
    result.position = float4(p * 1.01 * z, depthProjection.x + depthProjection.y * z, z);
    result.uv = float3(bfHalf2(streams.Load(bfStreamOffset(address, 3) + input.vertex * 4)), z);
    result.weight = asfloat(instanceRecords.Load(address + 64));
    return result;
}

WaterPlane waterScreenVertex(BfVertex input) {
    return waterPlane(input, asfloat(surface_words[1].x));
}

WaterPlane waterDistortionVertex(BfVertex input) {
    return waterPlane(input, asfloat(distortion_words[1].z));
}

// 未能生成水线的像素不参与任一技术的混合，保留此前写入的透明颜色或扭曲场。
float2 waterScreenBoundary(int2 p) {
    float4 field = screenLine.Load(int3(p, 0));
    if (field.w == 0) {
        discard;
    }
    return field.xy;
}

float waterAttenuation(int2 p, float density) {
    float z = depthProjection.x / (screenDepth.Load(int3(p, 0)) - depthProjection.y);
    return 1 - exp2(-1.442695022 * z * density);
}

// f5227416 %139..168。工作台关闭雾和天空距离衰减，曝光乘数为一。
float4 waterScreenForward(WaterPlane v) : SV_Target0 {
    int2 p = int2(v.position.xy);
    float4 tint = asfloat(surface_words[0]);
    float mask = waterScreenBoundary(p).y;
    float alpha = saturate(mask * waterAttenuation(p, tint.w)) * saturate(2 * v.weight);
    return float4(tint.xyz * alpha, alpha);
}

// e27db89c %139..206。B 为独立模糊量，即使权重为零也要执行。
float4 waterScreenDistortion(WaterPlane v) : SV_Target0 {
    int2 p = int2(v.position.xy);
    float4 a = asfloat(distortion_words[0]);
    float4 b = asfloat(distortion_words[1]);
    float2 boundary = waterScreenBoundary(p);
    float fade = waterAttenuation(p, b.x);
    float edge = saturate(abs(boundary.x) * a.x);
    float blur = saturate(max((a.z + fade) * boundary.y * a.w, (1 - edge * edge) * b.y));
    float side = saturate(1 - 4 * boundary.x * a.x);
    float amplitude = side * side * a.y * saturate(2 * v.weight - 1);
    float2 offset = float2(1 - 2 * v.uv.x, 0.2 - 0.4 * v.uv.y) * projectionScale.xy * amplitude;
    offset = clamp(0.5 * offset / v.uv.z, -distortionPack.xy, distortionPack.xy);
    float alpha = saturate(boundary.y * fade) * saturate(2 * v.weight);
    return float4(offset * distortionPack.zw + 0.5 * alpha, blur, alpha);
}
