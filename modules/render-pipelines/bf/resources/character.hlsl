// 27309814。041e8d5b 读取 256 字节记录与两组四权重，25c9912f 和 24ae3493 使用一组四权重，分别读取 252 和 256 字节记录。
struct BfCharacterVertex {
    float4 normal : TEXCOORD0;
    float3 world : TEXCOORD1;
    float3 local : TEXCOORD2;
    float4 uv : TEXCOORD3;
    nointerpolation uint address : TEXCOORD4;
    float3 origin : TEXCOORD5;
    float3 rowX : TEXCOORD6;
    float3 rowY : TEXCOORD7;
    float3 rowZ : TEXCOORD8;
#ifdef BF_CHARACTER_PATCH
    float blue : TEXCOORD9;
#elif defined(BF_CHARACTER_MASK)
    float vertexAlpha : TEXCOORD9;
    nointerpolation uint selector : TEXCOORD10;
#endif
    float4 clip : SV_Position;
};

[[vk::binding(0, 1)]] cbuffer BfCharacter {
#if defined(BF_CHARACTER_PATCH)
    uint4 surface_words[4];
#elif defined(BF_CHARACTER_RESPONSE)
    uint4 surface_words[3];
#elif defined(BF_CHARACTER_MASK)
    uint4 surface_words[7];
#else
    uint4 surface_words[6];
#endif
    uint4 character_words[4];
    uint4 collection_words[33];
#if defined(BF_CHARACTER_PATCH)
    uint4 instance_words[15];
    uint patch_flags;
#elif defined(BF_CHARACTER_RESPONSE)
    uint4 instance_words[12];
#elif defined(BF_CHARACTER_MASK)
    uint4 instance_words[14];
    uint4 mask_words[2];
#elif defined(BF_CHARACTER_WIND)
    uint4 instance_words[17];
#else
    uint4 instance_words[16];
#endif
#if !defined(BF_CHARACTER_RESPONSE) && !defined(BF_CHARACTER_PATCH)
    float detail_uv_scale;
#endif
    uint draw_flags;
};
// 27309814 spc_character。环境末字是预览端存在位图，原集合只声明前 15 个分量。
float4 bfCharacterCollection(uint row) {
    uint mask = characterEnvironment[3].w >> (4 * row);
    uint4 chosen = uint4(mask & 1, mask & 2, mask & 4, mask & 8);
    return asfloat(select(chosen != 0, characterEnvironment[row], character_words[row]));
}

[[vk::binding(2, 1)]] SamplerState repeatSampler;
#ifdef BF_CHARACTER_PATCH
[[vk::binding(1, 1)]] Texture2D<float4> tex1;
[[vk::binding(3, 1)]] Texture2D<float4> tex32;
[[vk::binding(5, 1)]] Texture2D<float4> tex33;
[[vk::binding(7, 1)]] Texture2D<float4> tex34;
[[vk::binding(9, 1)]] Texture2DArray<float4> tex35;
[[vk::binding(11, 1)]] Texture2D<float4> tex36;
[[vk::binding(13, 1)]] Texture2D<float4> tex39;
[[vk::binding(15, 1)]] Texture2D<float4> tex40;
[[vk::binding(17, 1)]] Texture2D<float4> tex9;
[[vk::binding(19, 1)]] Texture2D<float4> tex7;
[[vk::binding(21, 1)]] Texture2D<float4> tex6;
[[vk::binding(23, 1)]] Texture2D<float4> tex5;
[[vk::binding(25, 1)]] Texture2D<float4> tex8;
[[vk::binding(27, 1)]] Texture2D<float4> tex4;
[[vk::binding(29, 1)]] Texture2D<float4> tex3;
[[vk::binding(31, 1)]] Texture2D<float4> tex2;
[[vk::binding(18, 1)]] SamplerState patchSampler;
#elif defined(BF_CHARACTER_RESPONSE)
[[vk::binding(1, 1)]] Texture2D<float4> tex32;
[[vk::binding(3, 1)]] Texture2D<float4> tex33;
[[vk::binding(5, 1)]] Texture2D<float4> tex36;
[[vk::binding(7, 1)]] Texture2D<float4> tex37;
[[vk::binding(9, 1)]] Texture2D<float4> tex38;
[[vk::binding(11, 1)]] Texture2D<float4> tex39;
#else
[[vk::binding(1, 1)]] Texture2D<float4> tex1;
[[vk::binding(3, 1)]] Texture2D<float4> tex32;
#ifdef BF_CHARACTER_MASK
[[vk::binding(5, 1)]] Texture2D<float4> tex35;
[[vk::binding(7, 1)]] Texture2D<float4> tex36;
[[vk::binding(9, 1)]] Texture2DArray<float4> tex37;
[[vk::binding(11, 1)]] Texture2D<float4> tex38;
[[vk::binding(13, 1)]] Texture2D<float4> tex39;
[[vk::binding(15, 1)]] Texture2D<float4> tex40;
[[vk::binding(17, 1)]] Texture2D<float4> tex41;
[[vk::binding(19, 1)]] Texture2D<float4> tex42;
[[vk::binding(21, 1)]] Texture2D<float4> tex43;
#else
[[vk::binding(5, 1)]] Texture2D<float4> tex33;
[[vk::binding(7, 1)]] Texture2D<float4> tex36;
[[vk::binding(9, 1)]] Texture2D<float4> tex37;
[[vk::binding(11, 1)]] Texture2D<float4> tex38;
[[vk::binding(13, 1)]] Texture2D<float4> tex39;
[[vk::binding(15, 1)]] Texture2D<float4> tex40;
[[vk::binding(17, 1)]] Texture2DArray<float4> tex41;
[[vk::binding(19, 1)]] Texture2D<float4> tex42;
#endif

#endif

#ifdef BF_CHARACTER_PATCH
BfCharacterVertex bfCharacterSurface(BfVertex input, bool staticObject) {
    const uint stride = 236, transformAt = 136;
#elif defined(BF_CHARACTER_RESPONSE)
BfCharacterVertex skinResponseCharacter(BfVertex input) {
    const uint stride = 180, transformAt = 96;
#elif defined(BF_CHARACTER_MASK)
// b7c47345 %15..35、%1275..1294。t10 归一化 Alpha，t16.x 保留无符号选择值。
BfCharacterVertex skinMaskedCharacter(BfVertex input) {
    const uint stride = 216, transformAt = 120;
#elif defined(BF_CHARACTER_WIND)
BfCharacterVertex skinWindCharacter(BfVertex input) {
    const uint stride = 260, transformAt = 148;
#else
BfCharacterVertex bfCharacterSurface(BfVertex input, bool staticObject) {
    const uint stride = 256, transformAt = 144;
#endif
    uint index = useInstanceAttribute != 0 ? input.attribute : input.instance;
    uint removed = (draw_flags & 0x4000) != 0 ? 4 : 0;
    uint p = (stride - removed) * (firstInstance + index);
    uint address = p + transformAt - removed;
    uint base = bfTransformBase(address, false, 0);
#if defined(BF_CHARACTER_RESPONSE) || defined(BF_CHARACTER_MASK) || defined(BF_CHARACTER_WIND)
    const bool staticObject = false;
#endif
    BfCharacterVertex o;
    o.address = p;
#ifdef BF_CHARACTER_PATCH
    o.blue = float((streams.Load(bfStreamOffset(address, 9) + input.vertex * 4) >> 16) & 255) / 255;
#elif defined(BF_CHARACTER_MASK)
    o.vertexAlpha = float(streams.Load(bfStreamOffset(address, 9) + input.vertex * 4) >> 24) / 255;
    o.selector = streams.Load(bfStreamOffset(address, 15) + input.vertex * 4) & 255;
#endif
    uint origin = base + (staticObject ? 1 : 2);
    o.origin = float3(transforms[origin].w, transforms[origin + 1].w, transforms[origin + 2].w);
    o.local = bfSkinPosition(address, input.vertex);
    float3 normal = bfHalf4(bfStreamOffset(address, 2) + input.vertex * 8).xyz;
    float4 tangent = bfHalf4(bfStreamOffset(address, 3) + input.vertex * 8);
    float3 n, t, bit, toEye;
    precise float3 worldPoint;
    float3 bitangent = cross(normal, -tangent.xyz) * tangent.w;
    // 25c9912f %65..264、%439..481。已核验的 Float3 排列取一组权重，视线在加权前减原点。
    // 7f6c781e %49..92、%149..182、%202..238。静态矩阵从表头后一行开始。
    if (staticObject) {
        float3x4 rows = bfObject(base);
        float3x3 rotation = (float3x3)rows;
        float3 offset = mul(rotation, o.local);
        o.world = offset + o.origin;
        toEye = (eye - o.origin) - offset;
        worldPoint = bfTransform(rows, o.local);
        n = normalize(mul(rotation, normal));
        t = normalize(mul(rotation, -tangent.xyz));
        bit = normalize(mul(rotation, bitangent));
    } else if (firstWeightsOnly != 0) {
        BfSkin a = bfSkinInputs(address, input.vertex, 10, 12);
        o.world = bfSkinRelative(a, base, o.local, 0);
        toEye = -bfSkinRelative(a, base, o.local, eye);
        worldPoint = bfSkinPoint(a, base, o.local);
        n = bfSkinDirection(a, base, normal);
        t = bfSkinDirection(a, base, -tangent.xyz);
        bit = bfSkinDirection(a, base, bitangent);
    } else {
        BfSkin a = bfSkinInputs(address, input.vertex, 10, 12);
        BfSkin b = bfSkinInputs(address, input.vertex, 11, 13);
        o.world = bfEightRelative(a, b, base, o.local, 0);
        toEye = eye - o.world;
        worldPoint = bfEightPoint(a, b, base, o.local);
        n = bfEightNormal(a, b, base, normal);
        t = bfEightNormal(a, b, base, -tangent.xyz);
        bit = bfEightNormal(a, b, base, bitangent);
    }
    o.rowX = float3(t.x, bit.x, n.x);
    o.rowY = float3(t.y, bit.y, n.y);
    o.rowZ = float3(t.z, bit.z, n.z);
    float3 wave = 0;
#ifdef BF_CHARACTER_WIND
    uint color = streams.Load(bfStreamOffset(address, 9) + input.vertex * 4);
    wave = bfCharacterWave(o.local, n, color, false);
    o.world += wave;
    toEye = eye - o.world;
#endif
    float rim = 1 - saturate(dot(normalize(toEye), n));
    o.normal = float4(normal, asfloat(character_words[2].w) * saturate(o.local.y * 0.5) * saturate(n.y)
        + rim * rim * (1 - saturate(o.local.y)) * bfCharacterCollection(3).x);
    o.uv = float4(bfHalf2(streams.Load(bfStreamOffset(address, 4) + input.vertex * 4)),
        bfHalf2(streams.Load(bfStreamOffset(address, 5) + input.vertex * 4)));
    precise float3 v = worldPoint + wave - eye;
    o.clip = float4(bfProjectRow(clipX, v), bfProjectRow(clipY, v), bfProjectRow(clipZ, v), bfProjectRow(clipW, v));
    return o;
}

#ifdef BF_CHARACTER_PATCH
BfCharacterVertex skinPatch(BfVertex input) {
    return bfCharacterSurface(input, false);
}

BfCharacterVertex staticPatch(BfVertex input) {
    return bfCharacterSurface(input, true);
}
#elif !defined(BF_CHARACTER_RESPONSE) && !defined(BF_CHARACTER_MASK) && !defined(BF_CHARACTER_WIND)
BfCharacterVertex skinCharacter(BfVertex input) {
    return bfCharacterSurface(input, false);
}

BfCharacterVertex staticCharacter(BfVertex input) {
    return bfCharacterSurface(input, true);
}
#endif

// 6b8a946b 在 104 插入风场索引，其后的字段按相同身份顺移一字。
uint bfCharacterOffset(uint offset) {
#ifdef BF_CHARACTER_PATCH
    // set2 8997326853215342384 与 14634799749524651370。+68 起为四个徽章开关。
    uint field = offset >= 124 ? offset - 8 : offset >= 108 ? offset - 4 :
        offset >= 96 ? offset : offset >= 72 ? offset + 12 : offset >= 60 ? offset - 4 : offset;
    return field >= 116 && (draw_flags & 0x4000) != 0 ? field - 4 : field;
#elif defined(BF_CHARACTER_RESPONSE)
    // 4f57fcc7 与 6bfe80b1 仅在第二骨骼表后的字段相差一个字。
    uint field = offset >= 252 ? 172 : offset >= 240 ? 168 : offset >= 224 ? 164 :
        offset >= 212 ? 160 : offset >= 128 ? offset - 52 : offset >= 108 ? offset - 40 :
        offset >= 96 ? 52 : offset >= 60 ? offset - 32 : offset == 52 ? 24 : offset >= 36 ? 8 : offset == 8 ? 4 : 0;
    return field >= 76 && (draw_flags & 0x4000) == 0 ? field + 4 : field;
#elif defined(BF_CHARACTER_MASK)
    // set2 1073444803475536245。仅对参与共享分层算法的同身份字段换算地址。
    uint field = offset >= 252 ? 208 : offset >= 212 ? offset - 36 : offset >= 124 ? offset - 28 :
        offset >= 108 ? offset - 20 : offset >= 96 ? offset - 16 : offset >= 60 ? offset - 4 : offset;
    // e2f373e2 在 +96 插入第二骨骼表的地址。
    return field >= 96 && (draw_flags & 0x4000) == 0 ? field + 4 : field;
#else
    if (offset >= 124 && (draw_flags & 0x4000) != 0) {
        offset -= 4;
    }
#ifdef BF_CHARACTER_WIND
    return offset >= 104 ? offset + 4 : offset;
#else
    return offset;
#endif
#endif
}

float bfField(uint p, uint offset) {
    return asfloat(instanceRecords.Load(p + bfCharacterOffset(offset)));
}

float3 bfTriple(uint p, uint offset) {
    return asfloat(instanceRecords.Load3(p + bfCharacterOffset(offset)));
}

float bfSmooth(float x) {
    float t = saturate(x);
    return t * t * (3 - 2 * t);
}

float bfFacing(float3 delta, float3 normal) {
    return all(delta == 0) ? 0 : dot(normalize(delta), normal);
}

float bfLobe(float3 delta, float3 normal, float start, float scale) {
    return (1 - bfSmooth((length(delta) - start) * scale)) * saturate((bfFacing(delta, normal) + 0.5) * (2.0 / 3));
}

float bfThreshold(float value, float width) {
    return saturate((value - 1 + width) / width);
}

// b4b40a01 %242..460、%564..681。两层共用空间函数，分别读取各自的六项控制。
float bfRegion(float3 pos, float3 normal, float upper, uint p, bool second) {
    float y = pos.y + 0.07;
    float low = 1 - saturate(saturate(y) / (0.25 * bfField(p, second ? 212 : 76)));
    float left = bfSmooth((length(pos - float3(-0.56, 1.3, 0.12)) - 0.2) * 5);
    float right = bfSmooth((length(pos - float3(0.56, 1.3, 0.12)) - 0.2) * 5);
    float l = saturate(2 * bfFacing(float3(-0.45, 1.15, 0.03) - pos, normal)) * (1 - left);
    float r = saturate(2 * bfFacing(float3(0.45, 1.15, -0.03) - pos, normal)) * (1 - right);
    float tilt = (6 - y * 1.8) * pos.z * left * right;
    float axial = l + normal.z * 0.75 + 0.25 + r;
    float a = bfField(p, second ? 112 : 68);
    float b = bfField(p, second ? 64 : 8);
    float front = max(upper * bfThreshold(saturate(axial + a * tilt), a),
        (1 - upper) * bfThreshold(saturate(axial + b * tilt), b));
    float back = max(upper * bfThreshold(saturate((pos.z - 0.1) * -2.5), bfField(p, second ? 140 : 60)),
        (1 - upper) * bfThreshold(saturate((pos.z - 0.1) * -4.5), bfField(p, second ? 80 : 224)));
    float sides = max(bfLobe(float3(0.15, 0.45, 0.15) - pos, normal, 0, 2.85714293),
        bfLobe(float3(-0.15, 0.45, 0.15) - pos, normal, 0, 2.85714293));
    return max(max(low, max(front, back)), saturate(4 * sides * bfField(p, second ? 252 : 136)));
}

float bfHeight(float y, float level) {
    float h = bfSmooth((y * 0.8 + 0.07) / (level + 0.07));
    float start = (level * 0.199999988 + 0.55) * level;
    return bfSmooth((h - start) / (1 + level * 0.100000024 - start));
}

float3 bfNormalXY(float2 xy) {
    return float3(xy, sqrt(saturate(1 - xy.y * xy.y - xy.x * xy.x)));
}

float3 bfTint(float3 dye, float3 original) {
    return all(dye == 0) ? original : dye;
}

#ifdef BF_CHARACTER_MASK
float bfCharacterHash(float2 cell) {
    return frac(sin(dot(cell, float2(127.1, 311.7))) * 43758.546875);
}

// 59314a8a %75..205。四格值噪声调制三色渐变，按选择值施加叠加混合。
float3 bfCharacterGradient(BfCharacterVertex i, float3 base) {
    float4 a = asfloat(surface_words[0]);
    float4 b = asfloat(surface_words[1]);
    float4 c = asfloat(surface_words[2]);
    float4 range = asfloat(surface_words[4]);
    float2 pos = i.uv.xy * a.w;
    float2 grid = floor(pos);
    float2 w = smoothstep(0, 1, frac(pos));
    float noise = lerp(lerp(bfCharacterHash(grid), bfCharacterHash(grid + float2(1,0)), w.x),
        lerp(bfCharacterHash(grid + float2(0,1)), bfCharacterHash(grid + 1), w.x), w.y);
    float weight = 2 * saturate(saturate((2 * i.vertexAlpha - range.w) /
        (asfloat(surface_words[5].x) - range.w)) + noise * b.w);
    float3 dye = lerp(lerp(a.rgb, b.rgb, saturate(weight)), c.rgb, saturate(weight - 1));
    float3 overlay = bfDetailOverlay(base, dye);
    return lerp(base, overlay, i.selector == surface_words[2].w ? range.z : 0);
}

BfGBuffer maskedCharacterGBuffer(BfCharacterVertex i, bool front : SV_IsFrontFace) {
#elif defined(BF_CHARACTER_PATCH)
BfFaceTargets patchGBuffer(BfCharacterVertex i) {
#elif defined(BF_CHARACTER_RESPONSE)
BfGBuffer responseCharacterGBuffer(BfCharacterVertex i) {
#elif defined(BF_CHARACTER_WIND)
BfGBuffer windCharacterGBuffer(BfCharacterVertex i) {
#else
BfGBuffer characterGBuffer(BfCharacterVertex i) {
#endif
    uint p = i.address;
#ifdef BF_CHARACTER_RESPONSE
    // 6bfe80b1 %49..80。t39 的 Alpha 保持原值，t32.b 只调节 RGB。
    float4 source = tex39.SampleBias(repeatSampler, i.uv.xy, mipBias);
    float3 response = tex32.SampleBias(repeatSampler, i.uv.xy, mipBias).rgb;
    bool overrideResponse = surface_words[0].w != 0;
    float releaseTint = asfloat(surface_words[1].z) * (overrideResponse ? 1 : response.b);
    float3 color = lerp(source.rgb * asfloat(instanceRecords.Load3(p + 56)), source.rgb, releaseTint);
#else
#ifdef BF_CHARACTER_PATCH
    uint k = bfPatchIndex(i.blue);
    bool useLayer = surface_words[1].z != 0;
    bool activePatch = (patch_flags & (1u << k)) != 0;
    float4 patchColor = 0;
    if (activePatch) {
        if (k == 0) patchColor = tex9.SampleBias(patchSampler, i.uv.xy, mipBias);
        else if (k == 1) patchColor = tex7.SampleBias(patchSampler, i.uv.xy, mipBias);
        else if (k == 2) patchColor = tex6.SampleBias(patchSampler, i.uv.xy, mipBias);
        else patchColor = tex5.SampleBias(patchSampler, i.uv.xy, mipBias);
    }
    float4 source = patchColor;
    if (useLayer) source.rgb = tex33.SampleBias(repeatSampler, i.uv.xy, mipBias).rgb;
#elif defined(BF_CHARACTER_MASK)
    float4 source = 0;
    if (i.selector == 0) source = tex41.SampleBias(repeatSampler, i.uv.xy, mipBias);
    if (i.selector == 1) source = tex43.SampleBias(repeatSampler, i.uv.xy, mipBias);
    source.rgb = bfCharacterGradient(i, source.rgb);
#else
    float4 source = tex40.SampleBias(repeatSampler, i.uv.xy, mipBias);
#endif
    float3 color = source.rgb;
#ifdef BF_CHARACTER_PATCH
    if (useLayer && instanceRecords.Load(p + bfCharacterOffset(124)) != 0) {
#else
    if (instanceRecords.Load(p + bfCharacterOffset(124)) != 0) {
#endif
        float3 pattern = tex1.SampleBias(repeatSampler, i.uv.zw * bfField(p, 4), mipBias).rgb;
        float3 dye = instanceRecords.Load(p + bfCharacterOffset(100)) != 0 ? pattern : bfTriple(p, 24);
#ifdef BF_CHARACTER_PATCH
        float3 regions = tex32.SampleBias(repeatSampler, i.uv.xy, mipBias).rgb;
#elif defined(BF_CHARACTER_MASK)
        float3 regions = 0;
        if (i.selector == 0) regions = tex40.SampleBias(repeatSampler, i.uv.xy, mipBias).rgb;
        if (i.selector == 1) regions = tex39.SampleBias(repeatSampler, i.uv.xy, mipBias).rgb;
#else
        float3 regions = tex38.SampleBias(repeatSampler, i.uv.xy, mipBias).rgb;
#endif
        color = lerp(color, bfTint(dye, source.rgb), regions.r);
        color = lerp(color, bfTint(bfTriple(p, 12), source.rgb), regions.g);
        color = lerp(color, bfTint(bfTriple(p, 228), source.rgb), regions.b);
    }
#if !defined(BF_CHARACTER_MASK) && !defined(BF_CHARACTER_PATCH)
    float3 accent = bfTriple(p, 84);
    bool enabled = instanceRecords.Load(p + bfCharacterOffset(244)) != 0;
    float4 control = asfloat(surface_words[4]);
    float3 key = source.rgb - asfloat(surface_words[0].xyz);
    float match = saturate(bfSmooth((key.g - key.r + control.y) / control.y)
        * bfSmooth((key.g - key.b + control.y) / control.y));
    match = control.y >= 0 ? 1 - match : match;
    float mask = tex32.SampleBias(repeatSampler, i.uv.zw, mipBias).r;
    color = lerp(color, accent, (enabled ? saturate(match / control.z) : 0) * mask * 0.2);
#endif
#endif
    float4 c0 = bfCharacterCollection(0);
    float4 c1 = bfCharacterCollection(1);
    float4 c2 = bfCharacterCollection(2);
    float4 c3 = bfCharacterCollection(3);
    color = saturate(color * (1 + c0.x * 0.256000042));
#ifdef BF_CHARACTER_PATCH
    float3 pos = i.local + (surface_words[2].z != 0 ? asfloat(surface_words[0].xyz) : 0);
    bool layers = surface_words[2].w != 0;
#elif defined(BF_CHARACTER_RESPONSE)
    float3 pos = i.local + (surface_words[1].w != 0 ? asfloat(surface_words[0].xyz) : 0);
    bool layers = surface_words[2].x != 0;
#elif defined(BF_CHARACTER_MASK)
    float3 pos = i.local + (surface_words[5].y != 0 ? asfloat(surface_words[3].xyz) : 0);
    bool layers = surface_words[5].z != 0;
#else
    float3 pos = i.local + (surface_words[5].x != 0 ? asfloat(surface_words[2].xyz) : 0);
    bool layers = surface_words[5].y != 0;
#endif
    float3 normal = i.normal.xyz;
    float upper = saturate((pos.y - 0.83) * 9.99999809);
    float distanceToOrigin = length(i.origin - eye);
    float fade = bfSmooth((length(pos - float3(0, 1.7, 0.1)) - 0.1) * 2.85714293);
    float farLimit = asfloat(collection_words[16].w);
    float nearLimit = asfloat(collection_words[17].x);
    float amount = collection_words[18].y != 0 ? max(bfField(p, 112), bfField(p, 68))
        : lerp(fade, 1, saturate((distanceToOrigin - nearLimit) / (farLimit - nearLimit)));
    float level = bfField(p, 0);
    float scale = amount * (0.75 + level * 0.25) * bfHeight(pos.y, level);
#ifdef BF_CHARACTER_PATCH
    float3 first = tex39.SampleBias(repeatSampler, i.uv.zw * 6, mipBias).rgb;
    float4 second = tex40.SampleBias(repeatSampler, i.uv.zw * 4, mipBias);
#elif defined(BF_CHARACTER_MASK)
    float3 first = tex35.SampleBias(repeatSampler, i.uv.zw * 6, mipBias).rgb;
    float4 second = tex36.SampleBias(repeatSampler, i.uv.zw * 4, mipBias);
#else
    float3 first = tex36.SampleBias(repeatSampler, i.uv.zw * 6, mipBias).rgb;
    float4 second = tex37.SampleBias(repeatSampler, i.uv.zw * 4, mipBias);
#endif
    float layerA = bfRegion(pos, normal, upper, p, false) * scale * first.b;
    float alpha = second.a;
    float remap = saturate(2.00000024 * alpha - alpha * alpha * (0.999999046 + 9.53674316e-7 * alpha));
    float strength = bfRegion(pos, normal, upper, p, true) * scale;
    float layerB = saturate(strength * remap / (1 - strength * 0.5));
    float4 weights = asfloat(instanceRecords.Load4(p + bfCharacterOffset(36)));
    float4 lobes = float4(bfLobe(float3(0, 1, 1) - pos, normal, 1.35, 5.00000191),
        bfLobe(float3(1, 1, 0) - pos, normal, 1.35, 5.00000191),
        bfLobe(float3(-1, 1, 0) - pos, normal, 1.35, 5.00000191),
        bfLobe(float3(0, 1, -1) - pos, normal, 1.35, 5.00000191));
    float4 blends = saturate(weights * lobes);
    float layerC = max(max(blends.x, blends.y), max(blends.z, blends.w)) * amount;
    if (layers) {
        color = lerp(color, bfGlobalTint(collection_words[3].xyz), layerA);
        float3 tone = asfloat(collection_words[6].yzw);
        color = lerp(color, lerp(tone, saturate(tone + 0.05), second.b), layerB);
        color = lerp(color, asfloat(collection_words[15].xyz), first.b * normal.y * bfField(p, 108));
#ifdef BF_CHARACTER_PATCH
        color = lerp(color, tex36.SampleBias(repeatSampler, i.uv.zw * 6, mipBias).rgb, layerC);
#elif defined(BF_CHARACTER_MASK)
        color = lerp(color, tex32.SampleBias(repeatSampler, i.uv.zw * 6, mipBias).rgb, layerC);
#else
        color = lerp(color, tex33.SampleBias(repeatSampler, i.uv.zw * 6, mipBias).rgb, layerC);
#endif
        uint choice = instanceRecords.Load(p + bfCharacterOffset(72));
        float3 axis = choice == 0 ? float3(1, 0, 0) : choice == 1 ? float3(0, 1, 0) : float3(0, 0, 1);
        color = lerp(color, axis, bfSmooth((normal.y - 0.2) * 5) * bfField(p, 96));
    }
    float depth = layers ? level : 0;
    float dark = (1 - bfHeight(pos.y, depth)) * (0.75 + 0.25 * depth);
    float mixWeight = max(float(collection_words[0].y != 0), max(max(0, dark), bfField(p, 132) * upper) * amount);
    color = lerp(color, color * asfloat(collection_words[0].w), mixWeight);

#ifdef BF_CHARACTER_PATCH
    // 682a772c %1023..1113。层索引控制 AO，切线旋转取数组蓝通道，徽章法线蓝通道单独控制金属度。
    float3 mask = tex34.SampleBias(repeatSampler, i.uv.zw, mipBias).rgb;
    float3 coord = bfPatchLayer(i.uv.zw, mask, uint3(surface_words[0].w, surface_words[1].xy), asfloat(surface_words[2].y));
    float3 detail = tex35.SampleBias(repeatSampler, coord, mipBias).rgb;
    float3 nx = 0;
    if (activePatch) {
        if (k == 0) nx = tex8.SampleBias(patchSampler, i.uv.xy, mipBias).rgb;
        else if (k == 1) nx = tex4.SampleBias(patchSampler, i.uv.xy, mipBias).rgb;
        else if (k == 2) nx = tex3.SampleBias(patchSampler, i.uv.xy, mipBias).rgb;
        else nx = tex2.SampleBias(patchSampler, i.uv.xy, mipBias).rgb;
    }
    float3 mapped = bfNormalXY((useLayer ? detail.xy : nx.xy) * 2 - 1);
    float gloss = useLayer ? asfloat(surface_words[2].x) : patchColor.a;
    uint mode = instanceRecords.Load(p + ((draw_flags & 0x4000) != 0 ? 224 : 228));
    float metal = mode == 1 ? nx.b : 0;
    int3 bits = int3(round(mask));
    int layerIndex = bits.x + 2 * bits.y + 4 * bits.z;
    float occlusion = !useLayer ? 1 : layerIndex == 0 ? 0.85 : layerIndex == 1 ? 0.95 : layerIndex == 2 ? 0.75 : 0;
    float3 nmt = float3(0, 0, occlusion);
#elif defined(BF_CHARACTER_RESPONSE)
    float4 nmt = tex38.SampleBias(repeatSampler, i.uv.xy, mipBias);
    float3 mapped = bfNormalXY(nmt.xy * 2 - 1);
    float gloss = source.a;
#elif defined(BF_CHARACTER_MASK)
    // %1123..1197。Alpha 衰减细节法线，背面只翻转切线空间 Z。
    float4 nmt = 0;
    int slice = 0;
    if (i.selector == 0) {
        nmt = tex38.SampleBias(repeatSampler, i.uv.xy, mipBias);
        slice = asint(surface_words[3].w);
    }
    if (i.selector == 1) {
        nmt = tex42.SampleBias(repeatSampler, i.uv.xy, mipBias);
        slice = asint(surface_words[4].x);
    }
    float2 detail = tex37.SampleBias(repeatSampler,
        float3(i.uv.zw * 50 * detail_uv_scale * bfCharacterRate(slice), slice), mipBias).xy;
    float3 mapped = bfNormalXY(nmt.xy * 2 - 1);
    mapped.xy += lerp(detail, 0.5, nmt.a) * 2 - 1;
    if (surface_words[4].y == 1 && !front) mapped.z = -mapped.z;
    if (surface_words[4].y > 1) mapped = 0;
    float gloss = source.a;
    float metal = 0;
#else
    // %1020..1149。t42 的 RGB 分别取整后构成三位索引，八个层号分散在 cb1。
    float4 nmt = tex39.SampleBias(repeatSampler, i.uv.xy, mipBias);
    int3 code = int3(round(tex42.SampleBias(repeatSampler, i.uv.xy, mipBias).rgb));
    int index = code.x + 2 * code.y + 4 * code.z;
    int slice = index < 0 || index > 7 ? 0 : index < 3 ? int(surface_words[index].w) :
        index < 7 ? int(surface_words[3][index - 3]) : int(surface_words[4].x);
    float rate = slice == 2 ? 0.6 : (slice & ~1) == 6 ? 0.3 : 1;
    float3 detail = tex41.SampleBias(repeatSampler, float3(i.uv.zw * 50 * detail_uv_scale * rate, slice), mipBias).rgb;
    float3 mapped = bfNormalXY(nmt.xy * 2 - 1);
    mapped.xy += detail.xy * 2 - 1;
    float baseGloss = source.a * 4 * detail.y * detail.x;
    float gloss = baseGloss;
    float metal = nmt.a;
#endif
    if (layers) {
        mapped = lerp(mapped, bfNormalXY(first.xy * 2 - 1), layerA);
        float3 overlay = bfNormalXY((1 - second.xy) * 2 - 1);
        overlay.y = abs(overlay.y);
        mapped = lerp(mapped, overlay, layerB);
        gloss = lerp(gloss * (1 - layerA), 0.35, layerB) * (1 - layerC);
#ifndef BF_CHARACTER_RESPONSE
        metal *= (1 - layerA) * (1 - layerB);
#endif
    }
    gloss = saturate(lerp(gloss, saturate(gloss * 1.2), mixWeight));
    float3 n = mul(float3x3(i.rowX, i.rowY, i.rowZ), mapped);
    float floorAO = min(c2.x, instanceRecords.Load(p + bfCharacterOffset(240)) != 0 ? c2.y : 1);
    float ao = saturate(lerp(floorAO, 1, saturate(dot(n, characterLight.xyz))) * nmt.b);
    float3 view = normalize(eye - i.world);
    n = normalize(dot(n, view) > 0 ? n : reflect(n, view));
    float power = exp2(-1 - 16 * (1 - gloss) * (1 - gloss));
    float visibility = saturate(ao - 1 + pow(saturate(dot(normalize(n), view)) + ao, power));

    // %1431..1591。距离项、暗部边缘和四种发光调制。
    float attenuation = lerp(c1.y, c1.x, saturate((length(i.world - eye) - c1.z) / (c1.w - c1.z)));
    float inverse = 1 - saturate(dot(color, float3(0.2126, 0.7152, 0.0722)));
    float3 radiance = c0.yzw * inverseHdrExposure * (inverse * inverse * inverse * inverse) * i.normal.w * attenuation * bfField(p, 52);
#ifdef BF_CHARACTER_PATCH
    if (mode == 2) radiance += patchColor.rgb;
#elif !defined(BF_CHARACTER_MASK) && !defined(BF_CHARACTER_RESPONSE)
    radiance += asfloat(surface_words[1].xyz) * mask * float(i.uv.z < 0);
    if (enabled) {
        float farFade = saturate((distanceToOrigin - c3.y) / (c3.z - c3.y));
        float visible = saturate((match - farFade) / (1 - farFade));
        float time = bfField(p, 248) * phase;
        uint style = instanceRecords.Load(p + bfCharacterOffset(220));
        float wave = 0;
        if (style == 0) {
            wave = saturate(sin(time + baseGloss * 65) * 0.6 + 0.399999976);
        } else if (style == 1) {
            wave = abs((frac(time) - 0.5) * 2);
        } else if (style == 2) {
            wave = bfSmooth((0.75 - frac(time - abs(i.local.z))) * 1.33333337);
        } else if (style == 3) {
            float offset = i.local.z * 10;
            float t = frac((instanceRecords.Load(p + bfCharacterOffset(216)) != 0 ? offset : -offset) + time);
            float start = bfField(p, 56);
            float f = min(saturate((t - start) / (0.5 - start)), saturate((t - 1) * -2));
            wave = f * f * f * f * f;
        }
        radiance += visible * inverseHdrExposure * saturate(accent) * lerp(bfField(p, 104), bfField(p, 116), wave);
    }
#endif
    float keep = 1 - bfField(p, 128);
#ifdef BF_CHARACTER_PATCH
    BfFaceTargets result;
#else
    BfGBuffer result;
#endif
    result.primary = bfPackPrimary(n, gloss);
    result.color = float4(saturate(color * keep), visibility);
#ifdef BF_CHARACTER_PATCH
    float angle = detail.b * 12.56637096;
    float2 direction = useLayer ? float2(sin(angle), cos(angle)) : float2(0, 1);
    float3 axis = normalize(mul(float3x3(i.rowX, i.rowY, i.rowZ), float3(direction, 0)));
    float3 secondary = normalize(cross(cross(n, axis), n));
    uint2 oct = uint2(saturate(bfOctProject(secondary) * 0.5 + 0.5) * 65535 + 0.5);
    result.secondary = uint4(oct.yx, 0, 0);
    float encoded = useLayer ? saturate(0.5 * asfloat(surface_words[1].w) + 0.5) : 0.5;
    result.attributes = float4(encoded, saturate(metal), 0.5, 245.0 / 255);
#elif defined(BF_CHARACTER_RESPONSE)
    // %1101..1123、1187..1189。只在非零类别写反向绿色通道。
    uint category = i.clip.z > responseDepth ? 2u : responseFlag & 1u;
    float2 channels = overrideResponse ? asfloat(surface_words[1].yx) : response.rg;
    result.attributes = float4(saturate(channels.x) * (31.0 / 255.0),
        category == 0 ? 0 : saturate(1 - channels.y), 0.5, float(240u | category) / 255);
#else
    result.attributes = float4(0, saturate(metal), 0.5, 240.0 / 255);
#endif
    result.radiance = float4(radiance * keep * characterLight.w, 1);
    result.auxiliary = uint4(bfPackOct24(n) | uint2(0, uint(ao * 255 + 0.5) << 8),
#ifdef BF_CHARACTER_PATCH
        uint(saturate(occlusion) * 255 + 0.5), 0);
#elif defined(BF_CHARACTER_RESPONSE)
        uint(saturate(nmt.a) * 255 + 0.5), 0);
#elif defined(BF_CHARACTER_MASK)
        255, 0);
#else
        uint(saturate(detail.b) * 255 + 0.5), 0);
#endif
    return result;
}
