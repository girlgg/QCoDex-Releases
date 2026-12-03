uint f323_status_count() { uint count, stride; engine_preparation_f323_medium_status.GetDimensions(count, stride); return count; }
void f323_status_store(uint word, uint value) { uint previous; InterlockedExchange(engine_preparation_f323_medium_status[word], value, previous); }
// Explicit preview clear; original live UAV clear/alias remains unverified.
[numthreads(8, 8, 1)]
void cs_f323_medium_clear(uint3 gid : SV_DispatchThreadID) {
 if (any(gid.xy>=engine_preparation_extent.grid.xy)) {return;}
 uint word = gid.y*engine_preparation_extent.grid.x+gid.x;
 if (word<f323_status_count()) {f323_status_store(word, 0u);}
}