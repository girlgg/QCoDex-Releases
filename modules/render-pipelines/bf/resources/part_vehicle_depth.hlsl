// e217352d 的部件、颜色和两组 UV 分别在 t2、t3、t4、t5。
struct BfPartVehicleDepth {
    float3 local : TEXCOORD0;
    float4 uv : TEXCOORD1;
    float alpha : TEXCOORD2;
    float4 clip : SV_Position;
};

BfPartVehicleDepth partVehicleDepth(BfVertex input) {
    BfRigidPosition p = bfRigidPosition(input, 2);
    BfPartVehicleDepth v;
    v.local = p.local;
    uint narrow = input.vertex * 4;
    v.uv = float4(bfHalf2(streams.Load(bfStreamOffset(p.address, 4) + narrow)),
        bfHalf2(streams.Load(bfStreamOffset(p.address, 5) + narrow)));
    v.alpha = float(streams.Load(bfStreamOffset(p.address, 3) + narrow) >> 24) / 255;
    v.clip = p.clip;
    return v;
}

// 01e35184、327b9035 和 fa7768b9 以 t2、t3 蒙皮，t4 最高字节提供损伤门控，t5、t6 是两组 Half2。
// 后两者还输出 t7，配套 3b1d09a5 不读该插值量。
BfPartVehicleDepth skinVehicleDepth(BfVertex input) {
    uint index = useInstanceAttribute != 0 ? input.attribute : input.instance;
    uint address = bfInstanceAddress(index);
    uint narrow = input.vertex * 4;
    BfPartVehicleDepth v;
    v.local = bfSkinPosition(address, input.vertex);
    v.uv = float4(bfHalf2(streams.Load(bfStreamOffset(address, 5) + narrow)),
        bfHalf2(streams.Load(bfStreamOffset(address, 6) + narrow)));
    v.alpha = float(streams.Load(bfStreamOffset(address, 4) + narrow) >> 24) / 255;
    v.clip = skinDepth(input);
    return v;
}

// b7418743 的 t2 仍是部件，t3 是唯一 UV。c9f98e24 所有采样都取它，损伤量没有顶点门控。
BfPartVehicleDepth partVehicleSingleShadow(BfVertex input) {
    BfRigidPosition p = bfRigidPosition(input, 2);
    BfPartVehicleDepth v;
    v.local = p.local;
    v.uv = bfHalf2(streams.Load(bfStreamOffset(p.address, 3) + input.vertex * 4)).xyxy;
    v.alpha = 0;
    v.clip = p.clip;
    return v;
}

// 5617d872 与 dabe23bb。t35 只在前两组 UV 间选择，阴影不加视图偏移。
void partVehicleCoverage(BfPartVehicleDepth v) {
    bfVehicleMask(v.local, v.uv, v.uv.xy, float(v.alpha <= 0.5), v.clip.xy,
        asfloat(damage_words[1].wyzx), asfloat(uint4(damage_words[2].x, damage_words[0].z, damage_words[0].xw)),
        damage_words[0].y, (draw_flags & 0x800) ? 0 : mipBias);
}
