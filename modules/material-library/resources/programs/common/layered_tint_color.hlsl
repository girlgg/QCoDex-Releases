VertexOutput layered_tint_vertex(VertexInput input) {
    VertexOutput output = engine_vertex_values(input);
    float4x4 instance = engine_columns4(input.instance0, input.instance1, input.instance2, input.instance3);
    output.world_normal = normalize(mul(mul(frame.model, instance), float4(input.normal, 0.0)).xyz);
    return output;
}

// PS 450755 的 Target1 RGB。在已声明的实例 b0、b16 和 t32 开关均为零的路径中，保留原始层、区域和环境默认值。
UnlitAttributes evaluate_material(Surface surface) {
    uint selector = uint(round(surface.color.x * 7.0));
    float4 first = sample_first_layer(surface.uv_layers[0]);
    float3 second = sample_second_layer(surface.uv_layers[0]).rgb;
    float mask = sample_layer_mask(surface.uv_layers[1]).r;
    float blend = mask * lerp(1.0, 2.0 * first.a, params.controls.x);
    float3 base_color = lerp(second.b * params.second_palette[selector].rgb,
        first.b * params.first_palette[selector].rgb, blend);

    float2 region_uv = surface.uv_layers[2];
    bool low_v = region_uv.y < 1.0;
    float region = region_uv.x < -1.0 ? (low_v ? params.regions.x : params.regions.z) :
        (region_uv.x < 0.0 ? (low_v ? params.regions.y : params.regions.w) : 1.0);
    float coverage = region_uv.x < 1.0 || low_v ? 1.0 : 0.0;
    float deposit = sample_deposit(region_uv).r;
    float detail = sample_detail(surface.uv_layers[3] * params.controls.y).g;
    float detail_cubed = detail * detail * detail;
    float control = saturate(deposit * coverage * lerp(1.0, detail_cubed, params.controls.w));
    float transition = (1.0 - params.region_amount * region) * 1.5;
    float lower = saturate(transition - 0.5);
    float upper = saturate(transition + asfloat(0x3f08f5c2u));
    float deposit_weight = upper > lower ? saturate((control - lower) / (upper - lower)) :
        (control > lower ? 1.0 : 0.0);
    deposit_weight *= deposit_weight * (3.0 - 2.0 * deposit_weight);
    float authored_tint = 0.25 + 0.75 * detail_cubed;
    float3 color = lerp(base_color, params.deposit_color * authored_tint, deposit_weight);

    float3 source_up = normalize(engine_column4(frame.model, 1).xyz);
    float vertical = dot(surface.world_normal, source_up) - asfloat(0x3f4ccccdu);
    float ground_curve = saturate(asfloat(0x3f19999au) * vertical * vertical * vertical + asfloat(0x3f7c9630u));
    float amount = params.controls.z;
    float ground_weight = amount != 0.0 ? saturate((ground_curve - 1.0 + amount) / amount) : 0.0;
    ground_weight *= detail * coverage * region * saturate((amount + asfloat(0x3f19999au)) * asfloat(0x3f36db6du));
    color = lerp(color, params.ground_color * authored_tint, ground_weight);

    UnlitAttributes result;
    result.color = frame.light_count.y != 0u ? saturate(color) : 0.0.xxx;
    result.opacity = 1.0;
    return result;
}
