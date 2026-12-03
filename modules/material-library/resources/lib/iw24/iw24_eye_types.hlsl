// Shared file-local FF24 eye values; no native packet or scene lookup.
struct iw24_EyeAttributes {
    float3 albedo;
    float3 diffuse_normal;
    float3 specular_normal;
    float roughness;
    float3 f0;
    float3 geometric_normal;
    float3 iris_normal;
    float3 axis_a;
    float3 axis_b;
    float3 axis_c;
    float3 sclera_colour;
    float3 iris_colour;
    float2 iris_uv;
    float2 scatter_plane;
    float sclera_weight;
    float edge_weight;
    float fresnel_fit;
    /// @brief 仅独立 compact wrapper 发布的源局部发光；其它 wrapper 的零初始化保留原响应。
    float3 native_emission;
    /// @brief 固定 wrapper 能力，不是可编辑 programme 选择或原生帧标志。
    float native_emission_enabled;
};
