// bf1a260b %5..67，16×16。保留原始编号，只有查表的编号限制在 0..5。
[[vk::binding(0, 0)]] Texture2D<float4> primary;
[[vk::binding(1, 0)]] RWTexture2D<float> basis;
[[vk::binding(2, 0)]] RWTexture2D<float4> linearNormal;

[numthreads(16, 16, 1)]
void copyNormalBasis(uint3 id : SV_DispatchThreadID) {
    uint width, height;
    primary.GetDimensions(width, height);
    if (id.x >= width || id.y >= height) {
        return;
    }
    float4 packed = primary.Load(int3(id.xy, 0));
    uint code = (uint(packed.w * 3 + 0.5) << 1) | uint(packed.z > 0.5);
    basis[id.xy] = float(code) / 6;
    uint face = min(code, 5u);
    float2 p = packed.xy * 2 - 1;
    float side = (face & 1) ? -1 : 1;
    float z = side * sqrt(1 - saturate(dot(p, p)));
    float3 n = face < 2 ? float3(z, -p.y, -side * p.x)
        : face < 4 ? float3(p.x, z, side * p.y) : float3(side * p.x, -p.y, z);
    linearNormal[id.xy] = float4(0.5 * n + 0.5, 1);
}
