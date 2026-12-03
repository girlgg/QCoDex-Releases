// Complete value records and forward-used function declarations.
struct F323MediumMrt {
 float3 target0 : SV_Target0;float3 target1 : SV_Target1;
 float4 u6 : SV_Target2;float2 u7 : SV_Target3;
 uint coverage : SV_Coverage;float depth : SV_Depth;
};
bool f323_source_inputs_resident();
SurfaceLitAttributes f323o_previous_material(Surface s);
qcm_F323OpticalMaterial f323o_material_packet(SurfaceLitAttributes a);
SurfaceLitAttributes evaluate_material(Surface s);
uint evaluate_coverage(Surface s, SurfaceLitAttributes a);
uint3 f323_query_2d(Texture2D<float4> image, uint mip) {
    uint width, height, levels; image.GetDimensions(mip, width, height, levels);
    return uint3(width, height, levels);
}
uint f323_status_count() { uint count, stride; engine_preparation_f323_medium_status.GetDimensions(count, stride); return count; }
uint f323_status_or(uint word, uint flags) { uint previous; InterlockedOr(engine_preparation_f323_medium_status[word], flags, previous); return previous; }
bool f323_source_inputs_resident() {
    bool ready = frame.light_count.y != 0u && engine_l0_gate_is_resident()
        && (!qcm_lay_bit(params.l0_words.x,7u) || engine_l0_color_is_resident())
        && (!qcm_lay_bit(params.l0_words.x,8u) || engine_l0_normal_is_resident())
        && (!qcm_lay_bit(params.l0_words.x,12u) || engine_l0_tint_mask_is_resident())
        && ((params.l0_words.x&507904u)==0u || engine_l0_side_is_resident())
        && (!qcm_lay_bit(params.l0_words.x,9u) || engine_source_emission_sample_is_resident())
        && (params.engine_alpha_cutoff<0.0 || engine_l0_opacity_mask_is_resident());
    if (params.active_count>1u) {
        ready = ready && engine_l1_gate_is_resident()
            && (!qcm_lay_bit(params.l1_words.x,7u) || engine_l1_color_is_resident())
            && (!qcm_lay_bit(params.l1_words.x,8u) || engine_l1_normal_is_resident())
            && (!qcm_lay_bit(params.l1_words.x,12u) || engine_l1_tint_mask_is_resident())
            && (!qcm_lay_bit(params.l1_words.x,10u) || engine_l1_mask_is_resident())
            && ((params.l1_words.x&507904u)==0u || engine_l1_side_is_resident());
    }
    if (params.active_count>2u) {
        ready = ready && engine_l2_gate_is_resident()
            && (!qcm_lay_bit(params.l2_words.x,7u) || engine_l2_color_is_resident())
            && (!qcm_lay_bit(params.l2_words.x,8u) || engine_l2_normal_is_resident())
            && (!qcm_lay_bit(params.l2_words.x,12u) || engine_l2_tint_mask_is_resident())
            && (!qcm_lay_bit(params.l2_words.x,10u) || engine_l2_mask_is_resident())
            && ((params.l2_words.x&507904u)==0u || engine_l2_side_is_resident());
    }
    if (!qcm_lay_bit(params.l0_words.x,9u)) {
        ready = ready && ((params.c8.x&0x80000000u)==0u || engine_post_prefix104_is_resident())
            && ((params.c8.y&1u)==0u || engine_post_prefix108_is_resident())
            && ((params.c8.y&6u)!=6u || engine_post_prefix112_is_resident());
    }
    return ready;
}

SurfaceLitAttributes f323o_previous_material(Surface s) {
    // Compatibility preview preserves the old default local output. Strict
    // source execution requires independently supplied native frame services.
    if (params.native_surface_enable == 0u) { return qcm_f323i_legacy_material(s); }
    if (params.native_surface_enable != 1u || !f323_source_inputs_resident()) {
        SurfaceLitAttributes invalid = surface_lit_defaults(s); invalid.material_valid = false; return invalid;
    }
    // Native emission is an instance feature, not a material-key/profile selector.
    if (qcm_lay_bit(params.l0_words.x, 9u)) { return qcm_f323e_source_material(s); }
    return qcm_f323p_source_material(s);
}

// Optical continuation of the native surface producer; local preview remains the default.
qcm_F323OpticalMaterial f323o_material_packet(SurfaceLitAttributes a) {
 return qcm_F323OpticalMaterial_make(a.f323_cd,a.f323_f0,a.f323_mfp,a.normal,
  a.smoothness,a.occlusion,a.f323_film,a.f323_amount,a.f323_side_weight,
  a.f323_threshold,a.f323_exec17,a.f323_loop_coverage);
}
SurfaceLitAttributes evaluate_material(Surface s) {
 if (params.f323_optical_mode==0u) {return f323o_previous_material(s);}
 // Uniform mode dispatch, then all six coarse derivative lanes before any material/finite return.
 precise float face_sign = select(s.front_facing, 1.0, -1.0); // Original %204/205..207, preview VS endpoint
 precise float3 raw = s.raw_world_normal*face_sign;
 precise float raw_l2 = dot(raw,raw);precise float raw_i = rsqrt(raw_l2);precise float3 unit_raw = raw*raw_i;
 precise float3 dx = ddx_coarse(unit_raw);precise float3 dy = ddy_coarse(unit_raw);
 SurfaceLitAttributes a = f323o_previous_material(s); // Exactly once: preserve all existing own producer/sample ordering
 a.f323_optical_own=true;a.f323_optical_direct=((float3)(0.0));
 if (params.f323_optical_mode!=1u || params.native_surface_enable!=1u
  ||!a.material_valid||!a.f323_own
  ||(((params.c8.z&1048576u)==0u||frame.light_count.x>0u)&&!engine_f323_optical_energy_is_resident())
  ||any(params.f323_optical_context_gate!=uint3(1u, 1u, 1u))
  ||any(params.f323_optical_sampler_gate!=uint3(1u, 1u, 1u))
  ||(params.f323_optical_scene24_x&19u)!=0u||params.f323_optical_scene724_x!=0u
  ||(params.f323_optical_frame_word&237632u)!=0u
  ||!qcm_f323o_finite(raw_l2)||raw_l2<=0.0) {
  a.material_valid=false;return a;
 }
 // Source t94 class/weather producer is unavailable. This is an authored pre-global cut, not native phi5411.
 qcm_F323OpticalMaterial m = f323o_material_packet(a);
 qcm_F323OpticalPlan f = qcm_f323o_frame(m,unit_raw,dx,dy,params.f323_optical_camera9_z,s.view_dir);
 if (!f.computed) {a.material_valid=false;return a;}
 // Independent immutable-file t42+40 reload: original bit20 true phi returns rho=0 without this sample.
 precise float prior_rho = 0.0;
 if ((params.c8.z&1048576u)==0u) {
  qcm_F323OpticalUV prior_plan = qcm_f323o_prior_uv(f);
  if (!prior_plan.computed) {a.material_valid=false;return a;}
  precise float4 prior_sample = f323_optical_energy_texture.SampleLevel(f323_optical_energy_sampler, prior_plan.uv, 0.0);
  precise float2 rho = qcm_f323o_prior_rho(prior_sample.ba);
  if (rho.y!=1.0) {a.material_valid=false;return a;}
  prior_rho=rho.x;
 }
 // Existing preview Light is a primitive, never a free completed BRDF/visibility/lighting packet.
 if (frame.light_count.x>1u) {a.material_valid=false;return a;}
 qcm_F323OpticalResult r = qcm_F323OpticalResult_make(true,0u,((float3)(0.0)),((float3)(0.0)));
 if (frame.light_count.x>0u) {
  LightGpu light = lights[0];
  if (light.source.w>0.5) {a.material_valid=false;return a;} // Point/tile/list/shadow producer not in this cut.
  precise float ll = dot(light.source.xyz,light.source.xyz);
  if (!qcm_f323o_finite(ll)||ll<=0.0) {a.material_valid=false;return a;}
  precise float3 l = light.source.xyz*rsqrt(ll); // Origin1 normalized scene82 primitive
  qcm_F323OpticalScene q = qcm_F323OpticalScene_make(params.f323_optical_scene82_w,params.f323_optical_scene84_zw,
   params.f323_optical_scene85_x,params.f323_optical_scene85_z,params.f323_optical_scene30_x,
   params.f323_optical_scene724_x,params.c8.y);
  qcm_F323OpticalPlan p = qcm_f323o_light_plan(m,f,q,l,light.radiance.xyz);
  if (!p.computed) {a.material_valid=false;return a;}
  if (!p.skipped) {
   precise float4 energy = f323_optical_energy_texture.SampleLevel(f323_optical_energy_sampler, p.light_uv, 0.0);
   r=qcm_f323o_light_finish(m,p,energy.ba,prior_rho);
   if (!r.computed) {a.material_valid=false;return a;}
  }
 }
 // Default optical projection remains the entire exact previous tail.
 if (params.f323_medium_enable==0u) {
 // Absence/skip still executes the finite source Cd/entity material consumer.
 qcm_F323OpticalDisplay coloured = qcm_f323o_material_finish(m,r,params.f323_optical_entity4);
 if (!coloured.computed) {a.material_valid=false;return a;}
 a.f323_optical_direct=coloured.rgb; // Source11047..49 consumed once, selected-contribution projection.
 return a;
 }
 a.f323_medium_own=true;
 if (params.f323_medium_enable!=1u||any(params.f323_medium_runtime_gate!=uint3(1u, 1u, 1u))
  ||params.f323_medium_camera9_xy.x!=1.0||params.f323_medium_camera9_xy.y!=0.0) {
  a.material_valid=false;a.f323_medium_issues=QCM_F323O_UNSUPPORTED;return a;
 }
 // Pre-global authored cut uses actual post.Side3598; it does not claim native phi4840.
 // The own packet is computed once. SV_Position.w is reciprocal clip W, not view distance.
 qcm_F323MediumPacket packet = qcm_f323m_packet(a.f323_side_colour,a.f323_loop_coverage,a.f323_tracking,a.f323_cd,
  s.fragment_position.w,params.f323_medium_camera8_z,params.f323_medium_scene133_z,
  float2(params.f323_medium_scene273_x, params.f323_medium_scene273_y));
 if (!packet.computed) {a.material_valid=false;a.f323_medium_issues=packet.issues;return a;}
 // Original pre-global class628 has only bits0/6/8; class601=false makes consumed mask129 zero.
 // Bits64/256 have independent original producers and are not claimed reconstructed here.
 qcm_F323MediumSplit split = qcm_f323m_split(m,r,params.f323_optical_entity4,packet,0u,params.c8);
 if (!split.computed) {a.material_valid=false;a.f323_medium_issues=split.issues;return a;}
 if (any(split.target0<((float3)(0.0)))||any(split.target1<((float3)(0.0)))) {
  a.material_valid=false;a.f323_medium_issues=QCM_F323O_DOMAIN;return a;
 }
 a.f323_medium_s=split.target0;a.f323_medium_d=split.target1;
 a.f323_medium_u6=packet.u6;a.f323_medium_u7=packet.u7;
 return a;
}

// Existing opaque-processing adapter. Four typed targets are the SAME invocation tuple;
// no independent f586 donor packet, no original UAV scheduling/alias assertion.
static const uint f323m_covered =0x80000000u;
static const uint f323m_d_valid =0x40000000u;
static const uint f323m_owner_issue =0x800000u;

// No independent aux-writing geometry replay: aux travels with S/D via four MRTs.
// This required generic geometry phase has no texture/atomic/material side effects.
void fs_f323_medium_preparation(VertexOutput input) {}
F323MediumMrt fs_f323_medium_mrt(VertexOutput input, bool front_facing : SV_IsFrontFace, uint sample_value : SV_SampleIndex) {
 if (params.f323_medium_enable==0u) {discard;}
 Surface s = engine_surface_at_sample(input,front_facing,sample_value);
 SurfaceLitAttributes a = evaluate_material(s); // each original pure producer/sample once per this authored replay invocation
 uint mask = 0xffffffffu;
 if (params.engine_alpha_cutoff>=0.0) {mask=evaluate_coverage(s,a);}
 if (sample_value>=4u||(mask&(1u<<sample_value))==0u) {discard;}
 uint2 viewport = engine_preparation_extent.viewport.xy;uint2 grid = engine_preparation_extent.grid.xy;
 if (frame.light_count.z!=4u||any(grid!=viewport*2u)||any(viewport==((uint2)(0u)))
  ||any(f323_query_2d(engine_scene_sample_depth, 0u).xy!=grid)
  ||!qcm_f323o_finite(s.fragment_position.z)||!qcm_f323o_finite(s.fragment_position.w)
  ||params.f323_medium_owner_ready!=1u) {discard;}
 qcm_F323MediumAddress address = qcm_f323m_address(s.fragment_position.xy,sample_value,params.f323_medium_camera9_xy,viewport);
 if (!address.computed) {discard;}
 // This adapter admits only camera9.x1/y0, therefore the source address and render pixel agree.
 uint2 gp = address.pixel*2u+uint2(sample_value&1u, sample_value>>1u);uint word = gp.y*grid.x+gp.x;
 if (word>=f323_status_count()) {discard;}
 precise float2 depth = engine_scene_sample_depth.Load(int3(((int2)(gp)), 0)).rg;
 if (!qcm_f323o_finite(depth.y)||depth.y!=s.fragment_position.z) {discard;}
 F323MediumMrt output = (F323MediumMrt)0;output.coverage=1u<<sample_value;output.depth=s.fragment_position.z;
 uint issues = a.f323_medium_issues;
 if (!a.material_valid||!a.f323_medium_own) {issues|=QCM_F323O_UNSUPPORTED;}
 uint old = f323_status_or(word, f323m_covered|issues);
 if ((old&f323m_covered)!=0u) {
  f323_status_or(word, f323m_owner_issue);return output;
 }
 if (issues!=0u) {return output;}
 f323_status_or(word, f323m_d_valid);
 output.target0=a.f323_medium_s;output.target1=a.f323_medium_d;
 // Target2 RGBA8_UNORM conversion owns quantized sqrtCd/R; target3 RG8_UNORM owns GB.
 // inactive original u6-unwritten is represented by the declared current-frame clear carrier only.
 output.u6=a.f323_medium_u6;output.u7=a.f323_medium_u7;
 return output;
}


uint evaluate_coverage(Surface s, SurfaceLitAttributes a) {
    precise float old_x = ddx(a.opacity);precise float old_y = ddy(a.opacity);
    uint old_mask = engine_coverage(a.opacity,old_x,old_y,params.engine_alpha_cutoff);
    // Uniform opt-in: profile0 does not execute any new resource read.
    if (params.coverage_kind==0u || params.prepass_coverage_profile==0u) {return old_mask;}
    if (params.prepass_coverage_profile!=1u
        ||!engine_prepass_mask_is_resident()||!engine_prepass_noise_is_resident()
        ||!qcm_f323pp_gate(params.prepass_scene_gate)
        ||!qcm_f323pp_gate(params.prepass_geometry_gate)
        ||!qcm_f323pp_gate(params.prepass_sampler_gate)
        ||!qcm_f323pp_gate(params.prepass_color_gate)
        ||!qcm_f323pp_gate(params.prepass_runtime_gate)
        ||frame.light_count.y==0u||frame.light_count.z!=4u) {return 0u;}
    // Coverage supports the depth-fade-off and 1x1 atlas branches. Runtime
    // descriptor and geometry endpoints still require explicit inputs.
    if ((params.c8.x&2097152u)!=0u||((params.l0_words.x>>4u)&7u)>5u
        ||params.prepass_descriptor_index>=params.prepass_scene510.x) {return 0u;}
    // Original descriptor identity branch only. Nonidentity recursive remap is
    // not replaced by a literal0 descriptor or capped iteration count.
    // Whole-draw finite center interpolation and cast-domain obligation is the
    // explicit geometry origin1 contract; this is not native VS qualification.
    precise float4 clip = mul(frame.view_projection, float4(s.world_position, 1.0));
    qcm_F323PPAddress address = qcm_f323pp_address(float3(clip.xy, clip.w),params.prepass_camera6,
        params.prepass_camera7.x,params.prepass_scene39.x);
    uint word71 = qcm_f323pp_word71(params.prepass_pipeline_yz.x,params.prepass_pipeline_yz.y,
        params.prepass_prepared65);
    qcm_F323PPFade fade = qcm_f323pp_fade(params.c8.y,params.prepass_prepared68,
        word71,params.prepass_entity_index,params.prepass_entity_words.x,
        params.prepass_entity_words.y,address.screen,params.prepass_camera6.zw,
        params.prepass_scene20,params.prepass_scene20flags,params.prepass_scene504_z);
    precise float scalar = qcm_f323pp_color_scalar(params.c8.x,params.l0_words.x,
        params.prepass_color_locator,params.prepass_color_word);
    qcm_F323PPUV uv = qcm_f323pp_uv(s.center_uv,params.l0_words,params.l0_r86,params.l0_r89,
        params.prepass_scene504_w);
    // Original Gather4 is before the threshold branch and before fine UV
    // derivatives; actual created array view must have64 layers and1 mip.
    uint4 view = engine_prepass_noise_view_info();
    // Uniform bound-shape check retains Native qualification and backend guard.
    if (any(view!=uint4(128u, 128u, 64u, 1u))) {return 0u;}
    // No failed packet substitutes a neutral coordinate. Finite valid inputs
    // execute raw coordinates; late checks reject unsupported/out-of-domain draws.
    precise float4 gathered = prepass_noise_texture.GatherRed(prepass_noise_sampler, float3(engine_physical_uv(address.uv,engine_texture_metrics.values[23]), float(int(address.layer))));
    precise float4 thresholds = qcm_f323pp_thresholds(gathered,params.prepass_scene39.y);
    precise float2 fine_x = ddx_fine(uv.value);precise float2 fine_y = ddy_fine(uv.value);
    precise float2 dx = float2(params.prepass_camera7.y*fine_x.x, fine_x.y*params.prepass_camera7.y);
    precise float2 dy = float2(fine_y.x*params.prepass_camera7.y, fine_y.y*params.prepass_camera7.y);
    precise float width = 0.0;
    if (params.coverage_kind==2u) {
        width=qcm_f323pp_width(dx,dy,params.prepass_d15_scene.x,params.prepass_d15_scene.y);
    }
    precise float2 tap0 = qcm_f323pp_tap(uv.value,dx,dy,params.prepass_packed_offsets,0u);
    precise float2 tap1 = qcm_f323pp_tap(uv.value,dx,dy,params.prepass_packed_offsets,1u);
    precise float2 tap2 = qcm_f323pp_tap(uv.value,dx,dy,params.prepass_packed_offsets,2u);
    precise float2 tap3 = qcm_f323pp_tap(uv.value,dx,dy,params.prepass_packed_offsets,3u);
    precise float m0 = prepass_mask_texture.SampleBias(prepass_mask_sampler, engine_physical_uv(tap0,engine_texture_metrics.values[22]), 0.0).r;
    precise float m1 = prepass_mask_texture.SampleBias(prepass_mask_sampler, engine_physical_uv(tap1,engine_texture_metrics.values[22]), 0.0).r;
    precise float m2 = prepass_mask_texture.SampleBias(prepass_mask_sampler, engine_physical_uv(tap2,engine_texture_metrics.values[22]), 0.0).r;
    precise float m3 = prepass_mask_texture.SampleBias(prepass_mask_sampler, engine_physical_uv(tap3,engine_texture_metrics.values[22]), 0.0).r;
    qcm_F323PPCoverage coverage = qcm_f323pp_coverage(params.coverage_kind,float4(m0, m1, m2, m3),scalar,thresholds,width);
    bool finite = qcm_f323pp_finite2(dx)&&qcm_f323pp_finite2(dy)
        &&qcm_f323pp_finite2(tap0)&&qcm_f323pp_finite2(tap1)
        &&qcm_f323pp_finite2(tap2)&&qcm_f323pp_finite2(tap3)
        &&qcm_f323pp_finite4(gathered);
    // This zero is an unqualified material rejection, not successful zero
    // coverage. No fallback old mask or fake result is used under opt-in1.
    if (!finite||address.issues!=0u||uv.issues!=0u||fade.issues!=0u
        ||coverage.issues!=0u||fade.discard_original) {return 0u;}
    return coverage.mask;
}