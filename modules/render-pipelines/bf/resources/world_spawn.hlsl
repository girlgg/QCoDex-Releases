// 27309814。仅直接根实例，b0 第二行依次为起始槽、t4 行、父行、生成数。
[[vk::binding(0, 0)]] cbuffer SpawnFrame {
    uint4 frame;
    uint4 batch;
    uint4 generation;
};
[[vk::binding(1, 0)]] ByteAddressBuffer properties;
[[vk::binding(2, 0)]] RWByteAddressBuffer particles;

uint slotAddress(uint lane, uint row) {
    uint slot = batch.x + lane;
    uint capacity = properties.Load(row + 376);
    if (slot >= capacity) {
        slot -= capacity;
    }
    return properties.Load(row + 400) + slot * properties.Load(row + 404);
}

// 83b81de6 与 cc319329 的前三个分量为零，半精度初值成对打包。
[numthreads(64, 1, 1)]
void spawnPoint(uint lane : SV_DispatchThreadID) {
    if (lane >= batch.w || batch.z != 0x7fffffffu) {
        return;
    }
    uint row = batch.y * 1632;
    uint at = slotAddress(lane, row);
#ifdef BF_SPAWN_POINT64
    uint fourth = 925353388u;
    uint packed = f32tof16(0.1f) * 65537u;
#else
    uint fourth = asuint(asfloat(properties.Load(row + 684)) * asfloat(properties.Load(row + 204)));
    uint packed = 0;
#endif
    particles.Store4(at, uint4(0, 0, 0, fourth));
    particles.Store4(at + 16, 0);
    particles.Store2(at + 32, 0);
    particles.Store2(at + 40, uint2(packed, packed));
    particles.Store3(at + 48, 0);
#ifdef BF_SPAWN_POINT64
    particles.Store(at + 60, 0);
#endif
}

// 51e37735 和 1631c125 用世界矩阵三行的 w 初始化平移。
[numthreads(64, 1, 1)]
void spawnBasis(uint lane : SV_DispatchThreadID) {
    if (lane >= batch.w || batch.z != 0x7fffffffu) {
        return;
    }
    uint row = batch.y * 1632;
    uint at = slotAddress(lane, row);
    const uint axis = 925353388u;
    particles.Store4(at, uint4(axis, 0, 0, asuint(1.f)));
    particles.Store4(at + 16, uint4(0, axis, 0, asuint(1.f)));
    particles.Store4(at + 32, uint4(0, 0, axis, asuint(1.f)));
    uint3 origin = uint3(properties.Load(row + 12), properties.Load(row + 28), properties.Load(row + 44));
#ifdef BF_SPAWN_BASIS100
    particles.Store4(at + 48, uint4(origin, axis));
    particles.Store3(at + 64, 0);
    particles.Store2(at + 76, 0);
    particles.Store4(at + 84, asuint(-1.f));
#else
    particles.Store4(at + 48, uint4(origin, properties.Load(row + 204)));
    particles.Store3(at + 64, 0);
    particles.Store(at + 76, asuint(-1.f));
#endif
}
