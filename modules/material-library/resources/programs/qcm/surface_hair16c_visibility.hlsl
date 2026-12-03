// Authored class0 visibility field. R32Float transports the original U32 word
// via bitcast; no shadow atlas or native Texture<uint> claim. Main performs Load.
[numthreads(8, 8, 1)]
void cs_visibility(uint3 id : SV_DispatchThreadID) {
    if (any(id.xy>=engine_preparation_extent.grid.xy)) { return; }
    engine_preparation_local_visibility[int3(((int2)(id.xy)), 0)] = (float4(asfloat(0u), 0.0, 0.0, 0.0)).x;
}