// 27309814，021f4073。三组 UV、世界 XZ 旋转和按顶点选择的颜色覆盖。
struct BfProjectedMask {
#ifdef BF_PROJECTED_MASK_ARRAY
    uint4 surface_words[15];
#else
    uint4 surface_words[5];
#endif
    uint4 collection_words[33];
    uint layer_program;
    float3 mask_color;
    float3 base_tint;
    uint draw_flags;
#ifdef BF_PROJECTED_MASK_ARRAY
    float3 array_tint;
#endif
};
[[vk::binding(0, 1)]] ConstantBuffer<BfProjectedMask> params;
#ifdef BF_PROJECTED_MASK_ARRAY
[[vk::binding(1, 1)]] Texture2D<float4> noiseMap;
[[vk::binding(2, 1)]] SamplerState maskSampler;
[[vk::binding(3, 1)]] Texture2DArray<float4> colorArray;
[[vk::binding(4, 1)]] SamplerState surfaceSampler;
[[vk::binding(5, 1)]] Texture2DArray<float4> normalArray;
[[vk::binding(7, 1)]] Texture2D<float4> overlayMap;
[[vk::binding(9, 1)]] Texture2D<float4> maskMap;
[[vk::binding(11, 1)]] Texture2D<float4> baseMap;
[[vk::binding(13, 1)]] Texture2D<float4> packedMap;

// 5c5efea7 %52..61 读取 t9 低字节，在原程序的世界位置 w 插值。
BfLayeredVertex matrixProjectedMaskArray(BfVertex input, out float red : TEXCOORD9) {
    BfLayeredVertex v = bfLayeredVertex(input, true, 68, true, 10, true);
    uint address = bfInstanceAddress(v.instanceIndex);
    red = (streams.Load(bfStreamOffset(address, 9) + 4 * input.vertex) & 255) / 255.0;
    return v;
}

BfGBuffer projectedMaskArrayGBuffer(BfLayeredVertex input, float red : TEXCOORD9) {
    float3 maskColor = asfloat(params.surface_words[8].yzw);
    float3 tint = asfloat(params.surface_words[9].yzw);
    bool height = params.surface_words[9].x != 0;
    uint4 flags = params.surface_words[12];
    uint4 options = params.surface_words[13];
    uint4 projector = params.surface_words[14];
#else
[[vk::binding(1, 1)]] Texture2D<float4> overlayMap;
[[vk::binding(3, 1)]] Texture2D<float4> maskMap;
[[vk::binding(5, 1)]] Texture2D<float4> baseMap;
[[vk::binding(7, 1)]] Texture2D<float4> packedMap;
[[vk::binding(2, 1)]] SamplerState surfaceSampler;
[[vk::binding(4, 1)]] SamplerState maskSampler;

// 2a0187f7 %160..186 取 t4..6，%228..239 从 t15 解出四个选择字节。
BfLayeredVertex matrixProjectedMask(BfVertex input) {
    return bfLayeredVertex(input, true, 68, true, 10, true);
}

BfGBuffer projectedMaskGBuffer(BfLayeredVertex input) {
    uint4 flags = params.surface_words[2];
    uint4 options = params.surface_words[3];
    uint4 projector = params.surface_words[4];
    float3 maskColor = asfloat(params.surface_words[0].xyz);
    float3 tint = asfloat(params.surface_words[1].xyz);
    bool height = params.surface_words[1].w != 0;
#endif
    float4 overlay = overlayMap.SampleBias(surfaceSampler, input.uv.zw, mipBias);
    float2 uv = input.uv.xy;
    // %36..56。旋转角以度存储。
    if (projector.z != 0) {
        float2 projection = asfloat(projector.xy);
        float s, c;
        sincos(projection.x * 0.01745329238, s, c);
        uv = float2(c * input.world.x - s * input.world.z, c * input.world.z + s * input.world.x) * projection.y;
    }
    float4 base = baseMap.SampleBias(surfaceSampler, uv, mipBias);
    float4 packed = packedMap.SampleBias(surfaceSampler, uv, mipBias);
    float3 color = lerp(base.rgb, options.y == 0 ? 2 * base.rgb * tint : tint, (1 - packed.z) * packed.w);

    // %96..159、%179..191。标量在混合分支直接相加。
    float scalar = base.a;
    float weight = 0;
    if (flags.y != 0) {
        float added = asfloat(options.x) * overlay.a;
        if (flags.z != 0) {
            if (input.indices.x == 1) {
                color = overlay.rgb;
                scalar = added;
                weight = 1;
            }
        } else {
            color = lerp(color, overlay.rgb, overlay.a);
            scalar += added;
            weight = overlay.a;
        }
    }
    float mask = maskMap.SampleBias(maskSampler, input.overlayUV, mipBias).x;
    float x = saturate((mask - asfloat(flags.x)) / asfloat(flags.w));
    float ramp = x * x * (3 - 2 * x);
    color = lerp(color, maskColor, ramp * (1 - packed.z));
    float channel = lerp(packed.z, 0.1, saturate(weight + ramp));
    float coverage = options.z == 0 ? channel : options.z <= 2 ? asfloat(options.w) : 0;
    float a = options.z == 1 ? channel : 1;
    float b = options.z == 2 ? channel : 1;
    float3x3 basis = float3x3(input.rowX, input.rowY, input.rowZ);
    float3 normal = mul(basis, bfProjectedNormal(packed.xy));
#ifdef BF_PROJECTED_MASK_ARRAY
    // 6b87d4cb %35..46、%176..264。噪声门限与数组坐标都取未投影的第一组 UV。
    float4 settings = asfloat(params.surface_words[10]);
    float4 region = asfloat(params.surface_words[11]);
    float noise = noiseMap.SampleBias(maskSampler, input.uv.xy * settings.yz, mipBias).x;
    int slice = asint(params.surface_words[min(input.indices.x, 7u)].x);
    if (noise + 0.5 - region.z < 0.5 && slice != 8) {
        float3 coord = float3(input.uv.xy * region.xy, slice);
        float4 detail = normalArray.SampleBias(surfaceSampler, coord, mipBias);
        float threshold = saturate(abs(detail.w) + (1 - settings.x) * noise);
        float t = saturate((threshold - region.z) / (1 - region.z));
        float factor = saturate((t * t * (3 - 2 * t) - 0.8) * -1.66666662693);
        factor *= params.surface_words[11].w != 0 ? red : 1;
        float4 layer = colorArray.SampleBias(surfaceSampler, coord, mipBias);
        float3 tinted = 2 * layer.rgb * asfloat(params.surface_words[7].yzw);
        layer.rgb = lerp(layer.rgb, tinted, slice == 5 ? detail.z : 1);
        color = lerp(color, layer.rgb, factor);
        scalar = lerp(scalar, layer.a, factor);
        // %307..363。切线法线分别还原至世界空间后再混合。
        normal = lerp(normal, mul(basis, bfProjectedNormal(detail.xy)), factor);
        bool covered = slice == 1 || slice == 2;
        coverage = lerp(coverage, covered ? detail.z : 0, factor);
        a = lerp(a, 1, factor);
        b = lerp(b, covered || slice == 5 ? 1 : detail.z, factor);
    }
#endif

    // %203..271 与 %273..419 分别为高度调制和五个 G-Buffer 目标。
    float coefficient = 0.5;
    bfHeightFactors(params.collection_words[0], params.collection_words[1], height,
        input.world.y, coverage, color, coefficient, scalar);
    return bfProjectedOutput(normal, normalize(eye - input.world), float4(color, scalar), coefficient, coverage, saturate(a), saturate(b));
}
