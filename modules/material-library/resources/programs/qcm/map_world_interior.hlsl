// Exact program IO and complete value records.
struct D683Oct {
    float2 uv;
    int slice;
    bool valid;
};
D683Oct D683Oct_make(float2 uv, int slice, bool valid);
bool d683_finite(float x);
bool d683_finite3(float3 v);
bool d683_floor_domain(float2 uv);
float d683_exit(float ray, float lo, float hi);
D683Oct d683_oct(Surface s);
float3 d683_radiance(Surface s, D683Oct oct);
SurfaceLitAttributes evaluate_material(Surface s);
Surface d683_surface(VertexOutput input, bool front_facing);
EngineFragmentOutput d683_fragment(VertexOutput input, bool front_facing : SV_IsFrontFace);
uint map_world_interior_texture_layers(Texture2DArray<float4> image) { uint w,h,layers,levels; image.GetDimensions(0u,w,h,layers,levels); return layers; }
uint2 map_world_interior_texture_dimensions(Texture2DArray<float4> image,uint mip) { uint w,h,layers,levels; image.GetDimensions(mip,w,h,layers,levels); return uint2(w,h); }
// Original PSd683: local source operands + C39 positive D2Array interior.
// NoSceneLayers/NoWeather/ordinary-frame reference illumination is explicit.
// Default World VS/CPU QTangent reconstruction and raster basis are a preview
// approximation. Preserve interpolated N/T before fragment normalization.

D683Oct D683Oct_make(float2 uv, int slice, bool valid) { D683Oct result_struct = {uv, slice, valid}; return result_struct; }

bool d683_finite(float x) {
    return (asuint(x) & 0x7f800000u) != 0x7f800000u;
}

bool d683_finite3(float3 v) {
    return all((asuint(v) & ((uint3)(0x7f800000u)))
        != ((uint3)(0x7f800000u)));
}

bool d683_floor_domain(float2 uv) {
    // Original rawUV floor is converted to signed32 before being used again.
    return d683_finite(uv.x) && d683_finite(uv.y)
        && all(uv >= ((float2)(-2147483648.0)))
        && all(uv <= ((float2)(2147483520.0)));
}

float d683_exit(float ray, float lo, float hi) {
    // Explicit finite-edge policy: an exactly parallel slab has no finite
    // exit. Do not perform zero*infinity in the later hit calculation.
    if (ray == 0.0) { return asfloat(0x7f800000u); }
    precise float inverse = 1.0 / ray;
    return max(lo * inverse, hi * inverse);
}

D683Oct d683_oct(Surface s) {
    precise float3 n = s.material_values[0].xyz;
    precise float4 tangent = s.material_values[1];
    precise float face = select(s.front_facing, 1.0, -1.0);
    precise float3 nf = n * face;
    precise float3 tf = tangent.xyz * face;
    precise float3 bf = cross(n, tangent.xyz) * (tangent.w * face);
    precise float4 box = asfloat(params.prefix_c39);
    precise float2 q = s.uv - floor(s.uv);
    precise float2 origin = frac(-q) * float2(box.z, 1.0);
    // Native %2071..2073 negate eye->surface. Surface uses surface->eye.
    // Axis order is N,T,B; the later lit-normal bit12 flip is not used here.
    precise float3 ray = float3(dot(s.view_dir, nf), dot(s.view_dir, tf), dot(s.view_dir, bf));
    precise float tx = d683_exit(ray.x, 0.0, box.w);
    precise float ty = d683_exit(ray.y, -origin.x, box.z - origin.x);
    precise float tz = d683_exit(ray.z, -origin.y, 1.0 - origin.y);
    precise float t = min(min(tx, ty), tz);
    precise float3 hit = float3(t * ray.x - box.w * 0.5, t * ray.y + (origin.x - box.z * 0.5), (origin.y - 0.5) + t * ray.z);
    precise float hit2 = dot(hit, hit);
    precise float slice_float = floor(abs(q.y * box.y)) * box.x + floor(abs(q.x * box.x));
    bool valid = s.material_values[2].x == 1.0 && d683_finite3(ray)
        && d683_finite(t) && d683_finite3(hit) && d683_finite(hit2) && hit2 > 0.0
        && d683_finite(slice_float) && slice_float >= 0.0
        && slice_float < float(map_world_interior_texture_layers(interior_array_texture));
    // Safe derivative input is computed for invalid lanes, then the private
    // fragment discards them AFTER all coarse derivatives and two samples.
    precise float3 safe_hit = select(valid, hit, float3(0.0, 0.0, 1.0));
    precise float safe_hit2 = select(valid, hit2, 1.0);
    precise float3 direction = safe_hit * rsqrt(safe_hit2);
    precise float3 p = direction / ((abs(direction.x) + abs(direction.y)) + abs(direction.z));
    precise float2 signs = select(p.xy >= ((float2)(0.0)), ((float2)(1.0)), ((float2)(-1.0)));
    precise float2 folded = (((float2)(1.0)) - abs(p.yx)) * signs;
    precise float2 chosen = select(p.z < 0.0, folded, p.xy);
    int slice = int(select(valid, slice_float, 0.0));
    return D683Oct_make(chosen * 0.5 + ((float2)(0.5)), slice, valid);
}

float3 d683_radiance(Surface s, D683Oct oct) {
    // Real original mip0 dimensions, not a thumbnail or rebased mip2.
    precise float width = float(map_world_interior_texture_dimensions(interior_array_texture, 0).x);
    precise float2 dx = ddx_coarse(oct.uv) * width;
    precise float2 dy = ddy_coarse(oct.uv) * width;
    precise float rho2 = max(dot(dx, dx), dot(dy, dy));
    // rho2=0 finite-preview endpoint is lod0. Otherwise max(log2(rho2)/2,0).
    precise float lod = log2(max(rho2, 1.0)) * 0.5;
    precise float lower_level = floor(lod);
    precise float upper_level = lower_level + 1.0;
    precise float lower_border = select(lower_level < 3.0, 4.0, 0.0) / width;
    precise float upper_border = select(upper_level < 3.0, 4.0, 0.0) / width;
    precise float2 lower_uv = oct.uv * (1.0 - 2.0 * lower_border) + ((float2)(lower_border));
    precise float2 upper_uv = oct.uv * (1.0 - 2.0 * upper_border) + ((float2)(upper_border));
    // Both native sampleLevel calls retain their own four-texel correction.
    // Native S5/s5 publisher unknown: declared clamp-linear preview SamplerState.
    precise float3 lower = sample_interior_array_level(lower_uv, oct.slice, lower_level).rgb;
    precise float3 upper = sample_interior_array_level(upper_uv, oct.slice, upper_level).rgb;
    precise float3 array_rgb = lower + (upper - lower) * frac(lod);
    // Native T22 S2/s1: repeat-linear is an explicit preview SamplerState policy.
    precise float3 mask = sample_interior_mask_level(frac(s.uv), 0.0).rgb;
    precise float4 modulation = params.reference_mask_modulation;
    precise float3 adjusted = (modulation.rgb - mask) * modulation.a + mask;
    // Original base+248 is C87.word1: radiance gain even with flags9clear.
    uint packed = params.l0_r87.y;
    precise float3 gain = float3(float2(f16tof32(((packed << 4u) & 32752u) & 65535u), f16tof32(((packed << 4u) & 32752u) >> 16u)).x, float2(f16tof32(((packed >> 7u) & 32752u) & 65535u), f16tof32(((packed >> 7u) & 32752u) >> 16u)).x, float2(f16tof32(((packed >> 22u) << 5u) & 65535u), f16tof32(((packed >> 22u) << 5u) >> 16u)).x);
    return ((array_rgb * adjusted) * gain) * params.reference_radiance_gain;
}

SurfaceLitAttributes evaluate_material(Surface s) {
    D683Oct oct = d683_oct(s);
    precise float3 radiance = d683_radiance(s, oct);
    // The original local body is shared with the packed interior programme.
    // Disabled colour/normal branches naturally supply the native defaults;
    // their values are not a qualification tuple or a material identity.
    precise float2 uv = qcm_map_layer_uv(s.uv, params.l0_uv, params.l0_words,
        params.l0_r86, params.l0_r89, params.l0_atlas_phase);
    precise float2 dx = ddx(uv);
    precise float2 dy = ddy(uv);
    precise float4 color = ((float4)(1.0));
    precise float4 sampled_normal = ((float4)(0.0));
    precise float4 tint = ((float4)(0.0));
    if (qcm_map_layer_bit(params.l0_words.x, 7u)) { color = sample_l0_color_grad(uv, dx, dy); }
    if (qcm_map_layer_bit(params.l0_words.x, 8u)) { sampled_normal = sample_l0_normal_grad(uv, dx, dy); }
    if (qcm_map_layer_bit(params.l0_words.x, 12u)) { tint = sample_l0_tint_mask_grad(uv, dx, dy); }
    qcm_map_layer local = qcm_map_layer_local(params.l0_words, params.l0_r86,
        params.l0_r87, params.l0_r88, params.l0_r89, color, sampled_normal, tint, ((float4)(0.0)));
    precise float face = select(s.front_facing, 1.0, -1.0);
    // Keep the original primary preview's default normal exactly. Its normal
    // texture path consumes the reconstructed preview frame, independently of
    // the raw-Q sample-frequency programme and its angular diffuse strategy.
    precise float3 normal = s.world_normal * face;
    if (qcm_map_layer_bit(params.l0_words.x, 8u)) {
        precise float z = 1.0 - 0.6000000238418579 * dot(local.xy, local.xy);
        normal = qcm_map_layer_world_normal(s, local.xy, z, 1u, params.prefix_words);
    }
    SurfaceLitSide defaults = surface_lit_side_defaults();
    SurfaceLitSide side = SurfaceLitSide_make(defaults.rgb, defaults.shape, defaults.amount,
        select(qcm_map_layer_bit(params.l0_words.y, 17u), 1.0, 0.0), defaults.retro_gain, false);
    // Independent interior radiance replaces local emission. Screen diffusion,
    // Ready, numeric side and full native MRT are outside this preview output.
    return SurfaceLitAttributes_make(local.rgb, local.s,
        local.g, normal, true, local.o, radiance, 1.0,
        ((float3)(0.0)), 1.0, ((float3)(0.0)), ((float3)(0.0)),
        ((float3)(0.0)), ((float4)(0.0)), ((float4)(0.0)), side);
}

Surface d683_surface(VertexOutput input, bool front_facing) {
    precise float3 toward_camera = frame.camera_exposure.xyz - input.world_position;
    precise float view2 = dot(toward_camera, toward_camera);
    precise float n2 = dot(input.world_normal, input.world_normal);
    bool valid = d683_finite3(input.world_position) && d683_finite3(toward_camera)
        && d683_finite(view2) && view2 > 0.0 && d683_finite3(input.world_normal)
        && d683_finite(n2) && n2 > 0.0 && d683_finite3(input.world_tangent.xyz)
        && d683_finite(input.world_tangent.w) && d683_floor_domain(input.uv);
    precise float3 safe_view = select(valid, toward_camera, float3(1.0, 0.0, 0.0));
    precise float3 safe_n = select(valid, input.world_normal, float3(0.0, 0.0, 1.0));
    float4 values[8] = {float4(input.world_normal, 0.0), input.world_tangent, float4(select(valid, 1.0, 0.0), 0.0, 0.0, 0.0), ((float4)(0.0)), ((float4)(0.0)), ((float4)(0.0)), ((float4)(0.0)), ((float4)(0.0))};
    float2 source_uv_layers[4] = {input.uv, input.uv1, input.uv23.xy, input.uv23.zw};
    float4 source_normal_transforms[3] = {input.uv_normal1, input.uv_normal2, input.uv_normal3};
    return engine_stage_surface(input.world_position, normalize(safe_n), input.world_tangent, input.uv, source_uv_layers, source_normal_transforms, values, input.color, normalize(safe_view), front_facing, engine_columns3(input.object_axis_x, input.object_axis_y, input.object_axis_z.xyz), input.object_axis_z.w);
}

EngineFragmentOutput d683_fragment(VertexOutput input, bool front_facing : SV_IsFrontFace) {
    Surface s = d683_surface(input, front_facing);
    SurfaceLitAttributes material = evaluate_material(s);
    D683Oct oct = d683_oct(s);
    if (!oct.valid || !d683_finite3(material.emissive)) { discard; }
    precise float view_mode = frame.environment.w;
    precise float3 color = ((float3)(0.0));
    if (view_mode >= 1.0 && view_mode <= 6.0) {
        color = engine_debug(s, material, view_mode);
    } else {
        // Native cap is on combined HDR colour, never on albedo/array texels.
        // Existing preview illumination and single colour target are explicit.
        color = min(engine_shade(s, material, false), ((float3)(32255.0)));
    }
    return EngineFragmentOutput_make(float4(engine_highlight(color), 1.0), 0xffffffffu);
}