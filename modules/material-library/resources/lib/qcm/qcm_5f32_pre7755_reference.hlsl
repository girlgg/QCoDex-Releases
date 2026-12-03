// Complete value records and forward-used function declarations.
struct qcm_5f32_pre7755_post_record {float3 cd;float3 f0;float3 lut_k;float energy;float3 transport;float roughness;float3 remapped_mfp;};
struct qcm_5f32_pre7755_split_record {float3 diffuse;float3 specular;};
bool qcm_5f32_pre7755_finite(float x);
bool qcm_5f32_pre7755_finite3(float3 x);
float qcm_5f32_pre7755_sat(float x);
float qcm_5f32_pre7755_bits(uint x);
float3 qcm_5f32_pre7755_sat3(float3 x);
float qcm_5f32_pre7755_half(uint x);
float qcm_5f32_pre7755_byte(uint x, uint shift);
float3 qcm_5f32_pre7755_unorm_rgb(uint x);
float3 qcm_5f32_pre7755_compressed_rgb(uint x);
float qcm_5f32_pre7755_sqrt_fit(float x);
float qcm_5f32_pre7755_sqrt_bits(float x);
float qcm_5f32_pre7755_reciprocal(float x);
float qcm_5f32_pre7755_pow5(float x);
float2 qcm_5f32_pre7755_rotate(float2 uv, float angle);
float2 qcm_5f32_pre7755_main_uv(float2 primary, qcm_5f32_layer_raw_record r, float clock);
float qcm_5f32_pre7755_env_angular(float r, float nv, float presence);
float qcm_5f32_pre7755_light_angular(float r, float nl, float nv, float nh, float vh, float presence);
float qcm_5f32_pre7755_specular(float r, float nv, float nl, float nh, float radius_over_distance);
qcm_5f32_pre7755_post_record qcm_5f32_pre7755_post_record_make(float3 cd, float3 f0, float3 lut_k, float energy, float3 transport, float roughness, float3 remapped_mfp);
qcm_5f32_pre7755_split_record qcm_5f32_pre7755_split_record_make(float3 diffuse, float3 specular);
float qcm_5f32_pre7755_pow_finite(float x, float e);
float3 qcm_5f32_pre7755_transport_power(float3 t, float cosine);
float qcm_5f32_pre7755_grazing(float x, float amount, float shape);
qcm_5f32_pre7755_post_record qcm_5f32_pre7755_post(qcm_5f32_layer_state c, uint4 prefix, float4 lut, float cone);
float qcm_5f32_pre7755_environment_control(qcm_5f32_pre7755_post_record p, qcm_5f32_layer_state c);
qcm_5f32_pre7755_split_record qcm_5f32_pre7755_environment(qcm_5f32_pre7755_post_record p, qcm_5f32_layer_state c, float nv, float3 ambient, float3 front, float3 back, float4 lut);
qcm_5f32_pre7755_split_record qcm_5f32_pre7755_direct(qcm_5f32_pre7755_post_record p, qcm_5f32_layer_state c, float nv, float nl, float nh, float vh, float3 incoming);
float qcm_5f32_pre7755_area_smooth(float nl, float extent);
qcm_5f32_pre7755_split_record qcm_5f32_pre7755_area(qcm_5f32_pre7755_post_record p, qcm_5f32_layer_state c, float nv, float nl, float nh, float vh, float radius, float distance, float3 incoming);
float3 qcm_5f32_pre7755_projection(float3 cd, qcm_5f32_pre7755_split_record light);
// requires: qcm_5f32_material_loop
// Pass-specific finite lighting/reference services; native local loop is shared.
bool qcm_5f32_pre7755_finite(float x) {return qcm_5f32_layer_finite(x);}
bool qcm_5f32_pre7755_finite3(float3 x) {return qcm_5f32_layer_finite3(x);}
float qcm_5f32_pre7755_sat(float x) {return qcm_5f32_layer_sat(x);}
float qcm_5f32_pre7755_bits(uint x) { return asfloat(x); }
float3 qcm_5f32_pre7755_sat3(float3 x) { return clamp(x, ((float3)(0.0)), ((float3)(1.0))); }
float qcm_5f32_pre7755_half(uint x) { return float2(f16tof32((x & 65535u) & 65535u), f16tof32((x & 65535u) >> 16u)).x; }
float qcm_5f32_pre7755_byte(uint x, uint shift) { return float((x >> shift) & 255u); }
float3 qcm_5f32_pre7755_unorm_rgb(uint x) {
    return float3(qcm_5f32_pre7755_byte(x, 0u), qcm_5f32_pre7755_byte(x, 8u), qcm_5f32_pre7755_byte(x, 16u)) * qcm_5f32_pre7755_bits(0x3b808081u);
}
float3 qcm_5f32_pre7755_compressed_rgb(uint x) {
    // Own %1221..1230: shifts precede half interpretation.
    return float3(qcm_5f32_pre7755_half((x << 4u) & 0x7ff0u), qcm_5f32_pre7755_half((x >> 7u) & 0x7ff0u), qcm_5f32_pre7755_half((x >> 22u) << 5u));
}
float qcm_5f32_pre7755_sqrt_fit(float x) {
    // Own %1377..1385, one inverse-root fit/Newton step then multiply x.
    precise float estimate = asfloat(1597463174 - (asint(x) >> 1));
    precise float product = estimate * x;
    precise float half_estimate = estimate * 0.5;
    return (1.5 - half_estimate * product) * product;
}
float qcm_5f32_pre7755_sqrt_bits(float x) {
    return asfloat((asint(x) >> 1) + 532487669);
}
float qcm_5f32_pre7755_reciprocal(float x) {
    return asfloat(2129859010u - asuint(x));
}
float qcm_5f32_pre7755_pow5(float x) {
    // Own %13513..13518/%13810..13816. Integer conversion endpoints use
    // DefinedIntegerConversionReference, rather than claiming DXIL poison.
    precise float multiply = float(asint(x)) * 5.0;
    precise float biased = multiply + qcm_5f32_pre7755_bits(0xcf7dfc4au);
    int integer = int(clamp(biased, -2147483648.0, 2147483520.0));
    return qcm_5f32_pre7755_sat(asfloat(integer));
}
float2 qcm_5f32_pre7755_rotate(float2 uv, float angle) {
    precise float sn = sin(angle); precise float cs = cos(angle);
    return float2(cs * uv.x - sn * uv.y, sn * uv.x + cs * uv.y);
}
float2 qcm_5f32_pre7755_main_uv(float2 primary, qcm_5f32_layer_raw_record r, float clock) {
    // Own all32 exec6/22/30 clear, real selected primary/secondary UV; atlas1/1 proven per full raw gate.
    precise float2 tile = float2(f16tof32((r.words[4].w) & 65535u), f16tof32((r.words[4].w) >> 16u));
    precise float2 centered = (primary - ((float2)(0.5))) * tile + ((float2)(0.5));
    precise float2 scale = float2(qcm_5f32_pre7755_half((r.words[0].z << 4u) & 0x7ff0u), qcm_5f32_pre7755_half((r.words[0].z >> 7u) & 0x7ff0u));
    precise float angle = qcm_5f32_pre7755_half((r.words[0].z >> 22u) << 5u) + frac(clock * float2(f16tof32((r.words[4].y) & 65535u), f16tof32((r.words[4].y) >> 16u)).y) * qcm_5f32_pre7755_bits(0x40c90fdbu);
    return qcm_5f32_pre7755_rotate(centered * scale, angle) + float2(f16tof32((r.words[0].w) & 65535u), f16tof32((r.words[0].w) >> 16u)) + frac(clock * float2(f16tof32((r.words[4].z) & 65535u), f16tof32((r.words[4].z) >> 16u)));
}
float qcm_5f32_pre7755_env_angular(float r, float nv, float presence) {
    precise float h = nv * 0.5 + 0.5; precise float rr = r * r;
    precise float root = qcm_5f32_pre7755_sqrt_bits(h);
    precise float coefficient = max(qcm_5f32_pre7755_bits(0x3f0ccccdu) - r * qcm_5f32_pre7755_bits(0x3e4ccccdu), 1.25 - r * qcm_5f32_pre7755_bits(0x3fcccccdu));
    precise float fitted = (min(rr * 4.0, 1.0) + root) * coefficient / (root + qcm_5f32_pre7755_bits(0x3ccccccdu)) * h;
    precise float power = (1.0 - qcm_5f32_pre7755_pow5(1.0 - nv)) * qcm_5f32_pre7755_bits(0x3f866666u);
    precise float initial = power + rr * qcm_5f32_pre7755_bits(0x3ec28f5cu) + (fitted - power) * r;
    return initial + (1.0 - initial) * presence;
}
float qcm_5f32_pre7755_light_angular(float r, float nl, float nv, float nh, float vh, float presence) {
    // Own direct %13794..13836 and area %14917..14959; each light gets
    // its own NL/NH/VH. Presence phi0 excludes only optional retro term.
    precise float rr = r * r;
    precise float coefficient = max(qcm_5f32_pre7755_bits(0x3f0ccccdu) - r * qcm_5f32_pre7755_bits(0x3e4ccccdu), 1.25 - r * qcm_5f32_pre7755_bits(0x3fcccccdu));
    precise float fitted = vh * vh * (min(rr * 4.0, 1.0) + abs(nh)) * coefficient / (abs(nh) + qcm_5f32_pre7755_bits(0x3ccccccdu));
    precise float power = (1.0 - qcm_5f32_pre7755_pow5(1.0 - nl)) * qcm_5f32_pre7755_bits(0x3f866666u) * (1.0 - qcm_5f32_pre7755_pow5(qcm_5f32_pre7755_bits(0x3f7fff58u) - abs(nv)));
    precise float initial = power + rr * qcm_5f32_pre7755_bits(0x3ec28f5cu) + (fitted - power) * r;
    return initial + (1.0 - initial) * presence;
}
float qcm_5f32_pre7755_specular(float r, float nv, float nl, float nh, float radius_over_distance) {
    precise float rough = max(r, 0.03); precise float rr = rough * rough; precise float alpha = rr * rr;
    precise float nh2 = nh * nh; precise float ndf = 1.0 - nh2 + nh2 * alpha;
    precise float smith = qcm_5f32_pre7755_sqrt_bits(nv * nv * (1.0 - alpha) + alpha) * abs(nl) + qcm_5f32_pre7755_sqrt_bits(nl * nl * (1.0 - alpha) + alpha) * nv;
    precise float native_distribution = alpha / max(2.0 * smith * ndf * ndf, qcm_5f32_pre7755_bits(0x00800000u));
    precise float power_multiply = float(asint(alpha)) * qcm_5f32_pre7755_bits(0x3f3fb98cu);
    precise float power_sum = power_multiply + qcm_5f32_pre7755_bits(0x4d7f13e2u);
    precise float broadened = asfloat(int(clamp(power_sum, -2147483648.0, 2147483520.0)));
    return native_distribution * broadened * qcm_5f32_pre7755_reciprocal(broadened + radius_over_distance * qcm_5f32_pre7755_bits(0x3ec074ebu));
}

// These service leaves name unavailable native frame/LUT/SamplerState/emitter
// writers. Own local material and lighting22-SET transport remain present.

qcm_5f32_pre7755_post_record qcm_5f32_pre7755_post_record_make(float3 cd, float3 f0, float3 lut_k, float energy, float3 transport, float roughness, float3 remapped_mfp) { qcm_5f32_pre7755_post_record result_struct = {cd, f0, lut_k, energy, transport, roughness, remapped_mfp}; return result_struct; }

qcm_5f32_pre7755_split_record qcm_5f32_pre7755_split_record_make(float3 diffuse, float3 specular) { qcm_5f32_pre7755_split_record result_struct = {diffuse, specular}; return result_struct; }
float qcm_5f32_pre7755_pow_finite(float x, float e) {
    // Positive native log2/exp2 order; explicit 0^0=1 and 0^e>0=0.
    if (x==0.0) {return select(e==0.0, 1.0, 0.0);}
    return max(exp2(log2(x)*e),0.0);
}
float3 qcm_5f32_pre7755_transport_power(float3 t, float cosine) {
    precise float exponent = 1.0/max(cosine,qcm_5f32_pre7755_bits(0x3a83126fu));
    return float3(qcm_5f32_pre7755_pow_finite(t.x,exponent), qcm_5f32_pre7755_pow_finite(t.y,exponent), qcm_5f32_pre7755_pow_finite(t.z,exponent));
}
float qcm_5f32_pre7755_grazing(float x, float amount, float shape) {
    // Own %13548..57/%14184..96/%15384..96: amount changes exponent,
    // shape multiplies; side RGB is a separate latent vector carrier.
    precise float exponent = 5.0-amount*4.0;
    precise float bias = amount*qcm_5f32_pre7755_bits(0x4f7dfc4au)+qcm_5f32_pre7755_bits(0xcf7dfc4au);
    precise float value = float(asint(1.0-x))*exponent+bias;
    return qcm_5f32_pre7755_sat(asfloat(int(clamp(value,-2147483648.0,2147483520.0))))*shape;
}
qcm_5f32_pre7755_post_record qcm_5f32_pre7755_post(qcm_5f32_layer_state c, uint4 prefix, float4 lut, float cone) {
    precise float metal = qcm_5f32_pre7755_sat(c.s-0.1)*qcm_5f32_pre7755_bits(0x3f8e38e4u);
    precise float3 cd = qcm_5f32_pre7755_sat3(qcm_5f32_pre7755_sat(1.0-metal)*c.rgb);
    precise float3 f0 = qcm_5f32_pre7755_sat3(metal*c.rgb+((float3)(min(c.s,0.1))));
    precise float3 remapped = c.mfp;
    if ((prefix.x&131072u)!=0u) {
        precise float maximum = max(cd.x,max(cd.y,cd.z));
        if (maximum>0.0) {remapped=cd*c.mfp*qcm_5f32_pre7755_reciprocal(maximum);}else{remapped=((float3)(0.0));}
    }
    // All14 word1 bit22 SET: original %3284..86 retain Ready transport;
    // the clear22 Burley branch is not used in this exactly gated domain.
    precise float rough0 = max(1.0-qcm_5f32_pre7755_sat(c.g),0.03);precise float squared = rough0*rough0;
    precise float corrected = max(squared*squared-cone,0.0);
    precise float roughness = 0.0;if (corrected>0.0) {roughness=exp2(log2(corrected)*0.25);}
    precise float3 k = f0*lut.x+((float3)(lut.y));precise float energy = 1.0-max(k.x,max(k.y,k.z));
    return qcm_5f32_pre7755_post_record_make(cd,f0,k,energy,c.transport,roughness,remapped);
}
float qcm_5f32_pre7755_environment_control(qcm_5f32_pre7755_post_record p, qcm_5f32_layer_state c) {
    // Own %13632..47. %8013 is F0.g, not roughness. SET22 computes
    // this control, but %13648 routes to13650 which does not consume it.
    precise float q = 1.0-qcm_5f32_pre7755_sat(1.0-p.roughness*c.opacity);
    precise float f = p.f0.y*qcm_5f32_pre7755_bits(0x40968520u)+qcm_5f32_pre7755_bits(0x3edb1bbdu);
    precise float luma = dot(p.remapped_mfp,float3(qcm_5f32_pre7755_bits(0x3e59b3d0u), qcm_5f32_pre7755_bits(0x3f371759u), qcm_5f32_pre7755_bits(0x3d93dd98u)));
    precise float z = max(qcm_5f32_pre7755_sat(q*f+luma),qcm_5f32_pre7755_bits(0x3cf5c28fu));precise float z2 = z*z;
    return 1.0-exp2(z2*z2*qcm_5f32_pre7755_bits(0xc0549a80u));
}
qcm_5f32_pre7755_split_record qcm_5f32_pre7755_environment(qcm_5f32_pre7755_post_record p, qcm_5f32_layer_state c, float nv, float3 ambient, float3 front, float3 back, float4 lut) {
    precise float angular = qcm_5f32_pre7755_env_angular(p.roughness,nv,c.presence);
    precise float retro = 0.0;
    if (c.retro>0.0) {retro=((nv*qcm_5f32_pre7755_bits(0x3f630ea2u)+qcm_5f32_pre7755_bits(0x3d090258u))*nv+qcm_5f32_pre7755_bits(0x3c98a28eu))*c.retro;}
    precise float grazing = qcm_5f32_pre7755_grazing(nv,c.amount,c.shape);precise float remaining = 1.0-grazing;
    precise float3 powered = qcm_5f32_pre7755_transport_power(p.transport,nv);
    precise float back_factor = p.energy*remaining;
    precise float3 opaque_back = (powered*back_factor-((float3)(1.0)))*c.opacity+((float3)(1.0));
    precise float3 mixed_ambient = ambient+(front-ambient)*c.amount;
    precise float3 side = mixed_ambient*grazing*c.side_rgb;
    precise float3 spec_ambient = ambient*p.lut_k*remaining+side;
    precise float reciprocal_sum = 1.0/(lut.x+lut.y)-1.0;
    precise float3 specular = (spec_ambient*(((float3)(1.0))+reciprocal_sum*p.f0)+c.emission)*c.opacity;
    precise float3 diffuse = front*(back_factor*c.opacity*(angular+retro));
    precise float computed_control = qcm_5f32_pre7755_environment_control(p,c);
    // Exact SET22 phi13665: back factor routes to S without computed gain.
    return qcm_5f32_pre7755_split_record_make(diffuse,specular+opaque_back*back*c.opacity);
}
qcm_5f32_pre7755_split_record qcm_5f32_pre7755_direct(qcm_5f32_pre7755_post_record p, qcm_5f32_layer_state c, float nv, float nl, float nh, float vh, float3 incoming) {
    // NoDirectionalRelocationReference names CB392.flag24=SET: original
    // %14135->%14029 mask=[1,0,1]. This unavailable frame writer is not
    // inferred from a material flag or from an absent ray/scene table.
    precise float front = qcm_5f32_pre7755_sat(nl);precise float back = qcm_5f32_pre7755_sat(-nl);
    precise float horizon = qcm_5f32_pre7755_sat(front*front*qcm_5f32_pre7755_reciprocal(1.0-c.ao))*front;
    precise float light_gloss = 1.0-p.roughness;precise float light_rough = 1.0-light_gloss;
    precise float angular = qcm_5f32_pre7755_light_angular(light_rough,nl,nv,nh,vh,c.presence);
    precise float grazing = qcm_5f32_pre7755_grazing(vh,c.amount,c.shape);precise float remaining = 1.0-grazing;
    precise float3 powered = qcm_5f32_pre7755_transport_power(p.transport,abs(nl));
    precise float3 fresnel = p.f0+(((float3)(1.0))-p.f0)*qcm_5f32_pre7755_pow5(1.0-abs(vh));
    precise float3 side = c.side_rgb*grazing;
    precise float3 diffuse = min((powered*back+((float3)(p.energy*horizon*remaining*angular)))*incoming,((float3)(32255.0)))*c.opacity;
    precise float3 specular = min((fresnel*qcm_5f32_pre7755_specular(light_rough,qcm_5f32_pre7755_sat(nv),nl,nh,0.0)*remaining+side)*horizon*incoming,((float3)(32255.0)))*c.opacity;
    return qcm_5f32_pre7755_split_record_make(diffuse,specular);
}
float qcm_5f32_pre7755_area_smooth(float nl, float extent) {
    if (nl>=extent) {return nl;}precise float numerator = max(nl,-extent)+extent;return numerator*numerator/(4.0*extent);
}
qcm_5f32_pre7755_split_record qcm_5f32_pre7755_area(qcm_5f32_pre7755_post_record p, qcm_5f32_layer_state c, float nv, float nl, float nh, float vh, float radius, float distance, float3 incoming) {
    // AxisRadiusEmitterReference retains own smooth integration and caps;
    // no native finite-segment emitter table or frame relocation is asserted.
    precise float extent = radius/distance;precise float front_smooth = qcm_5f32_pre7755_area_smooth(nl,extent);precise float back_smooth = qcm_5f32_pre7755_area_smooth(-nl,extent);
    precise float front = qcm_5f32_pre7755_sat(nl);precise float horizon = qcm_5f32_pre7755_sat(front*front*qcm_5f32_pre7755_reciprocal(1.0-c.ao));
    precise float geometry = extent*extent;precise float front_factor = geometry*front_smooth*horizon;
    precise float light_gloss = 1.0-p.roughness;precise float light_rough = 1.0-light_gloss;
    precise float angular = qcm_5f32_pre7755_light_angular(light_rough,nl,nv,nh,vh,c.presence);
    precise float grazing = qcm_5f32_pre7755_grazing(vh,c.amount,c.shape);precise float remaining = 1.0-grazing;
    precise float3 powered = qcm_5f32_pre7755_transport_power(p.transport,abs(nl));
    precise float cap = radius/(distance+radius);
    precise float3 diffuse_energy = min(powered*geometry*back_smooth+((float3)(p.energy*front_factor*remaining*angular)),((float3)(cap)));
    precise float3 fresnel = p.f0+(((float3)(1.0))-p.f0)*qcm_5f32_pre7755_pow5(1.0-abs(vh));
    precise float3 side = c.side_rgb*grazing;
    precise float3 combined = fresnel*remaining+side;
    precise float3 specular_energy = min((fresnel*qcm_5f32_pre7755_specular(light_rough,qcm_5f32_pre7755_sat(nv),nl,nh,extent)*remaining+side)*front_factor,qcm_5f32_pre7755_sat3(combined)*cap);
    return qcm_5f32_pre7755_split_record_make(min(diffuse_energy*incoming,((float3)(32255.0)))*c.opacity,min(specular_energy*incoming,((float3)(32255.0)))*c.opacity);
}
float3 qcm_5f32_pre7755_projection(float3 cd, qcm_5f32_pre7755_split_record light) {
    precise float3 root_cd = sqrt(max(cd, ((float3)(0.0))));
    precise float3 diffuse_rt1 = min(root_cd * light.diffuse, ((float3)(32255.0)));
    precise float3 specular_rt = min(light.specular, ((float3)(32255.0)));
    return specular_rt + diffuse_rt1 * root_cd;
}