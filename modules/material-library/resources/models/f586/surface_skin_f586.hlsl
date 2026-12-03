// Complete value records and forward-used function declarations.
struct SkinF586Local {
    uint issues;
    float3 color; float reflectance; float smoothness; float micro_shadow;
    float2 normal_xy; float3 world_normal; float3 geometric_normal;
    float3 mean_free_path; float thickness;
    float3 diffuse; float3 f0; float3 back_transmission;
    float ordinary_smoothness;
    qcm_F586PostSingleGeometry sh_geometry;
};
struct SurfaceSkinF586Attributes { SkinF586Local local; };
SurfaceSkinF586Attributes SurfaceSkinF586Attributes_make(SkinF586Local local);
struct SkinF586Derivatives {
    bool provided;
    float3 geometric_operand; float nv_operand;
    float3 geometric_x; float3 geometric_y; float nv_x; float nv_y;
};
struct SkinF586ProducerInputs {
    bool provided; bool local_unmodified; uint runtime_flags;
    bool view_position_provided; float3 camera_relative_position;
    float camera9_z;
    float entity_k8; float entity_k16; float entity_e12;
    float3 entity_color; float3 entity48;
    float scene7_x; float scene7_y; float scene7_z;
    float3 front_irradiance; float3 back_irradiance; float3 reflection_radiance;
    qcm_SkinLightMainInputs main;
    bool local_list_provided; int scene71_x;
    bool mfp_provided; float camera8_z; float scene133_z; float scene273_x; float scene273_y;
    float mark; float instance_scale; uint sample_count;
};
struct SkinF586Producer {
    uint issues;
    qcm_SkinLightMaterial material; qcm_SkinLightView view;
    qcm_SkinLightAux aux; qcm_SkinLightAmbient ambient; qcm_SkinLightMain main;
    qcm_SkinLightResponse lighting; qcm_SkinLightMRT mrt;
};
SkinF586Producer skin_f586_render_producer(Surface s, SurfaceSkinF586Attributes a);
float3 skin_f586_diagnostic(uint issues);
float engine_opacity(SurfaceSkinF586Attributes a);
float3 engine_debug(Surface s, SurfaceSkinF586Attributes a, float mode);
float3 engine_shade(Surface s, SurfaceSkinF586Attributes a, bool scene);
uint engine_coverage(float opacity, float dx, float dy, float cutoff);
// Bounded f586 producer. The primary emits original Target0; SSS composition
// consumes independent typed auxiliary data and Target1 in the replay group.


SurfaceSkinF586Attributes SurfaceSkinF586Attributes_make(SkinF586Local local) { SurfaceSkinF586Attributes result_struct = {local}; return result_struct; }typedef SurfaceSkinF586Attributes MaterialAttributes;

float3 skin_f586_diagnostic(uint issues) {
    // Explicit unsupported diagnostic, never a native output, discard or black
    // transport-field fallback. Public local/producer issues retain the cause.
    return select((issues & 0x10000u) != 0u, float3(1.0, 0.5, 0.0), float3(1.0, 0.0, 1.0));
}
float engine_opacity(SurfaceSkinF586Attributes a) {
    return 1.0; // Original intact layer0 coverage1, opaque/non-masked route.
}
float3 engine_debug(Surface s, SurfaceSkinF586Attributes a, float mode) {
    if (a.local.issues != 0u) { return skin_f586_diagnostic(a.local.issues); }
    if (mode == 1.0) { return a.local.color; }
    if (mode == 2.0) { return a.local.world_normal * 0.5 + ((float3)(0.5)); }
    if (mode == 3.0) { return ((float3)(max(1.0 - a.local.ordinary_smoothness, asfloat(0x3cf5c28fu)))); }
    if (mode == 4.0) { return a.local.f0; }
    if (mode == 5.0) { return ((float3)(a.local.micro_shadow)); }
    return ((float3)(0.0)); // Proven local emission0, not a scene substitute.
}
float3 engine_shade(Surface s, SurfaceSkinF586Attributes a, bool scene) {
    SkinF586Producer produced = skin_f586_render_producer(s, a);
    if (produced.issues != 0u) { return skin_f586_diagnostic(produced.issues); }
    return produced.mrt.target0.rgb;
}
uint engine_coverage(float opacity, float dx, float dy, float cutoff) {
    return 0xffffffffu; // No native cutout. This master requests Opaque.
}