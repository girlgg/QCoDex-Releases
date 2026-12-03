// requires: qcm_af43_original_first_light, qcm_af43_original_prior_environment, qcm_af43_uv
// Complete value records and forward-used function declarations.

qcm_af43_PriorAO qcm_af43_prior_ao_unbuffered(float mode42_y, uint2 screen_xy, float3 face_normal6114, float v6155, uint3 runtime_tags);
qcm_af43_PriorRadiance qcm_af43_prior_radiance_unbuffered(qcm_af43_ProcessedMaterial m, qcm_af43_PriorBase base, qcm_af43_SpectralResult spectral, qcm_af43_PriorPolicy p);
qcm_af43_PriorSeed qcm_af43_prior_environment_unbuffered(uint r8_z_reload, qcm_af43_ProcessedMaterial m, qcm_af43_PriorAAPair aa, float3 cd5414, float3 emissive3538, float3 face_normal6114, qcm_af43_ViewFrame vf, qcm_af43_PriorInterpolants interpolants, qcm_af43_PriorBaseScene base_scene, qcm_af43_PriorPolicy policy, qcm_af43_PriorEntity entity, qcm_af43_PriorSeedScene seed_scene, Texture2D<float4> brdf, Texture2D<float4> film, SamplerState lut_sampler, uint3 runtime_tags, uint3 lut_assets, uint3 sampler_tags);
qcm_af43_ShadowResult qcm_af43_first_shadow_unbuffered(float light_w82);
qcm_af43_FirstStep qcm_af43_first_light_unbuffered(qcm_af43_ProcessedMaterial m, qcm_af43_ViewFrame vf, float3 negative_view, qcm_af43_FirstLightFields light, uint r8_y_reload, qcm_af43_SpectralResult prior9445, Texture2D<float4> brdf, Texture2D<float4> film, SamplerState lut_sampler, uint3 asset_tags, uint3 sampler_tags, uint3 material_tags, uint3 scene_tags);
qcm_af43_FirstAccumulated qcm_af43_first_accumulate_unbuffered(qcm_af43_OriginalAccumulator seed9439, qcm_af43_ProcessedMaterial m, qcm_af43_ViewFrame vf, float3 negative_view, qcm_af43_FirstLightFields light, uint r8_y_reload, qcm_af43_SpectralResult prior9445, Texture2D<float4> brdf, Texture2D<float4> film, SamplerState lut_sampler, uint3 asset_tags, uint3 sampler_tags, uint3 material_tags, uint3 scene_tags);
qcm_af43_AfterLocalLights qcm_af43_no_local_lights(qcm_af43_FirstAccumulated first, uint scene71_x, uint3 scene_tags);
// UNAPPLIED bounded source material caller helpers. No finished-seed input.
// Dependencies: original first-light/prior modules, Side and UV.

qcm_af43_PriorAO qcm_af43_prior_ao_unbuffered(float mode42_y, uint2 screen_xy, float3 face_normal6114, float v6155, uint3 runtime_tags) {
    qcm_af43_PriorAO r = qcm_af43_PriorAO_make(1.0,((float4)(0.0)),((float3)(0.0)),0u,0u);
    r.issues=qcm_af43_gate(runtime_tags,1u);
    if (r.issues!=0u) { return r; }
    if (!qcm_af43_finite(mode42_y) || !qcm_af43_finite3(face_normal6114)) {r.issues=4u;return r;}
    uint2 xy = screen_xy>>((uint2)(1u));
    uint layer = (screen_xy.x&1u)|((screen_xy.y<<1u)&2u);
    // Original mode<1 leaves scalar1/components0/additional0; other branches need real screen resources.
    if (!(mode42_y<1.0)) {r.issues=64u;return r;}
    if (!qcm_af43_finite(r.scalar6231) || !qcm_af43_prior_finite4(r.components6232)
        || !qcm_af43_finite3(r.additional6264)) {r.issues=4u;return r;}
    r.computed=1u;return r;
}

qcm_af43_PriorRadiance qcm_af43_prior_radiance_unbuffered(qcm_af43_ProcessedMaterial m, qcm_af43_PriorBase base, qcm_af43_SpectralResult spectral, qcm_af43_PriorPolicy p) {
    qcm_af43_PriorRadiance r = qcm_af43_PriorRadiance_make(((float3)(0.0)),0.0,0.0,0u,0u);
    r.issues=qcm_af43_gate(p.source_tags,1u); if (r.issues!=0u) {return r;}
    if (m.computed!=1u || m.issues!=0u || base.computed!=1u || base.issues!=0u
        || spectral.computed!=1u || spectral.issues!=0u) {
        r.issues=m.issues|base.issues|spectral.issues|32u;return r;
    }
    if (!qcm_af43_finite(p.scene235_y) || !qcm_af43_finite2(p.scene383_zw)
        || !qcm_af43_prior_finite4(p.scene384)) {r.issues=4u;return r;}
    precise float v6741 = max(spectral.rgb.y,spectral.rgb.z); precise float v6742 = max(spectral.rgb.x,v6741);
    precise float v6743 = 1.0-v6742; r.complement6743=v6743;
    bool v6756 = false;
    if (p.scene235_y<1.0) {
        v6756=(m.class_word3649&64u)==0u || (p.scene234_x&1024u)!=0u;
    }
    // Preserve the earlier load even though the closed branch does not later select its value.
    // First-load predicate is preserved; reject a needed resource, never skip its actual sample.
    if (v6756) {r.issues=64u;return r;}
    bool v6778 = (m.class_word3649&64u)==0u;
    precise float v6779 = v6742*m.aa6153.value; precise float v6780 = v6779+m.aa6153.value;
    precise float v6786 = select(v6778, p.scene384.z, p.scene384.x);
    precise float v6787 = select(v6778, p.scene384.w, p.scene384.y);
    precise float v6791 = v6786*m.aa6153.value; precise float v6792 = v6791+v6787; precise float v6793 = clamp(v6792,0.0,1.0);
    precise float v6794 = p.scene383_zw.x*v6780; precise float v6795 = v6794+p.scene383_zw.y;
    precise float v6796 = clamp(v6795,0.0,1.0);
    if (!qcm_af43_finite(v6742) || !qcm_af43_finite(v6779) || !qcm_af43_finite(v6780)
        || !qcm_af43_finite(v6791) || !qcm_af43_finite(v6792)
        || !qcm_af43_finite(v6794) || !qcm_af43_finite(v6795)) {r.issues=4u;return r;}
    // Source computes the %6793 class admission predicates before testing %6796.
    if (v6793<1.0) {
        uint v6799 = (m.class_word3649>>2u)&7u; uint v6800 = v6799&3u;
        bool v6801 = v6800!=1u; bool v6802 = v6799!=2u; bool v6803 = v6801&&v6802;
    }
    r.bound6796=v6796;
    if (v6796<1.0) {r.issues=64u;return r;}
    // %9142/%9143/%9144 predecessor %6805: exactly %6693/%6692/%6690.
    r.rgb9142=base.reflected6693; r.computed=1u;return r;
}

qcm_af43_PriorSeed qcm_af43_prior_environment_unbuffered(uint r8_z_reload, qcm_af43_ProcessedMaterial m, qcm_af43_PriorAAPair aa, float3 cd5414, float3 emissive3538, float3 face_normal6114, qcm_af43_ViewFrame vf, qcm_af43_PriorInterpolants interpolants, qcm_af43_PriorBaseScene base_scene, qcm_af43_PriorPolicy policy, qcm_af43_PriorEntity entity, qcm_af43_PriorSeedScene seed_scene, Texture2D<float4> brdf, Texture2D<float4> film, SamplerState lut_sampler, uint3 runtime_tags, uint3 lut_assets, uint3 sampler_tags) {
    qcm_af43_PriorSeed r = qcm_af43_PriorSeed_make(qcm_af43_OriginalAccumulator_make(((float3)(0.0)),((float3)(0.0)),0u,0u),
        qcm_af43_SpectralResult_make(((float3)(0.0)),0.0,0u,0u),0u,0u);
    // %239 is produced from its own interpolant before the AO texture loads.
    qcm_af43_PriorSelfvis selfvis = qcm_af43_prior_selfvis(interpolants);
    if (selfvis.computed!=1u || selfvis.issues!=0u) {r.issues=selfvis.issues|32u;return r;}
    // Original %6154/%6155 is produced once and transported into both AO/base consumers.
    precise float v6154 = dot(face_normal6114,((float3)(0.0))); precise float v6155 = v6154+2.0;
    if (!qcm_af43_finite(v6155)) {r.issues=4u;return r;}
    // %6230/%6263/%6674 execute before the original raw bit20 branch.
    qcm_af43_PriorAO ao = qcm_af43_prior_ao_unbuffered(base_scene.mode42_y,policy.screen6376,face_normal6114,v6155,
        runtime_tags);
    if (ao.computed!=1u || ao.issues!=0u) {r.issues=ao.issues|32u;return r;}
    qcm_af43_PriorBase base = qcm_af43_prior_base(m,vf,cd5414,face_normal6114,v6155,interpolants,selfvis,ao,base_scene);
    if (base.computed!=1u || base.issues!=0u) {r.issues=base.issues|32u;return r;}
    if (!qcm_af43_finite3(emissive3538) || !qcm_af43_finite(m.coverage3545)) {r.issues=4u;return r;}
    // %6682..6684 precede the branch even when the non-skipped predecessor is selected.
    precise float3 emission6682 = m.coverage3545*emissive3538;
    if (!qcm_af43_finite3(emission6682)) {r.issues=4u;return r;}
    if ((r8_z_reload&1048576u)!=0u) {
        // Exact %6674 phi, not an authored zero replacement for the active bit20clear route.
        r.seed9439=qcm_af43_OriginalAccumulator_make(emission6682,((float3)(0.0)),1u,0u);
        r.spectral9445=qcm_af43_SpectralResult_make(((float3)(0.0)),0.0,1u,0u);
        r.computed=1u;return r;
    }
    qcm_af43_SpectralResult spectral = qcm_af43_prior_lut_energy(r8_z_reload,vf,m.f0_6391,m.aa6153,m.thin5422,
        brdf,film,lut_sampler,lut_assets,sampler_tags);
    if (spectral.computed!=1u || spectral.issues!=0u) {r.issues=spectral.issues|32u;return r;}
    qcm_af43_PriorRadiance radiance = qcm_af43_prior_radiance_unbuffered(m,base,spectral,policy);
    if (radiance.computed!=1u || radiance.issues!=0u) {r.issues=radiance.issues|32u;return r;}
    return qcm_af43_prior_seed_finish(m,cd5414,emissive3538,face_normal6114,vf,aa,
        base,radiance,spectral,entity,seed_scene);
}

qcm_af43_ShadowResult qcm_af43_first_shadow_unbuffered(float light_w82) {
    qcm_af43_ShadowResult r = qcm_af43_ShadowResult_make(((float3)(0.0)),0u,0u);
    if (!qcm_af43_finite(light_w82)) {r.issues=4u;return r;}
    // Original radius<0 predecessor: no tile or shadow texture load.
    if (light_w82<0.0) {r.rgb=((float3)(1.0));r.computed=1u;return r;}
    r.issues=64u;return r;
}

qcm_af43_FirstStep qcm_af43_first_light_unbuffered(qcm_af43_ProcessedMaterial m, qcm_af43_ViewFrame vf, float3 negative_view, qcm_af43_FirstLightFields light, uint r8_y_reload, qcm_af43_SpectralResult prior9445, Texture2D<float4> brdf, Texture2D<float4> film, SamplerState lut_sampler, uint3 asset_tags, uint3 sampler_tags, uint3 material_tags, uint3 scene_tags) {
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
    qcm_af43_ShadowResult shadow9518 = qcm_af43_first_shadow_unbuffered(light.radius82_w);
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

qcm_af43_FirstAccumulated qcm_af43_first_accumulate_unbuffered(qcm_af43_OriginalAccumulator seed9439, qcm_af43_ProcessedMaterial m, qcm_af43_ViewFrame vf, float3 negative_view, qcm_af43_FirstLightFields light, uint r8_y_reload, qcm_af43_SpectralResult prior9445, Texture2D<float4> brdf, Texture2D<float4> film, SamplerState lut_sampler, uint3 asset_tags, uint3 sampler_tags, uint3 material_tags, uint3 scene_tags) {
    qcm_af43_FirstAccumulated r = qcm_af43_FirstAccumulated_make(((float3)(0.0)),((float3)(0.0)),0.0,0u,0u);
    // Callee executes exactly once, with all unchanged original arguments.
    // The source branch selector is local state, not a diagnostic or UI input.
    qcm_af43_FirstStep step = qcm_af43_first_light_unbuffered(m,vf,negative_view,light,r8_y_reload,
        prior9445,brdf,film,lut_sampler,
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

// Original PS A11456..11459 -> A12649..12654: scene71.x==0 copies first carry.
// A nonzero cluster count is not replaced by a zero terminal or an arbitrary cap.
qcm_af43_AfterLocalLights qcm_af43_no_local_lights(qcm_af43_FirstAccumulated first, uint scene71_x, uint3 scene_tags) {
    qcm_af43_AfterLocalLights r = qcm_af43_AfterLocalLights_make(((float3)(0.0)),((float3)(0.0)),0u,0u);
    r.issues=qcm_af43_gate(scene_tags,1u);if (r.issues!=0u) {return r;}
    if (first.computed!=1u || first.issues!=0u) {r.issues=first.issues|32u;return r;}
    if (scene71_x!=0u) {r.issues=64u;return r;}
    r.specular10959=first.specular9881;r.diffuse10962=first.diffuse9884;
    r.computed=1u;return r;
}