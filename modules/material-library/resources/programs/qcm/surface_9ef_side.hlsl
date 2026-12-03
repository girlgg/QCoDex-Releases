// standard surface.
//   albedo = color * color_factor [* vertex colour] * (1 + mask * (tint - 1))
//     (masked tint: docs/contracts/mw4_beta/character-masked-tint.md)
//   normal = GA decode at normal_strength through the tangent frame
//     (docs/contracts/mw4_beta/material-normal.md; the frame is a preview policy)
//   S = reflectance[channel] * scale + bias
//   G = saturate(smoothness[channel] * scale + bias)
//     (dielectric split: docs/contracts/mw4_beta/material-00874-single-layer.md)
SurfaceLitAttributes side9ef_legacy_material(Surface s) {
    SurfaceLitAttributes a = surface_lit_defaults(s);
    precise float4 color = sample_color(s.uv) * params.color_factor;
    if (params.multiply_vertex_color != 0u) {
        color *= s.color;
    }
    precise float mask = mat_channel(sample_tint_mask(s.uv), params.tint_mask_channel);
    a.albedo = mat_blend_multiply(color.rgb, params.tint, mask);
    a.opacity = color.a;
    precise float3 local = qcm_normal_ga(sample_normal(s.uv), params.normal_strength);
    a.normal = mat_apply_normal(s, local, 1.0);
    a.reflectance = mat_channel(sample_reflectance(s.uv), params.reflectance_channel) * params.reflectance_scale + params.reflectance_bias;
    a.smoothness = saturate(mat_channel(sample_smoothness(s.uv), params.smoothness_channel) * params.smoothness_scale + params.smoothness_bias);
    return a;
}

// Profile0 is the whole original standard preview. Profile1 is own9ef finite semantic preview.
SurfaceLitAttributes evaluate_material(Surface s) {
 if (params.source_profile==0u) {return side9ef_legacy_material(s);}
 SurfaceLitAttributes a = surface_lit_defaults(s);a.material_valid=false;
 if (params.source_profile!=1u) {return a;}
 // Uniform origin/provided tags can reject before any varying producer. No discard here.
 bool source_ready = engine_source_record_validated()
  && engine_source_color_is_resident() && engine_source_normal_is_resident()
  && engine_source_side_is_resident() && engine_source_tx_is_resident()
  && engine_source_gate_is_resident() && engine_source_energy_is_resident()
  && engine_source_noise_is_resident();
 uint issues = select(source_ready, 0u, qcm_9ef_MISSING);
 issues|=qcm_9ef_gate(params.source_uv_gate,1u)|qcm_9ef_gate(params.source_sampler_gate,1u)|qcm_9ef_gate(params.source_geometry_gate,1u);
 issues|=qcm_9ef_gate(params.source_scene23_gate,1u)|qcm_9ef_gate(params.source_scene24_initial_gate,1u)|qcm_9ef_gate(params.source_scene24_reload_gate,1u)|qcm_9ef_gate(params.source_instance_gate,1u);
 issues|=qcm_9ef_gate(params.source_camera5_initial_gate,1u)|qcm_9ef_gate(params.source_camera5_reload_gate,1u);
 issues|=qcm_9ef_gate(params.source_scene248_gate,1u)|qcm_9ef_gate(params.source_selection_gate,1u)|qcm_9ef_gate(params.source_frame_gate,1u);
 issues|=qcm_9ef_gate(params.source_camera6_gate,1u)|qcm_9ef_gate(params.source_position_gate,1u)|qcm_9ef_gate(params.source_camera9_gate,1u);
 issues|=qcm_9ef_gate(params.source_scene39_gate,1u)|qcm_9ef_gate(params.source_scene30_gate,1u);
 // Generated material samples use display defaults when texturing is off.
 // That is not an input of this explicit source-response program.
 if (issues!=0u || frame.light_count.y==0u) {return a;}
 // Origin1 adapter: center preview UV/COLOR and preview world basis. No original VS claim.
 precise float3 raw_n = s.raw_world_normal;precise float3 unit_n = raw_n*rsqrt(dot(raw_n,raw_n));
 precise float3 tangent = s.world_tangent.xyz;precise float3 bitangent = cross(raw_n,tangent)*s.world_tangent.w;
 precise float3 position = s.world_position-frame.camera_exposure.xyz;
 precise float3 negative_view = -(position*rsqrt(dot(position,position)));
 precise float2 screen = s.fragment_position.xy*params.source_camera9_x;
 // All original ten coarse object-position/UV endpoints plus six unitN coarse endpoints,
 // and four later UV fine endpoints precede any varying return or implicit material sample_value.
 precise float3 object_dx = ddx_coarse(s.model_position);precise float3 object_dy = ddy_coarse(s.model_position);
 precise float2 uv_dy = ddy_coarse(s.uv);precise float2 uv_dx = ddx_coarse(s.uv);
 precise float3 normal_dx = ddx_coarse(unit_n);precise float3 normal_dy = ddy_coarse(unit_n);
 precise float2 fine_dx = ddx_fine(s.uv);precise float2 fine_dy = ddy_fine(s.uv);
 precise float2 scaled_fine_x = fine_dx*params.source_camera9_z;precise float2 scaled_fine_y = fine_dy*params.source_camera9_z;
 // F1170..1193 four real own code35 Loads, same original fixed loop count and signed frem.
 uint4 view = engine_source_noise_view_info();
 float noise[4] = { 0.0, 0.0, 0.0, 0.0 };
 // Address failures skip only the undefined Load; consumed after all implicit samples.
 // Finite-domain caller: no zero coordinate substitution or Native quad proof.
 uint noise_issues = 0u;
 bool coordinate_ok = qcm_9ef_finite2(screen)&&screen.x>=-2147483648.0&&screen.x<2147483648.0&&screen.y>=-2147483648.0&&screen.y<2147483648.0;
 precise float layer_rem = params.source_scene39_z-trunc(params.source_scene39_z/64.0)*64.0;
 bool layer_ok = qcm_9ef_finite(layer_rem)&&layer_rem>=0.0&&layer_rem<64.0;
 if (!qcm_9ef_finite2(screen)||!qcm_9ef_finite(layer_rem)) {noise_issues=qcm_9ef_NONFINITE;}
 else if (!coordinate_ok||!layer_ok||any(view.xy!=((uint2)(128u)))||view.z!=64u||view.w==0u) {noise_issues=qcm_9ef_DOMAIN;}
 if (noise_issues==0u) {
  precise float sx = float(int(screen.x));precise float sy = float(int(screen.y));uint layer = uint(layer_rem);
  for(uint i = 0u;i<4u;i+=1u) {
   precise float fx = sx+float(i)*asfloat(0x42c13faau);precise float fy = sy+float(i)*asfloat(0x4291e10eu);
   precise float rx = fx-trunc(fx/128.0)*128.0;precise float ry = fy-trunc(fy/128.0)*128.0;
   if (!qcm_9ef_finite(rx)||!qcm_9ef_finite(ry)) {noise_issues|=qcm_9ef_NONFINITE;}
   else if (rx<0.0||ry<0.0||rx>=128.0||ry>=128.0) {noise_issues|=qcm_9ef_DOMAIN;}
   else {noise[i]=load_source_noise(int2(int(rx), int(ry)),int(layer),0).r;}
  }
 }
 // Own first Gate sample_value at UV0 occurs before the layer UV construction.
 precise float gate_sample = sample_source_gate(s.uv).r;
 uint channel = (params.constant_registers[85].x>>4u)&7u;
 if (channel==4u) {channel=0u;}
 precise float color_weight = 1.0;
 switch (channel) {case 0u: {color_weight=s.color.x; break; }case 1u: {color_weight=s.color.y; break; }
 case 2u: {color_weight=s.color.z; break; }case 3u: {color_weight=s.color.w; break; }default: { break; }}
 precise float weight = gate_sample*color_weight; // Native clear10/11 weight and first coverage phi.
 precise float2 uv = qcm_9ef_uv(s.uv,params.source_time504_w,params.constant_registers[85],params.constant_registers[86],params.constant_registers[89]);
 // Pre-sample_value original half/byte scalar decodes, including neutral/unconsumed branches.
 precise float3 reference_tint = float3(qcm_9ef_byte(params.constant_registers[88].y,0u), qcm_9ef_byte(params.constant_registers[88].y,1u), qcm_9ef_byte(params.constant_registers[88].y,2u));
 precise float3 remap_slope = float3(qcm_9ef_half2(params.constant_registers[88].z), qcm_9ef_half(params.constant_registers[88].w));
 precise float3 emitter = qcm_9ef_packed3(params.constant_registers[87].y)*params.source_scene30_x;
 precise float side_scale = qcm_9ef_half((params.constant_registers[87].z<<4u)&32752u);
 precise float2 threshold_decode = qcm_9ef_half2(params.constant_registers[87].w);
 precise float amount_decode = qcm_9ef_half(params.constant_registers[90].w);
 precise float3 g_decode = float3(qcm_9ef_half(params.constant_registers[89].x>>16u), qcm_9ef_half(params.constant_registers[89].y), qcm_9ef_half(params.constant_registers[89].x));
 precise float3 side_reference = qcm_9ef_packed3(params.constant_registers[93].y);
 // The supported consumer branch requires these four implicit samples, in original order.
 precise float4 c = sample_source_color(uv);precise float4 n = sample_source_normal(uv);
 precise float4 side = sample_source_side(uv);precise float3 tx = sample_source_tx(uv).rgb;
 if (noise_issues!=0u||!qcm_9ef_finite4(float4(noise[0], noise[1], noise[2], noise[3]))||!qcm_9ef_finite2(uv)||!qcm_9ef_finite(params.source_time504_w)||!qcm_9ef_finite(params.source_scene30_x)) {return a;}
 qcm_9ef_Layer layer_packet = qcm_9ef_layer(c,n,side,tx,weight,params.constant_registers[85],params.constant_registers[86],params.constant_registers[87],params.constant_registers[88],params.constant_registers[89],params.constant_registers[91],params.constant_registers[93],params.constant_registers[8]);
 qcm_9ef_Post post = qcm_9ef_post(layer_packet,raw_n,tangent,bitangent,select(s.front_facing, 1.0, -1.0),
  params.source_scene23_x,params.source_scene24_initial,params.source_scene24_reload,params.source_instance198,
  params.source_camera5_reload,params.source_scene248_z,params.source_selected184,params.source_frame3961,
  params.source_selected185,params.source_camera6_reload,position,object_dx,object_dy,uv_dx,uv_dy,params.constant_registers[8]);
 // The independent initial camera5 and original front-sign predicate753 are not the later reload.
 if (!qcm_9ef_finite(params.source_camera5_initial)||!qcm_9ef_finite2(scaled_fine_x)||!qcm_9ef_finite2(scaled_fine_y)) {return a;}
 uint front_code = select(select(s.front_facing, 1.0, -1.0)<=0.0, 256u, 0u);
 uint camera_code = select(params.source_camera5_initial!=0.0, 64u, 0u);
 post.class4000|=camera_code|front_code;
 qcm_9ef_View view_packet = qcm_9ef_view(post,unit_n,normal_dx,normal_dy,negative_view,params.source_camera9_z);
 // Explicit LOD sample_value: no implicit derivative is introduced after varying finite checks.
 if (post.issues!=0u||view_packet.issues!=0u) {return a;}
 precise float2 lut_rg = source_energy_texture.SampleLevel(source_energy_sampler,view_packet.lut_uv,0.0).rg;
 qcm_9ef_Energy energy = qcm_9ef_energy(post,layer_packet,view_packet,lut_rg);
 if (energy.issues!=0u) {return a;}
 a.albedo=post.cd;a.source_own=true;a.source_cd=post.cd;a.source_f0=float3(post.f0.r, post.f0.g, select((post.class4000&1u)!=0u, 0.0, post.f0.b));
 a.source_transport=energy.transport;a.source_energy9946=energy.energy9946;
 a.source_mfp=post.mfp;a.source_side_colour=layer_packet.side_colour;
 a.normal=post.n;a.smoothness=1.0-view_packet.roughness;a.source_roughness=view_packet.roughness;a.occlusion=post.o;
 a.reflectance=layer_packet.s;a.emissive=layer_packet.e;
 a.opacity=c.a; // existing opaque preview-opacity carrier, not recovered original prepass.
 a.coverage=post.coverage;a.transmittance=post.t5217;
 a.material_valid=true;return a;
}
