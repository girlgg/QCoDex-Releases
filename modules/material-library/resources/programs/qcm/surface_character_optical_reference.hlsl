// Source-qualified scalar and chromatic optical programmes. The programme selector is
// read-only and has no native bit semantics. Shared reference stages use the
// same real material pass-planner resources; no authored lamp defaults enter.
SurfaceThinTransmissionAttributes evaluate_character_optical(Surface s, out float4 side_response, out float2 uv) {
    // Own Y20 supplies the original literal unit tile while retaining authored angle.
    uint4 uv_words = params.r85;
    // 此纯数值 helper 的 clamp 入口为30；自身原 PS 的真实选择位是28。
    uv_words.y = (uv_words.y & ~(1u << 30u)) | ((params.r85.y & (1u << 28u)) << 2u);
    if ((uv_words.y & (1u << 20u)) != 0u) {
        uv_words.z = (uv_words.z & 0xffc00000u) | 0x001e03c0u;
    }
    uv = qcm_thin_surface_uv(s.uv, uv_words, params.r89, 0.0);
    precise float4 color = sample_color(uv);
    precise float4 normal = sample_normal(uv);
    bool tint_enabled = (params.r85.x & (1u << 12u)) != 0u;
    bool separate_tint = tint_enabled && params.optical_file_forward != 0u;
    float4 mask = 1.0;
    if ((params.r85.x & (1u << 10u)) != 0u || (tint_enabled && !separate_tint)) {
        mask = sample_weight_mask(uv);
    }
    float4 side = 0.0;
    bool sampled_side = (params.r85.x & ((1u << 14u) | (1u << 17u))) != 0u;
    if (sampled_side) {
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
    precise float tint_mask = 1.0;
    if (tint_enabled) {
        // PS3ec1 and PS1bbe bind R76 at packet +320; R74 controls coverage.
        tint_mask = separate_tint ? sample_tint_mask(uv).r : mask.r;
    }
    if (params.optical_directional != 0u && (params.r85.x & (1u << 31u)) != 0u) {
        precise float3 tint = qcm_thin_surface_rgb_bytes(params.r88.x) * asfloat(0x3b808081u);
        a.color = qcm_layer_masked_nonlinear_tint(color.rgb, tint, tint_mask);
    } else {
        a.color = qcm_thin_surface_color(color.rgb,params.r88,tint_mask);
    }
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
    return SurfaceThinTransmissionAttributes_make(a, length_squared > 0.0 && all(isfinite(side_response))
        && (!sampled_side || engine_side_is_resident()) && (!separate_tint || engine_tint_mask_is_resident())
        && (params.optical_directional == 0u || engine_direction_map_is_resident()));
}

SurfaceThinTransmissionAttributes evaluate_material(Surface s) {
    float4 side_response;
    float2 uv;
    return evaluate_character_optical(s, side_response, uv);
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
bool character_optical_power5() {
    return params.optical_file_forward != 0u && (params.c8.w & (1u << 13u)) == 0u;
}

float2 character_optical_energy(float cosine, float smoothness) {
    float4 energy = brdf_energy_texture.SampleLevel(brdf_energy_sampler,
        character_optical_energy_uv(cosine, smoothness), 0.0);
    return character_optical_power5() ? energy.ba : energy.rg;
}

float character_optical_coat_roughness(float smoothness, float variance) {
    precise float coat_smoothness = saturate(smoothness * params.optical_lobe_controls.x);
    precise float roughness = max(1.0 - coat_smoothness, asfloat(0x3cf5c28fu));
    return qcm_native_filtered_roughness(variance, roughness);
}

qcm_ThinLightingResponse character_optical_lighting(Surface s, SurfaceThinTransmissionAttributes a,
    float roughness, float3 f0, qcm_ThinEnergy view_energy, float4 side_response, float2 uv, float variance) {
    qcm_ThinLightingResponse total = (qcm_ThinLightingResponse)0;
    precise float3 n = a.local.world_normal;
    precise float3 v = s.view_dir;
    precise float nv = saturate(dot(n, v));
    bool directional = params.optical_directional != 0u;
    qcm_CharacterOpticalAxes axes = (qcm_CharacterOpticalAxes)0;
    precise float coat_roughness = roughness;
    precise float3 coat_tint = 0.0;
    precise float3 reflection_normal = n;
    if (directional) {
        axes = qcm_character_optical_axes(sample_direction_map(uv), params.r93.x,
            n, s.raw_world_normal, s.world_tangent, s.front_facing, params.c8.y, params.optical_lobe_controls.y);
        coat_roughness = character_optical_coat_roughness(a.local.smoothness, variance);
        coat_tint = params.optical_coat_tint.rgb + params.optical_coat_tint.a * thin_diffuse_color(a);
        // PS62fc %7132–7168 uses R84.b to bend the normal for the first reflection.
        precise float3 view_plane = cross(cross(axes.coat, v), axes.coat);
        reflection_normal = normalize(n + axes.anisotropy * (view_plane - n));
    }
    if (frame.environment.y > 0.0) {
        precise float3 reflected = scene_specular_environment(qcm_thin_reflection(reflection_normal,v),roughness);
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
        precise float2 front_energy = character_optical_energy(raw_nl,1.0-roughness);
        precise float3 directional_distribution = 0.0;
        precise float3 half_sum = l + v;
        if (directional && raw_nl > 0.0 && dot(half_sum, half_sum) > 0.0) {
            precise float3 h = normalize(half_sum);
            precise float nh = dot(n, h);
            precise float coat_axis = dot(axes.coat, h);
            precise float base_axis = dot(axes.base, h);
            precise float coat = qcm_character_optical_directional_lobe(coat_roughness, nh * nh,
                coat_axis * coat_axis, nv, raw_nl, axes.anisotropy);
            precise float base = qcm_character_optical_directional_lobe(1.0 - a.local.smoothness, nh * nh,
                base_axis * base_axis, nv, raw_nl, axes.anisotropy);
            directional_distribution = coat_tint * coat + base;
        }
        qcm_ThinLightingResponse response = qcm_character_optical_front(n,v,l,roughness,f0,
            a.local.micro_shadow,view_energy.multiscatter,front_energy,side_response,
            character_optical_power5(),directional,directional_distribution,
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
    if (params.optical_directional != 0u) {
        precise float3 gn = normalize(s.raw_world_normal * select(front_facing,1.0,-1.0));
        precise float variance = qcm_native_geometric_variance(gn,params.preview_optical_raster_filter_scale);
        precise float coat = character_optical_coat_roughness(a.local.smoothness,variance);
        precise float3 f0 = qcm_thin_reflectance(a.local.encoded_reflectance,a.local.color);
        precise float throughput = qcm_character_optical_coat_throughput(a.local.layer_coverage,
            coat,f0.g,thin_diffuse_color(a));
        alpha = 1.0 - (1.0 - alpha) * throughput;
    }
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
    float2 uv;
    SurfaceThinTransmissionAttributes a = evaluate_character_optical(s, side_response, uv);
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
    if (params.optical_directional != 0u) {
        precise float coat = character_optical_coat_roughness(a.local.smoothness,variance);
        precise float throughput = qcm_character_optical_coat_throughput(a.local.layer_coverage,
            coat,f0.g,thin_diffuse_color(a));
        alpha = 1.0 - (1.0 - alpha) * throughput;
    }
    qcm_ThinLightingResponse lighting = character_optical_lighting(s,a,roughness,f0,energy,side_response,uv,variance);
    precise float3 lit = lighting.specular + lighting.diffuse*thin_diffuse_color(a);
    if ((params.r85.x & (1u << 9u)) != 0u) {
        // Native PS3ec1 folds the first-layer emission into RGB before draw coverage.
        qcm_LocalUnitEmission emission = qcm_local_unit_emission(params.r85.x, params.r87.y,
            params.emissive_bit20_scale, params.emissive_scale, sample_emission(uv).rgb,
            all(isfinite(uv)), engine_emission_is_resident());
        if (!emission.valid) { discard; }
        lit += emission.value * a.local.layer_coverage;
    }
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
