float ff_receiver_normal(Surface s) {
#ifdef QCODEX_SLOT_SURFACE
    if (!s.front_facing && params.backface_normal != 0u) {
        return ff_pack_normal(-s.world_normal);
    }
#endif
    return ff_pack_normal(s.world_normal);
}

// 普通与分离绘制共享前两个附件。距离三通道分放在底色 alpha 和辅助纹理。
struct FFOpaque {
    float4 residual : SV_Target0;
    uint4 visibility : SV_Target1;
    float4 diffuse : SV_Target2;
    float4 albedo : SV_Target3;
    float2 auxiliary : SV_Target4;
    uint owner : SV_Target5;
};

// 可见性身份以视图内的材质、绘制、实例、图元四元组表达。全零保留给背景。
#if defined(FF_SLOT_FOUR_SAMPLES) && !defined(FF24)
// 接收深度逐样本写入。每次只评估对应的一位，等深主色继承覆盖。
uint4 ff_prepass(VertexOutput input, bool front : SV_IsFrontFace, uint primitive : SV_PrimitiveID,
                 uint sample_id : SV_SampleIndex, out float2 receiver : SV_Target1,
                 out uint coverage : SV_Coverage) : SV_Target0 {
    Surface s = engine_surface(input, front);
    receiver = float2(input.clip_position.z, ff_receiver_normal(s));
    coverage = 1u << sample_id;
    if (params.use_coverage != 0u) {
        float2 uv = slot_primary_uv(s.uv);
        float2 dx = ddx_fine(uv);
        float2 dy = ddy_fine(uv);
        float2 coord = slot_primary_uv(EvaluateAttributeAtSample(input.uv, sample_id));
        float red = sample_coverage_grad(coord, dx, dy).r;
        float cutoff = 128.0 / 255.0;
        if (params.coverage_response == 1u) {
            // 固定分辨率预览取单位增益系数。低分辨率越过极点时保留源遮罩。
            float gain = ff_mask_gain(uv, 1.0);
            red *= gain > 0.0 ? gain : 1.0;
#ifdef FF_TEMPORAL_COVERAGE
            cutoff = ff_mask_threshold(floor(input.clip_position.xy) + 0.5);
#endif
        }
        if (slot_coverage(red, max(length(dx), length(dy)), s.color.a, cutoff) == 0.0) {
            coverage = 0u;
        }
    }
    return engine_fragment_visibility(input.instance_index, primitive);
}
#else
uint4 ff_prepass(VertexOutput input, bool front : SV_IsFrontFace, uint primitive : SV_PrimitiveID,
                 out float2 receiver : SV_Target1) : SV_Target0 {
    Surface s = engine_surface(input, front);
    receiver = float2(input.clip_position.z, ff_receiver_normal(s));
    if (params.engine_alpha_cutoff >= 0.0 && engine_opacity(evaluate_material(s)) < params.engine_alpha_cutoff) {
        discard;
    }
    return engine_fragment_visibility(input.instance_index, primitive);
}

#endif

FFOpaque ff_shade_opaque(VertexOutput input, bool front, uint primitive, FFVisibility visibility) {
    Surface s = engine_surface(input, front);
    float4 profile = 0;
#ifdef QCODEX_SLOT_SURFACE
    MaterialAttributes attributes = slot_surface(s, profile);
#else
    MaterialAttributes attributes = evaluate_material(s);
#endif
    MaterialSurfaceResponse response = engine_response(s, attributes);
    FFOpaque output = (FFOpaque)0;
    output.residual.a = 1.0;
    float mode = frame.environment.w;
    if (mode == 7.0 || mode == 11.0) {
        output.diffuse = 0.0;
        output.residual.rgb = mode == 7.0 ? visibility.factors.xxx : visibility.factors.yyy;
    } else if (mode >= 1.0 && mode <= 6.0) {
        output.diffuse = 0.0;
        output.residual.rgb = engine_highlight(engine_debug(s, attributes, mode));
    } else {
        float3 distance = profile.rgb;
        float3 transmission = 0.0;
#ifdef QCODEX_SLOT_SURFACE
        if (profile.a > 0.0) {
            float3 albedo = saturate(response.diffuse);
            if (params.tint_distance != 0u) {
                float peak = max(albedo.r, max(albedo.g, albedo.b));
                // 请求 18/22 使用浮点位近似倒数。距离附件与透射共用调制结果。
                distance *= peak > 0.0 ? albedo * asfloat(2129859010 - asint(peak)) : 0.0;
            }
            float3 q = albedo - 0.33;
            float3 x = profile.a * (3.5 + 100.0*q*q*q*q) / max(distance, 0.00006103515625);
            transmission = 0.25 * exp(-x) + 0.75 * exp(-x / 3.0);
        }
#endif
        FFContributions light = ff_lighting(s, response, uint2(input.clip_position.xy), visibility, transmission, profile.a > 0.0);
        if (any(distance > 0.0)) {
            float3 encoded = max(distance * 0.5, 1.0/255.0);
            float3 a = sqrt(saturate(response.diffuse));
            output.albedo = float4(a, encoded.x);
            output.auxiliary = encoded.yz;
            output.residual.rgb = engine_highlight(light.residual);
            output.diffuse = float4(min(light.coefficient * a, 32255.0) * (1.0 - 0.24 * float(draw.state.x)),
                                    input.clip_position.w);
#ifdef QCODEX_SLOT_SURFACE
            // 同一视图允许两种邻域策略。倒数深度的符号携带策略，模长保持原值。
            if (params.diffusion_mis != 0u) output.diffuse.w = -output.diffuse.w;
#endif
        } else {
            output.residual.rgb = engine_highlight(light.residual + light.coefficient * response.diffuse);
        }
    }
    output.visibility = engine_fragment_visibility(input.instance_index, primitive);
    // 每个网格在本视图只选一个实例程序。相同网格的后续图元也会覆盖全部分量。
    output.owner = output.visibility.y;
    return output;
}

// 混合绘制中普通表面直接写 HDR，保留标准表面的覆盖和可见性合同。
EngineFragmentOutput ff_shade_direct(VertexOutput input, bool front, FFVisibility visibility) {
    Surface s = engine_surface(input, front);
    MaterialAttributes a = evaluate_material(s);
    float opacity = engine_opacity(a);
    float dx = ddx(opacity);
    float dy = ddy(opacity);
    float mode = frame.environment.w;
    float3 color;
    if (mode == 7.0 || mode == 11.0) {
        color = mode == 7.0 ? visibility.factors.xxx : visibility.factors.yyy;
    } else if (mode >= 1.0 && mode <= 6.0) {
        color = engine_debug(s, a, mode);
    } else {
        MaterialSurfaceResponse response = engine_response(s, a);
        FFContributions light = ff_lighting(s, response, uint2(input.clip_position.xy), visibility);
        color = light.residual + light.coefficient * response.diffuse;
    }
    uint coverage = 0xffffffffu;
    if (params.engine_alpha_cutoff >= 0.0) {
        coverage = engine_coverage(opacity, dx, dy, params.engine_alpha_cutoff);
        if (coverage == 0u) discard;
    }
    float alpha = (params.engine_material_flags & 1u) != 0u ? saturate(opacity) : 1.0;
    float3 rgb = engine_highlight(color);
    if (params.engine_material_flags & 8u) rgb *= alpha;
    return EngineFragmentOutput_make(float4(rgb, alpha), coverage);
}

// 未参与相机预通道的表面必须查询自身位置，不能借用后方几何的可见性。
FFVisibility ff_unpaired_sun(VertexOutput input, bool front) {
    Surface surface = engine_surface(input, front);
    FFVisibility result = (FFVisibility)0;
    result.factors = float2(ff_sun_visibility(surface.world_position, ff_receiver_normal(surface)), 1.0);
    return result;
}

[earlydepthstencil]
FFOpaque ff_opaque(VertexOutput input, bool front : SV_IsFrontFace, uint primitive : SV_PrimitiveID) {
    return ff_shade_opaque(input, front, primitive, ff_unpaired_sun(input, front));
}

EngineFragmentOutput ff_direct(VertexOutput input, bool front : SV_IsFrontFace) {
    return ff_shade_direct(input, front, ff_unpaired_sun(input, front));
}

[earlydepthstencil]
FFOpaque ff_paired_opaque(VertexOutput input, bool front : SV_IsFrontFace, uint primitive : SV_PrimitiveID,
                          uint sample_id : SV_SampleIndex) {
    return ff_shade_opaque(input, front, primitive, ff_read_visibility(input.clip_position, sample_id));
}

EngineFragmentOutput ff_paired_direct(VertexOutput input, bool front : SV_IsFrontFace, uint sample_id : SV_SampleIndex) {
    return ff_shade_direct(input, front, ff_read_visibility(input.clip_position, sample_id));
}
