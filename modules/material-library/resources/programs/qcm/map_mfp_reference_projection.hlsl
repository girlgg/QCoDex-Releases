// Exact program IO and complete value records.

SurfaceLitSide qcm30_reference_side_local(float3 rgb, uint4 words, uint4 r86, uint4 r87, uint4 r90, uint4 r93);
SurfaceLitAttributes qcm30_reference_attributes(Surface s, qcm_map_layer layer, SurfaceLitSide side, uint4 prefix_words);
SurfaceLitAttributes qcm30_reference_invalid(Surface s);
SurfaceLitAttributes evaluate_material(Surface s);
float3 qcm2ecc_reference_mfp_backlight(qcm_map_layer local, uint4 words, uint4 r86, uint4 r87, float4 side_sample, uint4 prefix_words);
// One native layer ABI with distinct latent-side and direct-transmission outputs.
// Four nullable joints and twenty-seven coupled raw classes are checked independently.
// Requires existing Surface/SurfaceLitSide/SurfaceLitAttributes + qcm_map_layers library.
// NoScreen/NoGlint/ordinary-frame/time0/NoOverlay are explicit offline policies,
// not recovered native writers. Full raw and all192 Native input obligations
// remain even where this output projection does not evaluate MFP/glint lanes.

SurfaceLitSide qcm30_reference_side_local(float3 rgb, uint4 words, uint4 r86, uint4 r87, uint4 r90, uint4 r93) {
    // Original1557/1560/1586..1617: mask14/16/17/18 enters this block.
    // The latent colour is independent of material17. All actualsource material
    // 17/18 clear; shape/amount/retro are0 by original branches, not hardcoded
    // because a texture was missing. r86/r90 remain strictly replayed typedraw.
    precise float3 side_rgb = ((float3)(0.0));
    if ((words.x & 0x74000u) != 0u) {
        precise float luminance = dot(rgb, float3(0.2125999927520752, 0.7152000069618225, 0.0722000002861023));
        precise float3 normalized_rgb = ((float3)(1.0));
        if (luminance > 0.00000011899999918796311) {
            precise float reciprocal = 1.0 / luminance;
            normalized_rgb = saturate(reciprocal * rgb);
        }
        precise float3 packed_rgb = qcm_map_layer_packed3(r93.y);
        precise float tint = qcm_map_layer_byte(r87.x, 3u);
        side_rgb = packed_rgb + (normalized_rgb - packed_rgb) * tint;
    }
    // Original2232..2236: execution17, not material17. Retained in IWLit
    // direct and environment rough-diffuse consumers even when amount0.
    precise float presence = select(qcm_map_layer_bit(words.y, 17u), 1.0, 0.0);
    return SurfaceLitSide_make(side_rgb, 0.0, 0.0, presence, 0.0, false);
}

SurfaceLitAttributes qcm30_reference_attributes(Surface s, qcm_map_layer layer, SurfaceLitSide side, uint4 prefix_words) {
    // The caller retains original actualcount1/2, threshold and weight, and
    // uses qcm_map_layer_blend and qcm_map_layer_side_blend. Never clampcount.
    precise float z = 1.0 - 0.6000000238418579 * dot(layer.xy, layer.xy);
    precise float3 normal = qcm_map_layer_world_normal(s, layer.xy, z, 1u, prefix_words);
    // No original T77/T78.A/thickness/ready/directBurley consumer in PS2610.
    // This is screen-only MFP projected away under independent NoScreen.
    // NoGlint gives native mergefactor1 and cannot erase NativeT80 obligation.
    return SurfaceLitAttributes_make(layer.rgb, layer.s, layer.g, normal, true, layer.o, layer.e,
        1.0, ((float3)(0.0)), 1.0, ((float3)(0.0)), ((float3)(0.0)), ((float3)(0.0)),
        ((float4)(0.0)), ((float4)(0.0)), side);
}


SurfaceLitAttributes qcm30_reference_invalid(Surface s) {
    SurfaceLitAttributes a = surface_lit_defaults(s);
    a.albedo = float3(1.0, 0.0, 1.0);
    return a;
}

SurfaceLitAttributes evaluate_material(Surface s) {
    if (params.source_mode != 0u || params.face_policy != 1u
        || params.weight_uses_vertex_color != 1u
        || params.reference_screen_policy != 1u
        || params.reference_glint_policy != 1u
        || params.reference_frame_policy != 1u
        || params.reference_transmission_policy > 1u
        || (params.reference_transmission_policy == 1u && params.layer_count != 1.0)
        || (params.layer_count != 1.0 && params.layer_count != 2.0)
        || !qcm_map_layer_active(params.constant_registers[85])) {
        return qcm30_reference_invalid(s);
    }
    // Original count1/2 and all raw words remain unchanged. T78/T80/T81 are
    // mandatory host obligations even where this explicit projection does
    // not evaluate their screen-only/glint-only numeric contribution.
    precise float2 uv0 = qcm_map_layer_uv(s.uv, params.l0_uv, params.constant_registers[85],
        params.constant_registers[86], params.constant_registers[89], params.l0_atlas_phase);
    // Native eight-graph domain has no T73/T76 consumer and literal E0.
    // These helper dummy arguments belong only to those unconsumed branches.
    qcm_map_layer local0 = qcm_map_layer_local(params.constant_registers[85], params.constant_registers[86],
        params.constant_registers[87], params.constant_registers[88], params.constant_registers[89],
        sample_l0_color(uv0), sample_l0_normal(uv0),
        ((float4)(1.0)), ((float4)(0.0)));
    qcm_map_layer accumulator = qcm_map_layer_source_frame(local0, params.constant_registers[85],
        s.normal_transforms[0], 0u, params.source_mode);
    SurfaceLitSide side = qcm30_reference_side_local(local0.rgb, params.constant_registers[85],
        params.constant_registers[86], params.constant_registers[87], params.constant_registers[90], params.constant_registers[93]);
    if (params.reference_transmission_policy == 1u) {
        // The provider requires exact PS37c5/count1/clear22. Original T78 RGBA
        // supplies material-local MFP and thickness. NoScreen leaves direct T live.
        SurfaceLitAttributes attributes = qcm30_reference_attributes(s, accumulator, side, params.constant_registers[8]);
        attributes.direct_back_transmission = qcm2ecc_reference_mfp_backlight(local0,
            params.constant_registers[85], params.constant_registers[86], params.constant_registers[87],
            sample_l0_side(uv0), params.constant_registers[8]);
        return attributes;
    }
    if (params.layer_count == 2.0 && qcm_map_layer_active(params.constant_registers[96])) {
        precise float2 uv1 = qcm_map_layer_uv(s.uv, params.l1_uv, params.constant_registers[96],
            params.constant_registers[97], params.constant_registers[100], params.l1_atlas_phase);
        qcm_map_layer local1 = qcm_map_layer_local(params.constant_registers[96], params.constant_registers[97],
            params.constant_registers[98], params.constant_registers[99], params.constant_registers[100],
            sample_l1_color(uv1), sample_l1_normal(uv1),
            ((float4)(1.0)), ((float4)(0.0)));
        qcm_map_layer current = qcm_map_layer_source_frame(local1, params.constant_registers[96],
            s.normal_transforms[0], 1u, params.source_mode);
        SurfaceLitSide current_side = qcm30_reference_side_local(local1.rgb, params.constant_registers[96],
            params.constant_registers[97], params.constant_registers[98], params.constant_registers[101], params.constant_registers[104]);
        // Material10 is clear in all admitted sources, so no T74 mask input.
        // Height T75 keeps its original selected UV and gate T81 uses primary.
        precise float weight = qcm_map_layer_weight(s.color, params.constant_registers[96].x, 1u,
            sample_l1_gate(s.uv).r, 1.0, sample_l1_height(uv1).r,
            params.constant_registers[97].w, params.weight_uses_vertex_color);
        if (weight >= 0.003921568859368563) {
            accumulator = qcm_map_layer_blend(accumulator, current,
                params.constant_registers[96].x, weight);
            side = qcm_map_layer_side_blend(side, current_side, params.constant_registers[96],
                weight, params.source_mode);
        }
    }
    return qcm30_reference_attributes(s, accumulator, side, params.constant_registers[8]);
}


float3 qcm2ecc_reference_mfp_backlight(qcm_map_layer local, uint4 words, uint4 r86, uint4 r87, float4 side_sample, uint4 prefix_words) {
    // Independently proved PS37c5 count1 direct material response,
    // prefix0.bit17 colour remap, and prefix1.bit22-clear Burley conversion.
    // Preserve native operands and multiplication order separately from
    // the generic preview diffuse calculation.
    precise float metal = saturate(local.s + -0.10000000149011612) * 1.1111111640930176;
    precise float3 diffuse = saturate(saturate(1.0 - metal) * local.rgb);
    precise float3 mfp = ((float3)(0.0));
    if (qcm_map_layer_bit(words.x, 16u)) {
        precise float3 colour = select(qcm_map_layer_bit(words.x, 24u), side_sample.rgb, ((float3)(side_sample.g)));
        precise float scale = float((r86.z >> 16u) & 255u) * 0.007843137718737125;
        mfp = colour * scale;
    }
    if (qcm_map_layer_bit(prefix_words.x, 17u)) {
        precise float peak = max(diffuse.r, max(diffuse.g, diffuse.b));
        precise float reciprocal = 0.0;
        if (peak > 0.0) {
            reciprocal = asfloat(2129859010 - asint(peak));
        }
        mfp = (diffuse * mfp) * reciprocal;
    }
    precise float thickness = 0.003921568859368563;
    if (qcm_map_layer_bit(words.x, 14u)) {
        precise float scale = float2(f16tof32(((r87.z << 4u) & 32752u) & 65535u), f16tof32(((r87.z << 4u) & 32752u) >> 16u)).x;
        thickness = max(side_sample.a * scale, 0.003921568859368563);
    }
    precise float3 offset = diffuse + ((float3)(-0.33000001311302185));
    precise float3 squared = offset * offset;
    precise float3 fourth = squared * squared;
    precise float3 q = (fourth * 100.0 + ((float3)(3.5))) / max(mfp, ((float3)(0.00006103515625)));
    precise float first_scale = thickness * -1.4426950216293335;
    precise float second_scale = thickness * -0.48089835047721863;
    return exp2(q * second_scale) * 0.75 + exp2(q * first_scale) * 0.25;
}