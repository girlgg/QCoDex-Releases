// aff12e0a %74..94、9595b671 %17..37 按 x 主序查表。
void bfWeaponClip(float4 position, float value, uint enabled, float threshold) {
    if (enabled != 0) {
        static const float thresholds[16] = {1, 9, 3, 11, 13, 5, 15, 7, 4, 12, 2, 10, 16, 8, 14, 6};
        uint2 cell = uint2(max(position.xy, 0)) & 3;
        value -= thresholds[cell.x * 4 + cell.y] / 17.0;
    }
    clip(value - threshold);
}

#ifdef BF_WEAPON_DITHER
[[vk::binding(0, 1)]] cbuffer BfWeaponDither {
    uint4 mask_words[1];
    uint draw_flags;
};

void weaponDither(float4 position : SV_Position) {
    bfWeaponClip(position, position.z < 0 ? 0 : 1, mask_words[0].z, asfloat(mask_words[0].x));
}
#else
// 27309814，4771ad10、9d39a14a 在 +20、+24 取两组 Half2。
[[vk::binding(0, 1)]] cbuffer BfWeaponMask {
    uint4 mask_words[2];
    uint scope_word;
    uint mask_layout;
    uint unbiased;
    uint draw_flags;
};
[[vk::binding(1, 1)]] Texture2D<float4> coverageMap;
[[vk::binding(2, 1)]] SamplerState coverageSampler;

struct BfWeaponMaskVertex {
    float4 clip : SV_Position;
    float4 uv : TEXCOORD0;
};

BfWeaponMaskVertex bfWeaponMaskVertex(BfVertex input, bool skinned) {
    uint index = useInstanceAttribute != 0 ? input.attribute : input.instance;
    uint address = bfInstanceAddress(index);
    uint delta = input.vertex * 4;
    BfWeaponMaskVertex v;
    v.clip = skinned ? skinDepth(input) : staticDepth(input);
    v.uv.xy = bfHalf2(streams.Load(bfStreamOffset(address, 4) + delta));
    v.uv.zw = v.uv.xy;
    if (mask_layout == 0 || mask_layout == 3) {
        v.uv.zw = bfHalf2(streams.Load(bfStreamOffset(address, 5) + delta));
    }
    return v;
}

BfWeaponMaskVertex weaponMaskDepth(BfVertex input) {
    return bfWeaponMaskVertex(input, true);
}

BfWeaponMaskVertex staticWeaponMaskDepth(BfVertex input) {
    return bfWeaponMaskVertex(input, false);
}

// aff12e0a %23..94。未使用瞄具时 t1 的红通道为零，与手臂遮罩使用相同的开孔比较。
void weaponCoverage(BfWeaponMaskVertex input) {
    float value = 1;
    // f7bff2c9 只有一个 uint4。6834bd6b 在缩放前后使用相同坐标。
    bool compact = mask_layout == 2;
    uint4 controls = compact ? mask_words[0] : uint4(mask_words[0].zw, mask_words[1].xy);
    if (controls.y != 0) {
        float2 uv = compact || mask_words[1].z == 0 ? input.uv.xy : input.uv.zw * asfloat(mask_words[0].x);
        float4 texel = unbiased != 0 ? coverageMap.Sample(coverageSampler, uv)
            : coverageMap.SampleBias(coverageSampler, uv, mipBias);
        if (controls.w == 0) {
            value -= saturate((texel.g - 0.003 + texel.r + texel.b) * -333.333344);
        } else if (controls.w == 1) {
            value -= saturate((texel.a - 0.015) * -66.6666718);
        }
    }
    if (scope_word != 0 && input.clip.z < 0) {
        value = 0;
    }
    bfWeaponClip(input.clip, value, controls.z, asfloat(controls.x));
}
#endif
