VertexOutput vehicle_coat_vertex(VertexInput input) {
    VertexOutput output = engine_vertex_values(input);
    float4x4 instance = engine_columns4(input.instance0, input.instance1, input.instance2, input.instance3);
    output.world_normal = normalize(mul(mul(frame.model, instance), float4(input.normal, 0.0)).xyz);
    return output;
}

float vehicle_coat_weight(float value, float lower, float upper) {
    // 原生 saturate 在两个边界相等时将 0/0 钳到零。
    float weight = upper > lower ? saturate((value - lower) / (upper - lower)) :
        (value > lower ? 1.0 : 0.0);
    return weight * weight * (3.0 - 2.0 * weight);
}

/** @brief PS 443460 的两组原始磨损色表按 t35.R 与 t36.B 选取并混合。 */
float3 vehicle_wear_color(float4 detail, float coverage_blue, float worn_weight) {
    const float3 first_palette[4] = {
        float3(0.0184784718, 0.0198369734, 0.0227242578),
        float3(0.0496833362, 0.047347188, 0.0619129166),
        float3(0.063010022, 0.0722718537, 0.0802198276),
        1.0.xxx
    };
    const float3 second_palette[4] = {
        float3(0.752942204, 0.597201824, 0.278894305),
        float3(0.501076102, 0.564288974, 0.677306592),
        float3(0.404528826, 0.193847865, 0.0303755961),
        1.0.xxx
    };
    const float coordinate = 3.0 * saturate(lerp(detail.r, pow(detail.r, 0.600000024), coverage_blue));
    const uint first = min(uint(coordinate), 3u);
    const uint next = min(first + 1u, 3u);
    const float blend = frac(coordinate);
    return lerp(lerp(first_palette[first], first_palette[next], blend),
        lerp(second_palette[first], second_palette[next], blend), worn_weight * coverage_blue);
}

/** @brief 原始颜色与后续表面输出共同使用的涂层权重。 */
struct vehicle_coat_response {
    float3 color;
    float4 detail;
    float4 coverage;
    float pigment_alpha;
    float region;
    float in_region;
    float layer_weight;
    float wear_weight;
    float wear_blend;
    float top_weight;
};

/** @brief PS 443460 的底漆、沉积、地面覆层、磨损与最上涂层。 */
vehicle_coat_response vehicle_evaluate_coats(Surface surface) {
    vehicle_coat_response result = (vehicle_coat_response)0;
    float2 region_uv = surface.uv_layers[1];
    bool low_v = region_uv.y < 1.0;
    float region = region_uv.x < -1.0 ? (low_v ? params.regions.z : params.regions.x) :
        (region_uv.x < 0.0 ? (low_v ? params.regions.w : params.regions.y) : 1.0);
    float in_region = region_uv.x < 1.0 || !low_v ? 1.0 : 0.0;
    float4 mask = sample_coverage(region_uv);
    float4 detail_sample = sample_detail(surface.uv_layers[2] * params.controls.x);
    float detail = detail_sample.g;
    float detail_cubed = detail * detail * detail;
    float tint = 0.25 + 0.75 * detail_cubed;

    float control = saturate(mask.r * in_region * lerp(1.0, detail_cubed, params.controls.z));
    float transition = (1.0 - params.controls.w * region) * 1.5;
    float deposit_weight = vehicle_coat_weight(
        control, saturate(transition - 0.5), saturate(transition + asfloat(0x3f08f5c2u)));
    float3 pigment = params.pigment;
    if (params.textured_pigment != 0.0) {
        float4 authored = sample_pigment_texture(surface.uv_layers[2]);
        pigment = lerp(pigment, authored.rgb, authored.a);
        result.pigment_alpha = authored.a;
    }
    float3 color = lerp(pigment, params.deposit_color * tint, deposit_weight);

    float3 source_up = normalize(engine_column4(frame.model, 1).xyz);
    float vertical = dot(surface.world_normal, source_up) - asfloat(0x3f4ccccdu);
    float ground_curve = saturate(asfloat(0x3f19999au) * vertical * vertical * vertical + asfloat(0x3f7c9630u));
    float amount = params.controls.y;
    float ground_weight = amount != 0.0 ? saturate((ground_curve - 1.0 + amount) / amount) : 0.0;
    ground_weight *= detail * in_region * region *
        saturate((amount + asfloat(0x3f19999au)) * asfloat(0x3f36db6du));
    color = lerp(color, params.ground_color * tint, ground_weight);

    if (params.wear > 0.0) {
        const float strength = lerp(1.0, surface.color.a, params.wear_vertex_influence);
        const float threshold = detail_sample.a * step(0.0799999982, strength * detail_sample.r);
        const float progress = threshold - (1.0 - params.wear);
        result.wear_weight = vehicle_coat_weight(progress, 0.0, params.wear);
        const float coverage_blue = mask.b * mask.b * mask.b;
        const float3 worn_color = vehicle_wear_color(detail_sample, coverage_blue, result.wear_weight);
        const float side = region_uv.x < 1.0 || low_v ? 1.0 : 0.0;
        const float strength_adjustment = (0.639999986 * in_region - 0.139999986) * side;
        result.wear_blend = saturate(progress * 9.99999809);
        color = lerp(color, worn_color * (0.5 + strength_adjustment), result.wear_blend);
    }

    float upper_coat = params.upper_coat;
    float shift = asfloat(0x3f266666u) * upper_coat;
    float lower = 1.0 - shift;
    float upper = min(1.0, min(asfloat(0x3faccccdu) - shift,
        asfloat(0x3fd9999au) - asfloat(0x3f8d70a4u) * upper_coat));
    result.top_weight = vehicle_coat_weight(region * in_region * mask.a, lower, upper);
    result.color = saturate(lerp(color, asfloat(0x3f236687u).xxx, result.top_weight));
    result.detail = detail_sample;
    result.coverage = mask;
    result.region = region;
    result.in_region = in_region;
    result.layer_weight = max(deposit_weight, ground_weight);
    return result;
}
