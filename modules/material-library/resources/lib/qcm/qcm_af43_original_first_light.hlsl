// requires: qcm_af43_side_material, qcm_af43_uv
// Complete value records and forward-used function declarations.
struct qcm_af43_SpectralResult { float3 rgb; float energy_gain; uint computed; uint issues; };
struct qcm_af43_FirstLightResult { float3 diffuse_delta; float3 specular_delta; uint computed; uint issues; };
struct qcm_af43_ViewFrame {
    float3 positive_view; float ndv; float ndv_sat;
    float3 reflection; uint computed; uint issues;
};
struct qcm_af43_LightGeometry {
    float ndl; float ndl_sat; float ndv; float ndv_sat;
    float half_view; float normal_half_abs;
    float projected; float3 reflection; uint computed; uint issues;
};
struct qcm_af43_DirectSpectral {
    float3 half_fresnel; float3 ndl_fresnel; uint computed; uint issues;
};
struct qcm_af43_ShadowResult { float3 rgb; uint computed; uint issues; };
struct qcm_af43_ProcessedMaterial {
    float3 normal5417; float3 f0_6391; float scalar5421;
    float thin5422; float rho5423; float extra5424; float coat4849;
    float coefficient2429; float3 relative2421; float coverage3545;
    float lobe6111; uint class_word3649; qcm_af43_WordScalar aa6153;
    uint computed; uint issues;
};
struct qcm_af43_FirstLightFields {
    float3 direction82; float radius82_w; float3 radiance83;
    float2 alternate84_xy; float scalar84_z; float cone84_w;
    uint mode85_x; float modifier85_z; float gain30_x; uint scene724_x;
};
struct qcm_af43_ShadowFields {
    uint2 screen_xy; uint sample_index107; float mode122_x;
    float downsample2_9_y; uint tile_word9502; uint3 tile_tags; uint3 texture_tags;
};
struct qcm_af43_MediumPayload {
    float3 scatter6353; float3 payload6371;
    float4 u7_payload; float4 u6_payload;
    uint derived128; uint writes_u6; uint computed; uint issues;
};
struct qcm_af43_CachePair { float2 value; uint computed; uint issues; };
struct qcm_af43_FirstStep {
    qcm_af43_FirstLightResult light; uint accumulation_path; float shadow_min9880;
};
struct qcm_af43_OriginalAccumulator {
    float3 specular; float3 diffuse; uint computed; uint issues;
};
struct qcm_af43_FirstAccumulated {
    float3 specular9881; float3 diffuse9884; float shadow_min9880;
    uint computed; uint issues;
};
struct qcm_af43_AfterLocalLights {
    float3 specular10959; float3 diffuse10962; uint computed; uint issues;
};
struct qcm_af43_OriginalDualOutput {
    float4 target0; float4 target1; uint computed; uint issues;
};
qcm_af43_SpectralResult qcm_af43_SpectralResult_make(float3 rgb, float energy_gain, uint computed, uint issues);
qcm_af43_FirstLightResult qcm_af43_FirstLightResult_make(float3 diffuse_delta, float3 specular_delta, uint computed, uint issues);
qcm_af43_ViewFrame qcm_af43_ViewFrame_make(float3 positive_view, float ndv, float ndv_sat, float3 reflection, uint computed, uint issues);
qcm_af43_LightGeometry qcm_af43_LightGeometry_make(float ndl, float ndl_sat, float ndv, float ndv_sat, float half_view, float normal_half_abs, float projected, float3 reflection, uint computed, uint issues);
qcm_af43_DirectSpectral qcm_af43_DirectSpectral_make(float3 half_fresnel, float3 ndl_fresnel, uint computed, uint issues);
qcm_af43_ShadowResult qcm_af43_ShadowResult_make(float3 rgb, uint computed, uint issues);
qcm_af43_ProcessedMaterial qcm_af43_ProcessedMaterial_make(float3 normal5417, float3 f0_6391, float scalar5421, float thin5422, float rho5423, float extra5424, float coat4849, float coefficient2429, float3 relative2421, float coverage3545, float lobe6111, uint class_word3649, qcm_af43_WordScalar aa6153, uint computed, uint issues);
qcm_af43_FirstLightFields qcm_af43_FirstLightFields_make(float3 direction82, float radius82_w, float3 radiance83, float2 alternate84_xy, float scalar84_z, float cone84_w, uint mode85_x, float modifier85_z, float gain30_x, uint scene724_x);
qcm_af43_MediumPayload qcm_af43_MediumPayload_make(float3 scatter6353, float3 payload6371, float4 u7_payload, float4 u6_payload, uint derived128, uint writes_u6, uint computed, uint issues);
qcm_af43_WordScalar qcm_af43_side_word_weight(float coefficient2429, float angle9534, float rho5423);
qcm_af43_SpectralResult qcm_af43_side_energy(float3 f0, float2 brdf_ba, float thin5422, float3 film_rgb);
qcm_af43_FirstLightResult qcm_af43_side_first_response(float coefficient2429, float3 relative2421, float rho5423, float angle9534, float body9859, float3 fresnel9717, float3 f0, float light_energy9445, float diffuse9610, float projected9544, float3 radiance9471, float3 shadow9518, float3 fresnel9757, float coverage3545);
qcm_af43_ViewFrame qcm_af43_view_frame(float3 n, float3 negative_view);
qcm_af43_LightGeometry qcm_af43_first_geometry(qcm_af43_ViewFrame vf, float3 n, float3 negative_view, float3 light_direction, float scalar5421);
qcm_af43_WordScalar qcm_af43_first_corrected(qcm_af43_LightGeometry g, float3 n, float3 negative_view, float3 light_direction, float light_radius, float cone_cosine);
qcm_af43_WordScalar qcm_af43_first_body(qcm_af43_LightGeometry g, qcm_af43_WordScalar corrected9662, float modified_smoothness9525, float scene84_z9474, float lobe6111, uint scene724_x9668);
qcm_af43_WordScalar qcm_af43_word_fifth_carrier(float carrier);
qcm_af43_WordScalar qcm_af43_first_diffuse(qcm_af43_LightGeometry g, float3 n, float3 light_direction, float modified_smoothness9525, float extra5424, float coat4849);
qcm_af43_DirectSpectral qcm_af43_first_spectral(qcm_af43_LightGeometry g, float3 f0, float thin5422, float modified_smoothness9525, Texture2D<float4> brdf, Texture2D<float4> film, SamplerState lut_sampler, uint3 asset_tags, uint3 sampler_tags);
qcm_af43_SpectralResult qcm_af43_prior_lut_energy(uint r8_z_reload, qcm_af43_ViewFrame vf, float3 f0, qcm_af43_WordScalar aa6153, float thin5422, Texture2D<float4> brdf, Texture2D<float4> film, SamplerState lut_sampler, uint3 asset_tags, uint3 sampler_tags);
qcm_af43_ShadowResult qcm_af43_first_shadow(float light_w82, uint2 screen_xy, uint sample_index107, float shadow_mode122_x, float downsample2_9_y, uint tile_word9502, uint3 tile_tags, Texture2DArray<float4> shadow_map, uint3 shadow_tags);
qcm_af43_MediumPayload qcm_af43_medium_payload(float3 medium4840, float coverage3545, float sv_position_w106, float scale2_8_z6326, float scene133_z6328, float2 scene273_xy6347, float scalar2436, float3 diffuse5414, uint3 material_tags, uint3 scene_tags);
qcm_af43_CachePair qcm_af43_CachePair_make(float2 value, uint computed, uint issues);
qcm_af43_CachePair qcm_af43_cache_pair_zero();
qcm_af43_CachePair qcm_af43_cache_pair_accepted(qcm_af43_CachePair current, bool first_layer712, uint flags2093, float weight1519);
qcm_af43_WordScalar qcm_af43_exec_flag_local(uint exec_reload2088);
qcm_af43_WordScalar qcm_af43_exec_flag_accepted(qcm_af43_WordScalar current, qcm_af43_WordScalar local, bool first_layer712, uint flags2093, float weight1519);
qcm_af43_WordScalar qcm_af43_lobe_no_material_environment(qcm_af43_CachePair cache2434, uint instance166, float3 world_delta275, float2 scene726_xy, uint scene724_x, uint3 scope_tags);
qcm_af43_FirstLightFields qcm_af43_first_scene_fields(float4 scene82, float4 scene83, float4 scene84, uint scene85_x, float scene85_z, float scene30_x, uint scene724_x);
qcm_af43_ProcessedMaterial qcm_af43_pack_first_processed(float3 normal5417, qcm_af43_SurfaceSplit surface, qcm_af43_SideResult side, float scalar5421, float coverage3545, qcm_af43_WordScalar exec_flag2431, qcm_af43_WordScalar lobe6111, uint class3649, qcm_af43_WordScalar aa6153, uint3 scope_tags);
qcm_af43_FirstStep qcm_af43_FirstStep_make(qcm_af43_FirstLightResult light, uint accumulation_path, float shadow_min9880);
qcm_af43_OriginalAccumulator qcm_af43_OriginalAccumulator_make(float3 specular, float3 diffuse, uint computed, uint issues);
qcm_af43_FirstAccumulated qcm_af43_FirstAccumulated_make(float3 specular9881, float3 diffuse9884, float shadow_min9880, uint computed, uint issues);
qcm_af43_FirstAccumulated qcm_af43_first_accumulate(qcm_af43_OriginalAccumulator seed9439, qcm_af43_ProcessedMaterial m, qcm_af43_ViewFrame vf, float3 negative_view, qcm_af43_FirstLightFields light, uint r8_y_reload, qcm_af43_SpectralResult prior9445, qcm_af43_ShadowFields shadow_fields, Texture2DArray<float4> shadow_map, Texture2D<float4> brdf, Texture2D<float4> film, SamplerState lut_sampler, uint3 asset_tags, uint3 sampler_tags, uint3 material_tags, uint3 scene_tags);
qcm_af43_FirstStep qcm_af43_first_light_step(qcm_af43_ProcessedMaterial m, qcm_af43_ViewFrame vf, float3 negative_view, qcm_af43_FirstLightFields light, uint r8_y_reload, qcm_af43_SpectralResult prior9445, qcm_af43_ShadowFields shadow_fields, Texture2DArray<float4> shadow_map, Texture2D<float4> brdf, Texture2D<float4> film, SamplerState lut_sampler, uint3 asset_tags, uint3 sampler_tags, uint3 material_tags, uint3 scene_tags);
qcm_af43_AfterLocalLights qcm_af43_AfterLocalLights_make(float3 specular10959, float3 diffuse10962, uint computed, uint issues);
qcm_af43_OriginalDualOutput qcm_af43_OriginalDualOutput_make(float4 target0, float4 target1, uint computed, uint issues);
qcm_af43_OriginalDualOutput qcm_af43_output_nonmono(qcm_af43_AfterLocalLights after_local, float3 diffuse5414, float instance4_gain10966, uint class3649, float scalar2436, qcm_af43_MediumPayload medium, uint r8_z_reload11060, uint3 material_tags, uint3 scene_tags);
uint4 qcm_af43_first_image_info(Texture2DArray<float4> image,uint mip) { uint w,h,layers,levels; image.GetDimensions(mip,w,h,layers,levels); return uint4(w,h,layers,levels); }
// UNREGISTERED own af43 original first-light continuation.
// Source-only; no terminal RGB/UI seed, no production registration.
// Depends on qcm_af43_uv and the exact Side material library.

qcm_af43_SpectralResult qcm_af43_SpectralResult_make(float3 rgb, float energy_gain, uint computed, uint issues) { qcm_af43_SpectralResult result_struct = {rgb, energy_gain, computed, issues}; return result_struct; }


qcm_af43_FirstLightResult qcm_af43_FirstLightResult_make(float3 diffuse_delta, float3 specular_delta, uint computed, uint issues) { qcm_af43_FirstLightResult result_struct = {diffuse_delta, specular_delta, computed, issues}; return result_struct; }


qcm_af43_ViewFrame qcm_af43_ViewFrame_make(float3 positive_view, float ndv, float ndv_sat, float3 reflection, uint computed, uint issues) { qcm_af43_ViewFrame result_struct = {positive_view, ndv, ndv_sat, reflection, computed, issues}; return result_struct; }


qcm_af43_LightGeometry qcm_af43_LightGeometry_make(float ndl, float ndl_sat, float ndv, float ndv_sat, float half_view, float normal_half_abs, float projected, float3 reflection, uint computed, uint issues) { qcm_af43_LightGeometry result_struct = {ndl, ndl_sat, ndv, ndv_sat, half_view, normal_half_abs, projected, reflection, computed, issues}; return result_struct; }


qcm_af43_DirectSpectral qcm_af43_DirectSpectral_make(float3 half_fresnel, float3 ndl_fresnel, uint computed, uint issues) { qcm_af43_DirectSpectral result_struct = {half_fresnel, ndl_fresnel, computed, issues}; return result_struct; }


qcm_af43_ShadowResult qcm_af43_ShadowResult_make(float3 rgb, uint computed, uint issues) { qcm_af43_ShadowResult result_struct = {rgb, computed, issues}; return result_struct; }


qcm_af43_ProcessedMaterial qcm_af43_ProcessedMaterial_make(float3 normal5417, float3 f0_6391, float scalar5421, float thin5422, float rho5423, float extra5424, float coat4849, float coefficient2429, float3 relative2421, float coverage3545, float lobe6111, uint class_word3649, qcm_af43_WordScalar aa6153, uint computed, uint issues) { qcm_af43_ProcessedMaterial result_struct = {normal5417, f0_6391, scalar5421, thin5422, rho5423, extra5424, coat4849, coefficient2429, relative2421, coverage3545, lobe6111, class_word3649, aa6153, computed, issues}; return result_struct; }


qcm_af43_FirstLightFields qcm_af43_FirstLightFields_make(float3 direction82, float radius82_w, float3 radiance83, float2 alternate84_xy, float scalar84_z, float cone84_w, uint mode85_x, float modifier85_z, float gain30_x, uint scene724_x) { qcm_af43_FirstLightFields result_struct = {direction82, radius82_w, radiance83, alternate84_xy, scalar84_z, cone84_w, mode85_x, modifier85_z, gain30_x, scene724_x}; return result_struct; }




qcm_af43_MediumPayload qcm_af43_MediumPayload_make(float3 scatter6353, float3 payload6371, float4 u7_payload, float4 u6_payload, uint derived128, uint writes_u6, uint computed, uint issues) { qcm_af43_MediumPayload result_struct = {scatter6353, payload6371, u7_payload, u6_payload, derived128, writes_u6, computed, issues}; return result_struct; }

qcm_af43_WordScalar qcm_af43_side_word_weight(float coefficient2429, float angle9534, float rho5423) {
    qcm_af43_WordScalar r = qcm_af43_WordScalar_make(0.0,0u,0u);
    if (!qcm_af43_finite(coefficient2429) || !qcm_af43_finite(angle9534)
        || !qcm_af43_finite(rho5423)) { r.issues=4u; return r; }
    precise float v9763 = coefficient2429*4.0;
    precise float v9764 = 5.0-v9763;
    precise float v9765 = 1.0-angle9534;
    precise float v9766 = coefficient2429*asfloat(0x4f7dfc4au);
    precise float v9767 = v9766+asfloat(0xcf7dfc4au);
    int v9768 = asint(v9765);
    precise float v9769 = float(v9768);
    precise float v9770 = v9769*v9764;
    precise float v9771 = v9767+v9770;
    if (!qcm_af43_finite(v9765) || !qcm_af43_finite(v9766)
        || !qcm_af43_finite(v9767) || !qcm_af43_finite(v9770) || !qcm_af43_finite(v9771)) {
        r.issues=4u; return r;
    }
    if (v9771 < -2147483648.0 || v9771 >= 2147483648.0) { r.issues=8u; return r; }
    int v9772 = int(v9771);
    precise float v9773 = asfloat(v9772);
    if (!qcm_af43_finite(v9773)) { r.issues=4u; return r; }
    precise float v9774 = clamp(v9773,0.0,1.0);
    precise float v9775 = v9774*rho5423;
    if (!qcm_af43_finite(v9775)) { r.issues=4u; return r; }
    r.value=v9775; r.computed=1u; return r;
}

qcm_af43_SpectralResult qcm_af43_side_energy(float3 f0, float2 brdf_ba, float thin5422, float3 film_rgb) {
    qcm_af43_SpectralResult r = qcm_af43_SpectralResult_make(((float3)(0.0)),0.0,0u,0u);
    if (!qcm_af43_finite3(f0) || !qcm_af43_finite2(brdf_ba)
        || !qcm_af43_finite(thin5422)) { r.issues=4u; return r; }
    precise float3 base = brdf_ba.x*f0+((float3)(brdf_ba.y));
    precise float v6707 = brdf_ba.x+brdf_ba.y;
    precise float3 rgb = base;
    if (thin5422>0.0) {
        if (!qcm_af43_finite3(film_rgb)) { r.issues=4u; return r; }
        precise float3 offset = film_rgb-((float3)(0.5));
        precise float3 complement = ((float3)(1.0))-f0;
        precise float3 scale4 = f0*4.0;
        precise float3 scale = scale4*complement;
        precise float3 correction = scale*offset;
        rgb=clamp(correction+base,((float3)(0.0)),((float3)(1.0)));
    }
    if (v6707==0.0) { r.issues=8u; return r; }
    precise float v6739 = 1.0/v6707;
    precise float v6740 = v6739-1.0;
    if (!qcm_af43_finite3(base) || !qcm_af43_finite(v6707)
        || !qcm_af43_finite3(rgb) || !qcm_af43_finite(v6739) || !qcm_af43_finite(v6740)) {
        r.issues=4u; return r;
    }
    r.rgb=rgb; r.energy_gain=v6740; r.computed=1u; return r;
}

qcm_af43_FirstLightResult qcm_af43_side_first_response(float coefficient2429, float3 relative2421, float rho5423, float angle9534, float body9859, float3 fresnel9717, float3 f0, float light_energy9445, float diffuse9610, float projected9544, float3 radiance9471, float3 shadow9518, float3 fresnel9757, float coverage3545) {
    qcm_af43_FirstLightResult r = qcm_af43_FirstLightResult_make(((float3)(0.0)),((float3)(0.0)),0u,0u);
    if (!qcm_af43_finite3(relative2421) || !qcm_af43_finite(body9859)
        || !qcm_af43_finite3(fresnel9717) || !qcm_af43_finite3(f0)
        || !qcm_af43_finite(light_energy9445) || !qcm_af43_finite(diffuse9610)
        || !qcm_af43_finite(projected9544) || !qcm_af43_finite3(radiance9471)
        || !qcm_af43_finite3(shadow9518) || !qcm_af43_finite3(fresnel9757)
        || !qcm_af43_finite(coverage3545)) { r.issues=4u; return r; }
    qcm_af43_WordScalar w = qcm_af43_side_word_weight(coefficient2429,angle9534,rho5423);
    if (w.computed!=1u || w.issues!=0u) { r.issues=w.issues; return r; }
    precise float v9775 = w.value;
    precise float3 v9776 = v9775*relative2421;
    precise float v9779 = 1.0-v9775;
    precise float v9780 = body9859*v9779;
    precise float3 v9781 = v9780*fresnel9717;
    precise float3 v9784 = light_energy9445*f0;
    precise float3 v9785 = v9784*v9781;
    precise float3 v9790 = v9781+v9776;
    precise float3 v9791 = v9790+v9785;
    precise float3 v9796 = radiance9471*shadow9518;
    precise float v9761 = max(fresnel9757.x,max(fresnel9757.y,fresnel9757.z));
    precise float v9762 = 1.0-v9761;
    precise float v9799 = v9762*projected9544;
    precise float v9800 = v9799*v9779;
    precise float3 v9801 = diffuse9610*v9796;
    precise float3 v9802 = v9801*v9800;
    precise float3 v9807 = min(v9802,((float3)(32255.0)));
    precise float3 v9810 = projected9544*v9796;
    precise float3 v9811 = v9810*v9791;
    precise float3 v9816 = min(v9811,((float3)(32255.0)));
    precise float3 v9819 = v9807*coverage3545;
    precise float3 v9825 = v9816*coverage3545;
    if (!qcm_af43_finite3(v9776) || !qcm_af43_finite(v9779)
        || !qcm_af43_finite(v9780) || !qcm_af43_finite3(v9781)
        || !qcm_af43_finite3(v9784) || !qcm_af43_finite3(v9785)
        || !qcm_af43_finite3(v9790) || !qcm_af43_finite3(v9791)
        || !qcm_af43_finite3(v9796) || !qcm_af43_finite(v9762)
        || !qcm_af43_finite(v9799) || !qcm_af43_finite(v9800)
        || !qcm_af43_finite3(v9801) || !qcm_af43_finite3(v9802)
        || !qcm_af43_finite3(v9810) || !qcm_af43_finite3(v9811)
        || !qcm_af43_finite3(v9819) || !qcm_af43_finite3(v9825)) {
        r.issues=4u; return r;
    }
    r.diffuse_delta=v9819; r.specular_delta=v9825; r.computed=1u; return r;
}

qcm_af43_ViewFrame qcm_af43_view_frame(float3 n, float3 negative_view) {
    qcm_af43_ViewFrame r = qcm_af43_ViewFrame_make(((float3)(0.0)),0.0,0.0,((float3)(0.0)),0u,0u);
    if (!qcm_af43_finite3(n) || !qcm_af43_finite3(negative_view)) { r.issues=4u; return r; }
    precise float3 view = ((float3)(-0.0))-negative_view;
    precise float v6392 = dot(n,view); precise float v6393 = clamp(v6392,0.0,1.0);
    precise float v6394 = dot(negative_view,n); precise float v6395 = v6394*2.0;
    precise float3 scaled = v6395*n; precise float3 reflection = negative_view-scaled;
    if (!qcm_af43_finite(v6392) || !qcm_af43_finite(v6394)
        || !qcm_af43_finite(v6395) || !qcm_af43_finite3(scaled)
        || !qcm_af43_finite3(reflection)) { r.issues=4u; return r; }
    r.positive_view=view; r.ndv=v6392; r.ndv_sat=v6393; r.reflection=reflection;
    r.computed=1u; return r;
}

qcm_af43_LightGeometry qcm_af43_first_geometry(qcm_af43_ViewFrame vf, float3 n, float3 negative_view, float3 light_direction, float scalar5421) {
    qcm_af43_LightGeometry r = qcm_af43_LightGeometry_make(0.0,0.0,0.0,0.0,0.0,0.0,0.0,((float3)(0.0)),0u,0u);
    if (!qcm_af43_finite3(n) || !qcm_af43_finite3(negative_view)
        || !qcm_af43_finite3(light_direction) || !qcm_af43_finite(scalar5421)) { r.issues=4u; return r; }
    if (vf.computed!=1u || vf.issues!=0u) { r.issues=vf.issues|32u; return r; }
    precise float3 view = vf.positive_view; precise float v6392 = vf.ndv; precise float v6393 = vf.ndv_sat;
    precise float3 reflection = vf.reflection;
    precise float3 half_delta = light_direction-negative_view;
    precise float v9529 = dot(half_delta,half_delta);
    if (!qcm_af43_finite(v9529) || v9529<=0.0) { r.issues=8u; return r; }
    precise float v9530 = rsqrt(v9529);
    precise float3 half_direction = v9530*half_delta;
    precise float v9534 = dot(view,half_direction);
    precise float v9535 = dot(light_direction,n);
    precise float v9536 = clamp(v9535,0.0,1.0);
    precise float v9537 = 1.0-scalar5421;
    if (!qcm_af43_finite(v9537)) { r.issues=4u; return r; }
    int v9538 = asint(v9537);
    // Original sub nsw2129859010 - word. No wrap/saturating replacement.
    if (v9538 < -17624637) { r.issues=8u; return r; }
    int v9539 = 2129859010-v9538;
    precise float v9540 = asfloat(v9539);
    precise float v9541 = v9536*v9536;
    precise float v9542 = v9541*v9540;
    precise float v9543 = clamp(v9542,0.0,1.0);
    precise float v9544 = v9543*v9536;
    precise float v9546 = dot(n,half_direction);
    precise float v9547 = abs(v9546);
    if (!qcm_af43_finite(v6392) || !qcm_af43_finite3(reflection)
        || !qcm_af43_finite3(half_direction) || !qcm_af43_finite(v9534)
        || !qcm_af43_finite(v9535) || !qcm_af43_finite(v9540)
        || !qcm_af43_finite(v9542) || !qcm_af43_finite(v9544)
        || !qcm_af43_finite(v9547)) { r.issues=4u; return r; }
    r.ndl=v9535; r.ndl_sat=v9536; r.ndv=v6392; r.ndv_sat=v6393;
    r.half_view=v9534; r.normal_half_abs=v9547;
    r.projected=v9544; r.reflection=reflection; r.computed=1u; return r;
}

qcm_af43_WordScalar qcm_af43_first_corrected(qcm_af43_LightGeometry g, float3 n, float3 negative_view, float3 light_direction, float light_radius, float cone_cosine) {
    qcm_af43_WordScalar r = qcm_af43_WordScalar_make(0.0,0u,0u);
    if (g.computed!=1u || g.issues!=0u) { r.issues=g.issues|32u; return r; }
    if (!qcm_af43_finite3(n) || !qcm_af43_finite3(negative_view)
        || !qcm_af43_finite3(light_direction) || !qcm_af43_finite3(g.reflection)
        || !qcm_af43_finite(light_radius) || !qcm_af43_finite(cone_cosine)) {
        r.issues=4u; return r;
    }
    precise float3 reflection = g.reflection;
    precise float v9611 = dot(light_direction,reflection);
    precise float3 corrected = reflection;
    if (!(v9611>cone_cosine)) {
        precise float v9614 = cone_cosine*light_direction.x;
        precise float v9615 = cone_cosine*light_direction.y;
        precise float v9616 = cone_cosine*light_direction.z;
        precise float v9617 = light_direction.z*reflection.y;
        precise float v9618 = light_direction.y*reflection.z;
        precise float v9619 = v9617-v9618;
        precise float v9620 = light_direction.x*reflection.z;
        precise float v9621 = light_direction.z*reflection.x;
        precise float v9622 = v9620-v9621;
        precise float v9623 = light_direction.y*reflection.x;
        precise float v9624 = light_direction.x*reflection.y;
        precise float v9625 = v9623-v9624;
        precise float v9626 = v9625*light_direction.y;
        precise float v9627 = v9622*light_direction.z;
        precise float v9628 = v9626-v9627;
        precise float v9629 = v9619*light_direction.z;
        precise float v9630 = v9625*light_direction.x;
        precise float v9631 = v9629-v9630;
        precise float v9632 = v9622*light_direction.x;
        precise float v9633 = v9619*light_direction.y;
        precise float v9634 = v9632-v9633;
        precise float3 plane = float3(v9628, v9631, v9634);
        precise float v9635 = dot(plane,plane);
        if (!qcm_af43_finite(v9635) || v9635<=0.0) { r.issues=8u; return r; }
        precise float v9636 = rsqrt(v9635);
        precise float v9637 = v9636*abs(light_radius);
        precise float v9638 = v9637*v9628; precise float v9639 = v9637*v9631; precise float v9640 = v9637*v9634;
        corrected=float3(v9638+v9614, v9639+v9615, v9640+v9616);
    }
    precise float3 corrected_delta = corrected-negative_view;
    precise float v9651 = dot(n,n);
    precise float v9656 = dot(corrected_delta,corrected_delta);
    if (!qcm_af43_finite(v9651) || v9651<=0.0 || !qcm_af43_finite(v9656) || v9656<=0.0) {
        r.issues=8u; return r;
    }
    precise float v9652 = rsqrt(v9651);
    precise float3 normalized_n = v9652*n;
    precise float v9657 = rsqrt(v9656);
    precise float3 normalized_delta = v9657*corrected_delta;
    precise float v9661 = dot(normalized_n,normalized_delta);
    precise float v9662 = v9661*v9661;
    if (!qcm_af43_finite(v9611) || !qcm_af43_finite3(corrected)
        || !qcm_af43_finite3(normalized_n) || !qcm_af43_finite3(normalized_delta)
        || !qcm_af43_finite(v9662)) { r.issues=4u; return r; }
    r.value=v9662; r.computed=1u; return r;
}

qcm_af43_WordScalar qcm_af43_first_body(qcm_af43_LightGeometry g, qcm_af43_WordScalar corrected9662, float modified_smoothness9525, float scene84_z9474, float lobe6111, uint scene724_x9668) {
    qcm_af43_WordScalar r = qcm_af43_WordScalar_make(0.0,0u,0u);
    if (g.computed!=1u || g.issues!=0u) { r.issues=g.issues|32u; return r; }
    if (corrected9662.computed!=1u || corrected9662.issues!=0u) { r.issues=corrected9662.issues|32u; return r; }
    if (!qcm_af43_finite(modified_smoothness9525)
        || !qcm_af43_finite(scene84_z9474) || !qcm_af43_finite(lobe6111)) { r.issues=4u; return r; }
    precise float v9525 = modified_smoothness9525;
    precise float v9548 = 1.0-v9525;
    precise float v9664 = max(v9548,asfloat(0x3cf5c28fu));
    precise float v9665 = v9664*v9664;
    precise float v9666 = v9665*v9665;
    precise float v9662 = corrected9662.value;
    precise float v9663 = abs(g.ndl);
    precise float v9671 = v9666*v9662;
    precise float v9672 = 1.0-v9662;
    precise float v9673 = v9671+v9672;
    precise float v9674 = 1.0-v9666;
    precise float v9675 = g.ndv_sat*g.ndv_sat;
    precise float v9676 = v9675*v9674;
    precise float v9677 = v9676+v9666;
    int v9678 = asint(v9677);
    int v9679 = v9678>>1u;
    int v9680 = v9679+532487669;
    precise float v9681 = asfloat(v9680);
    precise float v9682 = v9681*v9663;
    precise float v9683 = v9663*v9663;
    precise float v9684 = v9683*v9674;
    precise float v9685 = v9684+v9666;
    int v9686 = asint(v9685);
    int v9687 = v9686>>1u;
    int v9688 = v9687+532487669;
    precise float v9689 = asfloat(v9688);
    precise float v9690 = v9689*g.ndv_sat;
    precise float v9691 = v9682+v9690;
    precise float v9692 = v9673*v9673;
    precise float v9846 = 0.0;
    if (lobe6111!=1.0 && scene724_x9668!=0u) {
        precise float v9838 = v9691*2.0;
        precise float v9840 = max(v9838,asfloat(0x33ff8cf1u));
        if (v9692==0.0 || v9840==0.0) { r.issues=8u; return r; }
        precise float v9839 = 1.0/v9692;
        precise float v9841 = 1.0/v9840;
        precise float v9842 = v9666*lobe6111;
        precise float v9843 = v9842*v9839;
        v9846=v9843*v9841;
    } else {
        precise float v9832 = v9691*2.0;
        precise float v9833 = v9832*v9692;
        precise float v9834 = max(v9833,asfloat(0x00800000u));
        precise float v9835 = 1.0/v9834;
        v9846=v9835*v9666;
    }
    int v9847 = asint(v9666);
    precise float v9848 = float(v9847);
    precise float v9849 = v9848*asfloat(0x3f3fb98cu);
    precise float v9850 = v9849+asfloat(0x4d7f13e2u);
    if (!qcm_af43_finite(v9850) || v9850 < -2147483648.0 || v9850 >= 2147483648.0) {
        r.issues=8u; return r;
    }
    int v9851 = int(v9850);
    precise float v9852 = asfloat(v9851);
    precise float v9853 = scene84_z9474*asfloat(0x3ec074ebu);
    precise float v9854 = v9852+v9853;
    if (!qcm_af43_finite(v9854)) { r.issues=4u; return r; }
    int v9855 = asint(v9854);
    if (v9855 < -17624637) { r.issues=8u; return r; }
    int v9856 = 2129859010-v9855;
    precise float v9857 = asfloat(v9856);
    precise float v9858 = v9852*v9857;
    precise float v9859 = v9858*v9846;
    if (!qcm_af43_finite(v9677) || !qcm_af43_finite(v9681) || !qcm_af43_finite(v9685)
        || !qcm_af43_finite(v9689) || !qcm_af43_finite(v9691) || !qcm_af43_finite(v9692)
        || !qcm_af43_finite(v9846) || !qcm_af43_finite(v9852) || !qcm_af43_finite(v9853)
        || !qcm_af43_finite(v9857) || !qcm_af43_finite(v9858) || !qcm_af43_finite(v9859)) {
        r.issues=4u; return r;
    }
    r.value=v9859; r.computed=1u; return r;
}

qcm_af43_WordScalar qcm_af43_word_fifth_carrier(float carrier) {
    qcm_af43_WordScalar r = qcm_af43_WordScalar_make(0.0,0u,0u);
    if (!qcm_af43_finite(carrier)) { r.issues=4u; return r; }
    int word = asint(carrier);
    precise float numeric_word = float(word);
    precise float scale = numeric_word*5.0;
    precise float shifted = scale+asfloat(0xcf7dfc4au);
    if (!qcm_af43_finite(shifted)) { r.issues=4u; return r; }
    if (shifted < -2147483648.0 || shifted >= 2147483648.0) { r.issues=8u; return r; }
    int encoded = int(shifted);
    precise float decoded = asfloat(encoded);
    if (!qcm_af43_finite(decoded)) { r.issues=4u; return r; }
    r.value=clamp(decoded,0.0,1.0); r.computed=1u; return r;
}

qcm_af43_WordScalar qcm_af43_first_diffuse(qcm_af43_LightGeometry g, float3 n, float3 light_direction, float modified_smoothness9525, float extra5424, float coat4849) {
    qcm_af43_WordScalar r = qcm_af43_WordScalar_make(0.0,0u,0u);
    if (g.computed!=1u || g.issues!=0u) { r.issues=g.issues|32u; return r; }
    if (!qcm_af43_finite(modified_smoothness9525)
        || !qcm_af43_finite(extra5424) || !qcm_af43_finite(coat4849)) { r.issues=4u; return r; }
    precise float v9525 = modified_smoothness9525;
    precise float v9548 = 1.0-v9525;
    precise float v9549 = v9548*v9548;
    precise float v9550 = v9548*asfloat(0x3fcccccdu);
    precise float v9551 = 1.25-v9550;
    precise float v9552 = v9548*asfloat(0x3e4ccccdu);
    precise float v9553 = asfloat(0x3f0ccccdu)-v9552;
    precise float v9554 = max(v9553,v9551);
    precise float v9555 = v9549*4.0;
    precise float v9556 = min(v9555,1.0);
    precise float v9557 = v9556+g.normal_half_abs;
    precise float v9558 = v9557*v9554;
    precise float v9559 = g.normal_half_abs+asfloat(0x3ccccccdu);
    if (v9559==0.0) { r.issues=8u; return r; }
    precise float v9560 = v9558/v9559;
    precise float v9561 = g.half_view*g.half_view;
    precise float v9562 = v9561*v9560;
    qcm_af43_WordScalar w_l = qcm_af43_word_fifth_carrier(1.0-g.ndl);
    if (w_l.computed!=1u || w_l.issues!=0u) { r.issues=w_l.issues; return r; }
    precise float v9571 = 1.0-w_l.value;
    precise float v9572 = v9571*asfloat(0x3f866666u);
    qcm_af43_WordScalar w_v = qcm_af43_word_fifth_carrier(asfloat(0x3f7fff58u)-abs(g.ndv));
    if (w_v.computed!=1u || w_v.issues!=0u) { r.issues=w_v.issues; return r; }
    precise float v9581 = 1.0-w_v.value;
    precise float v9582 = v9572*v9581;
    precise float v9583 = v9562-v9582;
    precise float v9584 = v9583*v9548;
    precise float v9585 = v9549*asfloat(0x3ec28f5cu);
    precise float v9586 = v9582+v9585;
    precise float v9587 = v9586+v9584;
    precise float v9588 = 1.0-v9587;
    precise float v9589 = v9588*extra5424;
    precise float v9590 = v9589+v9587;
    precise float v9610 = v9590;
    if (coat4849>0.0) {
        precise float3 delta = light_direction+g.reflection;
        precise float v9596 = dot(delta,delta);
        if (!qcm_af43_finite(v9596) || v9596<=0.0) { r.issues=8u; return r; }
        precise float v9597 = rsqrt(v9596);
        precise float3 v9598 = v9597*delta;
        precise float v9601 = dot(n,v9598);
        precise float v9602 = v9601*v9601;
        precise float v9603 = v9602*asfloat(0x3f7ded29u);
        precise float v9604 = 1.0-v9603;
        precise float v9605 = v9604*v9604;
        if (v9605==0.0) { r.issues=8u; return r; }
        precise float v9606 = asfloat(0x3b04b5ddu)/v9605;
        precise float v9607 = v9606*coat4849;
        v9610=v9607+v9590;
        if (!qcm_af43_finite(v9606) || !qcm_af43_finite(v9607)) { r.issues=4u; return r; }
    }
    if (!qcm_af43_finite(v9560) || !qcm_af43_finite(v9562)
        || !qcm_af43_finite(v9587) || !qcm_af43_finite(v9590)
        || !qcm_af43_finite(v9610)) { r.issues=4u; return r; }
    r.value=v9610; r.computed=1u; return r;
}

qcm_af43_DirectSpectral qcm_af43_first_spectral(qcm_af43_LightGeometry g, float3 f0, float thin5422, float modified_smoothness9525, Texture2D<float4> brdf, Texture2D<float4> film, SamplerState lut_sampler, uint3 asset_tags, uint3 sampler_tags) {
    qcm_af43_DirectSpectral r = qcm_af43_DirectSpectral_make(((float3)(0.0)),((float3)(0.0)),0u,0u);
    uint gate = qcm_af43_gate(asset_tags,2u)|qcm_af43_gate(sampler_tags,1u);
    if (gate!=0u) { r.issues=gate; return r; }
    if (g.computed!=1u || g.issues!=0u) { r.issues=g.issues|32u; return r; }
    if (!qcm_af43_finite3(f0) || !qcm_af43_finite(thin5422)
        || !qcm_af43_finite(modified_smoothness9525)) { r.issues=4u; return r; }
    precise float angle = abs(g.half_view);
    qcm_af43_WordScalar fifth = qcm_af43_word_fifth_carrier(1.0-angle);
    if (fifth.computed!=1u || fifth.issues!=0u) { r.issues=fifth.issues; return r; }
    precise float3 complement = ((float3)(1.0))-f0;
    precise float3 v9872 = fifth.value*complement;
    precise float3 v9875 = v9872+f0;
    precise float3 half_fresnel = v9875;
    if (thin5422>0.0) {
        precise float3 sampled = film.SampleLevel(lut_sampler, float2(thin5422, angle), 0.0).rgb;
        precise float3 offset = sampled-((float3)(0.5));
        precise float3 scale4 = f0*4.0;
        precise float3 scale = scale4*complement;
        precise float3 correction = scale*offset;
        half_fresnel=clamp(correction+v9875,((float3)(0.0)),((float3)(1.0)));
        if (!qcm_af43_finite3(sampled) || !qcm_af43_finite3(correction)) { r.issues=4u; return r; }
    }
    precise float v9525 = modified_smoothness9525;
    precise float v9720 = g.ndl*0.984375;
    precise float v9721 = v9525*0.984375;
    precise float v9722 = v9720+0.0078125;
    precise float v9723 = v9721+0.0078125;
    precise float4 sampled_brdf = brdf.SampleLevel(lut_sampler, float2(v9722, v9723), 0.0);
    precise float v9725 = sampled_brdf.b; precise float v9726 = sampled_brdf.a;
    precise float3 v9727 = v9725*f0;
    precise float3 v9730 = v9727+((float3)(v9726));
    precise float3 ndl_fresnel = v9730;
    if (thin5422>0.0) {
        precise float3 sampled = film.SampleLevel(lut_sampler, float2(thin5422, g.ndl), 0.0).rgb;
        precise float3 offset = sampled-((float3)(0.5));
        precise float3 scale4 = f0*4.0;
        precise float3 scale = scale4*complement;
        precise float3 correction = scale*offset;
        ndl_fresnel=clamp(correction+v9730,((float3)(0.0)),((float3)(1.0)));
        if (!qcm_af43_finite3(sampled) || !qcm_af43_finite3(correction)) { r.issues=4u; return r; }
    }
    if (!qcm_af43_finite3(half_fresnel) || !qcm_af43_finite(sampled_brdf.b)
        || !qcm_af43_finite(sampled_brdf.a) || !qcm_af43_finite3(v9730)
        || !qcm_af43_finite3(ndl_fresnel)) { r.issues=4u; return r; }
    r.half_fresnel=half_fresnel; r.ndl_fresnel=ndl_fresnel;
    r.computed=1u; return r;
}

qcm_af43_SpectralResult qcm_af43_prior_lut_energy(uint r8_z_reload, qcm_af43_ViewFrame vf, float3 f0, qcm_af43_WordScalar aa6153, float thin5422, Texture2D<float4> brdf, Texture2D<float4> film, SamplerState lut_sampler, uint3 asset_tags, uint3 sampler_tags) {
    qcm_af43_SpectralResult r = qcm_af43_SpectralResult_make(((float3)(0.0)),0.0,0u,0u);
    if ((r8_z_reload&1048576u)!=0u) { r.computed=1u; return r; }
    if (vf.computed!=1u || vf.issues!=0u) { r.issues=vf.issues|32u; return r; }
    if (aa6153.computed!=1u || aa6153.issues!=0u) { r.issues=aa6153.issues|32u; return r; }
    uint gate = qcm_af43_gate(asset_tags,2u)|qcm_af43_gate(sampler_tags,1u);
    if (gate!=0u) { r.issues=gate; return r; }
    if (!qcm_af43_finite3(f0) || !qcm_af43_finite(thin5422)) { r.issues=4u; return r; }
    precise float v6694 = vf.ndv_sat*0.984375; precise float v6695 = aa6153.value*0.984375;
    precise float v6696 = v6694+0.0078125; precise float v6697 = v6695+0.0078125;
    precise float4 sampled_brdf = brdf.SampleLevel(lut_sampler, float2(v6696, v6697), 0.0);
    precise float3 base = sampled_brdf.b*f0+((float3)(sampled_brdf.a));
    precise float v6707 = sampled_brdf.b+sampled_brdf.a;
    precise float3 rgb = base;
    if (thin5422>0.0) {
        precise float3 film_rgb = film.SampleLevel(lut_sampler, float2(thin5422, vf.ndv_sat), 0.0).rgb;
        precise float3 offset = film_rgb-((float3)(0.5));
        precise float3 complement = ((float3)(1.0))-f0;
        precise float3 scale4 = f0*4.0; precise float3 scale = scale4*complement;
        precise float3 correction = scale*offset;
        rgb=clamp(correction+base,((float3)(0.0)),((float3)(1.0)));
        if (!qcm_af43_finite3(film_rgb) || !qcm_af43_finite3(correction)) { r.issues=4u; return r; }
    }
    if (v6707==0.0) { r.issues=8u; return r; }
    precise float v6739 = 1.0/v6707; precise float v6740 = v6739-1.0;
    if (!qcm_af43_finite3(base) || !qcm_af43_finite(v6707) || !qcm_af43_finite3(rgb)
        || !qcm_af43_finite(v6739) || !qcm_af43_finite(v6740)) { r.issues=4u; return r; }
    r.rgb=rgb; r.energy_gain=v6740; r.computed=1u; return r;
}

qcm_af43_ShadowResult qcm_af43_first_shadow(float light_w82, uint2 screen_xy, uint sample_index107, float shadow_mode122_x, float downsample2_9_y, uint tile_word9502, uint3 tile_tags, Texture2DArray<float4> shadow_map, uint3 shadow_tags) {
    qcm_af43_ShadowResult r = qcm_af43_ShadowResult_make(((float3)(0.0)),0u,0u);
    if (!qcm_af43_finite(light_w82)) { r.issues=4u; return r; }
    if (light_w82<0.0) { r.rgb=((float3)(1.0)); r.computed=1u; return r; }
    if (!qcm_af43_finite(shadow_mode122_x) || shadow_mode122_x<0.0
        || shadow_mode122_x>=4294967296.0) { r.issues=8u; return r; }
    uint v9487 = uint(shadow_mode122_x);
    if ((v9487&2u)!=0u) {
        uint gate = qcm_af43_gate(tile_tags,1u);
        if (gate!=0u) { r.issues=gate; return r; }
        if ((tile_word9502&0xf0000000u)==0xb0000000u) { r.computed=1u; return r; }
    }
    uint gate = qcm_af43_gate(shadow_tags,1u);
    if (gate!=0u) { r.issues=gate; return r; }
    precise float v9508 = -0.0-downsample2_9_y;
    if (!qcm_af43_finite(v9508) || v9508<0.0 || v9508>=4294967296.0) {
        r.issues=8u; return r;
    }
    uint v9509 = uint(v9508); uint v9510 = v9509&31u;
    uint2 xy = screen_xy>>((uint2)(v9510));
    uint2 dims = qcm_af43_first_image_info(shadow_map, 0).xy;
    if (xy.x>=dims.x || xy.y>=dims.y || sample_index107>=qcm_af43_first_image_info(shadow_map, 0u).z
        || xy.x>2147483647u || xy.y>2147483647u || sample_index107>2147483647u) {
        r.issues=8u; return r;
    }
    precise float3 sampled = shadow_map.Load(int4(((int2)(xy)), int(sample_index107), 0)).rgb;
    if (!qcm_af43_finite3(sampled)) { r.issues=4u; return r; }
    r.rgb=sampled; r.computed=1u; return r;
}

qcm_af43_MediumPayload qcm_af43_medium_payload(float3 medium4840, float coverage3545, float sv_position_w106, float scale2_8_z6326, float scene133_z6328, float2 scene273_xy6347, float scalar2436, float3 diffuse5414, uint3 material_tags, uint3 scene_tags) {
    qcm_af43_MediumPayload r = qcm_af43_MediumPayload_make(((float3)(0.0)),((float3)(0.0)),
        ((float4)(0.0)),((float4)(0.0)),0u,0u,0u,0u);
    uint gate = qcm_af43_gate(material_tags,1u)|qcm_af43_gate(scene_tags,1u);
    if (gate!=0u) { r.issues=gate; return r; }
    if (!qcm_af43_finite3(medium4840) || !qcm_af43_finite(coverage3545)
        || !qcm_af43_finite(sv_position_w106) || !qcm_af43_finite(scale2_8_z6326)
        || !qcm_af43_finite(scene133_z6328) || !qcm_af43_finite2(scene273_xy6347)
        || !qcm_af43_finite(scalar2436)) { r.issues=4u; return r; }
    precise float3 v6322 = medium4840*coverage3545;
    precise float v6329 = max(v6322.y,v6322.z); precise float v6330 = max(v6322.x,v6329);
    if (!qcm_af43_finite3(v6322)) { r.issues=4u; return r; }
    int v6331 = asint(v6330);
    if (v6331 < -17624637) { r.issues=8u; return r; }
    int v6332 = 2129859010-v6331; precise float v6333 = asfloat(v6332);
    precise float v6334 = sv_position_w106*asfloat(0x3fe02757u);
    precise float v6335 = v6334*scale2_8_z6326;
    precise float v6336 = v6335*scene133_z6328; precise float v6337 = v6336*v6333;
    precise float v6338 = v6337*asfloat(0xbfb8aa3bu); precise float v6339 = exp2(v6338);
    precise float v6340 = v6339*0.25;
    precise float v6341 = v6337*asfloat(0xbef6384fu); precise float v6342 = exp2(v6341);
    precise float v6343 = v6342*0.75; precise float v6344 = v6343+v6340;
    precise float v6345 = clamp(v6344,0.0,1.0);
    precise float v6348 = scene273_xy6347.x*v6345;
    precise float v6350 = 1.0-scene273_xy6347.y; precise float v6351 = v6350+v6348;
    precise float v6352 = clamp(v6351,0.0,1.0); precise float3 v6353 = v6352*v6322;
    precise float v6356 = max(v6353.y,v6353.z); precise float v6357 = max(v6353.x,v6356);
    bool medium_active = v6357>0.0 && !(scalar2436>=1.0);
    precise float3 v6371 = ((float3)(0.0));
    if (medium_active) {
        precise float3 v6364 = v6353*0.5;
        v6371=max(v6364,((float3)(asfloat(0x3b808081u))));
    }
    if (!qcm_af43_finite(v6333) || !qcm_af43_finite(v6334)
        || !qcm_af43_finite(v6335) || !qcm_af43_finite(v6336) || !qcm_af43_finite(v6337)
        || !qcm_af43_finite(v6338) || !qcm_af43_finite(v6339) || !qcm_af43_finite(v6340)
        || !qcm_af43_finite(v6341) || !qcm_af43_finite(v6342) || !qcm_af43_finite(v6343)
        || !qcm_af43_finite(v6344) || !qcm_af43_finite(v6348) || !qcm_af43_finite(v6350)
        || !qcm_af43_finite(v6351) || !qcm_af43_finite3(v6353)
        || !qcm_af43_finite3(v6371)) { r.issues=4u; return r; }
    r.scatter6353=v6353; r.payload6371=v6371;
    r.u7_payload=float4(v6371.y, v6371.z, v6371.y, v6371.y);
    if (medium_active) {
        if (!qcm_af43_finite3(diffuse5414)) { r.issues=4u; return r; }
        if (any(diffuse5414<((float3)(0.0)))) { r.issues=8u; return r; }
        precise float3 v6385 = sqrt(diffuse5414);
        if (!qcm_af43_finite3(v6385)) { r.issues=4u; return r; }
        r.u6_payload=float4(v6385, v6371.x);
        r.derived128=128u; r.writes_u6=1u;
    }
    r.computed=1u; return r;
}

// Source-only reference producers. No editable finished-light or BRDF inputs.

qcm_af43_CachePair qcm_af43_CachePair_make(float2 value, uint computed, uint issues) { qcm_af43_CachePair result_struct = {value, computed, issues}; return result_struct; }
qcm_af43_CachePair qcm_af43_cache_pair_zero() {
    // Own initial phi %701/%702 and accepted first-layer %2403/%2404.
    return qcm_af43_CachePair_make(((float2)(0.0)),1u,0u);
}
qcm_af43_CachePair qcm_af43_cache_pair_accepted(qcm_af43_CachePair current, bool first_layer712, uint flags2093, float weight1519) {
    // Call only at the original accepted-layer boundary; skipped layers keep current.
    if (first_layer712) { return qcm_af43_cache_pair_zero(); }
    qcm_af43_CachePair r = qcm_af43_CachePair_make(((float2)(0.0)),0u,0u);
    if (current.computed!=1u || current.issues!=0u) { r.issues=current.issues|32u; return r; }
    if (!qcm_af43_finite2(current.value)) { r.issues=4u; return r; }
    // Colour/cache mode %2122 is FLAGS&3, independent of Side mode (FLAGS>>2)&3.
    if ((flags2093&3u)!=0u) { return current; }
    if (!qcm_af43_finite(weight1519)) { r.issues=4u; return r; }
    precise float v2154 = weight1519*current.value.x;
    precise float v2155 = current.value.x-v2154;
    precise float v2156 = weight1519*current.value.y;
    precise float v2157 = current.value.y-v2156;
    if (!qcm_af43_finite(v2154) || !qcm_af43_finite(v2155)
        || !qcm_af43_finite(v2156) || !qcm_af43_finite(v2157)) { r.issues=4u; return r; }
    r.value=float2(v2155, v2157); r.computed=1u; return r;
}
qcm_af43_WordScalar qcm_af43_exec_flag_local(uint exec_reload2088) {
    // %707=%100+204*k+240: EXEC, not FLAGS236 and not R8.x.
    return qcm_af43_WordScalar_make(select((exec_reload2088&131072u)!=0u, 1.0, 0.0),1u,0u);
}
qcm_af43_WordScalar qcm_af43_exec_flag_accepted(qcm_af43_WordScalar current, qcm_af43_WordScalar local, bool first_layer712, uint flags2093, float weight1519) {
    // Exactly the %698 -> %2160/%2231 -> %2400 lane; caller keeps skips unchanged.
    if (first_layer712) { return local; }
    qcm_af43_WordScalar r = qcm_af43_WordScalar_make(0.0,0u,0u);
    if (current.computed!=1u || current.issues!=0u) { r.issues=current.issues|32u; return r; }
    if (!qcm_af43_finite(current.value)) { r.issues=4u; return r; }
    if ((flags2093&3u)!=0u) { return current; }
    if (local.computed!=1u || local.issues!=0u) { r.issues=local.issues|32u; return r; }
    precise float v2126 = select((flags2093&128u)!=0u, weight1519, 0.0);
    precise float v2158 = local.value-current.value;
    precise float v2159 = v2126*v2158;
    precise float v2160 = v2159+current.value;
    if (!qcm_af43_finite(v2126) || !qcm_af43_finite(v2158)
        || !qcm_af43_finite(v2159) || !qcm_af43_finite(v2160)) { r.issues=4u; return r; }
    r.value=v2160; r.computed=1u; return r;
}
qcm_af43_WordScalar qcm_af43_lobe_no_material_environment(qcm_af43_CachePair cache2434, uint instance166, float3 world_delta275, float2 scene726_xy, uint scene724_x, uint3 scope_tags) {
    qcm_af43_WordScalar r = qcm_af43_WordScalar_make(0.0,0u,0u);
    uint gate = qcm_af43_gate(scope_tags,1u);
    if (gate!=0u) { r.issues=gate; return r; }
    // Original material-environment %631 admission. No permission to use this
    // helper for %4832, whose %4829/%4830 may change the cache.
    if (instance166!=65535u) { r.issues=64u; return r; }
    if (cache2434.computed!=1u || cache2434.issues!=0u) { r.issues=cache2434.issues|32u; return r; }
    if (!qcm_af43_finite2(cache2434.value) || !qcm_af43_finite2(scene726_xy)) { r.issues=4u; return r; }
    if (any(cache2434.value!=((float2)(0.0)))) { r.issues=64u; return r; }
    precise float v5451 = 0.0;
    if (scene726_xy.x>0.0) {
        if (!qcm_af43_finite3(world_delta275)) { r.issues=4u; return r; }
        precise float v5439 = world_delta275.x*world_delta275.x;
        precise float v5440 = world_delta275.y*world_delta275.y;
        precise float v5441 = v5439+v5440;
        precise float v5442 = world_delta275.z*world_delta275.z;
        precise float v5443 = v5441+v5442;
        if (!qcm_af43_finite(v5443) || v5443<0.0) { r.issues=8u; return r; }
        precise float v5444 = sqrt(v5443);
        precise float v5445 = v5444-scene726_xy.x;
        precise float v5447 = max(scene726_xy.y,asfloat(0x3727c5acu));
        precise float v5448 = v5445/v5447;
        v5451=clamp(v5448,0.0,1.0);
        if (!qcm_af43_finite(v5444) || !qcm_af43_finite(v5445)
            || !qcm_af43_finite(v5447) || !qcm_af43_finite(v5448)) { r.issues=4u; return r; }
    }
    precise float v5452 = 1.0-v5451;
    precise float v5453 = v5452*cache2434.value.x;
    bool v5458 = scene724_x!=0u && v5453>0.0;
    if (!qcm_af43_finite(v5452) || !qcm_af43_finite(v5453)) { r.issues=4u; return r; }
    if (v5458) { r.issues=64u; return r; }
    // Reached %5450 -> %6110: exact source phi, derived from original cache.
    r.value=1.0; r.computed=1u; return r;
}
qcm_af43_FirstLightFields qcm_af43_first_scene_fields(float4 scene82, float4 scene83, float4 scene84, uint scene85_x, float scene85_z, float scene30_x, uint scene724_x) {
    // Raw primitive cb3 loads. No normalization or CaptureLight reinterpretation.
    return qcm_af43_FirstLightFields_make(scene82.xyz,scene82.w,scene83.xyz,
        scene84.xy,scene84.z,scene84.w,scene85_x,scene85_z,scene30_x,scene724_x);
}
qcm_af43_ProcessedMaterial qcm_af43_pack_first_processed(float3 normal5417, qcm_af43_SurfaceSplit surface, qcm_af43_SideResult side, float scalar5421, float coverage3545, qcm_af43_WordScalar exec_flag2431, qcm_af43_WordScalar lobe6111, uint class3649, qcm_af43_WordScalar aa6153, uint3 scope_tags) {
    qcm_af43_ProcessedMaterial r = qcm_af43_ProcessedMaterial_make(((float3)(0.0)),((float3)(0.0)),0.0,
        0.0,0.0,0.0,0.0,0.0,((float3)(0.0)),0.0,0.0,0u,
        qcm_af43_WordScalar_make(0.0,0u,0u),0u,0u);
    uint gate = qcm_af43_gate(scope_tags,1u);
    if (gate!=0u) { r.issues=gate; return r; }
    if (surface.computed!=1u || surface.issues!=0u) { r.issues=surface.issues|32u; return r; }
    if (side.computed!=1u || side.issues!=0u) { r.issues=side.issues|32u; return r; }
    if (exec_flag2431.computed!=1u || exec_flag2431.issues!=0u) { r.issues=exec_flag2431.issues|32u; return r; }
    if (lobe6111.computed!=1u || lobe6111.issues!=0u) { r.issues=lobe6111.issues|32u; return r; }
    if (aa6153.computed!=1u || aa6153.issues!=0u) { r.issues=aa6153.issues|32u; return r; }
    if (!qcm_af43_finite3(normal5417) || !qcm_af43_finite3(surface.f0_3573)
        || !qcm_af43_side_finite(side.value) || !qcm_af43_finite(scalar5421)
        || !qcm_af43_finite(coverage3545) || !qcm_af43_finite(exec_flag2431.value)
        || !qcm_af43_finite(lobe6111.value) || !qcm_af43_finite(aa6153.value)) { r.issues=4u; return r; }
    // Original no-decal / no-material-environment / no-weather phis only.
    // Keep the independently folded EXEC bit17 lane, Side.extra and rho separate.
    r.normal5417=normal5417;
    r.f0_6391=float3(surface.f0_3573.xy, select((class3649&1u)!=0u, 0.0, surface.f0_3573.z));
    r.scalar5421=scalar5421; r.thin5422=side.value.thin;
    r.rho5423=side.value.rho; r.extra5424=exec_flag2431.value;
    r.coat4849=side.value.extra; r.coefficient2429=side.value.coefficient;
    r.relative2421=side.value.relative_rgb; r.coverage3545=coverage3545;
    r.lobe6111=lobe6111.value; r.class_word3649=class3649; r.aa6153=aa6153;
    r.computed=1u; return r;
}

qcm_af43_FirstStep qcm_af43_FirstStep_make(qcm_af43_FirstLightResult light, uint accumulation_path, float shadow_min9880) { qcm_af43_FirstStep result_struct = {light, accumulation_path, shadow_min9880}; return result_struct; }

qcm_af43_OriginalAccumulator qcm_af43_OriginalAccumulator_make(float3 specular, float3 diffuse, uint computed, uint issues) { qcm_af43_OriginalAccumulator result_struct = {specular, diffuse, computed, issues}; return result_struct; }

qcm_af43_FirstAccumulated qcm_af43_FirstAccumulated_make(float3 specular9881, float3 diffuse9884, float shadow_min9880, uint computed, uint issues) { qcm_af43_FirstAccumulated result_struct = {specular9881, diffuse9884, shadow_min9880, computed, issues}; return result_struct; }
qcm_af43_FirstAccumulated qcm_af43_first_accumulate(qcm_af43_OriginalAccumulator seed9439, qcm_af43_ProcessedMaterial m, qcm_af43_ViewFrame vf, float3 negative_view, qcm_af43_FirstLightFields light, uint r8_y_reload, qcm_af43_SpectralResult prior9445, qcm_af43_ShadowFields shadow_fields, Texture2DArray<float4> shadow_map, Texture2D<float4> brdf, Texture2D<float4> film, SamplerState lut_sampler, uint3 asset_tags, uint3 sampler_tags, uint3 material_tags, uint3 scene_tags) {
    qcm_af43_FirstAccumulated r = qcm_af43_FirstAccumulated_make(((float3)(0.0)),((float3)(0.0)),0.0,0u,0u);
    // Callee executes exactly once, with all unchanged original arguments.
    // The source branch selector is local state, not a diagnostic or UI input.
    qcm_af43_FirstStep step = qcm_af43_first_light_step(m,vf,negative_view,light,r8_y_reload,
        prior9445,shadow_fields,shadow_map,brdf,film,lut_sampler,
        asset_tags,sampler_tags,material_tags,scene_tags);
    if (step.light.computed!=1u || step.light.issues!=0u) { r.issues=step.light.issues|32u; return r; }
    // seed9439 must come from the original %6674/%9341 environment producer.
    // This candidate intentionally provides no authored finished-RGB seed constructor.
    if (seed9439.computed!=1u || seed9439.issues!=0u) { r.issues=seed9439.issues|32u; return r; }
    if (!qcm_af43_finite3(seed9439.specular) || !qcm_af43_finite3(seed9439.diffuse)) { r.issues=4u; return r; }
    if (step.accumulation_path==0u) {
        // Original %9881..9886 skipped-light phi: direct copy, not +0.
        r.specular9881=seed9439.specular; r.diffuse9884=seed9439.diffuse;
    } else {
        // Original %9828..9830 and %9822..9824 operand order.
        r.specular9881=step.light.specular_delta+seed9439.specular;
        r.diffuse9884=step.light.diffuse_delta+seed9439.diffuse;
    }
    if (!qcm_af43_finite3(r.specular9881) || !qcm_af43_finite3(r.diffuse9884)) { r.issues=4u; return r; }
    r.shadow_min9880=step.shadow_min9880; r.computed=1u; return r;
}

qcm_af43_FirstStep qcm_af43_first_light_step(qcm_af43_ProcessedMaterial m, qcm_af43_ViewFrame vf, float3 negative_view, qcm_af43_FirstLightFields light, uint r8_y_reload, qcm_af43_SpectralResult prior9445, qcm_af43_ShadowFields shadow_fields, Texture2DArray<float4> shadow_map, Texture2D<float4> brdf, Texture2D<float4> film, SamplerState lut_sampler, uint3 asset_tags, uint3 sampler_tags, uint3 material_tags, uint3 scene_tags) {
    qcm_af43_FirstLightResult r = qcm_af43_FirstLightResult_make(((float3)(0.0)),((float3)(0.0)),0u,0u);
    uint gate = qcm_af43_gate(material_tags,1u)|qcm_af43_gate(scene_tags,1u);
    if (gate!=0u) { r.issues=gate; return qcm_af43_FirstStep_make(r,0u,0.0); }
    if (!qcm_af43_finite(light.radius82_w)) { r.issues=4u; return qcm_af43_FirstStep_make(r,0u,0.0); }
    // Original skipped-light phi contributes no new deltas; incoming carry survives.
    if (light.radius82_w < -1.0 || (r8_y_reload&262144u)!=0u) {
        r.computed=1u; return qcm_af43_FirstStep_make(r,0u,0.0);
    }
    if (m.computed!=1u || m.issues!=0u) { r.issues=m.issues|32u; return qcm_af43_FirstStep_make(r,0u,0.0); }
    if (prior9445.computed!=1u || prior9445.issues!=0u) { r.issues=prior9445.issues|32u; return qcm_af43_FirstStep_make(r,0u,0.0); }
    if (m.aa6153.computed!=1u || m.aa6153.issues!=0u) { r.issues=m.aa6153.issues|32u; return qcm_af43_FirstStep_make(r,0u,0.0); }
    bool mono = (m.class_word3649&1u)!=0u;
    precise float radiance_luma = dot(light.radiance83,float3(asfloat(0x3e59b3d0u), asfloat(0x3f371759u), asfloat(0x3d93dd98u)));
    precise float3 radiance_selected = select(mono, float3(light.alternate84_xy.x, radiance_luma, light.alternate84_xy.y), light.radiance83);
    precise float3 radiance9471 = light.gain30_x*radiance_selected;
    precise float3 f0 = m.f0_6391; // The upstream class select %6391 executed once before prior LUT.
    precise float modifier9482 = select(light.mode85_x==2u, 1.0, light.modifier85_z);
    qcm_af43_ShadowResult shadow9518 = qcm_af43_first_shadow(light.radius82_w,shadow_fields.screen_xy,
        shadow_fields.sample_index107,shadow_fields.mode122_x,shadow_fields.downsample2_9_y,
        shadow_fields.tile_word9502,shadow_fields.tile_tags,shadow_map,shadow_fields.texture_tags);
    if (shadow9518.computed!=1u || shadow9518.issues!=0u) { r.issues=shadow9518.issues; return qcm_af43_FirstStep_make(r,0u,0.0); }
    precise float shadow_min = min(shadow9518.rgb.x,min(shadow9518.rgb.y,shadow9518.rgb.z));
    if (shadow_min<asfloat(0x38800000u)) { r.computed=1u; return qcm_af43_FirstStep_make(r,0u,0.0); }
    precise float modified9525 = modifier9482*m.aa6153.value;
    qcm_af43_LightGeometry geometry = qcm_af43_first_geometry(vf,m.normal5417,negative_view,light.direction82,m.scalar5421);
    if (geometry.computed!=1u || geometry.issues!=0u) { r.issues=geometry.issues; return qcm_af43_FirstStep_make(r,0u,0.0); }
    qcm_af43_WordScalar diffuse = qcm_af43_first_diffuse(geometry,m.normal5417,light.direction82,
        modified9525,m.extra5424,m.coat4849);
    if (diffuse.computed!=1u || diffuse.issues!=0u) { r.issues=diffuse.issues; return qcm_af43_FirstStep_make(r,0u,0.0); }
    qcm_af43_WordScalar corrected = qcm_af43_first_corrected(geometry,m.normal5417,negative_view,
        light.direction82,light.radius82_w,light.cone84_w);
    if (corrected.computed!=1u || corrected.issues!=0u) { r.issues=corrected.issues; return qcm_af43_FirstStep_make(r,0u,0.0); }
    qcm_af43_WordScalar body = qcm_af43_first_body(geometry,corrected,modified9525,light.scalar84_z,
        m.lobe6111,light.scene724_x);
    if (body.computed!=1u || body.issues!=0u) { r.issues=body.issues; return qcm_af43_FirstStep_make(r,0u,0.0); }
    qcm_af43_DirectSpectral spectral = qcm_af43_first_spectral(geometry,f0,m.thin5422,modified9525,
        brdf,film,lut_sampler,asset_tags,sampler_tags);
    if (spectral.computed!=1u || spectral.issues!=0u) { r.issues=spectral.issues; return qcm_af43_FirstStep_make(r,0u,0.0); }
    return qcm_af43_FirstStep_make(qcm_af43_side_first_response(m.coefficient2429,m.relative2421,m.rho5423,
        geometry.half_view,body.value,spectral.half_fresnel,f0,prior9445.energy_gain,
        diffuse.value,geometry.projected,radiance9471,shadow9518.rgb,
        spectral.ndl_fresnel,m.coverage3545),1u,shadow_min);
}

// Only an actual original local-light producer can construct this endpoint.
// No UI field, preview GGX result or first-light-only alias may supply it.

qcm_af43_AfterLocalLights qcm_af43_AfterLocalLights_make(float3 specular10959, float3 diffuse10962, uint computed, uint issues) { qcm_af43_AfterLocalLights result_struct = {specular10959, diffuse10962, computed, issues}; return result_struct; }

qcm_af43_OriginalDualOutput qcm_af43_OriginalDualOutput_make(float4 target0, float4 target1, uint computed, uint issues) { qcm_af43_OriginalDualOutput result_struct = {target0, target1, computed, issues}; return result_struct; }
qcm_af43_OriginalDualOutput qcm_af43_output_nonmono(qcm_af43_AfterLocalLights after_local, float3 diffuse5414, float instance4_gain10966, uint class3649, float scalar2436, qcm_af43_MediumPayload medium, uint r8_z_reload11060, uint3 material_tags, uint3 scene_tags) {
    qcm_af43_OriginalDualOutput r = qcm_af43_OriginalDualOutput_make(((float4)(0.0)),((float4)(0.0)),0u,0u);
    uint gate = qcm_af43_gate(material_tags,1u)|qcm_af43_gate(scene_tags,1u);
    if (gate!=0u) { r.issues=gate; return r; }
    // The original mono branch uses additional carry3552..3554/2571/scene23..25;
    // this leaf does not substitute defaults for it.
    if ((class3649&1u)!=0u) { r.issues=64u; return r; }
    if (after_local.computed!=1u || after_local.issues!=0u) { r.issues=after_local.issues|32u; return r; }
    if (medium.computed!=1u || medium.issues!=0u) { r.issues=medium.issues|32u; return r; }
    if (medium.derived128!=0u && medium.derived128!=128u) { r.issues=8u; return r; }
    if (!qcm_af43_finite3(after_local.specular10959) || !qcm_af43_finite3(after_local.diffuse10962)
        || !qcm_af43_finite3(diffuse5414) || !qcm_af43_finite(instance4_gain10966)
        || !qcm_af43_finite(scalar2436)) { r.issues=4u; return r; }
    precise float v10967 = instance4_gain10966*after_local.diffuse10962.x;
    precise float v10968 = instance4_gain10966*after_local.diffuse10962.y;
    precise float v10969 = instance4_gain10966*after_local.diffuse10962.z;
    precise float v10970 = instance4_gain10966*after_local.specular10959.y;
    precise float v10971 = instance4_gain10966*after_local.specular10959.z;
    if (any(diffuse5414<((float3)(0.0)))) { r.issues=8u; return r; }
    precise float v10972 = sqrt(diffuse5414.x); precise float v10973 = sqrt(diffuse5414.y); precise float v10974 = sqrt(diffuse5414.z);
    precise float v10975 = v10967*v10972; precise float v10976 = v10968*v10973; precise float v10977 = v10974*v10969;
    precise float v11031 = after_local.specular10959.x*instance4_gain10966;
    if (!qcm_af43_finite(v10967) || !qcm_af43_finite(v10968) || !qcm_af43_finite(v10969)
        || !qcm_af43_finite(v10970) || !qcm_af43_finite(v10971) || !qcm_af43_finite(v10972)
        || !qcm_af43_finite(v10973) || !qcm_af43_finite(v10974) || !qcm_af43_finite(v10975)
        || !qcm_af43_finite(v10976) || !qcm_af43_finite(v10977) || !qcm_af43_finite(v11031)) { r.issues=4u; return r; }
    precise float v11034 = min(v10975,32255.0); precise float v11035 = min(v10976,32255.0); precise float v11036 = min(v10977,32255.0);
    precise float v11037 = min(v11031,32255.0); precise float v11038 = min(v10970,32255.0); precise float v11039 = min(v10971,32255.0);
    uint v11041 = medium.derived128|(class3649&128u);
    precise float v11051 = v11037; precise float v11052 = v11038; precise float v11053 = v11039;
    if (v11041==0u) {
        precise float v11044 = v11034*v10972; precise float v11045 = v11035*v10973; precise float v11046 = v11036*v10974;
        v11051=v11037+v11044; v11052=v11038+v11045; v11053=v11039+v11046;
        if (!qcm_af43_finite(v11044) || !qcm_af43_finite(v11045) || !qcm_af43_finite(v11046)) { r.issues=4u; return r; }
    }
    bool v6360 = scalar2436>=1.0;
    precise float v11056 = select(v6360, 0.0, v11034); precise float v11057 = select(v6360, 0.0, v11035); precise float v11058 = select(v6360, 0.0, v11036);
    bool v11062 = (r8_z_reload11060&8192u)!=0u;
    precise float v11063 = select(v11062, 0.0, v11051); precise float v11064 = select(v11062, 0.0, v11052); precise float v11065 = select(v11062, 0.0, v11053);
    if (!qcm_af43_finite(v11051) || !qcm_af43_finite(v11052) || !qcm_af43_finite(v11053)) { r.issues=4u; return r; }
    // Native storeOutput signatures 0 and 1 both use alpha0. This return does not
    // allocate/commit either MRT, or the earlier u6/u7 array UAVs.
    r.target0=float4(v11063, v11064, v11065, 0.0);
    r.target1=float4(v11056, v11057, v11058, 0.0); r.computed=1u; return r;
}