uint3 f586_query_2d(Texture2D<float4> image, uint mip) { uint w,h,levels; image.GetDimensions(mip,w,h,levels); return uint3(w,h,levels); }
// Authored cross-engine preview input for the original main547b depth codec.
// This private pass runs after completed opaque sample-depth production.
// b8.R is forward linear preview depth; b8.G preserves original device Z.
// No source/SamplerState/codec/policy here is claimed as the original game's writer.

bool skin_preview_depth_finite(float x) {
    return (asuint(x) & 0x7f800000u) != 0x7f800000u;
}

// Invalid input is distinct from an uncovered sample. The resolve's checked
// depth helper must reject this payload with a visible unsupported diagnostic.
// The declared affine branch admits raw>=-1 only. This finite out-of-domain
// marker is always rejected by the resolve before original decode. It carries
// no depth value and is not a clamp/extension of any original shader domain.
float skin_preview_depth_invalid() { return -2.0; }

[numthreads(8, 8, 1)]
void cs_skin_depth_pack(uint3 invocation : SV_DispatchThreadID) {
    uint2 g = invocation.xy;
    uint2 grid = engine_preparation_extent.grid.xy;
    if (any(g >= grid)) { return; }
    // Off is an unconsumed storage clear carrier; resolve returns exact KEEP.
    if (preparation_params.f586s_profile != 1u || preparation_params.f586s_sss_enable != 1u) {
        engine_preparation_skin_raw_depth[((int2)(g))] = (float4(skin_preview_depth_invalid(), 0.0, 0.0, 0.0)).x;
        return;
    }
    int2 depth_coordinate = ((int2)(g));
    precise float units = preparation_params.preview_depth_units_per_world;
    precise float codec_scale = preparation_params.preview_codec_scale;
    precise float empty_world = preparation_params.preview_empty_depth_world;
    if (frame.light_count.z != 4u || any(grid != f586_query_2d(engine_scene_sample_depth, 0u).xy)
        || any(grid != engine_preparation_extent.viewport.xy * 2u)
        || !skin_preview_depth_finite(units) || units <= 0.0
        || !skin_preview_depth_finite(codec_scale) || codec_scale <= 0.0
        || !skin_preview_depth_finite(empty_world) || empty_world <= 0.0) {
        engine_preparation_skin_raw_depth[depth_coordinate] = (float4(skin_preview_depth_invalid(), 0.0, 0.0, 0.0)).x;
        return;
    }
    precise float depth_world = engine_scene_sample_depth.Load(int3(depth_coordinate, 0)).r;
    if (asuint(depth_world) == 0x7f7fffffu) {
        // The renderer's existing forward-Z uncovered-depth policy. This is
        // an explicit preview far choice, not recovered native coverage data.
        depth_world = empty_world;
    }
    precise float distance_units = depth_world * units;
    precise float scaled = distance_units / codec_scale;
    precise float encoded = scaled - 1.0;
    if (!skin_preview_depth_finite(depth_world) || depth_world <= 0.0
        || !skin_preview_depth_finite(distance_units) || distance_units <= 0.0
        || !skin_preview_depth_finite(scaled) || !skin_preview_depth_finite(encoded)
        || encoded < -1.0) {
        engine_preparation_skin_raw_depth[depth_coordinate] = (float4(skin_preview_depth_invalid(), 0.0, 0.0, 0.0)).x;
        return;
    }
    // The original decode remains abs(mad(raw, scale, scale)). The producer
    // deliberately emits its affine branch; it does not feed distance as raw.
    engine_preparation_skin_raw_depth[depth_coordinate] = (float4(encoded, 0.0, 0.0, 0.0)).x;
}