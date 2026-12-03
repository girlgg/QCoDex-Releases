// Generated/authored origin1 relative linear directional radiance.
// RGBA8 [0,1] stores quantize actual texels. This is not native t33 data,
// processed probe colour, irradiance, visibility or final F0.
[numthreads(8, 8, 1)]
void cs_f586_probe_environment(uint3 id : SV_DispatchThreadID) {
    uint2 grid = engine_preparation_extent.grid.xy;
    if (any(id.xy>=grid)) {return;}
    // Invalid inputs never receive a valid texture gate in the caller. Avoid
    // issuing an invalid storage conversion; no dry/default texel qualifies.
    if (preparation_params.f586s_probe_mode!=1u) {return;}
    precise float3 base = preparation_params.f586s_probe_env_base;
    precise float3 dx = preparation_params.f586s_probe_env_u;precise float3 dy = preparation_params.f586s_probe_env_v;
    if (!all(abs(base)<=((float3)(asfloat(0x7f7fffffu))))||
        !all(abs(dx)<=((float3)(asfloat(0x7f7fffffu))))||
        !all(abs(dy)<=((float3)(asfloat(0x7f7fffffu))))) {return;}
    precise float3 span = abs(dx)*0.5+abs(dy)*0.5;
    if (!all(abs(span)<=((float3)(asfloat(0x7f7fffffu))))||any(base-span<((float3)(0)))||any(base+span>((float3)(1)))) {return;}
    precise float2 uv = (((float2)(id.xy))+((float2)(0.5)))/((float2)(grid));
    precise float3 radiance = base+(uv.x-0.5)*dx+(uv.y-0.5)*dy;
    engine_preparation_probe_environment[int3(((int2)(id.xy)), 0)] = (float4(radiance, 1.0));
}