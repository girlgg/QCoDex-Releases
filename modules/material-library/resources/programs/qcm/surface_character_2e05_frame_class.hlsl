// Authored original-semantic class bins, rasterized separately for each real MS4 sample.
struct Character2e05ClassVertex { float4 position : SV_Position; };
Character2e05ClassVertex vs_character_class(uint index : SV_VertexID) {
    static const float2 xy[3] = { float2(-1.0, -1.0), float2(3.0, -1.0), float2(-1.0, 3.0) };
    Character2e05ClassVertex vertex;
    vertex.position = float4(xy[index], 0.0, 1.0);
    return vertex;
}
float fs_character_class(float4 position : SV_Position, uint sample_index : SV_SampleIndex) : SV_Target0 {
    // Actual sample index forces per-sample invocation independently of authored class.
    precise float2 uv = position.xy / float2(engine_preparation_extent.grid.xy);
    precise float4 region = preparation_params.source_class_region;
    if (sample_index >= engine_preparation_extent.grid.z || any(uv < region.xy) || any(uv >= region.zw)) {
        return 0.0; // Declared dry outside the authored screen region.
    }
    uint code = preparation_params.source_class_code;
    return (float(code) + 0.5) / 255.0;
}
