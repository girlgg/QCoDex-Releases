void f586_status_store(uint word,uint value) { uint previous; InterlockedExchange(engine_preparation_skin_status[word],value,previous); }
// Explicit per-frame preview initialization for original typed skin payloads.
// The native game clear/alias schedule remains a separate unobserved input.

[numthreads(8, 8, 1)]
void cs_skin_clear(uint3 invocation : SV_DispatchThreadID) {
    uint2 pixel = invocation.xy;
    uint2 grid = engine_preparation_extent.grid.xy;
    if (any(pixel >= grid)) { return; }
    uint word = pixel.y * grid.x + pixel.x;
    f586_status_store(word, 0u);
    for (uint sample_value = 0u; sample_value < 4u; sample_value += 1u) {
        // These actual UNORM stores own conversion. Disabled producer u6
        // remains untouched afterwards; unconditional u7 writes only its RG.
        engine_preparation_skin_albedo[int3(((int2)(pixel)), int(sample_value))] = (((float4)(0.0)));
        engine_preparation_skin_aux[int3(((int2)(pixel)), int(sample_value))] = (((float4)(0.0)));
    }
}