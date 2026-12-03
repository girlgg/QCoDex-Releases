// Authored origin1 screen class bins; fullscreen raster writes each real MS4 sample.
struct Ps582EnvironmentVertex { float4 position : SV_Position; };
Ps582EnvironmentVertex vs_environment(uint index : SV_VertexID) {
    static const float2 xy[3] = { float2(-1.0, -1.0), float2(3.0, -1.0), float2(-1.0, 3.0) };
    Ps582EnvironmentVertex vertex;
    vertex.position = float4(xy[index], 0.0, 1.0);
    return vertex;
}
float fs_environment(float4 position : SV_Position, uint sample_index : SV_SampleIndex) : SV_Target0 {
    // Actual sample index forces per-sample invocation independently of authored class.
    precise float2 uv = position.xy / float2(engine_preparation_extent.grid.xy);
    precise float4 region = preparation_params.ps582_rain_class_region;
    if (sample_index >= engine_preparation_extent.grid.z || any(uv < region.xy) || any(uv >= region.zw)) {
        return 0.0; // Declared dry outside the authored screen region.
    }
    uint code = preparation_params.ps582_rain_class_code;
    if (code == 0u) return 0.0;
    return (float(code) + 0.5) / 255.0;
}
