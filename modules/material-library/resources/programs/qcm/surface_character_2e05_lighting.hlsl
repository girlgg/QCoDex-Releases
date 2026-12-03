// Actual view queries remain independent of authored metadata.
uint3 character_2e05_droplet_shape() { uint w,h,levels; weather_droplets_texture.GetDimensions(0u,w,h,levels); return uint3(w,h,levels); }
uint3 character_2e05_rivulet_shape() { uint w,h,levels; weather_rivulets_texture.GetDimensions(0u,w,h,levels); return uint3(w,h,levels); }
uint3 character_2e05_noise_shape() { uint w,h,layers,levels; source_noise_texture.GetDimensions(0u,w,h,layers,levels); return uint3(w,h,levels); }
uint3 character_2e05_class_shape() { uint w,h,samples; engine_preparation_character_class.GetDimensions(w,h,samples); return uint3(w,h,samples); }
uint3 character_2e05_height_shape() { uint w,h,layers,levels; engine_preparation_character_height.GetDimensions(0u,w,h,layers,levels); return uint3(w,h,levels); }
uint3 character_2e05_scatter_shape() { uint w,h,levels; engine_preparation_character_scatter.GetDimensions(0u,w,h,levels); return uint3(w,h,levels); }
uint3 character_2e05_absorb_shape() { uint w,h,levels; engine_preparation_character_absorb.GetDimensions(0u,w,h,levels); return uint3(w,h,levels); }
uint3 lighting_reference_shape(Texture2D<float4> source_texture) { uint w,h,levels; source_texture.GetDimensions(0u,w,h,levels); return uint3(w,h,levels); }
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
    precise float3 sample_rgb = engine_preparation_external_rgb.Sample(engine_preparation_external_sampler, s.uv).rgb;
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
SurfaceLitAttributes character_2e05_first_material(Surface s) {
    if (params.source_surface_profile==0u) { return character_2e05_legacy_material(s); }
    SurfaceLitAttributes a = surface_lit_defaults(s);
    a.material_valid=false;
    if (params.source_surface_profile!=2u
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
    precise float3 t2 = engine_preparation_external_rgb.Sample(engine_preparation_external_sampler, s.uv).rgb;
    qcm_CharacterContribution contribution = qcm_character_2e05_contribution(t2,params.prefix_rgb,
        params.authored_scene30_x,params.authored_scene4_x,flags);
    qcm_Character2e05PostSample post = qcm_Character2e05PostSample_make(((float3)(0.0)),((float3)(0.0)),0u,qcm_character_MISSING);
    if (contribution.computed==1u && contribution.issues==0u) {
        post=qcm_character_2e05_post_sample(t2,contribution.value,selected.words189,
            selected.skip196,params.source_t24_gate,params.source_r77.w,character_file_gate(engine_source_record_validated()));
    }
    // F2742..2782 actual two length domains. Engine N/T/Tw are explicit
    // preview frame endpoints. Original VS skinning/space remains unverified.
    qcm_Character2e05WeatherNormal normal_frame = qcm_Character2e05WeatherNormal_make(((float3)(0.0)),((float3)(0.0)),((float3)(0.0)),((float3)(0.0)),0u,qcm_character_MISSING);
    if (first.computed==1u && first.issues==0u) {
        normal_frame=qcm_character_2e05_weather_normal_frame(s.raw_world_normal,s.world_tangent.xyz,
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
    qcm_Character2e05WetMaterial material = qcm_character_2e05_material_for_wet(post.instance_sample2048,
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
        a.source_world_n198=normal_frame.signed_n198;
        a.source_world_t2083=normal_frame.t2083;
        a.source_world_b2086=normal_frame.b2086;
        a.source_mfp=material.mfp3005;
        a.source_colour1832=first.colour1832;
        a.source_first=first;
        a.source_weight2952=first.weight1835;
        a.source_contribution2065=post.contribution2065;
        a.source_instance2942=post.instance_sample2048;
        a.source_difference2962=material.difference2962;
        a.source_wet_aux=float4(first.visibility1837, first.film1838, first.amount1840, first.extra1841);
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

qcm_Character2e05Wet character_2e05_weather_material(float3 cd4241, float3 f04244, float3 normal4247, float g4253, float4 first_aux, float s2951, float difference2962, float coverage3137, float3 negative380, float3 object_normal4262, float3 world3144, uint prefix40_w4277, uint2 raw104_words, float3 camera6_third, float3 scene624, float scene649_x, uint scene619_x, uint3 gate, float3 object_position4259, float3 object_t61, float3 object_b285, float3 world_n198, float3 world_t2083, float3 world_b2086, float noise342) {
    qcm_Character2e05Wet r = qcm_Character2e05Wet_make(cd4241,f04244,normal4247,g4253,
        first_aux.x,first_aux.y,first_aux.z,first_aux.w,0u,0u,0u);
    // Original 4270 false skips every branch-only wet input/read.
    if (!qcm_character_finite(coverage3137)) { return qcm_character_2e05_wet_failure(qcm_character_NONFINITE); }
    if (!qcm_character_finite3(cd4241) || !qcm_character_finite3(f04244)
        || !qcm_character_finite3(normal4247) || !qcm_character_finite(g4253)
        || !qcm_character_finite4(first_aux)) {
        return qcm_character_2e05_wet_failure(qcm_character_NONFINITE);
    }
    if (coverage3137==0.0) { r.computed=1u; return r; }
    uint qualification = qcm_character_2e05_frame_gate(gate);
    if (qualification!=0u) { return qcm_character_2e05_wet_failure(qualification); }
    if (!qcm_character_finite(s2951) || !qcm_character_finite(difference2962)
        || !qcm_character_finite3(negative380)
        || !qcm_character_finite3(object_normal4262) || !qcm_character_finite3(world3144)) {
        return qcm_character_2e05_wet_failure(qcm_character_NONFINITE);
    }
    precise float dot4272 = dot(negative380,normal4247);
    precise float remainder4273 = 1.0-coverage3137;
    precise float dot4274 = dot(object_normal4262,float3(0.0, 0.0, 1.0));
    precise float orientation4275 = clamp(dot4274,0.0,1.0);
    uint shifted4278 = prefix40_w4277>>3u;
    uint class4279 = shifted4278&15u;
    precise float scaled4280 = difference2962*10.0;
    precise float sat4281 = clamp(scaled4280,0.0,1.0);
    precise float twice4282 = sat4281*2.0;
    precise float three4283 = 3.0-twice4282;
    precise float square4284 = sat4281*sat4281;
    precise float product4285 = square4284*three4283;
    precise float remainder4286 = 1.0-product4285;
    precise float strength4290 = asfloat(raw104_words.y);
    if (!qcm_character_finite4(float4(dot4272, remainder4273, dot4274, orientation4275))
        || !qcm_character_finite4(float4(scaled4280, sat4281, twice4282, three4283))
        || !qcm_character_finite4(float4(square4284, product4285, remainder4286, strength4290))) {
        return qcm_character_2e05_wet_failure(qcm_character_NONFINITE);
    }
    precise float strength4315 = strength4290;
    if (strength4290<0.0) {
        precise float input4294 = asfloat(raw104_words.x);
        if (!qcm_character_finite(input4294)) { return qcm_character_2e05_wet_failure(qcm_character_NONFINITE); }
        precise float selected4303 = input4294;
        if (input4294<0.0) {
            // 0..15 minus1 is original signed nsw -1..14; compare as unsigned.
            int minus4297 = int(class4279)-1;
            bool greater4298 = asuint(minus4297)>9u;
            bool equal4299 = class4279==11u;
            bool combined4300 = equal4299 || greater4298;
            selected4303=select(combined4300, 0.0, 1.0);
        }
        precise float one4304 = 1.0-g4253;
        precise float product4305 = selected4303*one4304;
        precise float sum4306 = product4305+g4253;
        precise float one4307 = 1.0-sum4306;
        precise float film4308 = one4307*first_aux.y;
        precise float bias4309 = asfloat(0x3f19999au)-sum4306;
        precise float difference4310 = bias4309-film4308;
        precise float scaled4311 = difference4310*asfloat(0x40555555u);
        precise float sat4312 = clamp(scaled4311,0.0,1.0);
        precise float product4313 = sat4312*remainder4286;
        if (!qcm_character_finite4(float4(selected4303, one4304, product4305, sum4306))
            || !qcm_character_finite4(float4(one4307, film4308, bias4309, difference4310))
            || !qcm_character_finite3(float3(scaled4311, sat4312, product4313))) {
            return qcm_character_2e05_wet_failure(qcm_character_NONFINITE);
        }
        strength4315=product4313;
    }
    if (!qcm_character_finite3(camera6_third) || !qcm_character_finite(scene624.x)
        || !qcm_character_finite(scene649_x)) { return qcm_character_2e05_wet_failure(qcm_character_NONFINITE); }
    precise float3 camera_difference4320 = world3144-camera6_third;
    precise float square4323 = camera_difference4320.x*camera_difference4320.x;
    precise float square4324 = camera_difference4320.y*camera_difference4320.y;
    precise float sum4325 = square4323+square4324;
    precise float square4326 = camera_difference4320.z*camera_difference4320.z;
    precise float sum4327 = sum4325+square4326;
    if (!qcm_character_finite3(camera_difference4320)
        || !qcm_character_finite4(float4(square4323, square4324, sum4325, square4326))
        || !qcm_character_finite(sum4327)) { return qcm_character_2e05_wet_failure(qcm_character_NONFINITE); }
    if (sum4327<0.0) { return qcm_character_2e05_wet_failure(qcm_character_DOMAIN); }
    precise float distance4328 = sqrt(sum4327);
    if (!qcm_character_finite(distance4328)) { return qcm_character_2e05_wet_failure(qcm_character_NONFINITE); }
    precise float fade4339 = 0.0;
    if (!(distance4328>scene624.x)) {
        if (!qcm_character_finite2(scene624.yz)) { return qcm_character_2e05_wet_failure(qcm_character_NONFINITE); }
        precise float mad4335 = mad(distance4328,scene624.y,scene624.z);
        precise float sat4336 = clamp(mad4335,0.0,1.0);
        precise float difference4337 = 1.0-sat4336;
        if (!qcm_character_finite3(float3(mad4335, sat4336, difference4337))) {
            return qcm_character_2e05_wet_failure(qcm_character_NONFINITE);
        }
        fade4339=difference4337;
    }
    // No-global phi4269=3137, but retain the actual original max operands.
    precise float maximum4340 = max(coverage3137,coverage3137);
    precise float maximum4341 = max(maximum4340,0.0);
    if (!qcm_character_finite(maximum4340) || !qcm_character_finite(maximum4341)) {
        return qcm_character_2e05_wet_failure(qcm_character_NONFINITE);
    }
    precise float blend4683 = 0.0;
    precise float3 normal4680 = object_normal4262;
    if (distance4328<scene649_x) {
        uint bits4348 = scene619_x&6u;
        precise float active4350 = select(bits4348!=0u, 1.0, 0.0);
        bool condition4351 = s2951>asfloat(0x3dcccccdu);
        bool condition4352 = strength4315<0.75;
        bool combined4353 = condition4351 || condition4352;
        precise float selected4354 = select(combined4353, 1.0, 0.0);
        precise float product4355 = selected4354*remainder4273;
        precise float product4356 = product4355*active4350;
        precise float product4357 = maximum4341*asfloat(0x409fffffu);
        precise float difference4358 = product4357+asfloat(0xbfffffffu);
        precise float sat4359 = clamp(difference4358,0.0,1.0);
        precise float minimum4360 = min(product4356,sat4359);
        if (!qcm_character_finite4(float4(product4355, product4356, product4357, difference4358))
            || !qcm_character_finite2(float2(sat4359, minimum4360))) {
            return qcm_character_2e05_wet_failure(qcm_character_NONFINITE);
        }
        precise float actual4674 = 0.0;
        if (minimum4360>0.0) {
            if (!all(character_file_gate(engine_weather_droplets_has_source_mip(0u) && engine_weather_droplets_has_source_mip_chain() && engine_weather_rivulets_has_source_mip(0u) && engine_weather_rivulets_has_source_mip_chain())==uint3(1u, 1u, 2u))
                || !all(params.source_weather_sampler_gate==uint3(1u, 1u, 1u))) {
                return qcm_character_2e05_wet_failure(qcm_character_MISSING);
            }
            qcm_Character2e05WeatherProjection projection = qcm_character_2e05_weather_projection(object_position4259,
                object_normal4262,noise342,params.source_weather_scene621,params.source_weather_gate);
            qcm_Character2e05DropletPlan droplet_plan = qcm_character_2e05_droplet_plan(projection,scene619_x,
                params.source_weather_scene649_y);
            if (droplet_plan.computed!=1u || droplet_plan.issues!=0u) {
                return qcm_character_2e05_wet_failure(droplet_plan.issues|qcm_character_MISSING);
            }
            precise float4 sample4429 = ((float4)(0.0)); // unconsumed inactive carrier
            if (droplet_plan.required!=0u) {
                if (any(character_2e05_droplet_shape().xy!=((uint2)(512u)))
                    || character_2e05_droplet_shape().z!=2u) {
                    return qcm_character_2e05_wet_failure(qcm_character_DOMAIN);
                }
                // Original T49/t63 then s9; exact source plan UV/zero-sign gradient.
                sample4429=weather_droplets_texture.SampleGrad(weather_droplets_sampler, droplet_plan.uv, droplet_plan.gradient, droplet_plan.gradient);
            }
            qcm_Character2e05WeatherLobe droplet = qcm_character_2e05_droplet_finish(projection,droplet_plan,sample4429,
                object_normal4262,maximum4341,params.source_weather_scene646_zw);
            if (droplet.computed!=1u || droplet.issues!=0u) {
                return qcm_character_2e05_wet_failure(droplet.issues|qcm_character_MISSING);
            }
            qcm_Character2e05StreamPlan stream_plan = qcm_character_2e05_stream_plan(projection,scene619_x,orientation4275);
            if (stream_plan.computed!=1u || stream_plan.issues!=0u) {
                return qcm_character_2e05_wet_failure(stream_plan.issues|qcm_character_MISSING);
            }
            precise float3 sample4502 = ((float3)(0.0)); // original inactive phi never consumes a sample
            if (stream_plan.required!=0u) {
                if (any(character_2e05_rivulet_shape().xy!=((uint2)(512u)))
                    || character_2e05_rivulet_shape().z!=10u) {
                    return qcm_character_2e05_wet_failure(qcm_character_DOMAIN);
                }
                // Original T50/t64, the SAME actual s9 descriptor binding.
                sample4502=weather_rivulets_texture.SampleGrad(weather_droplets_sampler, stream_plan.uv, stream_plan.gradient, stream_plan.gradient).rgb;
            }
            qcm_Character2e05WeatherLobe stream = qcm_character_2e05_stream_finish(projection,stream_plan,sample4502,
                object_normal4262,object_position4259.z,strength4315,
                params.source_weather_scene647_z,params.source_weather_scene647_y_reload);
            qcm_Character2e05Weather result = qcm_character_2e05_weather_finish(droplet,stream,minimum4360,
                params.source_weather_scene651_zw,object_normal4262,object_t61,object_b285,
                world_n198,world_t2083,world_b2086);
            if (result.computed!=1u || result.issues!=0u) {
                return qcm_character_2e05_wet_failure(result.issues|qcm_character_MISSING);
            }
            actual4674=result.blend4601;
            normal4680=result.world4668;
            r.weather_requested4361=1u;
        }
        // Original4674 phi/4678 FMax, including zero-minimum false edge.
        precise float maximum4678 = max(0.0,actual4674);
        if (!qcm_character_finite(maximum4678)) {
            return qcm_character_2e05_wet_failure(qcm_character_NONFINITE);
        }
        blend4683=maximum4678;
    }
    // SSA4673/4679 phis transport actual source weather blend/world N when executed.
    // The following arithmetic still executes; no positive-coverage early skip.
    precise float scaled4684 = blend4683*asfloat(0x42a9ffffu);
    precise float offset4685 = scaled4684+asfloat(0xbeaaaaaau);
    precise float sat4686 = clamp(offset4685,0.0,1.0);
    precise float maximum4687 = max(maximum4341,sat4686);
    precise float3 scaled4688 = cd4241*asfloat(0x3f515c31u);
    // Original first computes RGB scale4688..90, then complete R4691..93,
    // G4694..96, B4697..99 chains, before the three Saturate4700..02 calls.
    precise float red4691 = scaled4688.x+asfloat(0x3e40efddu);
    precise float red4692 = red4691*cd4241.x;
    precise float red4693 = red4692+asfloat(0x3c887301u);
    precise float green4694 = scaled4688.y+asfloat(0x3e40efddu);
    precise float green4695 = green4694*cd4241.y;
    precise float green4696 = green4695+asfloat(0x3c887301u);
    precise float blue4697 = scaled4688.z+asfloat(0x3e40efddu);
    precise float blue4698 = blue4697*cd4241.z;
    precise float blue4699 = blue4698+asfloat(0x3c887301u);
    precise float3 offset4691 = float3(red4691, green4694, blue4697);
    precise float3 product4692 = float3(red4692, green4695, blue4698);
    precise float3 offset4693 = float3(red4693, green4696, blue4699);
    precise float3 saturated4700 = clamp(offset4693,((float3)(0.0)),((float3)(1.0)));
    precise float3 difference4703 = saturated4700-cd4241;
    precise float strength4706 = maximum4687*strength4315;
    precise float3 product4707 = difference4703*strength4706;
    precise float3 cd4710 = product4707+cd4241;
    if (!qcm_character_finite4(float4(scaled4684, offset4685, sat4686, maximum4687))
        || !qcm_character_finite3(scaled4688) || !qcm_character_finite3(offset4691)
        || !qcm_character_finite3(product4692) || !qcm_character_finite3(offset4693)
        || !qcm_character_finite3(saturated4700) || !qcm_character_finite3(difference4703)
        || !qcm_character_finite(strength4706) || !qcm_character_finite3(product4707)
        || !qcm_character_finite3(cd4710)) { return qcm_character_2e05_wet_failure(qcm_character_NONFINITE); }
    r.cd4818=cd4710;
    if (fade4339==0.0 || coverage3137==1.0) { r.computed=1u; return r; }
    precise float sat4717 = clamp(maximum4687,0.0,1.0);
    qcm_Character2e05WetWord red4726 = qcm_character_2e05_wet_root_word(f04244.x);
    qcm_Character2e05WetWord green4735 = qcm_character_2e05_wet_root_word(f04244.y);
    qcm_Character2e05WetWord blue4744 = qcm_character_2e05_wet_root_word(f04244.z);
    if ((red4726.issues|green4735.issues|blue4744.issues)!=0u) {
        return qcm_character_2e05_wet_failure(red4726.issues|green4735.issues|blue4744.issues);
    }
    qcm_Character2e05WetWord red4751 = qcm_character_2e05_wet_ratio_word(red4726.value);
    qcm_Character2e05WetWord green4758 = qcm_character_2e05_wet_ratio_word(green4735.value);
    qcm_Character2e05WetWord blue4765 = qcm_character_2e05_wet_ratio_word(blue4744.value);
    if ((red4751.issues|green4758.issues|blue4765.issues)!=0u) {
        return qcm_character_2e05_wet_failure(red4751.issues|green4758.issues|blue4765.issues);
    }
    precise float3 square4751 = float3(red4751.value, green4758.value, blue4765.value);
    precise float3 floor4766 = max(((float3)(asfloat(0x3ccccccdu))),square4751);
    precise float one4769 = 1.0-dot4272;
    precise float sum4770 = one4769+remainder4286;
    precise float sat4771 = clamp(sum4770,0.0,1.0);
    precise float product4772 = remainder4273*-0.5;
    precise float product4773 = product4772*strength4315;
    precise float product4774 = product4773*fade4339;
    precise float product4775 = product4774*sat4717;
    precise float sum4776 = product4775+1.0;
    precise float difference4777 = g4253+-1.0;
    precise float product4778 = sum4776*difference4777;
    precise float sum4779 = product4778+1.0;
    precise float3 difference4780 = floor4766-f04244;
    precise float3 product4783 = difference4780*blend4683;
    precise float3 f04786 = product4783+f04244;
    precise float3 difference4789 = normal4680-normal4247;
    precise float3 product4792 = blend4683*difference4789;
    precise float3 normal4795 = product4792+normal4247;
    precise float product4798 = sat4771*blend4683;
    precise float sat4799 = clamp(sum4779,0.0,1.0);
    precise float difference4800 = 1.0-sat4799;
    precise float product4801 = product4798*difference4800;
    precise float g4802 = product4801+sat4799;
    precise float difference4803 = 1.0-first_aux.x;
    precise float product4804 = blend4683*difference4803;
    precise float visibility4805 = product4804+first_aux.x;
    precise float product4806 = blend4683*first_aux.y;
    precise float film4807 = first_aux.y-product4806;
    precise float product4808 = blend4683*first_aux.z;
    precise float amount4809 = first_aux.z-product4808;
    precise float product4810 = blend4683*first_aux.w;
    precise float extra4811 = first_aux.w-product4810;
    if (!qcm_character_finite3(square4751) || !qcm_character_finite3(floor4766)
        || !qcm_character_finite4(float4(one4769, sum4770, sat4771, product4772))
        || !qcm_character_finite4(float4(product4773, product4774, product4775, sum4776))
        || !qcm_character_finite3(float3(difference4777, product4778, sum4779))
        || !qcm_character_finite3(difference4780) || !qcm_character_finite3(product4783)
        || !qcm_character_finite3(f04786) || !qcm_character_finite3(difference4789)
        || !qcm_character_finite3(product4792) || !qcm_character_finite3(normal4795)
        || !qcm_character_finite4(float4(product4798, sat4799, difference4800, product4801))
        || !qcm_character_finite4(float4(g4802, difference4803, product4804, visibility4805))
        || !qcm_character_finite4(float4(product4806, film4807, product4808, amount4809))
        || !qcm_character_finite2(float2(product4810, extra4811))) {
        return qcm_character_2e05_wet_failure(qcm_character_NONFINITE);
    }
    precise float length4812 = dot(normal4795,normal4795);
    if (!qcm_character_finite(length4812)) { return qcm_character_2e05_wet_failure(qcm_character_NONFINITE); }
    if (length4812<=0.0) { return qcm_character_2e05_wet_failure(qcm_character_DOMAIN); }
    precise float reciprocal4813 = rsqrt(length4812);
    precise float3 normalized4814 = reciprocal4813*normal4795;
    if (!qcm_character_finite(reciprocal4813) || !qcm_character_finite3(normalized4814)) {
        return qcm_character_2e05_wet_failure(qcm_character_NONFINITE);
    }
    r.f04821=f04786; r.normal4824=normalized4814; r.g4827=g4802;
    r.visibility4828=visibility4805; r.film4829=film4807;
    r.amount4830=amount4809; r.extra4831=extra4811; r.computed=1u; return r;
}


// Profile2 extends the own F3783 cut through the actual class/field graph.
// No original global/remap loop, active weather kernel, lighting or RT is claimed.
SurfaceLitAttributes character_2e05_frame_packet(Surface s) {
    // Original ten coarse producers are moved before ANY varying failure path,
    // including the called first-surface function and its implicit samples.
    precise float3 object_x3147 = ddx_coarse(s.model_position);
    precise float3 object_y3150 = ddy_coarse(s.model_position);
    precise float2 uv_y3153 = ddy_coarse(s.uv);
    precise float2 uv_x3155 = ddx_coarse(s.uv);
    precise float2 minimum3157 = min(uv_x3155,uv_y3153);
    SurfaceLitAttributes failure = surface_lit_defaults(s);
    failure.material_valid=false;
    if (params.source_surface_profile!=2u || !s.sample_index_available
        || !s.mesh_normal_available || !s.mesh_tangent_available
        || !all(params.source_frame_gate==uint3(1u, 1u, 1u))
        || !all(params.source_environment_gate==uint3(1u, 1u, 1u))
        || !all(character_file_gate(engine_source_noise_has_source_mip(0u) && engine_source_noise_has_source_mip_chain())==uint3(1u, 1u, 2u))
        || !all(params.source_noise_coordinate_gate==uint3(1u, 1u, 1u))
        || frame.light_count.y==0u) {
        return failure;
    }
    // Surface mesh vectors/model position are center preview endpoints. This
    // availability test does not certify the original VS or sample interpolation.
    qcm_Character2e05Screen screen = qcm_character_2e05_screen(
        float3(s.fragment_position.xy, s.fragment_position.w),params.source_camera9_x,
        params.source_camera8_zw,params.source_scene134,params.source_scene135,
        params.source_scene136,params.source_frame_gate);
    qcm_Character2e05ObjectBasis object_basis = qcm_character_2e05_object_basis(s.mesh_normal,s.mesh_tangent,
        select(s.front_facing, 1.0, -1.0),params.source_geometry_gate);
    qcm_Character2e05BaseClass base_class = qcm_character_2e05_base_class(params.source_camera5_x,
        params.source_texcoord6_x85,params.source_frame_gate);
    qcm_Character2e05SceneClass scene_class_plan = qcm_character_2e05_scene_class_plan(params.source_scene24_first,
        params.source_frame_gate);
    // Optional t81/space2 is an independently authored actual texture and s6
    // SamplerState policy. It never aliases the file R81 weight image or class RT.
    qcm_Character2e05SceneClass scene_class = scene_class_plan;
    if (scene_class_plan.requests_t81!=0u) {
        if (!all(params.source_scene_class_sampler_gate==uint3(1u, 1u, 1u))) {
            return failure;
        }
        if (screen.computed==1u && screen.issues==0u) {
            precise float scene_r304 = engine_preparation_character_scene_class.SampleLevel(engine_preparation_character_scene_nearest, screen.screen238, 0.0).r;
            scene_class=qcm_character_2e05_scene_class_finish(scene_class_plan,scene_r304,
                params.source_scene348_x);
        }
    }
    // This service writes the ACTUAL created view shape. It is not a provider
    // expectation constant or the defective backend NumLayers builtin result.
    uint4 noise_view = engine_source_noise_view_info();
    if (any(character_2e05_noise_shape().xy!=noise_view.xy)
        || any(noise_view!=uint4(128u, 128u, 64u, 1u))) {
        return failure;
    }
    float noise[4] = {0.0, 0.0, 0.0, 0.0};
    uint noise_issues = screen.issues;
    if (screen.computed!=1u) { noise_issues=noise_issues|qcm_character_MISSING; }
    // Original loop count4. Four real t35 Loads, each once with its own request.
    // An unsafe request fails before loading rather than consuming a zero packet.
    for (uint source316 = 0u;source316<4u;source316=source316+1u) {
        if (screen.computed==1u && screen.issues==0u) {
            qcm_Character2e05NoiseRequest request = qcm_character_2e05_noise_request(screen.scaled118,source316,
                params.source_scene39_z,params.source_noise_coordinate_gate);
            if (request.computed==1u && request.issues==0u) {
                precise float actual335 = load_source_noise(request.coordinate328,int(request.layer333),0).r;
                noise[source316]=actual335;
                if (!qcm_character_finite(actual335)) { noise_issues=noise_issues|qcm_character_NONFINITE; }
            } else { noise_issues=noise_issues|request.issues|qcm_character_MISSING; }
        }
    }
    // The selected original global sentinel skips its early t82/t83/t84 request.
    // This selector is source157 low16; it is NOT selected166/source156 low16.
    if (params.source_selected167!=65535u) { return failure; }
    // F663..664 flags join, then F707..714 independent negative-view producer.
    uint derived340 = 0u;
    if (base_class.computed==1u && base_class.issues==0u
        && scene_class.computed==1u && scene_class.issues==0u) {
        derived340=scene_class.classification313|base_class.flags294;
    }
    qcm_Character2e05View view = qcm_Character2e05View_make(((float3)(0.0)),0u,qcm_character_MISSING);
    if (screen.computed==1u && screen.issues==0u) {
        view=qcm_character_2e05_view(screen.position268,params.source_frame_gate);
    }
    // The called first source still performs exactly the original four implicit
    // requests in their order. Its failures are never consumed as source values.
    SurfaceLitAttributes a = character_2e05_first_material(s);
    // All original implicit requests have now executed, so varying errors may
    // reject the material. No failed screen/request packet became a zero UV.
    if (!a.material_valid || noise_issues!=0u || scene_class.computed!=1u || scene_class.issues!=0u || object_basis.computed!=1u
        || object_basis.issues!=0u || base_class.computed!=1u || base_class.issues!=0u
        || view.computed!=1u || view.issues!=0u) { return failure; }
    qcm_Character2e05PreField pre_field = qcm_character_2e05_pre_field(a.albedo,a.source_mfp,
        a.source_instance2942.x,params.source_r8.x,scene_class.classification313,
        params.source_scene24_second,
        params.source_frame_gate);
    if (pre_field.computed!=1u || pre_field.issues!=0u) { return failure; }
    uint2 actual_grid = character_2e05_class_shape().xy;
    uint actual_samples = character_2e05_class_shape().z;
    uint4 class_view = engine_preparation_character_class_view_info();
    if (any(actual_grid!=class_view.xy) || actual_samples!=4u
        || actual_samples!=engine_preparation_extent.grid.z) { return failure; }
    qcm_Character2e05MsRequest request = qcm_character_2e05_ms_request(params.source_frame_word3031,
        screen.scaled118,s.sample_index,uint3(actual_grid, actual_samples),
        params.source_environment_gate);
    if (request.computed!=1u || request.issues!=0u) { return failure; }
    precise float class_r3040 = 0.0; // inactive carrier; not consumed by inactive original phi
    if (request.required!=0u) {
        class_r3040=engine_preparation_character_class.Load(request.coordinate3037, int(request.sample108)).r;
    }
    qcm_Character2e05Class class_result = qcm_character_2e05_class_result(request,class_r3040,derived340);
    qcm_Character2e05FieldPlan field_plan = qcm_character_2e05_field_plan(params.source_frame_word3031,
        screen.position268,params.source_camera6_first,params.source_scene484,
        class_result,params.source_environment_gate);
    if (field_plan.computed!=1u || field_plan.issues!=0u) { return failure; }
    precise float height_r3088 = 0.0;
    precise float3 scatter3100 = ((float3)(0.0));
    precise float3 absorb3104 = ((float3)(0.0));
    if (field_plan.requests_height!=0u) {
        uint4 height_view = engine_preparation_character_height_view_info();
        if (any(character_2e05_height_shape().xy!=height_view.xy)
            || height_view.z!=1u || height_view.w!=1u) { return failure; }
        height_r3088=engine_preparation_character_height.SampleLevel(engine_preparation_character_nearest, float3(field_plan.uv3085, 0), 0.0).r;
    }
    // All channels from height except R are originally unused. Actual height
    // scale/add/sub executes once and BEFORE the t68/t69 sample requests.
    qcm_Character2e05Height height = qcm_character_2e05_height(field_plan,height_r3088,
        params.source_scene473_zw,params.source_scene196_z);
    if (height.computed!=1u || height.issues!=0u) { return failure; }
    if (height.positive!=0u) {
            uint4 scatter_view = engine_preparation_character_scatter_view_info();
            uint4 absorb_view = engine_preparation_character_absorb_view_info();
            if (any(character_2e05_scatter_shape().xy!=scatter_view.xy)
                || any(character_2e05_absorb_shape().xy!=absorb_view.xy)
                || scatter_view.w!=1u || absorb_view.w!=1u) { return failure; }
            // Original t68 THEN t69, independent RGB textures even identical inputs.
            scatter3100=engine_preparation_character_scatter.SampleLevel(engine_preparation_character_nearest, field_plan.uv3085, 0.0).rgb;
            absorb3104=engine_preparation_character_absorb.SampleLevel(engine_preparation_character_nearest, field_plan.uv3085, 0.0).rgb;
        }
    qcm_Character2e05Field field = qcm_character_2e05_field_result(field_plan,height,scatter3100,absorb3104);
    qcm_Character2e05CameraFinish camera = qcm_character_2e05_camera_finish(screen.position268,
        params.source_camera6_second,params.source_frame_gate);
    // All mandatory field/half and second-camera computations precede this
    // exact global/wet cut. No free coverage input or forced inactive branch.
    if (field.computed!=1u || field.issues!=0u || camera.computed!=1u || camera.issues!=0u
        || !qcm_character_finite3(object_x3147) || !qcm_character_finite3(object_y3150)
        || !qcm_character_finite2(uv_y3153) || !qcm_character_finite2(uv_x3155)
        || !qcm_character_finite2(minimum3157)) { return failure; }
    // Original no-global phi4269=field3137. Wet-only inputs remain branch-only.
    // This helper preserves positive coverage and every executed consumer; an
    // actual weather request fails precisely at the original SSA4361 boundary.
    qcm_Character2e05Wet wet = qcm_character_2e05_wet_failure(qcm_character_UNSUPPORTED);
    if (params.source_weather_profile==0u) {
        wet=qcm_character_2e05_wet_no_global(pre_field.diffuse3023,a.source_f0,
            a.normal,a.smoothness,a.source_wet_aux,a.reflectance,a.source_difference2962,
            field.coverage3137,view.negative380,object_basis.normal273,camera.world3144,
            params.source_wet_prefix40_w,params.source_wet_raw104_words,
            params.source_wet_camera6_third,params.source_wet_scene624,
            params.source_wet_scene649_x,params.source_wet_scene619_x,params.source_wet_gate);
    } else if (params.source_weather_profile==1u) {
        wet=character_2e05_weather_material(pre_field.diffuse3023,a.source_f0,
            a.normal,a.smoothness,a.source_wet_aux,a.reflectance,a.source_difference2962,
            field.coverage3137,view.negative380,object_basis.normal273,camera.world3144,
            params.source_wet_prefix40_w,params.source_wet_raw104_words,
            params.source_wet_camera6_third,params.source_wet_scene624,
            params.source_wet_scene649_x,params.source_wet_scene619_x,params.source_wet_gate,
            s.model_position,s.mesh_tangent.xyz,object_basis.bitangent285,
            a.source_world_n198,a.source_world_t2083,a.source_world_b2086,noise[0]);
    }
    if (wet.computed!=1u || wet.issues!=0u) { return failure; }
    a.source_wet=wet;
    a.albedo=wet.cd4818;
    a.source_f0=wet.f04821;
    a.normal=wet.normal4824;
    a.smoothness=wet.g4827;
    a.source_wet_aux=float4(wet.visibility4828, wet.film4829, wet.amount4830, wet.extra4831);
    a.source_mfp=pre_field.mfp3027;
    a.source_class=class_result.derived3056;
    a.source_field_words=uint2(field.packed3138, field.packed3139);
    a.source_field_coverage=field.coverage3137;
    a.source_position268=screen.position268;
    a.source_world3144=camera.world3144;
    a.source_negative_view380=view.negative380;
    a.source_noise335=float4(noise[0], noise[1], noise[2], noise[3]);
    a.source_object_normal273=object_basis.normal273;
    a.source_object_bitangent285=object_basis.bitangent285;
    // Original no-global wet4818..4831 are material fields, not emission/RT.
    // WORLD-normal carrier uses the declared engine preview geometry cut; actual
    // raw OBJECT normal is independent. Original lighting/MRT remain open.
    return a;
}

// Source-order light helper supplied by the explicit evaluate_material caller.
// All arguments carry original semantics; no final incoming RGB or free mark.
// Prefix weather/wet and mandatory derivative producers must have succeeded
// before this function. The caller acquires all required derivatives
// before any varying return/discard (see CALL-CONTRACT).
// Original global/probe/SH producers remain labelled processed-environment cuts.
struct Character2e05LightingInputs {
    qcm_Character2e05RadianceEndpoint ambient6086;
    qcm_Character2e05RadianceEndpoint probe8549;
    qcm_Character2e05RadianceEndpoint contribution2945;
    qcm_Character2e05EnvironmentEntity entity;
    qcm_Character2e05EnvironmentDescriptor descriptor;
    float3 scene196;float4 scene8;float3 scene7;float3 position268;
    float nv_coarse_x;float nv_coarse_y;uint3 environment_gate;
    float3 negative380;float4 scene82;float3 scene83;float4 scene84;
    float scene30_x;float scene85_z;uint scene85_x;uint scene724;
    uint prefix40_y;uint prefix40_z;uint derived3056;float weight2952;
    uint3 main_gate;uint3 sampler3_gate;uint3 native31_gate;uint3 native32_gate;
    float entity10373;uint scene71_x;uint3 terminal_gate;
    qcm_Character2e05Visibility visibility;qcm_Character2e05SpecialPrefix special_prefix;
    qcm_Character2e05SpecialScene special_scene;
};
Character2e05LightingInputs Character2e05LightingInputs_make(qcm_Character2e05RadianceEndpoint ambient6086, qcm_Character2e05RadianceEndpoint probe8549, qcm_Character2e05RadianceEndpoint contribution2945, qcm_Character2e05EnvironmentEntity entity, qcm_Character2e05EnvironmentDescriptor descriptor, float3 scene196, float4 scene8, float3 scene7, float3 position268, float nv_coarse_x, float nv_coarse_y, uint3 environment_gate, float3 negative380, float4 scene82, float3 scene83, float4 scene84, float scene30_x, float scene85_z, uint scene85_x, uint scene724, uint prefix40_y, uint prefix40_z, uint derived3056, float weight2952, uint3 main_gate, uint3 sampler3_gate, uint3 native31_gate, uint3 native32_gate, float entity10373, uint scene71_x, uint3 terminal_gate, qcm_Character2e05Visibility visibility, qcm_Character2e05SpecialPrefix special_prefix, qcm_Character2e05SpecialScene special_scene) { Character2e05LightingInputs result_struct = {ambient6086, probe8549, contribution2945, entity, descriptor, scene196, scene8, scene7, position268, nv_coarse_x, nv_coarse_y, environment_gate, negative380, scene82, scene83, scene84, scene30_x, scene85_z, scene85_x, scene724, prefix40_y, prefix40_z, derived3056, weight2952, main_gate, sampler3_gate, native31_gate, native32_gate, entity10373, scene71_x, terminal_gate, visibility, special_prefix, special_scene}; return result_struct; }
struct Character2e05LightingReference {
    qcm_Character2e05LightingPair environment;
    qcm_Character2e05DirectionalDelta directional;
    qcm_Character2e05LightingPair pair;
    qcm_Character2e05OrdinaryOutput output;
    uint computed;uint issues;
};
Character2e05LightingReference Character2e05LightingReference_make(qcm_Character2e05LightingPair environment, qcm_Character2e05DirectionalDelta directional, qcm_Character2e05LightingPair pair, qcm_Character2e05OrdinaryOutput output, uint computed, uint issues) { Character2e05LightingReference result_struct = {environment, directional, pair, output, computed, issues}; return result_struct; }
Character2e05LightingReference lighting_reference_failure(uint i) {
    Character2e05LightingReference r = (Character2e05LightingReference)0;r.issues=i;return r;
}
qcm_Character2e05LightSample lighting_reference_sample(float4 value, float2 uv, uint source_code, uint context) {
    // Origin2 denotes a real fetch in this preview composition, NOT native-GPU recovery.
    return qcm_Character2e05LightSample_make(value,uv,0.0,source_code,context,1u,1u,2u);
}
bool lighting_reference_gate(uint3 g) {
    return g.x==1u&&g.y==1u&&(g.z==1u||g.z==2u);
}
Character2e05LightingReference lighting_reference(qcm_Character2e05First first, qcm_Character2e05Wet wet, qcm_Character2e05LightPrelude pre, qcm_Character2e05Aux auxiliary, Character2e05LightingInputs x, Texture2D<float4> code31, Texture2D<float4> code32, SamplerState source_s3) {
    if (first.computed!=1u||first.issues!=0u||wet.computed!=1u||wet.issues!=0u
        ||pre.computed!=1u||pre.view_computed!=1u||pre.issues!=0u
        ||auxiliary.computed!=1u||auxiliary.issues!=0u||auxiliary.context!=pre.context) {
        return lighting_reference_failure(first.issues|wet.issues|pre.issues|auxiliary.issues|qcm_character_MISSING);
    }
    qcm_Character2e05EnvironmentPlan environment_plan = qcm_character_2e05_environment_plan(pre,wet,x.prefix40_z);
    if (environment_plan.computed!=1u||environment_plan.issues!=0u) {
        return lighting_reference_failure(environment_plan.issues);
    }
    qcm_Character2e05LightSample environment_ba = (qcm_Character2e05LightSample)0;
    qcm_Character2e05LightSample environment_film = (qcm_Character2e05LightSample)0;
    if (environment_plan.required!=0u) {
        if (!lighting_reference_gate(x.sampler3_gate)||!lighting_reference_gate(x.native31_gate)) {
            return lighting_reference_failure(qcm_character_MISSING);
        }
        if (any(lighting_reference_shape(code31).xy!=((uint2)(64u)))||lighting_reference_shape(code31).z!=1u) {
            return lighting_reference_failure(qcm_character_UNSUPPORTED);
        }
        // Own F7253 first BA fetch; independent of the main BA below.
        precise float4 fetched6105 = code31.SampleLevel(source_s3, environment_plan.ba_uv, 0.0);
        environment_ba=lighting_reference_sample(fetched6105,environment_plan.ba_uv,31u,pre.context);
        if (environment_plan.film_required!=0u) {
            if (!lighting_reference_gate(x.native32_gate)) {return lighting_reference_failure(qcm_character_MISSING);}
            if (any(lighting_reference_shape(code32).xy!=((uint2)(64u)))||lighting_reference_shape(code32).z!=7u) {
                return lighting_reference_failure(qcm_character_UNSUPPORTED);
            }
            // Own F7267 optional Nv film fetch, not the later VH or NL fetch.
            precise float4 fetched6117 = code32.SampleLevel(source_s3, environment_plan.film_uv, 0.0);
            environment_film=lighting_reference_sample(fetched6117,environment_plan.film_uv,32u,pre.context);
        }
    }
    qcm_Character2e05EnvironmentEnergy energy = qcm_character_2e05_environment_energy(environment_plan,pre,environment_ba,environment_film);
    if (energy.computed!=1u||energy.issues!=0u) {return lighting_reference_failure(energy.issues);}
    // Original probe sampling is upstream of this fold. Explicit probe8549 is
    // post-processing, not a replacement formula hidden as a computed result.
    qcm_Character2e05LightingPair environment = (qcm_Character2e05LightingPair)0;
    qcm_character_2e05_environment_fold(first,wet,pre,energy,
        x.ambient6086,x.probe8549,x.contribution2945,x.weight2952,x.entity,x.descriptor,
        x.scene196,x.scene8,x.scene7,x.position268,x.nv_coarse_x,x.nv_coarse_y,x.environment_gate,environment);
    if (environment.computed!=1u||environment.issues!=0u) {return lighting_reference_failure(environment.issues);}
    qcm_Character2e05MainPlan main_plan = (qcm_Character2e05MainPlan)0;
    qcm_character_2e05_main_plan(first,wet,pre,x.negative380,x.scene82,x.scene83,x.scene84,
        x.scene30_x,x.scene85_z,x.scene85_x,x.scene724,x.prefix40_y,x.derived3056,x.main_gate,main_plan);
    if (main_plan.computed!=1u||main_plan.issues!=0u) {return lighting_reference_failure(main_plan.issues);}
    qcm_Character2e05LightSample main_vh = (qcm_Character2e05LightSample)0;
    qcm_Character2e05LightSample main_ba = (qcm_Character2e05LightSample)0;
    qcm_Character2e05LightSample main_nl = (qcm_Character2e05LightSample)0;
    if (main_plan.required!=0u) {
        if (!lighting_reference_gate(x.sampler3_gate)||!lighting_reference_gate(x.native31_gate)) {
            return lighting_reference_failure(qcm_character_MISSING);
        }
        if (any(lighting_reference_shape(code31).xy!=((uint2)(64u)))||lighting_reference_shape(code31).z!=1u) {
            return lighting_reference_failure(qcm_character_UNSUPPORTED);
        }
        if (main_plan.film_required!=0u) {
            if (!lighting_reference_gate(x.native32_gate)) {return lighting_reference_failure(qcm_character_MISSING);}
            if (any(lighting_reference_shape(code32).xy!=((uint2)(64u)))||lighting_reference_shape(code32).z!=7u) {
                return lighting_reference_failure(qcm_character_UNSUPPORTED);
            }
            precise float4 fetched9101 = code32.SampleLevel(source_s3, main_plan.film_vh_uv, 0.0);
            main_vh=lighting_reference_sample(fetched9101,main_plan.film_vh_uv,32u,pre.context);
        }
        precise float4 fetched9131 = code31.SampleLevel(source_s3, main_plan.brdf_uv, 0.0);
        main_ba=lighting_reference_sample(fetched9131,main_plan.brdf_uv,31u,pre.context);
        if (main_plan.film_required!=0u) {
            precise float4 fetched9141 = code32.SampleLevel(source_s3, main_plan.film_nl_uv, 0.0);
            main_nl=lighting_reference_sample(fetched9141,main_plan.film_nl_uv,32u,pre.context);
        }
    }
    qcm_Character2e05DirectionalDelta directional = (qcm_Character2e05DirectionalDelta)0;
    qcm_character_2e05_main_finish(main_plan,first,wet,pre,main_vh,main_ba,main_nl,energy,x.weight2952,directional);
    if (directional.computed!=1u||directional.issues!=0u) {return lighting_reference_failure(directional.issues);}
    qcm_Character2e05LightingPair pair = qcm_character_2e05_lighting_join(environment,directional);
    if (pair.computed!=1u||pair.issues!=0u) {return lighting_reference_failure(pair.issues);}
    qcm_Character2e05OrdinaryOutput output = qcm_character_2e05_terminal_output(pair,wet,first,x.entity10373,x.scene71_x,
        x.derived3056,x.prefix40_z,x.terminal_gate,auxiliary,pre,
        x.visibility,x.special_prefix,x.special_scene);
    if (output.computed!=1u||output.issues!=0u) {return lighting_reference_failure(output.issues);}
    return Character2e05LightingReference_make(environment,directional,pair,output,1u,0u);
}


// Default-off lighting route. All invocations call the frame packet exactly
// once and reconverge in this caller; packet returns do not discard or leave
// this entry. All new derivatives execute before this entry's varying returns.
SurfaceLitAttributes evaluate_material(Surface s) {
    if (params.source_light_profile==0u) { return character_2e05_frame_packet(s); }
    uint context = 1u; // invocation-local packet namespace, not a captured identity
    // Original signature SELFVIS endpoints are independent authored inputs.
    // Run once before the frame entry's original implicit samples; no early discard.
    qcm_Character2e05SelfVisibility selfvis = qcm_character_2e05_self_visibility(params.source_special_selfvis0,
        params.source_special_selfvis1,params.source_special_selfvis3,s.front_facing,context,
        params.source_special_selfvis0_gate,params.source_special_selfvis1_gate,
        params.source_special_selfvis3_gate);
    precise float2 uv_fine_x = ddx_fine(s.uv);precise float2 uv_fine_y = ddy_fine(s.uv);
    precise float3 signed_n198 = s.raw_world_normal*select(s.front_facing, 1.0, -1.0);
    qcm_Character2e05VisibilityGeometry visibility_geometry = qcm_character_2e05_visibility_geometry(signed_n198,context,params.source_geometry_gate);
    qcm_CharacterNormal geometry = visibility_geometry.normal;
    precise float3 geometry_x = ddx_coarse(geometry.value);precise float3 geometry_y = ddy_coarse(geometry.value);
    SurfaceLitAttributes a = character_2e05_frame_packet(s);
    // source_prefix is written only by this same successful first/prefix producer.
    // The zero failed carrier cannot qualify the reconstructed typed view.
    qcm_Character2e05PrefixScalars prefix_view = qcm_Character2e05PrefixScalars_make(a.source_prefix.x,a.source_prefix.y,
        a.source_prefix.z,select(a.material_valid, 0u, qcm_character_MISSING));
    qcm_Character2e05SpecialPrefix special_prefix = qcm_character_2e05_special_first_prefix(a.source_first,prefix_view,
        params.source_special_prefix40_y1911,context,params.source_special_prefix1911_gate);
    qcm_Character2e05LightPrelude rough = qcm_character_2e05_light_roughness(a.source_first,a.source_wet,geometry,
        a.source_position268,params.source_camera9_z,uv_fine_x,uv_fine_y,geometry_x,geometry_y,
        params.source_light_scene726,params.source_light_scene724,context,params.source_light_geometry_gate);
    // Complete original inactive packed-visibility branch, after roughness and before AUX.
    qcm_Character2e05Visibility visibility = qcm_character_2e05_visibility(visibility_geometry,selfvis,
        params.source_special_scene42_y,params.source_special_visibility_gate);
    qcm_Character2e05Aux auxiliary = qcm_character_2e05_aux(a.source_first,a.source_wet,a.source_mfp,a.source_weight2952,
        s.fragment_position.z,params.source_light_camera8_z,params.source_light_scene133_z,
        params.source_light_scene273,context,params.source_light_aux_gate);
    qcm_Character2e05LightPrelude pre = qcm_character_2e05_light_view(rough,a.source_wet,a.source_negative_view380,
        a.source_class,params.source_light_geometry_gate);
    precise float nv_x = ddx_coarse(pre.nv5800);precise float nv_y = ddy_coarse(pre.nv5800);
    // A failed neighbour is not a zero source endpoint. The fine/coarse
    // validity gradients qualify only their observed derivative pairs. They
    // do NOT establish diagonal-lane or whole-quad success.
    // These are private input qualifications, never a diagnostic channel.
    precise float valid_word = select(a.material_valid&&geometry.computed==1u&&geometry.issues==0u
        &&rough.computed==1u&&rough.issues==0u&&pre.computed==1u&&pre.issues==0u
        &&auxiliary.computed==1u&&auxiliary.issues==0u
        // Only the actual resource-derived special CLASS consumes these extra packets.
        // Ordinary arithmetic does not acquire new missing-input obligations.
        &&((a.source_class&1u)==0u||(selfvis.computed==1u&&selfvis.issues==0u
            &&visibility.computed==1u&&visibility.issues==0u
            &&special_prefix.computed==1u&&special_prefix.issues==0u)), 1.0, 0.0);
    precise float valid_x = ddx_fine(valid_word);precise float valid_y = ddy_fine(valid_word);
    precise float valid_cx = ddx_coarse(valid_word);precise float valid_cy = ddy_coarse(valid_word);
    a.material_valid=false;
    if (params.source_light_profile!=1u||valid_word!=1.0||valid_x!=0.0||valid_y!=0.0||valid_cx!=0.0||valid_cy!=0.0
        ||params.source_light_output_select>1u
        ||!all(params.source_light_geometry_gate==uint3(1u, 1u, 1u))
        ||!all(params.source_light_aux_gate==uint3(1u, 1u, 1u))
        ||!all(params.source_light_ambient_gate==uint3(1u, 1u, 1u))
        ||!all(params.source_light_probe_gate==uint3(1u, 1u, 1u))
        ||!all(params.source_light_entity_gate==uint3(1u, 1u, 1u))
        ||!all(params.source_light_descriptor_gate==uint3(1u, 1u, 1u))
        ||!all(params.source_light_environment_gate==uint3(1u, 1u, 1u))
        ||!all(params.source_light_main_gate==uint3(1u, 1u, 1u))
        ||!all(params.source_light_sampler_gate==uint3(1u, 1u, 1u))
        ||!all(params.source_light_terminal_gate==uint3(1u, 1u, 1u))) { return a; }
    // These editable signature/scene snapshots are authored origin1 only.
    // Actual producer origin2 remains a library contract, not an editable UI claim.
    if ((a.source_class&1u)!=0u && (
        !all(params.source_special_selfvis0_gate==uint3(1u, 1u, 1u))
        ||!all(params.source_special_selfvis1_gate==uint3(1u, 1u, 1u))
        ||!all(params.source_special_selfvis3_gate==uint3(1u, 1u, 1u))
        ||!all(params.source_special_visibility_gate==uint3(1u, 1u, 1u))
        ||!all(params.source_special_prefix1911_gate==uint3(1u, 1u, 1u))
        ||!all(params.source_special_scene_gate==uint3(1u, 1u, 1u))
        ||!all(params.source_special_prefix10416_gate==uint3(1u, 1u, 1u)))) { return a; }
    qcm_Character2e05EnvironmentEntity entity = qcm_Character2e05EnvironmentEntity_make(params.source_light_entity_scalars.x,
        params.source_light_entity_scalars.y,params.source_light_entity_scalars.z,
        params.source_light_descriptor_index,params.source_light_entity_tint0,params.source_light_entity_tint1,
        params.source_light_entity_gate,context);
    qcm_Character2e05EnvironmentDescriptor descriptor = qcm_Character2e05EnvironmentDescriptor_make(params.source_light_descriptor_index,
        params.source_light_descriptor_position_radius,params.source_light_descriptor_packed,
        params.source_light_descriptor_gate,context);
    Character2e05LightingInputs x = Character2e05LightingInputs_make(
        qcm_Character2e05RadianceEndpoint_make(params.source_light_ambient6086,params.source_light_ambient_gate,context),
        qcm_Character2e05RadianceEndpoint_make(params.source_light_probe8549,params.source_light_probe_gate,context),
        qcm_Character2e05RadianceEndpoint_make(a.source_contribution2065,uint3(1u, 1u, 2u),context),
        entity,descriptor,params.source_light_scene196,params.source_light_scene8,params.source_light_scene7,
        a.source_position268,nv_x,nv_y,params.source_light_environment_gate,
        a.source_negative_view380,params.source_light_scene82,params.source_light_scene83,
        params.source_light_scene84,params.authored_scene30_x,params.source_light_scene85_z,
        params.source_light_scene85_x,params.source_light_scene724,params.source_light_prefix40_y,
        params.source_light_prefix40_z,a.source_class,a.source_weight2952,
        params.source_light_main_gate,params.source_light_sampler_gate,
        character_file_gate(engine_source_brdf_has_source_mip(0u) && engine_source_brdf_has_source_mip_chain()),character_file_gate(engine_source_film_has_source_mip(0u) && engine_source_film_has_source_mip_chain()),
        params.source_light_entity10373,params.source_light_scene71_x,params.source_light_terminal_gate,
        visibility,special_prefix,qcm_Character2e05SpecialScene_make(
            params.source_special_scene23_yzw,params.source_special_scene24_yzw,
            params.source_special_scene25_y,params.source_special_prefix40_x10416,context,
            params.source_special_scene_gate,params.source_special_prefix10416_gate));
    Character2e05LightingReference light = lighting_reference(a.source_first,a.source_wet,pre,auxiliary,x,
        source_brdf_texture,source_film_texture,source_brdf_sampler);
    if (light.computed!=1u||light.issues!=0u) { return a; }
    a.source_target0=light.output.target0;a.source_target1=light.output.target1;
    a.source_output_select=params.source_light_output_select;a.source_lighting=true;a.material_valid=true;
    return a;
}