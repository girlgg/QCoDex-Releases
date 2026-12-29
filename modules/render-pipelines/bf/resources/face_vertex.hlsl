// 7688118e、89b43947、c240be3e。两组四权重取 t7..10，表面与深度使用同一套流。
struct BfFaceVertex {
    float3 normal : TEXCOORD0;
    float3 world : TEXCOORD1;
    float3 local : TEXCOORD2;
    float4 uv : TEXCOORD3;
    nointerpolation uint address : TEXCOORD4;
    float3 origin : TEXCOORD5;
    float3 rowX : TEXCOORD6;
    float3 rowY : TEXCOORD7;
    float3 rowZ : TEXCOORD8;
    float4 clip : SV_Position;
};

#ifdef BF_PRE_SKIN
// 9d174d50、f33fd63f、37743d80 分别读取同一份当前位置，运动程序另读历史位置。
[[vk::binding(67,0)]] ByteAddressBuffer skinned;
uint preSkinOffset(uint p, uint vertex) {
    return bfStreamOffset(p, 15) + vertex * 48;
}
float3 preSkinDirection(uint at) {
    uint2 v = skinned.Load2(at);
    return float3(bfHalf2(v.x), f16tof32(v.y & 65535));
}
float4 preSkinClip(float3 v) {
    return float4(bfProjectRow(clipX,v), bfProjectRow(clipY,v), bfProjectRow(clipZ,v), bfProjectRow(clipW,v));
}
float4 preSkinDepth(BfVertex input) : SV_Position {
    uint p = bfInstanceAddress(useInstanceAttribute != 0 ? input.attribute : input.instance);
    float3 local = asfloat(skinned.Load3(preSkinOffset(p,input.vertex)));
    return preSkinClip(bfTransform(bfObject(bfTransformBase(p,false,0)),local) - eye);
}
BfMotionOutput preSkinMotion(BfVertex input) {
    uint p = bfInstanceAddress(useInstanceAttribute != 0 ? input.attribute : input.instance);
    uint at = preSkinOffset(p,input.vertex);
    float3 a = bfTransform(bfObject(bfTransformBase(p,false,0)),asfloat(skinned.Load3(at))) - eye;
    float3 b = bfTransform(bfObject(bfTransformBase(p,true,frameTag)),asfloat(skinned.Load3(at+12))) - previousEye;
    BfMotionOutput o;
    o.clip = preSkinClip(a);
    o.current = o.clip.xyw;
    o.previous = float3(bfProjectRow(previousX,b),bfProjectRow(previousY,b),bfProjectRow(previousW,b));
    return o;
}
BfFaceVertex preSkinVertex(BfVertex input, uint stride, uint transformOffset, bool secondUV) {
    BfFaceVertex o = (BfFaceVertex)0;
    uint index = useInstanceAttribute != 0 ? input.attribute : input.instance;
    o.address = stride * (firstInstance + index);
    uint p = o.address + transformOffset;
    uint at = preSkinOffset(p,input.vertex);
    float3x4 m = bfObject(bfTransformBase(p,false,0));
    o.local = asfloat(skinned.Load3(at));
    o.world = bfTransform(m,o.local);
    o.origin = float3(m[0].w,m[1].w,m[2].w);
    o.clip = preSkinClip(o.world-eye);
    o.normal = preSkinDirection(at+24);
    float3 t = normalize(mul((float3x3)m,-preSkinDirection(at+32)));
    float3 b = normalize(mul((float3x3)m,preSkinDirection(at+40)));
    float3 n = normalize(mul((float3x3)m,o.normal));
    o.rowX = float3(t.x,b.x,n.x);
    o.rowY = float3(t.y,b.y,n.y);
    o.rowZ = float3(t.z,b.z,n.z);
    o.uv = float4(asfloat(streams.Load2(bfStreamOffset(p,5)+input.vertex*8)),
        secondUV ? asfloat(streams.Load2(bfStreamOffset(p,6)+input.vertex*8)) : 0);
    return o;
}

// 99375b5c 与 efd8a72c 使用不同的实例步长和 UV 数量。
BfFaceVertex rigidFaceVertex(BfVertex input) {
    return preSkinVertex(input,388,284,true);
}
// 6238 的 3892d5b2 比 99375b5c 的七个实例读取偏移均小 208 字节。
BfFaceVertex rigidStandardFaceVertex(BfVertex input) {
    return preSkinVertex(input,156,76,true);
}
BfFaceVertex rigidFacePartVertex(BfVertex input) {
    return preSkinVertex(input,80,8,false);
}
#endif

struct BfFacePose {
    BfSkin a, b;
    uint base;
    float3 local;
    float4 clip;
};

BfFacePose bfFacePose(uint address, uint vertex) {
    BfFacePose p;
    p.base = bfTransformBase(address, false, 0);
    p.a = bfSkinInputs(address, vertex, 7, 9);
    p.b = bfSkinInputs(address, vertex, 8, 10);
    p.local = bfSkinPosition(address, vertex);
    precise float3 v = bfEightPoint(p.a, p.b, p.base, p.local) - eye;
    p.clip = float4(bfProjectRow(clipX, v), bfProjectRow(clipY, v), bfProjectRow(clipZ, v), bfProjectRow(clipW, v));
    return p;
}

float4 faceDepth(BfVertex input) : SV_Position {
    uint index = useInstanceAttribute != 0 ? input.attribute : input.instance;
    return bfFacePose(bfInstanceAddress(index), input.vertex).clip;
}

BfMotionOutput faceMotion(BfVertex input) {
    uint index = useInstanceAttribute != 0 ? input.attribute : input.instance;
    uint address = bfInstanceAddress(index);
    BfFacePose p = bfFacePose(address, input.vertex);
    uint prior = bfTransformBase(address, true, frameTag);
    float3 x = bfEightRelative(p.a, p.b, p.base, p.local, eye);
    float3 y = bfEightRelative(p.a, p.b, prior, p.local, previousEye);
    BfMotionOutput o;
    o.current = float3(bfProjectRow(clipX, x), bfProjectRow(clipY, x), bfProjectRow(clipW, x));
    o.previous = float3(bfProjectRow(previousX, y), bfProjectRow(previousY, y), bfProjectRow(previousW, y));
    o.clip = p.clip;
    return o;
}

BfFaceVertex bfFaceVertex(BfVertex input, uint stride, uint transformOffset, bool secondUV) {
    uint index = useInstanceAttribute != 0 ? input.attribute : input.instance;
    BfFaceVertex o;
    o.address = stride * (firstInstance + index);
    uint address = o.address + transformOffset;
    BfFacePose p = bfFacePose(address, input.vertex);
    o.local = p.local;
    o.clip = p.clip;
    o.world = bfEightRelative(p.a, p.b, p.base, p.local, 0);
    o.origin = float3(transforms[p.base + 2].w, transforms[p.base + 3].w, transforms[p.base + 4].w);
    uint offset = input.vertex * 8;
    o.normal = bfHalf4(bfStreamOffset(address, 2) + offset).xyz;
    float3 t = bfEightNormal(p.a, p.b, p.base, -bfHalf4(bfStreamOffset(address, 3) + offset).xyz);
    float3 b = bfEightNormal(p.a, p.b, p.base, bfHalf4(bfStreamOffset(address, 4) + offset).xyz);
    float3 n = bfEightNormal(p.a, p.b, p.base, o.normal);
    o.rowX = float3(t.x, b.x, n.x);
    o.rowY = float3(t.y, b.y, n.y);
    o.rowZ = float3(t.z, b.z, n.z);
    o.uv = float4(asfloat(streams.Load2(bfStreamOffset(address, 5) + offset)),
        secondUV ? asfloat(streams.Load2(bfStreamOffset(address, 6) + offset)) : 0);
    return o;
}

BfFaceVertex faceVertex(BfVertex input) {
    return bfFaceVertex(input, 388, 284, true);
}

BfFaceVertex facePartVertex(BfVertex input) {
    return bfFaceVertex(input, 80, 8, false);
}

BfFaceTargets bfFaceSurface(float3 normal, float gloss, float3 color, float ao, float3 view,
                            float3 response, float3 secondary, uint specZ, uint specW, uint occlusion) {
    float exponent = exp2(-1 - 16 * (1 - gloss) * (1 - gloss));
    float facing = saturate(dot(normalize(normal), view));
    BfFaceTargets result;
    result.primary = bfPackPrimary(normal, gloss);
    result.color = float4(saturate(color), saturate(ao - 1 + exp2(log2(facing + ao) * exponent)));
    result.attributes = float4(response, 246.0 / 255.0);
    result.radiance = float4(0, 0, 0, 1);
    result.auxiliary = uint4(bfPackOct24(normal) | uint2(0, uint(ao * 255 + 0.5) << 8), occlusion, 0);
    uint2 oct = uint2(saturate(bfOctProject(secondary) * 0.5 + 0.5) * 65535 + 0.5);
    result.secondary = uint4(oct.yx, specZ, specW);
    return result;
}
