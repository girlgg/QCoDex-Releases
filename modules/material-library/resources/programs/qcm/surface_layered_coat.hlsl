float2 dl_half2(uint word) { return float2(f16tof32(word & 65535u), f16tof32(word >> 16u)); }
// Two-lobe layered PS ef517628 (techset 65719b8a). Line refs Bnnnn = ef517628 DXIL text 0517f6c2…
// (target/mf/shaders/ef517628….txt); Fnnnn = f3233b08 (material-layered-full.md). The layer body
// of both loops is the f3233b08 one with record literals +32 (iso_local.py: per-layer local
// values, shift {+32}); the functions below mirror masters/surface_layered.wgsl and note each change.

struct DlLayer {
    float3 rgb;
    float s;
    float g;
    float2 xy;
    float o;
    float3 e;
};
DlLayer DlLayer_make(float3 rgb, float s, float g, float2 xy, float o, float3 e) { DlLayer result_struct = {rgb, s, g, xy, o, e}; return result_struct; }

float dl_byte(uint word, uint index) {
    return float((word >> (8u * index)) & 255u) / 255.0;
}

bool dl_bit(uint word, uint bit) {
    return ((word >> bit) & 1u) != 0u;
}

float dl_half(uint word) {
    return dl_half2(word).x;
}

// 11/11/10 packed halves (B4551-4566, F1182-1192): ((w << 4) & 32752), ((w >> 7) & 32752), (w >> 22) << 5.
float3 dl_packed3(uint word) {
    return float3(dl_half((word << 4u) & 32752u), dl_half((word >> 7u) & 32752u), dl_half((word >> 22u) << 5u));
}

// Layer UV (loop B B4545-4677; loop A identical). r85 w2 = packed scale x/y + angle, w3 = offset
// halves; r89 w1 hi = spin, w2 = scroll halves, w3 = centring scale halves; time = cb504.w.
//   p = ((uv - 0.5) * centre + 0.5) * scale
//   a = angle + 2π·frac(time·spin)
//   uv' = (p.x·cos a − p.y·sin a, p.x·sin a + p.y·cos a) + frac(time·scroll) + offset
// The rules admit only a 1×1 atlas, exec bits 6/8/22/30 clear and flags bit21 clear (as surface_layered),
// so the atlas, projected, secondary-UV and saturate branches are not reached. Price layer 1 uses
// angle 0.78125 rad and scale 18 (UV word 0x74a644c8): this is why surface_layered's local_uv rejects it.
float2 dl_layer_uv(Surface s, uint4 words, uint4 r89) {
    precise float3 packed = dl_packed3(words.z);
    precise float2 centre = dl_half2(r89.w);
    precise float2 scroll = dl_half2(r89.z);
    precise float spin = dl_half2(r89.y).y;
    precise float2 offset = dl_half2(words.w);
    precise float2 p = ((s.uv - ((float2)(0.5))) * centre + ((float2)(0.5))) * packed.xy;
    precise float a = packed.z + 6.2831854820251465 * frac(params.time * spin);
    precise float c = cos(a);
    precise float n = sin(a);
    return float2(p.x * c - p.y * n, p.x * n + p.y * c) + frac(params.time * scroll) + offset;
}

// One layer's local values = surface_layered lay_layer_local (F1522-2091 at +32; loop B B5241-5489,
// loop A B2801-3024). Only change: `rgb_default`, the colour when flags bit7 is clear, is 1 in
// loop B (B5380-5382) and 0 in loop A (B2919-2921). S default 0.035614 and the luma lane follow
// as in f3233b08 (B5383 / B2922).
DlLayer dl_layer_local(uint4 words, uint4 r86, uint4 r87, uint4 r88, uint4 r89,
                  float4 c, float4 n, float4 t, float4 em, float rgb_default) {
    uint flags = words.x;
    DlLayer result_local = (DlLayer)0;
    precise float m = select(dl_bit(flags, 12u), t.r, 1.0);
    precise float3 tint = float3(dl_byte(r88.x, 0u), dl_byte(r88.x, 1u), dl_byte(r88.x, 2u));
    precise float3 reference = float3(dl_byte(r88.y, 0u), dl_byte(r88.y, 1u), dl_byte(r88.y, 2u));
    precise float3 slope = float3(dl_half(r88.z), dl_half2(r88.z).y, dl_half(r88.w));
    if (dl_bit(flags, 7u)) {
        precise float s0 = (c.a * float(r86.x & 255u) + float((r86.x >> 8u) & 255u)) * 0.003921568393707275;
        if (dl_bit(flags, 29u)) {
            precise float3 x = saturate((qcm_native_approx_sqrt(c.rgb) - reference) * slope + tint);
            result_local.rgb = lerp(c.rgb, x * x, m);
            precise float alpha = (float(r88.x >> 24u) - float(r88.y >> 24u)) * 0.003921568859368563;
            result_local.s = s0 + (saturate(s0 + alpha) - s0) * m;
        } else if (dl_bit(flags, 31u)) {
            precise float3 q = ((float3)(0.5)) + (sqrt(tint) - ((float3)(0.5))) * m;
            precise float3 x = sqrt(c.rgb);
            precise float3 y = ((((float3)(1.0)) - 2.0 * q) * x + 2.0 * q) * x;
            result_local.rgb = y * y;
            result_local.s = s0;
        } else {
            result_local.rgb = (((float3)(1.0)) + m * (tint * tint - ((float3)(1.0)))) * c.rgb;
            result_local.s = s0;
        }
    } else {
        result_local.rgb = ((float3)(rgb_default));
        result_local.s = 0.035614367574453354;
    }
    if (dl_bit(flags, 8u)) {
        precise float g0 = (n.r * float(r86.y & 255u) + float((r86.y >> 8u) & 255u)) * 0.003921568393707275;
        precise float g = g0;
        if (dl_bit(flags, 30u)) {
            g = g0 + (saturate((g0 - dl_half2(r89.x).y) * dl_half(r89.x) + dl_half(r89.y)) - g0) * m;
        }
        result_local.g = g;
        precise float strength = float((r86.y >> 16u) & 255u) * 0.003921568393707275;
        precise float u = 2.0 * (0.5 + (n.g - 0.5) * strength) - 1.0;
        precise float v = 2.0 * (0.5 + (n.a - 0.5) * strength) - 1.0;
        precise float a = (u + v) * 0.5;
        precise float b = (u - v) * 0.5;
        precise float3 local = float3(a, b, 1.0 - abs(a) - abs(b));
        result_local.xy = local.xy * rsqrt(dot(local, local));
        result_local.o = n.b;
    } else {
        result_local.g = 0.3499999940395355;
        result_local.xy = ((float2)(0.0));
        result_local.o = 1.0;
    }
    if (dl_bit(flags, 9u)) {
        precise float3 emission_sample = em.rgb;
        if (dl_bit(flags, 20u)) { emission_sample *= params.emissive_bit20_scale; }
        result_local.e = emission_sample * dl_packed3(r87.y) * params.emissive_scale;
    } else {
        result_local.e = ((float3)(0.0));
    }
    return result_local;
}

// Rational G blend of aux mode 1 (F2299-2317), unchanged.
float dl_g_fit(float g, float p) {
    precise float a = g + p;
    precise float q = g * g + p * p;
    precise float num = -0.5378680229187012 - 0.2197120040655136 * g * p + 1.2011669874191284 * a - 0.6588339805603027 * q;
    precise float den = 1.0 - 0.9708290100097656 * g * p - 0.10325700044631958 * a + 0.2540990114212036 * q;
    return saturate(num / den);
}

// Composite of a non-base layer over `prev` with weight w = surface_layered lay_layer_blend_all
// (F2123-2377 at +32; loop A B3256-3569, loop B B5680-5969). Unchanged.
DlLayer dl_layer_blend(DlLayer prev, DlLayer cur, uint flags, float w) {
    DlLayer result_local = prev;
    precise float w7 = select(dl_bit(flags, 7u), w, 0.0);
    precise float w9 = select(dl_bit(flags, 9u), w, 0.0);
    uint mode = flags & 3u;
    if (mode == 0u) {
        result_local.rgb = prev.rgb + w7 * (cur.rgb - prev.rgb);
        result_local.s = prev.s + w7 * (cur.s - prev.s);
        result_local.e = prev.e + w9 * (cur.e - prev.e);
    } else if (mode == 1u) {
        result_local.rgb = (((float3)(1.0)) + w7 * (cur.rgb - ((float3)(1.0)))) * prev.rgb;
        result_local.e = (((float3)(1.0)) + w9 * (params.emissive_blend_scale * cur.e - ((float3)(1.0)))) * prev.e;
    } else if (mode == 2u) {
        precise float3 q = ((float3)(0.5)) + (sqrt(cur.rgb) - ((float3)(0.5))) * w7;
        result_local.rgb = ((((float3)(1.0)) - 2.0 * q) * prev.rgb + 2.0 * q) * prev.rgb;
    }
    bool normal_on = dl_bit(flags, 8u);
    precise float w25 = select(normal_on && dl_bit(flags, 25u), w, 0.0);
    precise float w26 = select(normal_on && dl_bit(flags, 26u), w, 0.0);
    precise float w27 = select(normal_on && dl_bit(flags, 27u), w, 0.0);
    uint aux = (flags >> 2u) & 3u;
    if (aux == 0u) {
        result_local.xy = prev.xy + w25 * (cur.xy - prev.xy);
        result_local.o = prev.o + w26 * (cur.o - prev.o);
        result_local.g = prev.g + w27 * (cur.g - prev.g);
    } else if (aux == 1u) {
        result_local.xy = prev.xy + w25 * cur.xy;
        result_local.o = prev.o + (min(prev.o, cur.o) - prev.o) * w26;
        result_local.g = prev.g + (dl_g_fit(cur.g, prev.g) - prev.g) * w27;
    } else if (aux == 2u) {
        result_local.xy = prev.xy + w25 * cur.xy;
        result_local.o = prev.o + (min(prev.o, cur.o) - prev.o) * w26;
        result_local.g = prev.g + w27 * (cur.g - prev.g);
    }
    return result_local;
}

bool dl_active(uint4 words) {
    // exec bit13 (B1176-1177 / B3680-3681); flags and exec both 0 skip as well.
    return dl_bit(words.y, 13u) && (words.x | words.y) != 0u;
}

// Layer weight. Both loops: gate t[L+192].R at TEXCOORDS (address %814+364 B1205 / %2940+364 B3684; emission_sample B1241 / B3720), times the mask t[L+172].R
// (address %814+344 B2383 / %2940+344 B4865) at the layer UV when flags bit10 (bit23 thresholds it at 0.50196).
// Only loop A (lobe 1) multiplies the gate by COLOR[sel], sel = (flags >> 4) & 7, 4 -> k
// (B1182-1204, B1243); loop B uses the gate alone (%2966 -> %3210, B3720-4017). Exec bit0 (region R, t[L+196] = %814+368,
// B1244-2001) and flags bit11 (height weight) are rejected by the rules on k > 0.
float dl_weight(Surface s, uint flags, uint k, bool coat, float gate, float mask) {
    precise float w = gate;
    if (coat) {
        uint sel = (flags >> 4u) & 7u;
        if (sel == 4u) { sel = k; }
        precise float colour = 1.0;
        switch (sel) {
            case 0u: { colour = s.color.r;  break; }
            case 1u: { colour = s.color.g;  break; }
            case 2u: { colour = s.color.b;  break; }
            case 3u: { colour = s.color.a;  break; }
            default: { colour = 1.0;  break; }
        }
        w *= colour;
    }
    if (dl_bit(flags, 10u)) {
        w *= select(dl_bit(flags, 23u), select(mask > 0.501960813999176, 1.0, 0.0), mask);
    }
    return w;
}

// Lobe state: the layer lanes plus the lobe-1 coverage w (loop A lane 18, %1867 B2432).
struct DlLobe {
    DlLayer l;
    float w;
    bool started;
};
DlLobe DlLobe_make(DlLayer l, float w, bool started) { DlLobe result_struct = {l, w, started}; return result_struct; }

// Adds record layer k (slot values `cur`, weight `w`) to its lobe. The base layer of a lobe
// (k == 0 for lobe 0, k == n for lobe 1; %3215 B4018-4022, %1107 B1540-1544) writes every lane
// directly; lobe 1's base also writes w (K edge, lane 18 <- %1867, B3590). A later layer needs
// w >= 1/255 (B2435-2436 / B4914-4916) and blends with dl_layer_blend; in lobe 1 the coverage
// becomes w + w_k·(1 − w) when the layer's blend mode is 0 and stays for modes 1/2 (B3365-3367
// in block %2623 = blend 0 only, B3264-3268); blend 3 keeps every lane (B3262-3263).
DlLobe dl_add(DlLobe lobe, DlLayer cur, uint flags, float w) {
    DlLobe result_local = lobe;
    if (!lobe.started) {
        result_local.l = cur;
        result_local.w = w;
        result_local.started = true;
        return result_local;
    }
    if (w < 0.003921568859368563) { return result_local; }
    result_local.l = dl_layer_blend(lobe.l, cur, flags, w);
    if ((flags & 3u) == 0u) { result_local.w = lobe.w + w * (1.0 - lobe.w); }
    return result_local;
}

DlLobe dl_lobe_init() {
    return DlLobe_make(DlLayer_make(((float3)(0.0)), 0.0, 0.0, ((float2)(0.0)), 0.0, ((float3)(0.0))), 0.0, false);
}

float3 dl_normal(Surface s, float2 xy) {
    // z = 1 − 0.6·|xy|² (B5202-5209 lobe 0, B5241-5248 lobe 1; F3405-3411), then the tangent frame.
    precise float z = 1.0 - 0.6000000238418579 * dot(xy, xy);
    return mat_apply_normal(s, normalize(float3(xy, z)), 1.0);
}

SurfaceLitCoatAttributes evaluate_material(Surface s) {
    SurfaceLitCoatAttributes a = surface_lit_coat_defaults(s);
    // n = ((rec+40 w0 >> 10) & 7) + 1 (B1126-1129); lobe 0 = k < n (B3671), lobe 1 = k >= n (B1167).
    uint n = ((params.rec40.x >> 10u) & 7u) + 1u;
    uint count = uint(params.layer_count + 0.5);
    DlLobe lobe0 = dl_lobe_init();
    DlLobe lobe1 = dl_lobe_init();

    // Slot 0 = record layer 0, always the lobe-0 base (n >= 1).
    precise float2 uv0 = dl_layer_uv(s, params.s0_words, params.s0_r89);
    if (count > 0u && dl_active(params.s0_words)) {
        DlLayer c0 = dl_layer_local(params.s0_words, params.s0_r86, params.s0_r87, params.s0_r88, params.s0_r89,
            sample_s0_color(uv0), sample_s0_normal(uv0), sample_s0_tint_mask(uv0), sample_s0_emissive(uv0), 1.0);
        lobe0 = dl_add(lobe0, c0, params.s0_words.x, 1.0);
    }
    // Slot 1 = record layer 1: lobe 0 if n > 1, else the lobe-1 base.
    precise float2 uv1 = dl_layer_uv(s, params.s1_words, params.s1_r89);
    if (count > 1u && dl_active(params.s1_words)) {
        bool coat = n <= 1u;
        DlLayer c1 = dl_layer_local(params.s1_words, params.s1_r86, params.s1_r87, params.s1_r88, params.s1_r89,
            sample_s1_color(uv1), sample_s1_normal(uv1), sample_s1_tint_mask(uv1), ((float4)(0.0)), select(coat, 0.0, 1.0));
        precise float w1 = dl_weight(s, params.s1_words.x, 1u, coat, sample_s1_gate(s.uv).r, sample_s1_mask(uv1).r);
        if (coat) { lobe1 = dl_add(lobe1, c1, params.s1_words.x, w1); } else { lobe0 = dl_add(lobe0, c1, params.s1_words.x, w1); }
    }
    // Slot 2 = record layer 2: lobe 0 if n > 2, else lobe 1 (its base when n == 2).
    precise float2 uv2 = dl_layer_uv(s, params.s2_words, params.s2_r89);
    if (count > 2u && dl_active(params.s2_words)) {
        bool coat = n <= 2u;
        DlLayer c2 = dl_layer_local(params.s2_words, params.s2_r86, params.s2_r87, params.s2_r88, params.s2_r89,
            sample_s2_color(uv2), sample_s2_normal(uv2), sample_s2_tint_mask(uv2), ((float4)(0.0)), select(coat, 0.0, 1.0));
        precise float w2 = dl_weight(s, params.s2_words.x, 2u, coat, sample_s2_gate(s.uv).r, sample_s2_mask(uv2).r);
        if (coat) { lobe1 = dl_add(lobe1, c2, params.s2_words.x, w2); } else { lobe0 = dl_add(lobe0, c2, params.s2_words.x, w2); }
    }

    // Lobe 0 (base surface): albedo × instance colour (B6398-6400), S, G, normal, occlusion, emissive.
    a.albedo = lobe0.l.rgb * params.color_factor.rgb;
    a.reflectance = lobe0.l.s;
    a.smoothness = lobe0.l.g;
    a.normal = dl_normal(s, lobe0.l.xy);
    a.occlusion = lobe0.l.o;
    a.emissive = lobe0.l.e;
    // Lobe 1 (coat): its own albedo / S / G / normal / occlusion; emissive added as w·E1
    // (B12507-12509). No instance colour (lobe-1 albedo %7068-7070 = loop A exit, B8705-8707).
    // A record with no layer k >= n leaves w = 0: no coat.
    // Not saturated in the PS (%7090 enters the G / occlusion lerps raw, B9246-9255).
    a.coat_weight = select(lobe1.started, lobe1.w, 0.0);
    a.coat_albedo = lobe1.l.rgb;
    a.coat_reflectance = lobe1.l.s;
    a.coat_smoothness = lobe1.l.g;
    a.coat_normal = dl_normal(s, lobe1.l.xy);
    a.coat_occlusion = select(lobe1.started, lobe1.l.o, 1.0);
    a.emissive += a.coat_weight * lobe1.l.e;
    a.coat_transmittance = params.coat_transmittance.rgb;
    // X from the coat base's flags-bit13 colour (B3127 / B5549, the db35d68c per-layer
    // form of material-layered-transmission.md): T = max(exp2(e·log2(t[L+184].rgb·c²)), 0),
    // e = (rec+44 bit22 ? d : 1)·f16 mid11(L+40), d = bit14 ? max(t[L+188].a·f16 lo11(L+40), 1/255)
    // : 1/255. Using T as X directly (no view-angle power, no energy term) is a preview
    // approximation of the light-loop use (B18740-18755).
    if (n < count && dl_active(params.coat_words) && dl_bit(params.coat_words.x, 13u)) {
        precise float2 coat_uv = dl_layer_uv(s, params.coat_words, params.coat_r89);
        uint flags = params.coat_words.x;
        precise float4 tx = sample_coat_transmission(coat_uv);
        precise float d = 0.003921568859368563;
        if (dl_bit(flags, 14u)) {
            d = max(sample_coat_side(coat_uv).a * dl_packed3(params.coat_r87.z).x, 0.003921568859368563);
        }
        precise float3 c = float3(dl_byte(params.coat_r87.x, 0u), dl_byte(params.coat_r87.x, 1u), dl_byte(params.coat_r87.x, 2u));
        precise float3 v = tx.rgb * c * c;
        precise float e = select(dl_bit(params.rec40.y, 22u), d, 1.0) * dl_packed3(params.coat_r87.z).y;
        a.coat_transmittance = select(v <= ((float3)(0.0)), ((float3)(0.0)), exp2(e * log2(max(v, ((float3)(1e-30))))));
    }
    // Opacity: the 64895a5c prepass coverage of t[first+172].R (material-layer0-opacity.md), times
    // a dissolve factor from per-entity data when layer-0 exec bit0 (64895a5c 524-631; runtime,
    // neutral = fully present). The rule binds the slot only with a coverage prepass.
    a.opacity = sample_s0_opacity_mask(uv0).r;
    return a;
}
