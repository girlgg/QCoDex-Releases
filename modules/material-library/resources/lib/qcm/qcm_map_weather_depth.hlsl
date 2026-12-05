float qcm_weather_depth_texel(int2 texel, uint edge, uint cascade) {
    const int2 xy = clamp(texel, 0, int(edge) - 1);
    return engine_map_classified_depth_load(xy, cascade);
}

float qcm_weather_depth_compare(float2 texel, uint edge, uint cascade, float reference) {
    const float2 grid = texel - 0.5;
    const int2 base = int2(floor(grid));
    const float2 f = frac(grid);
    const float a = lerp(float(reference > qcm_weather_depth_texel(base, edge, cascade)),
        float(reference > qcm_weather_depth_texel(base + int2(1, 0), edge, cascade)), f.x);
    const float b = lerp(float(reference > qcm_weather_depth_texel(base + int2(0, 1), edge, cascade)),
        float(reference > qcm_weather_depth_texel(base + int2(1, 1), edge, cascade)), f.x);
    return lerp(a, b, f.y);
}

// FF25 MP/SP cs_weather_hash_grid_compute_no_3d: the closest region page compares the top of the cell.
bool qcm_weather_cell_exposed(float3 center, float step, float2 eye) {
    const uint edge = engine_map_classified_counts().y;
    if (edge == 0u || step >= 16.0) {
        return true;
    }
    const float4 depth_mapping = engine_map_classified_depth_mapping();
    const float texel_step = engine_map_classified_depth_cascade_steps().x;
    const float2 origin = floor(eye / texel_step) * texel_step;
    const float2 texel = (center.xy - origin) / texel_step + 0.5 * float(edge);
    const float height = (center.z + 0.5 * step - depth_mapping.x) * depth_mapping.y;
    if (any(texel < 0.0) || any(texel > float(edge)) || height < 0.0 || height > 1.0) {
        return true;
    }
    return qcm_weather_depth_compare(texel, edge, 0u, height + 1.0 / 65535.0) > 0.0;
}

// PS6E91 %3320–%3514, PS010AC7 %3309–%3497 与现版 MP PSB2DFC2 %3240–%3433。
// S1 读取点深度，S0 比较后插值。现版 MP 从 CB3[271].z 取默认 24 来源单位。
float qcm_weather_pixel_exposed(float3 position, float normal_z, float random, bool slope_blend) {
    const uint4 counts = engine_map_classified_counts();
    const uint edge = counts.y;
    const float4 mapping = engine_map_classified_depth_mapping();
    const float height = (position.z - mapping.x) * mapping.y;
    if (counts.w == 0u || height < 0.0 || height > 1.0) {
        return 1.0;
    }
    const float2 eye = engine_source_position(frame.camera_exposure.xyz).xy;
    const float4 steps = engine_map_classified_depth_cascade_steps();
    uint cascade = counts.w;
    float2 center = 0.0;
    float radius = 0.0;
    [loop]
    for (uint layer = 0u; layer < counts.w; ++layer) {
        const float step = steps[layer];
        const float2 origin = floor(eye / step) * step;
        const float2 delta = (position.xy - origin) / step;
        if (all(abs(delta) < 0.5 * float(edge))) {
            cascade = layer;
            center = delta + 0.5 * float(edge);
            radius = 24.0 / step;
        }
    }
    if (cascade == counts.w) {
        return 1.0;
    }

    const float reference = height + 1.0 / 65535.0;
    const float angle = random * 1.5707963267948966;
    const float2 axis = float2(cos(angle), sin(angle));
    const float2 perpendicular = float2(-axis.y, axis.x);
    const float depth_a = qcm_weather_depth_texel(int2(floor(center + radius * axis)), edge, cascade);
    const float depth_b = qcm_weather_depth_texel(int2(floor(center - radius * axis)), edge, cascade);
    const float depth_c = qcm_weather_depth_texel(int2(floor(center + radius * perpendicular)), edge, cascade);
    const float depth_d = qcm_weather_depth_texel(int2(floor(center - radius * perpendicular)), edge, cascade);
    const float visible_a = float(reference >= depth_a);
    const float visible_count = visible_a + float(reference >= depth_b) +
        float(reference >= depth_c) + float(reference >= depth_d);
    if (visible_count == 0.0 || visible_count == 4.0) {
        return visible_count * 0.25;
    }

    const float center_visibility = slope_blend ? qcm_weather_depth_compare(center, edge, cascade, reference) : 0.0;
    const float edge_weight = saturate((normal_z - 0.342) * 6.3291144);
    if (max(max(depth_a, depth_b), max(depth_c, depth_d)) - height < mapping.y * 48.0) {
        return slope_blend ? lerp(center_visibility, 1.0, edge_weight) : 1.0;
    }
    const float2 gradient = (depth_a - depth_b) * axis + (depth_c - depth_d) * perpendicular;
    const float magnitude = length(gradient);
    if (magnitude < 0.001) {
        return slope_blend ? center_visibility : visible_a;
    }

    const float2 direction = gradient * (radius / magnitude);
    float visibility = center_visibility;
    [loop]
    for (uint tap = slope_blend ? 1u : 0u; tap < 4u; ++tap) {
        // The original subtracts a nonnegative fraction before clamping to the tap's quarter.
        const float offset = float(tap) * 0.25;
        visibility += qcm_weather_depth_compare(center + offset * direction, edge, cascade, reference);
    }
    const float filtered = sqrt(visibility * 0.25);
    return slope_blend ? lerp(center_visibility, filtered, edge_weight) : filtered;
}
