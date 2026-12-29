// PS dfb0fc7a、e38d3fb2。按原始 16 字节寄存器读取混合类型和带步长的数组。
struct BfLayeredParameters {
#ifdef BF_DIRECT_UV4
    uint4 surface_words[31];
#elif defined(BF_INTACT_LAYERED)
    uint4 surface_words[72];
#elif defined(BF_ROTOR_WEIGHTED)
    uint4 surface_words[40];
#elif defined(BF_ROTOR_UV4)
    uint4 surface_words[35];
#elif defined(BF_EMISSIVE_LAYERED)
    uint4 surface_words[28];
#elif defined(BF_EMISSIVE_UV4)
    uint4 surface_words[34];
#elif defined(BF_DIRECT_FIXTURE)
    uint4 surface_words[42];
#elif defined(BF_WEIGHTED_CATEGORY_UV4)
    uint4 surface_words[44];
#elif defined(BF_WEIGHTED_UV4) || (defined(BF_FIXTURE) && defined(BF_LAYER_UV4))
    uint4 surface_words[43];
#elif defined(BF_INTACT_UV4) && defined(BF_WIND_LAYER)
    uint4 surface_words[78];
#elif defined(BF_INTACT_UV4)
    uint4 surface_words[77];
#elif defined(BF_SKIN_COMPACT_UV4)
    uint4 surface_words[32];
#elif defined(BF_LAYER_UV4)
    uint4 surface_words[33];
#elif defined(BF_WEIGHTED_CATEGORY_ONE) || defined(BF_MATRIX_WEIGHTED_MASK)
    uint4 surface_words[38];
#elif defined(BF_WEIGHTED_LAYER) || defined(BF_FIXTURE)
    uint4 surface_words[37];
#else
    uint4 surface_words[27];
#endif
    uint4 collection_words[33];
    uint layer_program; // 两段原生寄存器后保存已核验的阶段组合，位 0 选择静态几何，位 1 选择类别 1。
    // 编辑入口保留来源值。着色使用提供方按完整字段身份重建的 surface_words。
    float detail_normal_scale;
    float detail_scalar_scale;
#if defined(BF_SKIN_LAYERED) && defined(BF_LAYER_UV4)
    float surface_normal_scale;
    uint surface_layer_enabled;
    uint surface_layer_uv4;
#endif
    uint draw_flags;
#ifdef BF_RIGID_SCROLL
    uint4 coverage_words[1];
#endif
#ifdef BF_FIXTURE
    uint4 fixture_source[2];
#endif
#if defined(BF_EMISSIVE_UV4) || defined(BF_EMISSIVE_LAYERED)
    uint4 lighting_words[5];
    uint emission_primary_uv;
    float3 emission_color;
#endif
#if defined(BF_WEIGHTED_UV4) || defined(BF_MATRIX_WEIGHTED)
    float array_threshold;
#endif
#ifdef BF_MATRIX_WEIGHTED
    uint region_vertex_weight;
#ifdef BF_MATRIX_WEIGHTED_MASK
    uint tint_mask_enabled;
#endif
    float3 tint_color;
#endif
};
[[vk::binding(0, 1)]] ConstantBuffer<BfLayeredParameters> params;

#ifdef BF_LAYER_UV4
// 39bf1fcd。按完整 set0 字段映射保留 1232 字节的 cb1，跳过两段仅用于破坏状态的参数。
uint4 bfUV4Words(int row) {
#ifdef BF_DIRECT_UV4
    // 7a961102 的细节缩放在 +340，附加表面开关在 +336，+348 起整段前移两行。
    if (row == 23) {
        return params.surface_words[21].yzxw;
    }
    return params.surface_words[row > 23 ? row - 2 : row];
#elif defined(BF_SKIN_COMPACT_UV4)
    // d0a790af 无背面开关。三个开关各提前一行，遮罩路由在 +352，+376 起的参数提前一个字。
    if (row >= 19 && row <= 22) {
        return uint4(params.surface_words[row - 1].x, params.surface_words[row].yzw);
    }
    if (row == 23) {
        return uint4(params.surface_words[23].xy, params.surface_words[22].x, params.surface_words[23].z);
    }
    if (row == 32) {
        return uint4(params.surface_words[31].w, 0, 0, 0);
    }
    if (row > 23) {
        return uint4(params.surface_words[row - 1].w, params.surface_words[row].xyz);
    }
    return params.surface_words[row];
#elif defined(BF_ROTOR_UV4)
    // 32ebc4e4。旋转参数位于 +276、+288、+292、+304、+320，其余按参数身份取值。
    if (row < 17) {
        return params.surface_words[row];
    }
    if (row == 17) {
        return uint4(params.surface_words[17].x, params.surface_words[19].yzw);
    }
    if (row < 22) {
        return uint4(params.surface_words[row + 3].x, params.surface_words[row + 2].yzw);
    }
    if (row == 22) {
        return uint4(params.surface_words[25].z, params.surface_words[24].yzw);
    }
    if (row == 23) {
        return uint4(params.surface_words[25].xyw, params.surface_words[26].x);
    }
    return uint4(params.surface_words[row + 2].yzw, params.surface_words[min(row + 3, 34)].x);
#elif defined(BF_DIRECT_FIXTURE)
    // 26dfce95 缺少叠加贴图，UV 平移从 +464 读取，附加表面从 +520 开始。
    if (row < 21) {
        return params.surface_words[row];
    }
    if (row == 21) {
        return 0;
    }
    if (row == 22) {
        return uint4(0, params.surface_words[29].xyz);
    }
    if (row == 23) {
        return uint4(params.surface_words[29].zw, params.surface_words[32].zw);
    }
    return params.surface_words[row + 9];
#elif defined(BF_FIXTURE)
    // 9daa8920：相对 727f62ad 的第 21 行插入灯具字段，376 字节以后的字段顺移 164 字节。
    if (row < 21) {
        return params.surface_words[row];
    }
    if (row == 21) {
        return uint4(params.surface_words[33].y, params.surface_words[28].yzw);
    }
    if (row == 22) {
        return uint4(params.surface_words[33].z, params.surface_words[30].xyz);
    }
    if (row == 23) {
        return uint4(params.surface_words[30].zw, params.surface_words[33].w, params.surface_words[34].x);
    }
    return uint4(params.surface_words[row+10].yzw,params.surface_words[min(row+11,42)].x);
#elif defined(BF_EMISSIVE_UV4)
    return params.surface_words[row < 21 ? row : row + 1];
#elif defined(BF_WEIGHTED_UV4)
    // 37e98d7c 在 +128 插入八个数组层号，+484 至 +543 另含权重与采样参数。
    if (row < 8) {
        return params.surface_words[row];
    }
    if (row < 22) {
        return params.surface_words[row + 8];
    }
#ifdef BF_WEIGHTED_CATEGORY_UV4
    // 4e3aecf8 %66..100、%275..290。+464 保留覆盖值，+480 与 +536 分别控制叠加和染色。
    if (row == 22) {
        return params.surface_words[31];
    }
    if (row == 23) {
        return uint4(params.surface_words[33].xy, params.surface_words[30].x, params.surface_words[33].z);
    }
    return uint4(params.surface_words[row + 10].zw, params.surface_words[min(row + 11, 43)].xy);
#else
    if (row == 22) {
        return uint4(params.surface_words[30].x, params.surface_words[31].yzw);
    }
    if (row == 23) {
        return uint4(params.surface_words[33].xy, params.surface_words[34].xy);
    }
    return uint4(params.surface_words[row + 10].zw, params.surface_words[min(row + 11, 42)].xy);
#endif
#elif defined(BF_INTACT_UV4)
    if (row < 8) {
        return params.surface_words[row];
    }
    if (row < 23) {
        return params.surface_words[row + 40];
    }
#ifdef BF_WIND_LAYER
    // 73ed49d8 的 53 个常量身份与 99067022 对应，末项位于 cb1+1232。
    if (row == 23) {
        return params.surface_words[64];
    }
    return uint4(params.surface_words[row + 44].zw, params.surface_words[min(row + 45, 77)].xy);
#else
    if (row == 23) {
        if ((params.layer_program & 4) != 0) {
            return uint4(params.surface_words[64].xyz, params.surface_words[68].y);
        }
        return uint4(params.surface_words[64].xy, params.surface_words[68].xy);
    }
    return uint4(params.surface_words[row + 44].zw, params.surface_words[min(row + 45, 76)].xy);
#endif
#else
    return params.surface_words[row];
#endif
}

// c91f9016 的染色开关和 178095c9 的类别 1 覆盖值分别使附加表面参数后移一字。
float4 bfSurfaceRow(int row) {
    uint4 a = bfUV4Words(row);
    // 8577ef72 插入覆盖值，d790c19d 还插入染色开关。
    if ((params.layer_program & 6) == 6) {
        a = uint4(a.zw, bfUV4Words(row + 1).xy);
    } else if ((params.layer_program & 6) != 0) {
        a = uint4(a.yzw, bfUV4Words(row + 1).x);
    }
    return asfloat(a);
}
#endif

float4 bfLayerRegister(int row) {
#ifdef BF_INTACT_LAYERED
    // bdbb541a 和 fcd0e44e。原始 cb1 保持位置，+1000 是否插入染色开关决定后段偏移。
    if (row < 8) {
        return asfloat(params.surface_words[row]);
    }
    if (row < 21) {
        return asfloat(params.surface_words[row + 40]);
    }
    bool masked = (params.layer_program & 4) != 0;
    if (row == 21) {
        uint2 tail = masked ? uint2(params.surface_words[66].y, params.surface_words[66].z) : params.surface_words[66].xy;
        return asfloat(uint4(params.surface_words[62].xy, tail));
    }
    uint4 a = params.surface_words[row + 44];
    uint4 b = params.surface_words[row + 45];
    return asfloat(masked ? uint4(a.w, b.xyz) : uint4(a.zw, b.xy));
#elif defined(BF_LAYER_UV4)
    if (row < 8) {
        return asfloat(bfUV4Words(row));
    }
    if (row < 21) {
        return asfloat(bfUV4Words(row + 2));
    }
    if (row == 21) {
#ifdef BF_DIRECT_FIXTURE
        return float4(asfloat(bfUV4Words(23).xy), 0, asfloat(params.surface_words[36].z));
#elif defined(BF_FIXTURE)
        // 178095c9 %76..91、%924..929，33.y 是覆盖值，33.zw 为染色与叠加开关。
        return float4(asfloat(bfUV4Words(23).xy), asfloat(params.surface_words[33].w), asfloat(params.surface_words[37].w));
#else
        return float4(asfloat(bfUV4Words(23).xy), (params.layer_program & 2) != 0 ? asfloat(bfUV4Words(23).z) : bfSurfaceRow(23).z, bfSurfaceRow(27).z);
#endif
    }
    uint4 current = bfUV4Words(row + 6);
    if ((params.layer_program & 4) == 0) {
        current = uint4(bfUV4Words(row + 5).w, current.xyz);
    }
    return asfloat(current);
#elif defined(BF_FIXTURE)
    // dc21ef1b 在基础分层字段中间插入发光控制，按 set0 身份映射。
    if (row < 19) {
        return asfloat(params.surface_words[row]);
    }
    if (row == 19) {
        return asfloat(uint4(params.surface_words[31].y, params.surface_words[26].yzw));
    }
    if (row == 20) {
        return asfloat(uint4(params.surface_words[31].z, params.surface_words[28].xyz));
    }
    if (row == 21) {
        return asfloat(uint4(params.surface_words[28].zw, params.surface_words[31].w, params.surface_words[32].x));
    }
    return asfloat(uint4(params.surface_words[row+10].yzw, params.surface_words[min(row+11,36)].x));
#elif defined(BF_ROTOR_WEIGHTED)
    // 10263fe8 将细节层号置于行 16..23。旋转字段与三色区间共用行 25、26。
    if (row < 8) {
        return asfloat(params.surface_words[row]);
    }
    if (row < 15) {
        return asfloat(params.surface_words[row + 8]);
    }
    if (row == 15) {
        return asfloat(uint4(params.surface_words[23].x, params.surface_words[25].yzw));
    }
    if (row <= 19) {
        return asfloat(uint4(params.surface_words[row + 11].x, params.surface_words[row + 10].yzw));
    }
    if (row <= 21) {
        return asfloat(params.surface_words[row == 20 ? 31 : 33]);
    }
    return asfloat(params.surface_words[row + 13]);
#elif defined(BF_WEIGHTED_LAYER)
    // eab44eb6 在行 8 插入八个层索引，行 28 至 32 插入遮罩与两组平铺参数。
    if (row < 8) {
        return asfloat(params.surface_words[row]);
    }
    if (row < 20) {
        return asfloat(params.surface_words[row + 8]);
    }
    if (row == 20) {
        return asfloat(uint4(params.surface_words[28].x, params.surface_words[29].yzw));
    }
#ifdef BF_MATRIX_WEIGHTED_MASK
    // 017a4f90 的 +464 是染色遮罩开关，+516 起比 0f7d4e8f 后移一个字。
    if (row == 21) {
        return asfloat(uint4(params.surface_words[31].xy, params.surface_words[32].yz));
    }
    return asfloat(uint4(params.surface_words[row + 10].w, params.surface_words[row + 11].xyz));
#elif defined(BF_WEIGHTED_CATEGORY_ONE)
    // 376a470d %78..94、%268..281。分区开关插在行 31，类别 1 的高度开关位于行 32 的末尾。
    if (row == 21) {
        return asfloat(uint4(params.surface_words[31].xy, params.surface_words[29].x, params.surface_words[32].z));
    }
    return asfloat(uint4(params.surface_words[row + 10].w, params.surface_words[row + 11].xyz));
#else
    if (row == 21) {
        return asfloat(uint4(params.surface_words[31].xy, params.surface_words[32].xy));
    }
    return asfloat(uint4(params.surface_words[row + 10].zw, params.surface_words[min(row + 11, 36)].xy));
#endif
#elif defined(BF_EMISSIVE_LAYERED)
    return asfloat(params.surface_words[row < 19 ? row : row + 1]);
#else
#ifdef BF_SKIN_LAYERED
    // 1fe36fda 没有背面开关。+256 至 +304 的四个开关前移一行，+344 起连续前移一个字。
    if ((params.layer_program & 8) != 0) {
        uint4 compact = params.surface_words[row];
        if (row >= 17 && row <= 20) {
            compact.x = params.surface_words[row - 1].x;
        } else if (row == 21) {
            compact.w = compact.z;
        } else if (row >= 22) {
            compact = uint4(params.surface_words[row - 1].w, compact.xyz);
        }
        return asfloat(compact);
    }
#endif
    // 7932fdf0 在 cb1[21].z 插入开关，d6137577 保留 z，在 w 插入。后续顺移一个字。
    uint4 words = params.surface_words[row];
    if ((params.layer_program & 4) != 0 && row >= 21) {
        if (row == 21) {
            if ((params.layer_program & 2) == 0) {
                words.z = words.w;
            }
        } else {
            words.xyz = words.yzw;
        }
        words.w = params.surface_words[min(row + 1, 26)].x;
    }
    return asfloat(words);
#endif
}


#ifndef BF_DIRECT_UV4
#ifndef BF_DIRECT_FIXTURE
[[vk::binding(1, 1)]] Texture2D<float4> overlayMap;
[[vk::binding(3, 1)]] Texture2D<float4> tintMap;
#endif
[[vk::binding(5, 1)]] Texture2D<float4> normalMap;
[[vk::binding(7, 1)]] Texture2D<float4> colorMap;
#if defined(BF_WEIGHTED_LAYER) || defined(BF_WEIGHTED_UV4)
[[vk::binding(9, 1)]] Texture2D<float4> thresholdMap;
[[vk::binding(10, 1)]] SamplerState thresholdSampler;
[[vk::binding(11, 1)]] Texture2DArray<float4> regionColor;
[[vk::binding(13, 1)]] Texture2DArray<float4> regionNormal;
#ifndef BF_WEIGHTED_UV4
[[vk::binding(15, 1)]] Texture2DArray<float4> detailMap;
[[vk::binding(17, 1)]] Texture2D<float4> layerMap;

BfLayeredVertex bfWeightedVertex(BfVertex input, bool parts, out float regionWeight, bool partMatrix = false) {
    BfLayeredVertex v = bfLayeredVertex(input, parts, 68, true, 10, partMatrix);
    uint offset = bfStreamOffset(bfInstanceAddress(v.instanceIndex), 9);
    regionWeight = 0;
    if (offset != 0) {
        regionWeight = float(streams.Load(offset + input.vertex * 4) & 255) / 255;
    }
    return v;
}

#ifdef BF_MATRIX_WEIGHTED
// 1b3f1e96 %59..61 和 %83..91。t9 红通道插值，t10 低半字按部件传到像素程序。
BfLayeredVertex matrixWeightedLayered(BfVertex input, out nointerpolation uint part : TEXCOORD9,
    out float regionWeight : TEXCOORD10) {
    BfLayeredVertex v = bfWeightedVertex(input, true, regionWeight, true);
    uint address = bfInstanceAddress(v.instanceIndex);
    part = streams.Load(bfStreamOffset(address, 10) + input.vertex * 4) & 65535;
    return v;
}
#endif

BfLayeredVertex weightedLayered(BfVertex input, out float regionWeight : TEXCOORD9) {
    return bfWeightedVertex(input, false, regionWeight);
}

BfLayeredVertex rigidWeightedLayered(BfVertex input, out float regionWeight : TEXCOORD9) {
    return bfWeightedVertex(input, true, regionWeight);
}
#endif
#elif !defined(BF_LAYER_UV4)
[[vk::binding(9, 1)]] Texture2DArray<float4> detailMap;
[[vk::binding(11, 1)]] Texture2D<float4> layerMap;
#endif
#ifndef BF_FIXTURE
[[vk::binding(4, 1)]] SamplerState surfaceSampler;
#endif
#ifndef BF_DIRECT_FIXTURE
[[vk::binding(2, 1)]] SamplerState overlaySampler;
#endif
#endif

float3 bfPlacementAxis(uint instanceIndex) {
#if defined(BF_ROTOR_UV4) || defined(BF_ROTOR_WEIGHTED) || defined(BF_WIND_LAYER)
    uint base = bfTransformBase(72 * (firstInstance + instanceIndex) + 4, false, 0);
#else
    uint base = bfTransformBase(bfInstanceAddress(instanceIndex), false, 0);
#endif
    return float3(transforms[base + 1].x, transforms[base + 2].x, transforms[base + 3].x);
}

// %61..125。根据 UV 所在格选择覆盖，格边界由向下取整决定。
float3 bfOverlay(float3 color, float2 masks, float2 tintUV, float2 overlayUV) {
#if !defined(BF_DIRECT_FIXTURE) && !defined(BF_DIRECT_UV4)
    bool categoryOne = (params.layer_program & 2) != 0;
    if (asint(bfLayerRegister(categoryOne ? 20 : 19).x) != 0) {
        float3 tint = bfLayerRegister(19).yzw * color;
        if (all(floor(tintUV) == 0) && asint(categoryOne ? bfLayerRegister(21).z : bfLayerRegister(20).x) != 0) {
            tint = tintMap.SampleBias(overlaySampler, tintUV, mipBias).rgb;
        }
        color = lerp(color, tint, (1 - masks.x) * masks.y);
        if (all(floor(overlayUV) == 0)) {
            float4 overlay = overlayMap.SampleBias(overlaySampler, overlayUV, mipBias);
            color = lerp(color, overlay.rgb, overlay.a);
        }
    }
#endif
    return color;
}

// %264..373。区间开端和末端均为严格比较，端点落入中间通道。
float3 bfTint(float3 color, float mask, int selector) {
    if (asint(bfLayerRegister(17).x) != 0) {
        float code = mask * 255;
        float low = code > 0 && code < 85 ? 1 : 0;
        float high = code > 170 && code < 255 ? 1 : 0;
        color = lerp(color, 2 * color * bfLayerRegister(17).yzw, low);
        color = lerp(color, 2 * bfLayerRegister(16).yzw * color, 1 - low - high);
        return lerp(color, 2 * bfLayerRegister(15).yzw * color, high);
    }
    float3 tint = asint(bfLayerRegister(18).x) != 0 ? bfLayerRegister(selector).xyz : bfLayerRegister(18).yzw;
    return lerp(color, 2 * color * tint, mask);
}

float bfLayerCoefficient(int mode) {
    switch (mode) {
        case 0: return 0.32608696818351746;
        case 1: return 0.4166666567325592;
        case 3: return 0.22727270424365997;
        case 5: return 1;
        default: return 0.5;
    }
}

#if defined(BF_PART_TRANSFORMS) && !defined(BF_LAYER_UV4) && !defined(BF_FIXTURE)
// 552197f9 和 a99dab50 共享部件矩阵、三组 UV 和独立部件索引。
BfLayeredVertex matrixLayered(BfVertex input, out nointerpolation uint part : TEXCOORD9) {
    BfLayeredVertex v = bfLayeredVertex(input, true, 68, true, 10, true);
    uint address = bfInstanceAddress(v.instanceIndex);
    part = streams.Load(bfStreamOffset(address, 10) + input.vertex * 4) & 65535;
    return v;
}
#endif

BfGBuffer layeredGBuffer(float3 world : TEXCOORD0, float4 uv : TEXCOORD1,
    float2 overlayUV : TEXCOORD2, nointerpolation float3 origin : TEXCOORD3,
    float3 rowX : TEXCOORD4, float3 rowY : TEXCOORD5, float3 rowZ : TEXCOORD6,
    nointerpolation uint4 indices : TEXCOORD7, nointerpolation uint instanceIndex : TEXCOORD8,
#ifdef BF_LIGHTMAP
    float2 lightmapUV : TEXCOORD12, nointerpolation float4 lightmap : TEXCOORD13,
#endif
#ifdef BF_FIXTURE
    float3 localPosition : TEXCOORD9, float3 channelWeight : TEXCOORD10,
#ifdef BF_LAYER_UV4
    float2 fourth : TEXCOORD11,
#ifdef BF_PART_TRANSFORMS
    nointerpolation uint part : TEXCOORD12,
#endif
#elif defined(BF_PART_TRANSFORMS)
    nointerpolation uint part : TEXCOORD11,
#endif
#elif defined(BF_SKIN_LAYERED)
#ifdef BF_LAYER_UV4
    float2 fourth : TEXCOORD9,
#endif
    nointerpolation uint4 joints : TEXCOORD10, float4 weights : TEXCOORD11,
#elif defined(BF_MATRIX_WEIGHTED)
    nointerpolation uint part : TEXCOORD9, float regionWeight : TEXCOORD10,
#elif defined(BF_PART_TRANSFORMS) && !defined(BF_LAYER_UV4)
    nointerpolation uint part : TEXCOORD9,
#elif defined(BF_PART_TRANSFORMS)
    float2 fourth : TEXCOORD9, nointerpolation uint part : TEXCOORD10,
#elif defined(BF_WEIGHTED_UV4)
    float2 fourth : TEXCOORD9, float regionWeight : TEXCOORD10,
#elif defined(BF_WEIGHTED_LAYER)
    float regionWeight : TEXCOORD9,
#elif defined(BF_LAYER_UV4)
    float2 fourth : TEXCOORD9,
#endif
    bool front : SV_IsFrontFace) {
#ifdef BF_DIRECT_UV4
    float2 shift = 0;
#else
    float2 shift = bfLayerRegister(20).yz * phase;
#endif
    float4 base = colorMap.SampleBias(surfaceSampler, uv.xy + shift, mipBias);
    float4 packed = normalMap.SampleBias(surfaceSampler, uv.xy + shift, mipBias);
    float3 color = bfOverlay(base.rgb, packed.zw, uv.zw, overlayUV);

    // %126..250。旋转使用变换轴的原始 X 分量，不归一化。
    float2 layerUV = ((asint(bfLayerRegister(26).x) != 0 ? uv.xy : uv.zw) + shift) * bfLayerRegister(25).w;
#if defined(BF_PART_TRANSFORMS) || defined(BF_SKIN_LAYERED)
    // ce64f3b7 %156..189、%396..400 和 449ce29c %153..181。角度来自部件，尺度来自整个放置。
    uint transformBase = bfTransformBase(bfInstanceAddress(instanceIndex), false, 0);
    float3 axis = float3(transforms[transformBase + 2].x, transforms[transformBase + 3].x, transforms[transformBase + 4].x);
#ifdef BF_SKIN_LAYERED
    // 6b1bc603 %179..244。逐影响累加第一列，取 X，不做归一化。
    float rotationX = 0;
    [unroll]
    for (uint i = 0; i < 4; ++i) {
        rotationX += weights[i] * transforms[transformBase + 5 + 3 * joints[i]].x;
    }
#else
    float rotationX = transforms[transformBase + 5 + 3 * part].x;
#endif
#else
    float3 axis = bfPlacementAxis(instanceIndex);
    float rotationX = axis.x;
#endif
    if (asint(bfLayerRegister(25).z) != 0) {
        float2 seed = frac(origin.xz);
        float angle = lerp(seed.x, seed.y, 0.5 * (rotationX + 1)) * rotationX;
        float s, co;
        sincos(angle, s, co);
        float offset = seed.y + seed.x;
        layerUV = float2(offset - s * layerUV.y + co * layerUV.x, s * layerUV.x + offset + co * layerUV.y);
    }
    float4 layer = layerMap.SampleBias(surfaceSampler, layerUV, mipBias);
    float alpha = bfLayerRegister(24).y * layer.a;
    float dy = world.y - origin.y;
    float side = saturate((dy + 1 - bfLayerRegister(24).w - bfLayerRegister(24).w) / (1 - bfLayerRegister(24).w));
    float top = saturate((dy - bfLayerRegister(25).x - bfLayerRegister(25).x) / (1 - bfLayerRegister(25).x));
    float slope = saturate(normalize(float3(rowX.z, rowY.z, rowZ.z)).y);
    float fade = lerp(side, top, slope);
    float weight = 0;
    if (asint(bfLayerRegister(25).y) != 0) {
        float3 delta = alpha * (layer.rgb - color);
        color += delta;
        weight = alpha;
        if (asint(bfLayerRegister(24).z) != 0) {
            color -= fade * delta;
            weight -= fade * alpha;
        }
    }
    // e38d3fb2 %253..263 的着色遮罩与 %618..623 的附件值相互独立。
    bool categoryOne = (params.layer_program & 2) != 0;
    int maskMode = asint(categoryOne ? bfLayerRegister(22).z : bfLayerRegister(22).y);
    float mask = (maskMode == 1 || maskMode == 2) ?
        (categoryOne ? bfLayerRegister(26).z : bfLayerRegister(22).z) :
        ((!categoryOne && maskMode == 0) ? (1 - weight) * packed.z : 0);
    int selector = min(asint(indices.x), 7);
#ifdef BF_DIRECT_UV4
    // 7a961102 %162..179 的倍率作用于分层后的颜色，不受贴图遮罩控制。
    if (params.surface_words[19].x != 0) {
        color = 2 * color * asfloat(params.surface_words[18].yzw);
    }
#else
    // %253..268 仅影响分区染色，不参与前面的覆盖层采样。
#ifdef BF_INTACT_LAYERED
    float tint = (params.layer_program & 4) != 0 && params.surface_words[62].z == 0 ? 1 : packed.w;
#elif defined(BF_MATRIX_WEIGHTED_MASK)
    float tint = params.surface_words[29].x == 0 ? 1 : packed.w;
#elif defined(BF_WEIGHTED_CATEGORY_ONE)
    float tint = params.surface_words[31].z == 0 ? 1 : packed.w;
#elif defined(BF_ROTOR_WEIGHTED)
    float tint = params.surface_words[33].w == 0 ? 1 : packed.w;
#elif defined(BF_LAYER_UV4)
    float tint = (params.layer_program & 4) != 0 && bfUV4Words(23)[(params.layer_program & 2) != 0 ? 3 : 2] == 0 ? 1 : packed.w;
#else
    float tint = (params.layer_program & 4) != 0 && params.surface_words[21][categoryOne ? 3 : 2] == 0 ? 1 : packed.w;
#endif
    color = bfTint(color, (1 - weight) * tint * (1 - mask), selector);
#endif

    // %374..445。数组索引以 round_ne 选择，不能按大于等于 0.5 截断。
    float scale = asint(bfLayerRegister(23).y) != 0 ? length(axis) : 1;
    float2 detailUV = (scale * uv.xy + shift) * bfLayerRegister(21).xy;
    int slice = round(mask) > 0 ? 1 : (asint(bfLayerRegister(24).x) == 1 ? asint(bfLayerRegister(8 + selector).x) : 0);
    float3 detail = detailMap.SampleBias(surfaceSampler, float3(detailUV, slice), mipBias).xyz;
    float lower = clamp(bfLayerRegister(23).x, 0.0001, 1);
    float upper = max(saturate(bfLayerRegister(22).w), lower);
    float scalar = saturate(lower + (detail.z - 0.5) * bfLayerRegister(23).w + (upper - lower) * base.a);
    scalar = lerp(scalar, bfLayerRegister(26).y * scalar, weight);
    float coefficient = bfLayerCoefficient(asint(categoryOne ? bfLayerRegister(22).y : bfLayerRegister(22).x));

    // %446..518。反射修正在归一化之前执行。
    float2 xy = packed.xy * 2 - 1;
    float z = sqrt(saturate(1 - xy.y * xy.y - xy.x * xy.x));
    float3 local = float3(xy + bfLayerRegister(23).z * (detail.xy * 2 - 1), z);
    float3 mapped = mul(float3x3(rowX, rowY, rowZ), local);
#if defined(BF_WEIGHTED_LAYER) || defined(BF_WEIGHTED_UV4)
#if defined(BF_WEIGHTED_UV4) || defined(BF_ROTOR_WEIGHTED)
    const uint regionRow = 30;
#else
    const uint regionRow = 28;
#endif
    // eab44eb6 %47..58、%454..544、%582..623。遮罩的严格比较和颜色插值使用不同权重。
    float4 regionUV = asfloat(params.surface_words[regionRow + 2]);
#ifdef BF_WEIGHTED_CATEGORY_UV4
    // %59..63、%484..506。阈值比较、权重响应与顶点权重开关分别读取不同字段。
    uint3 regionControls = uint3(params.surface_words[33].w, params.surface_words[34].xy);
#elif defined(BF_MATRIX_WEIGHTED_MASK)
    uint3 regionControls = uint3(params.surface_words[31].zw, params.surface_words[32].x);
#elif defined(BF_WEIGHTED_CATEGORY_ONE)
    uint3 regionControls = uint3(params.surface_words[31].w, params.surface_words[32].xy);
#elif defined(BF_ROTOR_WEIGHTED)
    uint3 regionControls = params.surface_words[34].xyz;
#else
    uint3 regionControls = uint3(params.surface_words[regionRow + 1].x, params.surface_words[regionRow + 3].zw);
#endif
    float threshold = asfloat(regionControls.y);
    float sampleValue = thresholdMap.SampleBias(thresholdSampler, uv.xy * regionUV.xy, mipBias).x;
    float regionAlpha = 0;
    float regionB = 1;
    if (sampleValue + 0.5 - threshold < 0.5) {
        int index = asint(params.surface_words[8 + selector].x);
        float3 coords = float3(uv.xy * regionUV.zw, float(index));
        float4 normalData = regionNormal.SampleBias(surfaceSampler, coords, mipBias);
        if (index != 8) {
            float value = saturate(abs(normalData.a) + (1 - asfloat(regionControls.x)) * sampleValue);
            float t = saturate((value - threshold) / (1 - threshold));
            regionAlpha = saturate((t * t * (3 - 2 * t) - 0.8) * -1.66666663);
            if (regionControls.z != 0) {
                regionAlpha *= regionWeight;
            }
        }
        float4 region = regionColor.SampleBias(surfaceSampler, coords, mipBias);
        region.rgb = lerp(region.rgb, 2 * region.rgb * asfloat(params.surface_words[regionRow].yzw),
            index == 5 ? normalData.z : 1);
        color = lerp(color, region.rgb, regionAlpha);
        scalar = lerp(scalar, region.a, regionAlpha);
        float2 regionXY = normalData.xy * 2 - 1;
        float3 regionLocal = float3(regionXY, sqrt(saturate(1 - dot(regionXY, regionXY))));
        mapped = lerp(mapped, mul(float3x3(rowX, rowY, rowZ), regionLocal), regionAlpha);
        bool attribute = index == 1 || index == 2;
        mask = lerp(mask, attribute ? normalData.z : 0, regionAlpha);
        regionB = attribute || index == 5 ? 1 : normalData.z;
    }
#endif
    float3 view = normalize(eye - world);
    // 9f4c67a4 和 f1cb5da3 修正背面及朝向，1fe36fda %534..542 直接使用映射法线。
#if defined(BF_SKIN_COMPACT_UV4)
    bool correctFacing = false;
#elif defined(BF_SKIN_LAYERED) && !defined(BF_LAYER_UV4)
    bool correctFacing = (params.layer_program & 8) == 0;
#else
    bool correctFacing = true;
#endif
    if (correctFacing) {
        if (!front) {
            int back = asint(bfLayerRegister(16).x);
            mapped = back == 0 ? mapped : (back == 1 ? -mapped : 0);
        }
        float cosine = dot(mapped, view);
        if (cosine <= 0) {
            mapped -= 2 * view * cosine;
        }
    }
    float channel = categoryOne ? 0 : packed.z;
    float a = saturate(maskMode == 1 ? channel : 1);
    float b = saturate(maskMode == 2 ? channel : 1);
#if defined(BF_WEIGHTED_LAYER) || defined(BF_WEIGHTED_UV4)
    a = saturate(lerp(a, 1, regionAlpha));
    b = saturate(lerp(b, regionB, regionAlpha));
#endif

#ifdef BF_LAYER_UV4
    bfApplySurfaceLayer(asfloat(bfUV4Words(8)), asfloat(bfUV4Words(9)),
        bfSurfaceRow(23).zw, bfSurfaceRow(24), bfSurfaceRow(25), bfSurfaceRow(26), bfSurfaceRow(27),
        params.collection_words, surfaceSampler, world, dy, fourth, normalize(float3(rowX.z, rowY.z, rowZ.z)),
        a, b, color, scalar, coefficient, mask, mapped);
#endif

    // %519..619。两条高度曲线分别作用到颜色、标量与系数。
    bfHeightFactors(params.collection_words[0], params.collection_words[1],
        asint(categoryOne ? bfLayerRegister(22).x : bfLayerRegister(21).w) != 0, world.y, mask, color, coefficient, scalar);
    float3 normal = normalize(mapped);
    float facing = saturate(dot(normalize(normal), view));
    float exponent = exp2(-1 - (1 - scalar) * (1 - scalar) * 16);

    BfGBuffer result;
    result.primary = bfPackPrimary(normal, scalar);
    result.color = float4(saturate(color), saturate(a - 1 + exp2(log2(facing + a) * exponent)));
    if (categoryOne) {
        float overrideValue = bfLayerRegister(19).x;
        float coverage = 1 - (overrideValue == -1 ? packed.z : overrideValue);
        result.attributes = float4(192.0 / 255.0, saturate(coverage), saturate(coefficient), 241.0 / 255.0);
    } else {
        result.attributes = float4(0, saturate(mask), saturate(coefficient), 240.0 / 255.0);
    }
#ifdef BF_FIXTURE
    uint4 sourceRows[13];
    [unroll]
    for (int i = 0; i < 13; ++i) {
#ifdef BF_LAYER_UV4
        sourceRows[i] = params.surface_words[21 + i];
#else
        sourceRows[i] = params.surface_words[19 + i];
#endif
    }
#ifdef BF_DIRECT_FIXTURE
    // +448 至 +516 按字段身份重排视差、灯罩参数与发光通道。
    sourceRows[8] = uint4(params.surface_words[30].x, params.surface_words[28].yzw);
    sourceRows[10] = uint4(params.surface_words[30].yzw, params.surface_words[31].x);
    sourceRows[11] = uint4(params.surface_words[31].yzw, params.surface_words[32].x);
    sourceRows[12].x = params.surface_words[32].y;
#endif
    float3 emission = bfFixtureEmission(localPosition, channelWeight, uv,
        mul(view, float3x3(rowX, rowY, rowZ)), origin, instanceIndex,
        asfloat(params.fixture_source[0]), params.fixture_source[1], sourceRows);
    result.radiance = float4(emission * characterLight.w, 1);
#ifdef BF_LIGHTMAP
    // ceead396 %1053..1070、%1635..1640。先叠加静态通量与灯具发光，再乘曝光。
    if (lightmap.w > 0) {
        result.radiance = float4((emission + bfSingleDirection(lightmapUV, lightmap, mapped)) * characterLight.w, 0);
    }
#endif
#elif defined(BF_EMISSIVE_UV4) || defined(BF_EMISSIVE_LAYERED)
    // b01b78e8 %1004..1034、91e014a3 %725..755、449ce29c %737..767 使用原始 UV。
#ifdef BF_EMISSIVE_LAYERED
    uint4 emissionWords = params.surface_words[19];
#else
    uint4 emissionWords = params.surface_words[21];
#endif
    float2 emissionUV = emissionWords.x != 0 ? uv.xy : uv.zw;
    float4 emission = emissionMap.SampleBias(surfaceSampler, emissionUV, mipBias);
    result.radiance = float4(emission.rgb * characterLight.w * (emission.a * emission.a) *
        asfloat(emissionWords.yzw) * asfloat(params.lighting_words[4].x), 1);
#else
    result.radiance = float4(0, 0, 0, 1);
#ifdef BF_LIGHTMAP
    if (lightmap.w > 0) {
        result.radiance = float4(bfSingleDirection(lightmapUV, lightmap, mapped) * characterLight.w, 0);
    }
#endif
#endif
    result.auxiliary = uint4(bfPackOct24(normal) | uint2(0, uint(a * 255 + 0.5) << 8), uint(b * 255 + 0.5), 0);
    return result;
}

#ifdef BF_RIGID_SCROLL
[[vk::binding(19, 1)]] Texture2D<float4> depthMask;

struct BfRigidScrollVertex {
    float4 uv : TEXCOORD0;
    float4 clip : SV_Position;
};

// ab8bee91 %14..32、%48..63。表面与深度共用 t10 部件位图以及 t4、t5 两组坐标。
BfRigidScrollVertex rigidScrollDepth(BfVertex input) {
    BfRigidPosition p = bfRigidPosition(input, 10);
    BfRigidScrollVertex result;
    result.clip = p.clip;
    result.uv = float4(bfHalf2(streams.Load(bfStreamOffset(p.address, 4) + input.vertex * 4)),
        bfHalf2(streams.Load(bfStreamOffset(p.address, 5) + input.vertex * 4)));
    return result;
}

// 两个深度阶段都选 31876bb4。原生 t33 与表面 t34 是同一张贴图，两路共用 s0。
void rigidScrollCoverage(float4 uv : TEXCOORD0) {
    bfScrollMask(uv.xy, uv.zw, false, params.coverage_words[0], depthMask, surfaceSampler, normalMap, surfaceSampler);
}
#endif
