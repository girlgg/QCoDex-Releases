// 076e6cc3、1f1c2ec7、2a37ae4e。静态水面的边界桶与朝向投票。
[[vk::binding(0, 0)]] RWStructuredBuffer<uint2> buckets;
[[vk::binding(1, 0)]] Texture2D<float> oceanDepth;
[[vk::binding(2, 0)]] cbuffer OceanProjection {
    float4 inverseClip[4];
    float4 forward;
    float4 clipX, clipY, clipW;
};

[[vk::binding(7, 0)]] Texture2D<uint2> oceanWords;
[[vk::binding(8, 0)]] RWStructuredBuffer<uint> sideCounts;

[numthreads(256, 1, 1)]
void clearOceanBuckets(uint index : SV_DispatchThreadID) {
    buckets[index] = uint2(0xffffffffu, 0);
    if (index < 3) {
        sideCounts[index] = 0;
    }
}

float2 oceanNdc(float2 uv) {
    return uv * float2(2, -2) + float2(-1, 1);
}

float3 oceanRelative(float3 ndc) {
    float4 p = float4(ndc, 1);
    return float3(dot(inverseClip[0], p), dot(inverseClip[1], p), dot(inverseClip[2], p)) /
        dot(inverseClip[3], p);
}

float oceanAt(int2 pixel, int2 extent, int2 center) {
    if (any(pixel < 0) || any(pixel >= extent)) {
        return 0;
    }
    // 1f1c2ec7 %36..45 组内深度受双字门控。%69..81 外沿直接读 t0。
    if (all((pixel >> 3) == (center >> 3))) {
        uint2 words = oceanWords.Load(int3(pixel, 0));
        if ((words.x | words.y) == 0) {
            return 0;
        }
    }
    return oceanDepth.Load(int3(pixel, 0));
}

void oceanPlane(out float3 right, out float3 up, out float3 center, out float diagonal) {
    // f4d32e..f4d5f4。世界竖轴投影到观察平面，平行时使用 +Z。负高度视口下顶部对应裁剪坐标 +1。
    up = float3(0, 1, 0) - forward.xyz * forward.y;
    float n = length(up);
    up = n > 1e-4 ? up / n : float3(0, 0, 1);
    right = normalize(cross(up, forward.xyz));
    float3 corner = oceanRelative(float3(-1, -1, 1));
    diagonal = length(float2(distance(corner, oceanRelative(float3(1, -1, 1))),
                                   distance(corner, oceanRelative(float3(-1, 1, 1)))));
    center = oceanRelative(float3(0, 0, 1));
}

// OceanTile_Classify 8c9c190e %11..56。一个 32×16 像素区域对应低八位，按行排列。
// 每线程先合并八轮的独立位，再在组内归约，与每轮先归约再合并等价。
[[vk::binding(9, 0)]] RWTexture2D<uint> classifiedTiles;
[[vk::binding(10, 0)]] Texture2D<uint> oceanTiles;
groupshared uint laneMasks[64];

[numthreads(8, 8, 1)]
void classifyOceanTiles(uint3 group : SV_GroupID, uint3 local : SV_GroupThreadID, uint lane : SV_GroupIndex) {
    uint width, height;
    oceanWords.GetDimensions(width, height);
    uint mask = 0;
    for (uint j = 0; j < 8; ++j) {
        uint2 pixel = group.xy * uint2(32, 16) + uint2(j & 3, j >> 2) * 8 + local.xy;
        if (all(pixel < uint2(width, height))) {
            if (oceanWords.Load(int3(pixel, 0)).x != 0) {
                mask |= 1u << j;
            }
        }
    }
    laneMasks[lane] = mask;
    GroupMemoryBarrierWithGroupSync();
    for (uint stride = 32; stride > 0; stride >>= 1) {
        if (lane < stride) {
            laneMasks[lane] |= laneMasks[lane + stride];
        }
        GroupMemoryBarrierWithGroupSync();
    }
    if (lane == 0) {
        classifiedTiles[group.xy] = laneMasks[0];
    }
}

bool oceanTileActive(uint2 tile) {
    uint bits = oceanTiles.Load(int3(tile.x >> 2, tile.y >> 1, 0));
    return (bits & (1u << ((tile.x & 3) | ((tile.y & 1) << 2)))) != 0;
}

groupshared uint groupCounts[3];
groupshared uint earlierBoundaries;

float3 oceanNormal(uint packed) {
    // %158..170。保持乘法和减法分开，圆盘高光对法线最低位也敏感。
    precise float2 xz = float2(packed & 1023, (packed >> 10) & 1023) * (2.0/1023.0) - 1;
    precise float3 normal = normalize(float3(xz.x, sqrt(1-saturate(dot(xz,xz))), xz.y));
    return normal;
}

// 6d8a51c9 %111..178、%2430..2432。只在已分类的静态表面解码 materialModel=1。
[[vk::binding(11, 0)]] Texture2D<float> opaqueDepth;
[[vk::binding(12, 0)]] RWTexture2D<float4> normalRoughness;
[[vk::binding(13, 0)]] RWTexture2D<float4> linearColor;
[[vk::binding(14, 0)]] RWTexture2D<float4> refraction;

float oceanLinearChannel(uint value) {
    float x = float(value) / 255;
    return x <= 0.04045 ? float(value) * 0.000303526991 :
        pow(float(value) * 0.003717127023 + 0.05213270336, 2.4);
}

void decodeOcean(uint2 pixel, uint2 size, uint2 words, out float4 nr, out float4 color, out float4 result) {
    float3 n = oceanNormal(words.y);
    precise float roughness = 1 - float((words.y >> 20) & 63) * 0.01587301679;
    nr = float4(n, roughness);
    color = float4(oceanLinearChannel(words.x & 255),
        oceanLinearChannel((words.x >> 8) & 255), oceanLinearChannel((words.x >> 16) & 255),
        float(words.x >> 24) / 255);

    // %179..273。工作台无交错采样。f5ab27 的配置 +48 经 6274ebf 写倒数到 c51.x。
    float2 ndc = oceanNdc((float2(pixel) + 0.5) / float2(size));
    float3 surface = oceanRelative(float3(ndc, oceanDepth.Load(int3(pixel, 0))));
    float3 incident = normalize(surface);
    float eta = rcp(rcp(0.74f));
    float cosine = dot(n, incident);
    float k = 1 - eta * eta * (1 - cosine * cosine);
    float3 ray = k < 0 ? incident : eta * incident - (eta * cosine + sqrt(max(k, 0))) * n;
    float z = opaqueDepth.Load(int3(pixel, 0));
    // %229..234 对反向深度零也反投影，有限远裁面的清除值可提供远端坐标。
    float bottom = oceanRelative(float3(ndc, z)).y;
    float delta = isfinite(bottom) ? max(surface.y - bottom, 0) : -1;
    result = float4(ray, delta);
}

[numthreads(8, 8, 1)]
void decodeOceanSurface(uint3 id : SV_DispatchThreadID) {
    uint width, height;
    oceanDepth.GetDimensions(width, height);
    uint2 pixel = id.xy;
    if (any(pixel >= uint2(width, height))) {
        return;
    }
    uint2 words = oceanWords.Load(int3(pixel, 0));
    if (!oceanTileActive(pixel >> 3) || (words.x | words.y) == 0) {
        normalRoughness[pixel] = 0;
        linearColor[pixel] = 0;
        refraction[pixel] = 0;
        return;
    }
    float4 nr, color, ray;
    decodeOcean(pixel, uint2(width, height), words, nr, color, ray);
    normalRoughness[pixel] = nr;
    linearColor[pixel] = color;
    refraction[pixel] = ray;
}

[[vk::binding(15, 0)]] Texture2D<float4> rays;
[[vk::binding(16, 0)]] Texture2D<float4> opaqueColor;
[[vk::binding(17, 0)]] SamplerState linearClamp;
[[vk::binding(18, 0)]] RWTexture2D<float4> refractionUV;
[[vk::binding(19, 0)]] RWTexture2D<float4> refractedHDR;

[[vk::binding(21, 0)]] Texture2D<float4> oceanFG;
[[vk::binding(22, 0)]] Texture2D<float4> surfaceNormals;
[[vk::binding(23, 0)]] Texture2D<float4> surfaceColor;
[[vk::binding(24, 0)]] RWTexture2D<float4> reflectionFG;
[[vk::binding(25, 0)]] RWTexture2D<float4> transmittedHDR;

#ifdef BF_OCEAN_SKY
[[vk::binding(26, 0)]] Texture2D<float4> distantCube;
[[vk::binding(27, 0)]] RWTexture2D<float4> skySample;

float4 bfCubeTexel(uint face, int2 p, int size, uint sourceKind) {
    return distantCube.Load(bfSkyAddress(face, p, size));
}
#endif

struct OceanLookup {
    float4 fg, sky, coordinates, refracted, transmitted;
};

OceanLookup oceanLookup(uint2 pixel, uint2 size, float4 ray, float4 nr, float3 tint) {
    OceanLookup value = (OceanLookup)0;
    float2 uv = (float2(pixel) + 0.5) / float2(size);
    float z = oceanDepth.Load(int3(pixel, 0));
    float3 surface = oceanRelative(float3(oceanNdc(uv), z));
    // %392..408。原生 s3 对两个轴钳制，法线背向视线时仍可取预积分表左边界。
    float2 coord = float2(dot(nr.xyz, -normalize(surface)), nr.w * nr.w);
    float3 fg = oceanFG.SampleLevel(linearClamp, coord, 0).rgb;
    value.fg = float4(fg, lerp(fg.y, fg.x, 0.02560000122));
#ifdef BF_OCEAN_SKY
    // %1528..1566。128 边长的远景卷积，首个立方图。A 保留 %1537 的视角项。
    float angle = saturate(2 * coord.x);
    float lodAlpha = coord.y * lerp(nr.w, 1, angle);
    float3 reflected = reflect(normalize(surface), nr.xyz);
    float visibility = saturate(pow(max(1 + coord.x, 0), exp2(-1 - 16 * coord.y)));
    value.sky = float4(bfSkySample(nr.xyz, reflected, coord.y, lodAlpha), visibility);
#endif
    if (ray.w < 0) {
        return value;
    }
    float4 p = float4(surface + min(ray.w, 5.0) * ray.xyz, 1);
    float2 projected = float2(dot(clipX, p), -dot(clipY, p)) / dot(clipW, p) * 0.5 + 0.5;
    float4 depths = opaqueDepth.GatherRed(linearClamp, projected);
    float original = opaqueDepth.Load(int3(pixel, 0));
    bool rejected = any(z < depths);
    float3 source = float3(uv, original);
    float3 selected = rejected ? source :
        float3(projected, min(min(depths.x, depths.y), min(depths.z, depths.w)));
    // c32.w 是 C+7c。构造配置 f5ab4a 取 0.1。
    if (original < selected.z) {
        selected = lerp(selected, source, saturate(0.1 * (original - selected.z)));
    }
    value.coordinates = float4(selected, rejected ? 1 : 0);
    float3 sampleRGB = opaqueColor.SampleLevel(linearClamp, selected.xy, 0).rgb;
    value.refracted = float4(sampleRGB, 1);
    float3 hit = oceanRelative(float3(oceanNdc(selected.xy), selected.z));
    if (all(isfinite(hit))) {
        // %358..391、%2392..2417。静态 3274 叶的高六位为 63，%148 为 1。
        // 因而 c52 的另一组透射率在此排列中权重为零。
        float path = distance(hit, surface);
        float3 transmission = path > 0 ? pow(tint, path) : 1;
        value.transmitted = float4(transmission * sampleRGB, path);
    }
    return value;
}

// 6d8a51c9 %274..357。四个邻点中只要有一个比水面近，就保留原坐标。
[numthreads(8, 8, 1)]
void sampleOceanRefraction(uint3 id : SV_DispatchThreadID) {
    uint width, height;
    oceanDepth.GetDimensions(width, height);
    uint2 pixel = id.xy;
    if (any(pixel >= uint2(width, height))) {
        return;
    }
    float4 ray = rays.Load(int3(pixel, 0));
    if (!any(ray.xyz)) {
        refractionUV[pixel] = 0;
        refractedHDR[pixel] = 0;
        transmittedHDR[pixel] = 0;
        reflectionFG[pixel] = 0;
#ifdef BF_OCEAN_SKY
        skySample[pixel] = 0;
#endif
        return;
    }
    OceanLookup value = oceanLookup(pixel, uint2(width, height), ray, surfaceNormals.Load(int3(pixel, 0)),
        surfaceColor.Load(int3(pixel, 0)).rgb);
    reflectionFG[pixel] = value.fg;
#ifdef BF_OCEAN_SKY
    skySample[pixel] = value.sky;
#endif
    refractionUV[pixel] = value.coordinates;
    refractedHDR[pixel] = value.refracted;
    transmittedHDR[pixel] = value.transmitted;
}

[numthreads(8, 8, 1)]
void extractOceanBuckets(uint3 id : SV_DispatchThreadID, uint lane : SV_GroupIndex) {
    // 1f1c2ec7 %17..27 整组退出，像素有效性另查双字。
    if (!oceanTileActive(id.xy >> 3)) {
        return;
    }
    if (lane < 3) {
        groupCounts[lane] = 0;
    }
    GroupMemoryBarrierWithGroupSync();
    uint width, height;
    oceanDepth.GetDimensions(width, height);
    int2 p = id.xy;
    int2 extent = int2(width, height);
    uint2 words = 0;
    if (all(p < extent)) {
        words = oceanWords.Load(int3(p, 0));
    }
    bool present = (words.x | words.y) != 0;
    float depth = present ? oceanDepth.Load(int3(p, 0)) : 0;
    float3 position = oceanRelative(float3(oceanNdc((float2(p) + 0.5) / float2(extent)), depth));
    // f4d625..628、f4d85c..864 上传 c4.w，构造值 f5a553。
    if (depth > 0.97) {
        bool horizontal = depth > oceanAt(p + int2(-1, 0), extent, p) && depth > oceanAt(p + int2(1, 0), extent, p);
        bool vertical = depth > oceanAt(p + int2(0, -1), extent, p) && depth > oceanAt(p + int2(0, 1), extent, p);
        if (horizontal || vertical) {
            float3 right, up, center;
            float diagonal;
            oceanPlane(right, up, center, diagonal);
            float2 projected = float2(dot(position - center, right), dot(position - center, up));
            uint2 xy = uint2(clamp(projected * 32767.5 * (2 * rcp(diagonal)) + 32767.5, 0, 65535));
            uint packed = (xy.x << 16) | xy.y;
            InterlockedMin(buckets[xy.x >> 5].x, packed);
            InterlockedMax(buckets[xy.x >> 5].y, packed);
            InterlockedAdd(groupCounts[2], 1);
        }
    }
    GroupMemoryBarrierWithGroupSync();
    if (groupCounts[2] != 0) {
        if (lane == 0) {
            InterlockedAdd(sideCounts[2], groupCounts[2]);
        }
        return;
    }
    // %215..260。相机相对逆矩阵已去掉眼位置。c5.w 来自 f5a545 和 f4d881。
    if (lane == 0) {
        uint previous;
        InterlockedAdd(sideCounts[2], 0, previous);
        earlierBoundaries = previous;
    }
    GroupMemoryBarrierWithGroupSync();
    if (present && earlierBoundaries == 0) {
        float3 normal = oceanNormal(words.y);
        float facing = dot(normalize(position), normal);
        if (facing > 1e-5) {
            InterlockedAdd(groupCounts[0], 1);
        } else if (facing < -1e-5) {
            InterlockedAdd(groupCounts[1], 1);
        }
    }
    GroupMemoryBarrierWithGroupSync();
    if (lane < 2) {
        InterlockedAdd(sideCounts[lane], groupCounts[lane]);
    }
}

groupshared uint2 limits[2048];

[numthreads(256, 1, 1)]
void scanOceanBuckets(uint lane : SV_GroupIndex) {
    uint base = lane * 8;
    for (uint i = 0; i < 8; ++i) {
        limits[base + i] = buckets[base + i];
    }
    GroupMemoryBarrierWithGroupSync();
    // 空桶的左界向右查找，右界向左查找。每轮所有线程先读完再写回。
    for (uint step = 1; step < 2048; step *= 2) {
        uint2 next[8];
        [unroll]
        for (uint j = 0; j < 8; ++j) {
            uint k = base + j;
            uint2 v = limits[k];
            if (v.x == 0xffffffffu && k + step < 2048) {
                v.x = limits[k + step].x;
            }
            if (v.y == 0 && k >= step) {
                v.y = limits[k - step].y;
            }
            next[j] = v;
        }
        GroupMemoryBarrierWithGroupSync();
        [unroll]
        for (uint j = 0; j < 8; ++j) {
            limits[base + j] = next[j];
        }
        GroupMemoryBarrierWithGroupSync();
    }
    for (uint i = 0; i < 8; ++i) {
        buckets[base + i] = limits[base + i];
    }
}

[[vk::binding(3, 0)]] RWStructuredBuffer<uint> boundaryY;

// e9beb765 %5..56。输入是扫描后的相邻桶，端点各缺一侧。
[numthreads(256, 1, 1)]
void resolveOceanBoundary(uint index : SV_DispatchThreadID) {
    if (index > 2048) {
        return;
    }
    uint left = 0;
    uint right = 0xffffffffu;
    if (index > 0) {
        left = buckets[index - 1].y;
    }
    if (index < 2048) {
        right = buckets[index].x;
    }
    uint value;
    if (left != 0 && right != 0xffffffffu) {
        uint x0 = left >> 16;
        uint x1 = right >> 16;
        uint y0 = left & 65535;
        uint y1 = right & 65535;
        if (x0 == x1) {
            value = (y0 + y1) >> 1;
        } else {
            uint x = (index * 65535) >> 11;
            // %44 为 mul nsw i32。先检查带符号乘积的范围，禁止把溢出结果当作有效水线。
            int dy = int(y1) - int(y0);
            uint magnitude = uint(abs(dy)) * (x - x0);
            if (magnitude <= (dy < 0 ? 0x80000000u : 0x7fffffffu)) {
                int delta = asint(dy < 0 ? 0u - magnitude : magnitude);
                value = uint(int(y0) + delta / int(x1 - x0));
            } else {
                value = 0xfffffffeu;
            }
        }
    } else if (left != 0 || right != 0xffffffffu) {
        uint y = (left != 0 ? left : right) & 65535;
        value = y < 32767 ? 0 : 65535;
    } else {
        // e9beb765 %58..86。没有视图历史时采用 f4d693..6a7 的眼高度符号。
        uint width, height;
        oceanDepth.GetDimensions(width, height);
        uint positive = sideCounts[0], negative = sideCounts[1];
        value = forward.w < 0 ? 65535 : 0;
        if (positive + negative >= (2u * width * height) / 100u) {
            if (float(positive) / float(negative + 5u) > 1.2) {
                value = 65535;
            } else if (float(negative) / float(positive + 5u) > 1.2) {
                value = 0;
            }
        }
    }
    boundaryY[index] = value;
}

[[vk::binding(4, 0)]] StructuredBuffer<uint> waterline;
[[vk::binding(5, 0)]] RWTexture2D<float4> waterlineField;

[[vk::binding(6, 0)]] StructuredBuffer<uint2> scannedBuckets;

// 工作台只发布完整的插值段。向右填充后的 X1 所在桶就是该段最后一个边界索引。
// 同段的左右端点固定，x - X0 非负且单调，故最后一项的乘积绝对值最大。
bool completeOceanSegment(uint index) {
    if (index == 0 || index >= 2048) {
        return true;
    }
    uint right = scannedBuckets[index].x;
    if (right == 0xffffffffu || scannedBuckets[index - 1].y == 0) {
        return true;
    }
    return waterline[right >> 21] != 0xfffffffeu;
}

// e27db89c %75..139 和 f5227416 %81..145。无效边界先将距离置零，再做 Round_pi。
float4 oceanScreenDistance(float2 uv) {
    float3 right, up, center;
    float diagonal;
    oceanPlane(right, up, center, diagonal);
    float3 relative = oceanRelative(float3(oceanNdc(uv), 1)) - center;
    float x = (2 * rcp(diagonal) * 1024) * dot(relative, right) + 1024;
    uint index = uint(clamp(x, 0, 2048));
    uint a = waterline[index];
    uint b = waterline[min(index + 1, 2048u)];
    // A 表示两个输入均可用。无法计算的边界不能产生水下遮罩和全屏模糊。
    if (a >= 0xfffffffeu || b >= 0xfffffffeu) {
        return 0;
    }
    bool valid = a != 0xffffcdcdu && b != 0xffffcdcdu;
    float height = 0;
    if (valid) {
        float scale = 2.0 / 65535.0;
        height = (float(a) * scale - 1 + frac(x) * ((float(b) - float(a)) * scale)) * (0.5 * diagonal);
    }
    float d = valid ? dot(relative, up) - height : 0;
    bool complete = completeOceanSegment(index) && completeOceanSegment(min(index + 1, 2048u));
    return float4(d, 1 - saturate(ceil(d)), height, complete ? 1 : 0);
}

[numthreads(8, 8, 1)]
void projectOceanBoundary(uint3 id : SV_DispatchThreadID) {
    uint width, height;
    waterlineField.GetDimensions(width, height);
    if (id.x < width && id.y < height) {
        waterlineField[id.xy] = oceanScreenDistance((float2(id.xy) + 0.5) / float2(width, height));
    }
}
