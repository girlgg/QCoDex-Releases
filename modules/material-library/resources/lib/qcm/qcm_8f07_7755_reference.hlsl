// Complete value records and forward-used function declarations.
struct qcm_8f07_7755_reference_carrier {
    qcm_map_layer surface;
    float3 mfp;
    float3 ready;
    float thickness;
    float opacity;
    SurfaceLitSide side;
    bool valid;
};
qcm_8f07_7755_reference_carrier qcm_8f07_7755_reference_carrier_make(qcm_map_layer surface, float3 mfp, float3 ready, float thickness, float opacity, SurfaceLitSide side, bool valid);
bool qcm_8f07_7755_reference_finite(float x);
bool qcm_8f07_7755_reference_finite3(float3 x);
bool qcm_8f07_7755_reference_finite4(float4 x);
qcm_8f07_7755_reference_carrier qcm_8f07_7755_reference_invalid();
bool qcm_8f07_7755_reference_carrier_finite(qcm_8f07_7755_reference_carrier c);
float qcm_8f07_7755_reference_pow(float x, float exponent);
float3 qcm_8f07_7755_reference_pow3(float3 x, float exponent);
qcm_8f07_7755_reference_carrier qcm_8f07_7755_reference_local(qcm_map_layer surface, uint4 words, uint4 prefix, uint4 r86, uint4 r87, uint4 r90, uint4 r93, float4 sampled_ready, float4 sampled_side, float opacity);
qcm_8f07_7755_reference_carrier qcm_8f07_7755_reference_blend(qcm_8f07_7755_reference_carrier previous, qcm_8f07_7755_reference_carrier current, uint4 words, float weight);
float3 qcm_8f07_7755_reference_diffuse(qcm_8f07_7755_reference_carrier c);
float3 qcm_8f07_7755_reference_f0(qcm_8f07_7755_reference_carrier c);
qcm_8f07_7755_reference_carrier qcm_8f07_7755_reference_post(qcm_8f07_7755_reference_carrier c, uint4 prefix);
float qcm_8f07_7755_reference_filtered_g(float g, float3 geometric, float3 coarse_dx, float3 coarse_dy, float pixel_scale);
SurfaceLitAttributes qcm_8f07_7755_reference_attributes(Surface s, qcm_8f07_7755_reference_carrier c, uint4 prefix);
float3 qcm_8f07_7755_reference_visibility(Surface s, SurfaceLitAttributes a, qcm_8f07_7755_reference_carrier c, uint4 prefix);
float qcm_8f07_7755_reference_loss(float3 visibility, qcm_8f07_7755_reference_carrier c, uint4 prefix);
float3 qcm_8f07_7755_reference_shade(Surface s, SurfaceLitAttributes a, float opacity);
// requires: qcm_map_layers
// Native weighted visibility with a companion depth pass.
// NoScreen/NoOverlay/NoFrame flags0/NoFog/time0/neutralE/analyticEnergy/preview
// lights/default repeat-linear are authored preview inputs, not native frame equality.

qcm_8f07_7755_reference_carrier qcm_8f07_7755_reference_carrier_make(qcm_map_layer surface, float3 mfp, float3 ready, float thickness, float opacity, SurfaceLitSide side, bool valid) { qcm_8f07_7755_reference_carrier result_struct = {surface, mfp, ready, thickness, opacity, side, valid}; return result_struct; }
bool qcm_8f07_7755_reference_finite(float x) {
    return x == x && abs(x) <= 3.402823466e+38;
}
bool qcm_8f07_7755_reference_finite3(float3 x) {
    return all(x == x) && all(abs(x) <= ((float3)(3.402823466e+38)));
}
bool qcm_8f07_7755_reference_finite4(float4 x) {
    return all(x == x) && all(abs(x) <= ((float4)(3.402823466e+38)));
}
qcm_8f07_7755_reference_carrier qcm_8f07_7755_reference_invalid() {
    return qcm_8f07_7755_reference_carrier_make(
        qcm_map_layer_make(float3(1.0, 0.0, 1.0),0.04,0.5,((float2)(0.0)),1.0,((float3)(0.0))),
        ((float3)(0.0)),((float3)(0.0)),0.0,0.0,
        SurfaceLitSide_make(((float3)(0.0)),0.0,0.0,0.0,0.0,true),false);
}
bool qcm_8f07_7755_reference_carrier_finite(qcm_8f07_7755_reference_carrier c) {
    return qcm_8f07_7755_reference_finite3(c.surface.rgb)
        && qcm_8f07_7755_reference_finite(c.surface.s)
        && qcm_8f07_7755_reference_finite(c.surface.g)
        && all(c.surface.xy==c.surface.xy)
        && all(abs(c.surface.xy)<=((float2)(3.402823466e+38)))
        && qcm_8f07_7755_reference_finite(c.surface.o)
        && qcm_8f07_7755_reference_finite3(c.surface.e)
        && qcm_8f07_7755_reference_finite3(c.mfp)
        && qcm_8f07_7755_reference_finite3(c.ready)
        && qcm_8f07_7755_reference_finite(c.thickness)
        && qcm_8f07_7755_reference_finite(c.opacity)
        && qcm_8f07_7755_reference_finite3(c.side.rgb)
        && qcm_8f07_7755_reference_finite(c.side.shape)
        && qcm_8f07_7755_reference_finite(c.side.amount)
        && qcm_8f07_7755_reference_finite(c.side.presence)
        && qcm_8f07_7755_reference_finite(c.side.retro_gain);
}
float qcm_8f07_7755_reference_pow(float x, float exponent) {
    // Explicit finite endpoints; native fast log/exp reassociation is unknown.
    if (x==0.0) {return select(exponent>0.0, 0.0, 1.0);}
    return max(exp2(log2(x)*exponent),0.0);
}
float3 qcm_8f07_7755_reference_pow3(float3 x, float exponent) {
    return float3(qcm_8f07_7755_reference_pow(x.x,exponent), qcm_8f07_7755_reference_pow(x.y,exponent), qcm_8f07_7755_reference_pow(x.z,exponent));
}


qcm_8f07_7755_reference_carrier qcm_8f07_7755_reference_local(qcm_map_layer surface, uint4 words, uint4 prefix, uint4 r86, uint4 r87, uint4 r90, uint4 r93, float4 sampled_ready, float4 sampled_side, float opacity) {
    precise float3 packed = qcm_map_layer_packed3(r87.z);
    precise float thickness = 0.003921568859368563;
    if (qcm_map_layer_bit(words.x,14u)) {thickness=max(sampled_side.a*packed.x,thickness);}
    precise float3 mfp = ((float3)(0.0));
    if (qcm_map_layer_bit(words.x,16u)) {
        precise float3 sample_rgb = select(qcm_map_layer_bit(words.x,24u), sampled_side.rgb, ((float3)(sampled_side.g)));
        mfp=sample_rgb*(qcm_map_layer_byte(r86.z,2u)*2.0);
    }
    precise float3 ready = ((float3)(0.0));
    if (qcm_map_layer_bit(words.x,13u)) {
        precise float3 scale = float3(qcm_map_layer_byte(r87.x,0u), qcm_map_layer_byte(r87.x,1u), qcm_map_layer_byte(r87.x,2u));
        precise float3 original_ready = scale*scale*sampled_ready.rgb;
        precise float exponent = select(qcm_map_layer_bit(prefix.y,22u), thickness, 1.0)*packed.y;
        ready=qcm_8f07_7755_reference_pow3(original_ready,exponent);
    }
    SurfaceLitSide native_side = qcm_map_layer_side_local(surface.rgb,words,r86,r87,r90,r93,sampled_side,0u);
    SurfaceLitSide side = SurfaceLitSide_make(native_side.rgb,native_side.shape,native_side.amount,
        native_side.presence,native_side.retro_gain,true);
    return qcm_8f07_7755_reference_carrier_make(surface,mfp,ready,thickness,opacity,side,true);
}
qcm_8f07_7755_reference_carrier qcm_8f07_7755_reference_blend(qcm_8f07_7755_reference_carrier previous, qcm_8f07_7755_reference_carrier current, uint4 words, float weight) {
    qcm_map_layer surface = qcm_map_layer_blend(previous.surface,current.surface,words.x,weight);
    precise float ready_weight = select(qcm_map_layer_bit(words.x,13u), weight, 0.0);
    precise float thickness_weight = select(qcm_map_layer_bit(words.x,14u), weight, 0.0);
    precise float mfp_weight = select(qcm_map_layer_bit(words.x,16u), weight, 0.0);
    precise float3 ready = previous.ready;
    precise float thickness = previous.thickness;
    precise float3 mfp = previous.mfp;
    uint aux = (words.x>>2u)&3u;
    if (aux==0u) {
        ready=previous.ready+(current.ready-previous.ready)*ready_weight;
        thickness=previous.thickness+(current.thickness-previous.thickness)*thickness_weight;
        mfp=previous.mfp+(current.mfp-previous.mfp)*mfp_weight;
    } else if (aux==1u||aux==2u) {
        // Own1923..1942: ready multiplicative, thickness/MFP additive aux2.
        ready=previous.ready+(current.ready*previous.ready-previous.ready)*ready_weight;
        thickness=previous.thickness+current.thickness*thickness_weight;
        mfp=previous.mfp+current.mfp*mfp_weight;
    }
    SurfaceLitSide native_side = qcm_map_layer_side_blend(previous.side,current.side,words,weight,0u);
    SurfaceLitSide side = SurfaceLitSide_make(native_side.rgb,native_side.shape,native_side.amount,
        native_side.presence,native_side.retro_gain,true);
    return qcm_8f07_7755_reference_carrier_make(surface,mfp,ready,thickness,previous.opacity,
        side,previous.valid&&current.valid);
}
float3 qcm_8f07_7755_reference_diffuse(qcm_8f07_7755_reference_carrier c) {
    precise float metal = saturate(c.surface.s-0.10000000149011612)*1.1111111640930176;
    return saturate(saturate(1.0-metal)*c.surface.rgb);
}
float3 qcm_8f07_7755_reference_f0(qcm_8f07_7755_reference_carrier c) {
    precise float metal = saturate(c.surface.s-0.10000000149011612)*1.1111111640930176;
    return saturate(metal*c.surface.rgb+((float3)(min(c.surface.s,0.10000000149011612))));
}
qcm_8f07_7755_reference_carrier qcm_8f07_7755_reference_post(qcm_8f07_7755_reference_carrier c, uint4 prefix) {
    precise float3 diffuse = qcm_8f07_7755_reference_diffuse(c);
    precise float3 mfp = c.mfp;
    if (qcm_map_layer_bit(prefix.x,17u)) {
        precise float highest = max(diffuse.x,max(diffuse.y,diffuse.z));
        precise float reciprocal = 0.0;
        if (highest>0.0) {reciprocal=asfloat(2129859010-asint(highest));}
        // Own3130..3135: preserve ordered multiply then bit reciprocal.
        mfp=(diffuse*mfp)*reciprocal;
    }
    precise float3 ready = c.ready;
    if (!qcm_map_layer_bit(prefix.y,22u)) {
        // Own3144..3187: clear22 Burley survives NoScreen, not a dead frame lane.
        precise float3 shifted = diffuse-((float3)(0.33000001311302185));
        precise float3 square = shifted*shifted;
        precise float3 q = (100.0*(square*square)+((float3)(3.5)))/max(mfp,((float3)(0.00006103515625)));
        ready=0.75*exp2(q*(c.thickness*-0.4808983504772186))
            +0.25*exp2(q*(c.thickness*-1.4426950216293335));
    }
    return qcm_8f07_7755_reference_carrier_make(c.surface,mfp,ready,c.thickness,c.opacity,c.side,c.valid);
}
float qcm_8f07_7755_reference_filtered_g(float g, float3 geometric, float3 coarse_dx, float3 coarse_dy, float pixel_scale) {
    // Own final roughness filter; fixed pixelScale0 is an explicit frame leaf.
    precise float3 delta = (abs(coarse_dy)+abs(coarse_dx))*(pixel_scale*0.3535533845424652);
    precise float cosine = dot(normalize(geometric+delta),geometric);
    precise float rough = max(1.0-g,0.029999999329447746);
    precise float alpha = rough*rough;
    precise float variance = max(alpha*alpha-(cosine-1.0)*0.013571701943874359,0.0);
    precise float filtered = 0.0;
    if (variance>0.0) {filtered=exp2(log2(variance)*0.25);}
    return 1.0-filtered;
}
SurfaceLitAttributes qcm_8f07_7755_reference_attributes(Surface s, qcm_8f07_7755_reference_carrier c, uint4 prefix) {
    precise float z = 1.0-0.6000000238418579*dot(c.surface.xy,c.surface.xy);
    precise float3 normal = qcm_map_layer_world_normal(s,c.surface.xy,z,1u,prefix);
    return SurfaceLitAttributes_make(c.surface.rgb,c.surface.s,c.surface.g,normal,true,c.surface.o,c.surface.e,
        1.0,((float3)(0.0)),1.0,((float3)(0.0)),((float3)(0.0)),((float3)(0.0)),
        ((float4)(0.0)),float4(qcm_8f07_7755_reference_f0(c), 1.0),c.side);
}
float3 qcm_8f07_7755_reference_visibility(Surface s, SurfaceLitAttributes a, qcm_8f07_7755_reference_carrier c, uint4 prefix) {
    precise float3 ready_angular = c.ready;
    if (qcm_map_layer_bit(prefix.y,22u)) {
        precise float no_v = dot(normalize(a.normal),s.view_dir);
        ready_angular=qcm_8f07_7755_reference_pow3(c.ready,1.0/max(no_v,0.0010000000474974513));
    }
    precise float3 f0 = qcm_8f07_7755_reference_f0(c);
    precise float energy = 1.0-max(f0.x,max(f0.y,f0.z));
    return ((float3)(1.0))+(ready_angular*energy-((float3)(1.0)))*c.opacity;
}
float qcm_8f07_7755_reference_loss(float3 visibility, qcm_8f07_7755_reference_carrier c, uint4 prefix) {
    // Own19489..19500: visibility includes baseO; apply baseO again, then
    // average all RGB lanes before the original scalar factor and 1-minus.
    precise float3 transmission = ((float3)(1.0))+(visibility-((float3)(1.0)))*c.opacity;
    precise float factor = 1.0;
    if (qcm_map_layer_bit(prefix.y,22u)) {
        // Own13943..13975. filtered_g stores 1-originalFilteredRoughness.
        precise float roughness = 1.0-c.surface.g;
        precise float3 f0 = qcm_8f07_7755_reference_f0(c);
        precise float3 diffuse = qcm_8f07_7755_reference_diffuse(c);
        precise float brightness = dot(diffuse,float3(0.2125999927520752, 0.7152000069618225, 0.0722000002861023));
        precise float shape = (1.0-saturate(1.0-roughness*c.opacity))
            *(f0.y*4.7037506103515625+0.427946001291275);
        precise float t = max(saturate(shape+brightness),0.029999999329447746);
        precise float squared = t*t;
        // Own13958 then13968 retain both original float subtractions.
        precise float complement = 1.0-exp2((squared*squared)*(-3.321929931640625));
        factor=1.0-complement;
    }
    return 1.0-dot(transmission,((float3)(0.3333333432674408)))*factor;
}
float3 qcm_8f07_7755_reference_shade(Surface s, SurfaceLitAttributes a, float opacity) {
    bool scene = (params.engine_material_flags&2u)!=0u;
    return min(engine_shade(s,a,scene)*opacity,((float3)(32255.0)));
}