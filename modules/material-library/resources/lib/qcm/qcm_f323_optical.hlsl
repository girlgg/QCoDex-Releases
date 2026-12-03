// Registered only by this UNAPPLIED candidate. Own f323 PS 3f672ec2..1676.
// Finite source subgraph, not the whole PS; all textures and preview primitives remain explicit.
static const uint QCM_F323O_NONFINITE =1u;
static const uint QCM_F323O_DOMAIN =2u;
static const uint QCM_F323O_UNSUPPORTED =4u;
struct qcm_F323OpticalMaterial {
 float3 cd; float3 f0; float3 mfp; float3 normal;
 float g; float ao; float film; float amount; float side_weight; float threshold; float exec17; float coverage;
};
qcm_F323OpticalMaterial qcm_F323OpticalMaterial_make(float3 cd, float3 f0, float3 mfp, float3 normal, float g, float ao, float film, float amount, float side_weight, float threshold, float exec17, float coverage) { qcm_F323OpticalMaterial result_struct = {cd, f0, mfp, normal, g, ao, film, amount, side_weight, threshold, exec17, coverage}; return result_struct; }
struct qcm_F323OpticalScene {
 float scene82w; float2 scene84zw; uint scene85x; float scene85z; float scene30x; uint scene724x;
 uint scope_y;
};
qcm_F323OpticalScene qcm_F323OpticalScene_make(float scene82w, float2 scene84zw, uint scene85x, float scene85z, float scene30x, uint scene724x, uint scope_y) { qcm_F323OpticalScene result_struct = {scene82w, scene84zw, scene85x, scene85z, scene30x, scene724x, scope_y}; return result_struct; }
struct qcm_F323OpticalPlan {
 bool computed; uint issues; float filtered_g; float ndv; float ndv_sat; float3 view_out; float3 reflection;
 float2 light_uv; float3 fresnel; float brdf; float ndl_weight;
 float burley; float hv; float3 radiance; bool skipped;
};
struct qcm_F323OpticalResult { bool computed; uint issues; float3 diffuse; float3 specular; };
qcm_F323OpticalResult qcm_F323OpticalResult_make(bool computed, uint issues, float3 diffuse, float3 specular) { qcm_F323OpticalResult result_struct = {computed, issues, diffuse, specular}; return result_struct; }
struct qcm_F323OpticalDisplay { bool computed; uint issues; float3 rgb; };
qcm_F323OpticalDisplay qcm_F323OpticalDisplay_make(bool computed, uint issues, float3 rgb) { qcm_F323OpticalDisplay result_struct = {computed, issues, rgb}; return result_struct; }
struct qcm_F323OpticalUV { bool computed; uint issues; float2 uv; };
qcm_F323OpticalUV qcm_F323OpticalUV_make(bool computed, uint issues, float2 uv) { qcm_F323OpticalUV result_struct = {computed, issues, uv}; return result_struct; }
bool qcm_f323o_finite(float x) {return (asuint(x)&0x7f800000u)!=0x7f800000u;}
bool qcm_f323o_finite3(float3 x) {return qcm_f323o_finite(x.x)&&qcm_f323o_finite(x.y)&&qcm_f323o_finite(x.z);}
bool qcm_f323o_fptosi_domain(float x) {return qcm_f323o_finite(x)&&x>=-2147483648.0&&x<2147483648.0;}
qcm_F323OpticalPlan qcm_f323o_bad_plan(uint i) {qcm_F323OpticalPlan p = (qcm_F323OpticalPlan)0;p.computed=false;p.issues=i;return p;}
qcm_F323OpticalResult qcm_f323o_bad_result(uint i) {return qcm_F323OpticalResult_make(false,i,((float3)(0)),((float3)(0)));}
// Caller computes F7281..7285 exactly once before its coarse derivatives.
// dx/dy are explicit preview inputs, not native sample-frequency quad certification.
qcm_F323OpticalPlan qcm_f323o_frame(qcm_F323OpticalMaterial m, float3 unit_raw, float3 dx, float3 dy, float camera9z, float3 view_toward) {
 if (!qcm_f323o_finite3(unit_raw)||!qcm_f323o_finite3(dx)||!qcm_f323o_finite3(dy)
  ||!qcm_f323o_finite3(view_toward)||!qcm_f323o_finite3(m.normal)||!qcm_f323o_finite(m.g)
  ||!qcm_f323o_finite(camera9z)) {return qcm_f323o_bad_plan(QCM_F323O_NONFINITE);}
 precise float v5420 = m.g; precise float v5428 = camera9z;
    float v5459 = 1.0 - v5420; // F6579 %5459
    if (!qcm_f323o_finite(v5459)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v5460 = max(v5459, asfloat(0x3cf5c28fu)); // F6580 %5460
    if (!qcm_f323o_finite(v5460)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v5461 = v5460 * v5460; // F6581 %5461
    if (!qcm_f323o_finite(v5461)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }

 precise float v6114 = unit_raw.x;precise float v6115 = unit_raw.y;precise float v6116 = unit_raw.z;
    float v6117 = v5428 * asfloat(0x3eb504f3u); // F7286 %6117
    if (!qcm_f323o_finite(v6117)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }

 precise float v6118 = dx.x;precise float v6119 = dx.y;precise float v6120 = dx.z;
    float v6121 = abs(v6118); // F7290 %6121
    if (!qcm_f323o_finite(v6121)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v6122 = abs(v6119); // F7291 %6122
    if (!qcm_f323o_finite(v6122)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v6123 = abs(v6120); // F7292 %6123
    if (!qcm_f323o_finite(v6123)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }

 precise float v6124 = dy.x;precise float v6125 = dy.y;precise float v6126 = dy.z;
    float v6127 = abs(v6124); // F7296 %6127
    if (!qcm_f323o_finite(v6127)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v6128 = abs(v6125); // F7297 %6128
    if (!qcm_f323o_finite(v6128)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v6129 = abs(v6126); // F7298 %6129
    if (!qcm_f323o_finite(v6129)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v6130 = v6127 + v6121; // F7299 %6130
    if (!qcm_f323o_finite(v6130)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v6131 = v6128 + v6122; // F7300 %6131
    if (!qcm_f323o_finite(v6131)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v6132 = v6129 + v6123; // F7301 %6132
    if (!qcm_f323o_finite(v6132)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v6133 = v6130 * v6117; // F7302 %6133
    if (!qcm_f323o_finite(v6133)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v6134 = v6131 * v6117; // F7303 %6134
    if (!qcm_f323o_finite(v6134)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v6135 = v6132 * v6117; // F7304 %6135
    if (!qcm_f323o_finite(v6135)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v6136 = v6133 + v6114; // F7305 %6136
    if (!qcm_f323o_finite(v6136)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v6137 = v6134 + v6115; // F7306 %6137
    if (!qcm_f323o_finite(v6137)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v6138 = v6135 + v6116; // F7307 %6138
    if (!qcm_f323o_finite(v6138)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v6139 = dot(float3(v6136, v6137, v6138), float3(v6136, v6137, v6138)); // F7308 %6139
    if (!qcm_f323o_finite(v6139)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    if (!qcm_f323o_finite(v6139) || v6139<=0.0) { return qcm_f323o_bad_plan(QCM_F323O_DOMAIN); }
    float v6140 = rsqrt(v6139); // F7309 %6140
    if (!qcm_f323o_finite(v6140)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v6141 = v6140 * v6136; // F7310 %6141
    if (!qcm_f323o_finite(v6141)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v6142 = v6137 * v6140; // F7311 %6142
    if (!qcm_f323o_finite(v6142)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v6143 = v6138 * v6140; // F7312 %6143
    if (!qcm_f323o_finite(v6143)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v6144 = dot(float3(v6141, v6142, v6143), float3(v6114, v6115, v6116)); // F7313 %6144
    if (!qcm_f323o_finite(v6144)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v6145 = v6144 + -1.0; // F7314 %6145
    if (!qcm_f323o_finite(v6145)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v6146 = v5461 * v5461; // F7315 %6146
    if (!qcm_f323o_finite(v6146)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v6147 = v6145 * asfloat(0x3c5e5bd8u); // F7316 %6147
    if (!qcm_f323o_finite(v6147)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v6148 = v6146 - v6147; // F7317 %6148
    if (!qcm_f323o_finite(v6148)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v6149 = max(v6148, 0.0); // F7318 %6149
    if (!qcm_f323o_finite(v6149)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    if (!qcm_f323o_finite(v6149) || v6149<=0.0) { return qcm_f323o_bad_plan(QCM_F323O_DOMAIN); }
    float v6150 = log2(v6149); // F7319 %6150
    if (!qcm_f323o_finite(v6150)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v6151 = v6150 * 0.25; // F7320 %6151
    if (!qcm_f323o_finite(v6151)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v6152 = exp2(v6151); // F7321 %6152
    if (!qcm_f323o_finite(v6152)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v6153 = 1.0 - v6152; // F7322 %6153
    if (!qcm_f323o_finite(v6153)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }

 precise float vl = dot(view_toward,view_toward);
 if (!qcm_f323o_finite(vl)||vl<=0.0) {return qcm_f323o_bad_plan(QCM_F323O_DOMAIN);}
 precise float vi = rsqrt(vl);precise float3 vt = view_toward*vi;
 precise float v667 = -vt.x;precise float v669 = -vt.y;precise float v671 = -vt.z;
 precise float v668 = vt.x;precise float v670 = vt.y;precise float v672 = vt.z;
 precise float v5417 = m.normal.x;precise float v5418 = m.normal.y;precise float v5419 = m.normal.z;
    float v6392 = dot(float3(v5417, v5418, v5419), float3(v668, v670, v672)); // F7587 %6392
    if (!qcm_f323o_finite(v6392)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v6393 = saturate(v6392); // F7588 %6393
    if (!qcm_f323o_finite(v6393)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v6394 = dot(float3(v667, v669, v671), float3(v5417, v5418, v5419)); // F7589 %6394
    if (!qcm_f323o_finite(v6394)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v6395 = v6394 * 2.0; // F7590 %6395
    if (!qcm_f323o_finite(v6395)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v6396 = v6395 * v5417; // F7591 %6396
    if (!qcm_f323o_finite(v6396)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v6397 = v6395 * v5418; // F7592 %6397
    if (!qcm_f323o_finite(v6397)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v6398 = v6395 * v5419; // F7593 %6398
    if (!qcm_f323o_finite(v6398)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v6399 = v667 - v6396; // F7594 %6399
    if (!qcm_f323o_finite(v6399)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v6400 = v669 - v6397; // F7595 %6400
    if (!qcm_f323o_finite(v6400)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v6401 = v671 - v6398; // F7596 %6401
    if (!qcm_f323o_finite(v6401)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }

 qcm_F323OpticalPlan p = (qcm_F323OpticalPlan)0;p.computed=true;p.filtered_g=v6153;p.ndv=v6392;p.ndv_sat=v6393;
 p.view_out=float3(v667, v669, v671);p.reflection=float3(v6399, v6400, v6401);
 return p;
}

// Original coordinates execute only when own raw bit20 is clear. Reuse the original6393 saturation.
qcm_F323OpticalUV qcm_f323o_prior_uv(qcm_F323OpticalPlan f) {
 if (!f.computed) {return qcm_F323OpticalUV_make(false,f.issues,((float2)(0.0)));}
 precise float v6393 = f.ndv_sat;precise float v6153 = f.filtered_g;
    float v6694 = v6393 * 0.984375; // F7909 %6694
    if (!qcm_f323o_finite(v6694)) { return qcm_F323OpticalUV_make(false,QCM_F323O_NONFINITE,((float2)(0.0))); }
    float v6695 = v6153 * 0.984375; // F7910 %6695
    if (!qcm_f323o_finite(v6695)) { return qcm_F323OpticalUV_make(false,QCM_F323O_NONFINITE,((float2)(0.0))); }
    float v6696 = v6694 + 0.0078125; // F7911 %6696
    if (!qcm_f323o_finite(v6696)) { return qcm_F323OpticalUV_make(false,QCM_F323O_NONFINITE,((float2)(0.0))); }
    float v6697 = v6695 + 0.0078125; // F7912 %6697
    if (!qcm_f323o_finite(v6697)) { return qcm_F323OpticalUV_make(false,QCM_F323O_NONFINITE,((float2)(0.0))); }
 return qcm_F323OpticalUV_make(true,0u,float2(v6696, v6697));
}
// F7958/59 quotient from the preceding actual t31 BA sample. bit20 source phi is in caller.
float2 qcm_f323o_prior_rho(float2 ba) {
 precise float v6707 = ba.x+ba.y; // F7922 %6707
 if (!qcm_f323o_finite(v6707)||v6707==0.0) {return float2(0.0, 0.0);}
 precise float v6739 = 1.0/v6707; // F7958 %6739
 precise float v6740 = v6739 + -1.0; // F7959 %6740
 return float2(v6740, select(qcm_f323o_finite(v6740), 1.0, 0.0));
}
// Source selected first light only. scene82w<0 selects original unity-shadow phi.
// scene724x==0 selects original 9831 without editable/unrecovered first_lobe6111.
qcm_F323OpticalPlan qcm_f323o_light_plan(qcm_F323OpticalMaterial m, qcm_F323OpticalPlan f, qcm_F323OpticalScene q, float3 light_dir, float3 light_rgb) {
 if (!f.computed) {return qcm_f323o_bad_plan(f.issues);}
 if (!qcm_f323o_finite3(light_dir)||!qcm_f323o_finite3(light_rgb)||!qcm_f323o_finite3(m.f0)
  ||!qcm_f323o_finite3(m.mfp)||!qcm_f323o_finite3(m.cd)||!qcm_f323o_finite(m.ao)
  ||!qcm_f323o_finite(m.film)||!qcm_f323o_finite(m.threshold)||!qcm_f323o_finite(m.exec17)
  ||!qcm_f323o_finite(q.scene82w)||!qcm_f323o_finite(q.scene84zw.x)||!qcm_f323o_finite(q.scene84zw.y)
  ||!qcm_f323o_finite(q.scene85z)||!qcm_f323o_finite(q.scene30x)) {return qcm_f323o_bad_plan(QCM_F323O_NONFINITE);}
 qcm_F323OpticalPlan p = f;
 if (q.scene82w < -1.0) {p.skipped=true;return p;} // F10979 branch to9879
 if ((q.scope_y&262144u)!=0u) {p.skipped=true;return p;} // F10985..87
 if (q.scene82w>=0.0||q.scene724x!=0u||m.film>0.0) {return qcm_f323o_bad_plan(QCM_F323O_UNSUPPORTED);}
 precise float v9447 = q.scene82w;precise float v9455 = light_dir.x;precise float v9456 = light_dir.y;precise float v9457 = light_dir.z;
 precise float v9459 = light_rgb.x;precise float v9460 = light_rgb.y;precise float v9461 = light_rgb.z;
    float v9465 = dot(float3(v9459, v9460, v9461), float3(asfloat(0x3e59b3d0u), asfloat(0x3f371759u), asfloat(0x3d93dd98u))); // F11000 %9465
    if (!qcm_f323o_finite(v9465)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
 precise float v9466 = v9459;precise float v9467 = v9460;precise float v9468 = v9461;precise float v9470 = q.scene30x;
    float v9471 = v9470 * v9466; // F11006 %9471
    if (!qcm_f323o_finite(v9471)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9472 = v9470 * v9467; // F11007 %9472
    if (!qcm_f323o_finite(v9472)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9473 = v9470 * v9468; // F11008 %9473
    if (!qcm_f323o_finite(v9473)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
 precise float v9474 = q.scene84zw.x;precise float v9475 = q.scene84zw.y;precise float v9476 = abs(v9447);
 precise float v9482 = select(q.scene85x==2u, 1.0, q.scene85z); // F11017 exact ordinary class
 precise float v5411 = m.f0.x;precise float v5412 = m.f0.y;precise float v6391 = m.f0.z;
 precise float v6153 = f.filtered_g;precise float v667 = f.view_out.x;precise float v669 = f.view_out.y;precise float v671 = f.view_out.z;
 precise float v668 = -v667;precise float v670 = -v669;precise float v672 = -v671;
 precise float v5417 = m.normal.x;precise float v5418 = m.normal.y;precise float v5419 = m.normal.z;
 precise float v5421 = m.ao;precise float v5424 = m.exec17;precise float v4849 = m.threshold;
 precise float v6392 = f.ndv;precise float v6393 = f.ndv_sat;
 precise float v6399 = f.reflection.x;precise float v6400 = f.reflection.y;precise float v6401 = f.reflection.z;
 precise float v9518 = 1.0;precise float v9519 = 1.0;precise float v9520 = 1.0; // Original F11061..63 negative scene82w branch
    float v9521 = min(v9519, v9520); // F11064 %9521
    if (!qcm_f323o_finite(v9521)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9522 = min(v9518, v9521); // F11065 %9522
    if (!qcm_f323o_finite(v9522)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
 if (v9522<asfloat(0x38800000u)) {p.skipped=true;return p;} // F11066..67 original shadow rejection
    float v9525 = v9482 * v6153; // F11070 %9525
    if (!qcm_f323o_finite(v9525)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9526 = v9455 - v667; // F11071 %9526
    if (!qcm_f323o_finite(v9526)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9527 = v9456 - v669; // F11072 %9527
    if (!qcm_f323o_finite(v9527)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9528 = v9457 - v671; // F11073 %9528
    if (!qcm_f323o_finite(v9528)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9529 = dot(float3(v9526, v9527, v9528), float3(v9526, v9527, v9528)); // F11074 %9529
    if (!qcm_f323o_finite(v9529)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    if (!qcm_f323o_finite(v9529) || v9529<=0.0) { return qcm_f323o_bad_plan(QCM_F323O_DOMAIN); }
    float v9530 = rsqrt(v9529); // F11075 %9530
    if (!qcm_f323o_finite(v9530)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9531 = v9530 * v9526; // F11076 %9531
    if (!qcm_f323o_finite(v9531)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9532 = v9530 * v9527; // F11077 %9532
    if (!qcm_f323o_finite(v9532)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9533 = v9530 * v9528; // F11078 %9533
    if (!qcm_f323o_finite(v9533)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9534 = dot(float3(v668, v670, v672), float3(v9531, v9532, v9533)); // F11079 %9534
    if (!qcm_f323o_finite(v9534)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9535 = dot(float3(v9455, v9456, v9457), float3(v5417, v5418, v5419)); // F11080 %9535
    if (!qcm_f323o_finite(v9535)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9536 = saturate(v9535); // F11081 %9536
    if (!qcm_f323o_finite(v9536)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9537 = 1.0 - v5421; // F11082 %9537
    if (!qcm_f323o_finite(v9537)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    int v9538 = asint(v9537); // F11083 %9538
    if (v9538 < -17624637) { return qcm_f323o_bad_plan(QCM_F323O_DOMAIN); }
    int v9539 = 2129859010 - v9538; // F11084 %9539
    float v9540 = asfloat(v9539); // F11085 %9540
    if (!qcm_f323o_finite(v9540)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9541 = v9536 * v9536; // F11086 %9541
    if (!qcm_f323o_finite(v9541)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9542 = v9541 * v9540; // F11087 %9542
    if (!qcm_f323o_finite(v9542)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9543 = saturate(v9542); // F11088 %9543
    if (!qcm_f323o_finite(v9543)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9544 = v9543 * v9536; // F11089 %9544
    if (!qcm_f323o_finite(v9544)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9545 = abs(v6392); // F11090 %9545
    if (!qcm_f323o_finite(v9545)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9546 = dot(float3(v5417, v5418, v5419), float3(v9531, v9532, v9533)); // F11091 %9546
    if (!qcm_f323o_finite(v9546)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9547 = abs(v9546); // F11092 %9547
    if (!qcm_f323o_finite(v9547)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9548 = 1.0 - v9525; // F11093 %9548
    if (!qcm_f323o_finite(v9548)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9549 = v9548 * v9548; // F11094 %9549
    if (!qcm_f323o_finite(v9549)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9550 = v9548 * asfloat(0x3fcccccdu); // F11095 %9550
    if (!qcm_f323o_finite(v9550)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9551 = 1.25 - v9550; // F11096 %9551
    if (!qcm_f323o_finite(v9551)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9552 = v9548 * asfloat(0x3e4ccccdu); // F11097 %9552
    if (!qcm_f323o_finite(v9552)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9553 = asfloat(0x3f0ccccdu) - v9552; // F11098 %9553
    if (!qcm_f323o_finite(v9553)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9554 = max(v9553, v9551); // F11099 %9554
    if (!qcm_f323o_finite(v9554)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9555 = v9549 * 4.0; // F11100 %9555
    if (!qcm_f323o_finite(v9555)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9556 = min(v9555, 1.0); // F11101 %9556
    if (!qcm_f323o_finite(v9556)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9557 = v9556 + v9547; // F11102 %9557
    if (!qcm_f323o_finite(v9557)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9558 = v9557 * v9554; // F11103 %9558
    if (!qcm_f323o_finite(v9558)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9559 = v9547 + asfloat(0x3ccccccdu); // F11104 %9559
    if (!qcm_f323o_finite(v9559)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    if (!qcm_f323o_finite(v9559) || v9559==0.0) { return qcm_f323o_bad_plan(QCM_F323O_DOMAIN); }
    float v9560 = v9558 / v9559; // F11105 %9560
    if (!qcm_f323o_finite(v9560)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9561 = v9534 * v9534; // F11106 %9561
    if (!qcm_f323o_finite(v9561)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9562 = v9561 * v9560; // F11107 %9562
    if (!qcm_f323o_finite(v9562)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9563 = 1.0 - v9535; // F11108 %9563
    if (!qcm_f323o_finite(v9563)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    int v9564 = asint(v9563); // F11109 %9564
    float v9565 = float(v9564); // F11110 %9565
    if (!qcm_f323o_finite(v9565)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9566 = v9565 * 5.0; // F11111 %9566
    if (!qcm_f323o_finite(v9566)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9567 = v9566 + asfloat(0xcf7dfc4au); // F11112 %9567
    if (!qcm_f323o_finite(v9567)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    if (!qcm_f323o_fptosi_domain(v9567)) { return qcm_f323o_bad_plan(QCM_F323O_DOMAIN); }
    int v9568 = int(v9567); // F11113 %9568
    float v9569 = asfloat(v9568); // F11114 %9569
    if (!qcm_f323o_finite(v9569)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9570 = saturate(v9569); // F11115 %9570
    if (!qcm_f323o_finite(v9570)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9571 = 1.0 - v9570; // F11116 %9571
    if (!qcm_f323o_finite(v9571)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9572 = v9571 * asfloat(0x3f866666u); // F11117 %9572
    if (!qcm_f323o_finite(v9572)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9573 = asfloat(0x3f7fff58u) - v9545; // F11118 %9573
    if (!qcm_f323o_finite(v9573)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    int v9574 = asint(v9573); // F11119 %9574
    float v9575 = float(v9574); // F11120 %9575
    if (!qcm_f323o_finite(v9575)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9576 = v9575 * 5.0; // F11121 %9576
    if (!qcm_f323o_finite(v9576)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9577 = v9576 + asfloat(0xcf7dfc4au); // F11122 %9577
    if (!qcm_f323o_finite(v9577)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    if (!qcm_f323o_fptosi_domain(v9577)) { return qcm_f323o_bad_plan(QCM_F323O_DOMAIN); }
    int v9578 = int(v9577); // F11123 %9578
    float v9579 = asfloat(v9578); // F11124 %9579
    if (!qcm_f323o_finite(v9579)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9580 = saturate(v9579); // F11125 %9580
    if (!qcm_f323o_finite(v9580)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9581 = 1.0 - v9580; // F11126 %9581
    if (!qcm_f323o_finite(v9581)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9582 = v9572 * v9581; // F11127 %9582
    if (!qcm_f323o_finite(v9582)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9583 = v9562 - v9582; // F11128 %9583
    if (!qcm_f323o_finite(v9583)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9584 = v9583 * v9548; // F11129 %9584
    if (!qcm_f323o_finite(v9584)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9585 = v9549 * asfloat(0x3ec28f5cu); // F11130 %9585
    if (!qcm_f323o_finite(v9585)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9586 = v9582 + v9585; // F11131 %9586
    if (!qcm_f323o_finite(v9586)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9587 = v9586 + v9584; // F11132 %9587
    if (!qcm_f323o_finite(v9587)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9588 = 1.0 - v9587; // F11133 %9588
    if (!qcm_f323o_finite(v9588)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9589 = v9588 * v5424; // F11134 %9589
    if (!qcm_f323o_finite(v9589)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9590 = v9589 + v9587; // F11135 %9590
    if (!qcm_f323o_finite(v9590)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }

 precise float v9610 = v9590;
 if (v4849>0.0) {
    float v9593 = v9455 + v6399; // F11140 %9593
    if (!qcm_f323o_finite(v9593)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9594 = v9456 + v6400; // F11141 %9594
    if (!qcm_f323o_finite(v9594)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9595 = v9457 + v6401; // F11142 %9595
    if (!qcm_f323o_finite(v9595)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9596 = dot(float3(v9593, v9594, v9595), float3(v9593, v9594, v9595)); // F11143 %9596
    if (!qcm_f323o_finite(v9596)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    if (!qcm_f323o_finite(v9596) || v9596<=0.0) { return qcm_f323o_bad_plan(QCM_F323O_DOMAIN); }
    float v9597 = rsqrt(v9596); // F11144 %9597
    if (!qcm_f323o_finite(v9597)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9598 = v9597 * v9593; // F11145 %9598
    if (!qcm_f323o_finite(v9598)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9599 = v9597 * v9594; // F11146 %9599
    if (!qcm_f323o_finite(v9599)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9600 = v9597 * v9595; // F11147 %9600
    if (!qcm_f323o_finite(v9600)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9601 = dot(float3(v5417, v5418, v5419), float3(v9598, v9599, v9600)); // F11148 %9601
    if (!qcm_f323o_finite(v9601)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9602 = v9601 * v9601; // F11149 %9602
    if (!qcm_f323o_finite(v9602)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9603 = v9602 * asfloat(0x3f7ded29u); // F11150 %9603
    if (!qcm_f323o_finite(v9603)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9604 = 1.0 - v9603; // F11151 %9604
    if (!qcm_f323o_finite(v9604)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9605 = v9604 * v9604; // F11152 %9605
    if (!qcm_f323o_finite(v9605)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    if (!qcm_f323o_finite(v9605) || v9605==0.0) { return qcm_f323o_bad_plan(QCM_F323O_DOMAIN); }
    float v9606 = asfloat(0x3b04b5ddu) / v9605; // F11153 %9606
    if (!qcm_f323o_finite(v9606)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9607 = v9606 * v4849; // F11154 %9607
    if (!qcm_f323o_finite(v9607)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9608 = v9607 + v9590; // F11155 %9608
    if (!qcm_f323o_finite(v9608)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }

  v9610=v9608;
 }
    float v9611 = dot(float3(v9455, v9456, v9457), float3(v6399, v6400, v6401)); // F11160 %9611
    if (!qcm_f323o_finite(v9611)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }

 precise float v9645 = v6399;precise float v9646 = v6400;precise float v9647 = v6401;
 if (!(v9611>v9475)) {
    float v9614 = v9475 * v9455; // F11165 %9614
    if (!qcm_f323o_finite(v9614)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9615 = v9475 * v9456; // F11166 %9615
    if (!qcm_f323o_finite(v9615)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9616 = v9475 * v9457; // F11167 %9616
    if (!qcm_f323o_finite(v9616)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9617 = v9457 * v6400; // F11168 %9617
    if (!qcm_f323o_finite(v9617)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9618 = v9456 * v6401; // F11169 %9618
    if (!qcm_f323o_finite(v9618)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9619 = v9617 - v9618; // F11170 %9619
    if (!qcm_f323o_finite(v9619)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9620 = v9455 * v6401; // F11171 %9620
    if (!qcm_f323o_finite(v9620)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9621 = v9457 * v6399; // F11172 %9621
    if (!qcm_f323o_finite(v9621)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9622 = v9620 - v9621; // F11173 %9622
    if (!qcm_f323o_finite(v9622)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9623 = v9456 * v6399; // F11174 %9623
    if (!qcm_f323o_finite(v9623)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9624 = v9455 * v6400; // F11175 %9624
    if (!qcm_f323o_finite(v9624)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9625 = v9623 - v9624; // F11176 %9625
    if (!qcm_f323o_finite(v9625)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9626 = v9625 * v9456; // F11177 %9626
    if (!qcm_f323o_finite(v9626)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9627 = v9622 * v9457; // F11178 %9627
    if (!qcm_f323o_finite(v9627)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9628 = v9626 - v9627; // F11179 %9628
    if (!qcm_f323o_finite(v9628)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9629 = v9619 * v9457; // F11180 %9629
    if (!qcm_f323o_finite(v9629)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9630 = v9625 * v9455; // F11181 %9630
    if (!qcm_f323o_finite(v9630)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9631 = v9629 - v9630; // F11182 %9631
    if (!qcm_f323o_finite(v9631)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9632 = v9622 * v9455; // F11183 %9632
    if (!qcm_f323o_finite(v9632)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9633 = v9619 * v9456; // F11184 %9633
    if (!qcm_f323o_finite(v9633)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9634 = v9632 - v9633; // F11185 %9634
    if (!qcm_f323o_finite(v9634)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9635 = dot(float3(v9628, v9631, v9634), float3(v9628, v9631, v9634)); // F11186 %9635
    if (!qcm_f323o_finite(v9635)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    if (!qcm_f323o_finite(v9635) || v9635<=0.0) { return qcm_f323o_bad_plan(QCM_F323O_DOMAIN); }
    float v9636 = rsqrt(v9635); // F11187 %9636
    if (!qcm_f323o_finite(v9636)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9637 = v9636 * v9476; // F11188 %9637
    if (!qcm_f323o_finite(v9637)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9638 = v9637 * v9628; // F11189 %9638
    if (!qcm_f323o_finite(v9638)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9639 = v9637 * v9631; // F11190 %9639
    if (!qcm_f323o_finite(v9639)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9640 = v9637 * v9634; // F11191 %9640
    if (!qcm_f323o_finite(v9640)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9641 = v9638 + v9614; // F11192 %9641
    if (!qcm_f323o_finite(v9641)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9642 = v9639 + v9615; // F11193 %9642
    if (!qcm_f323o_finite(v9642)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9643 = v9640 + v9616; // F11194 %9643
    if (!qcm_f323o_finite(v9643)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }

  v9645=v9641;v9646=v9642;v9647=v9643;
 }
    float v9648 = v9645 - v667; // F11201 %9648
    if (!qcm_f323o_finite(v9648)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9649 = v9646 - v669; // F11202 %9649
    if (!qcm_f323o_finite(v9649)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9650 = v9647 - v671; // F11203 %9650
    if (!qcm_f323o_finite(v9650)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9651 = dot(float3(v5417, v5418, v5419), float3(v5417, v5418, v5419)); // F11204 %9651
    if (!qcm_f323o_finite(v9651)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    if (!qcm_f323o_finite(v9651) || v9651<=0.0) { return qcm_f323o_bad_plan(QCM_F323O_DOMAIN); }
    float v9652 = rsqrt(v9651); // F11205 %9652
    if (!qcm_f323o_finite(v9652)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9653 = v9652 * v5417; // F11206 %9653
    if (!qcm_f323o_finite(v9653)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9654 = v9652 * v5418; // F11207 %9654
    if (!qcm_f323o_finite(v9654)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9655 = v9652 * v5419; // F11208 %9655
    if (!qcm_f323o_finite(v9655)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9656 = dot(float3(v9648, v9649, v9650), float3(v9648, v9649, v9650)); // F11209 %9656
    if (!qcm_f323o_finite(v9656)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    if (!qcm_f323o_finite(v9656) || v9656<=0.0) { return qcm_f323o_bad_plan(QCM_F323O_DOMAIN); }
    float v9657 = rsqrt(v9656); // F11210 %9657
    if (!qcm_f323o_finite(v9657)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9658 = v9657 * v9648; // F11211 %9658
    if (!qcm_f323o_finite(v9658)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9659 = v9657 * v9649; // F11212 %9659
    if (!qcm_f323o_finite(v9659)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9660 = v9657 * v9650; // F11213 %9660
    if (!qcm_f323o_finite(v9660)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9661 = dot(float3(v9653, v9654, v9655), float3(v9658, v9659, v9660)); // F11214 %9661
    if (!qcm_f323o_finite(v9661)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9662 = v9661 * v9661; // F11215 %9662
    if (!qcm_f323o_finite(v9662)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9663 = abs(v9535); // F11216 %9663
    if (!qcm_f323o_finite(v9663)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9664 = max(v9548, asfloat(0x3cf5c28fu)); // F11217 %9664
    if (!qcm_f323o_finite(v9664)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9665 = v9664 * v9664; // F11218 %9665
    if (!qcm_f323o_finite(v9665)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9666 = v9665 * v9665; // F11219 %9666
    if (!qcm_f323o_finite(v9666)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }

    float v9671 = v9666 * v9662; // F11224 %9671
    if (!qcm_f323o_finite(v9671)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9672 = 1.0 - v9662; // F11225 %9672
    if (!qcm_f323o_finite(v9672)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9673 = v9671 + v9672; // F11226 %9673
    if (!qcm_f323o_finite(v9673)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9674 = 1.0 - v9666; // F11227 %9674
    if (!qcm_f323o_finite(v9674)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9675 = v6393 * v6393; // F11228 %9675
    if (!qcm_f323o_finite(v9675)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9676 = v9675 * v9674; // F11229 %9676
    if (!qcm_f323o_finite(v9676)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9677 = v9676 + v9666; // F11230 %9677
    if (!qcm_f323o_finite(v9677)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    int v9678 = asint(v9677); // F11231 %9678
    int v9679 = v9678 >> 1u; // F11232 %9679
    if (v9679 > 1614995978) { return qcm_f323o_bad_plan(QCM_F323O_DOMAIN); }
    int v9680 = v9679 + 532487669; // F11233 %9680
    float v9681 = asfloat(v9680); // F11234 %9681
    if (!qcm_f323o_finite(v9681)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9682 = v9681 * v9663; // F11235 %9682
    if (!qcm_f323o_finite(v9682)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9683 = v9663 * v9663; // F11236 %9683
    if (!qcm_f323o_finite(v9683)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9684 = v9683 * v9674; // F11237 %9684
    if (!qcm_f323o_finite(v9684)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9685 = v9684 + v9666; // F11238 %9685
    if (!qcm_f323o_finite(v9685)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    int v9686 = asint(v9685); // F11239 %9686
    int v9687 = v9686 >> 1u; // F11240 %9687
    if (v9687 > 1614995978) { return qcm_f323o_bad_plan(QCM_F323O_DOMAIN); }
    int v9688 = v9687 + 532487669; // F11241 %9688
    float v9689 = asfloat(v9688); // F11242 %9689
    if (!qcm_f323o_finite(v9689)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9690 = v9689 * v6393; // F11243 %9690
    if (!qcm_f323o_finite(v9690)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9691 = v9682 + v9690; // F11244 %9691
    if (!qcm_f323o_finite(v9691)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9692 = v9673 * v9673; // F11245 %9692
    if (!qcm_f323o_finite(v9692)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }

    float v9832 = v9691 * 2.0; // F11395 %9832
    if (!qcm_f323o_finite(v9832)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9833 = v9832 * v9692; // F11396 %9833
    if (!qcm_f323o_finite(v9833)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9834 = max(v9833, asfloat(0x00800000u)); // F11397 %9834
    if (!qcm_f323o_finite(v9834)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    if (!qcm_f323o_finite(v9834) || v9834==0.0) { return qcm_f323o_bad_plan(QCM_F323O_DOMAIN); }
    float v9835 = 1.0 / v9834; // F11398 %9835
    if (!qcm_f323o_finite(v9835)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9836 = v9835 * v9666; // F11399 %9836
    if (!qcm_f323o_finite(v9836)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }

 precise float v9846 = v9836; // F11413 original scene724x==0 phi
    int v9847 = asint(v9666); // F11414 %9847
    float v9848 = float(v9847); // F11415 %9848
    if (!qcm_f323o_finite(v9848)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9849 = v9848 * asfloat(0x3f3fb98cu); // F11416 %9849
    if (!qcm_f323o_finite(v9849)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9850 = v9849 + asfloat(0x4d7f13e2u); // F11417 %9850
    if (!qcm_f323o_finite(v9850)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    if (!qcm_f323o_fptosi_domain(v9850)) { return qcm_f323o_bad_plan(QCM_F323O_DOMAIN); }
    int v9851 = int(v9850); // F11418 %9851
    float v9852 = asfloat(v9851); // F11419 %9852
    if (!qcm_f323o_finite(v9852)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9853 = v9474 * asfloat(0x3ec074ebu); // F11420 %9853
    if (!qcm_f323o_finite(v9853)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9854 = v9852 + v9853; // F11421 %9854
    if (!qcm_f323o_finite(v9854)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    int v9855 = asint(v9854); // F11422 %9855
    if (v9855 < -17624637) { return qcm_f323o_bad_plan(QCM_F323O_DOMAIN); }
    int v9856 = 2129859010 - v9855; // F11423 %9856
    float v9857 = asfloat(v9856); // F11424 %9857
    if (!qcm_f323o_finite(v9857)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9858 = v9852 * v9857; // F11425 %9858
    if (!qcm_f323o_finite(v9858)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9859 = v9858 * v9846; // F11426 %9859
    if (!qcm_f323o_finite(v9859)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9860 = abs(v9534); // F11427 %9860
    if (!qcm_f323o_finite(v9860)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9861 = 1.0 - v9860; // F11428 %9861
    if (!qcm_f323o_finite(v9861)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    int v9862 = asint(v9861); // F11429 %9862
    float v9863 = float(v9862); // F11430 %9863
    if (!qcm_f323o_finite(v9863)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9864 = v9863 * 5.0; // F11431 %9864
    if (!qcm_f323o_finite(v9864)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9865 = v9864 + asfloat(0xcf7dfc4au); // F11432 %9865
    if (!qcm_f323o_finite(v9865)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    if (!qcm_f323o_fptosi_domain(v9865)) { return qcm_f323o_bad_plan(QCM_F323O_DOMAIN); }
    int v9866 = int(v9865); // F11433 %9866
    float v9867 = asfloat(v9866); // F11434 %9867
    if (!qcm_f323o_finite(v9867)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9868 = saturate(v9867); // F11435 %9868
    if (!qcm_f323o_finite(v9868)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9869 = 1.0 - v5411; // F11436 %9869
    if (!qcm_f323o_finite(v9869)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9870 = 1.0 - v5412; // F11437 %9870
    if (!qcm_f323o_finite(v9870)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9871 = 1.0 - v6391; // F11438 %9871
    if (!qcm_f323o_finite(v9871)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9872 = v9868 * v9869; // F11439 %9872
    if (!qcm_f323o_finite(v9872)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9873 = v9868 * v9870; // F11440 %9873
    if (!qcm_f323o_finite(v9873)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9874 = v9868 * v9871; // F11441 %9874
    if (!qcm_f323o_finite(v9874)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9875 = v9872 + v5411; // F11442 %9875
    if (!qcm_f323o_finite(v9875)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9876 = v9873 + v5412; // F11443 %9876
    if (!qcm_f323o_finite(v9876)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9877 = v9874 + v6391; // F11444 %9877
    if (!qcm_f323o_finite(v9877)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }

     float v9720 = v9535 * 0.984375; // F11277 %9720
    if (!qcm_f323o_finite(v9720)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9721 = v9525 * 0.984375; // F11278 %9721
    if (!qcm_f323o_finite(v9721)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9722 = v9720 + 0.0078125; // F11279 %9722
    if (!qcm_f323o_finite(v9722)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
    float v9723 = v9721 + 0.0078125; // F11280 %9723
    if (!qcm_f323o_finite(v9723)) { return qcm_f323o_bad_plan(QCM_F323O_NONFINITE); }
 p.light_uv=float2(v9722, v9723);
 p.fresnel=float3(v9875, v9876, v9877);p.brdf=v9859;p.ndl_weight=v9544;
 p.burley=v9610;p.hv=v9534;p.radiance=float3(v9471, v9472, v9473);return p;
}
qcm_F323OpticalResult qcm_f323o_light_finish(qcm_F323OpticalMaterial m, qcm_F323OpticalPlan p, float2 ba, float prior_rho) {
 if (!p.computed) {return qcm_f323o_bad_result(p.issues);}
 if (p.skipped) {return qcm_F323OpticalResult_make(true,0u,((float3)(0)),((float3)(0)));}
 if (!qcm_f323o_finite(ba.x)||!qcm_f323o_finite(ba.y)||!qcm_f323o_finite(prior_rho)
  ||!qcm_f323o_finite(m.amount)||!qcm_f323o_finite(m.side_weight)||!qcm_f323o_finite(m.coverage)) {return qcm_f323o_bad_result(QCM_F323O_NONFINITE);}
 precise float v5411 = m.f0.x;precise float v5412 = m.f0.y;precise float v6391 = m.f0.z;
 precise float v9725 = ba.x;precise float v9726 = ba.y;
    float v9727 = v9725 * v5411; // F11284 %9727
    if (!qcm_f323o_finite(v9727)) { return qcm_f323o_bad_result(QCM_F323O_NONFINITE); }
    float v9728 = v9725 * v5412; // F11285 %9728
    if (!qcm_f323o_finite(v9728)) { return qcm_f323o_bad_result(QCM_F323O_NONFINITE); }
    float v9729 = v9725 * v6391; // F11286 %9729
    if (!qcm_f323o_finite(v9729)) { return qcm_f323o_bad_result(QCM_F323O_NONFINITE); }
    float v9730 = v9727 + v9726; // F11287 %9730
    if (!qcm_f323o_finite(v9730)) { return qcm_f323o_bad_result(QCM_F323O_NONFINITE); }
    float v9731 = v9728 + v9726; // F11288 %9731
    if (!qcm_f323o_finite(v9731)) { return qcm_f323o_bad_result(QCM_F323O_NONFINITE); }
    float v9732 = v9729 + v9726; // F11289 %9732
    if (!qcm_f323o_finite(v9732)) { return qcm_f323o_bad_result(QCM_F323O_NONFINITE); }

 precise float v9757 = v9730;precise float v9758 = v9731;precise float v9759 = v9732; // F11318..20 film==0 phis
 precise float v2429 = m.amount;precise float v5423 = m.side_weight;precise float v9534 = p.hv;precise float v9859 = p.brdf;
 precise float v2421 = m.mfp.x;precise float v2422 = m.mfp.y;precise float v2423 = m.mfp.z;
 precise float v9717 = p.fresnel.x;precise float v9718 = p.fresnel.y;precise float v9719 = p.fresnel.z;precise float v9445 = prior_rho;
 precise float v9471 = p.radiance.x;precise float v9472 = p.radiance.y;precise float v9473 = p.radiance.z;
 precise float v9518 = 1.0;precise float v9519 = 1.0;precise float v9520 = 1.0; // Original F11061..63 negative scene82w branch
 precise float v9544 = p.ndl_weight;precise float v9610 = p.burley;precise float v3545 = m.coverage;
    float v9760 = max(v9758, v9759); // F11321 %9760
    if (!qcm_f323o_finite(v9760)) { return qcm_f323o_bad_result(QCM_F323O_NONFINITE); }
    float v9761 = max(v9757, v9760); // F11322 %9761
    if (!qcm_f323o_finite(v9761)) { return qcm_f323o_bad_result(QCM_F323O_NONFINITE); }
    float v9762 = 1.0 - v9761; // F11323 %9762
    if (!qcm_f323o_finite(v9762)) { return qcm_f323o_bad_result(QCM_F323O_NONFINITE); }
    float v9763 = v2429 * 4.0; // F11324 %9763
    if (!qcm_f323o_finite(v9763)) { return qcm_f323o_bad_result(QCM_F323O_NONFINITE); }
    float v9764 = 5.0 - v9763; // F11325 %9764
    if (!qcm_f323o_finite(v9764)) { return qcm_f323o_bad_result(QCM_F323O_NONFINITE); }
    float v9765 = 1.0 - v9534; // F11326 %9765
    if (!qcm_f323o_finite(v9765)) { return qcm_f323o_bad_result(QCM_F323O_NONFINITE); }
    float v9766 = v2429 * asfloat(0x4f7dfc4au); // F11327 %9766
    if (!qcm_f323o_finite(v9766)) { return qcm_f323o_bad_result(QCM_F323O_NONFINITE); }
    float v9767 = v9766 + asfloat(0xcf7dfc4au); // F11328 %9767
    if (!qcm_f323o_finite(v9767)) { return qcm_f323o_bad_result(QCM_F323O_NONFINITE); }
    int v9768 = asint(v9765); // F11329 %9768
    float v9769 = float(v9768); // F11330 %9769
    if (!qcm_f323o_finite(v9769)) { return qcm_f323o_bad_result(QCM_F323O_NONFINITE); }
    float v9770 = v9769 * v9764; // F11331 %9770
    if (!qcm_f323o_finite(v9770)) { return qcm_f323o_bad_result(QCM_F323O_NONFINITE); }
    float v9771 = v9767 + v9770; // F11332 %9771
    if (!qcm_f323o_finite(v9771)) { return qcm_f323o_bad_result(QCM_F323O_NONFINITE); }
    if (!qcm_f323o_fptosi_domain(v9771)) { return qcm_f323o_bad_result(QCM_F323O_DOMAIN); }
    int v9772 = int(v9771); // F11333 %9772
    float v9773 = asfloat(v9772); // F11334 %9773
    if (!qcm_f323o_finite(v9773)) { return qcm_f323o_bad_result(QCM_F323O_NONFINITE); }
    float v9774 = saturate(v9773); // F11335 %9774
    if (!qcm_f323o_finite(v9774)) { return qcm_f323o_bad_result(QCM_F323O_NONFINITE); }
    float v9775 = v9774 * v5423; // F11336 %9775
    if (!qcm_f323o_finite(v9775)) { return qcm_f323o_bad_result(QCM_F323O_NONFINITE); }
    float v9776 = v9775 * v2421; // F11337 %9776
    if (!qcm_f323o_finite(v9776)) { return qcm_f323o_bad_result(QCM_F323O_NONFINITE); }
    float v9777 = v9775 * v2422; // F11338 %9777
    if (!qcm_f323o_finite(v9777)) { return qcm_f323o_bad_result(QCM_F323O_NONFINITE); }
    float v9778 = v9775 * v2423; // F11339 %9778
    if (!qcm_f323o_finite(v9778)) { return qcm_f323o_bad_result(QCM_F323O_NONFINITE); }
    float v9779 = 1.0 - v9775; // F11340 %9779
    if (!qcm_f323o_finite(v9779)) { return qcm_f323o_bad_result(QCM_F323O_NONFINITE); }
    float v9780 = v9859 * v9779; // F11341 %9780
    if (!qcm_f323o_finite(v9780)) { return qcm_f323o_bad_result(QCM_F323O_NONFINITE); }
    float v9781 = v9780 * v9717; // F11342 %9781
    if (!qcm_f323o_finite(v9781)) { return qcm_f323o_bad_result(QCM_F323O_NONFINITE); }
    float v9782 = v9780 * v9718; // F11343 %9782
    if (!qcm_f323o_finite(v9782)) { return qcm_f323o_bad_result(QCM_F323O_NONFINITE); }
    float v9783 = v9780 * v9719; // F11344 %9783
    if (!qcm_f323o_finite(v9783)) { return qcm_f323o_bad_result(QCM_F323O_NONFINITE); }
    float v9784 = v9445 * v5411; // F11345 %9784
    if (!qcm_f323o_finite(v9784)) { return qcm_f323o_bad_result(QCM_F323O_NONFINITE); }
    float v9785 = v9784 * v9781; // F11346 %9785
    if (!qcm_f323o_finite(v9785)) { return qcm_f323o_bad_result(QCM_F323O_NONFINITE); }
    float v9786 = v9445 * v5412; // F11347 %9786
    if (!qcm_f323o_finite(v9786)) { return qcm_f323o_bad_result(QCM_F323O_NONFINITE); }
    float v9787 = v9786 * v9782; // F11348 %9787
    if (!qcm_f323o_finite(v9787)) { return qcm_f323o_bad_result(QCM_F323O_NONFINITE); }
    float v9788 = v9445 * v6391; // F11349 %9788
    if (!qcm_f323o_finite(v9788)) { return qcm_f323o_bad_result(QCM_F323O_NONFINITE); }
    float v9789 = v9788 * v9783; // F11350 %9789
    if (!qcm_f323o_finite(v9789)) { return qcm_f323o_bad_result(QCM_F323O_NONFINITE); }
    float v9790 = v9781 + v9776; // F11351 %9790
    if (!qcm_f323o_finite(v9790)) { return qcm_f323o_bad_result(QCM_F323O_NONFINITE); }
    float v9791 = v9790 + v9785; // F11352 %9791
    if (!qcm_f323o_finite(v9791)) { return qcm_f323o_bad_result(QCM_F323O_NONFINITE); }
    float v9792 = v9782 + v9777; // F11353 %9792
    if (!qcm_f323o_finite(v9792)) { return qcm_f323o_bad_result(QCM_F323O_NONFINITE); }
    float v9793 = v9792 + v9787; // F11354 %9793
    if (!qcm_f323o_finite(v9793)) { return qcm_f323o_bad_result(QCM_F323O_NONFINITE); }
    float v9794 = v9783 + v9778; // F11355 %9794
    if (!qcm_f323o_finite(v9794)) { return qcm_f323o_bad_result(QCM_F323O_NONFINITE); }
    float v9795 = v9794 + v9789; // F11356 %9795
    if (!qcm_f323o_finite(v9795)) { return qcm_f323o_bad_result(QCM_F323O_NONFINITE); }
    float v9796 = v9471 * v9518; // F11357 %9796
    if (!qcm_f323o_finite(v9796)) { return qcm_f323o_bad_result(QCM_F323O_NONFINITE); }
    float v9797 = v9472 * v9519; // F11358 %9797
    if (!qcm_f323o_finite(v9797)) { return qcm_f323o_bad_result(QCM_F323O_NONFINITE); }
    float v9798 = v9473 * v9520; // F11359 %9798
    if (!qcm_f323o_finite(v9798)) { return qcm_f323o_bad_result(QCM_F323O_NONFINITE); }
    float v9799 = v9762 * v9544; // F11360 %9799
    if (!qcm_f323o_finite(v9799)) { return qcm_f323o_bad_result(QCM_F323O_NONFINITE); }
    float v9800 = v9799 * v9779; // F11361 %9800
    if (!qcm_f323o_finite(v9800)) { return qcm_f323o_bad_result(QCM_F323O_NONFINITE); }
    float v9801 = v9610 * v9796; // F11362 %9801
    if (!qcm_f323o_finite(v9801)) { return qcm_f323o_bad_result(QCM_F323O_NONFINITE); }
    float v9802 = v9801 * v9800; // F11363 %9802
    if (!qcm_f323o_finite(v9802)) { return qcm_f323o_bad_result(QCM_F323O_NONFINITE); }
    float v9803 = v9610 * v9797; // F11364 %9803
    if (!qcm_f323o_finite(v9803)) { return qcm_f323o_bad_result(QCM_F323O_NONFINITE); }
    float v9804 = v9803 * v9800; // F11365 %9804
    if (!qcm_f323o_finite(v9804)) { return qcm_f323o_bad_result(QCM_F323O_NONFINITE); }
    float v9805 = v9610 * v9798; // F11366 %9805
    if (!qcm_f323o_finite(v9805)) { return qcm_f323o_bad_result(QCM_F323O_NONFINITE); }
    float v9806 = v9805 * v9800; // F11367 %9806
    if (!qcm_f323o_finite(v9806)) { return qcm_f323o_bad_result(QCM_F323O_NONFINITE); }
    float v9807 = min(v9802, 32255.0); // F11368 %9807
    if (!qcm_f323o_finite(v9807)) { return qcm_f323o_bad_result(QCM_F323O_NONFINITE); }
    float v9808 = min(v9804, 32255.0); // F11369 %9808
    if (!qcm_f323o_finite(v9808)) { return qcm_f323o_bad_result(QCM_F323O_NONFINITE); }
    float v9809 = min(v9806, 32255.0); // F11370 %9809
    if (!qcm_f323o_finite(v9809)) { return qcm_f323o_bad_result(QCM_F323O_NONFINITE); }
    float v9810 = v9544 * v9796; // F11371 %9810
    if (!qcm_f323o_finite(v9810)) { return qcm_f323o_bad_result(QCM_F323O_NONFINITE); }
    float v9811 = v9810 * v9791; // F11372 %9811
    if (!qcm_f323o_finite(v9811)) { return qcm_f323o_bad_result(QCM_F323O_NONFINITE); }
    float v9812 = v9544 * v9797; // F11373 %9812
    if (!qcm_f323o_finite(v9812)) { return qcm_f323o_bad_result(QCM_F323O_NONFINITE); }
    float v9813 = v9812 * v9793; // F11374 %9813
    if (!qcm_f323o_finite(v9813)) { return qcm_f323o_bad_result(QCM_F323O_NONFINITE); }
    float v9814 = v9544 * v9798; // F11375 %9814
    if (!qcm_f323o_finite(v9814)) { return qcm_f323o_bad_result(QCM_F323O_NONFINITE); }
    float v9815 = v9814 * v9795; // F11376 %9815
    if (!qcm_f323o_finite(v9815)) { return qcm_f323o_bad_result(QCM_F323O_NONFINITE); }
    float v9816 = min(v9811, 32255.0); // F11377 %9816
    if (!qcm_f323o_finite(v9816)) { return qcm_f323o_bad_result(QCM_F323O_NONFINITE); }
    float v9817 = min(v9813, 32255.0); // F11378 %9817
    if (!qcm_f323o_finite(v9817)) { return qcm_f323o_bad_result(QCM_F323O_NONFINITE); }
    float v9818 = min(v9815, 32255.0); // F11379 %9818
    if (!qcm_f323o_finite(v9818)) { return qcm_f323o_bad_result(QCM_F323O_NONFINITE); }
    float v9819 = v9807 * v3545; // F11380 %9819
    if (!qcm_f323o_finite(v9819)) { return qcm_f323o_bad_result(QCM_F323O_NONFINITE); }
    float v9820 = v9808 * v3545; // F11381 %9820
    if (!qcm_f323o_finite(v9820)) { return qcm_f323o_bad_result(QCM_F323O_NONFINITE); }
    float v9821 = v9809 * v3545; // F11382 %9821
    if (!qcm_f323o_finite(v9821)) { return qcm_f323o_bad_result(QCM_F323O_NONFINITE); }

    float v9825 = v9816 * v3545; // F11386 %9825
    if (!qcm_f323o_finite(v9825)) { return qcm_f323o_bad_result(QCM_F323O_NONFINITE); }
    float v9826 = v9817 * v3545; // F11387 %9826
    if (!qcm_f323o_finite(v9826)) { return qcm_f323o_bad_result(QCM_F323O_NONFINITE); }
    float v9827 = v9818 * v3545; // F11388 %9827
    if (!qcm_f323o_finite(v9827)) { return qcm_f323o_bad_result(QCM_F323O_NONFINITE); }

 return qcm_F323OpticalResult_make(true,0u,float3(v9819, v9820, v9821),float3(v9825, v9826, v9827));
}

// Own Cd consumer F12655..12754, projected onto this computed selected contribution.
// The original tail caps accumulated prior + all light terms. This isolated material projection
// does not certify those absent accumulators, medium routing, or either native Target.
qcm_F323OpticalDisplay qcm_f323o_material_finish(qcm_F323OpticalMaterial m, qcm_F323OpticalResult r, float entity4) {
 if (!r.computed) {return qcm_F323OpticalDisplay_make(false,r.issues,((float3)(0.0)));}
 if (!qcm_f323o_finite(entity4)||!qcm_f323o_finite3(m.cd)||!qcm_f323o_finite3(r.diffuse)||!qcm_f323o_finite3(r.specular)) {return qcm_F323OpticalDisplay_make(false,QCM_F323O_NONFINITE,((float3)(0.0)));}
 if (any(m.cd<((float3)(0.0)))) {return qcm_F323OpticalDisplay_make(false,QCM_F323O_DOMAIN,((float3)(0.0)));}
 precise float v10966 = entity4;precise float v10959 = r.specular.x;precise float v10960 = r.specular.y;precise float v10961 = r.specular.z;
 precise float v10962 = r.diffuse.x;precise float v10963 = r.diffuse.y;precise float v10964 = r.diffuse.z;
 precise float v5414 = m.cd.x;precise float v5415 = m.cd.y;precise float v5416 = m.cd.z;
 float v10967 = v10966 * v10962; // F12657 %10967
 if (!qcm_f323o_finite(v10967)) {return qcm_F323OpticalDisplay_make(false,QCM_F323O_NONFINITE,((float3)(0.0)));}
 float v10968 = v10966 * v10963; // F12658 %10968
 if (!qcm_f323o_finite(v10968)) {return qcm_F323OpticalDisplay_make(false,QCM_F323O_NONFINITE,((float3)(0.0)));}
 float v10969 = v10966 * v10964; // F12659 %10969
 if (!qcm_f323o_finite(v10969)) {return qcm_F323OpticalDisplay_make(false,QCM_F323O_NONFINITE,((float3)(0.0)));}
 float v10970 = v10966 * v10960; // F12660 %10970
 if (!qcm_f323o_finite(v10970)) {return qcm_F323OpticalDisplay_make(false,QCM_F323O_NONFINITE,((float3)(0.0)));}
 float v10971 = v10966 * v10961; // F12661 %10971
 if (!qcm_f323o_finite(v10971)) {return qcm_F323OpticalDisplay_make(false,QCM_F323O_NONFINITE,((float3)(0.0)));}
 float v10972 = sqrt(v5414); // F12662 %10972
 if (!qcm_f323o_finite(v10972)) {return qcm_F323OpticalDisplay_make(false,QCM_F323O_NONFINITE,((float3)(0.0)));}
 float v10973 = sqrt(v5415); // F12663 %10973
 if (!qcm_f323o_finite(v10973)) {return qcm_F323OpticalDisplay_make(false,QCM_F323O_NONFINITE,((float3)(0.0)));}
 float v10974 = sqrt(v5416); // F12664 %10974
 if (!qcm_f323o_finite(v10974)) {return qcm_F323OpticalDisplay_make(false,QCM_F323O_NONFINITE,((float3)(0.0)));}
 float v10975 = v10967 * v10972; // F12665 %10975
 if (!qcm_f323o_finite(v10975)) {return qcm_F323OpticalDisplay_make(false,QCM_F323O_NONFINITE,((float3)(0.0)));}
 float v10976 = v10968 * v10973; // F12666 %10976
 if (!qcm_f323o_finite(v10976)) {return qcm_F323OpticalDisplay_make(false,QCM_F323O_NONFINITE,((float3)(0.0)));}
 float v10977 = v10974 * v10969; // F12667 %10977
 if (!qcm_f323o_finite(v10977)) {return qcm_F323OpticalDisplay_make(false,QCM_F323O_NONFINITE,((float3)(0.0)));}
 // Source class6390=false ordinary phis: preserve even the unused original11029 addition.
 precise float v11026 = v10975;precise float v11027 = v10976;precise float v11028 = v10977;
 float v11029 = v10960 + v10959; // F12732 %11029
 if (!qcm_f323o_finite(v11029)) {return qcm_F323OpticalDisplay_make(false,QCM_F323O_NONFINITE,((float3)(0.0)));}
 precise float v11030 = v10959;
 float v11031 = v11030 * v10966; // F12734 %11031
 if (!qcm_f323o_finite(v11031)) {return qcm_F323OpticalDisplay_make(false,QCM_F323O_NONFINITE,((float3)(0.0)));}
 precise float v11032 = v10970;precise float v11033 = v10971;
 float v11034 = min(v11026,32255.0); // F12737 %11034
 if (!qcm_f323o_finite(v11034)) {return qcm_F323OpticalDisplay_make(false,QCM_F323O_NONFINITE,((float3)(0.0)));}
 float v11035 = min(v11027,32255.0); // F12738 %11035
 if (!qcm_f323o_finite(v11035)) {return qcm_F323OpticalDisplay_make(false,QCM_F323O_NONFINITE,((float3)(0.0)));}
 float v11036 = min(v11028,32255.0); // F12739 %11036
 if (!qcm_f323o_finite(v11036)) {return qcm_F323OpticalDisplay_make(false,QCM_F323O_NONFINITE,((float3)(0.0)));}
 float v11037 = min(v11031,32255.0); // F12740 %11037
 if (!qcm_f323o_finite(v11037)) {return qcm_F323OpticalDisplay_make(false,QCM_F323O_NONFINITE,((float3)(0.0)));}
 float v11038 = min(v11032,32255.0); // F12741 %11038
 if (!qcm_f323o_finite(v11038)) {return qcm_F323OpticalDisplay_make(false,QCM_F323O_NONFINITE,((float3)(0.0)));}
 float v11039 = min(v11033,32255.0); // F12742 %11039
 if (!qcm_f323o_finite(v11039)) {return qcm_F323OpticalDisplay_make(false,QCM_F323O_NONFINITE,((float3)(0.0)));}
 float v11044 = v11034 * v10972; // F12749 %11044
 if (!qcm_f323o_finite(v11044)) {return qcm_F323OpticalDisplay_make(false,QCM_F323O_NONFINITE,((float3)(0.0)));}
 float v11045 = v11035 * v10973; // F12750 %11045
 if (!qcm_f323o_finite(v11045)) {return qcm_F323OpticalDisplay_make(false,QCM_F323O_NONFINITE,((float3)(0.0)));}
 float v11046 = v11036 * v10974; // F12751 %11046
 if (!qcm_f323o_finite(v11046)) {return qcm_F323OpticalDisplay_make(false,QCM_F323O_NONFINITE,((float3)(0.0)));}
 float v11047 = v11037 + v11044; // F12752 %11047
 if (!qcm_f323o_finite(v11047)) {return qcm_F323OpticalDisplay_make(false,QCM_F323O_NONFINITE,((float3)(0.0)));}
 float v11048 = v11038 + v11045; // F12753 %11048
 if (!qcm_f323o_finite(v11048)) {return qcm_F323OpticalDisplay_make(false,QCM_F323O_NONFINITE,((float3)(0.0)));}
 float v11049 = v11039 + v11046; // F12754 %11049
 if (!qcm_f323o_finite(v11049)) {return qcm_F323OpticalDisplay_make(false,QCM_F323O_NONFINITE,((float3)(0.0)));}
 // Internal computed RGB, not an editable terminal input.
 return qcm_F323OpticalDisplay_make(true,0u,float3(v11047, v11048, v11049));
}