// BF 时域解析。ba141131 与 dcb3063f 共用颜色路径，后者额外解析有符号弥散圈。
[[vk::binding(0, 0)]] cbuffer TemporalParameters {
    float4 frameSize;       // xy 像素尺寸，zw 倒数
    float4 historySize;
    float4 state;           // 曝光比、模板掩码位型、运动尺度、当前帧权重下限
    float4 accumulation;    // 子像素修正、历史计数倍率、倒数、计数截止值
    float4 rejection;       // 运动差倍率、阈值、标志位型、保留
    float4 clipResponse;    // c19.yz、c25.xy
    float4 clipMotion;      // c26.yz
    float4 kernel[3];       // c20..22，行优先
};
[[vk::binding(1, 0)]] Texture2D<float> cameraDepth;
[[vk::binding(2, 0)]] Texture2D<float2> velocity;
[[vk::binding(3, 0)]] Texture2D<float> priorSpeed;
[[vk::binding(4, 0)]] Texture2D<uint> priorClass;
[[vk::binding(5, 0)]] Texture2D<uint> stencil;
[[vk::binding(6, 0)]] Texture2D<float3> sceneColor;
[[vk::binding(7, 0)]] Texture2D<float4> priorColor;
[[vk::binding(8, 0)]] SamplerState linearClamp;
[[vk::binding(9, 0), vk::image_format("r16f")]] RWTexture2D<float> nextSpeed;
[[vk::binding(10, 0), vk::image_format("r8ui")]] RWTexture2D<uint> nextClass;
[[vk::binding(11, 0), vk::image_format("rgba16")]] RWTexture2D<float4> resolved;
[[vk::binding(12, 0), vk::image_format("rgba16")]] RWTexture2D<float4> nextColor;

#ifdef BF_TEMPORAL_COC
[[vk::binding(13, 0)]] Texture2D<float> currentCoc;
[[vk::binding(14, 0)]] Texture2D<float> priorCoc;
[[vk::binding(15, 0), vk::image_format("r16f")]] RWTexture2D<float> nextCoc;
#endif

float encodeLight(float value) {
    float x = saturate(float(f32tof16(max(value, 0.0))) * (1.0 / 31743.0));
    float square = 2.0 * (x * x);
    return x > 0.5 ? 4.0 * x - 1.0 - square : square;
}

float decodeLight(float value) {
    float x = saturate(value);
    float root = sqrt(x > 0.5 ? 1.0 - x : x * 0.5);
    float bits = x > 0.5 ? 1.0 - root * 0.70710677 : root;
    return f16tof32(uint(saturate(bits) * 31743.0));
}

float3 encodeColor(float3 rgb) {
    float3 c = float3(encodeLight(rgb.r), encodeLight(rgb.g), encodeLight(rgb.b));
    return float3(dot(c, float3(0.2126, 0.7152, 0.0722)),
                  dot(c, float3(-0.114572, -0.385428, 0.5)),
                  dot(c, float3(0.5, -0.454153, -0.0458471)));
}

// %19..119。五点运动近似一致时取包围盒中心，否则按反向深度择近。
// 深度相等时运动与分类有不同的优先次序，不能共享同一个胜出索引。
static const int2 corners[4] = {int2(1,1), int2(1,-1), int2(-1,1), int2(-1,-1)};

float2 motionAt(int2 p, int2 last) {
    float2 center = velocity[p];
    float2 low = center, high = center;
    float2 v[4];
    int2 q[4];
    [unroll]
    for (int i = 0; i < 4; ++i) {
        q[i] = clamp(p + corners[i], 0, last);
        v[i] = velocity[q[i]];
        low = min(low, v[i]);
        high = max(high, v[i]);
    }
    if (dot(high - low, float2(1,1)) < dot(abs(low) + abs(high), float2(0.125,0.125)) + 0.0001) {
        return (high + low) * float2(0.25, -0.25);
    }
    float z = cameraDepth[p];
    [unroll]
    for (int j = 0; j < 4; j += 2) {
        float a = cameraDepth[q[j]], b = cameraDepth[q[j+1]];
        if (max(a,b) > z) {
            z = max(a,b);
            center = a > b ? v[j] : v[j+1];
        }
    }
    return center * float2(0.5, -0.5);
}

uint classifySurface(int2 p, int2 last, out bool uniformClass) {
    uint mask = asuint(state.y) & 7;
    uint center = (stencil[p] >> 5) & mask;
    uint category = center;
    float z = cameraDepth[p];
    uniformClass = true;
    [unroll]
    for (int i = 0; i < 4; ++i) {
        int2 q = p + corners[i];
        // 越界 Load 的零值显式实现，不依赖 Vulkan 鲁棒访问选项。
        bool valid = all(q >= 0) && all(q <= last);
        int2 safe = clamp(q, 0, last);
        uint other = valid ? ((stencil[safe] >> 5) & mask) : 0;
        float depth = valid ? cameraDepth[safe] : 0.0;
        uniformClass = uniformClass && other == center;
        if (depth > z) {
            z = depth;
            category = other;
        }
    }
    return category;
}

// %569..687。十字五次采样只重建亮度，色度与计数直接读中点。
float4 historyAt(float2 uv) {
    float2 pixels = uv * historySize.xy;
    float2 q = floor(pixels - 0.5) + 0.5;
    float2 f = pixels - q;
    float2 f2 = f * f, f3 = f2 * f;
    float2 a = f2 - (f3 + f) * 0.5;
    float2 b = 1.5 * f3 - 2.5 * f2 + 1.0;
    float2 d = (0.5 * f) * (f2 - f);
    float2 m = 1.0 - d - a;
    float2 lo = (q - 1.0) * historySize.zw;
    float2 mid = (q + (m - b) / m) * historySize.zw;
    float2 hi = (q + 2.0) * historySize.zw;
    float up = priorColor.SampleLevel(linearClamp, float2(mid.x, lo.y), 0).x;
    float left = priorColor.SampleLevel(linearClamp, float2(lo.x, mid.y), 0).x;
    float4 center = priorColor.SampleLevel(linearClamp, mid, 0);
    float right = priorColor.SampleLevel(linearClamp, float2(hi.x, mid.y), 0).x;
    float down = priorColor.SampleLevel(linearClamp, float2(mid.x, hi.y), 0).x;
    float y = ((center.x * m.x + left * a.x + right * d.x) * m.y +
               (down * d.y + up * a.y) * m.x) / (m.x * (a.y + d.y) + m.y);
    return float4(encodeLight(decodeLight(y) * state.x), center.yz * 2.00195694 - 1.0, center.w);
}

float4 accumulateColor(float4 old, float3 current, float3 lower, float3 upper,
                       float delta, float speed, float previousSpeed, uint flags) {
    float3 dir = current - old.xyz;
    float3 limit = float3(1024, 512, 512);
    float3 inverse = clamp(1.0 / dir, -limit, limit);
    float3 lo = lower - old.xyz, hi = upper - old.xyz;
    float3 enter = min(lo * inverse, hi * inverse);
    float clip = saturate(max(max(enter.x, enter.y), enter.z));
    if (flags & 2) {
        clip = min(clip, 1.0 - clipMotion.x * saturate(1.0 - clipMotion.y * max(speed, previousSpeed)));
    }
    float3 clipped = old.xyz + clip * dir;
    float minus = 0.0, plus = 0.0;
    if (flags & 4) {
        float t = saturate(min(abs(lo.x), abs(hi.x)) / clipResponse.y);
        minus = saturate(t * t * clipResponse.x * (3.0 - 2.0 * t));
    }
    if (flags & 8) {
        float ratio = clipResponse.z * min(old.x, lower.x) / (max(abs(lo.x), abs(hi.x)) + 1e-5);
        plus = saturate(saturate(1.0 - upper.x) * saturate(ratio) * clipResponse.w);
    }
    float count = accumulation.y * old.w;
    float base = count + 2.0 > accumulation.w ? state.w : max(1.0 / (count + 2.0), state.w);
    float weight = delta - minus * (1.0 - delta) + max(0.0, plus * (1.0 - delta) * base) + base;
    float age = count + 1.0;
    return float4(lerp(clipped, current, saturate(max(weight, 0.03125))), age - saturate(delta) * age);
}

groupshared float3 tile[100];
#ifdef BF_TEMPORAL_COC
groupshared float cocTile[100];
#endif

[numthreads(8, 8, 1)]
void temporalResolve(uint3 id : SV_DispatchThreadID, uint3 group : SV_GroupID, uint lane : SV_GroupIndex) {
    int2 last = int2(frameSize.xy) - 1;
    for (uint i = lane; i < 100; i += 64) {
        int2 q = clamp(int2(group.xy) * 8 + int2(i % 10, i / 10) - 1, 0, last);
        tile[i] = encodeColor(sceneColor[q]);
#ifdef BF_TEMPORAL_COC
        cocTile[i] = currentCoc[q];
#endif
    }
    GroupMemoryBarrierWithGroupSync();
    int2 p = int2(id.xy);
    if (any(p > last)) {
        return;
    }
    uint flags = asuint(rejection.z);
    float2 motion = motionAt(p, last);
    float2 projected = (float2(p) + 0.5) * frameSize.zw - motion;
    float2 uv = saturate(projected);
    float speed = length(motion) * state.z;
    bool uniformClass;
    uint category = classifySurface(p, last, uniformClass);
    nextSpeed[p] = speed;
    nextClass[p] = category;
    bool reject = (flags & 1) != 0 || any(projected != uv);
    float previousSpeed = 0.0, delta = 0.0;
    if (!reject) {
        previousSpeed = priorSpeed.SampleLevel(linearClamp, uv, 0);
        float diff = rejection.x * abs(speed - previousSpeed);
        delta = diff * diff;
        int2 pixel = min(int2(uv * historySize.xy), int2(historySize.xy) - 1);
        reject = delta > rejection.y || (uniformClass && category != priorClass[pixel]);
    }

    uint origin = (lane / 8) * 10 + lane % 8;
    float3 center = tile[origin + 11];
    float3 lo[2] = {center, center};
    float3 hi[2] = {center, center};
    float3 current = 0.0;
#ifdef BF_TEMPORAL_COC
    float coc = cocTile[origin + 11];
    float minCoc[2] = {coc, coc};
    float maxCoc[2] = {coc, coc};
#endif
    // 线性序号奇偶区分四角和四轴，两个区间都包含中心。
    [unroll]
    for (uint j = 0; j < 9; ++j) {
        uint at = origin + (j / 3) * 10 + j % 3;
        float3 c = tile[at];
        current += c * kernel[j / 4][j % 4];
        lo[j & 1] = min(lo[j & 1], c);
        hi[j & 1] = max(hi[j & 1], c);
#ifdef BF_TEMPORAL_COC
        minCoc[j & 1] = min(minCoc[j & 1], cocTile[at]);
        maxCoc[j & 1] = max(maxCoc[j & 1], cocTile[at]);
#endif
    }
    float4 result = float4(current, 0);
    if (!reject) {
        result = accumulateColor(historyAt(uv), current, (lo[0] + lo[1]) * 0.5, (hi[0] + hi[1]) * 0.5,
                                 delta, speed, previousSpeed, flags);
#ifdef BF_TEMPORAL_COC
        float prior = priorCoc.SampleLevel(linearClamp, uv, 0);
        float low = (minCoc[0] + minCoc[1]) * 0.5;
        float high = (maxCoc[0] + maxCoc[1]) * 0.5;
        float2 distance = 0.5 - abs(0.5 - frac(-motion * historySize.xy));
        float subpixel = saturate(accumulation.x * (distance.x + distance.y));
        float t = saturate(min(abs(high - prior), abs(low - prior)) * 20.0);
        float adjust = saturate(t * t * 0.8 * (3.0 - 2.0 * t));
        float weight = delta - adjust * (1.0 - delta) + state.w + max(subpixel * (1.0 - delta), 0.0);
        coc = lerp(clamp(prior, low, high), coc, saturate(max(weight, 0.03125)));
#endif
    }
#ifdef BF_TEMPORAL_COC
    nextCoc[p] = coc;
#endif
    float3 packed = float3(saturate(result.x), (result.yz + 1.0) * 0.49951124);
    nextColor[p] = float4(packed, accumulation.z * result.w);
    resolved[p] = float4(packed, frac(packed.x * 1023.0 + 0.5));
}

// 335bf7e1。锐化后恢复场景线性 HDR，抖色直接扰动非负浮点位型。
[[vk::binding(16, 0)]] Texture2D<float4> filtered;
[[vk::binding(17, 0)]] cbuffer SharpenParameters {
    float2 inverseSize;
    float strength;
    uint ditherFlags;
    float phase;
};

float4 temporalVertex(uint id : SV_VertexID) : SV_Position {
    return float4(id == 1 ? 3 : -1, id == 2 ? 3 : -1, 0, 1);
}

float4 temporalSharpen(float4 position : SV_Position) : SV_Target0 {
    int2 p = int2(position.xy);
    float3 sampleColor = filtered[p].xyz;
    float y = sampleColor.x;
    float2 uv = float2(p) * inverseSize;
    float4 neighbors = float4(filtered.GatherRed(linearClamp, uv).xz,
                              filtered.GatherRed(linearClamp, uv + inverseSize).xz);
    float4 a = saturate(1.0 - 12.0 * abs(neighbors - y));
    float vertical = a.y * a.z * 0.25;
    float horizontal = a.w * 0.25 * a.x;
    float gain = (2.0 * horizontal + 2.0 * vertical) * strength + 1.0;
    float detail = -neighbors.z * strength * vertical - neighbors.y * strength * vertical
                   - neighbors.w * strength * horizontal - neighbors.x * strength * horizontal;
    float3 c = float3(saturate(detail + gain * y), sampleColor.yz * 2.00195694 - 1.0);
    float3 rgb = float3(decodeLight(dot(c, float3(1, 0, 1.5748))),
                        decodeLight(dot(c, float3(1, -0.187324, -0.468124))),
                        decodeLight(dot(c, float3(1, 1.8556, -5.55112e-17))));
    if (ditherFlags != 0) {
        float seed = dot(position.xy, float2(0.06711056, 0.00583715)) + phase;
        float3 noise = frac(frac(seed + float3(0.25194108, 0, 0.16885383)) * 52.982918) - 0.5;
        float3 scale = (ditherFlags & 2) ? float3(131072, 131072, 262144) : float3(8192, 8192, 8192);
        rgb = min(asfloat(abs(asint(max(rgb, 0.0)) + int3(noise * scale))), 65504.0);
    }
    return float4(rgb, 1.0);
}

// 7778ee9f。近景为负，远景为正，使用原始反向深度，像素索引不偏移半格。
[[vk::binding(18, 0)]] cbuffer CocParameters {
    float2 cocInverseSize;
    float2 depthTransform;
    float4 focusRange;
    float4 radial;
    float radiusScale;
    float radiusBias;
};
[[vk::binding(19, 0), vk::image_format("r16f")]] RWTexture2D<float> signedCoc;

[numthreads(8, 8, 1)]
void temporalCoc(uint3 id : SV_DispatchThreadID) {
    uint width, height;
    signedCoc.GetDimensions(width, height);
    if (id.x >= width || id.y >= height) {
        return;
    }
    float z = depthTransform.x / (cameraDepth[id.xy] - depthTransform.y);
    float blur = 0.0;
    if (z >= focusRange.z) {
        blur = saturate((z - focusRange.z) / (focusRange.w - focusRange.z));
    } else if (z <= focusRange.x) {
        blur = -saturate((z - focusRange.x) / (focusRange.y - focusRange.x));
    }
    float base = (radiusScale * 0.5) * blur;
    float2 p = (float2(id.xy) * cocInverseSize - 0.5) * radial.xy;
    float offset = radial.x > 0.0 ? exp2(log2(dot(p, p)) * radial.z) : 0.0;
    float signScale = base < 0.0 ? -1.0 : 1.0;
    signedCoc[id.xy] = (base + (radiusBias + offset) * signScale * radial.w) * 0.03125;
}
