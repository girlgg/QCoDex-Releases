// 27309814 VS 119ff5ce。t0 每行 592 字节，+352 是 t66 地址，+364 起是 t6..21 偏移。
struct BfWeaponVertex {
    float4 channels : TEXCOORD0;
    float3 local : TEXCOORD1;
    float3 world : TEXCOORD2;
    float4 uv : TEXCOORD3;
    float2 stamp : TEXCOORD4;
    float3 rowX : TEXCOORD5;
    float3 rowY : TEXCOORD6;
    float3 rowZ : TEXCOORD7;
    float3 origin : TEXCOORD8;
    float normalY : TEXCOORD9;
    nointerpolation uint address : TEXCOORD10;
#ifdef BF_WEAPON_ARRAY
    nointerpolation uint selector : TEXCOORD11;
#endif
    float4 clip : SV_Position;
};

BfWeaponVertex bfWeaponVertex(BfVertex input, bool skinned) {
#ifdef BF_WEAPON_ARRAY
    const uint stride = 656, transformAt = 392;
#else
    const uint stride = 592, transformAt = 352;
#endif
    uint index = useInstanceAttribute != 0 ? input.attribute : input.instance;
#ifdef BF_WEAPON_SIGNAL
    uint address = bfInstanceAddress(index);
    uint base = bfTransformBase(address, false, 0);
    uint streamsAt = address;
#else
    uint address = (firstInstance + index) * stride;
    uint base = bfTransformBase(address + transformAt, false, 0);
    uint streamsAt = address + transformAt + 8;
#endif
    BfSkin skin = (BfSkin)0;
    if (skinned) {
        skin = bfSkinInputs(streamsAt, input.vertex, 10, 12);
    }
    uint wide = input.vertex * 8;
    uint narrow = input.vertex * 4;
    float3 local = bfSkinPosition(streamsAt, input.vertex);
    float3 normal = bfHalf4(bfStreamOffset(streamsAt, 2) + wide).xyz;
    float4 tangent = bfHalf4(bfStreamOffset(streamsAt, 3) + wide);
    // 7eda10ff %99..117 和 %187..228，刚性放置直接使用三行矩阵。
    float3x4 rows = bfObject(base);
    float3 bitangent = tangent.w * cross(normal, -tangent.xyz);
    float3 t = skinned ? bfSkinDirection(skin, base, -tangent.xyz) : normalize(mul((float3x3)rows, -tangent.xyz));
    float3 b = skinned ? bfSkinDirection(skin, base, bitangent) : normalize(mul((float3x3)rows, bitangent));
    float3 n = skinned ? bfSkinDirection(skin, base, normal) : normalize(mul((float3x3)rows, normal));
    BfWeaponVertex o;
    o.address = address;
#ifdef BF_WEAPON_ARRAY
    o.selector = streams.Load(bfStreamOffset(streamsAt, 15) + narrow) & 255;
#endif
    o.origin = skinned ? float3(transforms[base + 2].w, transforms[base + 3].w, transforms[base + 4].w) : rows._m03_m13_m23;
    o.local = local;
    o.normalY = normal.y;
    o.world = skinned ? bfSkinRelative(skin, base, local, 0) : bfTransform(rows, local);
    o.rowX = float3(t.x, b.x, n.x);
    o.rowY = float3(t.y, b.y, n.y);
    o.rowZ = float3(t.z, b.z, n.z);
    o.uv = float4(bfHalf2(streams.Load(bfStreamOffset(streamsAt, 4) + narrow)),
        bfHalf2(streams.Load(bfStreamOffset(streamsAt, 5) + narrow)));
    o.stamp = bfHalf2(streams.Load(bfStreamOffset(streamsAt, 6) + narrow));
#ifdef BF_WEAPON_SIGNAL
    o.channels = 0;
#else
    uint packed = streams.Load(bfStreamOffset(streamsAt, 9) + narrow);
    o.channels = float4((packed >> uint4(0, 8, 16, 24)) & 255) / 255.0;
#endif
    precise float3 v = (skinned ? bfSkinPoint(skin, base, local) : o.world) - eye;
    o.clip = float4(bfProjectRow(clipX, v), bfProjectRow(clipY, v), bfProjectRow(clipZ, v), bfProjectRow(clipW, v));
    return o;
}
float3 bfWeaponAccent(float response, float intensity, uint3 low, uint3 mid, uint3 high) {
    float energy = response * response * intensity;
    float3 accent = lerp(asfloat(low), asfloat(mid), saturate(energy * 3.00030017));
    accent = lerp(accent, asfloat(high), saturate((energy - 0.333299994) * 3.00030017)) * intensity;
    return accent;
}

float bfWeaponGloss(float3 n, float rough) {
    float3 dx = ddx_fine(n);
    float3 dy = ddy_fine(n);
    float variance = min((dot(dx, dx) + dot(dy, dy)) * 0.159154937, 0.18);
    return saturate(1 - sqrt(sqrt(saturate(variance + rough * rough * rough * rough))));
}

#ifdef BF_WEAPON_SIGNAL
// 86f1f41f 的 +0 单独绑定，+4..71 复用 68 字节的变换与流记录。
BfWeaponVertex skinSignal(BfVertex input) {
    return bfWeaponVertex(input, true);
}

[[vk::binding(0, 1)]] cbuffer BfSignal {
    uint4 surface_words[3];
    uint response_word;
    float3 low_color;
    uint illuminate;
    float3 mid_color;
    uint vertex_intensity;
    float3 high_color;
    uint draw_flags;
};
[[vk::binding(1, 1)]] Texture2D<float4> tex32;
[[vk::binding(2, 1)]] SamplerState repeatSampler;
[[vk::binding(3, 1)]] Texture2D<float4> tex33;
[[vk::binding(5, 1)]] Texture2D<float4> tex34;

// ca56e49e %43..86、%122..187。与完整武器材质共用三段颜色响应。
BfGBuffer signalGBuffer(BfWeaponVertex i) {
    float2 uv = i.uv.xy;
    float4 albedo = tex33.SampleBias(repeatSampler, uv, mipBias);
    float intensity = surface_words[1].w == 0 ? tex34.SampleBias(repeatSampler, uv, mipBias).r : i.stamp.x;
    float3 accent = bfWeaponAccent(clamp(asfloat(response_word), 0, 5), intensity,
        surface_words[0].xyz, surface_words[1].xyz, surface_words[2].xyz);
    float3 nmt = tex32.SampleBias(repeatSampler, uv, mipBias).rgb;
    float3 n = normalize(mul(float3x3(i.rowX, i.rowY, i.rowZ), bfProjectedNormal(nmt.xy)));
    float scalar = bfWeaponGloss(n, 1 - saturate(albedo.a));
    float3 color = albedo.rgb;
    float metal = nmt.b;
    bool enabled = surface_words[0].w != 0;
    if (enabled) {
        color = 1 - (1 - color) * (1 - accent);
        metal -= 3 * max(accent.r, max(accent.g, accent.b));
    }
    BfGBuffer result = bfProjectedOutput(n, normalize(eye - i.world), float4(color, scalar), 0.5, metal, 1, 1);
    result.radiance = float4(enabled ? accent : 0, 1);
    return result;
}
#else
#ifdef BF_WEAPON_ARRAY
BfWeaponVertex skinWeaponArray(BfVertex input) {
    return bfWeaponVertex(input, true);
}

// a3b97ae2 %229..248。实例行 +460 指向选择字，像素程序取低字节。
BfWeaponVertex staticWeaponArray(BfVertex input) {
    return bfWeaponVertex(input, false);
}
#else
BfWeaponVertex skinWeapon(BfVertex input) {
    return bfWeaponVertex(input, true);
}
BfWeaponVertex staticWeapon(BfVertex input) {
    return bfWeaponVertex(input, false);
}
#endif

[[vk::binding(0, 1)]] cbuffer BfWeapon {
#ifdef BF_WEAPON_ARRAY
    uint4 array_words[18];
#else
    uint4 surface_words[4];
#endif
    uint4 collection_words[33];
#ifdef BF_WEAPON_ARRAY
    uint4 instance_words[41];
#else
    uint4 instance_words[37];
#endif
    float2 detail_uv_scale;
    uint draw_flags;
    uint static_surface;
};
[[vk::binding(2, 1)]] SamplerState repeatSampler;
[[vk::binding(1, 1)]] Texture2D<float4> tex1;
[[vk::binding(3, 1)]] Texture2D<float4> tex2;
[[vk::binding(5, 1)]] Texture2D<float4> tex3;
[[vk::binding(7, 1)]] Texture2D<float4> tex4;
[[vk::binding(9, 1)]] Texture2D<float4> tex5;
[[vk::binding(11, 1)]] Texture2D<float4> tex32;
[[vk::binding(13, 1)]] Texture2D<float4> tex33;
[[vk::binding(15, 1)]] Texture2D<float4> tex34;
[[vk::binding(17, 1)]] Texture2D<float4> tex35;
[[vk::binding(19, 1)]] Texture2D<float4> tex36;
[[vk::binding(21, 1)]] Texture2D<float4> tex37;
[[vk::binding(23, 1)]] Texture2D<float4> tex38;
[[vk::binding(25, 1)]] Texture2D<float4> tex39;
#ifdef BF_WEAPON_ARRAY
[[vk::binding(27, 1)]] Texture2DArray<float4> detailArray;
[[vk::binding(29, 1)]] Texture2D<float4> tex40;
[[vk::binding(31, 1)]] Texture2D<float4> tex41;
[[vk::binding(33, 1)]] Texture2D<float4> tex42;
#else
[[vk::binding(27, 1)]] Texture2D<float4> tex40;
[[vk::binding(29, 1)]] Texture2D<float4> tex41;
[[vk::binding(31, 1)]] Texture2D<float4> tex42;

#endif

// 以 592 字节排列的字段起点表示共用输入。656 字节 set2 同身份字段跨过十个独有输入。
uint bfWeaponOffset(uint offset) {
#ifdef BF_WEAPON_ARRAY
    uint delta = offset >= 568 ? 64 : offset >= 476 ? 52 : offset >= 256 ? 40 :
        offset >= 216 ? 36 : offset >= 96 ? 32 : offset >= 52 ? 28 :
        offset >= 32 ? 24 : offset >= 24 ? 12 : offset >= 4 ? 4 : 0;
    return offset + delta;
#else
    return offset;
#endif
}

// PS 4048a9d0 %57..245。四个区段的相同参数没有固定步长。
float bfField(uint address, uint offset) {
    return asfloat(instanceRecords.Load(address + bfWeaponOffset(offset)));
}

float3 bfTriple(uint address, uint offset) {
    return asfloat(instanceRecords.Load3(address + bfWeaponOffset(offset)));
}

float bfSmooth(float x) {
    x = saturate(x);
    return x * x * (3 - 2 * x);
}

float bfOverlay(float a, float b) {
    return a < 0.5 ? 2 * a * b : 1 - 2 * (1 - a) * (1 - b);
}

float3 bfSpectrum(float t) {
    return cos((frac(t) + float3(2.0 / 3, 1.0 / 3, 0)) * 6.28318548);
}

float3 bfDerivativeNormal(float3 p, float2 uv, float3 normal, float2 rg) {
    float3 x = ddx_coarse(p);
    float3 y = ddy_coarse(p);
    float2 a = ddx_coarse(uv);
    float2 b = ddy_coarse(uv);
    if (all(abs(a) <= 1e-6) || all(abs(b) <= 1e-6)) {
        return normal;
    }
    float3 t = cross(y, normal) * a.x + cross(normal, x) * b.x;
    float3 s = cross(y, normal) * a.y + cross(normal, x) * b.y;
    float scale = rsqrt(max(dot(t, t), dot(s, s)));
    float3 v = bfProjectedNormal(rg);
    return -t * v.x * scale + s * scale * v.y + normal * v.z;
}

#ifdef BF_WEAPON_ARRAY
BfGBuffer weaponArrayGBuffer(BfWeaponVertex i) {
    uint4 surface_words[4] = {
        uint4(array_words[11].yzw, array_words[12].x),
        uint4(array_words[12].yzw, array_words[13].x),
        uint4(array_words[13].yzw, array_words[14].x),
        array_words[15]
    };
#else
BfGBuffer weaponGBuffer(BfWeaponVertex i) {
#endif
    uint p = i.address;
    float2 uv = i.uv.xy;
    float2 detail = i.uv.zw * asfloat(surface_words[3].xy);
    float2 baseUV = uv;
#ifdef BF_WEAPON_ARRAY
    if (array_words[17].x != 0) {
        baseUV = i.uv.zw * asfloat(array_words[14].y);
    }
#endif
    float4 albedo = tex42.SampleBias(repeatSampler, baseUV, mipBias);
    float4 nmt = tex41.SampleBias(repeatSampler, baseUV, mipBias);
    float4 pattern = tex5.SampleBias(repeatSampler, detail * bfField(p, 112), mipBias);
    uint region = i.channels.x < 0.625 ? 0 : i.channels.x < 0.75 ? 1 : i.channels.x < 0.875 ? 2 : 3;
    uint4 location = region == 0 ? uint4(472,116,200,108) : region == 1 ? uint4(320,164,448,80)
        : region == 2 ? uint4(324,468,104,484) : uint4(288,476,96,268);
    uint4 levels = region == 0 ? uint4(560,428,340,220) : region == 1 ? uint4(24,160,68,208)
        : region == 2 ? uint4(212,464,40,216) : uint4(120,168,64,124);
    uint2 colors = region == 0 ? uint2(172,548) : region == 1 ? uint2(84,524)
        : region == 2 ? uint2(304,536) : uint2(232,512);
    float3 emissionColor = bfTriple(p, 144);
    float enabledRegion = float(instanceRecords.Load(p + bfWeaponOffset(location.x)) != 0);
    float enabled = enabledRegion * float(all(emissionColor == 0));
    float threshold = bfField(p, location.y) * 1.96;
    float amount = bfField(p, location.z);
    float gain = bfField(p, location.w);
    float3 color = lerp(albedo.rgb, (gain * albedo.b).xxx,
        saturate(50 * nmt.a) * float(gain >= 0.001) * enabled);
    bool metallicPattern = instanceRecords.Load(p + bfWeaponOffset(296)) != 0;
    bool glossPattern = instanceRecords.Load(p + bfWeaponOffset(48)) != 0;
    float alpha = metallicPattern || glossPattern ? 1 : saturate(pattern.a);
    float lo = saturate(threshold - 0.981);
    float w = saturate((nmt.a - lo) / (saturate(threshold + 0.0199999809) - lo));
    float coverage = alpha * saturate(enabled * w * float(amount <= 0.99));
    color = lerp(color, pattern.rgb, coverage);
    float mask = saturate(float(nmt.a > 0) * amount * enabled * w);
    bool first = i.channels.w > 0.5;
    color = lerp(color, bfTriple(p, first ? colors.x : colors.y), mask);
    float4 control = tex40.SampleBias(repeatSampler, uv, mipBias);
    float2 microBase = 0.5;
#ifdef BF_WEAPON_ARRAY
    // 9ff2b12a %116..133、422..596 与 8df5b8ee 同构。两张索引表的上界不同。
    uint slice = array_words[min(i.selector, 3u)].x;
    slice = slice >= 1 && slice <= 4 ? slice : 0;
    float repeat = asfloat(array_words[4 + min(i.selector, 7u)].x);
    float4 grainLayer = detailArray.SampleBias(repeatSampler, float3(detail * repeat, slice), mipBias);
    if (slice != 4) {
        color *= 2 * grainLayer.b;
        microBase = 0.421875 + 0.15625 * grainLayer.rg;
    }
    if (array_words[17].z != 0) {
        float4 bounds = asfloat(array_words[16]);
        control.rgb = 1 - float3(float(i.local.y > 0),
            bfSmooth((i.local.y - bounds.x) / (bounds.z - bounds.x)),
            bfSmooth((i.local.y - bounds.y) / (bounds.w - bounds.y)));
    }
    bool tintEnabled = array_words[17].y == 0;
    float width = asfloat(instanceRecords.Load(p + 124));
    float mixGreen = abs(width) > 1.52587891e-5 ? saturate((control.g - 1 + width) / width) : 0;
    float redWidth = asfloat(instanceRecords.Load(p + 28));
    float mixRed = bfSmooth((control.r - 1 + redWidth) / redWidth);
    bool gated = instanceRecords.Load(p + 292) != 0;
    uint4 weightsAt = uint4(368, 216, 376, 476);
    float tintGain = lerp(asfloat(instanceRecords.Load(p + 32)), asfloat(instanceRecords.Load(p + weightsAt[region])), enabledRegion);
    mixRed *= first ? tintGain : 1;
    if (gated) {
        mixRed *= w * enabledRegion;
    }
    if (tintEnabled) {
        uint4 firstAt = uint4(280, 632, 164, 312);
        uint4 secondAt = uint4(644, 80, 8, 492);
        float3 tint = lerp(asfloat(instanceRecords.Load3(p + (first ? 44 : 620))),
            asfloat(instanceRecords.Load3(p + (first ? firstAt[region] : secondAt[region]))), enabledRegion);
        color = lerp(lerp(color, asfloat(instanceRecords.Load3(p + 516)), mixGreen), tint, mixRed);
    }
#endif
    float3 n = mul(float3x3(i.rowX, i.rowY, i.rowZ), bfProjectedNormal(nmt.rg));
    float3 view = normalize(eye - i.world);
    if (instanceRecords.Load(p + bfWeaponOffset(488)) != 0) {
        float2 scale = asfloat(instanceRecords.Load2(p + bfWeaponOffset(356)));
        float stripe = tex32.SampleBias(repeatSampler, uv * scale, mipBias).r;
        float h = bfField(p, 156) + (stripe * bfField(p, 224) + bfField(p, 228)) * (3 - 2 * dot(n, view));
        uint offset = region == 0 ? 204 : region == 1 ? 444 : region == 2 ? 264 : 500;
        color = lerp(color, 0.5 + 0.5 * bfField(p, 28) * bfSpectrum(h), bfField(p, offset) * nmt.a);
    }
    float metal = lerp(nmt.b, bfField(p, 44) * (metallicPattern ? pattern.a : 1), coverage);
    metal = lerp(metal, first ? bfField(p, levels.x) : saturate(2 * bfField(p, levels.w) - 1 + nmt.b), mask);
    float gloss = lerp(albedo.a, bfOverlay(albedo.a, bfField(p, 32) * (glossPattern ? pattern.a : 1)), coverage);
    float g = bfField(p, first ? levels.z : levels.y);
    g += (g * albedo.a - g) * 0.1 * saturate(g * 2 - 1);
    gloss = lerp(gloss, bfOverlay(gloss, g), mask);

#ifdef BF_WEAPON_ARRAY
    if (slice != 4) {
        gloss *= 2 * grainLayer.a;
    }
    if (tintEnabled) {
        float metalGate = (enabledRegion > 0.5 && gated) ? float(bfField(p, first ? levels.w : levels.x) >= 0.01) : float(!first);
        metal = saturate(metal + metalGate * mixRed);
        gloss = lerp(gloss, asfloat(instanceRecords.Load(p + 4)), mixGreen);
        gloss = lerp(gloss, asfloat(instanceRecords.Load(p + (first ? 76 : 248))), mixRed);
    }
#endif
    // %509..695。区域条件互斥，印花 UV 在单位方形外不访问纹理。
    float4 decal = 0, decalN = 0;
    bool inner = i.channels.z < 0.625;
    bool useDecal = all(i.stamp >= 0) && all(i.stamp <= 1) && i.channels.z < 0.75 &&
        instanceRecords.Load(p + bfWeaponOffset((inner ? 564 : 72))) != 0;
    if (useDecal) {
        decal = inner ? tex2.SampleBias(repeatSampler, i.stamp, mipBias)
                      : tex4.SampleBias(repeatSampler, i.stamp, mipBias);
        decalN = inner ? tex1.SampleBias(repeatSampler, i.stamp, mipBias)
                       : tex3.SampleBias(repeatSampler, i.stamp, mipBias);
    }
    float blend = bfSmooth(10 * decal.a);
    color = lerp(color, decal.rgb, blend);
    gloss = lerp(gloss, decal.a, blend);
    metal = lerp(metal, decalN.b, blend);
    float baseGloss = gloss;
    float3 normal = normalize(float3(i.rowX.z, i.rowY.z, i.rowZ.z));
    float3 radiance = 0;
    float effect = decalN.a * blend;
    if (instanceRecords.Load(p + bfWeaponOffset((inner ? 316 : 16))) != 0) {
        if (metal * effect >= 0.05) {
            color = metal * (0.5 + 0.3 * bfSpectrum((effect + 2) * (3 - 2 * dot(normal, view))));
        }
    } else {
        radiance = color * 1000 * effect;
    }

    // %696..902 水痕、雨滴、污渍与磨损覆盖。保留每一次比较的严格边界。
    float rain = bfField(p, 344);
    bool animatedRain = collection_words[0].y != 0;
    float wetness = max(float(animatedRain), rain);
    float streakMap = tex39.SampleBias(repeatSampler, detail * 1.8, mipBias).r;
    float streak = bfSmooth((streakMap - 1 + wetness) / wetness);
    float4 droplet = tex38.SampleBias(repeatSampler, detail * 6, mipBias);
    float pulse = animatedRain ? 1 - saturate(frac(phase * 0.1 + droplet.b) * 6 - 1)
        : float(droplet.b >= 1.01 - 0.25 * rain);
    float facing = 1 - saturate(-normal.y);
    float drop = facing * facing * pulse * saturate(1.2 * droplet.a - 0.1);
    float dirt = tex35.SampleBias(repeatSampler, detail * 1.1, mipBias).r;
    float strength = bfField(p, 128);
    float bias = 0;
    if (surface_words[3].z != 0) {
        float m = max(max(bfField(p, 492), bfField(p, 284)), max(bfField(p, 20), bfField(p, 332)));
        bias = (control.a * 0.25 - 0.125) * (m + strength) * saturate(i.normalY);
    }
    float stain = max(bias, saturate((1 - control.a) * 0.5 + control.g) * strength) * dirt;
    float4 wear = tex37.SampleBias(repeatSampler, detail, mipBias);
    float signal = bfOverlay(control.b, wear.a);
    float influence = (0.5 * bfSmooth((i.local.y - 0.09) * -24.9999981) + 0.5) * bfField(p, 292);
    float cut = float(1 - 0.972500026 * influence < signal);
    float edge = float(1 - 0.985000014 * influence < signal);
    float depth = bfField(p, 260);
    float exposed = bfSmooth((saturate(dirt * dirt * dirt) * i.normalY - 1 + depth) / depth);
    float abrasion = bfField(p, 348);
    float2 packedUV = frac(detail * 2);
    packedUV.x = (surface_words[3].w != 0 ? 0.5 : 0) + packedUV.x * 0.5;
    float4 residue = tex36.SampleBias(repeatSampler, packedUV, mipBias);
    float layer = bfField(p, 0);
    float dark = bfSmooth((residue.a - 1 + layer) / layer);
    float film = float(residue.b > 1 - min(floor(layer * 10) * 0.1, 0.9));
    float water = max(streak, drop);
    float3 powder = tex34.SampleBias(repeatSampler, detail * 4, mipBias).rgb;
    float sum = powder.r + powder.g + powder.b;
    float dust = bfField(p, 100);
    float deposit = bfSmooth((dust - 1 + control.a * control.a * control.a) / dust) * saturate(2 * dust) * sum;
    uint mode = surface_words[2].w;
    float exclude = mode == 0 ? saturate((albedo.g - 0.003 + albedo.r + albedo.b) * -333.333344)
        : mode == 1 ? saturate((albedo.a - 0.015) * -66.6666718) : 0;
    float intensity = surface_words[1].w == 0 ? tex33.SampleBias(repeatSampler, uv, mipBias).r : i.stamp.x;
    float response = clamp(bfField(p, 36), 0, 5);
    float3 accent = bfWeaponAccent(response, intensity, surface_words[0].xyz, surface_words[1].xyz, surface_words[2].xyz);
    bool illuminate = surface_words[0].w != 0;
    float keep = 1 - max(dark, film);

    // %1011..1296。印花和细节分别用自己的 UV 导数建基。
    float2 micro = lerp(lerp(microBase, float2(0.5, 0.5), blend), wear.rg, cut);
    if (1 - abrasion * 0.25 < wear.a) {
        micro = 1 - wear.rg;
    }
    micro = lerp(lerp(micro, residue.rg, film), droplet.rg, drop);
    n = lerp(n, bfDerivativeNormal(i.world, i.stamp, normal, decalN.rg * blend), blend);
    n = normalize(bfDerivativeNormal(i.world, i.uv.zw, n, micro));
    gloss *= 1 - stain;
    gloss = lerp(gloss, 0.65 + (cut * wear.b + wear.b) * 0.15, edge);
    gloss *= 1 - exposed;
    gloss = lerp(gloss, (residue.a * 0.3 + 0.2) * gloss, dark);
    gloss = lerp(gloss, 0.95, film);
    gloss = saturate(max(lerp(gloss, saturate(0.85 + streakMap * 0.15), streak), drop));
    if (dust > 0) {
        gloss = lerp(gloss, (1 - sum) * 0.5, deposit);
    }
    float rough = 1 - saturate(gloss * (1 - exclude));
    float scalar = bfWeaponGloss(n, rough);
    float ao = saturate((1 - exclude) * control.a);

    // %1449..1661。后面的颜色层依赖磨损前的对应分量。
    float3 wet = asfloat(collection_words[6].yzw);
    color = lerp(color, lerp(bfGlobalTint(collection_words[3].xyz), wet, max(rain, max(saturate(5 * streak), drop))), stain);
    color = lerp(color, (wear.b + 0.5) * wet, edge);
    color = lerp(color, asfloat(collection_words[15].xyz), exposed);
    if (1 - abrasion * 0.5 < wear.a) {
        color = lerp(float3(0.02842604, 0.0307134446, 0), asfloat(collection_words[16].xyz), saturate(2 * wear.a - 1));
    }
    float3 prior = color;
    color = lerp(color, float3(0.0333900228, 0.00838327967, 0.00195269601), dark);
    float3 pigment = float3(0.0423114114, 0.000303526991, 0.000607053982);
    float2 grain = 2 * residue.rg - 1;
    color = lerp(color, lerp(pigment, prior * float3(1, pigment.gb), dot(grain, grain) * film), film);
    float2 ripple = 2 * droplet.rg - 1;
    color = lerp(color, color * (asfloat(collection_words[0].w) + 0.4) * (1 - dot(ripple, ripple) * drop), water);
    if (dust > 0) {
        color = lerp(color, sum.xxx, deposit);
    }
    color *= 1 - exclude;
    metal *= (1 - cut) * keep * (1 - exclude);
    if (illuminate) {
        color = 1 - (1 - color) * (1 - accent);
        metal -= 3 * max(accent.r, max(accent.g, accent.b));
    }

    // %2097..2247。独立观察的 cb4[101].w 和 cb4[107].w 均为一。
    uint channel = instanceRecords.Load(p + bfWeaponOffset(504));
    float glow = channel == 0 ? nmt.a : channel == 1 ? control.r : 0;
    glow = saturate((glow - 0.02) * 1.02040815);
    radiance += glow * emissionColor;
    if (instanceRecords.Load(p + bfWeaponOffset(496)) != 0) {
        float distanceFade = saturate((length(i.origin - eye) - 10) * 0.0111111114);
        float visible = saturate((glow - distanceFade) / (1 - distanceFade));
        float time = bfField(p, 508) * phase;
        uint style = instanceRecords.Load(p + bfWeaponOffset(440));
        float wave = 0;
        if (style == 0) {
            wave = saturate(sin(time + baseGloss * 65) * 0.6 + 0.399999976);
        } else if (style == 1) {
            wave = abs((frac(time) - 0.5) * 2);
        } else if (style == 2) {
            wave = bfSmooth((0.75 - frac(time - abs(i.local.z))) * 1.33333337);
        } else if (style == 3) {
            float offset = i.local.z / max(bfField(p, 480), 0.001);
            float t = frac((instanceRecords.Load(p + bfWeaponOffset(432)) != 0 ? offset : -offset) + time);
            float start = bfField(p, 76);
            float f = min(saturate((t - start) / (0.5 - start)), saturate((t - 1) * -2));
            wave = f * f * f * f * f;
        }
        radiance += visible * saturate(bfTriple(p, 188)) * lerp(bfField(p, 256), bfField(p, 300), wave);
    }
    radiance *= (1 - stain) * (1 - cut) * keep;
    if (illuminate) {
        radiance += accent;
    }

    float power = exp2(-1 - 16 * (1 - scalar) * (1 - scalar));
    float visibility = saturate(ao - 1 + pow(saturate(dot(normalize(n), view)) + ao, power));
    BfGBuffer result;
    result.primary = bfPackPrimary(n, scalar);
    result.color = float4(saturate(color), visibility);
    result.attributes = float4(0, saturate(metal), saturate(0.5 - 0.144 * water), 240.0 / 255);
    result.radiance = float4(radiance, 1);
    result.auxiliary = uint4(bfPackOct24(n) | uint2(0, uint(ao * 255 + 0.5) << 8), 255, 0);
    return result;
}
#endif
