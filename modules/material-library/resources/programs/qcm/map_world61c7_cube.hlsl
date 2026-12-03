// Exact program IO and complete value records.
struct World61c7Radiance {float3 rgb;bool valid;};
World61c7Radiance World61c7Radiance_make(float3 rgb, bool valid);
World61c7Radiance world61c7_radiance(Surface s);
qcm_world61c7_varyings world61c7_vertex(qcm_world61c7_input input);
EngineFragmentOutput world61c7_wire(qcm_world61c7_varyings input);
SurfaceLitAttributes evaluate_material(Surface s);
EngineFragmentOutput world61c7_fragment(qcm_world61c7_varyings input, bool front : SV_IsFrontFace);
// Own c353 negative-C39 TextureCube selector0x11/0x111 and N/T/B axes.

World61c7Radiance World61c7Radiance_make(float3 rgb, bool valid) { World61c7Radiance result_struct = {rgb, valid}; return result_struct; }
World61c7Radiance world61c7_radiance(Surface s) {
    qcm_world61c7_ray ray = qcm_world61c7_ray_domain(s);precise float4 box = asfloat(params.prefix_c39);
    uint encoded = uint(clamp(-box.x,0.0,4294967040.0));bool scaled = (encoded&0x100u)!=0u;
    precise float3 direction = select(scaled, float3(ray.direction.x/box.w, ray.direction.y/box.z, ray.direction.z), ray.direction);
    // Original CB2[8].z boundary threshold is uncaptured. Explicit preview
    // policy: derivative-sized rawUV grid cell boundary chooses original
    // level0 path; elsewhere native scaled bias0 / unscaled bias-2 remains.
    precise float2 footprint = max(abs(ddx_coarse(s.uv)),abs(ddy_coarse(s.uv)));
    precise float2 edge = min(ray.q,((float2)(1))-ray.q);
    bool boundary = any(edge<=footprint);
    precise float bias = select(scaled, 0.0, -2.0);
    // The same nonresident/texturing fallback semantics as generated Cube
    // sample helpers. Sampling happens before any invalid-lane discard.
    precise float3 sampled = interior_texture.SampleBias(interior_sampler, direction, bias).rgb;
    precise float3 biased = select(frame.light_count.y!=0u, sampled, ((float3)(0.0)));
    precise float3 level0 = sample_interior_level(direction,0.0).rgb;
    precise float3 rgb = select(boundary, level0, biased);
    bool valid = ray.valid&&qcm_world61c7_finite3(direction)&&dot(direction,direction)>0.0;
    return World61c7Radiance_make(qcm_world61c7_adjust_radiance(rgb,ray.mask_uv),valid);
}

// Function libraries may not declare graphics entries. The three selected
// stage wrappers are master-owned and avoid the library's reserved qcm_ prefix.
qcm_world61c7_varyings world61c7_vertex(qcm_world61c7_input input) {
    return qcm_world61c7_vertex_body(input);
}
EngineFragmentOutput world61c7_wire(qcm_world61c7_varyings input) {
    return qcm_world61c7_wire_body(input);
}
SurfaceLitAttributes evaluate_material(Surface s) {
    return qcm_world61c7_attributes(s,qcm_world61c7_local_record(s),world61c7_radiance(s).rgb);
}
EngineFragmentOutput world61c7_fragment(qcm_world61c7_varyings input, bool front : SV_IsFrontFace) {
    Surface s = qcm_world61c7_surface(input,front);
    qcm_world61c7_local local = qcm_world61c7_local_record(s);World61c7Radiance radiance = world61c7_radiance(s);
    SurfaceLitAttributes a = qcm_world61c7_attributes(s,local,radiance.rgb);
    // No arbitrary native-fast pole/NaN normal is synthesized. Invalid lanes
    // use safe derivative operands, then discard after all declared samples.
    if (!radiance.valid||!qcm_world61c7_finite3(radiance.rgb)
        ||!qcm_world61c7_finite3(a.normal)||!engine_interior_has_source_mip(0u)
        ||!engine_interior_has_source_mip_chain()||!engine_interior_mask_has_source_mip(0u)) {discard;}
    precise float mode = frame.environment.w;
    precise float3 color = ((float3)(0));
    if (mode>=1.0&&mode<=6.0) {color=engine_debug(s,a,mode);}
    else {
        // Native performs separate diffuse/spec cap and compose transitions.
        // This one-target analytic preview caps the combined HDR shade32255,
        // preserves independent T21 radiance and applies highlight exactly once.
        color=min(engine_shade(s,a,false),((float3)(32255.0)));
    }
    return EngineFragmentOutput_make(float4(engine_highlight(color), 1.0),0xffffffffu);
}