// Complete value records and forward-used function declarations.
struct qcm_ps51_reference_faded {
    qcm_map_layer surface;
    float3 ready_rgb;

};
qcm_ps51_reference_faded qcm_ps51_reference_faded_make(qcm_map_layer surface, float3 ready_rgb);
bool qcm_ps51_reference_finite(float x);
bool qcm_ps51_reference_finite3(float3 x);
float qcm_ps51_reference_positive_pow(float x, float exponent);
float3 qcm_ps51_reference_ready(uint4 words, uint4 r87, float3 original_t77, float4 original_t78);
qcm_ps51_reference_faded qcm_ps51_reference_finish(qcm_map_layer surface, float3 ready, uint4 raw_c23, float fade);
SurfaceLitAttributes qcm_ps51_reference_attributes(Surface s, qcm_ps51_reference_faded projected);
SurfaceLitAttributes qcm_ps51_reference_invalid(Surface s);
float3 qcm_ps51_reference_ready_blend(float3 previous, float3 current, uint flags, float weight);
// Own PS51d86af6 first168/204 count1/2 material-local reference projection.
// requires: qcm_map_layers
// Current packet operands and native pass/frame interfaces are shared input contracts.
// These functions do not restore native fast contraction, runtime frame,
// light/LUT/sampling state/weather/scene-overlay/screen-composition writers.


qcm_ps51_reference_faded qcm_ps51_reference_faded_make(qcm_map_layer surface, float3 ready_rgb) { qcm_ps51_reference_faded result_struct = {surface, ready_rgb}; return result_struct; }

bool qcm_ps51_reference_finite(float x) {
    return (asuint(x) & 0x7f800000u) != 0x7f800000u;
}
bool qcm_ps51_reference_finite3(float3 x) {
    return all((asuint(x) & ((uint3)(0x7f800000u))) != ((uint3)(0x7f800000u)));
}



float qcm_ps51_reference_positive_pow(float x, float exponent) {
    // The strict provider requires finite positive exponent. Zero endpoint
    // is authored reference0, not a claim about native fast log2(0) drivers.
    if (x == 0.0) { return 0.0; }
    return max(exp2(exponent * log2(x)), 0.0);
}

float3 qcm_ps51_reference_ready(uint4 words, uint4 r87, float3 original_t77, float4 original_t78) {
    // Own1575..1654. Actual prefix22set independently selects ready RGB.
    precise float3 original_rgb = ((float3)(0.0));
    if (qcm_map_layer_bit(words.x, 13u)) {
        precise float3 tint = float3(qcm_map_layer_byte(r87.x,0u), qcm_map_layer_byte(r87.x,1u), qcm_map_layer_byte(r87.x,2u));
        original_rgb = (tint * tint) * original_t77;
    }
    precise float thickness = 0.003921568859368563;
    if (qcm_map_layer_bit(words.x,14u)) {
        precise float scale = float2(f16tof32(((r87.z << 4u) & 32752u) & 65535u), f16tof32(((r87.z << 4u) & 32752u) >> 16u)).x;
        thickness = max(original_t78.a * scale,0.003921568859368563);
    }
    precise float exponent = float2(f16tof32(((r87.z >> 7u) & 32752u) & 65535u), f16tof32(((r87.z >> 7u) & 32752u) >> 16u)).x;
    // Native mul order is thickness*exponent before log2 RGB multiplication.
    precise float multiplied = thickness * exponent;
    return float3(qcm_ps51_reference_positive_pow(original_rgb.r,multiplied), qcm_ps51_reference_positive_pow(original_rgb.g,multiplied), qcm_ps51_reference_positive_pow(original_rgb.b,multiplied));
}



qcm_ps51_reference_faded qcm_ps51_reference_finish(qcm_map_layer surface, float3 ready, uint4 raw_c23, float fade) {
    // Native SSA3132..3152 applies the current C21 fade to RGB, ready and
    // occlusion. C23 is file data; emission does not use this fade.
    precise float4 c23 = asfloat(raw_c23);
    precise float3 rgb = (surface.rgb - c23.xyz) * fade + c23.xyz;
    precise float3 faded_ready = (ready - ((float3)(c23.w))) * fade + ((float3)(c23.w));
    precise float occlusion = (surface.o - c23.w) * fade + c23.w;
    return qcm_ps51_reference_faded_make(qcm_map_layer_make(rgb,surface.s,surface.g,
        surface.xy,occlusion,surface.e),faded_ready);
}

SurfaceLitAttributes qcm_ps51_reference_attributes(Surface s, qcm_ps51_reference_faded projected) {
    qcm_map_layer surface = projected.surface;
    precise float z = 1.0 - 0.6000000238418579 * dot(surface.xy,surface.xy);
    // Own face1: Nfront, unflipped T/B, prefix12/back flips T/B. Generic
    // current frame is a declared StaticReference preview; source Q44/48
    // provenance alone does not assert CPU f64 frame equals native fast float.
    precise float3 normal = qcm_map_layer_world_normal(s,surface.xy,z,1u,params.constant_registers[8]);
    // Ready is its own angular-backlight material input. Its original AO/light
    // split/LUT multipliers are not claimed equal to analytic preview lights.
    // This output retains native angular lighting at zero side amount. Numeric
    // latent side RGB has no final consumer; side/MFP producer gaps are explicit.
    return SurfaceLitAttributes_make(surface.rgb,surface.s,surface.g,normal,true,surface.o,surface.e,
        1.0,((float3)(0.0)),1.0,((float3)(0.0)),projected.ready_rgb,
        ((float3)(0.0)),((float4)(0.0)),((float4)(0.0)),SurfaceLitSide_make(((float3)(0)),0,0,0,0,true));
}

SurfaceLitAttributes qcm_ps51_reference_invalid(Surface s) {
    return SurfaceLitAttributes_make(float3(1.0, 0.0, 1.0),0.04,0.5,s.world_normal, true,
        1.0,((float3)(0.0)),1.0,((float3)(0.0)),1.0,((float3)(0.0)),
        ((float3)(0.0)),((float3)(0.0)),((float4)(0.0)),((float4)(0.0)),surface_lit_side_defaults());
}

// The native auxiliary recurrence has independent ready/thickness weights.
// The old literal-zero helper described only the previously captured flags.
float3 qcm_ps51_reference_ready_blend(float3 previous, float3 current, uint flags, float weight) {
    precise float ready_weight = select(qcm_map_layer_bit(flags,13u), weight, 0.0);
    uint aux = (flags>>2u)&3u;
    if (aux==0u) {return previous+(current-previous)*ready_weight;}
    if (aux==1u||aux==2u) {return previous+(current*previous-previous)*ready_weight;}
    return previous;
}