/** @brief PS95eb 自身背景 RGB 调制响应；原生 ZERO/SRC_COLOR/ADD 没有表面发光或 BSDF。 */
struct NativeScopeColourAttributes { float3 coefficient; };
typedef NativeScopeColourAttributes MaterialAttributes;
float engine_opacity(NativeScopeColourAttributes a){return 1.0;}
float3 engine_debug(Surface s,NativeScopeColourAttributes a,float mode){return a.coefficient;}
float3 engine_shade(Surface s,NativeScopeColourAttributes a,bool scene){
    if(!scene){discard;}
    return a.coefficient*scene_sample(scene_uv(s.world_position));
}
uint engine_coverage(float opacity,float dx,float dy,float cutoff){return 0xffffffffu;}
