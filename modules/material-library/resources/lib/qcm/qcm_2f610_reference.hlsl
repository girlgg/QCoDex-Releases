// Complete value records and forward-used function declarations.
struct qcm_2f610_reference_carrier {
    qcm_map_layer surface;
    float opacity;
    SurfaceLitSide side;
};
qcm_2f610_reference_carrier qcm_2f610_reference_carrier_make(qcm_map_layer surface, float opacity, SurfaceLitSide side);
bool qcm_2f610_reference_finite(float x);
bool qcm_2f610_reference_finite3(float3 x);
bool qcm_2f610_reference_finite4(float4 x);
bool qcm_2f610_reference_finite_carrier(qcm_2f610_reference_carrier c);
qcm_2f610_reference_carrier qcm_2f610_reference_invalid();
qcm_2f610_reference_carrier qcm_2f610_reference_local(qcm_map_layer surface, uint4 words, uint4 r87, uint4 r93, float original_opacity);
qcm_2f610_reference_carrier qcm_2f610_reference_blend(qcm_2f610_reference_carrier previous, qcm_2f610_reference_carrier current, uint4 words, float weight);
float3 qcm_2f610_reference_post_emission(float3 local_emission, uint4 prefix);
SurfaceLitAttributes qcm_2f610_reference_attributes(Surface s, qcm_2f610_reference_carrier c, uint4 prefix);
float3 qcm_2f610_reference_shade(Surface s, SurfaceLitAttributes a, float original_opacity);
// Own PS2f610 reference-only local and post projection.
// requires: qcm_map_layers
// Exact role/AST/CFG authorities: own admissionb1030198/publication88a3050c.
// This reuses pure six-role/UV/weight/blend cuts, not another complete entry.
// Runtime writers/driverfast/pose/lightLUT/SamplerState/MRT remain Approximate.
// Bounded mode1-E correction: own PS2055..2071 uses CB3[30].y before
// subtract/weight/add1/previousE. The runtime writer and value are unknown.
// Policy reference_lighting_policy=1 separately authors finite CB30.x=1
// for local E and CB30.y=1 for mode1 E; neither is a recovered game value.
// reference_frame_policy=1 and reference_lighting_policy=1 are guarded by
// this master's projector and exactly replayed by its own private domain.
static const float qcm_2f610_reference_cb30_y = 1.0;


qcm_2f610_reference_carrier qcm_2f610_reference_carrier_make(qcm_map_layer surface, float opacity, SurfaceLitSide side) { qcm_2f610_reference_carrier result_struct = {surface, opacity, side}; return result_struct; }

bool qcm_2f610_reference_finite(float x) {
    return (asuint(x) & 0x7f800000u) != 0x7f800000u;
}
bool qcm_2f610_reference_finite3(float3 x) {
    return all((asuint(x) & ((uint3)(0x7f800000u))) != ((uint3)(0x7f800000u)));
}
bool qcm_2f610_reference_finite4(float4 x) {
    return all((asuint(x) & ((uint4)(0x7f800000u))) != ((uint4)(0x7f800000u)));
}
bool qcm_2f610_reference_finite_carrier(qcm_2f610_reference_carrier c) {
    return qcm_2f610_reference_finite3(c.surface.rgb)
        && qcm_2f610_reference_finite(c.surface.s)
        && qcm_2f610_reference_finite(c.surface.g)
        && all((asuint(c.surface.xy) & ((uint2)(0x7f800000u))) != ((uint2)(0x7f800000u)))
        && qcm_2f610_reference_finite(c.surface.o)
        && qcm_2f610_reference_finite3(c.surface.e)
        && qcm_2f610_reference_finite(c.opacity)
        && qcm_2f610_reference_finite3(c.side.rgb)
        && qcm_2f610_reference_finite(c.side.shape)
        && qcm_2f610_reference_finite(c.side.amount)
        && qcm_2f610_reference_finite(c.side.presence)
        && qcm_2f610_reference_finite(c.side.retro_gain);
}

qcm_2f610_reference_carrier qcm_2f610_reference_invalid() {
    return qcm_2f610_reference_carrier_make(
        qcm_map_layer_make(float3(1.0, 0.0, 1.0),0.04,0.5,((float2)(0.0)),1.0,((float3)(0.0))),
        1.0,SurfaceLitSide_make(((float3)(0.0)),0.0,0.0,0.0,0.0,true));
}

qcm_2f610_reference_carrier qcm_2f610_reference_local(qcm_map_layer surface, uint4 words, uint4 r87, uint4 r93, float original_opacity) {
    // Own1904..1964: ANY flags0x74000 opens original T78 and latentRGB.
    // All admitted actual flags16/17/18clear; material14 thickness is eager
    // but own whole-entry has no materialT77 producer, and all three final
    // projected lighting cuts have ready/MFP/shape/amount/retro exact0.
    // Keep latentRGB itself, not a hardcoded black surrogate.
    precise float3 rgb = ((float3)(0.0));
    if ((words.x & 0x74000u) != 0u) {
        precise float luminance = dot(surface.rgb,float3(0.2125999927520752, 0.7152000069618225, 0.0722000002861023));
        precise float3 normalized = ((float3)(1.0));
        if (luminance > 0.00000011899999918796311) {
            precise float reciprocal = 1.0 / luminance;
            normalized = saturate(reciprocal * surface.rgb);
        }
        precise float3 authored = qcm_map_layer_packed3(r93.y);
        rgb = authored + (normalized - authored) * qcm_map_layer_byte(r87.x,3u);
    }
    // Own1965..1969 reads EXECUTION word1.bit17, not material17.
    // Own raw classes require itclear. Keeping the expression preserves the
    // distinct recurrence and supplies a defensive shader bound below.
    precise float presence = select(qcm_map_layer_bit(words.y,17u), 1.0, 0.0);
    return qcm_2f610_reference_carrier_make(surface,original_opacity,
        SurfaceLitSide_make(rgb,0.0,0.0,presence,0.0,true));
}

qcm_2f610_reference_carrier qcm_2f610_reference_blend(qcm_2f610_reference_carrier previous, qcm_2f610_reference_carrier current, uint4 words, float weight) {
    // The shared surface fold uses unit preview emission gain. This program
    // supplies its separately declared cb30.y gain to the native mode1 E fold.
    qcm_map_layer projected_surface = qcm_map_layer_blend(previous.surface,current.surface,words.x,weight);
    precise float3 emission = projected_surface.e;
    if ((words.x & 3u) == 1u) {
        // Own1995/1996/2006: E weight is controlled by material bit9,
        // independently of material bit7's RGB weight. Own2057..2071:
        // y*currentE, then -1, then *Eweight, then +1, then *previousE.
        // Keep these ordered terms; do not assume native fast reassociation
        // or substitute EMPTY_MEDIA into the 25 static post-E consumers.
        precise float emissive_weight = select(qcm_map_layer_bit(words.x,9u), weight, 0.0);
        precise float3 scaled_current_emission = qcm_2f610_reference_cb30_y * current.surface.e;
        precise float3 shifted_emission = scaled_current_emission + ((float3)(-1.0));
        precise float3 weighted_emission = shifted_emission * emissive_weight;
        precise float3 emission_factor = weighted_emission + ((float3)(1.0));
        emission = emission_factor * previous.surface.e;
    }
    // Reconstruct the whole value; every non-E field is exactly the result
    // of the same pre-existing pure blend. No struct-member partial writes.
    qcm_map_layer surface = qcm_map_layer_make(projected_surface.rgb,projected_surface.s,
        projected_surface.g,projected_surface.xy,projected_surface.o,emission);
    precise float side_weight = weight * select(qcm_map_layer_bit(words.x,17u), 1.0, 0.0);
    precise float retro_weight = weight * select(qcm_map_layer_bit(words.x,18u), 1.0, 0.0);
    precise float3 rgb = previous.side.rgb;
    precise float shape = previous.side.shape;
    precise float amount = previous.side.amount;
    precise float retro = previous.side.retro_gain;
    precise float presence = previous.side.presence;
    uint aux = (words.x >> 2u) & 3u;
    if (aux == 0u) {
        shape = (current.side.shape - previous.side.shape) * side_weight + previous.side.shape;
        rgb = (current.side.rgb - previous.side.rgb) * side_weight + previous.side.rgb;
        amount = (current.side.amount - previous.side.amount) * side_weight + previous.side.amount;
        retro = (current.side.retro_gain - previous.side.retro_gain) * retro_weight + previous.side.retro_gain;
    } else if (aux == 1u || aux == 2u) {
        shape = (current.side.shape - previous.side.shape) * side_weight + previous.side.shape;
        rgb = current.side.rgb * side_weight + previous.side.rgb;
        amount = current.side.amount * side_weight + previous.side.amount;
        retro = current.side.retro_gain * retro_weight + previous.side.retro_gain;
    }
    if ((words.x & 3u) == 0u && qcm_map_layer_bit(words.x,7u)) {
        presence = (current.side.presence - previous.side.presence) * weight + previous.side.presence;
    }
    // Own opacity2264/2325 is carried from base, never lerped to later1.
    return qcm_2f610_reference_carrier_make(surface,previous.opacity,
        SurfaceLitSide_make(rgb,shape,amount,presence,retro,true));
}

float3 qcm_2f610_reference_post_emission(float3 local_emission, uint4 prefix) {
    if (qcm_map_layer_bit(prefix.z,3u)) {
        // Original seven media scenes use independent post-media rather
        // than loopE. Explicit finite EMPTY_MEDIA policy1 has t124sentinel16,
        // CB617/618=0, CB521factor1, authored RGBA0 plane, CB601alpha0,
        // CB537/553/569rows0. Own5b3c5fa8 visits every executed original
        // select arm and proves finite2693/2695/2697=(0,0,0), including nonPQ.
        // This constant is the proved table projection, NOT noT67/noWeather
        // dead-code reasoning; baseT67/T5 still sampled and required.
        return ((float3)(0.0));
    }
    // Original25 static sources retain true aggregate2315..2317E.
    return local_emission;
}

SurfaceLitAttributes qcm_2f610_reference_attributes(Surface s, qcm_2f610_reference_carrier c, uint4 prefix) {
    // Own bounded full-post/output bijections (25 static+7 media) preserve
    // RGB/S before metal/Cd/F0; no MFP/ready/back/scatter carrier is invented.
    precise float metal = saturate(c.surface.s + -0.10000000149011612) * 1.1111111640930176;
    precise float3 f0 = saturate(metal * c.surface.rgb
        + ((float3)(min(c.surface.s,0.10000000149011612))));
    precise float z = 1.0 - 0.6000000238418579 * dot(c.surface.xy,c.surface.xy);
    // Generic source pose/frame normalization is explicit reference policy,
    // not an assertion that CPU cross/normalize equals native QTangent/DAG.
    // Own original N*face/Tunchanged/Braw, backprefix12flip was audited;
    // all admitted prefix12clear. The generic association/normalization is
    // retained here as the declared preview source-frame approximation.
    precise float3 normal = qcm_map_layer_world_normal(s,c.surface.xy,z,1u,prefix);
    precise float3 emission = qcm_2f610_reference_post_emission(c.surface.e,prefix);
    // Angular true is own14080/14299/15234: F+(1-F)*p remains F at p0.
    // Attribute opacity1 is OPAQUE coverage, separate from carriedT67.A.
    return SurfaceLitAttributes_make(c.surface.rgb,c.surface.s,c.surface.g,normal,true,c.surface.o,emission,
        1.0,((float3)(0.0)),1.0,((float3)(0.0)),((float3)(0.0)),
        ((float3)(0.0)),((float4)(0.0)),float4(f0, 1.0),c.side);
}

float3 qcm_2f610_reference_shade(Surface s, SurfaceLitAttributes a, float original_opacity) {
    // Own11619..21 localE and14136/38/40 light+E,14521..29 direct,
    //15507..15 area all have the SAME carried rawO factor. Apply it ONCE
    // to authored reference HDR lighting+E before engine output conversion.
    // A.opacity remains opaque1; engine_shade does not implement this O.
    bool scene = (params.engine_material_flags & 2u) != 0u;
    return engine_shade(s,a,scene) * original_opacity;
}