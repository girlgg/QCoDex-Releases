// Shared carriers for the actually registered packed native models.
struct iw24_PackedLitAttributes {
    float3 albedo; float reflectance; float smoothness; float3 normal;
    float opacity; float3 absorption; float thickness; float transmission_enabled;
    float premultiplied_coverage; float output_opacity; float3 emission;
    float native_occlusion; float native_angular_gain;
    /// @brief 由已核 wrapper 自身层混合发布的附加漫反射标量；不是最终 RGB 或镜面倍率。
    float native_additional_diffuse_gain;
    float3 native_scatter_colour; float native_scatter_thickness;
    float native_secondary_smoothness; float native_dual_roughness;
    /// @brief 由已核 wrapper 固定发布的背向响应能力；不是可编辑或序列化的程序选择参数。
    float native_back_response;
    /// @brief 由实际 wrapper 固定选择目的 RGB-loss 两次 coverage 乘法的原生次序；不是可编辑参数。
    float native_sequential_destination_coverage;
    /// @brief 由原 PS0855 wrapper 固定请求标量背景系数；其他原 profile 保持 RGB 系数。
    float native_scalar_destination;
    /// @brief 自身 MRT1 固定 RGB1 的 wrapper 发布完整目的损失；旧零初始化保持原响应，不替代原 RGB 权重。
    float native_full_destination_loss;
};
float iw24_077_metal(iw24_PackedLitAttributes a){return iw24_primary_metal(a.reflectance);}
float3 iw24_077_f0(iw24_PackedLitAttributes a){return iw24_primary_f0(a.albedo,a.reflectance);}
float3 iw24_077_diffuse(iw24_PackedLitAttributes a){return iw24_primary_diffuse(a.albedo,a.reflectance);}
float iw24_077_roughness(iw24_PackedLitAttributes a){return max(1.0-a.smoothness,asfloat(0x3c23d70au));}
