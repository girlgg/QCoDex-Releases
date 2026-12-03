// Pure authored UV operations; no record layout, resource ID or captured value.
float2 qcm_material_uv_atlas(float2 uv,float2 atlas,float atlas_phase) {
    if(any(atlas>1.0)){float cell=floor(atlas.x*atlas.y*frac(atlas_phase)),ratio=cell/atlas.x;
        float fraction=frac(abs(ratio));float column=(ratio>=-ratio?fraction:-fraction)*atlas.x;
        return (frac(uv)+float2(column,floor(ratio)))/atlas;
    }return uv;
}
float2 qcm_material_uv_transform(float2 primary,float2 scale,float angle,float2 offset,
    float2 center,float2 atlas,float atlas_phase,bool clamp_uv) {
    float2 centered=primary;if(any(center!=1.0))centered=(primary-0.5)*center+0.5;
    float2 scaled=centered*scale,uv=scaled+offset;
    if(angle!=0.0){float cosine=cos(angle),sine=sin(angle);uv=float2(scaled.x*cosine-scaled.y*sine,scaled.x*sine+scaled.y*cosine)+offset;}
    uv=qcm_material_uv_atlas(uv,atlas,atlas_phase);return clamp_uv?saturate(uv):uv;
}
// Ordered native centre/rotation form, including centre1/angle0. DXC maps mad
// to GLSL.std.450 Fma for SPIR-V; keep that explicit fused rotation distinct
// from the ordinary subtract/multiply/add stages above it.
float2 qcm_material_uv_ordered(float2 primary,float2 scale,float angle,float2 offset,
    float2 center,float2 atlas,float atlas_phase,bool clamp_uv) {
    precise float2 shifted=primary-0.5,center_scaled=shifted*center,centered=center_scaled+0.5;
    precise float2 scaled=centered*scale;float sine=sin(angle),cosine=cos(angle);
    precise float minus_sine=-0.0-sine,x=scaled.x*cosine,y=scaled.x*sine;
    float2 rotated=float2(mad(minus_sine,scaled.y,x),mad(cosine,scaled.y,y));
    float2 uv=qcm_material_uv_atlas(rotated+offset,atlas,atlas_phase);return clamp_uv?saturate(uv):uv;
}
