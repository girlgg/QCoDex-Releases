/** @brief 同一地表内保留原始色页参考，完整的普通贴花法线进入共用地图光照。 */
struct TerrainRasterAttributes {
    float3 color;
    float3 normal;
    float opacity;
    float occlusion;
    float roughness;
    bool lighting_ready;
    bool receiver_color_ready;
};
typedef TerrainRasterAttributes MaterialAttributes;

float engine_opacity(MaterialAttributes a) {
    return a.opacity;
}

MaterialSurfaceResponse engine_response(Surface s, MaterialAttributes a) {
    MaterialSurfaceResponse response = (MaterialSurfaceResponse)0;
    response.normal = a.normal;
    response.roughness = a.roughness;
    response.opacity = a.opacity;
    response.occlusion = a.occlusion;
    if (a.lighting_ready) {
        response.diffuse = a.color;
        if (a.receiver_color_ready) {
            // 原接收程序 2164243d 将完整地表底色写入目标 1，目标 2.G 为零。
            response.receiver_source = float4(a.color, 1.0);
        }
    } else {
        response.model = 1u;
        response.emission = a.color;
    }
    return response;
}

float3 engine_debug(Surface s, MaterialAttributes a, float mode) {
    if (mode == 2.0) {
        return a.normal * 0.5 + 0.5;
    }
    if (mode == 3.0) {
        return a.roughness;
    }
    if (mode == 5.0) {
        return a.occlusion;
    }
    if (mode == 4.0) {
        return 0.0;
    }
    return a.color;
}

float3 engine_shade(Surface s, MaterialAttributes a, bool scene) {
    return a.lighting_ready ? material_surface_lighting(s.world_position, s.view_dir, engine_response(s, a))
                            : a.color;
}

uint engine_coverage(float opacity, float opacity_ddx, float opacity_ddy, float cutoff) {
    return opacity >= cutoff ? 0xffffffffu : 0u;
}

bool engine_deferred_compatible(Surface s, MaterialAttributes a) {
    return true;
}
