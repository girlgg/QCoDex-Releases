// 两个通道独立提供 cb1；深度和阴影共用经核对相同的覆盖常量。
struct BfClothParameters {
    uint4 surface_words[2];
    uint4 coverage_words[1];
    // 仅保留可编辑输入，覆盖常量不随表面参数修改。
    float scalar_scale;
    float ripple_strength;
    float phase_scale;
    uint draw_flags;
};
[[vk::binding(0, 1)]] ConstantBuffer<BfClothParameters> params;
