// Complete value records and forward-used function declarations.
struct qcm_5f32_post_record {
    float3 cd; float3 f0; float3 lut_k; float energy;
    float3 transport; float roughness; float3 remapped_mfp;
};
struct qcm_5f32_split_record { float3 diffuse; float3 specular; };
qcm_5f32_post_record qcm_5f32_post_record_make(float3 cd, float3 f0, float3 lut_k, float energy, float3 transport, float roughness, float3 remapped_mfp);
qcm_5f32_split_record qcm_5f32_split_record_make(float3 diffuse, float3 specular);
float qcm_5f32_bits(uint x);
float qcm_5f32_sat(float x);
float3 qcm_5f32_sat3(float3 x);
float qcm_5f32_half(uint x);
float qcm_5f32_byte(uint x, uint shift);
float3 qcm_5f32_unorm_rgb(uint x);
float3 qcm_5f32_compressed_rgb(uint x);
float qcm_5f32_sqrt_fit(float x);
float qcm_5f32_sqrt_bits(float x);
float qcm_5f32_reciprocal(float x);
float qcm_5f32_pow5(float x);
float2 qcm_5f32_rotate(float2 uv, float angle);
float2 qcm_5f32_pre_vertex_uv(float2 primary, uint4 words);
float2 qcm_5f32_main_uv(float2 primary, qcm_5f32_layer_raw_record r, float clock);
float2 qcm_5f32_pre_pixel_uv(float2 pre_vertex, qcm_5f32_layer_raw_record r, float clock);
float qcm_5f32_fade(uint4 prefix, float4 coordinates);
qcm_5f32_post_record qcm_5f32_post(qcm_5f32_layer_state c, uint4 prefix, float4 lut, float cone);
float qcm_5f32_env_angular(float r, float nv, float amount);
float qcm_5f32_light_angular(float r, float nl, float nv, float nh, float vh, float amount);
float qcm_5f32_specular(float r, float nv, float nl, float nh, float radius_over_distance);
qcm_5f32_split_record qcm_5f32_environment(qcm_5f32_post_record p, qcm_5f32_layer_state c, float nv, float3 incoming_front, float3 incoming_back, float3 incoming_specular);
qcm_5f32_split_record qcm_5f32_direct(qcm_5f32_post_record p, qcm_5f32_layer_state c, float nv, float nl, float nh, float vh, float3 incoming);
float qcm_5f32_area_smooth(float nl, float extent);
qcm_5f32_split_record qcm_5f32_area(qcm_5f32_post_record p, qcm_5f32_layer_state c, float nv, float nl, float nh, float vh, float radius, float distance, float3 incoming);
float3 qcm_5f32_projection(float3 cd, qcm_5f32_split_record light);
float qcm_5f32_coverage_value(float red, float width, float fade);
// requires: qcm_5f32_material_loop
// Paired28975 coverage and lighting preview retain independent pass semantics.

qcm_5f32_post_record qcm_5f32_post_record_make(float3 cd, float3 f0, float3 lut_k, float energy, float3 transport, float roughness, float3 remapped_mfp) { qcm_5f32_post_record result_struct = {cd, f0, lut_k, energy, transport, roughness, remapped_mfp}; return result_struct; }

qcm_5f32_split_record qcm_5f32_split_record_make(float3 diffuse, float3 specular) { qcm_5f32_split_record result_struct = {diffuse, specular}; return result_struct; }
float qcm_5f32_bits(uint x) { return asfloat(x); }
float qcm_5f32_sat(float x) { return clamp(x, 0.0, 1.0); }
float3 qcm_5f32_sat3(float3 x) { return clamp(x, ((float3)(0.0)), ((float3)(1.0))); }
float qcm_5f32_half(uint x) { return float2(f16tof32((x & 65535u) & 65535u), f16tof32((x & 65535u) >> 16u)).x; }
float qcm_5f32_byte(uint x, uint shift) { return float((x >> shift) & 255u); }
float3 qcm_5f32_unorm_rgb(uint x) {
    return float3(qcm_5f32_byte(x, 0u), qcm_5f32_byte(x, 8u), qcm_5f32_byte(x, 16u)) * qcm_5f32_bits(0x3b808081u);
}
float3 qcm_5f32_compressed_rgb(uint x) {
    // Own %1221..1230: shifts precede half interpretation.
    return float3(qcm_5f32_half((x << 4u) & 0x7ff0u), qcm_5f32_half((x >> 7u) & 0x7ff0u), qcm_5f32_half((x >> 22u) << 5u));
}
float qcm_5f32_sqrt_fit(float x) {
    // Own %1377..1385, one inverse-root fit/Newton step then multiply x.
    precise float estimate = asfloat(1597463174 - (asint(x) >> 1));
    precise float product = estimate * x;
    precise float half_estimate = estimate * 0.5;
    return (1.5 - half_estimate * product) * product;
}
float qcm_5f32_sqrt_bits(float x) {
    return asfloat((asint(x) >> 1) + 532487669);
}
float qcm_5f32_reciprocal(float x) {
    return asfloat(2129859010u - asuint(x));
}
float qcm_5f32_pow5(float x) {
    // Own %13513..13518/%13810..13816. Integer conversion endpoints use
    // DefinedIntegerConversionReference, rather than claiming DXIL poison.
    precise float multiply = float(asint(x)) * 5.0;
    precise float biased = multiply + qcm_5f32_bits(0xcf7dfc4au);
    int integer = int(clamp(biased, -2147483648.0, 2147483520.0));
    return qcm_5f32_sat(asfloat(integer));
}
float2 qcm_5f32_rotate(float2 uv, float angle) {
    precise float sn = sin(angle); precise float cs = cos(angle);
    return float2(cs * uv.x - sn * uv.y, sn * uv.x + cs * uv.y);
}
float2 qcm_5f32_pre_vertex_uv(float2 primary, uint4 words) {
    precise float2 scale = float2(qcm_5f32_half((words.z << 4u) & 0x7ff0u), qcm_5f32_half((words.z >> 7u) & 0x7ff0u));
    precise float angle = qcm_5f32_half((words.z >> 22u) << 5u);
    return qcm_5f32_rotate(primary * scale, angle) + float2(f16tof32((words.w) & 65535u), f16tof32((words.w) >> 16u));
}
float2 qcm_5f32_main_uv(float2 primary, qcm_5f32_layer_raw_record r, float clock) {
    // Own raw exec6/22/30 and material21 are clear, atlas dimensions1/1.
    precise float2 tile = float2(f16tof32((r.words[4].w) & 65535u), f16tof32((r.words[4].w) >> 16u));
    precise float2 centered = (primary - ((float2)(0.5))) * tile + ((float2)(0.5));
    precise float2 scale = float2(qcm_5f32_half((r.words[0].z << 4u) & 0x7ff0u), qcm_5f32_half((r.words[0].z >> 7u) & 0x7ff0u));
    precise float angle = qcm_5f32_half((r.words[0].z >> 22u) << 5u) + frac(clock * float2(f16tof32((r.words[4].y) & 65535u), f16tof32((r.words[4].y) >> 16u)).y) * qcm_5f32_bits(0x40c90fdbu);
    return qcm_5f32_rotate(centered * scale, angle) + float2(f16tof32((r.words[0].w) & 65535u), f16tof32((r.words[0].w) >> 16u)) + frac(clock * float2(f16tof32((r.words[4].z) & 65535u), f16tof32((r.words[4].z) >> 16u)));
}
float2 qcm_5f32_pre_pixel_uv(float2 pre_vertex, qcm_5f32_layer_raw_record r, float clock) {
    // Own prePS %102..113: independent transform of preVS result.
    precise float2 centered = (pre_vertex - ((float2)(0.5))) * float2(f16tof32((r.words[4].w) & 65535u), f16tof32((r.words[4].w) >> 16u)) + ((float2)(0.5));
    precise float angle = frac(clock * float2(f16tof32((r.words[4].y) & 65535u), f16tof32((r.words[4].y) >> 16u)).y) * qcm_5f32_bits(0x40c90fdbu);
    return qcm_5f32_rotate(centered, angle) + frac(clock * float2(f16tof32((r.words[4].z) & 65535u), f16tof32((r.words[4].z) >> 16u)));
}
float qcm_5f32_fade(uint4 prefix, float4 coordinates) {
    // word0 Fade21 clear on all24; Fade22 set18, clear6. Named inputs
    // z=0,d=1,y=0,first=1 select finite endpoint; raw bits are untouched.
    precise float first = 1.0;
    if ((prefix.x & 0x200000u) != 0u) { first = coordinates.w; }
    if ((prefix.x & 0x400000u) == 0u) { return first; }
    precise float yd = coordinates.z * coordinates.y;
    precise float t = qcm_5f32_sat((coordinates.x - yd) / (coordinates.y - yd));
    return (1.0 - t * t * (3.0 - 2.0 * t)) * first;
}



qcm_5f32_post_record qcm_5f32_post(qcm_5f32_layer_state c, uint4 prefix, float4 lut, float cone) {
    precise float metal = qcm_5f32_sat(c.s - 0.1) * qcm_5f32_bits(0x3f8e38e4u);
    precise float3 cd = qcm_5f32_sat3(qcm_5f32_sat(1.0 - metal) * c.rgb);
    precise float3 f0 = qcm_5f32_sat3(metal * c.rgb + ((float3)(min(c.s, 0.1))));
    precise float3 remapped = c.mfp;
    if ((prefix.x & 131072u) != 0u) {
        precise float max_cd = max(max(cd.r, cd.g), cd.b);
        if (max_cd > 0.0) { remapped = cd * c.mfp * qcm_5f32_reciprocal(max_cd); }
        else { remapped = ((float3)(0.0)); }
    }
    precise float3 difference = cd - ((float3)(0.33)); precise float3 squared = difference * difference;
    precise float3 fourth = squared * squared;
    precise float3 rate = (fourth * 100.0 + ((float3)(3.5))) / max(remapped, ((float3)(qcm_5f32_bits(0x38800000u))));
    precise float near_scale = c.thickness * qcm_5f32_bits(0xbfb8aa3bu);
    precise float far_scale = c.thickness * qcm_5f32_bits(0xbef6384fu);
    precise float3 burley = exp2(rate * near_scale) * 0.25 + exp2(rate * far_scale) * 0.75;
    precise float3 transport = select((prefix.y & 4194304u) != 0u, c.transport, burley);
    precise float rough0 = max(1.0 - qcm_5f32_sat(c.g), 0.03); precise float square = rough0 * rough0;
    precise float corrected = max(square * square - cone, 0.0);
    precise float roughness = exp2(log2(corrected) * 0.25);
    precise float3 k = f0 * lut.x + ((float3)(lut.y));
    precise float energy = 1.0 - max(max(k.r, k.g), k.b);
    return qcm_5f32_post_record_make(cd, f0, k, energy, transport, roughness, remapped);
}
float qcm_5f32_env_angular(float r, float nv, float amount) {
    precise float h = nv * 0.5 + 0.5; precise float rr = r * r;
    precise float root = qcm_5f32_sqrt_bits(h);
    precise float coefficient = max(qcm_5f32_bits(0x3f0ccccdu) - r * qcm_5f32_bits(0x3e4ccccdu), 1.25 - r * qcm_5f32_bits(0x3fcccccdu));
    precise float fitted = (min(rr * 4.0, 1.0) + root) * coefficient / (root + qcm_5f32_bits(0x3ccccccdu)) * h;
    precise float power = (1.0 - qcm_5f32_pow5(1.0 - nv)) * qcm_5f32_bits(0x3f866666u);
    precise float initial = power + rr * qcm_5f32_bits(0x3ec28f5cu) + (fitted - power) * r;
    return initial + (1.0 - initial) * amount;
}
float qcm_5f32_light_angular(float r, float nl, float nv, float nh, float vh, float amount) {
    // Own direct %13794..13836 and area %14917..14959; each light gets
    // its own NL/NH/VH. Presence phi0 excludes only optional retro term.
    precise float rr = r * r;
    precise float coefficient = max(qcm_5f32_bits(0x3f0ccccdu) - r * qcm_5f32_bits(0x3e4ccccdu), 1.25 - r * qcm_5f32_bits(0x3fcccccdu));
    precise float fitted = vh * vh * (min(rr * 4.0, 1.0) + abs(nh)) * coefficient / (abs(nh) + qcm_5f32_bits(0x3ccccccdu));
    precise float power = (1.0 - qcm_5f32_pow5(1.0 - nl)) * qcm_5f32_bits(0x3f866666u) * (1.0 - qcm_5f32_pow5(qcm_5f32_bits(0x3f7fff58u) - abs(nv)));
    precise float initial = power + rr * qcm_5f32_bits(0x3ec28f5cu) + (fitted - power) * r;
    return initial + (1.0 - initial) * amount;
}
float qcm_5f32_specular(float r, float nv, float nl, float nh, float radius_over_distance) {
    precise float rough = max(r, 0.03); precise float rr = rough * rough; precise float alpha = rr * rr;
    precise float nh2 = nh * nh; precise float ndf = 1.0 - nh2 + nh2 * alpha;
    precise float smith = qcm_5f32_sqrt_bits(nv * nv * (1.0 - alpha) + alpha) * abs(nl) + qcm_5f32_sqrt_bits(nl * nl * (1.0 - alpha) + alpha) * nv;
    precise float native_distribution = alpha / max(2.0 * smith * ndf * ndf, qcm_5f32_bits(0x00800000u));
    precise float power_multiply = float(asint(alpha)) * qcm_5f32_bits(0x3f3fb98cu);
    precise float power_sum = power_multiply + qcm_5f32_bits(0x4d7f13e2u);
    precise float broadened = asfloat(int(clamp(power_sum, -2147483648.0, 2147483520.0)));
    return native_distribution * broadened * qcm_5f32_reciprocal(broadened + radius_over_distance * qcm_5f32_bits(0x3ec074ebu));
}
qcm_5f32_split_record qcm_5f32_environment(qcm_5f32_post_record p, qcm_5f32_layer_state c, float nv, float3 incoming_front, float3 incoming_back, float3 incoming_specular) {
    precise float angular = qcm_5f32_env_angular(p.roughness, nv, c.amount);
    precise float grazing = qcm_5f32_pow5(1.0 - nv) * c.shape;
    precise float3 diffuse = incoming_front * p.energy * angular + incoming_back * p.transport * p.energy;
    precise float3 specular = incoming_specular * (p.lut_k + c.side_rgb * grazing);
    return qcm_5f32_split_record_make(diffuse, specular);
}
qcm_5f32_split_record qcm_5f32_direct(qcm_5f32_post_record p, qcm_5f32_layer_state c, float nv, float nl, float nh, float vh, float3 incoming) {
    precise float front = qcm_5f32_sat(nl); precise float back = qcm_5f32_sat(-nl);
    precise float horizon = qcm_5f32_sat(front * front * qcm_5f32_reciprocal(1.0 - c.ao)) * front;
    // Own %8750, %13769, %13794: reference light gloss multiplier1,
    // preserving the two float subtractions instead of cancelling them.
    precise float light_gloss = 1.0 - p.roughness;
    precise float light_roughness = 1.0 - light_gloss;
    precise float angular = qcm_5f32_light_angular(light_roughness, nl, nv, nh, vh, c.amount);
    precise float3 fresnel = p.f0 + (((float3)(1.0)) - p.f0) * qcm_5f32_pow5(1.0 - abs(vh));
    precise float grazing = qcm_5f32_pow5(1.0 - abs(vh)) * c.shape;
    precise float3 diffuse = min((p.transport * back + ((float3)(p.energy * horizon * angular))) * incoming, ((float3)(32255.0)));
    precise float3 specular = min((fresnel + c.side_rgb * grazing) * qcm_5f32_specular(light_roughness, qcm_5f32_sat(nv), nl, nh, 0.0) * horizon * incoming, ((float3)(32255.0)));
    return qcm_5f32_split_record_make(diffuse, specular);
}
float qcm_5f32_area_smooth(float nl, float extent) {
    if (nl >= extent) { return nl; }
    precise float numerator = max(nl, -extent) + extent;
    return numerator * numerator / (4.0 * extent);
}
qcm_5f32_split_record qcm_5f32_area(qcm_5f32_post_record p, qcm_5f32_layer_state c, float nv, float nl, float nh, float vh, float radius, float distance, float3 incoming) {
    // AxisRadiusEmitterReference substitutes only unavailable native emitter
    // geometry inputs. Own smooth front/back/angular/routing/caps stay live.
    precise float extent = radius / distance;
    precise float front_smooth = qcm_5f32_area_smooth(nl, extent);
    precise float back_smooth = qcm_5f32_area_smooth(-nl, extent);
    precise float front = qcm_5f32_sat(nl);
    precise float horizon = qcm_5f32_sat(front * front * qcm_5f32_reciprocal(1.0 - c.ao));
    precise float geometry = extent * extent;
    precise float front_factor = geometry * front_smooth * horizon;
    // Own area %14812 then %14917, using the same independently sourced
    // light gloss multiplier1 reference, not a shared direct_back carrier.
    precise float light_gloss = 1.0 - p.roughness;
    precise float light_roughness = 1.0 - light_gloss;
    precise float angular = qcm_5f32_light_angular(light_roughness, nl, nv, nh, vh, c.amount);
    precise float cap = radius / (distance + radius);
    precise float3 diffuse_energy = min(p.transport * geometry * back_smooth + ((float3)(p.energy * front_factor * angular)), ((float3)(cap)));
    precise float3 fresnel = p.f0 + (((float3)(1.0)) - p.f0) * qcm_5f32_pow5(1.0 - abs(vh));
    precise float3 side = c.side_rgb * qcm_5f32_pow5(1.0 - abs(vh)) * c.shape;
    precise float3 specular_energy = min((fresnel + side) * qcm_5f32_specular(light_roughness, qcm_5f32_sat(nv), nl, nh, extent) * front_factor, qcm_5f32_sat3(fresnel + side) * cap);
    return qcm_5f32_split_record_make(min(diffuse_energy * incoming, ((float3)(32255.0))), min(specular_energy * incoming, ((float3)(32255.0))));
}
float3 qcm_5f32_projection(float3 cd, qcm_5f32_split_record light) {
    precise float3 root_cd = sqrt(max(cd, ((float3)(0.0))));
    precise float3 diffuse_rt1 = min(root_cd * light.diffuse, ((float3)(32255.0)));
    precise float3 specular_rt = min(light.specular, ((float3)(32255.0)));
    return specular_rt + diffuse_rt1 * root_cd;
}
float qcm_5f32_coverage_value(float red, float width, float fade) {
    if (width == 0.0) { return select(red > 0.5, fade, 0.0); }
    precise float q = qcm_5f32_sat((width - 0.0625 + red * 0.125) / (2.0 * width));
    return qcm_5f32_sat(q * q * (3.0 - 2.0 * q)) * fade;
}