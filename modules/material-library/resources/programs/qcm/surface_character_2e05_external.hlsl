// File validation comes from the provider; texture residency/mip mapping
// comes from the renderer. Neither is an authored qualification parameter.
uint3 character_file_gate(bool ready) {
    uint value = select(ready, 1u, 0u);
    return uint3(value, value, 2u);
}
// Own PS2e05 Texture2D t2/s8 implicit UV95/96 sample and pre-overlay RGB
// formula. Group3 is an independent authored RGB field, not original source194.
// Its extent/mip/filter policy and irradiance/exposure words are preview inputs.
SurfaceLitAttributes character_2e05_legacy_material(Surface s) {
    // This UV is the ordinary original TEXCOORD0 semantic endpoint, not the
    // separate file/instance layer UV989/990. Actual sampling precedes rejection.
    precise float3 sample_rgb = engine_preparation_external_rgb.Sample(engine_preparation_external_sampler,s.uv).rgb;
    qcm_Character2e05Local local = qcm_character_2e05_local(params.flags,params.luminance_word);
    qcm_CharacterNormal normal_frame = qcm_CharacterNormal_make(((float3)(0.0)),0u,qcm_character_MISSING);
    if (local.computed==1u && local.issues==0u) {
        normal_frame = qcm_character_normal_frame(s.raw_world_normal,s.world_tangent.xyz,
            s.world_tangent.w,s.front_facing,params.prefix_y,local.normal_xy);
    }
    qcm_CharacterContribution contribution = qcm_character_2e05_contribution(sample_rgb,
        params.prefix_rgb,params.authored_scene30_x,params.authored_scene4_x,params.flags);
    SurfaceLitAttributes a = surface_lit_defaults(s);
    a.material_valid = all(character_file_gate(engine_source_record_validated())==uint3(1u, 1u, 2u))
        && all(params.authored_input_gate==uint3(1u, 1u, 1u))
        && (params.authored_sampler_policy<=1u) && s.sample_index_available
        && qcm_character_finite2(s.uv)
        && qcm_character_finite3(params.authored_rgb_base)
        && qcm_character_finite3(params.authored_rgb_dx)
        && qcm_character_finite3(params.authored_rgb_dy)
        // Bounded producer input domain prevents hidden nonfinite arithmetic
        // before the declared UNORM encoding. This is preview input validation.
        && all(params.authored_rgb_base>=((float3)(0.0))) && all(params.authored_rgb_base<=((float3)(1.0)))
        && all(abs(params.authored_rgb_dx)<=((float3)(1.0)))
        && all(abs(params.authored_rgb_dy)<=((float3)(1.0)))
        && local.computed==1u && local.issues==0u
        && normal_frame.computed==1u && normal_frame.issues==0u
        && contribution.computed==1u && contribution.issues==0u;
    if (a.material_valid) {
        a.albedo = local.layer_rgb;
        // Own luminance scalar is an explicitly labelled preview S mapping;
        // its complete native consumers/overlays have not been recovered.
        a.reflectance = local.luminance_scalar;
        a.smoothness = local.smoothness_g;
        a.normal = normal_frame.value;
        // Presentation of the proved pre-overlay RGB term as preview additive
        // radiance; this is not a claim that the original term was E or Target0.
        a.emissive = contribution.value;
    }
    a.occlusion = 1.0;
    a.opacity = 1.0;
    a.coverage = 1.0;
    a.transmittance = ((float3)(0.0));
    return a;
}

// Profile1 is own first-surface/prefix-sentinel material output at F3783.
// Following active field/global/wet/lighting/RT consumers remain unapplied.
SurfaceLitAttributes evaluate_material(Surface s) {
    if (params.source_surface_profile==0u) { return character_2e05_legacy_material(s); }
    SurfaceLitAttributes a = surface_lit_defaults(s);
    a.material_valid=false;
    if (params.source_surface_profile!=1u
        || !all(character_file_gate(engine_source_record_validated())==uint3(1u, 1u, 2u))
        || !all(character_file_gate(engine_weight_has_source_mip(0u) && engine_side_has_source_mip(0u) && engine_prefix_mask_has_source_mip(0u))==uint3(1u, 1u, 2u))
        || !all(params.authored_input_gate==uint3(1u, 1u, 1u))
        || !all(params.source_fold_runtime_gate==uint3(1u, 1u, 1u))
        || !all(params.source_t24_gate==uint3(1u, 1u, 1u))
        || !all(params.source_instance_gate==uint3(1u, 1u, 1u))
        || !all(params.source_geometry_gate==uint3(1u, 1u, 1u))
        || !all(params.source_sampler_gate==uint3(1u, 1u, 1u))
        || !all(params.source_descriptor_gate==uint3(1u, 1u, 1u))
        || params.authored_sampler_policy>1u || !s.sample_index_available) { return a; }
    // Uniform exact selected first-layer branch. Original implicit C/N samples
    // are inactive by the file bits; R81 and auxiliary R78 are both required.
    uint flags = params.source_r85.x;
    uint exec = params.source_r85.y;
    if ((exec&8192u)==0u || (exec&(512u|64u|256u|4194304u|33554432u|67108864u))!=0u
        || (flags&(128u|256u|2097152u|536870912u|1073741824u))!=0u
        || (flags&16384u)==0u || (flags&(32768u|65536u|131072u|262144u))!=0u
        || params.source_select165>1u) { return a; }
    // F438..505 original t24 row pair/instance selection precedes first layer.
    qcm_Character2e05Selected selected = qcm_character_2e05_select_instance(params.source_select165,
        params.source_instance_words158,params.source_t24_words184,
        params.source_index164,params.source_t24_words175,
        params.source_t24_gate,params.source_instance_gate);
    if (selected.computed!=1u || selected.issues!=0u) { return a; }
    // F815..817 first: R81 at original UV0. COLOR.x is an explicitly qualified
    // engine preview geometry endpoint, not evidence of the original native VS.
    precise float r81 = sample_weight(s.uv).r;
    precise float product463 = r81*s.color.x;
    precise float previous408 = 0.0;
    precise float weight494 = select(previous408>=1.0, 0.0, product463);
    bool first417 = true;
    bool select499 = first417 || ((flags&268435456u)==0u);
    precise float weight500 = select(select499, weight494, 0.0);
    qcm_Character2e05Prelude prelude = qcm_character_2e05_prelude(params.source_r88.x,params.source_r85.w,
        params.source_layer_instance.x,params.source_layer_instance.y);
    if (prelude.issues!=0u) { return a; }
    qcm_Character2e05UvPlan plan = qcm_character_2e05_uv_plan(flags,exec,params.source_r85.z,prelude.offset566,
        params.source_r86.x,params.source_r89.w,params.source_r89.z,params.source_r88.w,
        params.source_r95.x,params.source_r89.y,params.source_r91.x);
    if (plan.computed!=1u || plan.issues!=0u) { return a; }
    qcm_Character2e05UvRequest uv = qcm_character_2e05_uv_request(plan,s.uv,params.source_scene504_w);
    // F1421 slot0 true directly1121, so no R74 layer-mask sample.
    precise float weight1122 = weight500;
    bool select1124 = first417 || weight1122>=asfloat(0x3b808081u);
    // F1610..1728 mandatory coefficients, including unused active selections.
    qcm_Character2e05Coefficients coefficients = qcm_character_2e05_coefficients(params.source_r88.y,params.source_r88.x,
        params.source_r88.z,params.source_r88.w,params.source_r86.z,
        params.source_r89.x,params.source_r89.y,params.source_r86.w,
        params.source_r87.w,params.source_r90.w,params.source_r87.x,params.source_r93.y);
    if (coefficients.issues!=0u) { return a; }
    qcm_Character2e05SurfaceLocal local = qcm_character_2e05_surface_local(flags,coefficients.luma1177);
    // F2090 must execute despite the inactive side channels and zero weight.
    precise float3 side = sample_side(uv.value).rgb;
    qcm_Character2e05First first = qcm_character_2e05_first(flags,exec,local.layer_rgb,
        local.luma1473,local.luma1477,side,coefficients);
    // F2590 R5 is independently required before t2; request actual Native R5.
    precise float prefix_mask = sample_prefix_mask(s.uv).r;
    qcm_Character2e05PrefixScalars prefix = qcm_character_2e05_prefix_scalars(params.source_r8,params.source_r36,
        params.source_scene23_reads.x,params.source_scene23_reads.y,
        params.source_t24_scalars176,prefix_mask,first.weight1835);
    // F2656 t2 uses ORIGINAL UV95/96, never the animated layer request uv989.
    precise float3 t2 = engine_preparation_external_rgb.Sample(engine_preparation_external_sampler,s.uv).rgb;
    qcm_CharacterContribution contribution = qcm_character_2e05_contribution(t2,params.prefix_rgb,
        params.authored_scene30_x,params.authored_scene4_x,flags);
    qcm_Character2e05PostSample post = qcm_Character2e05PostSample_make(((float3)(0.0)),((float3)(0.0)),0u,qcm_character_MISSING);
    if (contribution.computed==1u && contribution.issues==0u) {
        post=qcm_character_2e05_post_sample(t2,contribution.value,selected.words189,
            selected.skip196,params.source_t24_gate,params.source_r77.w,character_file_gate(engine_source_record_validated()));
    }
    // F2742..2782 actual two length domains. Engine N/T/Tw are explicit
    // preview frame endpoints. Original VS skinning/space remains unverified.
    qcm_CharacterNormal normal_frame = qcm_CharacterNormal_make(((float3)(0.0)),0u,qcm_character_MISSING);
    if (first.computed==1u && first.issues==0u) {
        normal_frame=qcm_character_normal_frame(s.raw_world_normal,s.world_tangent.xyz,
            s.world_tangent.w,s.front_facing,params.prefix_y,first.normal1827);
    }
    // F2789..2853 still execute mandatory camera/scene comparisons before
    // selected source166 sentinel skips spatial prefix. Not selected154.
    bool camera2115 = params.source_camera5_x!=0.0;
    bool scene2118 = params.source_scene248_z!=0u;
    bool combined2119 = camera2115 && scene2118;
    bool selected2120 = params.source_selected166!=65535u;
    bool original2152 = true; // actual raw R8 bit30 clear
    bool combined2154 = combined2119 || original2152;
    bool spatial2158 = selected2120 && combined2154;
    // Last implicit sample has completed: now varying failures may be read.
    if (spatial2158 || !qcm_character_finite(params.source_camera5_x)
        || first.computed!=1u || first.issues!=0u || normal_frame.computed!=1u
        || normal_frame.issues!=0u || post.computed!=1u || post.issues!=0u
        || prefix.issues!=0u) { return a; }
    qcm_Character2e05Material material = qcm_character_2e05_material(post.instance_sample2048,
        first.mfp1829,first.g1836,params.source_r8.x);
    a.material_valid=qcm_character_finite2(s.uv) && uv.issues==0u
        && qcm_character_finite(r81) && qcm_character_finite(s.color.x)
        && qcm_character_finite(product463) && qcm_character_finite(weight494)
        && qcm_character_finite(weight500) && qcm_character_finite(weight1122) && select1124
        && local.computed==1u && local.issues==0u
        && material.computed==1u && material.issues==0u
        && qcm_character_finite3(params.authored_rgb_base)
        && qcm_character_finite3(params.authored_rgb_dx) && qcm_character_finite3(params.authored_rgb_dy)
        && all(params.authored_rgb_base>=((float3)(0.0))) && all(params.authored_rgb_base<=((float3)(1.0)))
        && all(abs(params.authored_rgb_dx)<=((float3)(1.0))) && all(abs(params.authored_rgb_dy)<=((float3)(1.0)));
    if (a.material_valid) {
        a.albedo=material.diffuse2971;
        a.reflectance=asfloat(0x3d11e05fu); // original selected S2951
        a.source_f0=material.f02980;
        a.source_surface=true;
        a.smoothness=material.g2983;
        a.normal=normal_frame.value;
        a.source_mfp=material.mfp3005;
        a.source_colour1832=first.colour1832;
        a.source_contribution2065=post.contribution2065;
        a.source_prefix=float3(prefix.value1980, prefix.remainder1981, prefix.selector1990);
    }
    // This is a material property cut, not original radiance or a MRT result.
    // Neither of the two independent optical RGB terms is additive emission.
    a.emissive=((float3)(0.0));
    a.occlusion=1.0;
    a.opacity=1.0;
    a.coverage=1.0;
    a.transmittance=((float3)(0.0));
    return a;
}
