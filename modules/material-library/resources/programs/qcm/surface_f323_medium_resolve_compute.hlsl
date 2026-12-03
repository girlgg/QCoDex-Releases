uint3 f323_query_2d(Texture2D<float4> image, uint mip) {
    uint width, height, levels; image.GetDimensions(mip, width, height, levels);
    return uint3(width, height, levels);
}
uint3 f323_query_ms(Texture2DMS<float4> image) {
    uint width, height, samples; image.GetDimensions(width, height, samples);
    return uint3(width, height, samples);
}
uint4 f323_query_array(Texture2DArray<float4> image, uint mip) {
    uint width, height, layers, levels; image.GetDimensions(mip, width, height, layers, levels);
    return uint4(width, height, layers, levels);
}
uint f323_status_count() { uint count, stride; engine_preparation_f323_medium_status.GetDimensions(count, stride); return count; }
// Requires qcm_f323_medium (pure closure includes qcm_f323_optical, qcm_skin_sss):
// shared PS922f/legacy PS547b default core and own interval, not full fog/post.
// Independent f323 producer; renderer group requires compatible uniform/texture identity.
// The reference contract restricts rendered ownership; this is not per-instance allocation.
// Native game alias/clear/sample/bias and original full-frame identity are NOT claimed.
static const uint f323m_resolve_covered =0x80000000u;
static const uint f323m_resolve_d_valid =0x40000000u;
static const uint f323m_resolve_issue_mask =0x0fffffffu;
struct F323MediumResolve {uint issues;bool covered;float3 rgb;};
F323MediumResolve F323MediumResolve_make(uint issues, bool covered, float3 rgb) { F323MediumResolve result_struct = {issues, covered, rgb}; return result_struct; }
uint f323m_resolve_word(uint2 g) {
 return engine_preparation_f323_medium_status[g.y*engine_preparation_extent.grid.x+g.x];
}
uint f323m_resolve_prerequisites() {
 uint2 viewport = engine_preparation_extent.viewport.xy;uint2 grid = engine_preparation_extent.grid.xy;
 uint issues = 0u;
 if (any(viewport==((uint2)(0u)))||any(grid>=((uint2)(0x01000000u)))
  ||any(viewport>((uint2)(0x3fffffffu)))) {return qcm_skin_sss_issue_coordinate;}
 if (any(grid!=viewport*2u)||grid.x>0xffffffffu/grid.y) {return qcm_skin_sss_issue_coordinate;}
 if (frame.light_count.z!=4u
  ||f323_query_ms(accumulation_target_0).z!=4u||f323_query_ms(accumulation_target_1).z!=4u
  ||f323_query_ms(accumulation_target_2).z!=4u||f323_query_ms(accumulation_target_3).z!=4u
  ||any(f323_query_ms(accumulation_target_0).xy!=viewport)||any(f323_query_ms(accumulation_target_1).xy!=viewport)
  ||any(f323_query_ms(accumulation_target_2).xy!=viewport)||any(f323_query_ms(accumulation_target_3).xy!=viewport)
  ||any(f323_query_2d(engine_scene_sample_depth, 0u).xy!=grid)
  ||any(f323_query_2d(engine_preparation_f323_medium_depth, 0u).xy!=grid)
  ||f323_query_2d(engine_preparation_f323_medium_depth, 0u).z!=1u
  ||f323_status_count()!=grid.x*grid.y
  ||any(f323_query_array(engine_resolve_f323_medium_noise_texture, 0).xy!=((uint2)(128u)))
  ||engine_resolve_f323_medium_noise_view_info().z!=64u
  ||f323_query_array(engine_resolve_f323_medium_noise_texture, 0u).w!=1u) {issues|=qcm_skin_sss_issue_missing_input;}
 if (resolve_params.f323_medium_enable!=1u||resolve_params.f323_optical_mode!=1u
  ||any(resolve_params.f323_medium_reference_gate!=uint3(1u, 1u, 1u))
  ||resolve_params.f323_medium_owner_ready!=1u||resolve_params.f323_medium_empty_ready>1u) {
  issues|=qcm_skin_sss_issue_missing_input;
 }
 precise float units = resolve_params.f323_medium_depth_units;precise float scale = resolve_params.f323_medium_codec_scale;
 precise float empty = resolve_params.f323_medium_empty_world;precise float2 span = resolve_params.f323_medium_plane_span;
 if (!qcm_skin_sss_finite(units)||units<=0.0||!qcm_skin_sss_finite(scale)||scale<=0.0
  ||!qcm_skin_sss_finite(empty)||empty<=0.0||!qcm_skin_sss_finite2(span)||any(span<=((float2)(0.0)))) {
  issues|=qcm_skin_sss_issue_footprint;
 }
 if (!qcm_skin_sss_finite(resolve_params.f323_medium_scene273_x)
  ||!qcm_skin_sss_finite(resolve_params.f323_medium_scene273_z)
  ||!qcm_skin_sss_finite(resolve_params.f323_medium_scene273_w)
  ||!qcm_skin_sss_finite(resolve_params.f323_medium_scene39_z)) {issues|=qcm_skin_sss_issue_nonfinite;}
 if (resolve_params.f323_medium_scene273_z<0.0) {issues|=qcm_skin_sss_issue_footprint;}
 if (resolve_params.f323_medium_scene39_z<0.0) {issues|=qcm_skin_sss_issue_noise;}
 qcm_skin_sss_Classification classification = qcm_skin_sss_classification(resolve_params.f323_optical_scene24_x,false,0.0,0.0);
 return issues|classification.issues;
}
// Original unclamped depth UV enters the declared CLAMP/linear one-mip preview lowering.
// Four raw loads/filter, then original decode. Original LOD1 is clamped to actual only mip0.
// These depth SamplerState/orthographic inputs are preview sources, never native heap recovery.
qcm_skin_sss_Scalar f323m_resolve_center_depth(uint2 grid_pixel) {
    uint invalid_issues = 0u;
    float invalid_value = 0.0;
    uint2 extent = f323_query_2d(engine_preparation_f323_medium_depth, 0u).xy;
    if (any(grid_pixel >= extent) || any(extent >= ((uint2)(0x01000000u)))) {
        invalid_issues = qcm_skin_sss_issue_coordinate;
        return qcm_skin_sss_Scalar_make(invalid_issues, invalid_value);
    }
    precise float raw = engine_preparation_f323_medium_depth.Load(int3(((int2)(grid_pixel)), 0)).r;
    // This selected preview prefix supplies only the unchanged affine codec.
    // Unsupported source values are rejected, never clamped into that branch.
    if (!qcm_skin_sss_finite(raw) || raw < -1.0) {
        invalid_issues = qcm_skin_sss_issue_depth;
        return qcm_skin_sss_Scalar_make(invalid_issues, invalid_value);
    }
    return qcm_skin_sss_decode_depth(raw, resolve_params.f323_medium_codec_scale);
}

qcm_skin_sss_Scalar f323m_resolve_neighbor_depth(float2 unclamped_uv) {
    uint invalid_issues = 0u;
    float invalid_value = 0.0;
    uint2 extent = f323_query_2d(engine_preparation_f323_medium_depth, 0u).xy;
    if (!qcm_skin_sss_finite2(unclamped_uv) || any(extent == ((uint2)(0u)))
        || any(extent >= ((uint2)(0x01000000u)))) {
        invalid_issues = qcm_skin_sss_issue_coordinate;
        return qcm_skin_sss_Scalar_make(invalid_issues, invalid_value);
    }
    precise float2 address_uv = clamp(unclamped_uv, ((float2)(0.0)), ((float2)(1.0)));
    precise float2 texel = address_uv * ((float2)(extent)) - ((float2)(0.5));
    precise float2 base_f = floor(texel);
    precise float2 fraction = texel - base_f;
    int2 base = ((int2)(base_f));
    int2 last = ((int2)(extent)) - ((int2)(1));
    int2 a = clamp(base, ((int2)(0)), last);
    int2 b = clamp(base + ((int2)(1)), ((int2)(0)), last);
    precise float r00 = engine_preparation_f323_medium_depth.Load(int3(a, 0)).r;
    precise float r10 = engine_preparation_f323_medium_depth.Load(int3(int2(b.x, a.y), 0)).r;
    precise float r01 = engine_preparation_f323_medium_depth.Load(int3(int2(a.x, b.y), 0)).r;
    precise float r11 = engine_preparation_f323_medium_depth.Load(int3(b, 0)).r;
    if (!qcm_skin_sss_finite(r00) || !qcm_skin_sss_finite(r10)
        || !qcm_skin_sss_finite(r01) || !qcm_skin_sss_finite(r11)
        || r00 < -1.0 || r10 < -1.0 || r01 < -1.0 || r11 < -1.0) {
        invalid_issues = qcm_skin_sss_issue_depth;
        return qcm_skin_sss_Scalar_make(invalid_issues, invalid_value);
    }
    precise float top = r00 * (1.0 - fraction.x) + r10 * fraction.x;
    precise float bottom = r01 * (1.0 - fraction.x) + r11 * fraction.x;
    precise float raw = top * (1.0 - fraction.y) + bottom * fraction.y;
    if (!qcm_skin_sss_finite(raw) || raw < -1.0) {
        invalid_issues = qcm_skin_sss_issue_depth;
        return qcm_skin_sss_Scalar_make(invalid_issues, invalid_value);
    }
    return qcm_skin_sss_decode_depth(raw, resolve_params.f323_medium_codec_scale);
}
qcm_skin_sss_RGB f323m_resolve_neighbor_diffuse(qcm_skin_sss_NeighborAddress address) {
 uint issues = address.issues;precise float3 rgb = ((float3)(0.0));uint2 viewport = engine_preparation_extent.viewport.xy;
 if (address.diffuse_sample!=0u||any(address.diffuse_pixel>=viewport)) {issues|=qcm_skin_sss_issue_coordinate;}
 if (issues!=0u) {return qcm_skin_sss_RGB_make(issues,rgb);}
 uint2 g = address.diffuse_pixel*2u;uint word = f323m_resolve_word(g);
 issues|=word&f323m_resolve_issue_mask;if (issues!=0u) {return qcm_skin_sss_RGB_make(issues,rgb);}
 bool complete = (word&(f323m_resolve_covered|f323m_resolve_d_valid))==(f323m_resolve_covered|f323m_resolve_d_valid);
 bool empty = false;
 if (word==0u&&resolve_params.f323_medium_empty_ready==1u&&resolve_params.f323_medium_owner_ready==1u) {
  precise float2 pair = engine_scene_sample_depth.Load(int3(((int2)(g)), 0)).rg;
  empty=asuint(pair.x)==0x7f7fffffu&&asuint(pair.y)==0u;
 }
 if (!complete&&!empty) {return qcm_skin_sss_RGB_make(qcm_skin_sss_issue_missing_input,rgb);}
 // Original neighbor is actual target1 sample0, not an average or completed f586 D.
 rgb=accumulation_target_1.Load(((int2)(address.diffuse_pixel)), 0).rgb;
 if (!qcm_skin_sss_finite3(rgb)||any(rgb<((float3)(0.0)))) {issues|=qcm_skin_sss_issue_typed_sample;}
 if (empty&&any(rgb!=((float3)(0.0)))) {issues|=qcm_skin_sss_issue_missing_input;}
 return qcm_skin_sss_RGB_make(issues,rgb);
}
F323MediumResolve f323m_resolve_at(float2 position, uint sample_value) {
 uint issues = f323m_resolve_prerequisites();bool covered = false;precise float3 rgb = ((float3)(0.0));
 if (issues!=0u) {return F323MediumResolve_make(issues,covered,rgb);}
 precise float2 gridf = ((float2)(engine_preparation_extent.grid.xy));precise float4 stable6 = float4(gridf, ((float2)(1.0))/gridf);
 qcm_skin_sss_Grid grid = qcm_skin_sss_grid_from_position(position,sample_value,stable6);issues|=grid.issues;
 if (issues!=0u) {return F323MediumResolve_make(issues,covered,rgb);}
 uint2 pixel = ((uint2)(position));uint word = f323m_resolve_word(grid.pixel);
 covered=(word&f323m_resolve_covered)!=0u;issues|=word&f323m_resolve_issue_mask;
 if (issues!=0u) {return F323MediumResolve_make(issues,covered,rgb);}
 if (!covered) {
  if ((word&f323m_resolve_d_valid)!=0u) {issues|=qcm_skin_sss_issue_missing_input;}
  return F323MediumResolve_make(issues,covered,rgb); // exact existing HDR KEEP; never fabricate a neighbor D
 }
 if ((word&f323m_resolve_d_valid)==0u) {return F323MediumResolve_make(qcm_skin_sss_issue_missing_input,covered,rgb);}
 precise float3 scene = accumulation_target_0.Load(((int2)(pixel)), int(sample_value)).rgb;
 precise float3 center_d = accumulation_target_1.Load(((int2)(pixel)), int(sample_value)).rgb;
 precise float4 albedo = accumulation_target_2.Load(((int2)(pixel)), int(sample_value));
 precise float2 aux = accumulation_target_3.Load(((int2)(pixel)), int(sample_value)).rg;
 if (!qcm_skin_sss_finite3(scene)||!qcm_skin_sss_finite3(center_d)) {issues|=qcm_skin_sss_issue_nonfinite;}
 if (any(center_d<((float3)(0.0)))) {issues|=qcm_skin_sss_issue_typed_sample;}
 qcm_skin_sss_Classification classification = qcm_skin_sss_classification(resolve_params.f323_optical_scene24_x,false,0.0,0.0);
 qcm_skin_sss_Profile profile = qcm_skin_sss_profile(albedo,aux,classification);issues|=profile.issues;
 if (issues!=0u) {return F323MediumResolve_make(issues,covered,rgb);}
 if (!profile.enabled) {
  qcm_skin_sss_Finish finished = qcm_skin_sss_finish(profile,qcm_skin_sss_RGB_make(0u,((float3)(0.0))),center_d,scene);
  return F323MediumResolve_make(finished.issues,covered,finished.core_rgb);
 }
 qcm_skin_sss_Scalar center_depth = f323m_resolve_center_depth(grid.pixel);issues|=center_depth.issues;
 if (issues!=0u) {return F323MediumResolve_make(issues,covered,rgb);}
 if (center_depth.value<=0.0) {return F323MediumResolve_make(qcm_skin_sss_issue_depth,covered,rgb);}
 // Explicit positive orthographic span and codec from this preview, not original cb1[0].zw.
 precise float2 span_units = resolve_params.f323_medium_plane_span*resolve_params.f323_medium_depth_units;
 if (!qcm_skin_sss_finite2(span_units)||any(span_units<=((float2)(0.0)))) {
  return F323MediumResolve_make(qcm_skin_sss_issue_footprint,covered,rgb);
 }
 precise float2 object_zw = span_units/center_depth.value;
 qcm_skin_sss_Footprint footprint = qcm_skin_sss_footprint(stable6,object_zw,center_depth.value,resolve_params.f323_medium_scene273_z);
 // Private Main547b interval retains p0 restriction and actual phase/inverse finite domains.
 // Only the additional whole-channel p1>=1 rejection is removed; no endpoint repair.
 qcm_skin_sss_Interval interval = qcm_f323m_sss_interval(profile,footprint,resolve_params.f323_medium_scene273_x,resolve_params.f323_medium_scene273_w);
 issues|=footprint.issues|interval.issues;if (issues!=0u) {return F323MediumResolve_make(issues,covered,rgb);}
 qcm_skin_sss_NoiseAddress na = qcm_skin_sss_noise_address(grid,resolve_params.f323_medium_scene39_z);issues|=na.issues;
 if (issues!=0u) {return F323MediumResolve_make(issues,covered,rgb);}
 precise float noise = engine_resolve_f323_medium_noise_texture.Load(int4(na.pixel, int(na.layer), 0)).r;
 if (!qcm_skin_sss_finite(noise)||noise<0.0||noise>1.0) {return F323MediumResolve_make(qcm_skin_sss_issue_noise,covered,rgb);}
 qcm_skin_sss_Accumulation initial = qcm_skin_sss_begin();uint ai = initial.issues;precise float3 weighted = initial.weighted_rgb;
 precise float3 rejected = initial.rejected_norm;precise float3 ideal = initial.ideal_norm;
 for(uint index = 0u;index<interval.count;index+=1u) {
  qcm_skin_sss_Sample p = qcm_skin_sss_sample(profile,footprint,interval,grid.uv,index,noise);issues|=p.issues;
  if (issues!=0u) {return F323MediumResolve_make(issues,covered,rgb);}
  qcm_skin_sss_NeighborAddress address = qcm_skin_sss_neighbor_address(p,stable6.xy);qcm_skin_sss_RGB d = f323m_resolve_neighbor_diffuse(address);
  issues|=address.issues|d.issues;if (issues!=0u) {return F323MediumResolve_make(issues,covered,rgb);}
  qcm_skin_sss_Scalar depth = f323m_resolve_neighbor_depth(p.uv);issues|=depth.issues;
  if (issues!=0u) {return F323MediumResolve_make(issues,covered,rgb);}
  qcm_skin_sss_Scalar reject = qcm_skin_sss_depth_rejection(center_depth.value,depth.value,interval.depth_inverse);issues|=reject.issues;
  if (issues!=0u) {return F323MediumResolve_make(issues,covered,rgb);}
  qcm_skin_sss_Accumulation next = qcm_skin_sss_accumulate(qcm_skin_sss_Accumulation_make(ai,weighted,rejected,ideal),p,reject,d.rgb);
  ai=next.issues;weighted=next.weighted_rgb;rejected=next.rejected_norm;ideal=next.ideal_norm;issues|=ai;
  if (issues!=0u) {return F323MediumResolve_make(issues,covered,rgb);}
 }
 qcm_skin_sss_RGB scattered = qcm_skin_sss_normalize(interval,qcm_skin_sss_Accumulation_make(ai,weighted,rejected,ideal),center_d);
 qcm_skin_sss_Finish finished = qcm_skin_sss_finish(profile,scattered,center_d,scene);issues|=scattered.issues|finished.issues;
 if (issues==0u) {rgb=finished.core_rgb;}return F323MediumResolve_make(issues,covered,rgb);
}
[numthreads(8, 8, 1)]
void cs_f323_medium_resolve(uint3 gid : SV_DispatchThreadID) {
 if (any(gid.xy>=engine_preparation_extent.grid.xy)) {return;}
 if (resolve_params.f323_medium_enable==0u) {
  engine_preparation_f323_medium_resolved[((int2)(gid.xy))] = (((float4)(0.0)));return;
 }
 uint2 pixel = gid.xy>>((uint2)(1u));uint sample_value = (gid.x&1u)|((gid.y&1u)<<1u);
 F323MediumResolve r = f323m_resolve_at(((float2)(pixel))+((float2)(0.5)),sample_value);precise float4 source = ((float4)(0.0));
 // Existing material-failure coloring, no new diagnostic mode/field/API.
 if (r.issues!=0u) {source=float4(1.0, 0.08, 0.8, 1.0);}else if (r.covered) {source=float4(r.rgb, 1.0);}
 engine_preparation_f323_medium_resolved[((int2)(gid.xy))] = (source);
}