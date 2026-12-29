#define BF_VEHICLE_SHADOW 1
// a6f32483 的 t2/t3 为四权重输入，t4 是独立投影区段唯一的 UV。
[[vk::binding(0,1)]] cbuffer BfVehicleShadowParameters {
    uint4 mask_words[4];
    uint4 damage_words[3];
    uint draw_flags;
};
[[vk::binding(1,1)]] Texture2DArray<float4> tex34;
[[vk::binding(2,1)]] SamplerState bodySampler;
[[vk::binding(3,1)]] Texture2D<float4> tex35;
[[vk::binding(5,1)]] Texture2D<float4> tex45;
[[vk::binding(7,1)]] Texture2D<float4> tex47;

struct BfVehicleShadowVertex {
    float3 local : TEXCOORD0;
    float2 uv : TEXCOORD1;
    float4 clip : SV_Position;
};

BfVehicleShadowVertex vehicleShadow(BfVertex input) {
    uint index = useInstanceAttribute != 0 ? input.attribute : input.instance;
    uint address = bfInstanceAddress(index);
    BfVehicleShadowVertex v;
    v.local = bfSkinPosition(address, input.vertex);
    v.uv = bfHalf2(streams.Load(bfStreamOffset(address,4) + input.vertex * 4));
    v.clip = skinDepth(input);
    return v;
}
