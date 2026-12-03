// Nine authored bank views. Residency is independent of the UI texturing toggle.
float4 qcm_bank9_level(uint index, float2 uv, float lod) {
    switch (index) {
    case 0u: return bank0_texture.SampleLevel(bank0_sampler, engine_physical_uv(uv, engine_texture_metrics.values[0]), lod);
    case 1u: return bank1_texture.SampleLevel(bank1_sampler, engine_physical_uv(uv, engine_texture_metrics.values[1]), lod);
    case 2u: return bank2_texture.SampleLevel(bank2_sampler, engine_physical_uv(uv, engine_texture_metrics.values[2]), lod);
    case 3u: return bank3_texture.SampleLevel(bank3_sampler, engine_physical_uv(uv, engine_texture_metrics.values[3]), lod);
    case 4u: return bank4_texture.SampleLevel(bank4_sampler, engine_physical_uv(uv, engine_texture_metrics.values[4]), lod);
    case 5u: return bank5_texture.SampleLevel(bank5_sampler, engine_physical_uv(uv, engine_texture_metrics.values[5]), lod);
    case 6u: return bank6_texture.SampleLevel(bank6_sampler, engine_physical_uv(uv, engine_texture_metrics.values[6]), lod);
    case 7u: return bank7_texture.SampleLevel(bank7_sampler, engine_physical_uv(uv, engine_texture_metrics.values[7]), lod);
    case 8u: return bank8_texture.SampleLevel(bank8_sampler, engine_physical_uv(uv, engine_texture_metrics.values[8]), lod);
    default: return float4(0.0, 0.0, 0.0, 0.0);
    }
}
float4 qcm_bank9_bias(uint index, float2 uv, float bias) {
    switch (index) {
    case 0u: return bank0_texture.SampleBias(bank0_sampler, engine_physical_uv(uv, engine_texture_metrics.values[0]), bias);
    case 1u: return bank1_texture.SampleBias(bank1_sampler, engine_physical_uv(uv, engine_texture_metrics.values[1]), bias);
    case 2u: return bank2_texture.SampleBias(bank2_sampler, engine_physical_uv(uv, engine_texture_metrics.values[2]), bias);
    case 3u: return bank3_texture.SampleBias(bank3_sampler, engine_physical_uv(uv, engine_texture_metrics.values[3]), bias);
    case 4u: return bank4_texture.SampleBias(bank4_sampler, engine_physical_uv(uv, engine_texture_metrics.values[4]), bias);
    case 5u: return bank5_texture.SampleBias(bank5_sampler, engine_physical_uv(uv, engine_texture_metrics.values[5]), bias);
    case 6u: return bank6_texture.SampleBias(bank6_sampler, engine_physical_uv(uv, engine_texture_metrics.values[6]), bias);
    case 7u: return bank7_texture.SampleBias(bank7_sampler, engine_physical_uv(uv, engine_texture_metrics.values[7]), bias);
    case 8u: return bank8_texture.SampleBias(bank8_sampler, engine_physical_uv(uv, engine_texture_metrics.values[8]), bias);
    default: return float4(0.0, 0.0, 0.0, 0.0);
    }
}
float4 qcm_bank9_grad(uint index, float2 uv, float2 dx, float2 dy) {
    switch (index) {
    case 0u: return bank0_texture.SampleGrad(bank0_sampler, engine_physical_uv(uv, engine_texture_metrics.values[0]), dx * engine_texture_metrics.values[0].xy, dy * engine_texture_metrics.values[0].xy);
    case 1u: return bank1_texture.SampleGrad(bank1_sampler, engine_physical_uv(uv, engine_texture_metrics.values[1]), dx * engine_texture_metrics.values[1].xy, dy * engine_texture_metrics.values[1].xy);
    case 2u: return bank2_texture.SampleGrad(bank2_sampler, engine_physical_uv(uv, engine_texture_metrics.values[2]), dx * engine_texture_metrics.values[2].xy, dy * engine_texture_metrics.values[2].xy);
    case 3u: return bank3_texture.SampleGrad(bank3_sampler, engine_physical_uv(uv, engine_texture_metrics.values[3]), dx * engine_texture_metrics.values[3].xy, dy * engine_texture_metrics.values[3].xy);
    case 4u: return bank4_texture.SampleGrad(bank4_sampler, engine_physical_uv(uv, engine_texture_metrics.values[4]), dx * engine_texture_metrics.values[4].xy, dy * engine_texture_metrics.values[4].xy);
    case 5u: return bank5_texture.SampleGrad(bank5_sampler, engine_physical_uv(uv, engine_texture_metrics.values[5]), dx * engine_texture_metrics.values[5].xy, dy * engine_texture_metrics.values[5].xy);
    case 6u: return bank6_texture.SampleGrad(bank6_sampler, engine_physical_uv(uv, engine_texture_metrics.values[6]), dx * engine_texture_metrics.values[6].xy, dy * engine_texture_metrics.values[6].xy);
    case 7u: return bank7_texture.SampleGrad(bank7_sampler, engine_physical_uv(uv, engine_texture_metrics.values[7]), dx * engine_texture_metrics.values[7].xy, dy * engine_texture_metrics.values[7].xy);
    case 8u: return bank8_texture.SampleGrad(bank8_sampler, engine_physical_uv(uv, engine_texture_metrics.values[8]), dx * engine_texture_metrics.values[8].xy, dy * engine_texture_metrics.values[8].xy);
    default: return float4(0.0, 0.0, 0.0, 0.0);
    }
}
bool qcm_bank9_resident(uint index) {
    switch (index) {
    case 0u: return engine_bank0_is_resident();
    case 1u: return engine_bank1_is_resident();
    case 2u: return engine_bank2_is_resident();
    case 3u: return engine_bank3_is_resident();
    case 4u: return engine_bank4_is_resident();
    case 5u: return engine_bank5_is_resident();
    case 6u: return engine_bank6_is_resident();
    case 7u: return engine_bank7_is_resident();
    case 8u: return engine_bank8_is_resident();
    default: return false;
    }
}
// Every uploaded view starts at the requested original mip; fallbacks establish no identity.
bool qcm_bank9_source_mips(uint mip) {
    bool any_source = false;
    if (engine_bank0_is_resident()) { any_source = true; if (!engine_bank0_has_source_mip(mip)) return false; }
    if (engine_bank1_is_resident()) { any_source = true; if (!engine_bank1_has_source_mip(mip)) return false; }
    if (engine_bank2_is_resident()) { any_source = true; if (!engine_bank2_has_source_mip(mip)) return false; }
    if (engine_bank3_is_resident()) { any_source = true; if (!engine_bank3_has_source_mip(mip)) return false; }
    if (engine_bank4_is_resident()) { any_source = true; if (!engine_bank4_has_source_mip(mip)) return false; }
    if (engine_bank5_is_resident()) { any_source = true; if (!engine_bank5_has_source_mip(mip)) return false; }
    if (engine_bank6_is_resident()) { any_source = true; if (!engine_bank6_has_source_mip(mip)) return false; }
    if (engine_bank7_is_resident()) { any_source = true; if (!engine_bank7_has_source_mip(mip)) return false; }
    if (engine_bank8_is_resident()) { any_source = true; if (!engine_bank8_has_source_mip(mip)) return false; }
    return any_source;
}
