// VS 6f0cfa2f / 721c77ae、PS 63edcd35 使用 96 字节实例记录和第六个附件。
#define BF_PAINT 1
struct BfPaintBuffer {
    float4 primary : SV_Target0;
    float4 color : SV_Target1;
    float4 attributes : SV_Target2;
    float4 radiance : SV_Target3;
    uint4 auxiliary : SV_Target4;
    uint4 second : SV_Target5;
};

// 63edcd35 %692..765。第二层使用独立的主轴、12 位分量及 8 位光滑度。
uint4 bfPackPaint(float3 normal, float scalar) {
    float3 n = normalize(normal);
    uint axis;
    float2 projected = bfProjectNormal(n, axis);
    uint face = 2 * axis + uint(n[axis] < 0);
    uint2 quantized = uint2(saturate(projected * 0.707106769 + 0.5) * 4095 + 0.5);
    uint packed = quantized.x | (quantized.y << 12) | (uint(saturate(scalar) * 255 + 0.5) << 24);
    return uint4(0xb4b4, 0xb400 | face, packed >> 16, packed & 65535);
}
