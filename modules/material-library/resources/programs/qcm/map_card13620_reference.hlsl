// Exact program IO and complete value records.

bool map_card13620_policy_valid();
qcm_card13620_Varyings map_card13620_vertex(qcm_card13620_VertexInput input);
SurfaceLitAttributes evaluate_material(Surface s);
uint evaluate_coverage(Surface s);
float3 map_card13620_shade(Surface s, SurfaceLitAttributes a);
EngineFragmentOutput map_card13620_fragment(qcm_card13620_Varyings input, bool front_facing : SV_IsFrontFace);
float4 map_card13620_wire(qcm_card13620_Varyings input) : SV_Target0;
uint map_card13620_reference_texture_levels(Texture2D<float4> image) { uint w,h,levels; image.GetDimensions(0u,w,h,levels); return levels; }
// Own main13620/pre0b6b; strict private reference policies. Never native whole pipeline equality.
bool map_card13620_policy_valid() {
    return params.layer_count == 1u && params.reference_frame_policy == 1u
        && params.reference_screen_policy == 1u && params.reference_overlay_policy == 1u
        && params.reference_weather_policy == 1u && params.reference_coverage_policy == 1u
        && params.reference_sampler_policy == 1u && params.reference_lighting_policy == 1u
        && params.reference_composition_policy == 1u && (mat_finite4(((float4)(params.reference_season))) && params.reference_season >= 0.0)
        && (mat_finite4(((float4)(params.reference_footprint))) && params.reference_footprint >= 0.0) && (mat_finite4(((float4)(params.reference_ao_strength))) && params.reference_ao_strength >= 0.0)
        && mat_finite4(params.reference_season_direction);
}
qcm_card13620_Varyings map_card13620_vertex(qcm_card13620_VertexInput input) {
    if (!map_card13620_policy_valid()) { return qcm_card13620_invalid_vertex(); }
    float4x4 affine = engine_columns4(input.instance0, input.instance1, input.instance2, input.instance3);
    qcm_card13620_Basis a = qcm_card13620_Basis_make(engine_column4(affine, 0u).xyz, engine_column4(affine, 1u).xyz, engine_column4(affine, 2u).xyz);
    if (!qcm_card13620_finite4(input.card_source0) || !qcm_card13620_finite4(input.card_source1)
        || !qcm_card13620_finite4(input.card_source2) || !qcm_card13620_finite3(input.position)
        || !qcm_card13620_finite4(input.instance0) || !qcm_card13620_finite4(input.instance1)
        || !qcm_card13620_finite4(input.instance2) || !qcm_card13620_finite4(input.instance3)
        || input.card_source0.x < 0.0 || input.card_source0.x > 15.0
        || input.card_source0.y < 0.0 || input.card_source0.y > 15.0
        || any(input.card_source2.xy < ((float2)(0.0))) || any(input.card_source2.xy > ((float2)(65535.0)))
        || any(floor(input.card_source2.xy) != input.card_source2.xy)
        || floor(input.card_source0.x) != input.card_source0.x
        || floor(input.card_source0.y) != input.card_source0.y) {
        return qcm_card13620_invalid_vertex();
    }
    precise float a_scale = length(a.c0);
    precise float n = (input.card_source0.y * asfloat(0x3d888889u)) * 3.0;
    precise float preview_scale = length(engine_column4(frame.model, 0u).xyz);
    if (!qcm_card13620_valid_scalar(a_scale) || !qcm_card13620_valid_scalar(preview_scale) || n <= 0.0) {
        return qcm_card13620_invalid_vertex();
    }
    qcm_card13620_Basis card = qcm_card13620_card_basis(input.card_source1.xyz);
    // Original n*card columns before the A multiplication. A is the declared
    // affine approximation; original u16Q and integer rebasing remain unknown.
    qcm_card13620_Basis b = qcm_card13620_Basis_make(qcm_card13620_apply_columns(a, card.c0 * n),
        qcm_card13620_apply_columns(a, card.c1 * n), qcm_card13620_apply_columns(a, card.c2 * n));
    precise float ell = length(b.c0);
    if (!qcm_card13620_valid_scalar(ell)) { return qcm_card13620_invalid_vertex(); }
    qcm_card13620_Basis c = qcm_card13620_Basis_make(b.c0 / ell, b.c1 / ell, b.c2 / ell);
    precise float3 local_centre = float3(input.position.x - input.card_source0.z, input.position.y, input.position.z - input.card_source0.w);
    precise float3 centre = qcm_card13620_apply_columns(a, local_centre) + engine_column4(affine, 3u).xyz;
    precise float3 eye = qcm_card13620_transpose_apply(c, engine_source_position(frame.camera_exposure.xyz) - centre);
    precise float3 d = eye - asfloat(params.c62.xyz);
    if (!qcm_card13620_finite3(d) || dot(d.xy, d.xy) == 0.0) { return qcm_card13620_invalid_vertex(); }
    precise float2 square = qcm_card13620_square(d);
    if (!all(abs(square) <= ((float2)(1.0)))) { return qcm_card13620_invalid_vertex(); }
    precise float4 size = asfloat(params.c61);
    qcm_card13620_Basis raster_basis = qcm_card13620_square_basis(square);
    precise float2 grid = (square * 0.5 + ((float2)(0.5))) * (size.w - 1.0);
    precise float2 raster_tile = float2(qcm_card13620_round_even(grid.x), qcm_card13620_round_even(grid.y));
    precise float4 table = card_t49_texture.Load(int3(int2(int(input.card_source0.x), int(raster_tile.x + raster_tile.y * size.w)), 0));
    precise float2 planar = table.rg * 2.5 - ((float2)(1.25));
    precise float height = size.y * sqrt(raster_basis.c2.x * raster_basis.c2.x + raster_basis.c2.y * raster_basis.c2.y)
        + abs(size.x * raster_basis.c2.z);
    precise float3 first = asfloat(params.c62.xyz) + raster_basis.c0 * (size.x * planar.x);
    precise float3 second = first + raster_basis.c1 * (height * planar.y);
    // T49.B genuinely moves the vertex. Literal0 CARD_DEPTH_OFFSET is separate.
    precise float3 local_card = second + raster_basis.c2 * ((table.b * 2.0 - 1.0) * size.z);
    precise float3 toward_eye = eye - local_card * ell;
    precise float3 world_forward = qcm_card13620_forward();
    precise float3 source_origin = engine_source_position(((float3)(0.0)));
    precise float3 source_forward = engine_source_position(world_forward) - source_origin;
    precise float3 camera_card = qcm_card13620_transpose_apply(c, -source_forward);
    if (!qcm_card13620_finite3(toward_eye) || !qcm_card13620_finite3(camera_card)
        || dot(toward_eye, toward_eye) == 0.0 || dot(camera_card, camera_card) == 0.0) {
        return qcm_card13620_invalid_vertex();
    }
    precise float3 v = normalize(toward_eye);
    precise float3 g = normalize(camera_card);
    qcm_card13620_Tiles tiles = qcm_card13620_neighbours(square, size.w);
    qcm_card13620_Ray ray0 = qcm_card13620_ray(tiles.tile0, size, ell, eye, local_card, v, g);
    qcm_card13620_Ray ray1 = qcm_card13620_Ray_make(((float4)(0.0)), 1.0, true);
    qcm_card13620_Ray ray2 = qcm_card13620_Ray_make(((float4)(0.0)), 1.0, true);
    if (tiles.weights.y > 0.0) { ray1 = qcm_card13620_ray(tiles.tile1, size, ell, eye, local_card, v, g); }
    if (tiles.weights.z > 0.0) { ray2 = qcm_card13620_ray(tiles.tile2, size, ell, eye, local_card, v, g); }
    if (!ray0.valid || !ray1.valid || !ray2.valid) { return qcm_card13620_invalid_vertex(); }
    precise float3 source = qcm_card13620_apply_columns(b, local_card) + centre;
    precise float3 world = (mul(frame.model, float4(source, 1.0))).xyz;
    qcm_card13620_Basis q = qcm_card13620_Basis_make(a.c0 / a_scale, a.c1 / a_scale, a.c2 / a_scale);
    qcm_card13620_Basis rotation = qcm_card13620_Basis_make(engine_column4(frame.model, 0u).xyz / preview_scale,
        engine_column4(frame.model, 1u).xyz / preview_scale, engine_column4(frame.model, 2u).xyz / preview_scale);
    qcm_card13620_Basis basis = qcm_card13620_Basis_make(qcm_card13620_apply_columns(rotation, qcm_card13620_apply_columns(q, card.c0)),
        qcm_card13620_apply_columns(rotation, qcm_card13620_apply_columns(q, card.c1)),
        qcm_card13620_apply_columns(rotation, qcm_card13620_apply_columns(q, card.c2)));
    precise float3 raw_n = qcm_card13620_apply_columns(rotation,
        qcm_card13620_apply_columns(q, qcm_card13620_primary_raw_normal(input.card_source2.xy)));
    precise float4 clip = mul(frame.view_projection, float4(world, 1.0));
    if (!qcm_card13620_finite3(world) || !qcm_card13620_finite3(raw_n) || !qcm_card13620_finite4(clip)
        || clip.w == 0.0 || !qcm_card13620_finite3(tiles.weights)) {
        return qcm_card13620_invalid_vertex();
    }
    precise float season = qcm_card13620_season(source, centre);
    if (!qcm_card13620_finite4(float4(season, 0.0, 0.0, 0.0))) { return qcm_card13620_invalid_vertex(); }
    precise float3 scales = float3(ray0.scale, ray1.scale, ray2.scale);
    return qcm_card13620_Varyings_make(clip, world,
        raw_n, basis.c0, basis.c1, basis.c2, float4(tiles.weights.xy, tiles.tile0),
        float4(tiles.tile1, tiles.tile2), ray0.value, ray1.value, ray2.value, scales,
        ray0.value, ray1.value, ray2.value, scales, float2(season, 0.0));
}

SurfaceLitAttributes evaluate_material(Surface s) {
    precise float mip = s.material_values[1].w; // original LAST active card, including losers
    precise float4 colour = sample_card_t44_level(s.uv, mip);
    precise float4 ready_ao = sample_card_t46_level(s.uv, mip);
    precise float encoded_s = sample_card_t47_level(s.uv, mip).r;
    precise float season_mask = sample_card_t76_level(s.uv, mip).r; // own eager read before branch
    precise float3 albedo = qcm_card13620_seasonal_albedo(colour.rgb, season_mask, s.material_values[3].x);
    precise float3 selected = s.material_values[1].xyz;
    precise float3 raw_n = s.material_values[0].xyz;
    precise float3 geom_face = select(s.front_facing, raw_n, -raw_n);
    precise float3 reflected = selected - (dot(geom_face, selected) * 2.0) * geom_face;
    precise float3 normal = normalize(select(s.front_facing, selected, reflected));
    // Own L1383-1405 native S multiply, saturated Cd and full RGB F0.
    precise float metal = clamp(encoded_s - asfloat(0x3dcccccdu), 0.0, 1.0) * asfloat(0x3f8e38e4u);
    precise float3 f0 = clamp(metal * albedo + ((float3)(min(encoded_s, asfloat(0x3dcccccdu)))), ((float3)(0.0)), ((float3)(1.0)));
    precise float ao = select(((params.c64.w >> 8u) & 255u) == 0u, ready_ao.a, 1.0 + params.reference_ao_strength * (ready_ao.a - 1.0));
    return SurfaceLitAttributes_make(albedo, encoded_s, colour.a, normal, true, ao, ((float3)(0.0)),
        1.0, ((float3)(0.0)), 1.0, ((float3)(0.0)), ((float3)(0.0)), ready_ao.rgb,
        ((float4)(0.0)), float4(f0, 1.0), surface_lit_side_defaults());
}

uint evaluate_coverage(Surface s) { return asuint(s.material_values[2].w); }

// Finite authored light/SH/GGX/area projection, not native cache/LUT/writers.
// Keep original carriers separate: D*sqrtCd is capped, multiplied by sqrtCd,
// and cap(S) added once (own L8880-8943). Native MRT/mono routes remain unknown.
float3 map_card13620_shade(Surface s, SurfaceLitAttributes a) {
    precise float3 n = a.normal;
    precise float3 v = s.view_dir;
    precise float3 cd = surface_lit_diffuse(a);
    precise float3 root_cd = sqrt(cd);
    precise float3 f0 = surface_lit_f0(a);
    precise float roughness = surface_lit_roughness(a);
    precise float3 d_bucket = ((float3)(0.0));
    precise float3 s_bucket = ((float3)(0.0));
    for (uint i = 0u; i < frame.light_count.x; i += 1u) {
        LightGpu light = lights[i];
        precise float3 l = normalize(light.source.xyz);
        precise float attenuation = 1.0;
        if (light.source.w > 0.5) {
            precise float3 delta = light.source.xyz - s.world_position;
            precise float distance_squared = max(dot(delta, delta), 0.0001);
            l = delta * rsqrt(distance_squared);
            attenuation = max(length(cross(light.axis_u.xyz, light.axis_v.xyz)), 0.0001) / distance_squared;
        }
        precise float3 incoming = light.radiance.xyz * attenuation;
        // Shared GGX numeric primitive only; explicit preview energy/visibility.
        // The two buckets are built separately; no generic aggregate is split afterwards.
        precise float3 half_sum = v + l;
        precise float3 spec = ((float3)(0.0));
        if (dot(half_sum, half_sum) > 0.0) {
            spec = surface_lit_brdf(n, v, l, ((float3)(0.0)), roughness, f0);
        }
        // The exact opposed half-vector boundary has reference specular0,
        // not a synthesized normal; the ready back irradiance stays live.
        precise float3 half_vector = half_sum * rsqrt(max(dot(half_sum,half_sum),0.0001));
        precise float3 fresnel = f0 + (((float3)(1.0))-f0) * pow(1.0-max(dot(v,half_vector),0.0),5.0);
        // D excludes material Cd: the native final pair of sqrtCd products
        // applies it exactly once around cap. No Cd^1.5 or generic HDR split.
        precise float3 diffuse_response = (((float3)(1.0))-fresnel) * (max(dot(n,l),0.0)/PI);
        d_bucket += (diffuse_response + a.direct_back_transmission * max(-dot(n,l),0.0)) * incoming;
        s_bucket += spec * incoming;
    }
    if (frame.environment.y > 0.0) {
        precise float3 reflected = reflect(-v, n);
        precise float levels = float(map_card13620_reference_texture_levels(environment_specular));
        precise float3 env_spec = environment_specular.SampleLevel(environment_sampler, latlong(reflected), roughness * max(levels-1.0,0.0)).rgb;
        // Own T46 ready RGB is live in environment, direct and area consumers.
        // SH is reference incoming irradiance, not a native t3/cache identity.
        // Own native4435 =1-max(LUT.z*F0+LUT.w), multiplying the combined
        // incoming front/ready-back term at6802..6806. Eref here is explicitly
        // 1-maxF0, not proof of native t55/S69 or unknown runtime LUT energy.
        precise float env_energy_reference = 1.0-max(f0.x,max(f0.y,f0.z));
        d_bucket += ((sh_irradiance(n) * a.occlusion
            + sh_irradiance(-n) * a.direct_back_transmission) * env_energy_reference) * frame.environment.y;
        s_bucket += env_spec * f0 * frame.environment.y;
    }
    return min(root_cd * d_bucket, ((float3)(32255.0))) * root_cd
        + min(s_bucket, ((float3)(32255.0))) + a.emissive;
}

EngineFragmentOutput map_card13620_fragment(qcm_card13620_Varyings input, bool front_facing : SV_IsFrontFace) {
    if (!map_card13620_policy_valid()) { discard; }
    qcm_card13620_PreparedRay colour_rays[3] = {qcm_card13620_prepare_ray(input.colour_ray0, input.colour_scales.x), qcm_card13620_prepare_ray(input.colour_ray1, input.colour_scales.y), qcm_card13620_prepare_ray(input.colour_ray2, input.colour_scales.z)};
    qcm_card13620_PreparedRay coverage_rays[3] = {qcm_card13620_prepare_ray(input.coverage_ray0, input.coverage_scales.x), qcm_card13620_prepare_ray(input.coverage_ray1, input.coverage_scales.y), qcm_card13620_prepare_ray(input.coverage_ray2, input.coverage_scales.z)};
    precise float3 bary = float3(input.bary_tile0.xy, (1.0 - input.bary_tile0.x) - input.bary_tile0.y);
    float2 tiles[3] = {input.bary_tile0.zw, input.tiles12.xy, input.tiles12.zw};
    qcm_card13620_Basis basis = qcm_card13620_Basis_make(input.column0, input.column1, input.column2);
    precise float3 selector = qcm_card13620_forward(); // Explicit worldspace previewCB3 axis.
    qcm_card13620_Selection selection = qcm_card13620_select_colour(colour_rays, bary, basis, selector);
    uint mask = qcm_card13620_coverage(coverage_rays, tiles, bary, basis, selector);
    // Discard only after all native-role derivatives. No-winner/degenerate
    // rawN is not permission to synthesize an ordinary lighting normal.
    precise float3 raw_n = input.raw_geometric_normal;
    precise float3 face_n = select(front_facing, raw_n, -raw_n);
    precise float3 reflected = selection.normal - (dot(face_n, selection.normal) * 2.0) * face_n;
    precise float3 shading_n = select(front_facing, selection.normal, reflected);
    if (!selection.valid || mask == 0u || !qcm_card13620_finite3(raw_n)
        || dot(raw_n, raw_n) == 0.0 || !qcm_card13620_finite3(shading_n)
        || dot(shading_n, shading_n) == 0.0) { discard; }
    precise float depth = sample_card_t48_level(selection.uv, float(selection.mip)).r;
    precise float delta = asfloat(params.c61.z) * ((input.season_depth.y + 1.0) - depth * 2.0);
    precise float3 source_point = engine_source_position(input.reference_world_position);
    precise float3 source_eye = engine_source_position(frame.camera_exposure.xyz);
    precise float3 source_direction = source_point - source_eye;
    if (!qcm_card13620_finite3(source_direction) || dot(source_direction, source_direction) == 0.0) {
        discard;
    }
    precise float3 source_ray = normalize(source_direction);
    precise float3 offset = (mul(frame.model, float4(source_ray * delta, 0.0))).xyz;
    precise float3 position = input.reference_world_position + offset;
    precise float3 toward_camera = frame.camera_exposure.xyz - position;
    if (!qcm_card13620_finite3(position) || !qcm_card13620_finite3(toward_camera)
        || !qcm_card13620_valid_scalar(dot(toward_camera, toward_camera))) { discard; }
    float4 values[8] = {float4(raw_n, 0.0), float4(selection.normal, float(selection.mip)), float4(selection.uv, delta, asfloat(mask)), float4(input.season_depth, 0.0, 0.0), ((float4)(0.0)), ((float4)(0.0)), ((float4)(0.0)), ((float4)(0.0))};
    float2 source_uv_layers[4] = {selection.uv, ((float2)(0.0)), ((float2)(0.0)), ((float2)(0.0))};
    float4 source_normal_transforms[3] = {float4(1.0, 0.0, 0.0, 1.0), float4(1.0, 0.0, 0.0, 1.0), float4(1.0, 0.0, 0.0, 1.0)};
    Surface surface = engine_stage_surface(position, normalize(raw_n), float4(1.0, 0.0, 0.0, 1.0), selection.uv, source_uv_layers, source_normal_transforms, values, ((float4)(1.0)), normalize(toward_camera), front_facing, engine_columns3(float3(1.0, 0.0, 0.0), float3(0.0, 1.0, 0.0), float3(0.0, 0.0, 1.0)), 1.0);
    SurfaceLitAttributes a = evaluate_material(surface);
    precise float mode = frame.environment.w;
    precise float3 hdr = map_card13620_shade(surface, a);
    if (mode >= 1.0 && mode <= 6.0) { hdr = engine_debug(surface, a, mode); }
    if (!qcm_card13620_finite3(hdr)) { discard; }
    return EngineFragmentOutput_make(float4(engine_highlight(hdr), 1.0), mask);
}

float4 map_card13620_wire(qcm_card13620_Varyings input) : SV_Target0 {
    // Own16-variable producer; wire policy is independent of coverage.
    return float4(0.20, 0.23, 0.28, 1.0);
}