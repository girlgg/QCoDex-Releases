// Complete value records and forward-used function declarations.
struct qcm_986b_reference_carrier {
    qcm_map_layer surface;
    float3 ready;
    float opacity;
    SurfaceLitSide side;
    bool valid;
};
qcm_986b_reference_carrier qcm_986b_reference_carrier_make(qcm_map_layer surface, float3 ready, float opacity, SurfaceLitSide side, bool valid);
bool qcm_986b_reference_finite(float x);
bool qcm_986b_reference_finite3(float3 x);
bool qcm_986b_reference_finite4(float4 x);
qcm_986b_reference_carrier qcm_986b_reference_invalid();
float qcm_986b_reference_pow(float value, float exponent);
float3 qcm_986b_reference_pow3(float3 value, float exponent);
float3 qcm_986b_reference_ready(uint4 words, uint4 prefix, uint4 r87, float4 sampled_ready, float4 thickness);
qcm_986b_reference_carrier qcm_986b_reference_local(qcm_map_layer surface, float3 ready, float opacity, uint4 words, uint4 r87, uint4 r93);
float qcm_986b_reference_filtered_g(float g, float3 geometric_normal, float3 coarse_dx, float3 coarse_dy, float reference_pixel_scale);
float3 qcm_986b_reference_f0(qcm_map_layer surface);
SurfaceLitAttributes qcm_986b_reference_attributes(Surface s, qcm_986b_reference_carrier c, uint4 prefix);
float3 qcm_986b_reference_visibility(Surface s, SurfaceLitAttributes a, qcm_986b_reference_carrier c, uint4 prefix);
float3 qcm_986b_reference_loss(float3 visibility, float opacity);
float3 qcm_986b_reference_shade(Surface s, SurfaceLitAttributes a, float original_opacity);
// requires: qcm_map_layers
// Own PS986b local/post projection. No whole donor entry is aliased.
// Engine lights/LUT a1b0/pixelScale0/NoScreen/MRT projection are explicit
// reference policies. Original live writer/fast-FP/RT1 composition is unknown.

qcm_986b_reference_carrier qcm_986b_reference_carrier_make(qcm_map_layer surface, float3 ready, float opacity, SurfaceLitSide side, bool valid) { qcm_986b_reference_carrier result_struct = {surface, ready, opacity, side, valid}; return result_struct; }

bool qcm_986b_reference_finite(float x) {
    return x == x && abs(x) <= 3.402823466e+38;
}
bool qcm_986b_reference_finite3(float3 x) {
    return all(x == x) && all(abs(x) <= ((float3)(3.402823466e+38)));
}
bool qcm_986b_reference_finite4(float4 x) {
    return all(x == x) && all(abs(x) <= ((float4)(3.402823466e+38)));
}
qcm_986b_reference_carrier qcm_986b_reference_invalid() {
    return qcm_986b_reference_carrier_make(
        qcm_map_layer_make(float3(1.0, 0.0, 1.0),0.04,0.5,((float2)(0.0)),1.0,((float3)(0.0))),
        ((float3)(0.0)),0.0,SurfaceLitSide_make(((float3)(0.0)),0.0,0.0,0.0,0.0,true),false);
}

float qcm_986b_reference_pow(float value, float exponent) {
    // Explicit finite endpoint: 0^positive=0, 0^0=1. Native fast log2(0)
    // and its driver reassociation are not represented as bit-equivalent.
    if (value == 0.0) { return select(exponent > 0.0, 0.0, 1.0); }
    return max(exp2(log2(value)*exponent),0.0);
}
float3 qcm_986b_reference_pow3(float3 value, float exponent) {
    return float3(qcm_986b_reference_pow(value.x,exponent), qcm_986b_reference_pow(value.y,exponent), qcm_986b_reference_pow(value.z,exponent));
}

float3 qcm_986b_reference_ready(uint4 words, uint4 prefix, uint4 r87, float4 sampled_ready, float4 thickness) {
    // Native %2992..%2996 clears the ready carrier for clear22. This output
    // dependency is independent of the material13 texture activation.
    if (!qcm_map_layer_bit(prefix.y,22u)) {return ((float3)(0.0));}
    // Own1556..1574: byte-scale square precedes multiplication by T77.rgb.
    precise float3 raw_ready = ((float3)(0.0));
    if (qcm_map_layer_bit(words.x,13u)) {
        precise float3 scale = float3(qcm_map_layer_byte(r87.x,0u), qcm_map_layer_byte(r87.x,1u), qcm_map_layer_byte(r87.x,2u));
        raw_ready=scale*scale*sampled_ready.rgb;
    }
    // Own1479..1483 then1584..1602. Material14 is set in the entire domain;
    // raw T78.R/B are also acquired, though material24 fixes their factors1.
    precise float3 packed = qcm_map_layer_packed3(r87.z);
    precise float extent = 0.003921568859368563;
    if (qcm_map_layer_bit(words.x,14u)) {extent=max(thickness.a*packed.x,0.003921568859368563);}
    precise float coefficient = select(qcm_map_layer_bit(prefix.y,22u), extent, 1.0);
    precise float exponent = coefficient*packed.y;
    return qcm_986b_reference_pow3(raw_ready,exponent);
}

qcm_986b_reference_carrier qcm_986b_reference_local(qcm_map_layer surface, float3 ready, float opacity, uint4 words, uint4 r87, uint4 r93) {
    // Native %1470 admits T78 and latent RGB only for its consumed features.
    if ((words.x&475136u)==0u) {
        return qcm_986b_reference_carrier_make(surface,ready,opacity,
            SurfaceLitSide_make(((float3)(0.0)),0.0,0.0,0.0,0.0,true),true);
    }
    // Own1493..1514 computes latentRGB even when material17 is clear.
    // Pure qcm_map_layer_side_local would erase this carrier and is not used.
    precise float luminance = dot(surface.rgb,float3(0.2125999927520752, 0.7152000069618225, 0.0722000002861023));
    precise float3 normalized = ((float3)(1.0));
    if (luminance>0.00000011899999918796311) {
        precise float reciprocal = 1.0/luminance;
        normalized=saturate(reciprocal*surface.rgb);
    }
    precise float3 authored = qcm_map_layer_packed3(r93.y);
    precise float3 latent = authored+(normalized-authored)*qcm_map_layer_byte(r87.x,3u);
    // Own1607 is EXECUTION bit17. Full raw domain requires itclear;
    // material17/18clear sets shape/amount/retro0, not angular response1.
    precise float presence = select(qcm_map_layer_bit(words.y,17u), 1.0, 0.0);
    SurfaceLitSide side = SurfaceLitSide_make(latent,0.0,0.0,presence,0.0,true);
    return qcm_986b_reference_carrier_make(surface,ready,opacity,side,true);
}

float qcm_986b_reference_filtered_g(float g, float3 geometric_normal, float3 coarse_dx, float3 coarse_dy, float reference_pixel_scale) {
    // Own8807..8848. CB2[8].z is unknown; fixed noneditable reference0 is
    // a frame approximation, not the game writer. Retain the ordered term.
    precise float scale = reference_pixel_scale*0.3535533845424652;
    precise float3 delta = (abs(coarse_dy)+abs(coarse_dx))*scale;
    precise float3 adjusted = normalize(geometric_normal+delta);
    precise float cosine = dot(adjusted,geometric_normal);
    precise float rough = max(1.0-g,0.029999999329447746);
    precise float alpha = rough*rough;
    precise float correction = (cosine-1.0)*0.013571701943874359;
    precise float variance = max(alpha*alpha-correction,0.0);
    // Explicit finite zero endpoint, not native fast log2/exp2 equivalence.
    precise float filtered = 0.0;
    if (variance>0.0) { filtered=exp2(log2(variance)*0.25); }
    return 1.0-filtered;
}

float3 qcm_986b_reference_f0(qcm_map_layer surface) {
    // Own2968..2988: saturate(S-.1) BEFORE native1.111111 multiplication.
    precise float metal = saturate(surface.s-0.10000000149011612)*1.1111111640930176;
    return saturate(metal*surface.rgb+((float3)(min(surface.s,0.10000000149011612))));
}
SurfaceLitAttributes qcm_986b_reference_attributes(Surface s, qcm_986b_reference_carrier c, uint4 prefix) {
    precise float z = 1.0-0.6000000238418579*dot(c.surface.xy,c.surface.xy);
    precise float3 normal = qcm_map_layer_world_normal(s,c.surface.xy,z,1u,prefix);
    // Normal source frame/pose normalization is reference, not reconstructed
    // native Q rounding. SurfaceLitSide_make(true) preserves rough baseline at presence0.
    // Ready drives visibility/loss ONLY: no emission/backlighting substitute.
    return SurfaceLitAttributes_make(c.surface.rgb,c.surface.s,c.surface.g,normal,true,c.surface.o,c.surface.e,
        1.0,((float3)(0.0)),1.0,((float3)(0.0)),((float3)(0.0)),((float3)(0.0)),
        ((float4)(0.0)),float4(qcm_986b_reference_f0(c.surface), 1.0),c.side);
}
float3 qcm_986b_reference_visibility(Surface s, SurfaceLitAttributes a, qcm_986b_reference_carrier c, uint4 prefix) {
    // Own13539..13607. E=1-max(F0) is explicit a1,b0 reference LUT; the
    // actual H55/S69 energy lookup/incoming environment is not recovered.
    precise float3 ready_angular = c.ready;
    precise float no_v = dot(normalize(a.normal),s.view_dir);
    if (qcm_map_layer_bit(prefix.y,22u)) {
        ready_angular=qcm_986b_reference_pow3(c.ready,1.0/max(no_v,0.0010000000474974513));
    }
    precise float3 f0 = qcm_986b_reference_f0(c.surface);
    precise float energy = 1.0-max(f0.x,max(f0.y,f0.z));
    // Own q*amount is exactly0 in this strict carry-local domain. Explicit
    // amount0 does not eliminate the readyAngular or energy consumers.
    precise float response = energy;
    precise float3 shifted = ready_angular*response-((float3)(1.0));
    return ((float3)(1.0))+shifted*c.opacity;
}
float3 qcm_986b_reference_loss(float3 visibility, float opacity) {
    // Own18701..18708: visibility already includes one O; RT1 uses O again.
    precise float3 shifted = visibility-((float3)(1.0));
    return -shifted*opacity;
}
float3 qcm_986b_reference_shade(Surface s, SurfaceLitAttributes a, float original_opacity) {
    // Current engine call has3args; scene is composition policy, not light.
    bool scene = (params.engine_material_flags&2u)!=0u;
    precise float3 unweighted_hdr = engine_shade(s,a,scene);
    precise float3 weighted_hdr = unweighted_hdr*original_opacity;
    return min(weighted_hdr,((float3)(32255.0)));
}