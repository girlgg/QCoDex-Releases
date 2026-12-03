// Source-qualified scalar and chromatic optical programmes. The programme selector is
// read-only and has no native bit semantics. Shared reference stages use the
// same real material pass-planner resources; no authored lamp defaults enter.
SurfaceThinTransmissionAttributes evaluate_character_optical(Surface s, out float4 side_response) {
    // Own Y20 supplies the original literal unit tile while retaining authored angle.
    uint4 uv_words = params.r85;
    // 此纯数值 helper 的 clamp 入口为30；自身原 PS 的真实选择位是28。
    uv_words.y = (uv_words.y & ~(1u << 30u)) | ((params.r85.y & (1u << 28u)) << 2u);
    if ((uv_words.y & (1u << 20u)) != 0u) {
        uv_words.z = (uv_words.z & 0xffc00000u) | 0x001e03c0u;
    }
    precise float2 uv = qcm_thin_surface_uv(s.uv, uv_words, params.r89, 0.0);
    precise float4 color = sample_color(uv);
    precise float4 normal = sample_normal(uv);
    float4 mask = 1.0;
    if ((params.r85.x & ((1u << 10u) | (1u << 12u))) != 0u) {
        mask = sample_weight_mask(uv);
    }
    float4 side = 0.0;
    if ((params.r85.x & (1u << 14u)) != 0u) {
        side = sample_side(uv);
    }
    precise float gate = sample_gate(s.uv).r;
    qcm_ThinSurfaceAttributes a = (qcm_ThinSurfaceAttributes)0;
    precise float2 xy = qcm_thin_surface_normal_xy(normal.ga, params.r86);
    precise float2 basis_xy = qcm_thin_surface_rotate_normal_xy(xy, float4(1.0,0.0,0.0,1.0));
    precise float3 local_n = qcm_thin_surface_local_normal(basis_xy);
    precise float3 world_n = qcm_thin_surface_world_normal_source(local_n, s.raw_world_normal,
        s.world_tangent.xyz, s.world_tangent.w, s.front_facing, params.c8.y);
    precise float length_squared = dot(world_n, world_n);
    precise float tint_mask = (params.r85.x & (1u << 12u)) != 0u ? mask.r : 1.0;
    a.color = qcm_thin_surface_color(color.rgb,params.r88,tint_mask);
    a.encoded_reflectance = qcm_thin_surface_encoded_s(color.a, params.r86);
    a.smoothness = saturate(qcm_thin_surface_smoothness_source(normal.r, params.r86));
    a.normal_xy = basis_xy;
    a.world_normal = world_n * rsqrt(length_squared);
    a.micro_shadow = normal.b;
    if (params.character_optical_programme == 2u && (params.r85.x & (1u << 15u)) != 0u) {
        // PS22F25 uses R78.b with the packed R87.w scale and bias.
        precise float amount = (params.r85.x & (1u << 24u)) != 0u ? 1.0 : side.b;
        if (amount > 0.0) {
            precise float scale = qcm_thin_surface_half(params.r87.w);
            precise float bias = qcm_thin_surface_half(params.r87.w >> 16u);
            a.thin_film = amount * scale + bias;
        }
    }
    // Own bit13 is the only transmission sample arm; disabled output is native literal0.
    if ((params.r85.x & (1u << 13u)) != 0u) {
        precise float3 transmission_base = qcm_thin_surface_transmission_source(sample_transmission(uv).rgb, params.r87);
        precise float exponent = qcm_thin_surface_transmission_exponent(side.a, params.r85, params.r87, params.c8.y);
        a.transmission = qcm_thin_surface_transmission(transmission_base, exponent);
    }
    uint weight_mode = (params.r85.x >> 4u) & 7u;
    precise float file_colour = (params.c8.x & (1u << 27u)) != 0u ? 1.0 : s.color.x;
    // First authored mode4 selects native lane0; modes5..7 select original literal1.
    precise float selected_colour = weight_mode >= 5u ? 1.0 : file_colour;
    precise float source_weight = gate * selected_colour;
    if ((params.r85.x & (1u << 10u)) != 0u) {
        precise float hard = mask.r > asfloat(0x3f008081u) ? 1.0 : 0.0;
        precise float sampled_weight = (params.r85.x & (1u << 23u)) != 0u ? hard : mask.r;
        source_weight = sampled_weight * source_weight;
    }
    a.layer_coverage = source_weight;
    side_response = 0.0;
    if (params.character_optical_programme == 0u && (params.r85.x & (1u << 17u)) != 0u) {
        // Own32acd %2328 selects the literal before the independent side coefficient.
        precise float side_amount = (params.r85.x & (1u << 24u)) != 0u ? 1.0 : side.r;
        side_response = qcm_character_optical_side(a.color, params.r86, params.r87, params.r93, side_amount);
    }
    return SurfaceThinTransmissionAttributes_make(a, length_squared > 0.0 && all(isfinite(side_response)));
}

SurfaceThinTransmissionAttributes evaluate_material(Surface s) {
    float4 side_response;
    return evaluate_character_optical(s, side_response);
}

bool character_optical_configuration() {
    return params.preview_optical_depth_units_scale > 0.0
        && params.preview_optical_log_depth_abc.x >= 0.0
        && params.preview_optical_log_depth_abc.y > 0.0
        && params.preview_optical_log_depth_abc.z > 0.0
        && frame.light_count.z == 4u;
}
float character_optical_depth(float3 world) {
    return engine_view_depth(world) * params.preview_optical_depth_units_scale;
}
float character_optical_z(float depth) {
    return qcm_vbt_log_depth(depth, params.preview_optical_log_depth_abc);
}
float3 character_optical_angular(float3 value, float cosine) {
    // Both actual head angular exponents are strictly positive. Preserve the
    // real zero base limit through the existing source transmission kernel.
    precise float power = 1.0 / max(cosine, asfloat(0x3a83126fu));
    return qcm_thin_surface_transmission(value, power);
}
float2 character_optical_energy_uv(float cosine, float smoothness) {
    return float2(cosine, smoothness) * 0.984375 + 0.0078125;
}
float2 character_optical_energy(float cosine, float smoothness) {
    return brdf_energy_texture.SampleLevel(brdf_energy_sampler,
        character_optical_energy_uv(cosine, smoothness), 0.0).rg;
}

qcm_ThinLightingResponse character_optical_lighting(Surface s, SurfaceThinTransmissionAttributes a,
    float roughness, float3 f0, qcm_ThinEnergy view_energy, float4 side_response) {
    qcm_ThinLightingResponse total = (qcm_ThinLightingResponse)0;
    precise float3 n = a.local.world_normal;
    precise float3 v = s.view_dir;
    precise float nv = saturate(dot(n, v));
    if (frame.environment.y > 0.0) {
        precise float3 reflected = scene_specular_environment(qcm_thin_reflection(n,v),roughness);
        precise float2 lobes = qcm_thin_environment_diffuse(nv,roughness,0.0,0.0);
        precise float3 incoming = sh_irradiance(n) * frame.environment.y;
        total.diffuse = ((lobes.x * incoming) * view_energy.remainder) * a.local.layer_coverage;
        precise float3 integrated = reflected * view_energy.specular;
        if (side_response.w > 0.0) {
            precise float weight = qcm_cached_power5(1.0 - nv) * side_response.w;
            precise float remain = 1.0 - weight;
            total.diffuse *= remain;
            integrated = reflected * (view_energy.specular * remain + side_response.rgb * weight);
        }
        precise float3 compensation = 1.0 + view_energy.multiscatter * f0;
        total.specular = ((integrated * compensation) * frame.environment.y) * a.local.layer_coverage;
    }
    for (uint i=0u; i<frame.light_count.x; ++i) {
        LightGpu light = lights[i];
        float3 l; float attenuation;
        scene_light_sample(light,s.world_position,l,attenuation);
        precise float raw_nl = dot(l,n);
        precise float2 front_rg = character_optical_energy(raw_nl,1.0-roughness);
        qcm_ThinLightingResponse response = qcm_character_optical_front(n,v,l,roughness,f0,
            a.local.micro_shadow,view_energy.multiscatter,front_rg,side_response,
            a.local.thin_film,thin_film_texture,brdf_energy_sampler);
        if (params.character_optical_programme == 1u && raw_nl < 0.0) {
            // Own auxiliary RGB, distinct from transmission, is literal0 under the qualified x16-clear arm.
            precise float back_roughness = qcm_character_optical_back_roughness(float3(0.0,0.0,0.0),roughness,f0.g);
            precise float2 back_rg = character_optical_energy(saturate(-raw_nl),1.0-back_roughness);
            qcm_ThinLightingResponse back = qcm_character_optical_back(n,v,l,back_roughness,f0,
                a.local.transmission,back_rg,(params.c8.y & (1u << 22u)) != 0u);
            response.diffuse = back.diffuse + response.diffuse;
            response.specular = back.specular + response.specular;
        }
        // WB sampled incoming radiance/measure replaces native analytic lamp
        // integration. Keep material D/S, channel cap, then file coverage order.
        precise float3 incident = light.radiance.xyz * (attenuation / PI);
        precise float3 diffuse = min(response.diffuse * incident,32255.0) * a.local.layer_coverage;
        precise float3 specular = min(response.specular * incident,32255.0) * a.local.layer_coverage;
        total.diffuse += diffuse;
        total.specular += specular;
    }
    return total;
}

void fs_preparation(VertexOutput input, bool front_facing:SV_IsFrontFace) {
    Surface s = engine_surface(input,front_facing);
    SurfaceThinTransmissionAttributes a = evaluate_material(s);
    precise float depth = character_optical_depth(s.world_position);
    if (!a.supported || !character_optical_configuration()
        || depth*params.preview_optical_log_depth_abc.x+params.preview_optical_log_depth_abc.y<=0.0) { discard; }
    precise float nv = saturate(dot(a.local.world_normal,s.view_dir));
    precise float alpha = params.character_optical_programme == 1u ? 1.0
        : qcm_oit_prepass_opacity(a.local.layer_coverage,
            (params.c8.y & (1u << 22u)) != 0u ? character_optical_angular(a.local.transmission,nv) : a.local.transmission);
    qcm_VbtDeposit deposit;
    if (params.character_optical_programme == 2u) {
        precise float3 angular = (params.c8.y & (1u << 22u)) != 0u
            ? character_optical_angular(a.local.transmission,nv) : a.local.transmission;
        precise float3 opacity = qcm_oit_prepass_opacity_rgb(a.local.layer_coverage,angular);
        deposit = qcm_vbt_prepass_deposit_rgb_scalar(opacity,character_optical_z(depth),64u);
    } else {
        deposit = qcm_vbt_prepass_deposit(alpha,character_optical_z(depth),64u);
    }
    if (!deposit.enabled) { return; }
    uint2 pixel = uint2(input.clip_position.xy);
    uint2 grid = engine_preparation_extent.grid.xy;
    if (any(pixel>=grid)) { discard; }
    uint flat = pixel.y*grid.x+pixel.x;
    uint previous0;
    InterlockedAdd(engine_preparation_packed_bins[flat*16u+deposit.groups.x],deposit.combined,previous0);
    uint previous1 = previous0;
    if (!deposit.same_group) {
        InterlockedAdd(engine_preparation_packed_bins[flat*16u+deposit.groups.y],deposit.v1,previous1);
    }
    uint cutoff = qcm_vbt_overflow_candidate(deposit,previous0,previous1,64u);
    if (cutoff<64u) {
        uint previous;
        InterlockedMin(engine_preparation_overflow_cutoff[flat],cutoff,previous);
    }
}

struct CharacterOpticalOutput {float4 color:SV_Target0;float3 auxiliary:SV_Target1;float3 chroma:SV_Target2;};
CharacterOpticalOutput fs_accumulation(VertexOutput input,bool front_facing:SV_IsFrontFace,uint sample_index:SV_SampleIndex) {
    Surface s = engine_surface(input,front_facing);
    float4 side_response;
    SurfaceThinTransmissionAttributes a = evaluate_character_optical(s, side_response);
    precise float3 geometric_n = normalize(s.raw_world_normal * select(front_facing,1.0,-1.0));
    precise float variance = qcm_native_geometric_variance(geometric_n,params.preview_optical_raster_filter_scale);
    precise float roughness = qcm_native_filtered_roughness(variance,max(1.0-a.local.smoothness,asfloat(0x3cf5c28fu)));
    precise float3 f0 = qcm_thin_reflectance(a.local.encoded_reflectance,a.local.color);
    precise float nv = saturate(dot(a.local.world_normal,s.view_dir));
    qcm_ThinEnergy energy = qcm_thin_energy(character_optical_energy(nv,1.0-roughness),f0);
    precise float depth = character_optical_depth(s.world_position);
    if (!a.supported || !character_optical_configuration() || sample_index>=4u
        || depth*params.preview_optical_log_depth_abc.x+params.preview_optical_log_depth_abc.y<=0.0) { discard; }
    if (a.local.thin_film > 0.0) {
        if (!engine_thin_film_is_resident() || !engine_thin_film_has_source_mip(0u)) {
            discard;
        }
        // PS22F25 reads Source35 and Source36 through the same sampler.
        precise float3 film = thin_film_texture.SampleLevel(brdf_energy_sampler,float2(a.local.thin_film,nv),0.0).rgb;
        energy.specular = saturate(energy.specular + qcm_oit_film_delta(f0,film));
        energy.remainder = 1.0 - max(energy.specular.r,max(energy.specular.g,energy.specular.b));
    }
    precise float2 ratio = float2(engine_preparation_extent.grid.xy)/float2(engine_preparation_extent.viewport.xy);
    uint2 pixel = uint2(input.clip_position.xy*ratio);
    if (any(pixel>=engine_preparation_extent.grid.xy)) { discard; }
    qcm_VbtSampleCoordinates coordinates = qcm_vbt_sample_coordinates(pixel,character_optical_z(depth),64u,
        1.0/float2(engine_preparation_extent.grid.xy));
    precise float3 integral = engine_preparation_integral.SampleLevel(engine_preparation_volume_sampler,
        float3(coordinates.uv,coordinates.z),0.0).rgb;
    // Scalar WB reference volume. No native classification/water word is supplied.
    precise float3 terminal = qcm_vbt_tau_front(integral,coordinates.z,64u).xxx;
    precise float3 angular = (params.c8.y&(1u<<22u))!=0u
        ? character_optical_angular(a.local.transmission,nv) : a.local.transmission;
    precise float alpha = params.character_optical_programme==1u ? 1.0
        : qcm_oit_lit_opacity(a.local.layer_coverage,angular,energy.specular,0.0);
    qcm_ThinLightingResponse lighting = character_optical_lighting(s,a,roughness,f0,energy,side_response);
    precise float3 lit = lighting.specular + lighting.diffuse*thin_diffuse_color(a);
    precise float3 rgb_opacity = 0.0;
    precise float discard_opacity = alpha;
    if (params.character_optical_programme == 2u) {
        rgb_opacity = qcm_oit_lit_opacity_rgb(a.local.layer_coverage,angular,energy.specular,0.0);
        discard_opacity = max(rgb_opacity.r,max(rgb_opacity.g,rgb_opacity.b));
    }
    if (max(max(lit.r,lit.g),max(lit.b,discard_opacity)) <= asfloat(0x38800000u)) { discard; }
    qcm_OitAccumulation encoded = qcm_oit_accumulate(lit,terminal,alpha,false);
    CharacterOpticalOutput output;
    output.color=encoded.color; output.auxiliary=encoded.auxiliary;
    output.chroma=0.0;
    if (params.character_optical_programme == 2u) {
        // Explicit WB reference: scalar64 depth volume, RGB OIT with normalized chroma.
        // Native frame465 flags/classification/rebalance are not supplied. The disabled
        // rebalance arm does not consume its response_sum operand.
        qcm_OitChromaticAccumulation rgb = qcm_oit_accumulate_chromatic(lit,terminal,rgb_opacity,
            0.0,false,true,true,false,false);
        output.color=rgb.color; output.auxiliary=rgb.auxiliary; output.chroma=rgb.chroma;
    }
    return output;
}
