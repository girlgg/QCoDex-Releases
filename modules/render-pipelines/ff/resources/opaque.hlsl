#ifdef FF_MODEL_VISIBILITY
// 模型额外坐标随已有顶点合同传递。缺页或零字由 VS 直接输出几何法线。
VertexOutput ff_visibility_vertex(VertexInput input) {
    VertexOutput v = engine_vertex_values(input);
    if (params.self_visibility_components == 0u) return v;
    v.uv_normal2.xyz = v.world_normal;
    if (params.self_visibility_components == 5u && input.texcoords_23.z > 0.0) {
        float2 xy = (input.texcoords_23.zw - float2(1,0)) * (2.0 / 511.0) - 1.0;
        float z = 1.0 - abs(xy.x) - abs(xy.y);
        xy += select(xy > 0.0, -1.0.xx, 1.0.xx) * max(-z, 0.0);
        input.normal = normalize(float3(xy, z));
        float3 unused_position, axis, unused_tangent;
        engine_skin_values(input, unused_position, axis, unused_tangent);
        float3x3 basis = engine_columns3(input.normal0.xyz, input.normal1.xyz, input.normal2.xyz);
        v.uv_normal2.xyz = normalize(mul(frame.model, float4(mul(basis, axis), 0.0)).xyz);
    }
    return v;
}
#endif

float ff_receiver_normal(Surface s) {
#ifdef QCODEX_SLOT_SURFACE
    if (!s.front_facing && params.backface_normal != 0u) {
        return ff_pack_normal(-s.world_normal);
    }
#endif
    return ff_pack_normal(s.world_normal);
}

// RG32F 的法线整数在 [1,65536]，半单位精确可表示。其他消费者按 uint 截取原法线。
float ff_prepass_normal(Surface s, float blocked) {
#ifdef FF_WORLD_MARK_RECEIVER
    return ff_receiver_normal(s) + (blocked == 0.0 ? 0.5 : 0.0);
#else
    return ff_receiver_normal(s);
#endif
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

#if defined(FF_SLOT_COVERAGE) && !defined(FF24)
// 单样本与四样本共用遮罩响应。导数取自像素中心，实际采样位置由光栅化样本提供。
bool ff_camera_mask(Surface s, float2 sample_uv, float2 pixel) {
    float2 uv = slot_primary_uv(s.uv);
    float2 coord = slot_primary_uv(sample_uv);
    if (params.coverage_response == 4u) {
        uv = saturate(uv);
        coord = saturate(coord);
    }
    float2 dx = ddx_fine(uv);
    float2 dy = ddy_fine(uv);
    float red = sample_coverage_grad(coord, dx, dy).r;
    float cutoff = 128.0 / 255.0;
    if (params.coverage_response == 1u || params.coverage_response == 4u) {
        red *= ff_preview_mask_gain(uv, 1.0);
#ifdef FF_TEMPORAL_COVERAGE
        cutoff = ff_mask_threshold(floor(pixel) + 0.5);
#endif
    }
    return slot_coverage(red, max(length(dx), length(dy)), s.color.a, cutoff,
                         slot_coverage_factor(slot_primary_uv(sample_uv), s.model_position)) != 0.0;
}
#endif

// 可见性身份以视图内的材质、绘制、实例、图元四元组表达。全零保留给背景。
#if defined(FF_SLOT_FOUR_SAMPLES) && !defined(FF24)
// 接收深度逐样本写入。每次只评估对应的一位，等深主色继承覆盖。
uint4 ff_prepass(VertexOutput input, bool front : SV_IsFrontFace, uint primitive : SV_PrimitiveID,
                 uint sample_id : SV_SampleIndex, out float2 receiver : SV_Target1,
                 out uint coverage : SV_Coverage) : SV_Target0 {
    Surface s = engine_surface(input, front);
    receiver = float2(input.clip_position.z, ff_prepass_normal(s, input.blocks_marks));
    coverage = 1u << sample_id;
    if (params.use_coverage != 0u) {
        if (!ff_camera_mask(s, EvaluateAttributeAtSample(input.uv, sample_id), input.clip_position.xy)) {
            coverage = 0u;
        }
    }
    return engine_fragment_visibility(input.instance_index, primitive);
}
#else
uint4 ff_prepass(VertexOutput input, bool front : SV_IsFrontFace, uint primitive : SV_PrimitiveID,
                 out float2 receiver : SV_Target1) : SV_Target0 {
    Surface s = engine_surface(input, front);
    receiver = float2(input.clip_position.z, ff_prepass_normal(s, input.blocks_marks));
#if defined(FF_SLOT_COVERAGE) && !defined(FF24)
    if (params.use_coverage != 0u && !ff_camera_mask(s, s.uv, input.clip_position.xy)) {
        discard;
    }
#else
    if (params.engine_alpha_cutoff >= 0.0 && engine_opacity(evaluate_material(s)) < params.engine_alpha_cutoff) {
        discard;
    }
#endif
    return engine_fragment_visibility(input.instance_index, primitive);
}

#endif

// 未配对不透明世界只为印记生成接收面，不写主相机深度和可见性。
float2 ff_mark_receiver(VertexOutput input, bool front : SV_IsFrontFace) : SV_Target0 {
    return float2(input.clip_position.z, ff_receiver_normal(engine_surface(input, front)) + (input.blocks_marks == 0.0 ? 0.5 : 0.0));
}

#ifdef FF_IMPACT_RECEIVER
#ifdef FF_MULTISAMPLE
[[vk::binding(180,0)]] Texture2DMS<float4> impact_color;
[[vk::binding(181,0)]] Texture2DMS<float4> impact_normal;
[[vk::binding(182,0)]] Texture2DMS<float4> impact_surface;
#else
[[vk::binding(180,0)]] Texture2D<float4> impact_color;
[[vk::binding(181,0)]] Texture2D<float4> impact_normal;
[[vk::binding(182,0)]] Texture2D<float4> impact_surface;
#endif
void apply_impact(inout MaterialSurfaceResponse response, uint2 pixel, uint sample_id) {
#ifdef FF_MULTISAMPLE
    float4 c=impact_color.Load(pixel,sample_id);
    float4 n=impact_normal.Load(pixel,sample_id);
    float4 surface=impact_surface.Load(pixel,sample_id);
#else
    float4 c=impact_color.Load(int3(pixel,0));
    float4 n=impact_normal.Load(int3(pixel,0));
    float4 surface=impact_surface.Load(int3(pixel,0));
#endif
    response.diffuse=response.diffuse*(1-c.a)+c.rgb;
    response.f0 = response.f0 * (1 - c.a) + surface.r;
    if (n.a > 0) {
        response.normal = normalize(response.normal * (1 - n.a) + n.xyz);
        response.roughness = response.roughness * (1 - n.a) + (n.a - surface.g);
    }
}
#endif

// 普通模型实例只调制已组装的表面，A 不参与通用镂空或透明判定。
void ff_instance_response(VertexOutput input, inout MaterialAttributes attributes) {
#ifdef QCODEX_INSTANCE_RESPONSE
    attributes.diffuse *= input.instance_color.rgb;
    if ((params.instance_response & 2u) != 0u) {
        attributes.emission *= input.instance_emission.rgb * input.instance_emission.w;
    }
#endif
}

FFOpaque ff_shade_opaque(VertexOutput input, bool front, uint primitive, FFVisibility visibility, uint sample_id) {
    Surface s = engine_surface(input, front);
    float4 profile = 0;
#ifdef QCODEX_SLOT_SURFACE
    MaterialAttributes attributes = slot_surface(s, profile);
#else
    MaterialAttributes attributes = evaluate_material(s);
#endif
    ff_instance_response(input, attributes);
    MaterialSurfaceResponse response = engine_response(s, attributes);
#ifdef FF_IMPACT_RECEIVER
    apply_impact(response, uint2(input.clip_position.xy), sample_id);
#endif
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
EngineFragmentOutput ff_shade_direct(VertexOutput input, bool front, FFVisibility visibility, uint sample_id) {
    Surface s = engine_surface(input, front);
    MaterialAttributes a = evaluate_material(s);
    ff_instance_response(input, a);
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
#ifdef FF_IMPACT_RECEIVER
        apply_impact(response, uint2(input.clip_position.xy), sample_id);
#endif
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

#ifdef FF_EXTINCTION
// 同一颜色附件。第二个混合源携带每通道消光，不是场景纹理或第二个 RT。
struct FFBlendSources {
    [[vk::location(0), vk::index(0)]] float4 radiance : SV_Target0;
    [[vk::location(0), vk::index(1)]] float4 extinction : SV_Target1;
};

FFBlendSources ff_blend_sources(VertexOutput input, bool front) {
    Surface s = engine_surface(input, front);
    MaterialAttributes a = evaluate_material(s);
    MaterialSurfaceResponse response = engine_response(s, a);
    float4 optical = slot_optical_depth(slot_primary_uv(s.uv));
    float nv = saturate(dot(normalize(response.normal), s.view_dir));
    float gloss = ff_gloss(s, response.roughness);
    float4 lut = ff_energy.SampleLevel(ff_linear_clamp, (float2(nv, gloss) * 63.0 + 0.5) / 64.0, 0);
    float2 fit = lerp(lut.zw, lut.xy, saturate(optical.a * optical.a));
    // 单 HDR 的间接镜面和消光共用同一厚度插值结果，避免以普通不透明响应重复查表。
    float3 reflectance = response.f0 * fit.x + fit.y;
    float fraction = ff_diffuse_fraction(reflectance);
    float3 transmittance = exp(-optical.rgb * (optical.a / max(nv, 0.001))) * float3(optical.rgb < 127.0);
    float weight = saturate(engine_opacity(a));
    float3 extinction = (1.0 - transmittance * fraction) * weight * weight;

    FFVisibility visibility = ff_unpaired_sun(input, front);
    FFContributions light = ff_lighting_with_response(s, response, uint2(input.clip_position.xy), visibility,
        reflectance, 0.0, false);
    float3 radiance = light.residual + light.coefficient * response.diffuse * (1.0 - transmittance);
    if (params.extinction_mode == 3u) {
        // 显式读取当前场景的请求已在第一源合成背景，第二源恒为一，避免再叠加一次。
        radiance += scene_sample(scene_uv(s.world_position)) * (1.0 - weight * (1.0 - transmittance * fraction));
        extinction = 1.0;
    }
    float mode = frame.environment.w;
    if (mode >= 1.0 && mode <= 6.0) radiance = engine_debug(s, a, mode);
    if (mode == 7.0 || mode == 11.0) radiance = mode == 7.0 ? visibility.factors.xxx : visibility.factors.yyy;
    FFBlendSources result;
    result.radiance = float4(min(engine_highlight(radiance * weight), 32255.0), 0.0);
    result.extinction = float4(extinction, 0.0);
    return result;
}

float4 ff_single_source(VertexOutput input, bool front : SV_IsFrontFace) : SV_Target0 {
    FFBlendSources result = ff_blend_sources(input, front);
    float alpha = dot(result.extinction.rgb, 1.0 / 3.0);
    if (all(result.radiance.rgb <= 1.0 / 16384.0) && alpha <= 1.0 / 16384.0) discard;
    return float4(result.radiance.rgb, alpha);
}

FFBlendSources ff_dual_source(VertexOutput input, bool front : SV_IsFrontFace) {
    FFBlendSources result = ff_blend_sources(input, front);
    if (all(max(result.radiance.rgb, result.extinction.rgb) <= 1.0 / 16384.0)) discard;
    return result;
}
#endif

[earlydepthstencil]
FFOpaque ff_opaque(VertexOutput input, bool front : SV_IsFrontFace, uint primitive : SV_PrimitiveID) {
    return ff_shade_opaque(input, front, primitive, ff_unpaired_sun(input, front), 0);
}

EngineFragmentOutput ff_direct(VertexOutput input, bool front : SV_IsFrontFace) {
    return ff_shade_direct(input, front, ff_unpaired_sun(input, front), 0);
}

#ifdef FF_IMPACT_RECEIVER
[earlydepthstencil]
FFOpaque ff_mark_opaque(VertexOutput input, bool front : SV_IsFrontFace, uint primitive : SV_PrimitiveID,
                        uint sample_id : SV_SampleIndex) {
    return ff_shade_opaque(input, front, primitive, ff_unpaired_sun(input, front), sample_id);
}
EngineFragmentOutput ff_mark_direct(VertexOutput input, bool front : SV_IsFrontFace, uint sample_id : SV_SampleIndex) {
    return ff_shade_direct(input, front, ff_unpaired_sun(input, front), sample_id);
}
#endif

[earlydepthstencil]
FFOpaque ff_paired_opaque(VertexOutput input, bool front : SV_IsFrontFace, uint primitive : SV_PrimitiveID,
                          uint sample_id : SV_SampleIndex) {
    return ff_shade_opaque(input, front, primitive, ff_read_visibility(input.clip_position, sample_id), sample_id);
}

EngineFragmentOutput ff_paired_direct(VertexOutput input, bool front : SV_IsFrontFace, uint sample_id : SV_SampleIndex) {
    return ff_shade_direct(input, front, ff_read_visibility(input.clip_position, sample_id), sample_id);
}
