/** @brief 由先求值组的局部法线、覆盖和厚度构造另一组的原生主 UV 偏移。 */
float2 pair_refraction_offset(Surface s, float2 xy, float coverage, float thickness, out bool valid) {
    float3 tangent = s.world_tangent.xyz;
    float3 bitangent = cross(s.raw_world_normal, tangent) * s.world_tangent.w;
    float3 geometric_normal = s.raw_world_normal * (s.front_facing ? 1.0 : -1.0);
    float3 camera_ray = -s.view_dir;
    float3 projected = float3(dot(camera_ray, tangent), dot(camera_ray, bitangent), dot(camera_ray, geometric_normal));
    float projected_length = dot(projected, projected);
    valid = qcm_f323_finite(projected_length) && projected_length > 0.0
        && qcm_f323_finite(coverage) && qcm_f323_finite(thickness);
    if (!valid) {
        return 0.0;
    }
    float3 incident = projected * rsqrt(projected_length);
    float3 local_normal = normalize(float3(xy, 1.0 - dot(xy, xy) * 0.6000000238418579));
    float alignment = dot(incident, local_normal);
    // PS7c53 %2839–%2864: 原折射比例、平方和近切线保护阈值。
    float discriminant = 1.0 - (1.0 - alignment * alignment) * 0.5627813935279846;
    if (discriminant < 0.0) {
        return 0.0;
    }
    float3 ray = incident * 0.7501875758171082 - local_normal * (alignment * 0.7501875758171082 + sqrt(discriminant));
    if (abs(ray.z) < (1.0 / 16384.0)) {
        return 0.0;
    }
    float2 offset = ray.xy * (-(coverage * thickness) / ray.z);
    valid = qcm_f323_finite2(offset);
    return offset;
}

/** @brief 两组各一层的文件局部输入；各程序保留自己的覆盖和可选方向输入合同。 */
qcm_SurfacePairAttributes evaluate_material(Surface s) {
    qcm_SurfacePairAttributes result = (qcm_SurfacePairAttributes)0;
    result.prefix = params.prefix;
    if (!engine_source_record_validated() || params.layer_count!=2u || params.preview_instance_flags!=0u) {
        return result;
    }
    uint4 words[2] = {params.l0_words,params.l1_words};
    uint4 r86[2] = {params.l0_r86,params.l1_r86};
    uint4 r87[2] = {params.l0_r87,params.l1_r87};
    uint4 r88[2] = {params.l0_r88,params.l1_r88};
    uint4 r89[2] = {params.l0_r89,params.l1_r89};
    SurfaceLitAttributes groups[2];
    bool valid = true;
    bool refracted = params.source_refracted_groups != 0u;
    float2 primary_uv = s.uv;
    for (uint ordinal = 0u; ordinal < 2u; ++ordinal) {
        uint k = refracted ? 1u - ordinal : ordinal;
        SurfaceLitAttributes a = surface_lit_defaults(s);
        uint4 w = words[k];
        qcm_F323Uv uv = qcm_f323_uv(w, r89[k], primary_uv, 0u, 0u);
        bool ready_input = !refracted || (w.x & 0x2000u) != 0u;
        bool tint_mask_on = (w.x&0x1000u)!=0u;
        float4 colour;
        float4 normal_sample;
        float4 tint_mask = 1.0;
        float4 side_sample;
        float3 transmission_sample = 0.0;
        float gate;
        if (k==0u) {
            colour = sample_l0_color(uv.value);
            normal_sample = sample_l0_normal(uv.value);
            if (tint_mask_on) {
                tint_mask = sample_l0_tint_mask(uv.value);
                valid = valid&&engine_l0_tint_mask_is_resident();
            }
            side_sample = sample_l0_side(uv.value);
            if (ready_input) {
                transmission_sample = sample_l0_transmission(uv.value).rgb;
                valid = valid && engine_l0_transmission_is_resident();
            }
            gate = sample_l0_gate(primary_uv).r;
            valid = valid&&engine_l0_color_is_resident()&&engine_l0_normal_is_resident()
                &&engine_l0_side_is_resident()&&engine_l0_gate_is_resident();
        } else {
            colour = sample_l1_color(uv.value);
            normal_sample = sample_l1_normal(uv.value);
            if (tint_mask_on) {
                tint_mask = sample_l1_tint_mask(uv.value);
                valid = valid&&engine_l1_tint_mask_is_resident();
            }
            side_sample = sample_l1_side(uv.value);
            if (ready_input) {
                transmission_sample = sample_l1_transmission(uv.value).rgb;
                valid = valid && engine_l1_transmission_is_resident();
            }
            gate = sample_l1_gate(s.uv).r;
            valid = valid&&engine_l1_color_is_resident()&&engine_l1_normal_is_resident()
                &&engine_l1_side_is_resident()&&engine_l1_gate_is_resident();
        }
        float3 tint = qcm_f323_tint(w,r88[k],0u,0u);
        qcm_F323Layer current = qcm_f323_layer_local(w,r86[k],r87[k],r88[k],r89[k],
            tint,colour,normal_sample,tint_mask,0.0,true);
        // The first group's tangent sign is applied twice in its owning shader;
        // the second group's sign is applied once. Both retain signed geometric N.
        uint normal_prefix_y = k==0u ? params.prefix.y&~0x1000u : params.prefix.y;
        qcm_CharacterNormal normal = qcm_character_normal_frame(s.raw_world_normal,s.world_tangent.xyz,
            s.world_tangent.w,s.front_facing,normal_prefix_y,current.xy);
        a.material_valid = uv.valid&&qcm_f323_layer_valid(current)&&normal.computed==1u&&normal.issues==0u;
        a.albedo = current.rgb;
        a.reflectance = current.s;
        a.smoothness = current.g;
        a.normal = normal.value;
        a.occlusion = 1.0;
        a.angular_visibility = float2(current.o,1.0);
        float coverage = qcm_lay_layer_weight(s,w.x,k,gate,1.0);
        // Each group still initializes its local fold with weight1. Own1b424
        // keeps literal second coverage; own628fe keeps its actual evaluated
        // second coverage. The provider supplies this owning-program contract.
        a.coverage = refracted || k == 0u || params.source_evaluated_second_coverage != 0u ? coverage : 1.0;
        if (refracted && k == 1u) {
            bool offset_valid;
            float thickness = qcm_map_local_thickness(w, r87[k], side_sample);
            primary_uv += pair_refraction_offset(s, current.xy, coverage, thickness, offset_valid);
            a.material_valid = a.material_valid && offset_valid;
        }
        qcm_pair_apply_direction(s,k,uv.value,a);
        float3 transmission_base = qcm_thin_surface_transmission_source(transmission_sample,r87[k]);
        float exponent = qcm_thin_surface_transmission_exponent(side_sample.a,w,r87[k],params.prefix.y);
        a.material_valid = a.material_valid&&qcm_f323_finite(gate)&&qcm_f323_finite(coverage)
            &&qcm_f323_finite3(transmission_base)&&all(transmission_base>=0.0)
            &&qcm_f323_finite(exponent)&&exponent>0.0;
        a.transmittance = qcm_thin_surface_transmission(transmission_base,exponent);
        if (refracted) {
            a.transmittance = qcm_map_prefix_selected_ready(w, r87[k], params.prefix, float4(transmission_sample, 0.0), side_sample);
            qcm_map_layer local = qcm_map_layer_make(current.rgb, current.s, current.g, current.xy, current.o, current.e);
            float3 diffuse = qcm_map_material_diffuse(local);
            float3 mfp = qcm_map_material_mfp(diffuse, w, r86[k], params.prefix, side_sample, (w.x & 0x10000u) != 0u);
            a.mfp_back_lobe = float4(mfp, 1.0);
            if (k == 0u) {
                a.side = qcm_map_layer_side_local(current.rgb, w, r86[k], r87[k], params.l0_r90, params.l0_r93, side_sample, 1u);
                a.side.angular_diffuse_enabled = true;
            }
            a.material_valid = a.material_valid && qcm_f323_finite3(mfp) && qcm_f323_finite3(a.side.rgb)
                && qcm_f323_finite(a.side.shape) && qcm_f323_finite(a.side.amount);
        } else if ((params.prefix.y&0x400000u)==0u) {
            // The owning prefix.Y22 selector replaces sampled Ready with its
            // actual Burley material expression. Both admitted flags16 areoff:
            // their original MFP accumulators remain zero, independently of Tx.
            qcm_map_layer local = qcm_map_layer_make(current.rgb,current.s,current.g,current.xy,current.o,current.e);
            float3 diffuse = qcm_map_material_diffuse(local);
            float3 mfp = qcm_map_post_aggregate_mfp(diffuse,params.prefix,0.0);
            float thickness = qcm_map_local_thickness(w,r87[k],side_sample);
            a.transmittance = qcm_map_direct_burley_thickness(diffuse,mfp,thickness);
        }
        if (params.source_rgb_reflectance!=0u) {
            surface_lit_rgb_reflectance(a);
        }
        if (params.source_geometric_normal_filter!=0u) {
            float3 geometric = s.raw_world_normal*(s.front_facing?1.0:-1.0);
            float length_squared = dot(geometric,geometric);
            a.material_valid = a.material_valid&&length_squared>0.0
                &&qcm_f323_finite(params.preview_normal_derivative_scale)&&params.preview_normal_derivative_scale>=0.0;
            a.geometric_roughness_filter = float4(geometric*rsqrt(length_squared),params.preview_normal_derivative_scale);
        }
        surface_lit_native_local_inputs(a,params.source_native_lighting_profile,
            params.source_native_view_energy_compensation!=0u);
        a.material_valid = a.material_valid&&qcm_f323_finite3(a.transmittance);
        groups[k] = a;
        valid = valid&&a.material_valid;
    }
    result.first = groups[0];
    result.second = groups[1];
    result.material_valid = valid;
    return result;
}
