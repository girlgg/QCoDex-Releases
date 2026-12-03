// requires: qcm_f323_optical, qcm_skin_sss
// Own f323 F7507..7582 + ordinary dualTarget finish F12655..12780.
// Cross-engine typed adapter, not an original frame/heap/clear claim.
struct qcm_F323MediumPacket {
 bool computed;uint issues;bool tracking_ge_one;bool medium_active;uint marker;
 float4 u6;float2 u7;
};
qcm_F323MediumPacket qcm_F323MediumPacket_make(bool computed, uint issues, bool tracking_ge_one, bool medium_active, uint marker, float4 u6, float2 u7) { qcm_F323MediumPacket result_struct = {computed, issues, tracking_ge_one, medium_active, marker, u6, u7}; return result_struct; }
struct qcm_F323MediumSplit {bool computed;uint issues;float3 target0;float3 target1;};
qcm_F323MediumSplit qcm_F323MediumSplit_make(bool computed, uint issues, float3 target0, float3 target1) { qcm_F323MediumSplit result_struct = {computed, issues, target0, target1}; return result_struct; }
struct qcm_F323MediumAddress {bool computed;uint issues;uint2 pixel;uint layer;};
qcm_F323MediumPacket qcm_f323m_bad_packet(uint i) {
 return qcm_F323MediumPacket_make(false,i,false,false,0u,((float4)(0.0)),((float2)(0.0)));
}
qcm_F323MediumSplit qcm_f323m_bad_split(uint i) {
 return qcm_F323MediumSplit_make(false,i,((float3)(0.0)),((float3)(0.0)));
}
// %2436 is loop tracking (%703 -> %1158/%2405 -> %2436), NOT %3554 M.
qcm_F323MediumPacket qcm_f323m_packet(float3 side, float coverage, float tracking, float3 cd, float reciprocal_clip_w, float camera8z, float scene133z, float2 scene273xy) {
 if (!qcm_f323o_finite3(side)||!qcm_f323o_finite(coverage)||!qcm_f323o_finite(tracking)
  ||!qcm_f323o_finite3(cd)||!qcm_f323o_finite(reciprocal_clip_w)
  ||!qcm_f323o_finite(camera8z)||!qcm_f323o_finite(scene133z)
  ||!qcm_f323o_finite(scene273xy.x)||!qcm_f323o_finite(scene273xy.y)) {
  return qcm_f323m_bad_packet(QCM_F323O_NONFINITE);
 }
 precise float v4840 = side.x;precise float v4841 = side.y;precise float v4842 = side.z;precise float v3545 = coverage;
 precise float v106 = reciprocal_clip_w;precise float v6326 = camera8z;precise float v6328 = scene133z;
 precise float v6347 = scene273xy.x;precise float v6349 = scene273xy.y;
    float v6322 = v4840 * v3545; // F7507 %6322
    if (!qcm_f323o_finite(v6322)) { return qcm_f323m_bad_packet(QCM_F323O_NONFINITE); }
    float v6323 = v4841 * v3545; // F7508 %6323
    if (!qcm_f323o_finite(v6323)) { return qcm_f323m_bad_packet(QCM_F323O_NONFINITE); }
    float v6324 = v4842 * v3545; // F7509 %6324
    if (!qcm_f323o_finite(v6324)) { return qcm_f323m_bad_packet(QCM_F323O_NONFINITE); }
    float v6329 = max(v6323, v6324); // F7514 %6329
    if (!qcm_f323o_finite(v6329)) { return qcm_f323m_bad_packet(QCM_F323O_NONFINITE); }
    float v6330 = max(v6322, v6329); // F7515 %6330
    if (!qcm_f323o_finite(v6330)) { return qcm_f323m_bad_packet(QCM_F323O_NONFINITE); }
    int v6331 = asint(v6330); // F7516 %6331
    if (v6331 < -17624637) { return qcm_f323m_bad_packet(QCM_F323O_DOMAIN); }
    int v6332 = 2129859010 - v6331; // F7517 %6332
    float v6333 = asfloat(v6332); // F7518 %6333
    if (!qcm_f323o_finite(v6333)) { return qcm_f323m_bad_packet(QCM_F323O_NONFINITE); }
    float v6334 = v106 * asfloat(0x3fe02757u); // F7519 %6334
    if (!qcm_f323o_finite(v6334)) { return qcm_f323m_bad_packet(QCM_F323O_NONFINITE); }
    float v6335 = v6334 * v6326; // F7520 %6335
    if (!qcm_f323o_finite(v6335)) { return qcm_f323m_bad_packet(QCM_F323O_NONFINITE); }
    float v6336 = v6335 * v6328; // F7521 %6336
    if (!qcm_f323o_finite(v6336)) { return qcm_f323m_bad_packet(QCM_F323O_NONFINITE); }
    float v6337 = v6336 * v6333; // F7522 %6337
    if (!qcm_f323o_finite(v6337)) { return qcm_f323m_bad_packet(QCM_F323O_NONFINITE); }
    float v6338 = v6337 * asfloat(0xbfb8aa3bu); // F7523 %6338
    if (!qcm_f323o_finite(v6338)) { return qcm_f323m_bad_packet(QCM_F323O_NONFINITE); }
    float v6339 = exp2(v6338); // F7524 %6339
    if (!qcm_f323o_finite(v6339)) { return qcm_f323m_bad_packet(QCM_F323O_NONFINITE); }
    float v6340 = v6339 * 0.25; // F7525 %6340
    if (!qcm_f323o_finite(v6340)) { return qcm_f323m_bad_packet(QCM_F323O_NONFINITE); }
    float v6341 = v6337 * asfloat(0xbef6384fu); // F7526 %6341
    if (!qcm_f323o_finite(v6341)) { return qcm_f323m_bad_packet(QCM_F323O_NONFINITE); }
    float v6342 = exp2(v6341); // F7527 %6342
    if (!qcm_f323o_finite(v6342)) { return qcm_f323m_bad_packet(QCM_F323O_NONFINITE); }
    float v6343 = v6342 * 0.75; // F7528 %6343
    if (!qcm_f323o_finite(v6343)) { return qcm_f323m_bad_packet(QCM_F323O_NONFINITE); }
    float v6344 = v6343 + v6340; // F7529 %6344
    if (!qcm_f323o_finite(v6344)) { return qcm_f323m_bad_packet(QCM_F323O_NONFINITE); }
    float v6345 = saturate(v6344); // F7530 %6345
    if (!qcm_f323o_finite(v6345)) { return qcm_f323m_bad_packet(QCM_F323O_NONFINITE); }
    float v6348 = v6347 * v6345; // F7533 %6348
    if (!qcm_f323o_finite(v6348)) { return qcm_f323m_bad_packet(QCM_F323O_NONFINITE); }
    float v6350 = 1.0 - v6349; // F7535 %6350
    if (!qcm_f323o_finite(v6350)) { return qcm_f323m_bad_packet(QCM_F323O_NONFINITE); }
    float v6351 = v6350 + v6348; // F7536 %6351
    if (!qcm_f323o_finite(v6351)) { return qcm_f323m_bad_packet(QCM_F323O_NONFINITE); }
    float v6352 = saturate(v6351); // F7537 %6352
    if (!qcm_f323o_finite(v6352)) { return qcm_f323m_bad_packet(QCM_F323O_NONFINITE); }
    float v6353 = v6352 * v6322; // F7538 %6353
    if (!qcm_f323o_finite(v6353)) { return qcm_f323m_bad_packet(QCM_F323O_NONFINITE); }
    float v6354 = v6352 * v6323; // F7539 %6354
    if (!qcm_f323o_finite(v6354)) { return qcm_f323m_bad_packet(QCM_F323O_NONFINITE); }
    float v6355 = v6352 * v6324; // F7540 %6355
    if (!qcm_f323o_finite(v6355)) { return qcm_f323m_bad_packet(QCM_F323O_NONFINITE); }
    float v6356 = max(v6354, v6355); // F7541 %6356
    if (!qcm_f323o_finite(v6356)) { return qcm_f323m_bad_packet(QCM_F323O_NONFINITE); }
    float v6357 = max(v6353, v6356); // F7542 %6357
    if (!qcm_f323o_finite(v6357)) { return qcm_f323m_bad_packet(QCM_F323O_NONFINITE); }

 bool v6358 = v6357>0.0;uint v6359 = uint(v6358); // F7543..7544
 bool v6360 = tracking>=1.0; // F7545 ordered own %2436 tracking
 uint v6361 = select(v6360, 0u, v6359);bool v6362 = v6361==0u;
 precise float v6371 = 0.0;precise float v6372 = 0.0;precise float v6373 = 0.0;precise float4 u6 = ((float4)(0.0));
 if (!v6362) {
  precise float v6364 = v6353*0.5;precise float v6365 = v6354*0.5;precise float v6366 = v6355*0.5;
  precise float v6367 = max(v6364,asfloat(0x3b808081u));
  precise float v6368 = max(v6365,asfloat(0x3b808081u));
  precise float v6369 = max(v6366,asfloat(0x3b808081u));
  if (!qcm_f323o_finite(v6364)||!qcm_f323o_finite(v6365)||!qcm_f323o_finite(v6366)
   ||!qcm_f323o_finite(v6367)||!qcm_f323o_finite(v6368)||!qcm_f323o_finite(v6369)
   ||any(cd<((float3)(0.0)))) {return qcm_f323m_bad_packet(QCM_F323O_DOMAIN);}
  v6371=v6367;v6372=v6368;v6373=v6369;
  // F7577..7580 sqrt is executed only on the original active edge.
  precise float v6385 = sqrt(cd.x);precise float v6386 = sqrt(cd.y);precise float v6387 = sqrt(cd.z);
  u6=float4(v6385, v6386, v6387, v6371);
  if (!qcm_f323o_finite3(u6.xyz)) {return qcm_f323m_bad_packet(QCM_F323O_NONFINITE);}
 }
 bool v6374 = v6361!=0u;uint v6375 = select(v6374, 128u, 0u);
 // Original inactive u7 unconditional zero write; original inactive u6 is unwritten.
 // In the MRT adapter inactive u6 uses the explicit per-frame zero clear carrier.
 return qcm_F323MediumPacket_make(true,0u,v6360,v6374,v6375,u6,float2(v6372, v6373));
}
// Original fptoui + shift address; layer is actual sampleIndex. No repaired conversion.
qcm_F323MediumAddress qcm_f323m_address(float2 position, uint sample_value, float2 camera9xy, uint2 extent) {
 qcm_F323MediumAddress a = (qcm_F323MediumAddress)0;
 if (!qcm_f323o_finite(position.x)||!qcm_f323o_finite(position.y)
  ||!qcm_f323o_finite(camera9xy.x)||!qcm_f323o_finite(camera9xy.y)||sample_value>=4u) {
  a.issues=QCM_F323O_DOMAIN;return a;
 }
 precise float v117 = camera9xy.x*position.x;precise float v118 = camera9xy.x*position.y;
 precise float v6379 = -0.0-camera9xy.y;
 if (!qcm_f323o_finite(v117)||!qcm_f323o_finite(v118)||!qcm_f323o_finite(v6379)
  ||v117<0.0||v118<0.0||v6379<0.0||v117>=4294967296.0||v118>=4294967296.0||v6379>=4294967296.0) {
  a.issues=QCM_F323O_DOMAIN;return a;
 }
 uint v6376 = uint(v117);uint v6377 = uint(v118);uint v6380 = uint(v6379);uint v6381 = v6380&31u;
 uint v6382 = v6376>>v6381;uint v6383 = v6377>>v6381;
 a.pixel=uint2(v6382, v6383);a.layer=sample_value;
 if (any(a.pixel>=extent)) {a.issues=QCM_F323O_DOMAIN;return a;}
 a.computed=true;return a;
}
// Same Cd/entity/caps as the first package; only the original medium/RT branches are restored.
// Incoming S/D are the internally computed selected contribution, NOT the full native accumulation.
qcm_F323MediumSplit qcm_f323m_split(qcm_F323OpticalMaterial m, qcm_F323OpticalResult r, float entity4, qcm_F323MediumPacket packet, uint class3649, uint4 raw8_reload) {
 if (!packet.computed) {return qcm_f323m_bad_split(packet.issues);}
 // The caller's original class601=false pre-global domain; do not fake its processed phi.
 if ((class3649&1u)!=0u) {return qcm_f323m_bad_split(QCM_F323O_UNSUPPORTED);}
 if (!r.computed) {return qcm_f323m_bad_split(r.issues);}
 if (!qcm_f323o_finite(entity4)||!qcm_f323o_finite3(m.cd)||!qcm_f323o_finite3(r.diffuse)||!qcm_f323o_finite3(r.specular)) {return qcm_f323m_bad_split(QCM_F323O_NONFINITE);}
 if (any(m.cd<((float3)(0.0)))) {return qcm_f323m_bad_split(QCM_F323O_DOMAIN);}
 precise float v10966 = entity4;precise float v10959 = r.specular.x;precise float v10960 = r.specular.y;precise float v10961 = r.specular.z;
 precise float v10962 = r.diffuse.x;precise float v10963 = r.diffuse.y;precise float v10964 = r.diffuse.z;
 precise float v5414 = m.cd.x;precise float v5415 = m.cd.y;precise float v5416 = m.cd.z;
 float v10967 = v10966 * v10962; // F12657 %10967
 if (!qcm_f323o_finite(v10967)) {return qcm_f323m_bad_split(QCM_F323O_NONFINITE);}
 float v10968 = v10966 * v10963; // F12658 %10968
 if (!qcm_f323o_finite(v10968)) {return qcm_f323m_bad_split(QCM_F323O_NONFINITE);}
 float v10969 = v10966 * v10964; // F12659 %10969
 if (!qcm_f323o_finite(v10969)) {return qcm_f323m_bad_split(QCM_F323O_NONFINITE);}
 float v10970 = v10966 * v10960; // F12660 %10970
 if (!qcm_f323o_finite(v10970)) {return qcm_f323m_bad_split(QCM_F323O_NONFINITE);}
 float v10971 = v10966 * v10961; // F12661 %10971
 if (!qcm_f323o_finite(v10971)) {return qcm_f323m_bad_split(QCM_F323O_NONFINITE);}
 float v10972 = sqrt(v5414); // F12662 %10972
 if (!qcm_f323o_finite(v10972)) {return qcm_f323m_bad_split(QCM_F323O_NONFINITE);}
 float v10973 = sqrt(v5415); // F12663 %10973
 if (!qcm_f323o_finite(v10973)) {return qcm_f323m_bad_split(QCM_F323O_NONFINITE);}
 float v10974 = sqrt(v5416); // F12664 %10974
 if (!qcm_f323o_finite(v10974)) {return qcm_f323m_bad_split(QCM_F323O_NONFINITE);}
 float v10975 = v10967 * v10972; // F12665 %10975
 if (!qcm_f323o_finite(v10975)) {return qcm_f323m_bad_split(QCM_F323O_NONFINITE);}
 float v10976 = v10968 * v10973; // F12666 %10976
 if (!qcm_f323o_finite(v10976)) {return qcm_f323m_bad_split(QCM_F323O_NONFINITE);}
 float v10977 = v10974 * v10969; // F12667 %10977
 if (!qcm_f323o_finite(v10977)) {return qcm_f323m_bad_split(QCM_F323O_NONFINITE);}
 // Source class6390=false ordinary phis: preserve even the unused original11029 addition.
 precise float v11026 = v10975;precise float v11027 = v10976;precise float v11028 = v10977;
 float v11029 = v10960 + v10959; // F12732 %11029
 if (!qcm_f323o_finite(v11029)) {return qcm_f323m_bad_split(QCM_F323O_NONFINITE);}
 precise float v11030 = v10959;
 float v11031 = v11030 * v10966; // F12734 %11031
 if (!qcm_f323o_finite(v11031)) {return qcm_f323m_bad_split(QCM_F323O_NONFINITE);}
 precise float v11032 = v10970;precise float v11033 = v10971;
 float v11034 = min(v11026,32255.0); // F12737 %11034
 if (!qcm_f323o_finite(v11034)) {return qcm_f323m_bad_split(QCM_F323O_NONFINITE);}
 float v11035 = min(v11027,32255.0); // F12738 %11035
 if (!qcm_f323o_finite(v11035)) {return qcm_f323m_bad_split(QCM_F323O_NONFINITE);}
 float v11036 = min(v11028,32255.0); // F12739 %11036
 if (!qcm_f323o_finite(v11036)) {return qcm_f323m_bad_split(QCM_F323O_NONFINITE);}
 float v11037 = min(v11031,32255.0); // F12740 %11037
 if (!qcm_f323o_finite(v11037)) {return qcm_f323m_bad_split(QCM_F323O_NONFINITE);}
 float v11038 = min(v11032,32255.0); // F12741 %11038
 if (!qcm_f323o_finite(v11038)) {return qcm_f323m_bad_split(QCM_F323O_NONFINITE);}
 float v11039 = min(v11033,32255.0); // F12742 %11039
 if (!qcm_f323o_finite(v11039)) {return qcm_f323m_bad_split(QCM_F323O_NONFINITE);}

 uint v11040 = class3649&128u;uint v11041 = packet.marker|v11040;bool v11042 = v11041==0u;
 precise float v11051 = v11037;precise float v11052 = v11038;precise float v11053 = v11039;
 if (v11042) {
  precise float v11044 = v11034*v10972;precise float v11045 = v11035*v10973;precise float v11046 = v11036*v10974;
  precise float v11047 = v11037+v11044;precise float v11048 = v11038+v11045;precise float v11049 = v11039+v11046;
  if (!qcm_f323o_finite(v11044)||!qcm_f323o_finite(v11045)||!qcm_f323o_finite(v11046)
   ||!qcm_f323o_finite(v11047)||!qcm_f323o_finite(v11048)||!qcm_f323o_finite(v11049)) {
   return qcm_f323m_bad_split(QCM_F323O_NONFINITE);
  }
  v11051=v11047;v11052=v11048;v11053=v11049;
 }
 // class6390 false phis; tracking removes Target1 independently of Side active marker.
 precise float v11054 = v11052;precise float v11055 = v11053;
 precise float v11056 = select(packet.tracking_ge_one, 0.0, v11034);
 precise float v11057 = select(packet.tracking_ge_one, 0.0, v11035);
 precise float v11058 = select(packet.tracking_ge_one, 0.0, v11036);
 // Independent immutable-file t42+40 reload. Bit13 affects only Target0.
 uint v11060 = raw8_reload.z;uint v11061 = v11060&8192u;bool v11062 = v11061!=0u;
 precise float v11063 = select(v11062, 0.0, v11051);precise float v11064 = select(v11062, 0.0, v11054);
 precise float v11065 = select(v11062, 0.0, v11055);
 return qcm_F323MediumSplit_make(true,0u,float3(v11063, v11064, v11065),float3(v11056, v11057, v11058));
}

// Private Main547b finite-interior interval for this f323 consumer only.
// Original p1=FMin(1,CDFouter) admits 1; only the extra whole-channel p1>=1
// rejection is removed. p0 restriction, finite/count/conversion checks and
// actual phase/inverse v>0 domains remain. No Log0/Inf/native-fast policy.
qcm_skin_sss_Interval qcm_f323m_sss_interval(qcm_skin_sss_Profile profile, qcm_skin_sss_Footprint footprint, float count_control, float depth_reject_scale) {
    uint result_issues = 0u;
    float3 result_p0 = ((float3)(0.0));
    float3 result_p1 = ((float3)(0.0));
    float3 result_delta = ((float3)(0.0));
    float3 result_channel_weight = ((float3)(0.0));
    uint result_count = 0u;
    float result_inverse_count = 0.0;
    float result_scale_per_sample = 0.0;
    float result_depth_inverse = 0.0;
    result_issues = profile.issues | footprint.issues;
    if (!profile.enabled) { result_issues |= qcm_skin_sss_issue_inactive_call; }
    if (!qcm_skin_sss_finite(count_control) || !qcm_skin_sss_finite(depth_reject_scale)) {
        result_issues |= qcm_skin_sss_issue_nonfinite;
    }
    if (result_issues != 0u) { return qcm_skin_sss_Interval_make(result_issues, result_p0, result_p1, result_delta, result_channel_weight, result_count, result_inverse_count, result_scale_per_sample, result_depth_inverse); }
    qcm_skin_sss_RGB c0 = qcm_skin_sss_cdf(profile.q, footprint.inner_radius);
    qcm_skin_sss_RGB c1 = qcm_skin_sss_cdf(profile.q, footprint.outer_radius);
    result_issues |= c0.issues | c1.issues;
    if (result_issues != 0u) { return qcm_skin_sss_Interval_make(result_issues, result_p0, result_p1, result_delta, result_channel_weight, result_count, result_inverse_count, result_scale_per_sample, result_depth_inverse); }
    result_p0 = clamp(c0.rgb, ((float3)(0.0)), ((float3)(1.0)));
    result_p1 = min(((float3)(1.0)), c1.rgb);
    result_delta = clamp(result_p1 - result_p0, ((float3)(0.0)), ((float3)(1.0)));
    precise float max_delta = max(result_delta.x, max(result_delta.y, result_delta.z));
    precise float count_value = max_delta * count_control;
    if (!qcm_skin_sss_finite(count_value) || count_value < 0.0 ||
        count_value >= asfloat(0x4f000000u)) {
        result_issues |= qcm_skin_sss_issue_conversion;
        return qcm_skin_sss_Interval_make(result_issues, result_p0, result_p1, result_delta, result_channel_weight, result_count, result_inverse_count, result_scale_per_sample, result_depth_inverse);
    }
    result_count = uint(count_value);
    precise float inverse_count = 1.0 / float(result_count);
    result_inverse_count = select(result_count != 0u, inverse_count, 0.0);
    result_scale_per_sample = result_inverse_count * asfloat(0x3d22f983u);
    precise float msum = (profile.mfp.y + profile.mfp.x) + profile.mfp.z;
    if (msum > asfloat(0x38d1b717u)) {
        result_channel_weight = profile.mfp / msum;
    } else {
        result_channel_weight = ((float3)(asfloat(0x3eaaaaabu)));
    }
    precise float max_mfp = max(profile.mfp.x, max(profile.mfp.y, profile.mfp.z));
    precise float ds = max_mfp * depth_reject_scale;
    if (!qcm_skin_sss_finite(msum) || !qcm_skin_sss_finite3(result_channel_weight) ||
        !qcm_skin_sss_finite(ds)) {
        result_issues |= qcm_skin_sss_issue_nonfinite;
        return qcm_skin_sss_Interval_make(result_issues, result_p0, result_p1, result_delta, result_channel_weight, result_count, result_inverse_count, result_scale_per_sample, result_depth_inverse);
    }
    precise float inverse_ds = 1.0 / ds; // Original div-before-select, including its zero guard.
    result_depth_inverse = select(ds > asfloat(0x38d1b717u), inverse_ds, 0.0);
    // F32 p0/p1==1 is not fixed by an epsilon cap. count0 does not execute the
    // inverse; when looping, every selectable channel must satisfy this bound,
    // and phase additionally checks its actually computed v.
    if (any(result_p1 < ((float3)(0.0))) ||
        (result_count != 0u && (any(result_p0 >= ((float3)(1.0)))))) {
        result_issues |= qcm_skin_sss_issue_cdf_endpoint;
    }
    if (!qcm_skin_sss_finite(result_depth_inverse) || !qcm_skin_sss_finite(result_inverse_count)) {
        result_issues |= qcm_skin_sss_issue_nonfinite;
    }
    return qcm_skin_sss_Interval_make(result_issues, result_p0, result_p1, result_delta, result_channel_weight, result_count, result_inverse_count, result_scale_per_sample, result_depth_inverse);
}