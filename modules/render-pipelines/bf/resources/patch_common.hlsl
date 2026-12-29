// 142202a0 %63..66、682a772c %55..56。前三个区间分别路由，switch 默认分支取第四项。
uint bfPatchIndex(float blue) {
    return min(3u, uint(floor(blue * 4)));
}

// 142202a0 %24..60。材质选择图按三个独立通道就近取整，索引和倍率共用选择值。
float3 bfPatchLayer(float2 uv, float3 mask, uint3 layers, float scale) {
    int3 bits = int3(round(mask));
    int layer = bits.x + 2 * bits.y + 4 * bits.z;
    float rate = layer == 0 ? 1.5 : layer == 1 ? 2 : layer == 2 ? 2.5 : 1;
    int slice = layer == 0 ? asint(layers.x) : layer == 1 ? asint(layers.y) : layer == 2 ? asint(layers.z) : 3;
    return float3(uv * 5 * scale * rate, slice);
}
