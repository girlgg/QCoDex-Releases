// Shared eye attribute values; no scene or texture dependencies.
struct qcm_EyeAttributes {
    float3 albedo;
    float3 geometric_normal;
    float3 diffuse_normal;
    float3 outer_normal;
    float roughness;
    float fresnel_fit;
    float3 emissive;
    float3 iris_normal;
    float3 axis_a;
    float3 axis_b;
    float3 axis_c;
    float2 iris_uv;
    float2 scatter_plane;
    float sclera_weight;
    float edge_weight;
};
qcm_EyeAttributes qcm_EyeAttributes_make(float3 albedo, float3 geometric_normal, float3 diffuse_normal, float3 outer_normal, float roughness, float fresnel_fit, float3 emissive, float3 iris_normal, float3 axis_a, float3 axis_b, float3 axis_c, float2 iris_uv, float2 scatter_plane, float sclera_weight, float edge_weight) { qcm_EyeAttributes result_struct = {albedo, geometric_normal, diffuse_normal, outer_normal, roughness, fresnel_fit, emissive, iris_normal, axis_a, axis_b, axis_c, iris_uv, scatter_plane, sclera_weight, edge_weight}; return result_struct; }

// Source-interpreted basis shared by model declarations and evaluation libraries.
struct qcm_EyeBasis {
    float3 a;
    float3 b;
    float3 c;
    float native_length;
    float pupil_override;
};
qcm_EyeBasis qcm_EyeBasis_make(float3 a, float3 b, float3 c, float native_length, float pupil_override) { qcm_EyeBasis result_struct = {a, b, c, native_length, pupil_override}; return result_struct; }
