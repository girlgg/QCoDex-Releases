// requires: qcm_hair_16c_response
// Own PS2e3c active finite tube-light kernel, separate from source list acquisition.
// Source medium sentinel=64504; film/extra inactive raw branches, no atlas visibility.
// All payloads are private material values; failed data cannot be consumed as black.
struct qcm_Hair16cLocalLight {
    uint issues; bool computed; float3 primary; float3 diffuse;
    float2 lut_uv;
};
qcm_Hair16cLocalLight qcm_Hair16cLocalLight_make(uint issues, bool computed, float3 primary, float3 diffuse, float2 lut_uv) { qcm_Hair16cLocalLight result_struct = {issues, computed, primary, diffuse, lut_uv}; return result_struct; }qcm_Hair16cLocalLight qcm_hair16c_local_failure(uint i) {
    return qcm_Hair16cLocalLight_make(i,false,((float3)(0.0)),((float3)(0.0)),((float2)(0.0)));
}
struct qcm_Hair16cLocalInputs {
    qcm_Hair2e3cQualification source;
    float3 position; float3 away; float3 normal;
    float3 axis_a; float3 axis_b; float3 reflected;
    float filtered_g; float local_g; float anisotropy; float occlusion;
    float micro; float coat_h; float coat_amount; float3 coat_color;
    float3 f0; float3 cd; float3 prefix_s; float prefix_scale; float compensation_phi;
    float nv_raw; float nv;
    float3 record_axis; float3 record_position; float3 record_rgb;
    float record_radius; float record_distance_add; float record_smoothness;
    float scene30_x; float coverage;
    float3 visibility; qcm_Hair2e3cQualification visibility_source;
    uint medium_word; float extra; float film;
};
qcm_Hair16cLocalInputs qcm_Hair16cLocalInputs_make(qcm_Hair2e3cQualification source, float3 position, float3 away, float3 normal, float3 axis_a, float3 axis_b, float3 reflected, float filtered_g, float local_g, float anisotropy, float occlusion, float micro, float coat_h, float coat_amount, float3 coat_color, float3 f0, float3 cd, float3 prefix_s, float prefix_scale, float compensation_phi, float nv_raw, float nv, float3 record_axis, float3 record_position, float3 record_rgb, float record_radius, float record_distance_add, float record_smoothness, float scene30_x, float coverage, float3 visibility, qcm_Hair2e3cQualification visibility_source, uint medium_word, float extra, float film) { qcm_Hair16cLocalInputs result_struct = {source, position, away, normal, axis_a, axis_b, reflected, filtered_g, local_g, anisotropy, occlusion, micro, coat_h, coat_amount, coat_color, f0, cd, prefix_s, prefix_scale, compensation_phi, nv_raw, nv, record_axis, record_position, record_rgb, record_radius, record_distance_add, record_smoothness, scene30_x, coverage, visibility, visibility_source, medium_word, extra, film}; return result_struct; }struct qcm_Hair16cLocalGeometry {
    uint issues; bool computed; bool enabled; float axis_norm;
    float3 center_direction; float3 position_delta;
    float gm; float second_g; float lh; float nl; float extent_response; float2 lut_uv; float3 radiance;
};
qcm_Hair16cLocalGeometry qcm_Hair16cLocalGeometry_make(uint issues, bool computed, bool enabled, float axis_norm, float3 center_direction, float3 position_delta, float gm, float second_g, float lh, float nl, float extent_response, float2 lut_uv, float3 radiance) { qcm_Hair16cLocalGeometry result_struct = {issues, computed, enabled, axis_norm, center_direction, position_delta, gm, second_g, lh, nl, extent_response, lut_uv, radiance}; return result_struct; }qcm_Hair16cLocalGeometry qcm_hair16c_local_geometry_failure(uint i) {
    return qcm_Hair16cLocalGeometry_make(i,false,false,0.0,((float3)(0.0)),((float3)(0.0)),0.0,0.0,0.0,0.0,0.0,((float2)(0.0)),((float3)(0.0)));
}
qcm_Hair16cLocalGeometry qcm_hair16c_local_geometry(qcm_Hair16cLocalInputs p) {
    uint qi = qcm_hair_2e3c_qualification_issues(p.source)|qcm_hair_2e3c_qualification_issues(p.visibility_source);
    if (qi!=0u) { return qcm_hair16c_local_geometry_failure(qi); }
    if (p.medium_word!=64504u || p.extra!=0.0 || p.film!=0.0) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_unsupported); }
    if (!qcm_hair_2e3c_finite3(p.visibility) || any(p.visibility<((float3)(0.0))) || any(p.visibility>((float3)(1.0)))) {
        return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_range);
    }
    if (min(p.visibility.x,min(p.visibility.y,p.visibility.z))<asfloat(0x38800000u)) {
        return qcm_Hair16cLocalGeometry_make(0u,true,false,0.0,((float3)(0.0)),((float3)(0.0)),0.0,0.0,0.0,0.0,0.0,((float2)(0.0)),((float3)(0.0)));
    }
float v274 = p.position.x;
if (!qcm_hair_2e3c_finite(v274)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
float v276 = p.position.y;
if (!qcm_hair_2e3c_finite(v276)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
float v278 = p.position.z;
if (!qcm_hair_2e3c_finite(v278)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
float v666 = p.away.x;
if (!qcm_hair_2e3c_finite(v666)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
float v668 = p.away.y;
if (!qcm_hair_2e3c_finite(v668)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
float v670 = p.away.z;
if (!qcm_hair_2e3c_finite(v670)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
float v667 = -0.0-p.away.x;
if (!qcm_hair_2e3c_finite(v667)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
float v669 = -0.0-p.away.y;
if (!qcm_hair_2e3c_finite(v669)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
float v671 = -0.0-p.away.z;
if (!qcm_hair_2e3c_finite(v671)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
float v5571 = p.normal.x;
if (!qcm_hair_2e3c_finite(v5571)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
float v5572 = p.normal.y;
if (!qcm_hair_2e3c_finite(v5572)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
float v5573 = p.normal.z;
if (!qcm_hair_2e3c_finite(v5573)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
float v5575 = p.occlusion;
if (!qcm_hair_2e3c_finite(v5575)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
float v5577 = p.coat_amount;
if (!qcm_hair_2e3c_finite(v5577)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
float v5578 = p.micro;
if (!qcm_hair_2e3c_finite(v5578)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
float v6308 = p.filtered_g;
if (!qcm_hair_2e3c_finite(v6308)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
float v5015 = p.local_g;
if (!qcm_hair_2e3c_finite(v5015)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
float v2516 = p.anisotropy;
if (!qcm_hair_2e3c_finite(v2516)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
float v2523 = p.coat_h;
if (!qcm_hair_2e3c_finite(v2523)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
float v3752 = p.axis_a.x;
if (!qcm_hair_2e3c_finite(v3752)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
float v3753 = p.axis_a.y;
if (!qcm_hair_2e3c_finite(v3753)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
float v3754 = p.axis_a.z;
if (!qcm_hair_2e3c_finite(v3754)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
float v3763 = p.axis_b.x;
if (!qcm_hair_2e3c_finite(v3763)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
float v3764 = p.axis_b.y;
if (!qcm_hair_2e3c_finite(v3764)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
float v3765 = p.axis_b.z;
if (!qcm_hair_2e3c_finite(v3765)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
float v6542 = p.nv_raw;
if (!qcm_hair_2e3c_finite(v6542)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
float v6543 = p.nv;
if (!qcm_hair_2e3c_finite(v6543)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
float v6549 = p.reflected.x;
if (!qcm_hair_2e3c_finite(v6549)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
float v6550 = p.reflected.y;
if (!qcm_hair_2e3c_finite(v6550)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
float v6551 = p.reflected.z;
if (!qcm_hair_2e3c_finite(v6551)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
float v5565 = p.f0.x;
if (!qcm_hair_2e3c_finite(v5565)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
float v5566 = p.f0.y;
if (!qcm_hair_2e3c_finite(v5566)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
float v6541 = p.f0.z;
if (!qcm_hair_2e3c_finite(v6541)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
float v5568 = p.cd.x;
if (!qcm_hair_2e3c_finite(v5568)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
float v5569 = p.cd.y;
if (!qcm_hair_2e3c_finite(v5569)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
float v5570 = p.cd.z;
if (!qcm_hair_2e3c_finite(v5570)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
float v2505 = p.coat_color.x;
if (!qcm_hair_2e3c_finite(v2505)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
float v2506 = p.coat_color.y;
if (!qcm_hair_2e3c_finite(v2506)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
float v2507 = p.coat_color.z;
if (!qcm_hair_2e3c_finite(v2507)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
float v9634 = p.compensation_phi;
if (!qcm_hair_2e3c_finite(v9634)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
float v3639 = p.coverage;
if (!qcm_hair_2e3c_finite(v3639)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
float v10229 = p.record_distance_add;
if (!qcm_hair_2e3c_finite(v10229)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
float v10231 = p.record_smoothness;
if (!qcm_hair_2e3c_finite(v10231)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
float v10235 = p.record_axis.x;
if (!qcm_hair_2e3c_finite(v10235)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
float v10236 = p.record_axis.y;
if (!qcm_hair_2e3c_finite(v10236)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
float v10237 = p.record_axis.z;
if (!qcm_hair_2e3c_finite(v10237)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
float v10239 = p.record_radius;
if (!qcm_hair_2e3c_finite(v10239)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
float v10241 = p.record_position.x;
if (!qcm_hair_2e3c_finite(v10241)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
float v10242 = p.record_position.y;
if (!qcm_hair_2e3c_finite(v10242)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
float v10243 = p.record_position.z;
if (!qcm_hair_2e3c_finite(v10243)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
float v10225 = p.record_rgb.x;
if (!qcm_hair_2e3c_finite(v10225)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
float v10226 = p.record_rgb.y;
if (!qcm_hair_2e3c_finite(v10226)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
float v10227 = p.record_rgb.z;
if (!qcm_hair_2e3c_finite(v10227)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
float v10286 = p.scene30_x;
if (!qcm_hair_2e3c_finite(v10286)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
float v10261 = p.record_rgb.z;
if (!qcm_hair_2e3c_finite(v10261)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
float v10263 = p.record_rgb.y;
if (!qcm_hair_2e3c_finite(v10263)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
float v10265 = p.record_rgb.x;
if (!qcm_hair_2e3c_finite(v10265)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
float v10722 = p.visibility.x;
if (!qcm_hair_2e3c_finite(v10722)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
float v10723 = p.visibility.y;
if (!qcm_hair_2e3c_finite(v10723)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
float v10724 = p.visibility.z;
if (!qcm_hair_2e3c_finite(v10724)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
// F11859 / %10266
float v10266 = dot(float3(v10235, v10236, v10237),float3(v10235, v10236, v10237));
if (!qcm_hair_2e3c_finite(v10266)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
// F11860 / %10267
float v10267 = v274 - v10241;
if (!qcm_hair_2e3c_finite(v10267)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
// F11861 / %10268
float v10268 = v276 - v10242;
if (!qcm_hair_2e3c_finite(v10268)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
// F11862 / %10269
float v10269 = v278 - v10243;
if (!qcm_hair_2e3c_finite(v10269)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
// F11863 / %10270
float v10270 = dot(float3(v10267, v10268, v10269),float3(v10235, v10236, v10237));
if (!qcm_hair_2e3c_finite(v10270)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
// F11864 / %10271
if (v10266==0.0) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_numeric_domain); }
float v10271 = v10270 / v10266;
if (!qcm_hair_2e3c_finite(v10271)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
// F11865 / %10272
float v10272 = max(v10271,-1.000000e+00);
if (!qcm_hair_2e3c_finite(v10272)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
// F11866 / %10273
float v10273 = min(v10272,1.000000e+00);
if (!qcm_hair_2e3c_finite(v10273)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
// F11867 / %10274
float v10274 = v10273 * v10235;
if (!qcm_hair_2e3c_finite(v10274)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
// F11868 / %10275
float v10275 = v10273 * v10236;
if (!qcm_hair_2e3c_finite(v10275)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
// F11869 / %10276
float v10276 = v10273 * v10237;
if (!qcm_hair_2e3c_finite(v10276)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
// F11870 / %10277
float v10277 = v10274 + v10241;
if (!qcm_hair_2e3c_finite(v10277)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
// F11871 / %10278
float v10278 = v10275 + v10242;
if (!qcm_hair_2e3c_finite(v10278)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
// F11872 / %10279
float v10279 = v10276 + v10243;
if (!qcm_hair_2e3c_finite(v10279)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
// F11873 / %10280
float v10280 = v10277 - v274;
if (!qcm_hair_2e3c_finite(v10280)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
// F11874 / %10281
float v10281 = v10278 - v276;
if (!qcm_hair_2e3c_finite(v10281)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
// F11875 / %10282
float v10282 = v10279 - v278;
if (!qcm_hair_2e3c_finite(v10282)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
// F11876 / %10283
float v10283 = dot(float3(v10280, v10281, v10282),float3(v10280, v10281, v10282));
if (!qcm_hair_2e3c_finite(v10283)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
// F11877 / %10284
if (v10283<0.0) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_normalization); }
float v10284 = sqrt(v10283);
if (!qcm_hair_2e3c_finite(v10284)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
// F11880 / %10287
float v10287 = v10286 * v10265;
if (!qcm_hair_2e3c_finite(v10287)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
// F11881 / %10288
float v10288 = v10286 * v10263;
if (!qcm_hair_2e3c_finite(v10288)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
// F11882 / %10289
float v10289 = v10286 * v10261;
if (!qcm_hair_2e3c_finite(v10289)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
// F11883 / %10290
if (v10284==0.0) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_numeric_domain); }
float v10290 = 1.000000e+00 / v10284;
if (!qcm_hair_2e3c_finite(v10290)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
// F11884 / %10291
float v10291 = v10290 * v10280;
if (!qcm_hair_2e3c_finite(v10291)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
// F11885 / %10292
float v10292 = v10290 * v10281;
if (!qcm_hair_2e3c_finite(v10292)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
// F11886 / %10293
float v10293 = v10290 * v10282;
if (!qcm_hair_2e3c_finite(v10293)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
precise float v10312 = v10287; precise float v10313 = v10288; precise float v10314 = v10289;
// F11912 / %10315
float v10315 = v10241 - v274;
if (!qcm_hair_2e3c_finite(v10315)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
// F11913 / %10316
float v10316 = v10242 - v276;
if (!qcm_hair_2e3c_finite(v10316)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
// F11914 / %10317
float v10317 = v10243 - v278;
if (!qcm_hair_2e3c_finite(v10317)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12389 / %10725
float v10725 = v10231 * v6308;
if (!qcm_hair_2e3c_finite(v10725)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12390 / %10726
float v10726 = v10231 * v5015;
if (!qcm_hair_2e3c_finite(v10726)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12391 / %10727
float v10727 = dot(float3(v5571, v5572, v5573),float3(v10291, v10292, v10293));
if (!qcm_hair_2e3c_finite(v10727)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12392 / %10728
float v10728 = asfloat(0x80000000u) - v10727;
if (!qcm_hair_2e3c_finite(v10728)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12393 / %10729
float v10729 = qcm_hair_2e3c_sat(v10728);
if (!qcm_hair_2e3c_finite(v10729)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12394 / %10730
float v10730 = v10729 + 1.000000e+00;
if (!qcm_hair_2e3c_finite(v10730)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12395 / %10731
float v10731 = v10730 * v10291;
if (!qcm_hair_2e3c_finite(v10731)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12396 / %10732
float v10732 = v10730 * v10292;
if (!qcm_hair_2e3c_finite(v10732)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12397 / %10733
float v10733 = v10730 * v10293;
if (!qcm_hair_2e3c_finite(v10733)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12398 / %10734
float v10734 = v10731 + v5571;
if (!qcm_hair_2e3c_finite(v10734)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12399 / %10735
float v10735 = v10732 + v5572;
if (!qcm_hair_2e3c_finite(v10735)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12400 / %10736
float v10736 = v10733 + v5573;
if (!qcm_hair_2e3c_finite(v10736)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12401 / %10737
float v10737 = dot(float3(v10291, v10292, v10293),float3(v10280, v10281, v10282));
if (!qcm_hair_2e3c_finite(v10737)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12402 / %10738
float v10738 = dot(float3(v10291, v10292, v10293),float3(v10734, v10735, v10736));
if (!qcm_hair_2e3c_finite(v10738)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12403 / %10739
if (v10738==0.0) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_numeric_domain); }
float v10739 = 1.000000e+00 / v10738;
if (!qcm_hair_2e3c_finite(v10739)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12404 / %10740
float v10740 = v10739 * v10737;
if (!qcm_hair_2e3c_finite(v10740)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12405 / %10741
float v10741 = v10740 * v10734;
if (!qcm_hair_2e3c_finite(v10741)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12406 / %10742
float v10742 = v10740 * v10735;
if (!qcm_hair_2e3c_finite(v10742)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12407 / %10743
float v10743 = v10740 * v10736;
if (!qcm_hair_2e3c_finite(v10743)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12408 / %10744
float v10744 = v10741 + v10267;
if (!qcm_hair_2e3c_finite(v10744)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12409 / %10745
float v10745 = v10742 + v10268;
if (!qcm_hair_2e3c_finite(v10745)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12410 / %10746
float v10746 = v10743 + v10269;
if (!qcm_hair_2e3c_finite(v10746)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12411 / %10747
float v10747 = dot(float3(v10744, v10745, v10746),float3(v10235, v10236, v10237));
if (!qcm_hair_2e3c_finite(v10747)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12412 / %10748
if (v10266==0.0) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_numeric_domain); }
float v10748 = v10747 / v10266;
if (!qcm_hair_2e3c_finite(v10748)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12413 / %10749
float v10749 = max(v10748,-1.000000e+00);
if (!qcm_hair_2e3c_finite(v10749)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12414 / %10750
float v10750 = min(v10749,1.000000e+00);
if (!qcm_hair_2e3c_finite(v10750)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12415 / %10751
float v10751 = v10750 * v10235;
if (!qcm_hair_2e3c_finite(v10751)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12416 / %10752
float v10752 = v10750 * v10236;
if (!qcm_hair_2e3c_finite(v10752)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12417 / %10753
float v10753 = v10750 * v10237;
if (!qcm_hair_2e3c_finite(v10753)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12418 / %10754
float v10754 = v10751 + v10315;
if (!qcm_hair_2e3c_finite(v10754)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12419 / %10755
float v10755 = v10752 + v10316;
if (!qcm_hair_2e3c_finite(v10755)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12420 / %10756
float v10756 = v10753 + v10317;
if (!qcm_hair_2e3c_finite(v10756)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12421 / %10757
float v10757 = dot(float3(v10754, v10755, v10756),float3(v10754, v10755, v10756));
if (!qcm_hair_2e3c_finite(v10757)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12422 / %10758
if (v10757<0.0) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_normalization); }
float v10758 = sqrt(v10757);
if (!qcm_hair_2e3c_finite(v10758)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12423 / %10759
if (v10758==0.0) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_numeric_domain); }
float v10759 = 1.000000e+00 / v10758;
if (!qcm_hair_2e3c_finite(v10759)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12424 / %10760
float v10760 = v10759 * v10754;
if (!qcm_hair_2e3c_finite(v10760)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12425 / %10761
float v10761 = v10759 * v10755;
if (!qcm_hair_2e3c_finite(v10761)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12426 / %10762
float v10762 = v10759 * v10756;
if (!qcm_hair_2e3c_finite(v10762)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12427 / %10763
float v10763 = v10758 + v10229;
if (!qcm_hair_2e3c_finite(v10763)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12428 / %10764
if (v10763==0.0) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_numeric_domain); }
float v10764 = 1.000000e+00 / v10763;
if (!qcm_hair_2e3c_finite(v10764)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12429 / %10765
float v10765 = v10760 - v666;
if (!qcm_hair_2e3c_finite(v10765)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12430 / %10766
float v10766 = v10761 - v668;
if (!qcm_hair_2e3c_finite(v10766)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12431 / %10767
float v10767 = v10762 - v670;
if (!qcm_hair_2e3c_finite(v10767)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12432 / %10768
float v10768 = dot(float3(v10765, v10766, v10767),float3(v10765, v10766, v10767));
if (!qcm_hair_2e3c_finite(v10768)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12433 / %10769
if (v10768<=0.0) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_normalization); }
float v10769 = rsqrt(v10768);
if (!qcm_hair_2e3c_finite(v10769)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12434 / %10770
float v10770 = v10769 * v10765;
if (!qcm_hair_2e3c_finite(v10770)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12435 / %10771
float v10771 = v10769 * v10766;
if (!qcm_hair_2e3c_finite(v10771)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12436 / %10772
float v10772 = v10769 * v10767;
if (!qcm_hair_2e3c_finite(v10772)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12437 / %10773
float v10773 = dot(float3(v667, v669, v671),float3(v10770, v10771, v10772));
if (!qcm_hair_2e3c_finite(v10773)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12438 / %10774
float v10774 = dot(float3(v10760, v10761, v10762),float3(v5571, v5572, v5573));
if (!qcm_hair_2e3c_finite(v10774)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12439 / %10775
float v10775 = v10764 * v10239;
if (!qcm_hair_2e3c_finite(v10775)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12440 / %10776
bool v10776 = v10774 < v10775;
precise float v10785 = v10774;
if (v10776) {
// F12444 / %10778
float v10778 = asfloat(0x80000000u) - v10775;
if (!qcm_hair_2e3c_finite(v10778)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12445 / %10779
float v10779 = max(v10774,v10778);
if (!qcm_hair_2e3c_finite(v10779)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12446 / %10780
float v10780 = v10779 + v10775;
if (!qcm_hair_2e3c_finite(v10780)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12447 / %10781
float v10781 = v10780 * v10780;
if (!qcm_hair_2e3c_finite(v10781)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12448 / %10782
float v10782 = v10775 * 4.000000e+00;
if (!qcm_hair_2e3c_finite(v10782)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12449 / %10783
if (v10782==0.0) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_numeric_domain); }
float v10783 = v10781 / v10782;
if (!qcm_hair_2e3c_finite(v10783)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
v10785=v10783;
}
// F12454 / %10786
float v10786 = v10775 * v10775;
if (!qcm_hair_2e3c_finite(v10786)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12455 / %10787
float v10787 = v10786 * v10785;
if (!qcm_hair_2e3c_finite(v10787)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12456 / %10788
bool v10788 = v10266 < asfloat(0x3dcccccdu);
precise float v10798 = 1.0;
if (!v10788) {
// F12460 / %10790
bool v10790 = v10775 > 1.000000e+00;
// F12461 / %10791
if (v10239==0.0) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_numeric_domain); }
float v10791 = 1.000000e+00 / v10239;
if (!qcm_hair_2e3c_finite(v10791)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12462 / %10792
float v10792 = select(v10790, v10791, v10764);
if (!qcm_hair_2e3c_finite(v10792)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12463 / %10793
float v10793 = v10792 * v10792;
if (!qcm_hair_2e3c_finite(v10793)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12464 / %10794
float v10794 = v10793 * v10266;
if (!qcm_hair_2e3c_finite(v10794)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12465 / %10795
float v10795 = v10794 + 1.000000e+00;
if (!qcm_hair_2e3c_finite(v10795)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12466 / %10796
if (v10795<=0.0) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_normalization); }
float v10796 = rsqrt(v10795);
if (!qcm_hair_2e3c_finite(v10796)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
v10798=v10796;
}
// F12471 / %10799
float v10799 = v10787 * v10798;
if (!qcm_hair_2e3c_finite(v10799)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
precise float2 uv = float2(v10774*0.984375+0.0078125, v10725*0.984375+0.0078125);
if (!qcm_hair_2e3c_finite2(uv)) { return qcm_hair16c_local_geometry_failure(qcm_hair_2e3c_issue_nonfinite); }
return qcm_Hair16cLocalGeometry_make(0u,true,true,v10266,float3(v10291, v10292, v10293),
    float3(v10315, v10316, v10317),v10725,v10726,v10773,v10774,v10799,uv,float3(v10287, v10288, v10289));
}
qcm_Hair16cLocalLight qcm_hair16c_local_response(qcm_Hair16cLocalInputs p, qcm_Hair16cLocalGeometry g, qcm_Hair2e3cVec4Input t31, qcm_Hair2e3cQualification lut_source) {
if (g.issues!=0u || !g.computed) { return qcm_hair16c_local_failure(g.issues|qcm_hair_2e3c_issue_qualification); }
if (!g.enabled) { return qcm_Hair16cLocalLight_make(0u,true,((float3)(0.0)),((float3)(0.0)),g.lut_uv); }
float v274 = p.position.x;
if (!qcm_hair_2e3c_finite(v274)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
float v276 = p.position.y;
if (!qcm_hair_2e3c_finite(v276)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
float v278 = p.position.z;
if (!qcm_hair_2e3c_finite(v278)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
float v666 = p.away.x;
if (!qcm_hair_2e3c_finite(v666)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
float v668 = p.away.y;
if (!qcm_hair_2e3c_finite(v668)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
float v670 = p.away.z;
if (!qcm_hair_2e3c_finite(v670)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
float v667 = -0.0-p.away.x;
if (!qcm_hair_2e3c_finite(v667)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
float v669 = -0.0-p.away.y;
if (!qcm_hair_2e3c_finite(v669)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
float v671 = -0.0-p.away.z;
if (!qcm_hair_2e3c_finite(v671)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
float v5571 = p.normal.x;
if (!qcm_hair_2e3c_finite(v5571)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
float v5572 = p.normal.y;
if (!qcm_hair_2e3c_finite(v5572)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
float v5573 = p.normal.z;
if (!qcm_hair_2e3c_finite(v5573)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
float v5575 = p.occlusion;
if (!qcm_hair_2e3c_finite(v5575)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
float v5577 = p.coat_amount;
if (!qcm_hair_2e3c_finite(v5577)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
float v5578 = p.micro;
if (!qcm_hair_2e3c_finite(v5578)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
float v6308 = p.filtered_g;
if (!qcm_hair_2e3c_finite(v6308)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
float v5015 = p.local_g;
if (!qcm_hair_2e3c_finite(v5015)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
float v2516 = p.anisotropy;
if (!qcm_hair_2e3c_finite(v2516)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
float v2523 = p.coat_h;
if (!qcm_hair_2e3c_finite(v2523)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
float v3752 = p.axis_a.x;
if (!qcm_hair_2e3c_finite(v3752)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
float v3753 = p.axis_a.y;
if (!qcm_hair_2e3c_finite(v3753)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
float v3754 = p.axis_a.z;
if (!qcm_hair_2e3c_finite(v3754)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
float v3763 = p.axis_b.x;
if (!qcm_hair_2e3c_finite(v3763)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
float v3764 = p.axis_b.y;
if (!qcm_hair_2e3c_finite(v3764)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
float v3765 = p.axis_b.z;
if (!qcm_hair_2e3c_finite(v3765)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
float v6542 = p.nv_raw;
if (!qcm_hair_2e3c_finite(v6542)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
float v6543 = p.nv;
if (!qcm_hair_2e3c_finite(v6543)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
float v6549 = p.reflected.x;
if (!qcm_hair_2e3c_finite(v6549)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
float v6550 = p.reflected.y;
if (!qcm_hair_2e3c_finite(v6550)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
float v6551 = p.reflected.z;
if (!qcm_hair_2e3c_finite(v6551)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
float v5565 = p.f0.x;
if (!qcm_hair_2e3c_finite(v5565)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
float v5566 = p.f0.y;
if (!qcm_hair_2e3c_finite(v5566)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
float v6541 = p.f0.z;
if (!qcm_hair_2e3c_finite(v6541)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
float v5568 = p.cd.x;
if (!qcm_hair_2e3c_finite(v5568)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
float v5569 = p.cd.y;
if (!qcm_hair_2e3c_finite(v5569)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
float v5570 = p.cd.z;
if (!qcm_hair_2e3c_finite(v5570)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
float v2505 = p.coat_color.x;
if (!qcm_hair_2e3c_finite(v2505)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
float v2506 = p.coat_color.y;
if (!qcm_hair_2e3c_finite(v2506)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
float v2507 = p.coat_color.z;
if (!qcm_hair_2e3c_finite(v2507)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
float v9634 = p.compensation_phi;
if (!qcm_hair_2e3c_finite(v9634)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
float v3639 = p.coverage;
if (!qcm_hair_2e3c_finite(v3639)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
float v10229 = p.record_distance_add;
if (!qcm_hair_2e3c_finite(v10229)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
float v10231 = p.record_smoothness;
if (!qcm_hair_2e3c_finite(v10231)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
float v10235 = p.record_axis.x;
if (!qcm_hair_2e3c_finite(v10235)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
float v10236 = p.record_axis.y;
if (!qcm_hair_2e3c_finite(v10236)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
float v10237 = p.record_axis.z;
if (!qcm_hair_2e3c_finite(v10237)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
float v10239 = p.record_radius;
if (!qcm_hair_2e3c_finite(v10239)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
float v10241 = p.record_position.x;
if (!qcm_hair_2e3c_finite(v10241)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
float v10242 = p.record_position.y;
if (!qcm_hair_2e3c_finite(v10242)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
float v10243 = p.record_position.z;
if (!qcm_hair_2e3c_finite(v10243)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
float v10225 = p.record_rgb.x;
if (!qcm_hair_2e3c_finite(v10225)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
float v10226 = p.record_rgb.y;
if (!qcm_hair_2e3c_finite(v10226)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
float v10227 = p.record_rgb.z;
if (!qcm_hair_2e3c_finite(v10227)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
float v10286 = p.scene30_x;
if (!qcm_hair_2e3c_finite(v10286)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
float v10261 = p.record_rgb.z;
if (!qcm_hair_2e3c_finite(v10261)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
float v10263 = p.record_rgb.y;
if (!qcm_hair_2e3c_finite(v10263)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
float v10265 = p.record_rgb.x;
if (!qcm_hair_2e3c_finite(v10265)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
float v10722 = p.visibility.x;
if (!qcm_hair_2e3c_finite(v10722)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
float v10723 = p.visibility.y;
if (!qcm_hair_2e3c_finite(v10723)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
float v10724 = p.visibility.z;
if (!qcm_hair_2e3c_finite(v10724)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
precise float v10266 = g.axis_norm; precise float v10291 = g.center_direction.x; precise float v10292 = g.center_direction.y; precise float v10293 = g.center_direction.z;
precise float v10315 = g.position_delta.x; precise float v10316 = g.position_delta.y; precise float v10317 = g.position_delta.z;
precise float v10287 = g.radiance.x; precise float v10288 = g.radiance.y; precise float v10289 = g.radiance.z;
precise float v10312 = v10287; precise float v10313 = v10288; precise float v10314 = v10289;
precise float v10725 = g.gm; precise float v10726 = g.second_g; precise float v10773 = g.lh; precise float v10774 = g.nl; precise float v10799 = g.extent_response;
// F12472 / %10800
float v10800 = qcm_hair_2e3c_sat(v10774);
if (!qcm_hair_2e3c_finite(v10800)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12473 / %10801
float v10801 = 1.000000e+00 - v5575;
if (!qcm_hair_2e3c_finite(v10801)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12474 / %10802
int v10802 = asint(v10801);
// F12475 / %10803
if (v10802<-17624637) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_integer_domain); }
int v10803 = 2129859010 - v10802;
// F12476 / %10804
float v10804 = asfloat(v10803);
if (!qcm_hair_2e3c_finite(v10804)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12477 / %10805
float v10805 = v10800 * v10800;
if (!qcm_hair_2e3c_finite(v10805)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12478 / %10806
float v10806 = v10805 * v10804;
if (!qcm_hair_2e3c_finite(v10806)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12479 / %10807
float v10807 = qcm_hair_2e3c_sat(v10806);
if (!qcm_hair_2e3c_finite(v10807)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12480 / %10808
float v10808 = v10799 * v10807;
if (!qcm_hair_2e3c_finite(v10808)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12481 / %10809
float v10809 = abs(v6542);
if (!qcm_hair_2e3c_finite(v10809)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12482 / %10810
float v10810 = v10291 - v666;
if (!qcm_hair_2e3c_finite(v10810)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12483 / %10811
float v10811 = v10292 - v668;
if (!qcm_hair_2e3c_finite(v10811)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12484 / %10812
float v10812 = v10293 - v670;
if (!qcm_hair_2e3c_finite(v10812)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12485 / %10813
float v10813 = dot(float3(v10810, v10811, v10812),float3(v10810, v10811, v10812));
if (!qcm_hair_2e3c_finite(v10813)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12486 / %10814
if (v10813<=0.0) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_normalization); }
float v10814 = rsqrt(v10813);
if (!qcm_hair_2e3c_finite(v10814)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12487 / %10815
float v10815 = v10814 * v10810;
if (!qcm_hair_2e3c_finite(v10815)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12488 / %10816
float v10816 = v10814 * v10811;
if (!qcm_hair_2e3c_finite(v10816)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12489 / %10817
float v10817 = v10814 * v10812;
if (!qcm_hair_2e3c_finite(v10817)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12490 / %10818
float v10818 = dot(float3(v5571, v5572, v5573),float3(v10815, v10816, v10817));
if (!qcm_hair_2e3c_finite(v10818)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12491 / %10819
float v10819 = abs(v10818);
if (!qcm_hair_2e3c_finite(v10819)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12492 / %10820
float v10820 = 1.000000e+00 - v10725;
if (!qcm_hair_2e3c_finite(v10820)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12493 / %10821
float v10821 = v10820 * v10820;
if (!qcm_hair_2e3c_finite(v10821)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12494 / %10822
float v10822 = v10820 * asfloat(0x3fcccccdu);
if (!qcm_hair_2e3c_finite(v10822)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12495 / %10823
float v10823 = 1.250000e+00 - v10822;
if (!qcm_hair_2e3c_finite(v10823)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12496 / %10824
float v10824 = v10820 * asfloat(0x3e4ccccdu);
if (!qcm_hair_2e3c_finite(v10824)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12497 / %10825
float v10825 = asfloat(0x3f0ccccdu) - v10824;
if (!qcm_hair_2e3c_finite(v10825)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12498 / %10826
float v10826 = max(v10825,v10823);
if (!qcm_hair_2e3c_finite(v10826)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12499 / %10827
float v10827 = v10821 * 4.000000e+00;
if (!qcm_hair_2e3c_finite(v10827)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12500 / %10828
float v10828 = min(v10827,1.000000e+00);
if (!qcm_hair_2e3c_finite(v10828)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12501 / %10829
float v10829 = v10828 + v10819;
if (!qcm_hair_2e3c_finite(v10829)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12502 / %10830
float v10830 = v10829 * v10826;
if (!qcm_hair_2e3c_finite(v10830)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12503 / %10831
float v10831 = v10819 + asfloat(0x3ccccccdu);
if (!qcm_hair_2e3c_finite(v10831)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12504 / %10832
if (v10831==0.0) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_numeric_domain); }
float v10832 = v10830 / v10831;
if (!qcm_hair_2e3c_finite(v10832)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12505 / %10833
float v10833 = v10773 * v10773;
if (!qcm_hair_2e3c_finite(v10833)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12506 / %10834
float v10834 = v10833 * v10832;
if (!qcm_hair_2e3c_finite(v10834)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12507 / %10835
float v10835 = 1.000000e+00 - v10774;
if (!qcm_hair_2e3c_finite(v10835)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12508 / %10836
int v10836 = asint(v10835);
// F12509 / %10837
float v10837 = float(v10836);
if (!qcm_hair_2e3c_finite(v10837)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12510 / %10838
float v10838 = v10837 * 5.000000e+00;
if (!qcm_hair_2e3c_finite(v10838)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12511 / %10839
float v10839 = v10838 + asfloat(0xcf7dfc4au);
if (!qcm_hair_2e3c_finite(v10839)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12512 / %10840
if (v10839< -2147483648.0 || v10839>=2147483648.0) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_integer_domain); }
int v10840 = int(v10839);
// F12513 / %10841
float v10841 = asfloat(v10840);
if (!qcm_hair_2e3c_finite(v10841)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12514 / %10842
float v10842 = qcm_hair_2e3c_sat(v10841);
if (!qcm_hair_2e3c_finite(v10842)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12515 / %10843
float v10843 = 1.000000e+00 - v10842;
if (!qcm_hair_2e3c_finite(v10843)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12516 / %10844
float v10844 = v10843 * asfloat(0x3f866666u);
if (!qcm_hair_2e3c_finite(v10844)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12517 / %10845
float v10845 = asfloat(0x3f7fff58u) - v10809;
if (!qcm_hair_2e3c_finite(v10845)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12518 / %10846
int v10846 = asint(v10845);
// F12519 / %10847
float v10847 = float(v10846);
if (!qcm_hair_2e3c_finite(v10847)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12520 / %10848
float v10848 = v10847 * 5.000000e+00;
if (!qcm_hair_2e3c_finite(v10848)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12521 / %10849
float v10849 = v10848 + asfloat(0xcf7dfc4au);
if (!qcm_hair_2e3c_finite(v10849)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12522 / %10850
if (v10849< -2147483648.0 || v10849>=2147483648.0) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_integer_domain); }
int v10850 = int(v10849);
// F12523 / %10851
float v10851 = asfloat(v10850);
if (!qcm_hair_2e3c_finite(v10851)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12524 / %10852
float v10852 = qcm_hair_2e3c_sat(v10851);
if (!qcm_hair_2e3c_finite(v10852)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12525 / %10853
float v10853 = 1.000000e+00 - v10852;
if (!qcm_hair_2e3c_finite(v10853)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12526 / %10854
float v10854 = v10844 * v10853;
if (!qcm_hair_2e3c_finite(v10854)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12527 / %10855
float v10855 = v10834 - v10854;
if (!qcm_hair_2e3c_finite(v10855)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12528 / %10856
float v10856 = v10855 * v10820;
if (!qcm_hair_2e3c_finite(v10856)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12529 / %10857
float v10857 = v10821 * asfloat(0x3ec28f5cu);
if (!qcm_hair_2e3c_finite(v10857)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12530 / %10858
float v10858 = v10854 + v10857;
if (!qcm_hair_2e3c_finite(v10858)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12531 / %10859
float v10859 = v10858 + v10856;
if (!qcm_hair_2e3c_finite(v10859)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12532 / %10860
float v10860 = 1.000000e+00 - v10859;
if (!qcm_hair_2e3c_finite(v10860)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12533 / %10861
float v10861 = v10860 * v5578;
if (!qcm_hair_2e3c_finite(v10861)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12534 / %10862
float v10862 = v10861 + v10859;
if (!qcm_hair_2e3c_finite(v10862)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
precise float v10882 = v10862;
// F12559 / %10883
float v10883 = max(v10820,asfloat(0x3cf5c28fu));
if (!qcm_hair_2e3c_finite(v10883)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12560 / %10884
float v10884 = v10883 * v10883;
if (!qcm_hair_2e3c_finite(v10884)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12561 / %10885
float v10885 = dot(float3(v10235, v10236, v10237),float3(v6549, v6550, v6551));
if (!qcm_hair_2e3c_finite(v10885)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12562 / %10886
float v10886 = dot(float3(v10235, v10236, v10237),float3(v10315, v10316, v10317));
if (!qcm_hair_2e3c_finite(v10886)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12563 / %10887
float v10887 = dot(float3(v6549, v6550, v6551),float3(v10315, v10316, v10317));
if (!qcm_hair_2e3c_finite(v10887)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12564 / %10888
float v10888 = v10885 * v10885;
if (!qcm_hair_2e3c_finite(v10888)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12565 / %10889
float v10889 = v10266 - v10888;
if (!qcm_hair_2e3c_finite(v10889)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12566 / %10890
float v10890 = v10887 * v10885;
if (!qcm_hair_2e3c_finite(v10890)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12567 / %10891
float v10891 = v10890 - v10886;
if (!qcm_hair_2e3c_finite(v10891)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12568 / %10892
if (v10889==0.0) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_numeric_domain); }
float v10892 = v10891 / v10889;
if (!qcm_hair_2e3c_finite(v10892)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12569 / %10893
float v10893 = max(v10892,-1.500000e+00);
if (!qcm_hair_2e3c_finite(v10893)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12570 / %10894
float v10894 = min(v10893,1.500000e+00);
if (!qcm_hair_2e3c_finite(v10894)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12571 / %10895
float v10895 = v10894 * v10894;
if (!qcm_hair_2e3c_finite(v10895)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12572 / %10896
float v10896 = v10895 * asfloat(0x3e17b41cu);
if (!qcm_hair_2e3c_finite(v10896)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12573 / %10897
float v10897 = v10896 * v10894;
if (!qcm_hair_2e3c_finite(v10897)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12574 / %10898
float v10898 = v10894 - v10897;
if (!qcm_hair_2e3c_finite(v10898)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12575 / %10899
float v10899 = v10898 * v10235;
if (!qcm_hair_2e3c_finite(v10899)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12576 / %10900
float v10900 = v10898 * v10236;
if (!qcm_hair_2e3c_finite(v10900)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12577 / %10901
float v10901 = v10898 * v10237;
if (!qcm_hair_2e3c_finite(v10901)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12578 / %10902
float v10902 = v10241 - v274;
if (!qcm_hair_2e3c_finite(v10902)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12579 / %10903
float v10903 = v10902 + v10899;
if (!qcm_hair_2e3c_finite(v10903)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12580 / %10904
float v10904 = v10242 - v276;
if (!qcm_hair_2e3c_finite(v10904)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12581 / %10905
float v10905 = v10904 + v10900;
if (!qcm_hair_2e3c_finite(v10905)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12582 / %10906
float v10906 = v10243 - v278;
if (!qcm_hair_2e3c_finite(v10906)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12583 / %10907
float v10907 = v10906 + v10901;
if (!qcm_hair_2e3c_finite(v10907)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12584 / %10908
float v10908 = dot(float3(v10903, v10905, v10907),float3(v6549, v6550, v6551));
if (!qcm_hair_2e3c_finite(v10908)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12585 / %10909
float v10909 = v10908 * v6549;
if (!qcm_hair_2e3c_finite(v10909)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12586 / %10910
float v10910 = v10908 * v6550;
if (!qcm_hair_2e3c_finite(v10910)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12587 / %10911
float v10911 = v10908 * v6551;
if (!qcm_hair_2e3c_finite(v10911)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12588 / %10912
float v10912 = v10909 - v10903;
if (!qcm_hair_2e3c_finite(v10912)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12589 / %10913
float v10913 = v10910 - v10905;
if (!qcm_hair_2e3c_finite(v10913)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12590 / %10914
float v10914 = v10911 - v10907;
if (!qcm_hair_2e3c_finite(v10914)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12591 / %10915
float v10915 = dot(float3(v10912, v10913, v10914),float3(v10912, v10913, v10914));
if (!qcm_hair_2e3c_finite(v10915)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12592 / %10916
int v10916 = asint(v10915);
// F12593 / %10917
int v10917 = v10916 >> 1u;
// F12594 / %10918
if (v10917<-550020640) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_integer_domain); }
int v10918 = 1597463007 - v10917;
// F12595 / %10919
float v10919 = asfloat(v10918);
if (!qcm_hair_2e3c_finite(v10919)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12596 / %10920
float v10920 = v10919 * v10239;
if (!qcm_hair_2e3c_finite(v10920)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12597 / %10921
float v10921 = dot(float3(v10903, v10905, v10907),float3(v10903, v10905, v10907));
if (!qcm_hair_2e3c_finite(v10921)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12598 / %10922
int v10922 = asint(v10921);
// F12599 / %10923
int v10923 = v10922 >> 1u;
// F12600 / %10924
if (v10923<-550020640) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_integer_domain); }
int v10924 = 1597463007 - v10923;
// F12601 / %10925
float v10925 = asfloat(v10924);
if (!qcm_hair_2e3c_finite(v10925)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12602 / %10926
float v10926 = v10884 + asfloat(0xba6bedfau);
if (!qcm_hair_2e3c_finite(v10926)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12603 / %10927
float v10927 = v10926 * 5.000000e+01;
if (!qcm_hair_2e3c_finite(v10927)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12604 / %10928
float v10928 = qcm_hair_2e3c_sat(v10927);
if (!qcm_hair_2e3c_finite(v10928)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12605 / %10929
float v10929 = v10920 * v10920;
if (!qcm_hair_2e3c_finite(v10929)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12606 / %10930
float v10930 = v10929 + 1.250000e-01;
if (!qcm_hair_2e3c_finite(v10930)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12607 / %10931
if (v10930<=0.0) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_normalization); }
float v10931 = rsqrt(v10930);
if (!qcm_hair_2e3c_finite(v10931)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12608 / %10932
float v10932 = v10920 * v10931;
if (!qcm_hair_2e3c_finite(v10932)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12609 / %10933
float v10933 = min(v10920,1.000000e+00);
if (!qcm_hair_2e3c_finite(v10933)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12610 / %10934
float v10934 = v10932 - v10933;
if (!qcm_hair_2e3c_finite(v10934)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12611 / %10935
float v10935 = v10934 * v10928;
if (!qcm_hair_2e3c_finite(v10935)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12612 / %10936
float v10936 = v10935 + v10933;
if (!qcm_hair_2e3c_finite(v10936)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12613 / %10937
float v10937 = v10936 * v10912;
if (!qcm_hair_2e3c_finite(v10937)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12614 / %10938
float v10938 = v10936 * v10913;
if (!qcm_hair_2e3c_finite(v10938)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12615 / %10939
float v10939 = v10936 * v10914;
if (!qcm_hair_2e3c_finite(v10939)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12616 / %10940
float v10940 = v10937 + v10903;
if (!qcm_hair_2e3c_finite(v10940)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12617 / %10941
float v10941 = v10938 + v10905;
if (!qcm_hair_2e3c_finite(v10941)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12618 / %10942
float v10942 = v10939 + v10907;
if (!qcm_hair_2e3c_finite(v10942)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12619 / %10943
float v10943 = dot(float3(v10940, v10941, v10942),float3(v10940, v10941, v10942));
if (!qcm_hair_2e3c_finite(v10943)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12620 / %10944
if (v10943<=0.0) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_normalization); }
float v10944 = rsqrt(v10943);
if (!qcm_hair_2e3c_finite(v10944)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12621 / %10945
float v10945 = v10940 * v10944;
if (!qcm_hair_2e3c_finite(v10945)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12622 / %10946
float v10946 = v10941 * v10944;
if (!qcm_hair_2e3c_finite(v10946)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12623 / %10947
float v10947 = v10942 * v10944;
if (!qcm_hair_2e3c_finite(v10947)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12624 / %10948
float v10948 = v10945 - v666;
if (!qcm_hair_2e3c_finite(v10948)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12625 / %10949
float v10949 = v10946 - v668;
if (!qcm_hair_2e3c_finite(v10949)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12626 / %10950
float v10950 = v10947 - v670;
if (!qcm_hair_2e3c_finite(v10950)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12627 / %10951
float v10951 = dot(float3(v5571, v5572, v5573),float3(v5571, v5572, v5573));
if (!qcm_hair_2e3c_finite(v10951)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12628 / %10952
if (v10951<=0.0) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_normalization); }
float v10952 = rsqrt(v10951);
if (!qcm_hair_2e3c_finite(v10952)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12629 / %10953
float v10953 = v10952 * v5571;
if (!qcm_hair_2e3c_finite(v10953)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12630 / %10954
float v10954 = v10952 * v5572;
if (!qcm_hair_2e3c_finite(v10954)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12631 / %10955
float v10955 = v10952 * v5573;
if (!qcm_hair_2e3c_finite(v10955)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12632 / %10956
float v10956 = dot(float3(v10948, v10949, v10950),float3(v10948, v10949, v10950));
if (!qcm_hair_2e3c_finite(v10956)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12633 / %10957
if (v10956<=0.0) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_normalization); }
float v10957 = rsqrt(v10956);
if (!qcm_hair_2e3c_finite(v10957)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12634 / %10958
float v10958 = v10948 * v10957;
if (!qcm_hair_2e3c_finite(v10958)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12635 / %10959
float v10959 = v10949 * v10957;
if (!qcm_hair_2e3c_finite(v10959)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12636 / %10960
float v10960 = v10950 * v10957;
if (!qcm_hair_2e3c_finite(v10960)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12637 / %10961
float v10961 = dot(float3(v10953, v10954, v10955),float3(v10958, v10959, v10960));
if (!qcm_hair_2e3c_finite(v10961)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12638 / %10962
float v10962 = v10961 * v10961;
if (!qcm_hair_2e3c_finite(v10962)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12639 / %10963
float v10963 = abs(v10774);
if (!qcm_hair_2e3c_finite(v10963)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12640 / %10964
float v10964 = v10884 * v10884;
if (!qcm_hair_2e3c_finite(v10964)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12641 / %10965
float v10965 = dot(float3(v3752, v3753, v3754),float3(v10958, v10959, v10960));
if (!qcm_hair_2e3c_finite(v10965)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12642 / %10966
float v10966 = 1.000000e+00 - v2516;
if (!qcm_hair_2e3c_finite(v10966)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12643 / %10967
float v10967 = max(v10966,asfloat(0x3c23d70au));
if (!qcm_hair_2e3c_finite(v10967)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12644 / %10968
float v10968 = v10967 * v10967;
if (!qcm_hair_2e3c_finite(v10968)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12645 / %10969
float v10969 = v10968 * v10964;
if (!qcm_hair_2e3c_finite(v10969)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12646 / %10970
float v10970 = v10969 * v10964;
if (!qcm_hair_2e3c_finite(v10970)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12647 / %10971
float v10971 = v10965 * v10965;
if (!qcm_hair_2e3c_finite(v10971)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12648 / %10972
float v10972 = 1.000000e+00 - v10962;
if (!qcm_hair_2e3c_finite(v10972)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12649 / %10973
float v10973 = v10972 - v10971;
if (!qcm_hair_2e3c_finite(v10973)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12650 / %10974
float v10974 = v10971 * v10964;
if (!qcm_hair_2e3c_finite(v10974)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12651 / %10975
float v10975 = v10969 * v10973;
if (!qcm_hair_2e3c_finite(v10975)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12652 / %10976
float v10976 = v10975 + v10974;
if (!qcm_hair_2e3c_finite(v10976)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12653 / %10977
float v10977 = v10970 * v10962;
if (!qcm_hair_2e3c_finite(v10977)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12654 / %10978
float v10978 = v10976 + v10977;
if (!qcm_hair_2e3c_finite(v10978)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12655 / %10979
float v10979 = 1.000000e+00 - v10964;
if (!qcm_hair_2e3c_finite(v10979)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12656 / %10980
float v10980 = v6543 * v6543;
if (!qcm_hair_2e3c_finite(v10980)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12657 / %10981
float v10981 = v10979 * v10980;
if (!qcm_hair_2e3c_finite(v10981)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12658 / %10982
float v10982 = v10981 + v10964;
if (!qcm_hair_2e3c_finite(v10982)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12659 / %10983
int v10983 = asint(v10982);
// F12660 / %10984
int v10984 = v10983 >> 1u;
// F12661 / %10985
if (v10984>1614995978) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_integer_domain); }
int v10985 = v10984 + 532487669;
// F12662 / %10986
float v10986 = asfloat(v10985);
if (!qcm_hair_2e3c_finite(v10986)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12663 / %10987
float v10987 = v10963 * v10986;
if (!qcm_hair_2e3c_finite(v10987)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12664 / %10988
float v10988 = v10963 * v10963;
if (!qcm_hair_2e3c_finite(v10988)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12665 / %10989
float v10989 = v10988 * v10979;
if (!qcm_hair_2e3c_finite(v10989)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12666 / %10990
float v10990 = v10989 + v10964;
if (!qcm_hair_2e3c_finite(v10990)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12667 / %10991
int v10991 = asint(v10990);
// F12668 / %10992
int v10992 = v10991 >> 1u;
// F12669 / %10993
if (v10992>1614995978) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_integer_domain); }
int v10993 = v10992 + 532487669;
// F12670 / %10994
float v10994 = asfloat(v10993);
if (!qcm_hair_2e3c_finite(v10994)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12671 / %10995
float v10995 = v10994 * v6543;
if (!qcm_hair_2e3c_finite(v10995)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12672 / %10996
float v10996 = v10995 + v10987;
if (!qcm_hair_2e3c_finite(v10996)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12673 / %10997
float v10997 = v10978 * v10978;
if (!qcm_hair_2e3c_finite(v10997)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12674 / %10998
float v10998 = v10997 * 2.000000e+00;
if (!qcm_hair_2e3c_finite(v10998)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12675 / %10999
float v10999 = v10998 * v10996;
if (!qcm_hair_2e3c_finite(v10999)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12676 / %11000
float v11000 = max(v10999,asfloat(0x00800000u));
if (!qcm_hair_2e3c_finite(v11000)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12677 / %11001
if (v11000==0.0) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_numeric_domain); }
float v11001 = 1.000000e+00 / v11000;
if (!qcm_hair_2e3c_finite(v11001)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12678 / %11002
int v11002 = asint(v10964);
// F12679 / %11003
float v11003 = float(v11002);
if (!qcm_hair_2e3c_finite(v11003)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12680 / %11004
float v11004 = v11003 * asfloat(0x3f3fb98cu);
if (!qcm_hair_2e3c_finite(v11004)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12681 / %11005
float v11005 = v11004 + asfloat(0x4d7f13e2u);
if (!qcm_hair_2e3c_finite(v11005)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12682 / %11006
if (v11005< -2147483648.0 || v11005>=2147483648.0) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_integer_domain); }
int v11006 = int(v11005);
// F12683 / %11007
float v11007 = asfloat(v11006);
if (!qcm_hair_2e3c_finite(v11007)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12684 / %11008
float v11008 = v10239 * asfloat(0x3ec074ebu);
if (!qcm_hair_2e3c_finite(v11008)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12685 / %11009
float v11009 = v11008 * v10925;
if (!qcm_hair_2e3c_finite(v11009)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12686 / %11010
float v11010 = v11009 + v11007;
if (!qcm_hair_2e3c_finite(v11010)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12687 / %11011
int v11011 = asint(v11010);
// F12688 / %11012
if (v11011<-17624637) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_integer_domain); }
int v11012 = 2129859010 - v11011;
// F12689 / %11013
float v11013 = asfloat(v11012);
if (!qcm_hair_2e3c_finite(v11013)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12690 / %11014
float v11014 = v11007 * v10964;
if (!qcm_hair_2e3c_finite(v11014)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12691 / %11015
float v11015 = v11014 * v11013;
if (!qcm_hair_2e3c_finite(v11015)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12692 / %11016
float v11016 = v11015 * v10967;
if (!qcm_hair_2e3c_finite(v11016)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12693 / %11017
float v11017 = v11016 * v11001;
if (!qcm_hair_2e3c_finite(v11017)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12694 / %11018
float v11018 = v11017 * v10970;
if (!qcm_hair_2e3c_finite(v11018)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12695 / %11019
float v11019 = 1.000000e+00 - v10726;
if (!qcm_hair_2e3c_finite(v11019)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12696 / %11020
float v11020 = max(v11019,asfloat(0x3cf5c28fu));
if (!qcm_hair_2e3c_finite(v11020)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12697 / %11021
float v11021 = v11020 * v11020;
if (!qcm_hair_2e3c_finite(v11021)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12698 / %11022
float v11022 = v11021 * v11021;
if (!qcm_hair_2e3c_finite(v11022)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12699 / %11023
float v11023 = dot(float3(v3763, v3764, v3765),float3(v10958, v10959, v10960));
if (!qcm_hair_2e3c_finite(v11023)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12700 / %11024
float v11024 = v11022 * v10968;
if (!qcm_hair_2e3c_finite(v11024)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12701 / %11025
float v11025 = v11024 * v11022;
if (!qcm_hair_2e3c_finite(v11025)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12702 / %11026
float v11026 = v11023 * v11023;
if (!qcm_hair_2e3c_finite(v11026)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12703 / %11027
float v11027 = v10972 - v11026;
if (!qcm_hair_2e3c_finite(v11027)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12704 / %11028
float v11028 = v11022 * v11026;
if (!qcm_hair_2e3c_finite(v11028)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12705 / %11029
float v11029 = v11024 * v11027;
if (!qcm_hair_2e3c_finite(v11029)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12706 / %11030
float v11030 = v11029 + v11028;
if (!qcm_hair_2e3c_finite(v11030)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12707 / %11031
float v11031 = v11025 * v10962;
if (!qcm_hair_2e3c_finite(v11031)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12708 / %11032
float v11032 = v11030 + v11031;
if (!qcm_hair_2e3c_finite(v11032)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12709 / %11033
float v11033 = 1.000000e+00 - v11022;
if (!qcm_hair_2e3c_finite(v11033)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12710 / %11034
float v11034 = v11033 * v10980;
if (!qcm_hair_2e3c_finite(v11034)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12711 / %11035
float v11035 = v11034 + v11022;
if (!qcm_hair_2e3c_finite(v11035)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12712 / %11036
int v11036 = asint(v11035);
// F12713 / %11037
int v11037 = v11036 >> 1u;
// F12714 / %11038
if (v11037>1614995978) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_integer_domain); }
int v11038 = v11037 + 532487669;
// F12715 / %11039
float v11039 = asfloat(v11038);
if (!qcm_hair_2e3c_finite(v11039)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12716 / %11040
float v11040 = v11039 * v10963;
if (!qcm_hair_2e3c_finite(v11040)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12717 / %11041
float v11041 = v11033 * v10988;
if (!qcm_hair_2e3c_finite(v11041)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12718 / %11042
float v11042 = v11041 + v11022;
if (!qcm_hair_2e3c_finite(v11042)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12719 / %11043
int v11043 = asint(v11042);
// F12720 / %11044
int v11044 = v11043 >> 1u;
// F12721 / %11045
if (v11044>1614995978) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_integer_domain); }
int v11045 = v11044 + 532487669;
// F12722 / %11046
float v11046 = asfloat(v11045);
if (!qcm_hair_2e3c_finite(v11046)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12723 / %11047
float v11047 = v11046 * v6543;
if (!qcm_hair_2e3c_finite(v11047)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12724 / %11048
float v11048 = v11040 + v11047;
if (!qcm_hair_2e3c_finite(v11048)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12725 / %11049
float v11049 = v11032 * v11032;
if (!qcm_hair_2e3c_finite(v11049)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12726 / %11050
float v11050 = v11049 * 2.000000e+00;
if (!qcm_hair_2e3c_finite(v11050)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12727 / %11051
float v11051 = v11050 * v11048;
if (!qcm_hair_2e3c_finite(v11051)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12728 / %11052
float v11052 = max(v11051,asfloat(0x00800000u));
if (!qcm_hair_2e3c_finite(v11052)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12729 / %11053
if (v11052==0.0) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_numeric_domain); }
float v11053 = 1.000000e+00 / v11052;
if (!qcm_hair_2e3c_finite(v11053)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12730 / %11054
int v11054 = asint(v11022);
// F12731 / %11055
float v11055 = float(v11054);
if (!qcm_hair_2e3c_finite(v11055)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12732 / %11056
float v11056 = v11055 * asfloat(0x3f3fb98cu);
if (!qcm_hair_2e3c_finite(v11056)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12733 / %11057
float v11057 = v11056 + asfloat(0x4d7f13e2u);
if (!qcm_hair_2e3c_finite(v11057)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12734 / %11058
if (v11057< -2147483648.0 || v11057>=2147483648.0) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_integer_domain); }
int v11058 = int(v11057);
// F12735 / %11059
float v11059 = asfloat(v11058);
if (!qcm_hair_2e3c_finite(v11059)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12736 / %11060
float v11060 = v11059 + v11009;
if (!qcm_hair_2e3c_finite(v11060)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12737 / %11061
int v11061 = asint(v11060);
// F12738 / %11062
if (v11061<-17624637) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_integer_domain); }
int v11062 = 2129859010 - v11061;
// F12739 / %11063
float v11063 = asfloat(v11062);
if (!qcm_hair_2e3c_finite(v11063)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12740 / %11064
float v11064 = v11022 * v10967;
if (!qcm_hair_2e3c_finite(v11064)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12741 / %11065
float v11065 = v11064 * v11053;
if (!qcm_hair_2e3c_finite(v11065)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12742 / %11066
float v11066 = v11065 * v11025;
if (!qcm_hair_2e3c_finite(v11066)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12743 / %11067
float v11067 = v11066 * v11059;
if (!qcm_hair_2e3c_finite(v11067)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12744 / %11068
float v11068 = v11067 * v11063;
if (!qcm_hair_2e3c_finite(v11068)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
precise float v11072 = p.prefix_scale; precise float v11079 = p.prefix_s.x; precise float v11080 = p.prefix_s.y; precise float v11081 = p.prefix_s.z;
// F12749 / %11073
float v11073 = v11072 * v5568;
if (!qcm_hair_2e3c_finite(v11073)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12750 / %11074
float v11074 = v11072 * v5569;
if (!qcm_hair_2e3c_finite(v11074)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12751 / %11075
float v11075 = v11072 * v5570;
if (!qcm_hair_2e3c_finite(v11075)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12758 / %11082
float v11082 = v11073 + v11079;
if (!qcm_hair_2e3c_finite(v11082)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12759 / %11083
float v11083 = v11074 + v11080;
if (!qcm_hair_2e3c_finite(v11083)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12760 / %11084
float v11084 = v11075 + v11081;
if (!qcm_hair_2e3c_finite(v11084)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12761 / %11085
float v11085 = v11082 * v11018;
if (!qcm_hair_2e3c_finite(v11085)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12762 / %11086
float v11086 = v11083 * v11018;
if (!qcm_hair_2e3c_finite(v11086)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12763 / %11087
float v11087 = v11084 * v11018;
if (!qcm_hair_2e3c_finite(v11087)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12764 / %11088
float v11088 = v11068 + v11085;
if (!qcm_hair_2e3c_finite(v11088)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12765 / %11089
float v11089 = v11068 + v11086;
if (!qcm_hair_2e3c_finite(v11089)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12766 / %11090
float v11090 = v11068 + v11087;
if (!qcm_hair_2e3c_finite(v11090)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12767 / %11091
float v11091 = abs(v10773);
if (!qcm_hair_2e3c_finite(v11091)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12768 / %11092
float v11092 = 1.000000e+00 - v11091;
if (!qcm_hair_2e3c_finite(v11092)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12769 / %11093
int v11093 = asint(v11092);
// F12770 / %11094
float v11094 = float(v11093);
if (!qcm_hair_2e3c_finite(v11094)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12771 / %11095
float v11095 = v11094 * 5.000000e+00;
if (!qcm_hair_2e3c_finite(v11095)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12772 / %11096
float v11096 = v11095 + asfloat(0xcf7dfc4au);
if (!qcm_hair_2e3c_finite(v11096)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12773 / %11097
if (v11096< -2147483648.0 || v11096>=2147483648.0) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_integer_domain); }
int v11097 = int(v11096);
// F12774 / %11098
float v11098 = asfloat(v11097);
if (!qcm_hair_2e3c_finite(v11098)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12775 / %11099
float v11099 = qcm_hair_2e3c_sat(v11098);
if (!qcm_hair_2e3c_finite(v11099)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12776 / %11100
float v11100 = 1.000000e+00 - v5565;
if (!qcm_hair_2e3c_finite(v11100)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12777 / %11101
float v11101 = 1.000000e+00 - v5566;
if (!qcm_hair_2e3c_finite(v11101)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12778 / %11102
float v11102 = 1.000000e+00 - v6541;
if (!qcm_hair_2e3c_finite(v11102)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12779 / %11103
float v11103 = v11099 * v11100;
if (!qcm_hair_2e3c_finite(v11103)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12780 / %11104
float v11104 = v11099 * v11101;
if (!qcm_hair_2e3c_finite(v11104)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12781 / %11105
float v11105 = v11099 * v11102;
if (!qcm_hair_2e3c_finite(v11105)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12782 / %11106
float v11106 = v11103 + v5565;
if (!qcm_hair_2e3c_finite(v11106)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12783 / %11107
float v11107 = v11104 + v5566;
if (!qcm_hair_2e3c_finite(v11107)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12784 / %11108
float v11108 = v11105 + v6541;
if (!qcm_hair_2e3c_finite(v11108)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
precise float v11134 = v11106; precise float v11135 = v11107; precise float v11136 = v11108;
// F12817 / %11137
float v11137 = v10774 * 9.843750e-01;
if (!qcm_hair_2e3c_finite(v11137)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12818 / %11138
float v11138 = v10725 * 9.843750e-01;
if (!qcm_hair_2e3c_finite(v11138)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12819 / %11139
float v11139 = v11137 + 7.812500e-03;
if (!qcm_hair_2e3c_finite(v11139)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12820 / %11140
float v11140 = v11138 + 7.812500e-03;
if (!qcm_hair_2e3c_finite(v11140)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
precise float2 uv = float2(v11139, v11140);
if (any(asuint(uv)!=asuint(g.lut_uv))) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_profile); }
uint li = qcm_hair_2e3c_vec4_issues(t31)|qcm_hair_2e3c_qualification_issues(lut_source);
if (li!=0u) { return qcm_hair16c_local_failure(li); }
precise float v11142 = t31.value.z; precise float v11143 = t31.value.w;
// F12824 / %11144
float v11144 = v11142 * v5565;
if (!qcm_hair_2e3c_finite(v11144)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12825 / %11145
float v11145 = v11142 * v5566;
if (!qcm_hair_2e3c_finite(v11145)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12826 / %11146
float v11146 = v11142 * v6541;
if (!qcm_hair_2e3c_finite(v11146)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12827 / %11147
float v11147 = v11144 + v11143;
if (!qcm_hair_2e3c_finite(v11147)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12828 / %11148
float v11148 = v11145 + v11143;
if (!qcm_hair_2e3c_finite(v11148)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12829 / %11149
float v11149 = v11146 + v11143;
if (!qcm_hair_2e3c_finite(v11149)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
precise float v11174 = v11147; precise float v11175 = v11148; precise float v11176 = v11149;
// F12861 / %11177
float v11177 = max(v11175,v11176);
if (!qcm_hair_2e3c_finite(v11177)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12862 / %11178
float v11178 = max(v11174,v11177);
if (!qcm_hair_2e3c_finite(v11178)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12863 / %11179
float v11179 = 1.000000e+00 - v11178;
if (!qcm_hair_2e3c_finite(v11179)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12864 / %11180
float v11180 = v2523 * 4.000000e+00;
if (!qcm_hair_2e3c_finite(v11180)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12865 / %11181
float v11181 = 5.000000e+00 - v11180;
if (!qcm_hair_2e3c_finite(v11181)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12866 / %11182
float v11182 = 1.000000e+00 - v10773;
if (!qcm_hair_2e3c_finite(v11182)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12867 / %11183
float v11183 = v2523 * asfloat(0x4f7dfc4au);
if (!qcm_hair_2e3c_finite(v11183)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12868 / %11184
float v11184 = v11183 + asfloat(0xcf7dfc4au);
if (!qcm_hair_2e3c_finite(v11184)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12869 / %11185
int v11185 = asint(v11182);
// F12870 / %11186
float v11186 = float(v11185);
if (!qcm_hair_2e3c_finite(v11186)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12871 / %11187
float v11187 = v11186 * v11181;
if (!qcm_hair_2e3c_finite(v11187)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12872 / %11188
float v11188 = v11184 + v11187;
if (!qcm_hair_2e3c_finite(v11188)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12873 / %11189
if (v11188< -2147483648.0 || v11188>=2147483648.0) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_integer_domain); }
int v11189 = int(v11188);
// F12874 / %11190
float v11190 = asfloat(v11189);
if (!qcm_hair_2e3c_finite(v11190)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12875 / %11191
float v11191 = qcm_hair_2e3c_sat(v11190);
if (!qcm_hair_2e3c_finite(v11191)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12876 / %11192
float v11192 = v11191 * v5577;
if (!qcm_hair_2e3c_finite(v11192)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12877 / %11193
float v11193 = v11192 * v2505;
if (!qcm_hair_2e3c_finite(v11193)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12878 / %11194
float v11194 = v11192 * v2506;
if (!qcm_hair_2e3c_finite(v11194)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12879 / %11195
float v11195 = v11192 * v2507;
if (!qcm_hair_2e3c_finite(v11195)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12880 / %11196
float v11196 = 1.000000e+00 - v11192;
if (!qcm_hair_2e3c_finite(v11196)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12881 / %11197
float v11197 = v11196 * v11134;
if (!qcm_hair_2e3c_finite(v11197)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12882 / %11198
float v11198 = v11196 * v11135;
if (!qcm_hair_2e3c_finite(v11198)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12883 / %11199
float v11199 = v11196 * v11136;
if (!qcm_hair_2e3c_finite(v11199)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12884 / %11200
float v11200 = v11179 * v10808;
if (!qcm_hair_2e3c_finite(v11200)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12885 / %11201
float v11201 = v11200 * v11196;
if (!qcm_hair_2e3c_finite(v11201)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12886 / %11202
float v11202 = v11201 * v10882;
if (!qcm_hair_2e3c_finite(v11202)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12887 / %11203
float v11203 = v11201 * v10882;
if (!qcm_hair_2e3c_finite(v11203)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12888 / %11204
float v11204 = v11201 * v10882;
if (!qcm_hair_2e3c_finite(v11204)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12889 / %11205
float v11205 = v11197 * v11088;
if (!qcm_hair_2e3c_finite(v11205)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12890 / %11206
float v11206 = v11198 * v11089;
if (!qcm_hair_2e3c_finite(v11206)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12891 / %11207
float v11207 = v11199 * v11090;
if (!qcm_hair_2e3c_finite(v11207)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12892 / %11208
float v11208 = v9634 * v5565;
if (!qcm_hair_2e3c_finite(v11208)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12893 / %11209
float v11209 = v11208 * v11205;
if (!qcm_hair_2e3c_finite(v11209)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12894 / %11210
float v11210 = v9634 * v5566;
if (!qcm_hair_2e3c_finite(v11210)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12895 / %11211
float v11211 = v11210 * v11206;
if (!qcm_hair_2e3c_finite(v11211)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12896 / %11212
float v11212 = v9634 * v6541;
if (!qcm_hair_2e3c_finite(v11212)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12897 / %11213
float v11213 = v11212 * v11207;
if (!qcm_hair_2e3c_finite(v11213)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12898 / %11214
float v11214 = v11205 + v11193;
if (!qcm_hair_2e3c_finite(v11214)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12899 / %11215
float v11215 = v11214 + v11209;
if (!qcm_hair_2e3c_finite(v11215)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12900 / %11216
float v11216 = v11206 + v11194;
if (!qcm_hair_2e3c_finite(v11216)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12901 / %11217
float v11217 = v11216 + v11211;
if (!qcm_hair_2e3c_finite(v11217)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12902 / %11218
float v11218 = v11207 + v11195;
if (!qcm_hair_2e3c_finite(v11218)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12903 / %11219
float v11219 = v11218 + v11213;
if (!qcm_hair_2e3c_finite(v11219)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12904 / %11220
float v11220 = v11215 * v10808;
if (!qcm_hair_2e3c_finite(v11220)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12905 / %11221
float v11221 = v11217 * v10808;
if (!qcm_hair_2e3c_finite(v11221)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12906 / %11222
float v11222 = v11219 * v10808;
if (!qcm_hair_2e3c_finite(v11222)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12907 / %11223
if (v10266<0.0) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_normalization); }
float v11223 = sqrt(v10266);
if (!qcm_hair_2e3c_finite(v11223)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12908 / %11224
float v11224 = v11223 + v10239;
if (!qcm_hair_2e3c_finite(v11224)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12909 / %11225
if (v11224==0.0) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_numeric_domain); }
float v11225 = v10239 / v11224;
if (!qcm_hair_2e3c_finite(v11225)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12910 / %11226
float v11226 = min(v11202,v11225);
if (!qcm_hair_2e3c_finite(v11226)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12911 / %11227
float v11227 = min(v11203,v11225);
if (!qcm_hair_2e3c_finite(v11227)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12912 / %11228
float v11228 = min(v11204,v11225);
if (!qcm_hair_2e3c_finite(v11228)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12913 / %11229
float v11229 = v11197 + v11193;
if (!qcm_hair_2e3c_finite(v11229)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12914 / %11230
float v11230 = v11198 + v11194;
if (!qcm_hair_2e3c_finite(v11230)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12915 / %11231
float v11231 = v11199 + v11195;
if (!qcm_hair_2e3c_finite(v11231)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12916 / %11232
float v11232 = qcm_hair_2e3c_sat(v11229);
if (!qcm_hair_2e3c_finite(v11232)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12917 / %11233
float v11233 = qcm_hair_2e3c_sat(v11230);
if (!qcm_hair_2e3c_finite(v11233)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12918 / %11234
float v11234 = qcm_hair_2e3c_sat(v11231);
if (!qcm_hair_2e3c_finite(v11234)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12919 / %11235
float v11235 = v11232 * v11225;
if (!qcm_hair_2e3c_finite(v11235)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12920 / %11236
float v11236 = v11233 * v11225;
if (!qcm_hair_2e3c_finite(v11236)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12921 / %11237
float v11237 = v11234 * v11225;
if (!qcm_hair_2e3c_finite(v11237)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12922 / %11238
float v11238 = min(v11220,v11235);
if (!qcm_hair_2e3c_finite(v11238)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12923 / %11239
float v11239 = min(v11221,v11236);
if (!qcm_hair_2e3c_finite(v11239)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12924 / %11240
float v11240 = min(v11222,v11237);
if (!qcm_hair_2e3c_finite(v11240)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12925 / %11241
float v11241 = min(0.000000e+00,v11225);
if (!qcm_hair_2e3c_finite(v11241)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12926 / %11242
float v11242 = v11241 + v11238;
if (!qcm_hair_2e3c_finite(v11242)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12927 / %11243
float v11243 = v11241 + v11239;
if (!qcm_hair_2e3c_finite(v11243)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12928 / %11244
float v11244 = v11241 + v11240;
if (!qcm_hair_2e3c_finite(v11244)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12929 / %11245
float v11245 = v10722 * v10312;
if (!qcm_hair_2e3c_finite(v11245)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12930 / %11246
float v11246 = v10723 * v10313;
if (!qcm_hair_2e3c_finite(v11246)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12931 / %11247
float v11247 = v10724 * v10314;
if (!qcm_hair_2e3c_finite(v11247)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12932 / %11248
float v11248 = v11226 * v11245;
if (!qcm_hair_2e3c_finite(v11248)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12933 / %11249
float v11249 = v11227 * v11246;
if (!qcm_hair_2e3c_finite(v11249)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12934 / %11250
float v11250 = v11228 * v11247;
if (!qcm_hair_2e3c_finite(v11250)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12935 / %11251
float v11251 = min(v11248,3.225500e+04);
if (!qcm_hair_2e3c_finite(v11251)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12936 / %11252
float v11252 = min(v11249,3.225500e+04);
if (!qcm_hair_2e3c_finite(v11252)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12937 / %11253
float v11253 = min(v11250,3.225500e+04);
if (!qcm_hair_2e3c_finite(v11253)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12938 / %11254
float v11254 = v11242 * v11245;
if (!qcm_hair_2e3c_finite(v11254)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12939 / %11255
float v11255 = v11243 * v11246;
if (!qcm_hair_2e3c_finite(v11255)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12940 / %11256
float v11256 = v11244 * v11247;
if (!qcm_hair_2e3c_finite(v11256)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12941 / %11257
float v11257 = min(v11254,3.225500e+04);
if (!qcm_hair_2e3c_finite(v11257)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12942 / %11258
float v11258 = min(v11255,3.225500e+04);
if (!qcm_hair_2e3c_finite(v11258)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12943 / %11259
float v11259 = min(v11256,3.225500e+04);
if (!qcm_hair_2e3c_finite(v11259)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12944 / %11260
float v11260 = v11251 * v3639;
if (!qcm_hair_2e3c_finite(v11260)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12945 / %11261
float v11261 = v11252 * v3639;
if (!qcm_hair_2e3c_finite(v11261)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12946 / %11262
float v11262 = v11253 * v3639;
if (!qcm_hair_2e3c_finite(v11262)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12950 / %11266
float v11266 = v11257 * v3639;
if (!qcm_hair_2e3c_finite(v11266)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12951 / %11267
float v11267 = v11258 * v3639;
if (!qcm_hair_2e3c_finite(v11267)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
// F12952 / %11268
float v11268 = v11259 * v3639;
if (!qcm_hair_2e3c_finite(v11268)) { return qcm_hair16c_local_failure(qcm_hair_2e3c_issue_nonfinite); }
return qcm_Hair16cLocalLight_make(0u,true,float3(v11266, v11267, v11268),float3(v11260, v11261, v11262),uv);
}