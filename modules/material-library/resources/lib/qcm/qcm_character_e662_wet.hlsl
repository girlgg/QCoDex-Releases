// Own PS e6626482: source-observable finite sentinel/no-weather material.
// requires: qcm_character_e662_surface
// Source SSA numbers refer exclusively to own-e662.txt. No native/fast claim.
struct qcm_E662WetMaterial {
    float3 diffuse; float3 f0; float3 normal; float3 mfp;
    float smoothness; float visibility; float aux; float amount; float threshold;
    float film; float coverage; uint computed; uint issues;
};
struct qcm_E662WetFrame {
    uint packed_rg4918; uint packed_hb4919; float coverage4917;
    float3 position4924; uint class4838; uint flags4836;
    uint computed; uint issues;
};
struct qcm_E662WordReference { float value; uint issues; };
struct qcm_E662HalfReference { uint word; uint issues; };

// Original nsw integer reciprocal, never replaced by floating 1/x.
// Admission tests the actual defined signed subtraction, then finite result.
qcm_E662WordReference qcm_e662_reciprocal_word(float x) {
    qcm_E662WordReference r = (qcm_E662WordReference)0;
    if (!qcm_e662_finite(x)) { r.issues=qcm_e662_NONFINITE; return r; }
    int word = asint(x);
    if (word < -17624637) { r.issues=qcm_e662_DOMAIN; return r; }
    r.value=asfloat(2129859010-word);
    if (!qcm_e662_finite(r.value)) { r.issues=qcm_e662_NONFINITE; }
    return r;
}
// Normative RTZ normal-output / signed-zero word producer. Original opcode130
// native fast conversion remains unverified. Independent of PS582 qualifications.
qcm_E662HalfReference qcm_e662_half_rtz(float x) {
    qcm_E662HalfReference r = (qcm_E662HalfReference)0;
    uint word = asuint(x); uint magnitude = word&0x7fffffffu;
    uint exponent = (magnitude>>23u)&255u;
    if (exponent==255u) { r.issues=qcm_e662_NONFINITE; return r; }
    if (magnitude!=0u && (magnitude<0x38800000u || magnitude>0x477fe000u)) {
        r.issues=qcm_e662_DOMAIN; return r;
    }
    uint sign = (word>>16u)&0x8000u;
    if (magnitude==0u) { r.word=sign; return r; }
    r.word=sign|((exponent-112u)<<10u)|((magnitude&0x7fffffu)>>13u);
    return r;
}
// 4764..4809, with first-profile bit31-clear => source phi3655 literal0.
// Scene class602 and scene24 bit4 are independent selections.
qcm_E662WetMaterial qcm_e662_mfp_material(qcm_E662Post p, qcm_E662Surface local, uint4 prefix4764, bool class602, uint scene24x) {
    qcm_E662WetMaterial r = (qcm_E662WetMaterial)0;
    r.issues=p.issues|local.issues;
    if (p.computed!=1u || local.computed!=1u) { r.issues|=qcm_e662_MISSING; return r; }
    // Preserve global/camo parent cut; bit31 needs original unbounded descriptor sample.
    if ((prefix4764.x&0x80000000u)!=0u) { r.issues|=qcm_e662_UNSUPPORTED; return r; }
    r.diffuse=p.diffuse4751; r.f0=p.f04760; r.normal=p.normal3887;
    r.mfp=local.mfp3263; r.smoothness=p.g4763; r.visibility=p.visibility4734;
    r.aux=local.aux3262; r.amount=local.amount3270; r.threshold=local.threshold3266;
    r.film=local.film3271;
    if ((prefix4764.x&131072u)!=0u) {
        precise float maximum4769 = max(p.diffuse4751.y,p.diffuse4751.z);
        precise float maximum4770 = max(p.diffuse4751.x,maximum4769);
        precise float reciprocal4777 = 0.0;
        if (maximum4770>0.0) {
            qcm_E662WordReference word4775 = qcm_e662_reciprocal_word(maximum4770);
            r.issues|=word4775.issues; reciprocal4777=word4775.value;
        }
        precise float3 product4778 = p.diffuse4751*local.mfp3263;
        r.mfp=product4778*reciprocal4777;
        if (!qcm_e662_finite3(product4778)) { r.issues|=qcm_e662_NONFINITE; }
    }
    precise float red4789 = p.colour3831.x+0.0;
    precise float luma4790 = dot(p.diffuse4751,float3(asfloat(0x3e59b3d0u), asfloat(0x3f371759u), asfloat(0x3d93dd98u)));
    if (class602) { r.diffuse=float3(red4789, luma4790, 1.0); }
    if ((scene24x&16u)!=0u) { r.diffuse=max(p.diffuse4751,((float3)(red4789))); }
    precise float luma4806 = dot(r.mfp,float3(asfloat(0x3e59b3d0u), asfloat(0x3f371759u), asfloat(0x3d93dd98u)));
    if (class602) { r.mfp=((float3)(luma4806)); }
    if (!qcm_e662_finite(red4789)||!qcm_e662_finite(luma4790)||!qcm_e662_finite(luma4806)
        ||!qcm_e662_finite3(r.diffuse)||!qcm_e662_finite3(r.mfp)) { r.issues|=qcm_e662_NONFINITE; }
    if (r.issues==0u) { r.computed=1u; }
    return r;
}

// 243..280: actual SV XY/W with separate authored camera/scene semantics.
// No generic world-position inversion; source statement order retained.
struct qcm_E662RelativePosition { float2 screen246; float3 position276; uint issues; };
qcm_E662RelativePosition qcm_e662_relative_position(float4 fragment, float camera9x, float2 camera8zw, float3 scene134, float3 scene135, float3 scene136) {
    qcm_E662RelativePosition r = (qcm_E662RelativePosition)0;
    precise float scaled118 = camera9x*fragment.x; precise float scaled119 = camera9x*fragment.y;
    precise float uv246 = camera8zw.x*scaled118; precise float uv248 = camera8zw.y*scaled119;
    precise float doubled247 = uv246*2.0; precise float doubled249 = uv248*2.0;
    precise float x250 = 1.0-doubled247; precise float y251 = 1.0-doubled249;
    precise float3 x256 = scene134*x250; precise float3 y263 = scene135*y251;
    precise float3 sum270 = scene136+x256; precise float3 sum271 = sum270+y263;
    r.position276=sum271*fragment.w; r.screen246=float2(uv246, uv248);
    if (!qcm_e662_finite2(fragment.xy)||!qcm_e662_finite(fragment.w)||!qcm_e662_finite(camera9x)||!qcm_e662_finite2(camera8zw)
        ||!qcm_e662_finite3(scene134)||!qcm_e662_finite3(scene135)||!qcm_e662_finite3(scene136)
        ||!qcm_e662_finite(scaled118)||!qcm_e662_finite(scaled119)||!qcm_e662_finite2(r.screen246)
        ||!qcm_e662_finite(doubled247)||!qcm_e662_finite(doubled249)||!qcm_e662_finite(x250)||!qcm_e662_finite(y251)
        ||!qcm_e662_finite3(x256)||!qcm_e662_finite3(y263)||!qcm_e662_finite3(sum270)
        ||!qcm_e662_finite3(sum271)||!qcm_e662_finite3(r.position276)) { r.issues=qcm_e662_NONFINITE; }
    return r;
}

// 4871..4915. Already sampled distinct scatter/absorb endpoints, own source order.
qcm_E662WetFrame qcm_e662_field_pack(qcm_E662WetFrame f, float3 relative276, float height4868, float3 scatter4880, float3 absorb4884, float2 scene473zw, float scene196z) {
    qcm_E662WetFrame r = f; r.computed=0u;
    precise float scaled4873 = scene473zw.x*height4868;
    precise float added4875 = scaled4873+scene473zw.y;
    precise float height4878 = added4875-scene196z;
    precise float3 sum4887 = absorb4884+scatter4880;
    if (!qcm_e662_finite(height4868)||!qcm_e662_finite3(scatter4880)||!qcm_e662_finite3(absorb4884)
        ||!qcm_e662_finite2(scene473zw)||!qcm_e662_finite(scene196z)||!qcm_e662_finite(scaled4873)
        ||!qcm_e662_finite(added4875)||!qcm_e662_finite(height4878)||!qcm_e662_finite3(sum4887)) { r.issues|=qcm_e662_NONFINITE; }
    qcm_E662HalfReference red4890 = qcm_e662_half_rtz(sum4887.x);
    qcm_E662HalfReference green4891 = qcm_e662_half_rtz(sum4887.y);
    r.issues|=red4890.issues|green4891.issues;
    r.packed_rg4918=(green4891.word<<16u)|red4890.word;
    uint height4898 = 64504u;
    if (height4878 > -65280.0) {
        qcm_E662HalfReference half4896 = qcm_e662_half_rtz(height4878); r.issues|=half4896.issues; height4898=half4896.word;
    }
    qcm_E662HalfReference blue4899 = qcm_e662_half_rtz(sum4887.z); r.issues|=blue4899.issues;
    r.packed_hb4919=(blue4899.word<<16u)|height4898;
    if (r.issues!=0u) { return r; }
    precise float height4908 = qcm_e662_half(height4898);
    precise float delta4909 = height4908-relative276.z;
    precise float sat4910 = clamp(delta4909,0.0,1.0);
    precise float multiplied4913 = sat4910*f.coverage4917;
    r.coverage4917=select(f.class4838==3u, 1.0, multiplied4913);
    if (!qcm_e662_finite(delta4909)||!qcm_e662_finite(multiplied4913)) { r.issues|=qcm_e662_NONFINITE; }
    if (r.issues==0u) { r.computed=1u; }
    return r;
}

// 6020 sentinel phi -> 6051..6141 -> no-weather6459 -> 6611.
// class/frame producers and same-source original coverage must already succeed.
// Weather request is rejected exactly at label6142; no successful weather value invented.
qcm_E662WetMaterial qcm_e662_wet_finish(qcm_E662WetMaterial rin, qcm_E662WetMaterial m, qcm_E662Post p, float3 negative_view, float3 front_normal, float ndot, float coverage_complement, float smooth_complement, float wet, float falloff, float maximum, float rain);
qcm_E662WetMaterial qcm_e662_wet_no_weather(qcm_E662WetMaterial m, qcm_E662Post p, qcm_E662WetFrame f, float3 negative_view669, float3 front_object281, uint4 prefix6056, uint4 raw83, float3 camera6_third, float3 scene624, float scene649x, uint scene619x) {
    qcm_E662WetMaterial r = m; r.computed=0u; r.coverage=f.coverage4917;
    r.issues|=f.issues|p.issues;
    if (m.computed!=1u || p.computed!=1u || f.computed!=1u) { r.issues|=qcm_e662_MISSING; return r; }
    if (!qcm_e662_finite(f.coverage4917)) { r.issues|=qcm_e662_NONFINITE; return r; }
    if (f.coverage4917==0.0) { r.computed=1u; return r; }
    precise float ndot6052 = dot(negative_view669,p.normal3887);
    precise float complement6053 = 1.0-f.coverage4917;
    precise float up6054 = dot(front_object281,float3(0.0, 0.0, 1.0));
    precise float up6055 = clamp(up6054,0.0,1.0);
    uint category6059 = (prefix6056.w>>3u)&15u;
    precise float sminus4742 = p.s4731+asfloat(0xbdcccccdu);
    precise float scaled6060 = sminus4742*10.0; precise float sat6061 = clamp(scaled6060,0.0,1.0);
    precise float doubled6062 = sat6061*2.0; precise float subtract6063 = 3.0-doubled6062;
    precise float square6064 = sat6061*sat6061; precise float polynomial6065 = square6064*subtract6063;
    precise float complement6066 = 1.0-polynomial6065;
    precise float input6070 = asfloat(raw83.y);
    if (!qcm_e662_finite3(negative_view669)||!qcm_e662_finite3(front_object281)
        ||!qcm_e662_finite(ndot6052)||!qcm_e662_finite(complement6053)||!qcm_e662_finite(up6054)
        ||!qcm_e662_finite(sminus4742)||!qcm_e662_finite(scaled6060)||!qcm_e662_finite(polynomial6065)
        ||!qcm_e662_finite(input6070)) { r.issues|=qcm_e662_NONFINITE; return r; }
    precise float wet6095 = input6070;
    if (input6070<0.0) {
        precise float input6074 = asfloat(raw83.x);
        if (!qcm_e662_finite(input6074)) { r.issues|=qcm_e662_NONFINITE; return r; }
        precise float selected6083 = input6074;
        if (input6074<0.0) {
            // Original add nsw(-1) followed by unsigned >9, including category0.
            uint previous6077 = asuint(int(category6059)-1);
            bool rejected6080 = (category6059==11u)||(previous6077>9u);
            selected6083=select(rejected6080, 0.0, 1.0);
        }
        precise float complement6084 = 1.0-m.smoothness;
        precise float scaled6085 = selected6083*complement6084;
        precise float added6086 = scaled6085+m.smoothness;
        precise float complement6087 = 1.0-added6086;
        precise float aux6088 = complement6087*m.aux;
        precise float difference6089 = asfloat(0x3f19999au)-added6086;
        precise float difference6090 = difference6089-aux6088;
        precise float scaled6091 = difference6090*asfloat(0x40555555u);
        precise float sat6092 = clamp(scaled6091,0.0,1.0);
        wet6095=sat6092*complement6066;
        if (!qcm_e662_finite(scaled6085)||!qcm_e662_finite(added6086)||!qcm_e662_finite(aux6088)
            ||!qcm_e662_finite(difference6090)||!qcm_e662_finite(scaled6091)||!qcm_e662_finite(wet6095)) { r.issues|=qcm_e662_NONFINITE; }
    }
    precise float3 delta6100 = f.position4924-camera6_third;
    precise float x6103 = delta6100.x*delta6100.x; precise float y6104 = delta6100.y*delta6100.y;
    precise float xy6105 = x6103+y6104; precise float z6106 = delta6100.z*delta6100.z;
    precise float square6107 = xy6105+z6106;
    if (!qcm_e662_finite3(camera6_third)||!qcm_e662_finite3(delta6100)||!qcm_e662_finite(x6103)
        ||!qcm_e662_finite(y6104)||!qcm_e662_finite(xy6105)||!qcm_e662_finite(z6106)||!qcm_e662_finite(square6107)
        ||!qcm_e662_finite3(scene624)||!qcm_e662_finite(scene649x)) { r.issues|=qcm_e662_NONFINITE; return r; }
    if (square6107<0.0) { r.issues|=qcm_e662_DOMAIN; return r; }
    precise float distance6108 = sqrt(square6107);
    precise float falloff6119 = 0.0;
    if (!(distance6108>scene624.x)) {
        precise float mad6115 = mad(distance6108,scene624.y,scene624.z);
        precise float sat6116 = clamp(mad6115,0.0,1.0); falloff6119=1.0-sat6116;
        if (!qcm_e662_finite(mad6115)) { r.issues|=qcm_e662_NONFINITE; }
    }
    precise float maximum6120 = max(f.coverage4917,f.coverage4917);
    precise float coverage6121 = max(maximum6120,0.0);
    precise float rain6463 = 0.0; // Original6118->6459 phi; no weather-distance branch.
    if (distance6108<scene649x) {
        uint weather6128 = scene619x&6u;
        precise float weather6130 = select(weather6128!=0u, 1.0, 0.0);
        precise float select6134 = select((p.s4731>asfloat(0x3dcccccdu))||(wet6095<0.75), 1.0, 0.0);
        precise float mul6135 = select6134*complement6053; precise float mul6136 = mul6135*weather6130;
        precise float mul6137 = coverage6121*asfloat(0x409fffffu);
        precise float add6138 = mul6137+asfloat(0xbfffffffu);
        precise float sat6139 = clamp(add6138,0.0,1.0); precise float request6140 = min(mul6136,sat6139);
        if (!qcm_e662_finite(mul6135)||!qcm_e662_finite(mul6136)||!qcm_e662_finite(mul6137)||!qcm_e662_finite(add6138)) {
            r.issues|=qcm_e662_NONFINITE;
        }
        if (request6140>0.0) { r.issues|=qcm_e662_UNSUPPORTED; return r; }
        precise float rain6454 = 0.0; // Original6125->6453 zero-weather phi, not an authored input.
        rain6463=max(0.0,rain6454); // Original6458 executes on this path.
    }
    // Original no-weather phis6454/6463 are literal0. They do not skip executed math.
    precise float scaled6464 = rain6463*asfloat(0x42a9ffffu);
    precise float added6465 = scaled6464+asfloat(0xbeaaaaaau);
    precise float sat6466 = clamp(added6465,0.0,1.0); precise float maximum6467 = max(coverage6121,sat6466);
    precise float3 product6468 = m.diffuse*asfloat(0x3f515c31u);
    precise float3 added6471 = product6468+((float3)(asfloat(0x3e40efddu)));
    precise float3 product6472 = added6471*m.diffuse;
    precise float3 added6473 = product6472+((float3)(asfloat(0x3c887301u)));
    precise float3 sat6480 = clamp(added6473,((float3)(0.0)),((float3)(1.0)));
    precise float3 delta6483 = sat6480-m.diffuse; precise float scaled6486 = maximum6467*wet6095;
    precise float3 product6487 = delta6483*scaled6486; r.diffuse=product6487+m.diffuse;
    if (!qcm_e662_finite3(product6468)||!qcm_e662_finite3(added6471)||!qcm_e662_finite3(product6472)
        ||!qcm_e662_finite3(added6473)||!qcm_e662_finite3(delta6483)||!qcm_e662_finite(scaled6486)
        ||!qcm_e662_finite3(product6487)||!qcm_e662_finite3(r.diffuse)) { r.issues|=qcm_e662_NONFINITE; }
    if ((falloff6119==0.0)||(f.coverage4917==1.0)) {
        if (r.issues==0u) { r.computed=1u; } return r;
    }
    // Remaining 6496..6596 exact scalar statement graph inserted below.
    if (r.issues!=0u) { return r; }
    return qcm_e662_wet_finish(r,m,p,negative_view669,front_object281,ndot6052,
        complement6053,complement6066,wet6095,falloff6119,maximum6467,rain6463);
}

// Own6497..6596 scalar statement graph. No algebraic simplification or nativefast grant.
qcm_E662WetMaterial qcm_e662_wet_finish(qcm_E662WetMaterial rin, qcm_E662WetMaterial m, qcm_E662Post p, float3 negative_view, float3 front_normal, float ndot, float coverage_complement, float smooth_complement, float wet, float falloff, float maximum, float rain) {
    qcm_E662WetMaterial r = rin;
    precise float v6021 = m.f0.x; precise float v6022 = m.f0.y; precise float v6023 = m.f0.z;
    precise float v6027 = m.normal.x; precise float v6028 = m.normal.y; precise float v6029 = m.normal.z;
    precise float v6033 = m.smoothness; precise float v6034 = m.visibility; precise float v6035 = m.threshold;
    precise float v4735 = m.aux; precise float v4736 = m.amount;
    precise float v6052 = ndot; precise float v6053 = coverage_complement; precise float v6066 = smooth_complement;
    precise float v6095 = wet; precise float v6119 = falloff; precise float v6467 = maximum; precise float v6463 = rain;
    precise float v6460 = front_normal.x; precise float v6461 = front_normal.y; precise float v6462 = front_normal.z;
    precise float v6497 = clamp(v6467,0.0,1.0); // %6497
    if (!qcm_e662_finite(v6497)) { r.issues|=qcm_e662_NONFINITE; return r; }
    int v6498 = asint(v6021); // %6498
    int v6499 = v6498 >> 1u; // %6499
    if (v6499 > 1614995978) { r.issues|=qcm_e662_DOMAIN; return r; }
    int v6500 = v6499 + 532487669; // %6500
    precise float v6501 = asfloat(v6500); // %6501
    if (!qcm_e662_finite(v6501)) { r.issues|=qcm_e662_NONFINITE; return r; }
    precise float v6502 = 1.0 - v6501; // %6502
    if (!qcm_e662_finite(v6502)) { r.issues|=qcm_e662_NONFINITE; return r; }
    int v6503 = asint(v6502); // %6503
    if (v6503 < -17624637) { r.issues|=qcm_e662_DOMAIN; return r; }
    int v6504 = 2129859010 - v6503; // %6504
    precise float v6505 = asfloat(v6504); // %6505
    if (!qcm_e662_finite(v6505)) { r.issues|=qcm_e662_NONFINITE; return r; }
    precise float v6506 = v6505 * 2.0; // %6506
    if (!qcm_e662_finite(v6506)) { r.issues|=qcm_e662_NONFINITE; return r; }
    int v6507 = asint(v6022); // %6507
    int v6508 = v6507 >> 1u; // %6508
    if (v6508 > 1614995978) { r.issues|=qcm_e662_DOMAIN; return r; }
    int v6509 = v6508 + 532487669; // %6509
    precise float v6510 = asfloat(v6509); // %6510
    if (!qcm_e662_finite(v6510)) { r.issues|=qcm_e662_NONFINITE; return r; }
    precise float v6511 = 1.0 - v6510; // %6511
    if (!qcm_e662_finite(v6511)) { r.issues|=qcm_e662_NONFINITE; return r; }
    int v6512 = asint(v6511); // %6512
    if (v6512 < -17624637) { r.issues|=qcm_e662_DOMAIN; return r; }
    int v6513 = 2129859010 - v6512; // %6513
    precise float v6514 = asfloat(v6513); // %6514
    if (!qcm_e662_finite(v6514)) { r.issues|=qcm_e662_NONFINITE; return r; }
    precise float v6515 = v6514 * 2.0; // %6515
    if (!qcm_e662_finite(v6515)) { r.issues|=qcm_e662_NONFINITE; return r; }
    int v6516 = asint(v6023); // %6516
    int v6517 = v6516 >> 1u; // %6517
    if (v6517 > 1614995978) { r.issues|=qcm_e662_DOMAIN; return r; }
    int v6518 = v6517 + 532487669; // %6518
    precise float v6519 = asfloat(v6518); // %6519
    if (!qcm_e662_finite(v6519)) { r.issues|=qcm_e662_NONFINITE; return r; }
    precise float v6520 = 1.0 - v6519; // %6520
    if (!qcm_e662_finite(v6520)) { r.issues|=qcm_e662_NONFINITE; return r; }
    int v6521 = asint(v6520); // %6521
    if (v6521 < -17624637) { r.issues|=qcm_e662_DOMAIN; return r; }
    int v6522 = 2129859010 - v6521; // %6522
    precise float v6523 = asfloat(v6522); // %6523
    if (!qcm_e662_finite(v6523)) { r.issues|=qcm_e662_NONFINITE; return r; }
    precise float v6524 = v6523 * 2.0; // %6524
    if (!qcm_e662_finite(v6524)) { r.issues|=qcm_e662_NONFINITE; return r; }
    precise float v6525 = asfloat(0x40154fdfu) - v6506; // %6525
    if (!qcm_e662_finite(v6525)) { r.issues|=qcm_e662_NONFINITE; return r; }
    precise float v6526 = v6506 + asfloat(0x3eaa7ef8u); // %6526
    if (!qcm_e662_finite(v6526)) { r.issues|=qcm_e662_NONFINITE; return r; }
    int v6527 = asint(v6526); // %6527
    if (v6527 < -17624637) { r.issues|=qcm_e662_DOMAIN; return r; }
    int v6528 = 2129859010 - v6527; // %6528
    precise float v6529 = asfloat(v6528); // %6529
    if (!qcm_e662_finite(v6529)) { r.issues|=qcm_e662_NONFINITE; return r; }
    precise float v6530 = v6529 * v6525; // %6530
    if (!qcm_e662_finite(v6530)) { r.issues|=qcm_e662_NONFINITE; return r; }
    precise float v6531 = v6530 * v6530; // %6531
    if (!qcm_e662_finite(v6531)) { r.issues|=qcm_e662_NONFINITE; return r; }
    precise float v6532 = asfloat(0x40154fdfu) - v6515; // %6532
    if (!qcm_e662_finite(v6532)) { r.issues|=qcm_e662_NONFINITE; return r; }
    precise float v6533 = v6515 + asfloat(0x3eaa7ef8u); // %6533
    if (!qcm_e662_finite(v6533)) { r.issues|=qcm_e662_NONFINITE; return r; }
    int v6534 = asint(v6533); // %6534
    if (v6534 < -17624637) { r.issues|=qcm_e662_DOMAIN; return r; }
    int v6535 = 2129859010 - v6534; // %6535
    precise float v6536 = asfloat(v6535); // %6536
    if (!qcm_e662_finite(v6536)) { r.issues|=qcm_e662_NONFINITE; return r; }
    precise float v6537 = v6536 * v6532; // %6537
    if (!qcm_e662_finite(v6537)) { r.issues|=qcm_e662_NONFINITE; return r; }
    precise float v6538 = v6537 * v6537; // %6538
    if (!qcm_e662_finite(v6538)) { r.issues|=qcm_e662_NONFINITE; return r; }
    precise float v6539 = asfloat(0x40154fdfu) - v6524; // %6539
    if (!qcm_e662_finite(v6539)) { r.issues|=qcm_e662_NONFINITE; return r; }
    precise float v6540 = v6524 + asfloat(0x3eaa7ef8u); // %6540
    if (!qcm_e662_finite(v6540)) { r.issues|=qcm_e662_NONFINITE; return r; }
    int v6541 = asint(v6540); // %6541
    if (v6541 < -17624637) { r.issues|=qcm_e662_DOMAIN; return r; }
    int v6542 = 2129859010 - v6541; // %6542
    precise float v6543 = asfloat(v6542); // %6543
    if (!qcm_e662_finite(v6543)) { r.issues|=qcm_e662_NONFINITE; return r; }
    precise float v6544 = v6543 * v6539; // %6544
    if (!qcm_e662_finite(v6544)) { r.issues|=qcm_e662_NONFINITE; return r; }
    precise float v6545 = v6544 * v6544; // %6545
    if (!qcm_e662_finite(v6545)) { r.issues|=qcm_e662_NONFINITE; return r; }
    precise float v6546 = max(asfloat(0x3ccccccdu),v6531); // %6546
    if (!qcm_e662_finite(v6546)) { r.issues|=qcm_e662_NONFINITE; return r; }
    precise float v6547 = max(asfloat(0x3ccccccdu),v6538); // %6547
    if (!qcm_e662_finite(v6547)) { r.issues|=qcm_e662_NONFINITE; return r; }
    precise float v6548 = max(asfloat(0x3ccccccdu),v6545); // %6548
    if (!qcm_e662_finite(v6548)) { r.issues|=qcm_e662_NONFINITE; return r; }
    precise float v6549 = 1.0 - v6052; // %6549
    if (!qcm_e662_finite(v6549)) { r.issues|=qcm_e662_NONFINITE; return r; }
    precise float v6550 = v6549 + v6066; // %6550
    if (!qcm_e662_finite(v6550)) { r.issues|=qcm_e662_NONFINITE; return r; }
    precise float v6551 = clamp(v6550,0.0,1.0); // %6551
    if (!qcm_e662_finite(v6551)) { r.issues|=qcm_e662_NONFINITE; return r; }
    precise float v6552 = v6053 * -0.5; // %6552
    if (!qcm_e662_finite(v6552)) { r.issues|=qcm_e662_NONFINITE; return r; }
    precise float v6553 = v6552 * v6095; // %6553
    if (!qcm_e662_finite(v6553)) { r.issues|=qcm_e662_NONFINITE; return r; }
    precise float v6554 = v6553 * v6119; // %6554
    if (!qcm_e662_finite(v6554)) { r.issues|=qcm_e662_NONFINITE; return r; }
    precise float v6555 = v6554 * v6497; // %6555
    if (!qcm_e662_finite(v6555)) { r.issues|=qcm_e662_NONFINITE; return r; }
    precise float v6556 = v6555 + 1.0; // %6556
    if (!qcm_e662_finite(v6556)) { r.issues|=qcm_e662_NONFINITE; return r; }
    precise float v6557 = v6033 + -1.0; // %6557
    if (!qcm_e662_finite(v6557)) { r.issues|=qcm_e662_NONFINITE; return r; }
    precise float v6558 = v6556 * v6557; // %6558
    if (!qcm_e662_finite(v6558)) { r.issues|=qcm_e662_NONFINITE; return r; }
    precise float v6559 = v6558 + 1.0; // %6559
    if (!qcm_e662_finite(v6559)) { r.issues|=qcm_e662_NONFINITE; return r; }
    precise float v6560 = v6546 - v6021; // %6560
    if (!qcm_e662_finite(v6560)) { r.issues|=qcm_e662_NONFINITE; return r; }
    precise float v6561 = v6547 - v6022; // %6561
    if (!qcm_e662_finite(v6561)) { r.issues|=qcm_e662_NONFINITE; return r; }
    precise float v6562 = v6548 - v6023; // %6562
    if (!qcm_e662_finite(v6562)) { r.issues|=qcm_e662_NONFINITE; return r; }
    precise float v6563 = v6560 * v6463; // %6563
    if (!qcm_e662_finite(v6563)) { r.issues|=qcm_e662_NONFINITE; return r; }
    precise float v6564 = v6561 * v6463; // %6564
    if (!qcm_e662_finite(v6564)) { r.issues|=qcm_e662_NONFINITE; return r; }
    precise float v6565 = v6562 * v6463; // %6565
    if (!qcm_e662_finite(v6565)) { r.issues|=qcm_e662_NONFINITE; return r; }
    precise float v6566 = v6563 + v6021; // %6566
    if (!qcm_e662_finite(v6566)) { r.issues|=qcm_e662_NONFINITE; return r; }
    precise float v6567 = v6564 + v6022; // %6567
    if (!qcm_e662_finite(v6567)) { r.issues|=qcm_e662_NONFINITE; return r; }
    precise float v6568 = v6565 + v6023; // %6568
    if (!qcm_e662_finite(v6568)) { r.issues|=qcm_e662_NONFINITE; return r; }
    precise float v6569 = v6460 - v6027; // %6569
    if (!qcm_e662_finite(v6569)) { r.issues|=qcm_e662_NONFINITE; return r; }
    precise float v6570 = v6461 - v6028; // %6570
    if (!qcm_e662_finite(v6570)) { r.issues|=qcm_e662_NONFINITE; return r; }
    precise float v6571 = v6462 - v6029; // %6571
    if (!qcm_e662_finite(v6571)) { r.issues|=qcm_e662_NONFINITE; return r; }
    precise float v6572 = v6463 * v6569; // %6572
    if (!qcm_e662_finite(v6572)) { r.issues|=qcm_e662_NONFINITE; return r; }
    precise float v6573 = v6463 * v6570; // %6573
    if (!qcm_e662_finite(v6573)) { r.issues|=qcm_e662_NONFINITE; return r; }
    precise float v6574 = v6463 * v6571; // %6574
    if (!qcm_e662_finite(v6574)) { r.issues|=qcm_e662_NONFINITE; return r; }
    precise float v6575 = v6572 + v6027; // %6575
    if (!qcm_e662_finite(v6575)) { r.issues|=qcm_e662_NONFINITE; return r; }
    precise float v6576 = v6573 + v6028; // %6576
    if (!qcm_e662_finite(v6576)) { r.issues|=qcm_e662_NONFINITE; return r; }
    precise float v6577 = v6574 + v6029; // %6577
    if (!qcm_e662_finite(v6577)) { r.issues|=qcm_e662_NONFINITE; return r; }
    precise float v6578 = v6551 * v6463; // %6578
    if (!qcm_e662_finite(v6578)) { r.issues|=qcm_e662_NONFINITE; return r; }
    precise float v6579 = clamp(v6559,0.0,1.0); // %6579
    if (!qcm_e662_finite(v6579)) { r.issues|=qcm_e662_NONFINITE; return r; }
    precise float v6580 = 1.0 - v6579; // %6580
    if (!qcm_e662_finite(v6580)) { r.issues|=qcm_e662_NONFINITE; return r; }
    precise float v6581 = v6578 * v6580; // %6581
    if (!qcm_e662_finite(v6581)) { r.issues|=qcm_e662_NONFINITE; return r; }
    precise float v6582 = v6581 + v6579; // %6582
    if (!qcm_e662_finite(v6582)) { r.issues|=qcm_e662_NONFINITE; return r; }
    precise float v6583 = 1.0 - v6034; // %6583
    if (!qcm_e662_finite(v6583)) { r.issues|=qcm_e662_NONFINITE; return r; }
    precise float v6584 = v6463 * v6583; // %6584
    if (!qcm_e662_finite(v6584)) { r.issues|=qcm_e662_NONFINITE; return r; }
    precise float v6585 = v6584 + v6034; // %6585
    if (!qcm_e662_finite(v6585)) { r.issues|=qcm_e662_NONFINITE; return r; }
    precise float v6586 = v6463 * v4735; // %6586
    if (!qcm_e662_finite(v6586)) { r.issues|=qcm_e662_NONFINITE; return r; }
    precise float v6587 = v4735 - v6586; // %6587
    if (!qcm_e662_finite(v6587)) { r.issues|=qcm_e662_NONFINITE; return r; }
    precise float v6588 = v6463 * v4736; // %6588
    if (!qcm_e662_finite(v6588)) { r.issues|=qcm_e662_NONFINITE; return r; }
    precise float v6589 = v4736 - v6588; // %6589
    if (!qcm_e662_finite(v6589)) { r.issues|=qcm_e662_NONFINITE; return r; }
    precise float v6590 = v6463 * v6035; // %6590
    if (!qcm_e662_finite(v6590)) { r.issues|=qcm_e662_NONFINITE; return r; }
    precise float v6591 = v6035 - v6590; // %6591
    if (!qcm_e662_finite(v6591)) { r.issues|=qcm_e662_NONFINITE; return r; }
    precise float v6592 = dot(float3(v6575, v6576, v6577),float3(v6575, v6576, v6577)); // %6592
    if (!qcm_e662_finite(v6592)) { r.issues|=qcm_e662_NONFINITE; return r; }
    if (v6592 <= 0.0) { r.issues|=qcm_e662_DOMAIN; return r; }
    precise float v6593 = rsqrt(v6592); // %6593
    if (!qcm_e662_finite(v6593)) { r.issues|=qcm_e662_NONFINITE; return r; }
    precise float v6594 = v6593 * v6575; // %6594
    if (!qcm_e662_finite(v6594)) { r.issues|=qcm_e662_NONFINITE; return r; }
    precise float v6595 = v6593 * v6576; // %6595
    if (!qcm_e662_finite(v6595)) { r.issues|=qcm_e662_NONFINITE; return r; }
    precise float v6596 = v6593 * v6577; // %6596
    if (!qcm_e662_finite(v6596)) { r.issues|=qcm_e662_NONFINITE; return r; }
    r.f0=float3(v6566, v6567, v6568);
    r.normal=float3(v6594, v6595, v6596);
    r.smoothness=v6582; r.visibility=v6585; r.aux=v6587;
    r.amount=v6589; r.threshold=v6591;
    r.computed=1u; return r;
}

// Own604..626: each original4 loop iteration computes and loads its own t35 R.
struct qcm_E662NoiseRequest { int2 pixel; uint layer; uint issues; };
qcm_E662NoiseRequest qcm_e662_noise_request(float2 scaled118, uint index605, float scene39z) {
    qcm_E662NoiseRequest r = (qcm_E662NoiseRequest)0;
    if (!qcm_e662_finite2(scaled118)||!qcm_e662_finite(scene39z)) { r.issues=qcm_e662_NONFINITE;return r; }
    if (any(scaled118<((float2)(-2147483648.0)))||any(scaled118>=((float2)(2147483648.0)))||index605>=4u) {
        r.issues=qcm_e662_DOMAIN;return r;
    }
    int x606 = int(scaled118.x);int y607 = int(scaled118.y);
    precise float x608 = float(x606);precise float y609 = float(y607);precise float i610 = float(index605);
    precise float x611 = i610*asfloat(0x42c13faau);precise float y612 = i610*asfloat(0x4291e10eu);
    precise float x613 = x611+x608;precise float y614 = y612+y609;
    precise float x615 = x613%128.0;precise float y616 = y614%128.0;
    precise float layer621 = scene39z%64.0;
    if (!qcm_e662_finite(x611)||!qcm_e662_finite(y612)||!qcm_e662_finite(x613)||!qcm_e662_finite(y614)
        ||!qcm_e662_finite(x615)||!qcm_e662_finite(y616)||!qcm_e662_finite(layer621)) { r.issues=qcm_e662_NONFINITE;return r; }
    // Original fptosi XY/fptoui layer domains plus actual128x128x64 bound admission.
    if (x615<0.0||x615>=128.0||y616<0.0||y616>=128.0||layer621<0.0||layer621>=64.0) {
        r.issues=qcm_e662_DOMAIN;return r;
    }
    int x617 = int(x615);int y618 = int(y616);uint layer622 = uint(layer621);
    r.pixel=int2(x617, y618);r.layer=layer622;return r;
}