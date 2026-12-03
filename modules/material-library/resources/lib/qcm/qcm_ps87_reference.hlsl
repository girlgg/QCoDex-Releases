// Complete value records and forward-used function declarations.
struct qcm_ps87_reference_carrier {
    qcm_map_layer surface;
    float3 ready_rgb;
    float thickness;
    float3 mfp;
    SurfaceLitSide side;
};
qcm_ps87_reference_carrier qcm_ps87_reference_carrier_make(qcm_map_layer surface, float3 ready_rgb, float thickness, float3 mfp, SurfaceLitSide side);
bool qcm_ps87_reference_finite(float x);
bool qcm_ps87_reference_finite3(float3 x);
bool qcm_ps87_reference_finite_carrier(qcm_ps87_reference_carrier c);
float qcm_ps87_reference_positive_pow(float x, float exponent);
qcm_ps87_reference_carrier qcm_ps87_reference_local(qcm_map_layer surface, uint4 words, uint4 r86, uint4 r87, uint4 r90, uint4 r93, float4 side_sample, float3 thin_sample);
qcm_ps87_reference_carrier qcm_ps87_reference_blend(qcm_ps87_reference_carrier previous, qcm_ps87_reference_carrier current, uint4 words, float weight);
SurfaceLitAttributes qcm_ps87_reference_attributes(Surface s, qcm_ps87_reference_carrier c, uint4 prefix);
SurfaceLitAttributes qcm_ps87_reference_invalid(Surface s);
float3 qcm_ps87_projection_burley(float3 diffuse, float3 mfp, float thickness);
SurfaceLitAttributes qcm_ps87_projection_attributes(Surface s, qcm_ps87_reference_carrier c, uint4 prefix);
float3 qcm_ps87_projection_shade(Surface s, SurfaceLitAttributes a, uint4 prefix);
// Own PS87fe9c6b full entry, first120/204, actual count1/2/3.
// requires: qcm_map_layers
// Own bounded AST cuts permit pure six-role helpers, not a donor entry/gate.
// No native runtime frame/light/LUT/fast-FP/SamplerState equivalence is claimed.


qcm_ps87_reference_carrier qcm_ps87_reference_carrier_make(qcm_map_layer surface, float3 ready_rgb, float thickness, float3 mfp, SurfaceLitSide side) { qcm_ps87_reference_carrier result_struct = {surface, ready_rgb, thickness, mfp, side}; return result_struct; }

bool qcm_ps87_reference_finite(float x) {
    return (asuint(x) & 0x7f800000u) != 0x7f800000u;
}
bool qcm_ps87_reference_finite3(float3 x) {
    return all((asuint(x) & ((uint3)(0x7f800000u))) != ((uint3)(0x7f800000u)));
}
bool qcm_ps87_reference_finite_carrier(qcm_ps87_reference_carrier c) {
    return qcm_ps87_reference_finite3(c.surface.rgb)
        && qcm_ps87_reference_finite(c.surface.s) && qcm_ps87_reference_finite(c.surface.g)
        && all((asuint(c.surface.xy) & ((uint2)(0x7f800000u))) != ((uint2)(0x7f800000u)))
        && qcm_ps87_reference_finite(c.surface.o) && qcm_ps87_reference_finite3(c.surface.e)
        && qcm_ps87_reference_finite3(c.ready_rgb) && qcm_ps87_reference_finite(c.thickness)
        && qcm_ps87_reference_finite3(c.mfp) && qcm_ps87_reference_finite3(c.side.rgb)
        && qcm_ps87_reference_finite(c.side.shape) && qcm_ps87_reference_finite(c.side.amount)
        && qcm_ps87_reference_finite(c.side.presence) && qcm_ps87_reference_finite(c.side.retro_gain);
}

float qcm_ps87_reference_positive_pow(float x, float exponent) {
    // Strict raw proof: finite positive exponent and Native UNORM RGB.
    // Zero endpoint is declared finite-reference0, not native fast log0.
    if (x == 0.0) { return 0.0; }
    return max(exp2(log2(x) * exponent), 0.0);
}

qcm_ps87_reference_carrier qcm_ps87_reference_local(qcm_map_layer surface, uint4 words, uint4 r86, uint4 r87, uint4 r90, uint4 r93, float4 side_sample, float3 thin_sample) {
    // Own %1567..1628 / complete original L2116..2180: ANY0x74000
    // opens T78 and latentRGB. Do not use shared flag17-only SideLocal.
    precise float3 side_rgb = ((float3)(0.0));
    precise float shape = 0.0;
    precise float amount = 0.0;
    precise float retro = 0.0;
    precise float thickness = 0.003921568859368563;
    precise float3 mfp = ((float3)(0.0));
    if ((words.x & 0x74000u) != 0u) {
        precise float red = select(qcm_map_layer_bit(words.x,24u), 1.0, side_sample.r);
        precise float blue = select(qcm_map_layer_bit(words.x,24u), 1.0, side_sample.b);
        if (qcm_map_layer_bit(words.x,16u)) {
            precise float3 selected = select(qcm_map_layer_bit(words.x,24u), side_sample.rgb, ((float3)(side_sample.g)));
            precise float scale = float((r86.z >> 16u) & 255u) * 0.007843137718737125;
            mfp = selected * scale;
        }
        if (qcm_map_layer_bit(words.x,14u)) {
            precise float scale = float2(f16tof32(((r87.z << 4u) & 32752u) & 65535u), f16tof32(((r87.z << 4u) & 32752u) >> 16u)).x;
            thickness = max(side_sample.a * scale,0.003921568859368563);
        }
        if (qcm_map_layer_bit(words.x,17u)) {
            amount = red * qcm_map_layer_byte(r86.z,3u);
            // Own execution21clear, retained in coupled raw classes.
            shape = float2(f16tof32((r90.w) & 65535u), f16tof32((r90.w) >> 16u)).x;
        }
        if (qcm_map_layer_bit(words.x,18u)) {
            retro = blue * float2(f16tof32(((r86.w >> 22u) << 5u) & 65535u), f16tof32(((r86.w >> 22u) << 5u) >> 16u)).x;
        }
        precise float luminance = dot(surface.rgb,float3(0.2125999927520752, 0.7152000069618225, 0.0722000002861023));
        precise float3 normalized = ((float3)(1.0));
        if (luminance > 0.00000011899999918796311) {
            precise float reciprocal = 1.0 / luminance;
            normalized = saturate(reciprocal * surface.rgb);
        }
        precise float3 authored = qcm_map_layer_packed3(r93.y);
        side_rgb = authored + (normalized - authored) * qcm_map_layer_byte(r87.x,3u);
    }
    // Own %1676..1688: execution word1, independent of material17.
    precise float presence = select(qcm_map_layer_bit(words.y,17u), 1.0, 0.0);
    precise float3 original_rgb = ((float3)(0.0));
    if (qcm_map_layer_bit(words.x,13u)) {
        precise float3 tint = float3(qcm_map_layer_byte(r87.x,0u), qcm_map_layer_byte(r87.x,1u), qcm_map_layer_byte(r87.x,2u));
        original_rgb = (tint * tint) * thin_sample;
    }
    // All admitted prefix22set: own %1633..1665 chooses actual thickness.
    // Retain native multiplication order thickness*exponent, then log(RGB).
    precise float exponent = float2(f16tof32(((r87.z >> 7u) & 32752u) & 65535u), f16tof32(((r87.z >> 7u) & 32752u) >> 16u)).x;
    precise float multiplied = thickness * exponent;
    precise float3 ready = float3(qcm_ps87_reference_positive_pow(original_rgb.r,multiplied), qcm_ps87_reference_positive_pow(original_rgb.g,multiplied), qcm_ps87_reference_positive_pow(original_rgb.b,multiplied));
    return qcm_ps87_reference_carrier_make(surface,ready,thickness,mfp,
        SurfaceLitSide_make(side_rgb,shape,amount,presence,retro,true));
}

qcm_ps87_reference_carrier qcm_ps87_reference_blend(qcm_ps87_reference_carrier previous, qcm_ps87_reference_carrier current, uint4 words, float weight) {
    // Own complete L2340..2700 with original loopphis: six-role recurrence
    // and the separate ready/thickness/MFP/side/retro/presence carriers.
    // Never reduce later coefficients to a base-only carrier.
    uint flags = words.x;
    qcm_map_layer surface = qcm_map_layer_blend(previous.surface,current.surface,flags,weight);
    precise float ready_weight = select(qcm_map_layer_bit(flags,13u), weight, 0.0);
    precise float thickness_weight = select(qcm_map_layer_bit(flags,14u), weight, 0.0);
    precise float mfp_weight = select(qcm_map_layer_bit(flags,16u), weight, 0.0);
    precise float side_weight = select(qcm_map_layer_bit(flags,17u), weight, 0.0);
    precise float retro_weight = select(qcm_map_layer_bit(flags,18u), weight, 0.0);
    precise float3 ready = previous.ready_rgb;
    precise float thickness = previous.thickness;
    precise float3 mfp = previous.mfp;
    precise float3 rgb = previous.side.rgb;
    precise float shape = previous.side.shape;
    precise float amount = previous.side.amount;
    precise float retro = previous.side.retro_gain;
    precise float presence = previous.side.presence;
    uint aux = (flags >> 2u) & 3u;
    if (aux == 0u) {
        ready = (current.ready_rgb - previous.ready_rgb) * ready_weight + previous.ready_rgb;
        thickness = (current.thickness - previous.thickness) * thickness_weight + previous.thickness;
        mfp = (current.mfp - previous.mfp) * mfp_weight + previous.mfp;
        rgb = (current.side.rgb - previous.side.rgb) * side_weight + previous.side.rgb;
        shape = (current.side.shape - previous.side.shape) * side_weight + previous.side.shape;
        amount = (current.side.amount - previous.side.amount) * side_weight + previous.side.amount;
        retro = (current.side.retro_gain - previous.side.retro_gain) * retro_weight + previous.side.retro_gain;
    } else if (aux == 1u || aux == 2u) {
        ready = (current.ready_rgb * previous.ready_rgb - previous.ready_rgb) * ready_weight + previous.ready_rgb;
        thickness = current.thickness * thickness_weight + previous.thickness;
        mfp = current.mfp * mfp_weight + previous.mfp;
        rgb = current.side.rgb * side_weight + previous.side.rgb;
        shape = (current.side.shape - previous.side.shape) * side_weight + previous.side.shape;
        amount = current.side.amount * side_weight + previous.side.amount;
        retro = current.side.retro_gain * retro_weight + previous.side.retro_gain;
    }
    if ((flags & 3u) == 0u && qcm_map_layer_bit(flags,7u)) {
        presence = (current.side.presence - previous.side.presence) * weight + previous.side.presence;
    }
    return qcm_ps87_reference_carrier_make(surface,ready,thickness,mfp,
        SurfaceLitSide_make(rgb,shape,amount,presence,retro,true));
}

SurfaceLitAttributes qcm_ps87_reference_attributes(Surface s, qcm_ps87_reference_carrier c, uint4 prefix) {
    // Own L3953..4005: compose RGB/S first, then original metal/Cd/F0 and
    // optional max-Cd bit-reciprocal MFP remap. Do not use ordinal0 MFP.
    precise float metal = saturate(c.surface.s + -0.10000000149011612) * 1.1111111640930176;
    precise float3 diffuse = saturate(saturate(1.0 - metal) * c.surface.rgb);
    precise float3 f0 = saturate(metal * c.surface.rgb + ((float3)(min(c.surface.s,0.10000000149011612))));
    precise float3 mfp = c.mfp;
    if (qcm_map_layer_bit(prefix.x,17u)) {
        precise float peak = max(diffuse.r,max(diffuse.g,diffuse.b));
        precise float reciprocal = 0.0;
        if (peak > 0.0) { reciprocal = asfloat(2129859010 - asint(peak)); }
        mfp = (diffuse * c.mfp) * reciprocal;
    }
    precise float z = 1.0 - 0.6000000238418579 * dot(c.surface.xy,c.surface.xy);
    precise float3 normal = qcm_map_layer_world_normal(s,c.surface.xy,z,1u,prefix);
    // Own env13776/direct14083/area15206 angular baseline survives p0.
    // Prefix22set also enters its MFP rough response even material16clear:
    // own area15344..15454, direct equivalent and environment equivalent.
    // Existing engine analytic response approximates unknown native LUT,
    // light/area/shadow coefficients. NoScreen does not remove this carrier.
    // RGBF0.w1 selects native metal multiply rather than old scalar division.
    return SurfaceLitAttributes_make(c.surface.rgb,c.surface.s,c.surface.g,normal,true,c.surface.o,c.surface.e,
        1.0,((float3)(0.0)),1.0,((float3)(0.0)),c.ready_rgb,
        ((float3)(0.0)),float4(mfp, 1.0),float4(f0, 1.0),c.side);
}

SurfaceLitAttributes qcm_ps87_reference_invalid(Surface s) {
    return SurfaceLitAttributes_make(float3(1.0, 0.0, 1.0),0.04,0.5,s.world_normal, true,
        1.0,((float3)(0.0)),1.0,((float3)(0.0)),1.0,((float3)(0.0)),
        ((float3)(0.0)),((float3)(0.0)),((float4)(0.0)),((float4)(0.0)),surface_lit_side_defaults());
}

// Prefix transport and backward environment response share this mother.
float3 qcm_ps87_projection_burley(float3 diffuse, float3 mfp, float thickness) {
    // Own3236..3279: preserve two multiplies d2/d4 and exponent operands.
    precise float3 d = diffuse+((float3)(asfloat(0xbea8f5c3u)));
    precise float3 d2 = d*d;
    precise float3 d4 = d2*d2;
    precise float3 numerator = d4*100.0+((float3)(3.5));
    precise float3 denominator = max(mfp,((float3)(asfloat(0x38800000u))));
    precise float3 ratio = numerator/denominator;
    precise float3 short_argument = ratio*(thickness*asfloat(0xbfb8aa3bu));
    precise float3 short_term = exp2(short_argument)*0.25;
    precise float3 long_argument = ratio*(thickness*asfloat(0xbef6384fu));
    precise float3 long_term = exp2(long_argument)*0.75;
    return long_term+short_term;
}

SurfaceLitAttributes qcm_ps87_projection_attributes(Surface s, qcm_ps87_reference_carrier c, uint4 prefix) {
    if (qcm_map_layer_bit(prefix.y,22u)) {
        // Ready and its live MFP response match the already sealed own cut.
        return qcm_ps87_reference_attributes(s,c,prefix);
    }
    // Own clear22 source retains real T78A/RGB. Its material13 is clear,
    // so an unselected zero-ready reference is not native log0 equivalence.
    precise float metal = saturate(c.surface.s+asfloat(0xbdcccccdu))*asfloat(0x3f8e38e4u);
    precise float3 diffuse = saturate(saturate(1.0-metal)*c.surface.rgb);
    precise float3 f0 = saturate(metal*c.surface.rgb+((float3)(min(c.surface.s,asfloat(0x3dcccccdu)))));
    // The native post-layer Cd remap uses the current prefix, independently
    // of the transport encoding. Native bit reciprocal handles the zero peak.
    precise float3 mfp = c.mfp;
    if (qcm_map_layer_bit(prefix.x,17u)) {
        precise float peak = max(diffuse.r,max(diffuse.g,diffuse.b));
        precise float reciprocal = 0.0;
        if (peak>0.0) {reciprocal=asfloat(2129859010-asint(peak));}
        mfp=(diffuse*c.mfp)*reciprocal;
    }
    precise float3 burley = qcm_ps87_projection_burley(diffuse,mfp,c.thickness);
    precise float z = 1.0-0.6000000238418579*dot(c.surface.xy,c.surface.xy);
    precise float3 normal = qcm_map_layer_world_normal(s,c.surface.xy,z,1u,prefix);
    if (!qcm_ps87_reference_finite3(burley)) {return qcm_ps87_reference_invalid(s);}
    // Own direct14029/14302 and area15480 consume literal BurleyRGB with
    // no extra Cd/F0 factor. Engine analytic direct_back is a declared light
    // approximation; native env/area/LUT coefficients remain unknown.
    // NoScreen does not remove this living carrier. Never use MFP-w1 here.
    return SurfaceLitAttributes_make(c.surface.rgb,c.surface.s,c.surface.g,normal,true,c.surface.o,c.surface.e,
        1.0,((float3)(0.0)),1.0,((float3)(0.0)),((float3)(0.0)),
        burley,((float4)(0.0)),float4(f0, 1.0),c.side);
}

// Own clear22 IBL fix. Native %13837..13915 multiplies Burley RGB by
// LUT energy and an independent incoming-back RGB. It is not dead under
// NoScreen. The exact neutral opaque/Side-amount0 cut gives T*E*incoming.
// E_native=1-max(LUT.z*RGBF0+LUT.w), H55/S69 sampleLevel0. This private
// preview declares E_reference=1-max(actual RGBF0), not native LUT equality.
// SH(-normal)*frame.environment.y explicitly replaces native backward
// spatial/volume/cloud illumination and CB30 exposure. No extra Cd or AO
// factor is manufactured; native source visibility remains unparsed.
float3 qcm_ps87_projection_shade(Surface s, SurfaceLitAttributes a, uint4 prefix) {
    // One shared analytic direct/area/front-environment evaluation only.
    // It does not read direct_back_transmission in its environment branch.
    precise float3 shaded = engine_shade(s,a,false);
    if (qcm_map_layer_bit(prefix.y,22u)||frame.environment.y<=0.0) {return shaded;}
    // This is the exact opaque clear22 single-layer carrier, not a scene
    // composite. Reject misuse rather than divide by Cd/F0/AO endpoints.
    if (a.opacity!=1.0||a.coverage!=1.0||a.side.amount!=0.0
        ||any(a.transmittance!=((float3)(0.0)))
        ||any(a.scatter_transmittance!=((float3)(0.0)))
        ||any(a.thin_back_transmission!=((float3)(0.0)))
        ||a.mfp_back_lobe.w!=0.0||a.f0_override.w!=1.0) {
        return float3(1.0, 0.0, 1.0);
    }
    precise float3 f0 = surface_lit_f0(a);
    precise float energy = 1.0-max(f0.r,max(f0.g,f0.b));
    precise float3 n = normalize(a.normal);
    precise float3 incoming_back = sh_irradiance(-n);
    precise float3 transmitted = a.direct_back_transmission*energy;
    precise float3 back_environment = transmitted*incoming_back;
    // O=1 and sideAmount=0 were proved in the own source-carrier cut.
    // Coverage/transmission are not reused as environment composition.
    // This adds only the missing backward environment term, in HDR before
    // selection highlight/tone mapping. Existing direct/area are not added
    // again, and shared scatter/thin channels remain zero.
    return shaded+back_environment*frame.environment.y;
}