// Native7af material inspection model. Actual lit/VBT rendering is exclusively
// fs_accumulation; fs_main remains local-only, including its mode0 inspection.
// The bounded route uses matched cached numeric inference; original game GPU
// execution and remaining runtime/sparse branches are separately unverified.
struct SurfaceThinTransmissionAttributes {
    qcm_ThinSurfaceAttributes local;
    bool supported;
};
SurfaceThinTransmissionAttributes SurfaceThinTransmissionAttributes_make(qcm_ThinSurfaceAttributes local, bool supported) { SurfaceThinTransmissionAttributes result_struct = {local, supported}; return result_struct; }

typedef SurfaceThinTransmissionAttributes MaterialAttributes;

float3 thin_diffuse_color(SurfaceThinTransmissionAttributes a) {
    // Original PS5108-5128, %4154..4161. F uses original color independently.
    precise float weight = clamp(a.local.encoded_reflectance - asfloat(0x3dcccccdu), 0.0, 1.0)
        * asfloat(0x3f8e38e4u);
    precise float diffuse_weight = clamp(1.0 - weight, 0.0, 1.0);
    return clamp(diffuse_weight * a.local.color, ((float3)(0.0)), ((float3)(1.0)));
}

float engine_opacity(SurfaceThinTransmissionAttributes a) {
    // Inspection coverage only; native c_pre/c_lit depth is downstream.
    return a.local.layer_coverage;
}

float3 engine_debug(Surface s, SurfaceThinTransmissionAttributes a, float mode) {
    if (!a.supported) { discard; }
    if (mode == 1.0) { return a.local.color; }
    if (mode == 2.0) { return a.local.world_normal * 0.5 + ((float3)(0.5)); }
    if (mode == 3.0) { return ((float3)(max(1.0 - a.local.smoothness, 0.029999999329447746))); }
    if (mode == 4.0) { return qcm_thin_reflectance(a.local.encoded_reflectance, a.local.color); }
    if (mode == 5.0) { return ((float3)(a.local.micro_shadow)); }
    return a.local.emissive;
}

float3 engine_shade(Surface s, SurfaceThinTransmissionAttributes a, bool scene) {
    // This is an explicitly local inspection output. It must never replace
    // native lit accumulation or use opaque-scene/HDRI transparency fallback.
    if (!a.supported) { discard; }
    return a.local.color;
}

float2 engine_sample_offset(uint count, uint index) {
    if (count == 2u) {
        return select(index == 0u, ((float2)(0.25)), ((float2)(-0.25)));
    }
    if (count == 4u) {
        switch (index) {
            case 0u: { return float2(-0.125, -0.375); }
            case 1u: { return float2(0.375, -0.125); }
            case 2u: { return float2(-0.375, 0.125); }
            default: { return float2(0.125, 0.375); }
        }
    }
    return ((float2)(0.0));
}

uint engine_coverage(float opacity, float dx, float dy, float cutoff) {
    // Generic masked inspection interface. This master never requests cutout.
    uint count = max(frame.light_count.z, 1u);
    uint mask = 0u;
    for (uint index = 0u; index < min(count, 32u); index++) {
        precise float2 offset = engine_sample_offset(count, index);
        if (opacity + offset.x * dx + offset.y * dy >= cutoff) { mask |= 1u << index; }
    }
    return mask;
}