// 3a95e0df。完好分支只需原始变换与流表、位置、法线和 t18 的低字节。
struct BfPaletteVertex {
    float4 clip : SV_Position;
    float3 world : TEXCOORD0;
    float3 normal : TEXCOORD1;
    nointerpolation uint selector : TEXCOORD2;
};

BfPaletteVertex paletteVertex(BfVertex input) {
    BfRigidPosition p = bfRigidPosition(input, 0);
    BfPaletteVertex result;
    result.clip = p.clip;
    result.world = p.world;
    float3 n = bfHalf4(bfStreamOffset(p.address, 2) + input.vertex * 8).xyz;
    result.normal = normalize(mul((float3x3)p.rows, n));
    result.selector = streams.Load(bfStreamOffset(p.address, 15) + input.vertex * 4) & 255;
    return result;
}

[[vk::binding(0, 1)]] cbuffer BfPaletteParameters {
    uint4 surface_words[85];
    uint4 collection_words[14];
    uint4 instance_words[1];
};
[[vk::binding(1, 1)]] Texture2D<float4> projectedPattern;
[[vk::binding(2, 1)]] SamplerState patternSampler;

// bfd2bab4 %481..517 与 %680..738。两个分支按同一编号读取 spc_materialtype。
uint bfPaletteRow(uint kind) {
    switch (kind) {
        case 0: return 1;
        case 1: return 2;
        case 2: return 3;
        case 3: return 0;
        case 4: return 5;
        case 8: return 12;
        case 9: return 4;
        case 10: return 10;
        case 11: return 11;
        default: return 14;
    }
}

BfGBuffer paletteGBuffer(BfPaletteVertex v) {
    // 实例 +228 为零时 %317=1、%421=0、%456=0，数组纹理和体积采样不参与输出。
    uint i = min(v.selector, 7u);
    uint kind = surface_words[56 + i].x;
    uint row = bfPaletteRow(kind);
    bool useCollection = surface_words[48 + i].x == 0;
    float4 entry = float4(asfloat(surface_words[72 + i].xyz), asfloat(surface_words[64 + i].x));
    if (useCollection && row < 14) {
        entry = asfloat(collection_words[row]);
    }
    float3 tint = surface_words[84].z != 0 ? asfloat(instance_words[0].xyz) : entry.rgb;
    float mask = useCollection ? float(kind == 4) : asfloat(surface_words[40 + i].x);

    // %636..660、%739..757。Y 优先，其次 X，阈值比较严格大于 0.5。
    float3 normal = normalize(v.normal);
    float2 uv = abs(normal.y) > 0.5 ? v.world.xz : abs(normal.x) > 0.5 ? v.world.zy : v.world.xy;
    uv *= 0.78125 * asfloat(surface_words[84].w);
    float pattern = projectedPattern.SampleBias(patternSampler, uv, mipBias).r;
    float3 color = bfDetailOverlay(pattern.xxx, tint);
    return bfProjectedOutput(normal, normalize(eye - v.world), float4(color, saturate(entry.w)),
        0.5, mask, 1, 1);
}
