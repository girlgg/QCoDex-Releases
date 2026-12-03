// Exact program IO and complete value records.
struct World61c7Radiance {float3 rgb;bool valid;};
World61c7Radiance World61c7Radiance_make(float3 rgb, bool valid);
World61c7Radiance world61c7_radiance(Surface s);
qcm_world61c7_varyings world61c7_vertex(qcm_world61c7_input input);
EngineFragmentOutput world61c7_wire(qcm_world61c7_varyings input);
SurfaceLitAttributes evaluate_material(Surface s);
EngineFragmentOutput world61c7_fragment(qcm_world61c7_varyings input, bool front : SV_IsFrontFace);
uint map_world61c7_array_texture_layers(Texture2DArray<float4> image) { uint w,h,layers,levels; image.GetDimensions(0u,w,h,layers,levels); return layers; }
uint2 map_world61c7_array_texture_dimensions(Texture2DArray<float4> image,uint mip) { uint w,h,layers,levels; image.GetDimensions(mip,w,h,layers,levels); return uint2(w,h); }
// Own c353 positive-C39 Texture2DArray view, not d683 shader-domain reuse.

World61c7Radiance World61c7Radiance_make(float3 rgb, bool valid) { World61c7Radiance result_struct = {rgb, valid}; return result_struct; }
World61c7Radiance world61c7_radiance(Surface s) {
    qcm_world61c7_ray ray = qcm_world61c7_ray_domain(s);precise float4 box = asfloat(params.prefix_c39);
    precise float3 p = ray.direction/((abs(ray.direction.x)+abs(ray.direction.y))+abs(ray.direction.z));
    precise float2 signs = select(p.xy>=((float2)(0)), ((float2)(1)), ((float2)(-1)));
    precise float2 folded = (((float2)(1))-abs(p.yx))*signs;
    precise float2 oct = select(p.z<0.0, folded, p.xy)*0.5+((float2)(0.5));
    precise float layer_float = floor(abs(ray.q.y*box.y))*box.x+floor(abs(ray.q.x*box.x));
    bool valid = ray.valid&&qcm_world61c7_finite(layer_float)&&layer_float>=0.0
        &&layer_float<float(map_world61c7_array_texture_layers(interior_texture));
    int layer = int(select(valid, layer_float, 0.0));
    precise float width = float(map_world61c7_array_texture_dimensions(interior_texture, 0).x);
    precise float2 dx = ddx_coarse(oct);precise float2 dy = ddy_coarse(oct);
    // Original W^2 multiplication ordering; rho=0 is explicit finite LOD0.
    precise float rho2 = max(dot(dx,dx),dot(dy,dy))*width*width;
    precise float lod = max(log2(max(rho2,1.0))*0.5,0.0);
    precise float low = floor(lod);precise float high = low+1.0;
    precise float border_low = select(low<3.0, 4.0, 0.0)/width;
    precise float border_high = select(high<3.0, 4.0, 0.0)/width;
    precise float2 uv_low = oct*(1.0-2.0*border_low)+((float2)(border_low));
    precise float2 uv_high = oct*(1.0-2.0*border_high)+((float2)(border_high));
    precise float3 lower = sample_interior_level(uv_low,layer,low).rgb;
    precise float3 upper = sample_interior_level(uv_high,layer,high).rgb;
    precise float3 rgb = (upper-lower)*frac(lod)+lower;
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