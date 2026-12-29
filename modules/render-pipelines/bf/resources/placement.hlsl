// t0 每项为首字和四组 uint4。显式使用字节地址保留 68 字节步长。
cbuffer BfDraw : register(b0) {
#ifdef BF_DRAW_VIEW
    // 8e2c1884、40052b43 在 cb0[0..3] 读取投影，绘制参数在 cb0[4]。
    float4 clipX;
    float4 clipY;
    float4 clipZ;
    float4 clipW;
#ifdef BF_DRAW_HISTORY
    // 4884331f 还读取 cb0[4..7]，绘制参数顺移至 cb0[8]。
    float4 previousX;
    float4 previousY;
    float4 previousZ;
    float4 previousW;
#endif
#endif
    uint firstInstance;
    uint useInstanceAttribute;
    uint floatPosition;
    uint firstWeightsOnly;
};
[[vk::binding(16, 0)]] ByteAddressBuffer instanceRecords : register(t0);
StructuredBuffer<float4> transforms : register(t66);

uint bfInstanceAddress(uint index) {
    return 68 * (firstInstance + index);
}

// 2c840739 %14..25、7b1207fd %14..36。仅在本帧更新时交换历史和当前的偏移。
uint bfTransformBase(uint address, bool history, uint frameTag) {
    uint start = instanceRecords.Load(address);
    uint2 header = asuint(transforms[start].xy);
    uint bank = header.x & 1;
    if (history && header.y == frameTag) {
        bank ^= 1;
    }
    return start + (bank ? ((header.x >> 1) & 65535) : 0);
}
