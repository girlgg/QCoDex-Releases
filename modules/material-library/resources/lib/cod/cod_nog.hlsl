// COD local NOG computation, shared only at the proven sampled-RGBA / packed-word boundary.
// Evidence: a86a, fd899 and 1fbb local G0/normalXY pure dependency graphs,
// each 37 nodes with identical operators, operands and literals. This function
// does not select layers, UV, tint gates, scene inputs, BRDF or output passes.
struct cod_Nog {
    float gloss;
    float2 normal_xy;
    float normal_length_squared;
    float ambient_occlusion;
};

float3 cod_nog_vector(float4 sampled, uint coefficients) {
    precise float strength = float((coefficients >> 16u) & 255u) * 0.003921568393707275;
    precise float u = 2.0 * (0.5 + (sampled.g - 0.5) * strength) - 1.0;
    precise float v = 2.0 * (0.5 + (sampled.a - 0.5) * strength) - 1.0;
    precise float x = (u + v) * 0.5;
    precise float y = (u - v) * 0.5;
    precise float3 local = float3(x, y, 1.0 - abs(x) - abs(y));
    return local;
}

cod_Nog cod_decode_nog(float4 sampled, uint coefficients) {
    cod_Nog result;
    precise float gloss_scaled = sampled.r * float(coefficients & 255u);
    precise float gloss_biased = gloss_scaled + float((coefficients >> 8u) & 255u);
    result.gloss = gloss_biased * 0.003921568393707275;
    precise float3 local = cod_nog_vector(sampled, coefficients);
    precise float length_squared = dot(local, local);
    result.normal_length_squared = length_squared;
    result.normal_xy = local.xy * rsqrt(length_squared);
    result.ambient_occlusion = sampled.b;
    return result;
}
