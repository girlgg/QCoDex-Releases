// 27309814，895d4522 的两个骨骼地址由提供方合并到同一调色板。
struct BfVehicleVertex {
#ifdef BF_LIGHTMAP
    float2 lightmapUV : TEXCOORD12;
    nointerpolation float4 lightmap : TEXCOORD13;
#endif
    float4 channels : TEXCOORD0;
    float3 local : TEXCOORD1;
    float3 world : TEXCOORD2;
    float4 uv : TEXCOORD3;
    float4 markings : TEXCOORD4;
    float3 rowX : TEXCOORD5;
    float3 rowY : TEXCOORD6;
    float3 rowZ : TEXCOORD7;
    float normalY : TEXCOORD8;
    nointerpolation uint address : TEXCOORD9;
    nointerpolation uint selector : TEXCOORD10;
    float4 clip : SV_Position;
};

float4 bfVehicleClip(BfSkin skin, uint base, float3 local) {
    precise float3 v = bfSkinPoint(skin, base, local) - eye;
    return float4(bfProjectRow(clipX, v), bfProjectRow(clipY, v), bfProjectRow(clipZ, v), bfProjectRow(clipW, v));
}

float4 vehicleDepth(BfVertex input) : SV_Position {
    uint index = useInstanceAttribute != 0 ? input.attribute : input.instance;
    uint address = bfInstanceAddress(index);
    return bfVehicleClip(bfSkinInputs(address, input.vertex, 10, 12), bfTransformBase(address, false, 0),
        bfSkinPosition(address, input.vertex));
}

BfVehicleVertex bfVehicleVertex(BfVertex input, bool matrixPart, bool rigidPart = false, bool eight = false, bool staticObject = false) {
    BfVehicleVertex v;
    uint index = useInstanceAttribute != 0 ? input.attribute : input.instance;
    v.address = 668 * (firstInstance + index);
    uint at = v.address + 408;
#ifdef BF_LIGHTMAP
    // 09303554 %189..219，+336 的选择字由放置表展开，+464 取浮点 UV 和直接映射的子索引。
    bfLightmapVertex(index, at, input.vertex, v.lightmapUV, v.lightmap);
#endif
    uint base = bfTransformBase(at, false, 0);
    uint narrow = input.vertex * 4;
    float3 n = bfHalf4(bfStreamOffset(at, 2) + narrow * 2).xyz;
    float4 tan = bfHalf4(bfStreamOffset(at, 3) + narrow * 2);
    v.normalY = n.y;
    float3 t = -tan.xyz;
    float3 b = tan.w * cross(n, t);
    if (matrixPart || rigidPart || staticObject) {
        // da59349c %101..187，t10 低 16 位选择 MeshSet 部件。
        BfRigidPosition p = bfRigidPosition(input, staticObject ? 0 : 10, 668, matrixPart);
        v.local = p.local;
        v.world = p.world;
        v.clip = p.clip;
        t = normalize(mul((float3x3)p.rows, t));
        b = normalize(mul((float3x3)p.rows, b));
        n = normalize(mul((float3x3)p.rows, n));
    } else if (eight) {
        // 76c12caa %105..185、%261..501。两组按各自的第 i 项交替累加。
        BfSkin a = bfSkinInputs(at, input.vertex, 10, 12);
        BfSkin d = bfSkinInputs(at, input.vertex, 11, 13);
        v.local = bfSkinPosition(at, input.vertex);
        v.world = bfEightRelative(a, d, base, v.local, 0);
        precise float3 p = bfEightPoint(a, d, base, v.local) - eye;
        v.clip = float4(bfProjectRow(clipX, p), bfProjectRow(clipY, p), bfProjectRow(clipZ, p), bfProjectRow(clipW, p));
        t = bfEightNormal(a, d, base, t);
        b = bfEightNormal(a, d, base, b);
        n = bfEightNormal(a, d, base, n);
    } else {
        BfSkin skin = bfSkinInputs(at, input.vertex, 10, 12);
        v.local = bfSkinPosition(at, input.vertex);
        v.world = bfSkinRelative(skin, base, v.local, 0);
        v.clip = bfVehicleClip(skin, base, v.local);
        t = bfSkinDirection(skin, base, t);
        b = bfSkinDirection(skin, base, b);
        n = bfSkinDirection(skin, base, n);
    }
    v.rowX = float3(t.x, b.x, n.x);
    v.rowY = float3(t.y, b.y, n.y);
    v.rowZ = float3(t.z, b.z, n.z);
    v.uv = float4(bfHalf2(streams.Load(bfStreamOffset(at, 4) + narrow)), bfHalf2(streams.Load(bfStreamOffset(at, 5) + narrow)));
    v.markings = float4(bfHalf2(streams.Load(bfStreamOffset(at, 6) + narrow)), bfHalf2(streams.Load(bfStreamOffset(at, 7) + narrow)));
    v.channels = float4((streams.Load(bfStreamOffset(at, 9) + narrow) >> uint4(0,8,16,24)) & 255) / 255;
    v.selector = streams.Load(bfStreamOffset(at, 15) + narrow) & 255;
    return v;
}

BfVehicleVertex skinEightVehicle(BfVertex input) {
    return bfVehicleVertex(input, false, false, true);
}

BfVehicleVertex skinVehicle(BfVertex input) {
    return bfVehicleVertex(input, false);
}

// e4d02580 以 t10 的低半字访问可见性位集，使用对象矩阵。
BfVehicleVertex rigidVehicle(BfVertex input) {
    return bfVehicleVertex(input, false, true);
}

// c658d8a9 %89..116 直接按 +404 读取对象变换，不读取部件流。
BfVehicleVertex staticVehicle(BfVertex input) {
    return bfVehicleVertex(input, false, false, false, true);
}

BfVehicleVertex matrixVehicle(BfVertex input) {
    return bfVehicleVertex(input, true);
}

[[vk::binding(0,1)]] cbuffer BfVehicleBody {
    uint4 surface_words[24];
    uint4 collection_words[33];
    uint4 instance_words[42];
    uint4 mask_words[4];
    float2 detail_uv_scale;
    uint draw_flags;
    uint static_surface;
};
[[vk::binding(2,1)]] SamplerState bodySampler;
[[vk::binding(1,1)]] Texture2D<float4> tex1;
[[vk::binding(3,1)]] Texture2D<float4> tex2;
[[vk::binding(5,1)]] Texture2D<float4> tex3;
[[vk::binding(7,1)]] Texture2D<float4> tex4;
[[vk::binding(13,1)]] Texture2DArray<float4> tex34;
[[vk::binding(15,1)]] Texture2D<float4> tex35;
[[vk::binding(17,1)]] Texture2D<float4> tex36;
[[vk::binding(19,1)]] Texture2D<float4> tex37;
[[vk::binding(21,1)]] Texture2D<float4> tex38;
[[vk::binding(23,1)]] Texture2D<float4> tex39;
[[vk::binding(25,1)]] Texture2D<float4> tex40;
[[vk::binding(27,1)]] Texture2D<float4> tex41;
[[vk::binding(29,1)]] Texture2D<float4> tex42;
[[vk::binding(31,1)]] Texture2D<float4> tex43;
[[vk::binding(33,1)]] Texture2D<float4> tex44;
[[vk::binding(35,1)]] Texture2D<float4> tex45;
[[vk::binding(37,1)]] Texture2D<float4> tex46;
[[vk::binding(39,1)]] Texture2D<float4> tex47;

float vehicleScalar(uint address, uint offset) {
    return asfloat(instanceRecords.Load(address + offset));
}

float3 vehicleColor(uint address, uint offset) {
    return asfloat(instanceRecords.Load3(address + offset));
}
