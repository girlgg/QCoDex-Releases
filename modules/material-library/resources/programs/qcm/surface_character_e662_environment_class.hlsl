// Authored classification rendered to an actual MS4 attachment, independent
// from colour-pass coverage and the packed half fields.
struct E662EnvironmentVertex { float4 position : SV_Position; };
E662EnvironmentVertex vs_e662_environment(uint index : SV_VertexID) {
    static const float2 xy[3] = { float2(-1.0, -1.0), float2(3.0, -1.0), float2(-1.0, 3.0) };
    E662EnvironmentVertex vertex;
    vertex.position = float4(xy[index], 0.0, 1.0);
    return vertex;
}
float fs_e662_environment(float4 position : SV_Position, uint sample_index : SV_SampleIndex) : SV_Target0 {
    precise float2 uv = position.xy / float2(engine_preparation_extent.grid.xy);
    precise float4 region = preparation_params.e662_environment_class_region;
    if (sample_index >= engine_preparation_extent.grid.z || any(uv < region.xy) || any(uv >= region.zw)) {
        return 0.0; // Explicit dry outside the authored region.
    }
    uint code = preparation_params.e662_environment_class_code;
    if (code == 0u) return 0.0;
    return (float(code) + 0.5) / 255.0;
}
