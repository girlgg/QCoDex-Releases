// Complete value records and forward-used function declarations.
struct qcm_360a_raw { uint4 words[10]; };
struct qcm_360a_local {
    float2 normal_xy; float3 cd; float3 mfp; float3 emissive;
    float3 latent_side; float reflectivity; float opacity; float gloss;
    float ao; float shape; float amount; float presence; float retro;
    float luminance; float2 glint; float height_edge; uint aux;
};
struct qcm_360a_buckets { float3 diffuse; float3 specular; };
struct qcm_360a_qframe { float3 normal; float3 tangent; float handedness; };
qcm_360a_raw qcm_360a_raw_make(uint4 words[10]);
qcm_360a_local qcm_360a_local_make(float2 normal_xy, float3 cd, float3 mfp, float3 emissive, float3 latent_side, float reflectivity, float opacity, float gloss, float ao, float shape, float amount, float presence, float retro, float luminance, float2 glint, float height_edge, uint aux);
qcm_360a_buckets qcm_360a_buckets_make(float3 diffuse, float3 specular);
qcm_360a_qframe qcm_360a_qframe_make(float3 normal, float3 tangent, float handedness);
float qcm_360a_bits(uint w);
float qcm_360a_sat(float x);
float qcm_360a_half(uint w);
float2 qcm_360a_pair(uint w);
float qcm_360a_byte(uint w, uint lane);
float3 qcm_360a_packed3(uint w);
qcm_360a_qframe qcm_360a_qframe_decode(uint p);
float2 qcm_360a_main_uv(float2 uv, qcm_360a_raw raw);
qcm_360a_local qcm_360a_local_decode(qcm_360a_raw raw, float4 color, float4 normal, float4 side, float coverage);
float qcm_360a_metal(qcm_360a_local c);
float3 qcm_360a_diffuse(qcm_360a_local c);
float3 qcm_360a_f0(qcm_360a_local c);
float qcm_360a_pow5_bits(float x);
float qcm_360a_angular_direct(float3 n, float3 v, float3 l, float3 h, float r, float presence);
float qcm_360a_angular_environment(float nv, float r, float presence);
float4 qcm_360a_selfvis(float3 n, float3 direction, float3 amplitudes);
float qcm_360a_coverage_curve(float red, float footprint);
uint qcm_360a_coverage_mask(float4 samples, float footprint, float alpha, float threshold);
float3 qcm_360a_merge(float3 cd, qcm_360a_buckets b);
// Own PS360a finite local/post leaves. No other family's material domain.

qcm_360a_raw qcm_360a_raw_make(uint4 words[10]) { qcm_360a_raw result_struct = (qcm_360a_raw)0; for(uint element=0u;element<10u;++element) result_struct.words[element] = words[element]; return result_struct; }

qcm_360a_local qcm_360a_local_make(float2 normal_xy, float3 cd, float3 mfp, float3 emissive, float3 latent_side, float reflectivity, float opacity, float gloss, float ao, float shape, float amount, float presence, float retro, float luminance, float2 glint, float height_edge, uint aux) { qcm_360a_local result_struct = {normal_xy, cd, mfp, emissive, latent_side, reflectivity, opacity, gloss, ao, shape, amount, presence, retro, luminance, glint, height_edge, aux}; return result_struct; }

qcm_360a_buckets qcm_360a_buckets_make(float3 diffuse, float3 specular) { qcm_360a_buckets result_struct = {diffuse, specular}; return result_struct; }

qcm_360a_qframe qcm_360a_qframe_make(float3 normal, float3 tangent, float handedness) { qcm_360a_qframe result_struct = {normal, tangent, handedness}; return result_struct; }
float qcm_360a_bits(uint w) { return asfloat(w); }
float qcm_360a_sat(float x) { return clamp(x, 0.0, 1.0); }
float qcm_360a_half(uint w) { return float2(f16tof32((w & 65535u) & 65535u), f16tof32((w & 65535u) >> 16u)).x; }
float2 qcm_360a_pair(uint w) { return float2(f16tof32((w) & 65535u), f16tof32((w) >> 16u)); }
float qcm_360a_byte(uint w, uint lane) { return float((w >> (lane * 8u)) & 255u); }
float3 qcm_360a_packed3(uint w) {
    return float3(qcm_360a_half((w << 4u) & 32752u), qcm_360a_half((w >> 7u) & 32752u), qcm_360a_half((w >> 22u) << 5u));
}
qcm_360a_qframe qcm_360a_qframe_decode(uint p) {
    // Own eb02 %248..305: raw quaternion is not normalized by the CPU.
    precise float a = float(p & 1023u) * qcm_360a_bits(0x3ab53240u) - qcm_360a_bits(0x3f3504f3u);
    precise float b = float((p >> 10u) & 1023u) * qcm_360a_bits(0x3ab53240u) - qcm_360a_bits(0x3f3504f3u);
    precise float c = float((p >> 20u) & 511u) * qcm_360a_bits(0x3b355fa3u) - qcm_360a_bits(0x3f3504f3u);
    precise float d = sqrt(1.0 - qcm_360a_sat(a * a + b * b + c * c));
    precise float4 q = float4(d, a, b, c);
    switch (p >> 30u) {
        case 1u: { q = float4(a, d, b, c);  break; }
        case 2u: { q = float4(a, b, d, c);  break; }
        case 3u: { q = float4(a, b, c, d);  break; }
        default: { break; }
    }
    precise float w = q.x; precise float x = q.y; precise float y = q.z; precise float z = q.w;
    precise float3 n = float3(2.0 * (z * x + y * w), 2.0 * x * y - 2.0 * z * w, 1.0 - 2.0 * w * w - 2.0 * x * x);
    precise float3 t = float3(1.0 - 2.0 * x * x - 2.0 * y * y, 2.0 * (z * y + x * w), 2.0 * y * w - 2.0 * z * x);
    return qcm_360a_qframe_make(n, t, select((p & 0x20000000u) != 0u, -1.0, 1.0));
}
float2 qcm_360a_main_uv(float2 uv, qcm_360a_raw raw) {
    // Correction: original %503 is C85.word1, not flags word0.
    // All own ten execution words 0x2000: no C90 alternate or parallax.
    precise float3 scale_angle = qcm_360a_packed3(raw.words[0].z);
    precise float2 center = qcm_360a_pair(raw.words[4].w);
    precise float2 p = ((uv - ((float2)(0.5))) * center + ((float2)(0.5))) * scale_angle.xy;
    precise float si = sin(scale_angle.z); precise float co = cos(scale_angle.z);
    return float2(co * p.x - si * p.y, si * p.x + co * p.y) + qcm_360a_pair(raw.words[0].w);
}
qcm_360a_local qcm_360a_local_decode(qcm_360a_raw raw, float4 color, float4 normal, float4 side, float coverage) {
    uint4 c86 = raw.words[1]; uint4 c87 = raw.words[2]; uint4 c88 = raw.words[3]; uint4 c93 = raw.words[8];
    precise float color_scale = qcm_360a_bits(0x3b808081u);
    precise float value_scale = qcm_360a_bits(0x3b808080u);
    precise float3 tint = float3(qcm_360a_byte(c88.x, 0u), qcm_360a_byte(c88.x, 1u), qcm_360a_byte(c88.x, 2u)) * color_scale;
    // Own actual tint source is default1, flags29/31 clear, no Newton branch.
    precise float3 cd = color.rgb * (((float3)(1.0)) + (tint * tint - ((float3)(1.0))));
    precise float s = (color.a * qcm_360a_byte(c86.x, 0u) + qcm_360a_byte(c86.x, 1u)) * value_scale;
    precise float g = (normal.r * qcm_360a_byte(c86.y, 0u) + qcm_360a_byte(c86.y, 1u)) * value_scale;
    precise float strength = qcm_360a_byte(c86.y, 2u) * value_scale;
    precise float2 adjusted = (normal.ga - ((float2)(0.5))) * strength + ((float2)(0.5));
    precise float2 signed_uv = adjusted * 2.0 - ((float2)(1.0));
    precise float2 diamond = float2((signed_uv.x + signed_uv.y) * 0.5, (signed_uv.x - signed_uv.y) * 0.5);
    precise float angle = qcm_360a_packed3(raw.words[0].z).z;
    precise float octa_z = 1.0 - abs(diamond.x) - abs(diamond.y);
    precise float2 octa_xy = diamond * rsqrt(dot(diamond, diamond) + octa_z * octa_z);
    precise float2 xy = float2(cos(angle) * octa_xy.x - sin(angle) * octa_xy.y, sin(angle) * octa_xy.x + cos(angle) * octa_xy.y);
    precise float mfp_gain = qcm_360a_byte(c86.z, 2u) * qcm_360a_bits(0x3c008081u);
    // flags24 set gives independent RGB MFP; side A is not a local input.
    precise float3 mfp = side.rgb * mfp_gain;
    precise float lum = dot(cd, float3(0.2125999927520752, 0.7152000069618225, 0.0722000002861023));
    precise float3 chroma = ((float3)(1.0));
    if (lum > qcm_360a_bits(0x33ff8cf1u)) { chroma = clamp(cd / lum, ((float3)(0.0)), ((float3)(1.0))); }
    precise float3 base_side = qcm_360a_packed3(c93.y);
    precise float3 latent = base_side + (chroma - base_side) * (qcm_360a_byte(c87.x, 3u) * color_scale);
    // Exact closed flags/execution prove shape/amount/presence/retro zero.
    return qcm_360a_local_make(xy, cd, mfp, ((float3)(0.0)), latent, s, 1.0, g, normal.b,
        0.0, 0.0, 0.0, 0.0, qcm_360a_sat((lum * qcm_360a_byte(c86.z, 1u) + qcm_360a_byte(c86.z, 0u)) * color_scale),
        ((float2)(0.0)), select(coverage > qcm_360a_bits(0x3f008081u), -1.0, 0.0), raw.words[7].w);
}
float qcm_360a_metal(qcm_360a_local c) {
    return qcm_360a_sat(c.reflectivity - 0.10000000149011612) * 1.1111111640930176;
}
float3 qcm_360a_diffuse(qcm_360a_local c) {
    return clamp(c.cd * qcm_360a_sat(1.0 - qcm_360a_metal(c)), ((float3)(0.0)), ((float3)(1.0)));
}
float3 qcm_360a_f0(qcm_360a_local c) {
    precise float m = qcm_360a_metal(c);
    precise float dielectric = min(c.reflectivity, 0.10000000149011612);
    return clamp(c.cd * m + ((float3)(dielectric)), ((float3)(0.0)), ((float3)(1.0)));
}
float qcm_360a_pow5_bits(float x) {
    if (x <= 0.0) { return 0.0; }
    precise float v = float(asint(x)) * 5.0 - 4261169664.0;
    return qcm_360a_sat(asfloat(int(v)));
}
float qcm_360a_angular_direct(float3 n, float3 v, float3 l, float3 h, float r, float presence) {
    // Own %13478..13513 and corresponding area %13732. p0 is live at presence0.
    precise float nh = abs(dot(n, h)); precise float vh = dot(v, h); precise float r2 = r * r;
    precise float fit = max(1.25 - 1.600000023841858 * r, 0.550000011920929 - 0.20000000298023224 * r);
    precise float first = vh * vh * (min(4.0 * r2, 1.0) + nh) * fit / (nh + 0.02500000037252903);
    precise float second = (1.0 - qcm_360a_pow5_bits(1.0 - qcm_360a_sat(dot(n, l)))) * 1.0499999523162842
        * (1.0 - qcm_360a_pow5_bits(0.9999899864196777 - abs(dot(n, v))));
    precise float p0 = second + (first - second) * r + 0.3799999952316284 * r2;
    return p0 + (1.0 - p0) * presence;
}
float qcm_360a_angular_environment(float nv, float r, float presence) {
    // Own %14639..14667; the bit root is distinct from sqrt.
    precise float a = 0.5 * nv + 0.5;
    precise float root = asfloat((asint(a) >> 1u) + 532487669);
    precise float r2 = r * r;
    precise float fit = max(1.25 - 1.600000023841858 * r, 0.550000011920929 - 0.20000000298023224 * r);
    precise float first = (min(4.0 * r2, 1.0) + root) * fit / (root + 0.02500000037252903) * a;
    precise float second = (1.0 - qcm_360a_pow5_bits(1.0 - nv)) * 1.0499999523162842;
    precise float p0 = second + (first - second) * r + 0.3799999952316284 * r2;
    return p0 + (1.0 - p0) * presence;
}
float4 qcm_360a_selfvis(float3 n, float3 direction, float3 amplitudes) {
    // Own %8854..8903 under SceneAO CB3[42].y=0: scene amplitude1, no AO table.
    precise float3 displaced = direction * amplitudes.x;
    precise float vis = qcm_360a_sat(dot(displaced, n));
    precise float ratio = qcm_360a_sat((1.0 - vis) / (1.0 - vis));
    // ratio has original 0/0 at vis1: ordered finite reference selects limit1.
    precise float ordered_ratio = select(vis < 1.0, ratio, 1.0);
    precise float moment0 = 2.0 - ordered_ratio * (2.0 - amplitudes.x * 2.0);
    precise float3 moment = n - ordered_ratio * (n - displaced * 2.0);
    precise float proj = dot(n, moment);
    precise float scalar = moment0 * 2.0 - proj * 3.0;
    precise float3 vector = (proj * 6.0 - moment0 * 3.0) * n + (moment - proj * n) * 1.5;
    return float4(scalar, vector);
}
float qcm_360a_coverage_curve(float red, float footprint) {
    if (footprint == 0.0) { return select(red > 0.5, 1.0, 0.0); }
    precise float u = qcm_360a_sat((footprint - 0.0625 + red * 0.125) / (2.0 * footprint));
    return qcm_360a_sat(u * u * (3.0 - 2.0 * u));
}
uint qcm_360a_coverage_mask(float4 samples, float footprint, float alpha, float threshold) {
    uint bits = 0u;
    for(uint i = 0u; i < 4u; i++) { if (qcm_360a_coverage_curve(samples[i], footprint) * alpha > threshold) { bits |= 1u << i; } }
    return bits;
}
float3 qcm_360a_merge(float3 cd, qcm_360a_buckets b) {
    // Own %14978..15054, two separate caps followed by the second sqrtCd.
    precise float3 root = sqrt(cd);
    precise float3 dc = min(root * b.diffuse, ((float3)(32255.0)));
    precise float3 sc = min(b.specular, ((float3)(32255.0)));
    return dc * root + sc;
}