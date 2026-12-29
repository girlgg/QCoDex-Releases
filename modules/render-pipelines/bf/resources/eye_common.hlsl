struct BfEyeVertex {
    float4 weights : TEXCOORD0;
    float3 normal : TEXCOORD1;
    float3 world : TEXCOORD2;
    float4 uv : TEXCOORD3;
    nointerpolation uint address : TEXCOORD4;
    float3 rowX : TEXCOORD6;
    float3 rowY : TEXCOORD7;
    float3 rowZ : TEXCOORD8;
    nointerpolation uint4 joints : TEXCOORD9;
    float4 clip : SV_Position;
};

#ifdef BF_PRE_SKIN
BfEyeVertex preSkinEyeInput(BfFaceVertex v) {
    BfEyeVertex o = (BfEyeVertex)0;
    o.address = v.address;
    o.world = v.world;
    o.clip = v.clip;
    o.normal = v.normal;
    o.rowX = v.rowX;
    o.rowY = v.rowY;
    o.rowZ = v.rowZ;
    o.uv = v.uv;
    return o;
}
#endif

float4 bfEyeClip(BfSkin skin, uint base, float3 local) {
    precise float3 v = bfSkinPoint(skin, base, local) - eye;
    return float4(bfProjectRow(clipX, v), bfProjectRow(clipY, v), bfProjectRow(clipZ, v), bfProjectRow(clipW, v));
}

float4 eyeDepth(BfVertex input) : SV_Position {
    uint index = useInstanceAttribute != 0 ? input.attribute : input.instance;
    uint p = bfInstanceAddress(index);
    return bfEyeClip(bfSkinInputs(p, input.vertex, 7, 9), bfTransformBase(p, false, 0), bfSkinPosition(p, input.vertex));
}

BfMotionOutput eyeMotion(BfVertex input) {
    uint index = useInstanceAttribute != 0 ? input.attribute : input.instance;
    uint p = bfInstanceAddress(index);
    uint base = bfTransformBase(p, false, 0);
    uint prior = bfTransformBase(p, true, frameTag);
    BfSkin skin = bfSkinInputs(p, input.vertex, 7, 9);
    float3 local = bfSkinPosition(p, input.vertex);
    float3 a = bfSkinRelative(skin, base, local, eye);
    float3 b = bfSkinRelative(skin, prior, local, previousEye);
    BfMotionOutput o;
    o.current = float3(bfProjectRow(clipX, a), bfProjectRow(clipY, a), bfProjectRow(clipW, a));
    o.previous = float3(bfProjectRow(previousX, b), bfProjectRow(previousY, b), bfProjectRow(previousW, b));
    o.clip = bfEyeClip(skin, base, local);
    return o;
}

BfEyeVertex bfEyeVertex(BfVertex input, uint stride, uint transformOffset) {
    uint index = useInstanceAttribute != 0 ? input.attribute : input.instance;
    BfEyeVertex o;
    o.address = stride * (firstInstance + index);
    uint p = o.address + transformOffset;
    uint base = bfTransformBase(p, false, 0);
    BfSkin skin = bfSkinInputs(p, input.vertex, 7, 9);
    float3 local = bfSkinPosition(p, input.vertex);
    o.weights = skin.weights;
    o.joints = skin.joints;
    o.world = bfSkinRelative(skin, base, local, 0);
    o.clip = bfEyeClip(skin, base, local);
    uint offset = input.vertex * 8;
    o.normal = bfHalf4(bfStreamOffset(p, 2) + offset).xyz;
    float3 t = bfSkinDirection(skin, base, -bfHalf4(bfStreamOffset(p, 3) + offset).xyz);
    float3 b = bfSkinDirection(skin, base, bfHalf4(bfStreamOffset(p, 4) + offset).xyz);
    float3 n = bfSkinDirection(skin, base, o.normal);
    o.rowX = float3(t.x, b.x, n.x);
    o.rowY = float3(t.y, b.y, n.y);
    o.rowZ = float3(t.z, b.z, n.z);
    o.uv = float4(asfloat(streams.Load2(bfStreamOffset(p, 5) + offset)),
        asfloat(streams.Load2(bfStreamOffset(p, 6) + offset)));
    return o;
}

float3 bfEyeNormal(float3x3 basis, float2 pair) {
    float2 xy = pair * 2 - 1;
    return normalize(mul(basis, float3(xy, sqrt(saturate(1 - dot(xy, xy))))));
}

float2 bfPupilUV(float2 pupil, float size) {
    float radius = 0.13 * (1 + min(0, size) + 2 * max(0, size));
    float falloff = 1 - saturate((length(pupil) - radius) / (0.39 - radius));
    float2 irisUV = 0.5 + pupil * (1 + falloff * falloff * (abs(2 * min(0, size)) - max(0, size)));
    return irisUV;
}

float3 bfCorneaNormal(float3x3 basis, float3 front, float3 mask, float4 iris, bool detailed,
                      float level, out float gloss) {
    float2 overlay = lerp(2 * mask.rg * iris.rg, 1 - 2 * (1 - mask.rg) * (1 - iris.rg), step(0.5, mask.rg));
    float3 normal = detailed ? bfEyeNormal(basis, lerp(overlay, mask.rg, mask.b)) : front;
    float3 dx = ddx_fine(normal);
    float3 dy = ddy_fine(normal);
    float variance = min(0.18, (dot(dx, dx) + dot(dy, dy)) * 0.15915494);
    float roughness = 1 - saturate(level);
    gloss = 1 - sqrt(sqrt(saturate(variance + roughness * roughness * roughness * roughness)));
    return normal;
}

float3 bfSclera(float4 sclera, float2 factors, float exponent, float3 tint, float3 irisColor, float3 mask) {
    float q = pow(sclera.a, exponent * factors.x);
    float3 color = lerp(irisColor, factors.y * tint * sclera.rgb *
        (1 - q * float3(0.5658463, 0.9737588, 0.9831926)), mask.b);
    return color;
}
