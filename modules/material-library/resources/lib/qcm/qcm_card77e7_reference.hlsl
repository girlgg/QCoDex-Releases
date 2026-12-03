uint2 qcm_card77e7_reference_texture_dimensions(Texture2D<float4> image,uint mip) { uint w,h,levels; image.GetDimensions(mip,w,h,levels); return uint2(w,h); }
// Complete value records and forward-used function declarations.
struct qcm_card77e7_VertexInput {
    [[vk::location(0)]] float3 position : TEXCOORD0;
    [[vk::location(3)]] float4 primary_uv01 : TEXCOORD3;
    [[vk::location(9)]] float4 instance0 : TEXCOORD9;
    [[vk::location(10)]] float4 instance1 : TEXCOORD10;
    [[vk::location(11)]] float4 instance2 : TEXCOORD11;
    [[vk::location(12)]] float4 instance3 : TEXCOORD12;
    [[vk::location(19)]] float4 card_source0 : TEXCOORD19; // corner,nibble,+60 halfUV
    [[vk::location(20)]] float4 card_source1 : TEXCOORD20; // packed+5c bytes24/16/8 minus128
    [[vk::location(21)]] float4 card_source2 : TEXCOORD21; // original+48 QT low/high16
};
struct qcm_card77e7_Varyings {
    float4 clip_position : SV_Position;
    [[vk::location(0)]] float3 reference_world_position : TEXCOORD0;
    [[vk::location(1)]] sample float3 raw_geometric_normal : TEXCOORD1;
    [[vk::location(2)]] sample float2 colour_uv : TEXCOORD2;
    [[vk::location(3)]] float2 coverage_uv : TEXCOORD3;
    [[vk::location(4)]] nointerpolation float3 column0 : TEXCOORD4;
    [[vk::location(5)]] nointerpolation float3 column1 : TEXCOORD5;
    [[vk::location(6)]] nointerpolation float3 column2 : TEXCOORD6;
    [[vk::location(7)]] nointerpolation uint valid : TEXCOORD7;
};
struct qcm_card77e7_Basis { float3 c0; float3 c1; float3 c2; };
struct qcm_card77e7_Footprint { int mip; float2 dx; float2 dy; bool valid; };
struct qcm_card77e7_Local {
    float3 colour; float3 cd; float3 f0; float s; float gloss;
    float3 raw_normal; float depth; float depth_filter;
    float transferred_gloss; float transferred_depth; float selector;
};
qcm_card77e7_Varyings qcm_card77e7_Varyings_make(float4 clip_position, float3 reference_world_position, float3 raw_geometric_normal, float2 colour_uv, float2 coverage_uv, float3 column0, float3 column1, float3 column2, uint valid);
qcm_card77e7_Basis qcm_card77e7_Basis_make(float3 c0, float3 c1, float3 c2);
qcm_card77e7_Footprint qcm_card77e7_Footprint_make(int mip, float2 dx, float2 dy, bool valid);
qcm_card77e7_Local qcm_card77e7_Local_make(float3 colour, float3 cd, float3 f0, float s, float gloss, float3 raw_normal, float depth, float depth_filter, float transferred_gloss, float transferred_depth, float selector);
bool qcm_card77e7_finite3(float3 v);
bool qcm_card77e7_finite4(float4 v);
bool qcm_card77e7_finite2(float2 v);
float3 qcm_card77e7_apply_columns(qcm_card77e7_Basis b, float3 v);
qcm_card77e7_Basis qcm_card77e7_card_basis(float3 bytes_minus128);
float3 qcm_card77e7_primary_raw_normal(float2 split_word);
qcm_card77e7_Varyings qcm_card77e7_invalid_vertex();
float2 qcm_card77e7_dimensions();
qcm_card77e7_Footprint qcm_card77e7_footprint(float2 uv);
float qcm_card77e7_bit_transfer(float value, float coefficient);
qcm_card77e7_Local qcm_card77e7_local(float2 uv, float mip, qcm_card77e7_Basis basis, float3 raw_n, bool front);
uint qcm_card77e7_coverage(float2 uv, qcm_card77e7_Footprint footprint);
// Own PS77e7, VS0793, pre6f796/26fc. No donor source/domain admission.
// requires: mat_core

// Own main sample interpolation / pre perspective centre interpolation.
// Eight locations /20 scalar components; extra slot7 validity is preview only.

qcm_card77e7_Varyings qcm_card77e7_Varyings_make(float4 clip_position, float3 reference_world_position, float3 raw_geometric_normal, float2 colour_uv, float2 coverage_uv, float3 column0, float3 column1, float3 column2, uint valid) { qcm_card77e7_Varyings result_struct = {clip_position, reference_world_position, raw_geometric_normal, colour_uv, coverage_uv, column0, column1, column2, valid}; return result_struct; }

qcm_card77e7_Basis qcm_card77e7_Basis_make(float3 c0, float3 c1, float3 c2) { qcm_card77e7_Basis result_struct = {c0, c1, c2}; return result_struct; }
qcm_card77e7_Footprint qcm_card77e7_Footprint_make(int mip, float2 dx, float2 dy, bool valid) { qcm_card77e7_Footprint result_struct = {mip, dx, dy, valid}; return result_struct; }
qcm_card77e7_Local qcm_card77e7_Local_make(float3 colour, float3 cd, float3 f0, float s, float gloss, float3 raw_normal, float depth, float depth_filter, float transferred_gloss, float transferred_depth, float selector) { qcm_card77e7_Local result_struct = {colour, cd, f0, s, gloss, raw_normal, depth, depth_filter, transferred_gloss, transferred_depth, selector}; return result_struct; }bool qcm_card77e7_finite3(float3 v) {
    return all(abs(v) <= ((float3)(asfloat(0x7f7fffffu))));
}
bool qcm_card77e7_finite4(float4 v) {
    return all(abs(v) <= ((float4)(asfloat(0x7f7fffffu))));
}
bool qcm_card77e7_finite2(float2 v) {
    return all(abs(v) <= ((float2)(asfloat(0x7f7fffffu))));
}
float3 qcm_card77e7_apply_columns(qcm_card77e7_Basis b, float3 v) {
    // Own VS439/440/441 and PS235/236/237: column0 mul then two FMad.
    precise float3 first = v.x * b.c0;
    precise float3 second = mad(((float3)(v.y)), b.c1, first);
    return mad(((float3)(v.z)), b.c2, second);
}
qcm_card77e7_Basis qcm_card77e7_card_basis(float3 bytes_minus128) {
    // Own0793 SSA305..334 / pre26fc corresponding full packed+5c cut.
    // The byte quaternion is not normalized; its w is original sqrt(max()).
    precise float3 q = bytes_minus128 * asfloat(0x3c010204u);
    precise float w = sqrt(max(1.0 - dot(q, q), 0.0));
    precise float dy = q.y * 2.0;
    precise float yy = q.y * dy;
    precise float dz = q.z * 2.0;
    precise float zz = q.z * dz;
    precise float dx = q.x * 2.0;
    precise float xy = dx * q.y;
    precise float zw = dz * w;
    precise float xz = dx * q.z;
    precise float yw = dy * w;
    precise float xx = q.x * dx;
    precise float yz = q.z * dy;
    precise float xw = dx * w;
    return qcm_card77e7_Basis_make(
        float3((1.0 - yy) - zz, xy + zw, xz - yw),
        float3(xy - zw, (1.0 - xx) - zz, yz + xw),
        float3(xz + yw, yz - xw, (1.0 - xx) - yy));
}
float3 qcm_card77e7_primary_raw_normal(float2 split_word) {
    // Own0793 SSA202..255, independent from the packed CARD quaternion.
    // Same bounded pure numeric cut as frozen100 primary_raw_normal, with
    // own selectors228..231 and NORMAL inputs241/249/255 audited independently.
    uint word = uint(split_word.x) | (uint(split_word.y) << 16u);
    precise float a = float(word & 1023u) * asfloat(0x3ab53240u) + asfloat(0xbf3504f3u);
    precise float b = float((word >> 10u) & 1023u) * asfloat(0x3ab53240u) + asfloat(0xbf3504f3u);
    precise float c = float((word >> 20u) & 511u) * asfloat(0x3b355fa3u) + asfloat(0xbf3504f3u);
    precise float d = sqrt(1.0 - clamp(dot(float3(a, b, c),float3(a, b, c)),0.0,1.0));
    precise float4 q = float4(a, b, c, d);
    switch (word >> 30u) {
        case 0u: { q = float4(d, a, b, c);  break; }
        case 1u: { q = float4(a, d, b, c);  break; }
        case 2u: { q = float4(a, b, d, c);  break; }
        default: { break; }
    }
    precise float dy = q.y * 2.0;
    precise float yy = dy * q.y;
    precise float nx = (q.w * q.y + q.z * q.x) * 2.0;
    precise float ny = (dy * q.z) - q.w * (q.x * 2.0);
    precise float nz = (1.0 - (q.x * 2.0) * q.x) - yy;
    return float3(nx, ny, nz);
}
qcm_card77e7_Varyings qcm_card77e7_invalid_vertex() {
    // Rejection, not a fabricated ordinary normal or identity source.
    return qcm_card77e7_Varyings_make(float4(2.0, 2.0, 2.0, 1.0),((float3)(0.0)),
        ((float3)(0.0)),((float2)(0.0)),((float2)(0.0)),
        ((float3)(0.0)),((float3)(0.0)),((float3)(0.0)),0u);
}
float2 qcm_card77e7_dimensions() {
    // T45 slot1. Root requires own selected Native mip0 matching full extent.
    // Engine metrics remove upload padding; generated lower mips/SamplerState are
    // explicitly approximate, never claimed original native mip residency.
    return ((float2)(qcm_card77e7_reference_texture_dimensions(card_t45_texture, 0))) * engine_texture_metrics.values[1].xy;
}
qcm_card77e7_Footprint qcm_card77e7_footprint(float2 uv) {
    // Own main PS266..312 / pre54..100, with declared finite CB368.w=1,
    // CB2 stable derivative scale=1. Keep signed arithmetic right shift.
    precise float2 dx = ddx_fine(uv) * params.reference_filter.y;
    precise float2 dy = ddy_fine(uv) * params.reference_filter.y;
    precise float2 dims = qcm_card77e7_dimensions();
    precise float2 x = dims.x * float2(dx.x, dy.x);
    precise float2 y = dims.y * float2(dx.y, dy.y);
    precise float yy = y.y * y.y + y.x * y.x;
    precise float xy = y.y * x.y + y.x * x.x;
    precise float xx = x.y * x.y + x.x * x.x;
    precise float determinant = yy * xx - xy * xy;
    precise float trace = yy + xx;
    int packed = (8388608 - asint(trace)) + asint(determinant);
    int mip = packed >> 24u;
    // Explicit singular/nonfinite footprint rejection policy. Native fast FP
    // behavior at those inputs is not claimed; no NaN alpha threshold pass.
    bool valid = qcm_card77e7_finite2(dx) && qcm_card77e7_finite2(dy)
        && qcm_card77e7_finite2(dims) && all(dims > ((float2)(0.0)))
        && determinant > 0.0 && trace > 0.0
        && qcm_card77e7_finite2(float2(determinant, trace));
    return qcm_card77e7_Footprint_make(mip,dx,dy,valid);
}
float qcm_card77e7_bit_transfer(float value, float coefficient) {
    // Own1519..1525/1528..1534, exact signed integer fit sequence.
    // coefficient1 is NOT a bit identity: integer-to-float rounds first.
    // Own finite UNORM in[0,1] and fixed coefficient1 are conversion-safe.
    int signed_bits = asint(value);
    precise float as_float = float(signed_bits);
    precise float centred = as_float - asfloat(0x4e7dfc4au);
    precise float scaled = coefficient * centred;
    precise float restored = scaled + asfloat(0x4e7dfc4au);
    return asfloat(int(restored));
}
qcm_card77e7_Local qcm_card77e7_local(float2 uv, float mip, qcm_card77e7_Basis basis, float3 raw_n, bool front) {
    // Own PS336/392/421/447, four eager actual samplings at same originalLOD.
    precise float4 normal_sample = sample_card_t45_level(uv,mip);
    precise float4 colour_sample = sample_card_t44_level(uv,mip);
    precise float s = sample_card_t47_level(uv,mip).r;
    precise float depth = sample_card_t48_level(uv,mip).r;
    precise float3 selected = qcm_card77e7_apply_columns(basis,normal_sample.rgb*2.0-((float3)(1.0)));
    precise float3 face_n = select(front, raw_n, -raw_n);
    precise float3 reflected = selected - (dot(face_n,selected)*2.0)*face_n;
    precise float3 normal = select(front, selected, reflected); // no normalization before reflection
    precise float metal = clamp(s-asfloat(0x3dcccccdu),0.0,1.0) * asfloat(0x3f8e38e4u);
    precise float dielectric = min(s,asfloat(0x3dcccccdu));
    precise float3 cd = clamp(clamp(1.0-metal,0.0,1.0)*colour_sample.rgb,((float3)(0.0)),((float3)(1.0)));
    precise float3 f0 = clamp(metal*colour_sample.rgb+((float3)(dielectric)),((float3)(0.0)),((float3)(1.0)));
    precise float dx = ddx_coarse(depth);
    precise float dy = ddy_coarse(depth);
    precise float magnitude = sqrt(dy*dy + dx*dx);
    precise float material_filter = clamp(1.0-params.reference_filter.x*magnitude,0.0,1.0);
    precise float transferred_gloss = qcm_card77e7_bit_transfer(colour_sample.a,params.reference_transfer.x);
    precise float transferred_depth = qcm_card77e7_bit_transfer(depth,params.reference_transfer.y);
    precise float selector = params.reference_transfer.z * clamp(1.0-transferred_depth,0.0,1.0);
    // NoNativeOverlay provides empty dispatch -> own1486/2019. The local
    // transfer/filter/selector remain evaluated/carried; not original dead
    // inputs, not an invented AO. Baseline2030 is RAW colour_sample.a.
    return qcm_card77e7_Local_make(colour_sample.rgb,cd,f0,s,colour_sample.a,
        normal,depth,material_filter,transferred_gloss,transferred_depth,selector);
}
uint qcm_card77e7_coverage(float2 uv, qcm_card77e7_Footprint footprint) {
    // Own pre6f796 SSA105..209. Pre CARD_BARY_AND_TILE.zw are literal0.
    precise float inverse_tile = 1.0/asfloat(params.c61.w);
    int margin_base = (footprint.mip << 23u) + 2130706432;
    precise float2 dims = qcm_card77e7_dimensions();
    precise float2 margin = float2(asfloat(margin_base-asint(dims.x)), asfloat(margin_base-asint(dims.y)));
    precise float2 centre = float2(inverse_tile*0.5, 0.5);
    precise float2 extent = float2(inverse_tile*0.5, 0.5) - margin;
    uint mask = 0u;
    bool finite = footprint.valid && qcm_card77e7_finite2(margin)
        && qcm_card77e7_finite2(extent);
    for (uint i = 0u; i<4u; i+=1u) {
        // Original CB2[15].w four 2-bit offset pairs unknown. Named engine4
        // finite offsets replace only that writer, not original alpha math.
        precise float2 offset = engine_sample_offset(4u,i);
        precise float2 first = uv + offset.x*footprint.dx;
        precise float2 sample_uv = first + offset.y*footprint.dy;
        precise float sample_alpha = sample_card_t45_level(sample_uv,float(footprint.mip)).a;
        bool outside = any(abs(sample_uv-centre)>extent);
        precise float alpha = select(outside, 0.0, sample_alpha);
        finite = finite && qcm_card77e7_finite2(sample_uv)
            && abs(sample_alpha)<=asfloat(0x7f7fffffu);
        // Own threshold inclusive, not other CARD's strictgreater variant.
        if (alpha >= asfloat(0x3f008081u)) { mask |= 1u<<i; }
    }
    if (!finite) { return 0u; }
    uint samples = max(frame.light_count.z,1u);
    if (samples==4u) { return mask; }
    if (samples==1u) { return select(mask!=0u, 0xffffffffu, 0u); }
    return 0u; // only declared1/4 sample reference domains
}