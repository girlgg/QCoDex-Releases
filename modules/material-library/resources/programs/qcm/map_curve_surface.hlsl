// Current source packets own loop operations. Their liveness plan establishes
// dependencies, never native GPU producer authority.
struct curve_layer_input {
    uint4 words, r86, r87, r88, r89, r91;
    float4 uv;
    float atlas_phase;
    uint roles, operations;
    float curve_value;
};
curve_layer_input curve_layer_make(uint4 words, uint4 r86, uint4 r87, uint4 r88,
    uint4 r89, uint4 r91, float4 uv, float atlas_phase, uint roles, uint operations, float curve_value) {
    curve_layer_input result = {words, r86, r87, r88, r89, r91, uv, atlas_phase, roles, operations, curve_value};
    return result;
}
uint curve_bank_index(uint roles, uint role) { return (roles >> (role * 4u)) & 15u; }
float4 curve_sample(uint roles, uint role, float2 uv, float2 dx, float2 dy, float4 fallback) {
    uint index = curve_bank_index(roles, role);
    if (index == 15u) return fallback;
    float4 value = qcm_bank9_grad(index, uv, dx, dy);
    return frame.light_count.y != 0u ? value : fallback;
}
SurfaceLitAttributes evaluate_material(Surface s) {
    curve_layer_input layers[7] = {
        curve_layer_make(params.l0_words, params.l0_r86, params.l0_r87, params.l0_r88, params.l0_r89, params.l0_r91, params.l0_uv, params.l0_atlas_phase, params.l0_roles, params.l0_operations, params.l0_curve_value),
        curve_layer_make(params.l1_words, params.l1_r86, params.l1_r87, params.l1_r88, params.l1_r89, params.l1_r91, params.l1_uv, params.l1_atlas_phase, params.l1_roles, params.l1_operations, params.l1_curve_value),
        curve_layer_make(params.l2_words, params.l2_r86, params.l2_r87, params.l2_r88, params.l2_r89, params.l2_r91, params.l2_uv, params.l2_atlas_phase, params.l2_roles, params.l2_operations, params.l2_curve_value),
        curve_layer_make(params.l3_words, params.l3_r86, params.l3_r87, params.l3_r88, params.l3_r89, params.l3_r91, params.l3_uv, params.l3_atlas_phase, params.l3_roles, params.l3_operations, params.l3_curve_value),
        curve_layer_make(params.l4_words, params.l4_r86, params.l4_r87, params.l4_r88, params.l4_r89, params.l4_r91, params.l4_uv, params.l4_atlas_phase, params.l4_roles, params.l4_operations, params.l4_curve_value),
        curve_layer_make(params.l5_words, params.l5_r86, params.l5_r87, params.l5_r88, params.l5_r89, params.l5_r91, params.l5_uv, params.l5_atlas_phase, params.l5_roles, params.l5_operations, params.l5_curve_value),
        curve_layer_make(params.l6_words, params.l6_r86, params.l6_r87, params.l6_r88, params.l6_r89, params.l6_r91, params.l6_uv, params.l6_atlas_phase, params.l6_roles, params.l6_operations, params.l6_curve_value)
    };
    float2 uv[7], dx[7], dy[7];
    // Derivatives precede every varying curve/body branch.
    for (uint ordinal = 0u; ordinal < 7u; ++ordinal) {
        curve_layer_input input = layers[ordinal];
        uv[ordinal] = qcm_map_layer_uv(s.uv, input.uv, input.words, input.r86, input.r89, input.atlas_phase);
        dx[ordinal] = ddx(uv[ordinal]); dy[ordinal] = ddy(uv[ordinal]);
    }
    float2 raw_dx = ddx(s.uv), raw_dy = ddy(s.uv);
    qcm_curve_state state = qcm_curve_state_make(0.0, 1.0);
    qcm_map_layer local = qcm_map_layer_make(float3(0, 0, 0), 0.0, 0.0, float2(0, 0), 0.0, float3(0, 0, 0));
    qcm_curve_response response = qcm_curve_response_make(0.0, 0.0);
    bool angular = false;
    for (uint ordinal = 0u; ordinal < params.layer_count; ++ordinal) {
        curve_layer_input input = layers[ordinal];
        qcm_curve_state previous_state = state;
        float curve = input.curve_value;
        if ((input.operations & 1u) != 0u) {
            if ((input.operations & 4u) == 0u) {
                float sample_r = curve_sample(input.roles, 6u, s.uv, raw_dx, raw_dy, float4(1, 1, 1, 1)).r;
                // Finite Unit domains and signed-fit bounds qualify before binding.
                curve = qcm_curve_fit(input.words.y, input.r86.w, sample_r).value;
            }
            state = qcm_curve_state_step(previous_state, input.words.y, curve, ordinal, input.r91);
        }
        if ((input.operations & 2u) == 0u) continue;
        float weight = 1.0;
        if (ordinal > 0u) {
            float gate = curve_sample(input.roles, 5u, s.uv, raw_dx, raw_dy, float4(1, 1, 1, 1)).r;
            float selected = qcm_layer_color(s.color, input.words.x, ordinal);
            weight = qcm_curve_weight(previous_state, curve, input.words.y, ordinal, input.r91, gate, selected);
            weight = qcm_map_layer_view_weight(weight, input.words.y, input.r91, s.world_normal, s.view_dir);
            if (weight < asfloat(0x3b808081u)) continue;
        }
        float4 color = curve_sample(input.roles, 0u, uv[ordinal], dx[ordinal], dy[ordinal], float4(1, 1, 1, 1));
        float4 normal = curve_sample(input.roles, 1u, uv[ordinal], dx[ordinal], dy[ordinal], float4(0.0, 0.501960813999176, 1.0, 0.501960813999176));
        float4 emission = curve_sample(input.roles, 2u, uv[ordinal], dx[ordinal], dy[ordinal], float4(0, 0, 0, 0));
        float4 tint = curve_sample(input.roles, 3u, uv[ordinal], dx[ordinal], dy[ordinal], float4(1, 1, 1, 1));
        qcm_map_layer current = qcm_map_layer_local(input.words, input.r86, input.r87, input.r88, input.r89, color, normal, tint, emission);
        local = qcm_curve_local_fold(local, current, input.words.x, weight, ordinal);
        float blue = curve_sample(input.roles, 4u, uv[ordinal], dx[ordinal], dy[ordinal], float4(1, 1, 1, 1)).b;
        qcm_curve_response current_response = qcm_curve_response_local(input.words.x, input.words.y, input.r86.w, blue);
        response = qcm_curve_response_fold(response, current_response, input.words.x, weight, ordinal);
        if (ordinal == 0u || ((input.words.x >> 2u) & 3u) != 3u) angular = angular || (input.words.x & 262144u) != 0u;
    }
    SurfaceLitSide side = surface_lit_side_defaults();
    side.presence = response.presence; side.retro_gain = response.retro; side.angular_diffuse_enabled = angular;
    return qcm_map_layer_surface_output(s, local, params.prefix_words, 1u, float3(0, 0, 0), side);
}
