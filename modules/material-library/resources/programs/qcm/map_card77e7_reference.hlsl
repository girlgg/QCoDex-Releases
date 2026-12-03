// Exact program IO and complete value records.

bool map_card77e7_policy_valid();
qcm_card77e7_Varyings map_card77e7_vertex(qcm_card77e7_VertexInput input);
SurfaceLitAttributes evaluate_material(Surface s);
uint evaluate_coverage(Surface s);
float3 map_card77e7_shade(Surface s, SurfaceLitAttributes a);
EngineFragmentOutput map_card77e7_fragment(qcm_card77e7_Varyings input, bool front_facing : SV_IsFrontFace);
float4 map_card77e7_wire(qcm_card77e7_Varyings input) : SV_Target0;
uint map_card77e7_reference_texture_levels(Texture2D<float4> image) { uint w,h,levels; image.GetDimensions(0u,w,h,levels); return levels; }
// Own single CARD PS77e7, explicit finite reference policies, never whole-pipeline fidelity.
bool map_card77e7_policy_valid() {
    return params.layer_count==1u && params.reference_frame_policy==1u
        && params.reference_screen_policy==1u && params.reference_overlay_policy==1u
        && params.reference_weather_policy==1u && params.reference_coverage_policy==1u
        && params.reference_sampler_policy==1u && params.reference_lighting_policy==1u
        && params.reference_composition_policy==1u && params.reference_feedback_policy==1u
        && params.reference_environment_mask==1u
        && all(params.reference_transfer==float4(1.0, 1.0, 1.0, 0.0))
        && all(params.reference_filter==float4(1.0, 1.0, 0.0, 0.0));
}
qcm_card77e7_Varyings map_card77e7_vertex(qcm_card77e7_VertexInput input) {
    if (!map_card77e7_policy_valid()) { return qcm_card77e7_invalid_vertex(); }
    if (!qcm_card77e7_finite3(input.position) || !qcm_card77e7_finite4(input.primary_uv01)
        || !qcm_card77e7_finite4(input.card_source0) || !qcm_card77e7_finite4(input.card_source1)
        || !qcm_card77e7_finite4(input.card_source2)
        || !qcm_card77e7_finite4(input.instance0) || !qcm_card77e7_finite4(input.instance1)
        || !qcm_card77e7_finite4(input.instance2) || !qcm_card77e7_finite4(input.instance3)
        || any(input.card_source0.xy<((float2)(0.0))) || any(input.card_source0.xy>((float2)(15.0)))
        || any(floor(input.card_source0.xy)!=input.card_source0.xy)
        || any(input.card_source1.xyz<((float3)(-128.0))) || any(input.card_source1.xyz>((float3)(127.0)))
        || any(floor(input.card_source1.xyz)!=input.card_source1.xyz)
        || any(input.card_source2.xy<((float2)(0.0))) || any(input.card_source2.xy>((float2)(65535.0)))
        || any(floor(input.card_source2.xy)!=input.card_source2.xy)) {
        return qcm_card77e7_invalid_vertex();
    }
    // Root proved finite positive uniform Source/ScenePose for every placement.
    // These floats are the declared affine approximation, not invented exact
    // original u16 instance-Q / integer camera-relative writer rows.
    float4x4 affine = engine_columns4(input.instance0, input.instance1, input.instance2, input.instance3);
    qcm_card77e7_Basis a = qcm_card77e7_Basis_make(engine_column4(affine, 0u).xyz,engine_column4(affine, 1u).xyz,engine_column4(affine, 2u).xyz);
    precise float instance_scale = length(a.c0);
    precise float preview_scale = length(engine_column4(frame.model, 0u).xyz);
    precise float n = (input.card_source0.y*asfloat(0x3d888889u))*3.0;
    if (instance_scale<=0.0 || preview_scale<=0.0 || n<=0.0
        || !qcm_card77e7_finite3(float3(instance_scale, preview_scale, n))) {
        return qcm_card77e7_invalid_vertex();
    }
    precise float4 size = asfloat(params.c61);
    precise float4 centre = asfloat(params.c62);
    uint corner = uint(input.card_source0.x);
    precise float horizontal = float(int((corner<<1u)&2u)-1);
    precise float vertical = float(int(corner&2u)-1);
    // Own colour and prepass both consume the default XY branch as well.
    float2x3 axes = qcm_card_fixed_axes(size.xy, int(centre.w));
    qcm_card77e7_Basis card = qcm_card77e7_card_basis(input.card_source1.xyz);
    precise float3 first = centre.xyz + horizontal*axes[0];
    precise float3 point_value = first + vertical*axes[1];
    qcm_card77e7_Basis scaled_card = qcm_card77e7_Basis_make(card.c0*n,card.c1*n,card.c2*n);
    precise float3 anchor = float3(input.position.x-input.card_source0.z, input.position.y, input.position.z-input.card_source0.w);
    precise float3 source_local = qcm_card77e7_apply_columns(scaled_card,point_value) + anchor;
    precise float3 source_world = qcm_card77e7_apply_columns(a,source_local) + engine_column4(affine, 3u).xyz;
    precise float3 world = (mul(frame.model, float4(source_world, 1.0))).xyz;
    qcm_card77e7_Basis q = qcm_card77e7_Basis_make(a.c0/instance_scale,a.c1/instance_scale,a.c2/instance_scale);
    qcm_card77e7_Basis rotation = qcm_card77e7_Basis_make(engine_column4(frame.model, 0u).xyz/preview_scale,
        engine_column4(frame.model, 1u).xyz/preview_scale,engine_column4(frame.model, 2u).xyz/preview_scale);
    // PS235..261 full instance-Q*CARD columns, precomposed with constant
    // reference rotations. Neither n nor halfscale contaminates normalbasis.
    precise float3 c0 = qcm_card77e7_apply_columns(rotation,qcm_card77e7_apply_columns(q,card.c0));
    precise float3 c1 = qcm_card77e7_apply_columns(rotation,qcm_card77e7_apply_columns(q,card.c1));
    precise float3 c2 = qcm_card77e7_apply_columns(rotation,qcm_card77e7_apply_columns(q,card.c2));
    precise float3 raw_n = qcm_card77e7_apply_columns(rotation,
        qcm_card77e7_apply_columns(q,qcm_card77e7_primary_raw_normal(input.card_source2.xy)));
    precise float4 clip = mul(frame.view_projection, float4(world, 1.0));
    if (!qcm_card77e7_finite3(world) || !qcm_card77e7_finite3(raw_n)
        || !qcm_card77e7_finite3(c0) || !qcm_card77e7_finite3(c1) || !qcm_card77e7_finite3(c2)
        || !qcm_card77e7_finite4(clip) || clip.w==0.0 || dot(raw_n,raw_n)==0.0) {
        return qcm_card77e7_invalid_vertex();
    }
    // Own source primary+44 supplies both passes; never generate a T49 UV.
    return qcm_card77e7_Varyings_make(clip,world,raw_n,input.primary_uv01.xy,
        input.primary_uv01.xy,c0,c1,c2,1u);
}
SurfaceLitAttributes evaluate_material(Surface s) {
    // Private fragment publishes original local carriers; no second sample,
    // no generic source COLOR/opacity or T48=>AO invention.
    return SurfaceLitAttributes_make(s.material_values[0].rgb,s.material_values[1].w,
        s.material_values[0].w,s.material_values[3].xyz,true,1.0,((float3)(0.0)),
        1.0,((float3)(0.0)),1.0,((float3)(0.0)),((float3)(0.0)),((float3)(0.0)),
        ((float4)(0.0)),float4(s.material_values[1].xyz, 1.0),surface_lit_side_defaults());
}
uint evaluate_coverage(Surface s) { return asuint(s.material_values[4].w); }
float3 map_card77e7_shade(Surface s, SurfaceLitAttributes a) {
    // Separate finite reference D/S buckets; not an artificial split of an
    // already aggregated generic shade. Native cache/LUT/area/SSR are unknown.
    precise float3 n = a.normal;
    precise float3 v = s.view_dir;
    precise float3 cd = s.material_values[2].xyz; // original630..632, not an inferred Cd
    precise float3 root_cd = sqrt(cd);
    precise float3 f0 = a.f0_override.xyz;
    precise float roughness = surface_lit_roughness(a);
    precise float3 d_bucket = ((float3)(0.0));
    precise float3 s_bucket = ((float3)(0.0));
    for (uint i = 0u; i<frame.light_count.x; i+=1u) {
        LightGpu light = lights[i];
        precise float3 l = normalize(light.source.xyz);
        precise float attenuation = 1.0;
        if (light.source.w>0.5) {
            precise float3 delta = light.source.xyz-s.world_position;
            precise float distance_squared = max(dot(delta,delta),0.0001);
            l = delta*rsqrt(distance_squared);
            attenuation = max(length(cross(light.axis_u.xyz,light.axis_v.xyz)),0.0001)/distance_squared;
        }
        precise float3 incoming = light.radiance.xyz*attenuation;
        precise float3 half_sum = v+l;
        precise float3 spec = ((float3)(0.0));
        precise float3 fresnel = f0;
        if (dot(half_sum,half_sum)>0.0) {
            precise float3 h = normalize(half_sum);
            spec = surface_lit_brdf(n,v,l,((float3)(0.0)),roughness,f0);
            fresnel = f0+(((float3)(1.0))-f0)*pow(1.0-max(dot(v,h),0.0),5.0);
        }
        // Reference analytic energy, not original environment/light LUT.
        d_bucket += ((((float3)(1.0))-fresnel)*(max(dot(n,l),0.0)/PI))*incoming;
        s_bucket += spec*incoming;
    }
    if (frame.environment.y>0.0) {
        // C64.w1: original external-mask FirstbitLo. Authored mask1 selects0;
        // the single renderer environment is that finite reference source.
        // No original EnvMask record88B or global probe identity is claimed.
        uint reference_index = firstbitlow(params.reference_environment_mask);
        if (reference_index==0u) {
            precise float3 reflected = reflect(-v,n);
            precise float levels = float(map_card77e7_reference_texture_levels(environment_specular));
            precise float3 radiance = environment_specular.SampleLevel(environment_sampler, latlong(reflected), roughness*max(levels-1.0,0.0)).rgb;
            precise float energy_reference = 1.0-max(f0.x,max(f0.y,f0.z));
            d_bucket += sh_irradiance(n)*energy_reference*frame.environment.y;
            s_bucket += radiance*f0*frame.environment.y;
        }
    }
    // Own PS7359..7403 original cap order. Preview merges two native RGB RTs;
    // original native alpha0/mono/MRT compositor routing stays documented.
    return min(root_cd*d_bucket,((float3)(32255.0)))*root_cd
        + min(s_bucket,((float3)(32255.0)));
}
EngineFragmentOutput map_card77e7_fragment(qcm_card77e7_Varyings input, bool front_facing : SV_IsFrontFace) {
    // All derivative calculations precede per-pixel rejection. Invalid
    // domain cannot silently become an ordinary card/normal/white texture.
    qcm_card77e7_Footprint colour_footprint = qcm_card77e7_footprint(input.colour_uv);
    qcm_card77e7_Footprint pre_footprint = qcm_card77e7_footprint(input.coverage_uv);
    qcm_card77e7_Basis basis = qcm_card77e7_Basis_make(input.column0,input.column1,input.column2);
    qcm_card77e7_Local local = qcm_card77e7_local(input.colour_uv,float(colour_footprint.mip),
        basis,input.raw_geometric_normal,front_facing);
    uint mask = qcm_card77e7_coverage(input.coverage_uv,pre_footprint);
    precise float delta = asfloat(params.c61.z)*((0.0+1.0)-2.0*local.depth);
    // Own depth457 multiplies original CB134..136 camera ray. Named finite
    // eye-ray replacement only; original clipW/camera rebasing remains unknown.
    precise float3 source_point = engine_source_position(input.reference_world_position);
    precise float3 source_eye = engine_source_position(frame.camera_exposure.xyz);
    precise float3 source_direction = source_point-source_eye;
    if (!map_card77e7_policy_valid() || input.valid!=1u || mask==0u || !colour_footprint.valid
        || !qcm_card77e7_finite3(local.raw_normal) || dot(local.raw_normal,local.raw_normal)==0.0
        || !qcm_card77e7_finite3(source_direction) || dot(source_direction,source_direction)==0.0
        || !qcm_card77e7_finite4(float4(local.depth_filter, local.transferred_gloss, local.transferred_depth, local.selector))) { discard; }
    precise float3 offset = (mul(frame.model, float4(normalize(source_direction)*delta, 0.0))).xyz;
    precise float3 position = input.reference_world_position+offset;
    precise float3 toward_eye = frame.camera_exposure.xyz-position;
    if (!qcm_card77e7_finite3(position) || !qcm_card77e7_finite3(toward_eye)
        || dot(toward_eye,toward_eye)==0.0) { discard; }
    precise float3 normal = normalize(local.raw_normal); // after original backside reflection
    float4 values[8] = {float4(local.colour, local.gloss), float4(local.f0, local.s), float4(local.cd, local.depth), float4(normal, delta), float4(local.depth_filter, local.transferred_gloss, local.selector, asfloat(mask)), float4(local.transferred_depth, 0.0, 0.0, 0.0), ((float4)(0.0)), ((float4)(0.0))};
    float2 source_uv_layers[4] = {input.colour_uv, ((float2)(0.0)), ((float2)(0.0)), ((float2)(0.0))};
    float4 source_normal_transforms[3] = {float4(1.0, 0.0, 0.0, 1.0), float4(1.0, 0.0, 0.0, 1.0), float4(1.0, 0.0, 0.0, 1.0)};
    Surface surface = engine_stage_surface(position, input.raw_geometric_normal, float4(1.0, 0.0, 0.0, 1.0), input.colour_uv, source_uv_layers, source_normal_transforms, values, ((float4)(1.0)), normalize(toward_eye), front_facing, engine_columns3(float3(1.0, 0.0, 0.0), float3(0.0, 1.0, 0.0), float3(0.0, 0.0, 1.0)), 1.0);
    SurfaceLitAttributes a = evaluate_material(surface);
    precise float3 hdr = map_card77e7_shade(surface,a);
    precise float mode = frame.environment.w;
    if (mode>=1.0 && mode<=6.0) { hdr = engine_debug(surface,a,mode); }
    if (!qcm_card77e7_finite3(hdr)) { discard; }
    return EngineFragmentOutput_make(float4(engine_highlight(hdr), 1.0),mask);
}
float4 map_card77e7_wire(qcm_card77e7_Varyings input) : SV_Target0 {
    return float4(0.20, 0.23, 0.28, 1.0);
}