// 235e08ea、729abce0。视图矩阵、眼点与偏置重定位到 BF 视图常量的同名值。
BfLayeredVertex rigidDecal(BfVertex input) {
    return bfLayeredVertex(input, true, 68, false);
}

// 0203ba07 不读取部件可见性位图。
BfLayeredVertex staticDecal(BfVertex input) {
    return bfLayeredVertex(input, false, 68, false);
}

[[vk::binding(19, 0)]] Texture2D<float> normalBasis;
[[vk::binding(1, 1)]] Texture2D<float4> opacityMap;
[[vk::binding(2, 1)]] SamplerState decalSampler;
#define BF_DECAL_INPUTS


struct BfDecalOutput {
    float4 primary : SV_Target0;
    float4 color : SV_Target1;
    float4 attributes : SV_Target2;
};

float bfDecalSide(float2 pixel, out uint face) {
    face = uint(normalBasis.Load(int3(pixel, 0)) * 6 + 0.5);
    return (face & 1) ? -1 : 1;
}

float2 bfDecalProjection(float3 n, uint face, float side) {
    return face < 2 ? float2(-side * n.z, -n.y)
        : face < 4 ? float2(n.x, side * n.z) : float2(side * n.x, -n.y);
}

float bfDecalScalar(float scalar, float side) {
    return 0.5 - side * (saturate(scalar) * 0.498046875 + 0.0014662756584584713);
}
