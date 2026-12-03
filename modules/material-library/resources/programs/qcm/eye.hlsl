// Native eye transport retains its original required LUT and MRT contract.
struct EyeDiffuseMrtOutput {
    float3 diffuse : SV_Target1;
    uint coverage : SV_Coverage;
    float depth : SV_Depth;
};
bool eye_diffuse_finite3(float3 x);
uint2 eye_image_extent(Texture2D<float4> image) { uint w,h,levels; image.GetDimensions(0u,w,h,levels); return uint2(w,h); }
uint eye_status_count() { uint count,stride; engine_preparation_skin_status.GetDimensions(count,stride); return count; }
uint eye_status_or(uint word,uint flags) { uint previous; InterlockedOr(engine_preparation_skin_status[word],flags,previous); return previous; }
SurfaceEyeAttributes evaluate_material(Surface s) { return qcm_eye_evaluate(s); }

// Explicit preview transport to main547b's independent diffuse attachment.
// These role bits are owned by FF25, never interpreted by the renderer.
static const uint eye_diffuse_center_covered = 0x80000000u;
static const uint eye_diffuse_d_valid = 0x40000000u;
static const uint eye_diffuse_donor_covered = 0x20000000u;
static const uint eye_diffuse_competing_writer = 0x800000u;

bool eye_diffuse_finite3(float3 x) {
    return all((asuint(x) & ((uint3)(0x7f800000u))) != ((uint3)(0x7f800000u)));
}



EyeDiffuseMrtOutput fs_eye_diffuse_mrt(VertexOutput input, bool front_facing : SV_IsFrontFace, uint sample_index : SV_SampleIndex) {
    Surface s = engine_surface(input, front_facing);
    s.sample_index = sample_index;
    s.sample_index_available = true;
    // Evaluate derivative-dependent material attributes before visibility.
    SurfaceEyeAttributes a = evaluate_material(s);
    EyeDiffuseMrtOutput output = (EyeDiffuseMrtOutput)0;
    output.coverage = 1u << sample_index;
    output.depth = s.fragment_position.z;
    if (params.engine_alpha_cutoff >= 0.0 && engine_opacity(a) < params.engine_alpha_cutoff) { discard; }
    uint2 viewport = engine_preparation_extent.viewport.xy;
    uint2 grid = engine_preparation_extent.grid.xy;
    if (params.preview_diffuse_ready != 1.0 || params.preview_owner_domain_ready != 1.0
        // Explicit bounded ordinary classification. Other scene modes can
        // require t81, cb348 or a Cd override; no zero/default substitution.
        || params.preview_diffuse_scene24 != 0u
        || sample_index >= 4u || frame.light_count.z != 4u
        || any(viewport == ((uint2)(0u))) || any(grid != viewport * 2u)
        || any(eye_image_extent(engine_scene_sample_depth) != grid)
        || !eye_diffuse_finite3(s.fragment_position.xyz)
        || any(s.fragment_position.xy < ((float2)(0.0)))
        || any(s.fragment_position.xy >= ((float2)(viewport)))) {
        discard;
    }
    uint2 pixel = ((uint2)(s.fragment_position.xy));
    uint2 cell = pixel * 2u + uint2(sample_index & 1u, sample_index >> 1u);
    uint word = cell.y * grid.x + cell.x;
    if (word >= eye_status_count()) { discard; }
    precise float2 pair = engine_scene_sample_depth.Load(int3(((int2)(cell)), 0)).rg;
    // The primary and read-only MRT use this same fragment F32 Z. Qualify
    // visibility BEFORE atomic side effects; hardware early-Z is not assumed.
    if (!eye_diffuse_finite3(((float3)(pair.y))) || pair.y != s.fragment_position.z) { discard; }
    precise float3 incoming = surface_eye_preview_incoming_diffuse(s, a);
    if (!eye_diffuse_finite3(incoming) || !eye_diffuse_finite3(a.albedo)
        || any(a.albedo < ((float3)(0.0)))
        || !eye_diffuse_finite3(((float3)(params.instance_radiance_scale)))) {
        discard;
    }
    // PS5629-5639,5703-5705,5737-5740: outer energy is already in incoming;
    // multiply entity scale, then sqrt(Cd), then the original upper cap.
    // No emissive/specular term and no subtraction from primary final RGB.
    precise float3 scaled = incoming * params.instance_radiance_scale;
    precise float3 root_color = sqrt(a.albedo);
    precise float3 raw_d = float3(scaled.r * root_color.r, scaled.g * root_color.g, root_color.b * scaled.b);
    if (!eye_diffuse_finite3(scaled) || !eye_diffuse_finite3(root_color) || !eye_diffuse_finite3(raw_d)) { discard; }
    precise float3 d = min(raw_d, ((float3)(32255.0)));
    if (!eye_diffuse_finite3(d) || any(d < ((float3)(0.0)))) { discard; }
    uint old = eye_status_or(word, eye_diffuse_donor_covered | eye_diffuse_d_valid);
    // Status records the qualified role, not which color write wins. Valid
    // co-depth donors use normal blend-disabled Target1 replacement. Preserve
    // skin-owner and orphan-role rejection and every existing issue bit.
    bool previous_donor = (old & eye_diffuse_donor_covered) != 0u;
    bool previous_d_valid = (old & eye_diffuse_d_valid) != 0u;
    if ((old & eye_diffuse_center_covered) != 0u || previous_donor != previous_d_valid) {
        eye_status_or(word, eye_diffuse_competing_writer);
        discard;
    }
    output.diffuse = d;
    return output;
}