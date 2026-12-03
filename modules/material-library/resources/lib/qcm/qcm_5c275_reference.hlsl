// Complete value records and forward-used function declarations.
struct qcm_5c275_raw { uint4 w[10]; };
struct qcm_5c275_qframe { float3 normal; float3 tangent; float handedness; };
struct qcm_5c275_local {
    float2 normal_xy; float3 rgb; float3 mfp; float3 emissive;
    float3 latent_side; float reflectivity; float opacity; float gloss;
    float ao; float thickness; float3 ready; float shape; float amount;
    float presence; float retro; float luminance; float glint;
    float height_edge; float eager_gate;
};
struct qcm_5c275_buckets { float3 diffuse; float3 specular; };
qcm_5c275_raw qcm_5c275_raw_make(uint4 w[10]);
qcm_5c275_qframe qcm_5c275_qframe_make(float3 normal, float3 tangent, float handedness);
qcm_5c275_local qcm_5c275_local_make(float2 normal_xy, float3 rgb, float3 mfp, float3 emissive, float3 latent_side, float reflectivity, float opacity, float gloss, float ao, float thickness, float3 ready, float shape, float amount, float presence, float retro, float luminance, float glint, float height_edge, float eager_gate);
qcm_5c275_buckets qcm_5c275_buckets_make(float3 diffuse, float3 specular);
float qcm_5c275_bits(uint x);
float qcm_5c275_sat(float x);
float3 qcm_5c275_sat3(float3 x);
float qcm_5c275_byte(uint w, uint lane);
float3 qcm_5c275_rgb8(uint w);
float qcm_5c275_half(uint w);
float3 qcm_5c275_packed3(uint w);
qcm_5c275_qframe qcm_5c275_qframe_decode(uint word);
float2 qcm_5c275_main_uv(float2 primary, qcm_5c275_raw r);
float2 qcm_5c275_pre_uv(float2 primary, qcm_5c275_raw r);
float qcm_5c275_sqrt_bits(float x);
qcm_5c275_local qcm_5c275_local_decode(qcm_5c275_raw r, float4 t71, float4 t72, float t76, float4 t78);
float qcm_5c275_metal(qcm_5c275_local c);
float3 qcm_5c275_diffuse(qcm_5c275_local c);
float3 qcm_5c275_f0(qcm_5c275_local c);
float3 qcm_5c275_burley(qcm_5c275_local c, uint4 prefix);
float qcm_5c275_pow5_bits(float x);
float qcm_5c275_grazing(qcm_5c275_local c, float cosine);
float qcm_5c275_angular_environment(float nv, float rough, float presence);
float qcm_5c275_angular_direct(float3 n, float3 v, float3 l, float3 h, float rough, float presence);
uint qcm_5c275_coverage_mask(float4 samples, float width, float alpha, float threshold);
float3 qcm_5c275_merge(float3 cd, qcm_5c275_buckets split);
// Own PS5c275 only: first136/204/count1. Raw classes and full nullable joints
// are admitted by the matching predicate. No other family entry is aliased.

qcm_5c275_raw qcm_5c275_raw_make(uint4 w[10]) { qcm_5c275_raw result_struct = (qcm_5c275_raw)0; for(uint element=0u;element<10u;++element) result_struct.w[element] = w[element]; return result_struct; }

qcm_5c275_qframe qcm_5c275_qframe_make(float3 normal, float3 tangent, float handedness) { qcm_5c275_qframe result_struct = {normal, tangent, handedness}; return result_struct; }

qcm_5c275_local qcm_5c275_local_make(float2 normal_xy, float3 rgb, float3 mfp, float3 emissive, float3 latent_side, float reflectivity, float opacity, float gloss, float ao, float thickness, float3 ready, float shape, float amount, float presence, float retro, float luminance, float glint, float height_edge, float eager_gate) { qcm_5c275_local result_struct = {normal_xy, rgb, mfp, emissive, latent_side, reflectivity, opacity, gloss, ao, thickness, ready, shape, amount, presence, retro, luminance, glint, height_edge, eager_gate}; return result_struct; }

qcm_5c275_buckets qcm_5c275_buckets_make(float3 diffuse, float3 specular) { qcm_5c275_buckets result_struct = {diffuse, specular}; return result_struct; }
float qcm_5c275_bits(uint x) { return asfloat(x); }
float qcm_5c275_sat(float x) { return clamp(x, 0.0, 1.0); }
float3 qcm_5c275_sat3(float3 x) { return clamp(x, ((float3)(0.0)), ((float3)(1.0))); }
float qcm_5c275_byte(uint w, uint lane) { return float((w >> (8u * lane)) & 255u); }
float3 qcm_5c275_rgb8(uint w) {
    return float3(qcm_5c275_byte(w, 0u), qcm_5c275_byte(w, 1u), qcm_5c275_byte(w, 2u)) * qcm_5c275_bits(0x3b808081u);
}
float qcm_5c275_half(uint w) { return float2(f16tof32((w & 65535u) & 65535u), f16tof32((w & 65535u) >> 16u)).x; }
float3 qcm_5c275_packed3(uint w) {
    // Own PS %545..553 / %1220..1228: shift BEFORE half conversion.
    return float3(qcm_5c275_half((w << 4u) & 32752u), qcm_5c275_half((w >> 7u) & 32752u), qcm_5c275_half((w >> 22u) << 5u));
}
qcm_5c275_qframe qcm_5c275_qframe_decode(uint word) {
    // Own e5b4 VS %331..374, x/y/z/w selector order. N is the third
    // column; T is the first column. No CARD first-column normal alias.
    precise float a = float(word & 1023u) * qcm_5c275_bits(0x3ab53240u) - qcm_5c275_bits(0x3f3504f3u);
    precise float b = float((word >> 10u) & 1023u) * qcm_5c275_bits(0x3ab53240u) - qcm_5c275_bits(0x3f3504f3u);
    precise float c = float((word >> 20u) & 511u) * qcm_5c275_bits(0x3b355fa3u) - qcm_5c275_bits(0x3f3504f3u);
    precise float d = sqrt(1.0 - qcm_5c275_sat((a * a + b * b) + c * c));
    precise float4 q = float4(a, b, c, d);
    switch (word >> 30u) {
        case 0u: { q = float4(d, a, b, c);  break; }
        case 1u: { q = float4(a, d, b, c);  break; }
        case 2u: { q = float4(a, b, d, c);  break; }
        default: { break; }
    }
    precise float x = q.x; precise float y = q.y; precise float z = q.z; precise float w = q.w;
    precise float twice_y = y * 2.0; precise float twice_x = x * 2.0;
    precise float3 tangent = float3((1.0 - twice_y * y) - (z * z) * 2.0, (w * z + y * x) * 2.0, z * twice_x - w * twice_y);
    precise float3 normal = float3((w * y + z * x) * 2.0, twice_y * z - w * twice_x, (1.0 - twice_x * x) - twice_y * y);
    return qcm_5c275_qframe_make(normal, tangent, select((word & 0x20000000u) != 0u, -1.0, 1.0));
}
float2 qcm_5c275_main_uv(float2 primary, qcm_5c275_raw r) {
    // Own PS %556..798. All admitted execution.bit6/8 and material21
    // are clear, C95/time offsets zero, atlas1. Keep scale/center/angle
    // and static offset algebra for out-of-tile UVs; do not clamp them.
    precise float3 packed = qcm_5c275_packed3(r.w[0].z);
    precise float2 center = float2(f16tof32((r.w[4].w) & 65535u), f16tof32((r.w[4].w) >> 16u));
    precise float2 pivoted = (primary - ((float2)(0.5))) * center + ((float2)(0.5));
    precise float2 p = pivoted * packed.xy;
    precise float sine = sin(packed.z); precise float cosine = cos(packed.z);
    precise float2 uv = float2(p.x * cosine + p.y * sine, p.y * cosine - p.x * sine) + float2(f16tof32((r.w[0].w) & 65535u), f16tof32((r.w[0].w) >> 16u));
    // The bit30 clamp is not admitted by the coupled raw domain. It is
    // deliberately not claimed for any additional raw control combination.
    return uv;
}
float2 qcm_5c275_pre_uv(float2 primary, qcm_5c275_raw r) {
    // Own pre ae58 static center transform, independent center interpolation.
    precise float3 scale_angle = qcm_5c275_packed3(r.w[0].z);
    precise float2 p = ((primary - ((float2)(0.5))) * float2(f16tof32((r.w[4].w) & 65535u), f16tof32((r.w[4].w) >> 16u)) + ((float2)(0.5))) * scale_angle.xy;
    return float2(p.x * cos(scale_angle.z) + p.y * sin(scale_angle.z), p.y * cos(scale_angle.z) - p.x * sin(scale_angle.z)) + float2(f16tof32((r.w[0].w) & 65535u), f16tof32((r.w[0].w) >> 16u));
}
float qcm_5c275_sqrt_bits(float x) {
    // Own flags29 %1375..1401. Ordered one-step inverse-square-root cut.
    precise float y = asfloat(1597463174 - (asint(x) >> 1u));
    precise float product = y * x; precise float half_y = y * 0.5;
    return (1.5 - half_y * product) * product;
}
qcm_5c275_local qcm_5c275_local_decode(qcm_5c275_raw r, float4 t71, float4 t72, float t76, float4 t78) {
    uint flag = r.w[0].x;
    precise float value_scale = qcm_5c275_bits(0x3b808080u);
    precise float color_scale = qcm_5c275_bits(0x3b808081u);
    precise float weight = select((flag & 4096u) != 0u, t76, 1.0);
    precise float3 rgb = t71.rgb;
    precise float reflectivity = (t71.a * qcm_5c275_byte(r.w[1].x, 0u) + qcm_5c275_byte(r.w[1].x, 1u)) * value_scale;
    if ((flag & 0x20000000u) != 0u) {
        precise float3 root = float3(qcm_5c275_sqrt_bits(rgb.r), qcm_5c275_sqrt_bits(rgb.g), qcm_5c275_sqrt_bits(rgb.b));
        precise float3 gain = float3(float2(f16tof32((r.w[3].z) & 65535u), f16tof32((r.w[3].z) >> 16u)), qcm_5c275_half(r.w[3].w));
        precise float3 adjusted = qcm_5c275_sat3((root - qcm_5c275_rgb8(r.w[3].y)) * gain + qcm_5c275_rgb8(r.w[3].x));
        rgb = rgb + (adjusted * adjusted - rgb) * weight;
        precise float delta = (qcm_5c275_byte(r.w[3].x, 3u) - qcm_5c275_byte(r.w[3].y, 3u)) * color_scale;
        reflectivity = reflectivity + (qcm_5c275_sat(reflectivity + delta) - reflectivity) * weight;
    } else {
        precise float3 tint = qcm_5c275_rgb8(r.w[3].x);
        rgb = (((float3)(1.0)) + weight * (tint * tint - ((float3)(1.0)))) * rgb;
    }
    precise float gloss = (t72.r * qcm_5c275_byte(r.w[1].y, 0u) + qcm_5c275_byte(r.w[1].y, 1u)) * value_scale;
    precise float strength = qcm_5c275_byte(r.w[1].y, 2u) * value_scale;
    precise float2 adjusted_normal = (t72.ga - ((float2)(0.5))) * strength + ((float2)(0.5));
    precise float2 signed_normal = adjusted_normal * 2.0 - ((float2)(1.0));
    precise float2 diamond = float2((signed_normal.x + signed_normal.y) * 0.5, (signed_normal.x - signed_normal.y) * 0.5);
    precise float z = 1.0 - abs(diamond.x) - abs(diamond.y);
    precise float2 normal_xy = diamond * rsqrt(dot(diamond, diamond) + z * z);
    // Current flags16/24 and14 all set. T78 RGB and A are independent leaves.
    precise float3 mfp = t78.rgb * (qcm_5c275_byte(r.w[1].z, 2u) * qcm_5c275_bits(0x3c008081u));
    precise float thickness = max(t78.a * qcm_5c275_half((r.w[2].z << 4u) & 32752u), color_scale);
    precise float lum = dot(rgb, float3(0.2125999927520752, 0.7152000069618225, 0.0722000002861023));
    precise float3 chroma = ((float3)(1.0));
    if (lum > qcm_5c275_bits(0x33ff8cf1u)) { chroma = qcm_5c275_sat3(rgb * (1.0 / lum)); }
    precise float3 side_base = qcm_5c275_packed3(r.w[8].y);
    precise float3 latent = side_base + (chroma - side_base) * (qcm_5c275_byte(r.w[2].x, 3u) * color_scale);
    precise float luminance = qcm_5c275_sat((lum * qcm_5c275_byte(r.w[1].z, 1u) + qcm_5c275_byte(r.w[1].z, 0u)) * color_scale);
    // Own E0/ready/height/side17/18/glint local paths are clear in these
    // exact classes; execution17 separately defines presence, also clear.
    precise float presence = select((r.w[0].y & 131072u) != 0u, 1.0, 0.0);
    return qcm_5c275_local_make(normal_xy, rgb, mfp, ((float3)(0.0)), latent,
        reflectivity, 1.0, gloss, t72.b, thickness, ((float3)(0.0)), 0.0, 0.0,
        presence, 0.0, luminance, 0.0, 0.0, 0.0);
}
float qcm_5c275_metal(qcm_5c275_local c) {
    return qcm_5c275_sat(c.reflectivity - qcm_5c275_bits(0x3dcccccdu)) * qcm_5c275_bits(0x3f8e38e4u);
}
float3 qcm_5c275_diffuse(qcm_5c275_local c) {
    return qcm_5c275_sat3(qcm_5c275_sat(1.0 - qcm_5c275_metal(c)) * c.rgb);
}
float3 qcm_5c275_f0(qcm_5c275_local c) {
    return qcm_5c275_sat3(qcm_5c275_metal(c) * c.rgb + ((float3)(min(c.reflectivity, qcm_5c275_bits(0x3dcccccdu)))));
}
float3 qcm_5c275_burley(qcm_5c275_local c, uint4 prefix) {
    precise float3 cd = qcm_5c275_diffuse(c); precise float3 mfp = c.mfp;
    if ((prefix.x & 131072u) != 0u) {
        precise float maximum = max(cd.x, max(cd.y, cd.z)); precise float reciprocal = 0.0;
        if (maximum > 0.0) { reciprocal = asfloat(2129859010 - asint(maximum)); }
        mfp = (cd * mfp) * reciprocal;
    }
    precise float3 delta = cd - ((float3)(qcm_5c275_bits(0x3ea8f5c3u)));
    precise float3 square = delta * delta;
    precise float3 q = (square * square * 100.0 + ((float3)(3.5))) / max(mfp, ((float3)(0.00006103515625)));
    precise float a = c.thickness * qcm_5c275_bits(0xbfb8aa3bu);
    precise float b = c.thickness * qcm_5c275_bits(0xbef6384fu);
    return exp2(q * b) * 0.75 + exp2(q * a) * 0.25;
}
float qcm_5c275_pow5_bits(float x) {
    // Finite endpoint policy for original signed fptosi. Native fast math
    // and invalid signed conversion are not claimed bit equivalent.
    if (x <= 0.0) { return 0.0; }
    return qcm_5c275_sat(asfloat(int(float(asint(x)) * 5.0 - 4261169664.0)));
}
float qcm_5c275_grazing(qcm_5c275_local c, float cosine) {
    precise float x = 1.0 - qcm_5c275_sat(cosine); if (x <= 0.0) { return 0.0; }
    precise float exponent = 5.0 - 4.0 * c.shape;
    precise float offset = c.shape * 4261169664.0 - 4261169664.0;
    return qcm_5c275_sat(asfloat(int(float(asint(x)) * exponent + offset))) * c.amount;
}
float qcm_5c275_angular_environment(float nv, float rough, float presence) {
    // Own PS %12729..12765, including p0 baseline when presence0.
    precise float a = nv * 0.5 + 0.5; precise float r2 = rough * rough;
    precise float root = asfloat((asint(a) >> 1u) + 532487669);
    precise float fit = max(0.550000011920929 - rough * 0.20000000298023224, 1.25 - rough * 1.600000023841858);
    precise float first = ((min(r2 * 4.0, 1.0) + root) * fit / (root + 0.02500000037252903)) * a;
    precise float second = (1.0 - qcm_5c275_pow5_bits(1.0 - nv)) * 1.0499999523162842;
    precise float p0 = (second + r2 * 0.3799999952316284) + (first - second) * rough;
    return (1.0 - p0) * presence + p0;
}
float qcm_5c275_angular_direct(float3 n, float3 v, float3 l, float3 h, float rough, float presence) {
    // Own %13027..13072. The per-light gloss modifier is named1.
    precise float nh = abs(dot(n, h)); precise float vh = dot(v, h); precise float r2 = rough * rough;
    precise float fit = max(0.550000011920929 - rough * 0.20000000298023224, 1.25 - rough * 1.600000023841858);
    precise float ratio = (min(r2 * 4.0, 1.0) + nh) * fit / (nh + 0.02500000037252903);
    precise float first = (vh * vh) * ratio;
    precise float second = ((1.0 - qcm_5c275_pow5_bits(1.0 - dot(n, l))) * 1.0499999523162842)
        * (1.0 - qcm_5c275_pow5_bits(0.9999899864196777 - abs(dot(n, v))));
    precise float p0 = (second + r2 * 0.3799999952316284) + (first - second) * rough;
    return (1.0 - p0) * presence + p0;
}
uint qcm_5c275_coverage_mask(float4 samples, float width, float alpha, float threshold) {
    precise float4 q = clamp((((float4)(width - 0.0625)) + samples * 0.125) / (width * 2.0), ((float4)(0.0)), ((float4)(1.0)));
    precise float4 curve = clamp((q * q) * (((float4)(3.0)) - q * 2.0), ((float4)(0.0)), ((float4)(1.0)));
    uint mask = 0u;
    for (uint k = 0u; k < 4u; k++) { if (curve[k] * alpha > threshold) { mask |= 1u << k; } }
    return mask;
}
float3 qcm_5c275_merge(float3 cd, qcm_5c275_buckets split) {
    // Own %14711..14787. Two distinct channel caps, no generic shading sum.
    precise float3 root_cd = sqrt(cd);
    precise float3 encoded_d = min(root_cd * split.diffuse, ((float3)(32255.0)));
    precise float3 encoded_s = min(split.specular, ((float3)(32255.0)));
    return encoded_s + encoded_d * root_cd;
}